#include "WbLand.h"
#include "Async/ParallelFor.h"
#include "WbCommon.h"
#include "WbTune.h"

#include "wb/map.h"
#include "wb/water.h"

namespace
{
	/** Uniform cubic B-spline weights for the four samples around t in [0, 1). */
	FORCEINLINE void SplineWeights(double T, double W[4])
	{
		const double T2 = T * T, T3 = T2 * T;
		W[0] = (1.0 - 3.0 * T + 3.0 * T2 - T3) / 6.0;
		W[1] = (3.0 * T3 - 6.0 * T2 + 4.0) / 6.0;
		W[2] = (-3.0 * T3 + 3.0 * T2 + 3.0 * T + 1.0) / 6.0;
		W[3] = T3 / 6.0;
	}

	/** Exact Euclidean distance (in cells) to the nearest set cell: Felzenszwalb and Huttenlocher. */
	void DistanceToMask(const TArray<uint8>& Mask, int32 N, TArray<float>& Out)
	{
		const float Inf = 1e12f;
		Out.SetNumUninitialized(N * N);
		TArray<float> F, D;
		TArray<int32> V;
		TArray<float> Z;
		F.SetNumUninitialized(N); D.SetNumUninitialized(N); V.SetNumUninitialized(N); Z.SetNumUninitialized(N + 1);
		auto Pass = [&](int32 Count)
		{
			int32 K = 0;
			V[0] = 0; Z[0] = -Inf; Z[1] = Inf;
			for (int32 Q = 1; Q < Count; ++Q)
			{
				float S;
				for (;;)
				{
					const int32 P = V[K];
					S = ((F[Q] + float(Q) * Q) - (F[P] + float(P) * P)) / (2.0f * (Q - P));
					if (S > Z[K] || K == 0) { if (S <= Z[K]) { --K; continue; } break; }
					--K;
				}
				if (S <= Z[K]) { V[K] = Q; Z[K + 1] = Inf; }
				else { ++K; V[K] = Q; Z[K] = S; Z[K + 1] = Inf; }
			}
			K = 0;
			for (int32 Q = 0; Q < Count; ++Q)
			{
				while (Z[K + 1] < float(Q)) { ++K; }
				const int32 P = V[K];
				D[Q] = float(Q - P) * float(Q - P) + F[P];
			}
		};
		// Columns, then rows.
		for (int32 X = 0; X < N; ++X)
		{
			for (int32 Y = 0; Y < N; ++Y) { F[Y] = Mask[Y * N + X] ? 0.0f : Inf; }
			Pass(N);
			for (int32 Y = 0; Y < N; ++Y) { Out[Y * N + X] = D[Y]; }
		}
		for (int32 Y = 0; Y < N; ++Y)
		{
			for (int32 X = 0; X < N; ++X) { F[X] = Out[Y * N + X]; }
			Pass(N);
			for (int32 X = 0; X < N; ++X) { Out[Y * N + X] = FMath::Sqrt(D[X]); }
		}
	}

	void BoxBlur(TArray<float>& A, int32 N, int32 Radius)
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
}

void FWbLand::Build(const TSharedRef<FWbMapData>& InMap, TFunction<double(double, double)> InCoreHeight)
{
	Map = InMap;
	CoreHeight = MoveTemp(InCoreHeight);
	// rail (building): the detail region is the map and 512 m round it, whatever the map's size.
	// big maps and memory: the masks' cells grow with the map so they stay about the size of the 8 km map's (a 32 km map at
	// 2 m would be 3.4 GB of masks and twice that while they are worked out).
	const double Size = FMath::Max(InMap->SizeX(), InMap->SizeY());
	DetailCell = Size > 16384.0 ? 8.0 : Size > 8192.0 ? 4.0 : 2.0;
	bDryLift = FWbTune::Get().F(TEXT("water.dry_lift"), 1.0f) > 0.5f;   // water (0: as before 2026-11-16, for comparisons)
	bNarrowBanks = FWbTune::Get().F(TEXT("water.narrow_banks"), 1.0f) > 0.5f;
	bSmoothShore = FWbTune::Get().F(TEXT("water.smooth_shore"), 1.0f) > 0.5f;
	DetailSize = FMath::Max(1536.0, Size + 1024.0);
	DetailN = FMath::RoundToInt32(DetailSize / DetailCell);
	TownLawn.Reset();
	MarkTownLawn(0, 0, InMap->W - 1, InMap->H - 1);   // rail (the decades)
	// parks item: what the town's open ground is, and its dressing (WbTownGreens.h)
	Greens = MakeShared<FWbTownGreens>();
	Greens->Build(*InMap, TownLawn);
	IndexPads();
	RebuildMasks();
}

void FWbLand::IndexPads()
{
	const FWbMapData& M = *Map;
	PadGridW = FMath::Max(1, FMath::CeilToInt32(M.SizeX() / PadCellM));
	PadGridH = FMath::Max(1, FMath::CeilToInt32(M.SizeY() / PadCellM));
	TArray<TArray<int32>> Cells;
	Cells.SetNum(PadGridW * PadGridH);
	for (int32 K = 0; K < M.Pads.Num(); ++K)
	{
		const FWbPad& Pad = M.Pads[K];
		// Height() reaches 9 m past a pad's ends and sides (its banks), plus a margin
		const double R = Pad.HalfWidth + 12.0;
		const int32 X0 = FMath::Clamp(FMath::FloorToInt32((FMath::Min(Pad.From.X, Pad.To.X) - R) / PadCellM), 0, PadGridW - 1), X1 = FMath::Clamp(FMath::FloorToInt32((FMath::Max(Pad.From.X, Pad.To.X) + R) / PadCellM), 0, PadGridW - 1);
		const int32 Y0 = FMath::Clamp(FMath::FloorToInt32((FMath::Min(Pad.From.Y, Pad.To.Y) - R) / PadCellM), 0, PadGridH - 1), Y1 = FMath::Clamp(FMath::FloorToInt32((FMath::Max(Pad.From.Y, Pad.To.Y) + R) / PadCellM), 0, PadGridH - 1);
		for (int32 Y = Y0; Y <= Y1; ++Y) { for (int32 X = X0; X <= X1; ++X) { Cells[Y * PadGridW + X].Add(K); } }
	}
	PadCellStart.SetNumUninitialized(Cells.Num() + 1);
	PadCellItems.Reset();
	for (int32 C = 0; C < Cells.Num(); ++C) { PadCellStart[C] = PadCellItems.Num(); PadCellItems.Append(Cells[C]); }
	PadCellStart[Cells.Num()] = PadCellItems.Num();
}

bool FWbLand::NearBuilding(int32 X, int32 Y) const
{
	const FWbMapData& M = *Map;
	if (M.Building.Num() != M.W * M.H) { return false; }
	for (int32 NY = FMath::Max(Y - 2, 0); NY <= FMath::Min(Y + 2, M.H - 1); ++NY)
	{
		for (int32 NX = FMath::Max(X - 2, 0); NX <= FMath::Min(X + 2, M.W - 1); ++NX) { if (M.Building[M.TileIndex(NX, NY)]) { return true; } }
	}
	return false;
}

void FWbLand::MarkTownLawn(int32 X0, int32 Y0, int32 X1, int32 Y1)
{
	// rail (the decades): the core's yards (docs/core/api.md 17.5), when the map has them.
	const FWbMapData& M = *Map;
	if (M.Yard.Num() == M.W * M.H)
	{
		if (TownLawn.Num() != M.W * M.H) { TownLawn.SetNumZeroed(M.W * M.H); }
		for (int32 Y = FMath::Max(Y0, 0); Y <= FMath::Min(Y1, M.H - 1); ++Y)
		{
			for (int32 X = FMath::Max(X0, 0); X <= FMath::Min(X1, M.W - 1); ++X) { TownLawn[M.TileIndex(X, Y)] = M.Yard[M.TileIndex(X, Y)]; }
		}
		return;
	}
	// Else fields, meadows and pasture within two tiles of a building are the town's lawns and greens.
	if (M.Building.Num() != M.W * M.H) { TownLawn.Reset(); return; }
	if (TownLawn.Num() != M.W * M.H) { TownLawn.SetNumZeroed(M.W * M.H); }
	const int32 R = FMath::RoundToInt32(FWbTune::Get().F(TEXT("land.town_lawn_tiles"), 2.0f));
	for (int32 Y = FMath::Max(Y0 - R, 0); Y <= FMath::Min(Y1 + R, M.H - 1); ++Y)
	{
		for (int32 X = FMath::Max(X0 - R, 0); X <= FMath::Min(X1 + R, M.W - 1); ++X)
		{
			const int32 I = M.TileIndex(X, Y);
			const uint8 K = M.Ground[I];
			const bool bOpen = K == uint8(EWbGround::Meadow) || K == uint8(EWbGround::Pasture) || (K >= uint8(EWbGround::FieldCereal) && K <= uint8(EWbGround::FieldPloughed));
			uint8 Lawn = 0;
			for (int32 NY = FMath::Max(Y - R, 0); bOpen && !Lawn && NY <= FMath::Min(Y + R, M.H - 1); ++NY)
			{
				for (int32 NX = FMath::Max(X - R, 0); NX <= FMath::Min(X + R, M.W - 1); ++NX)
				{
					if (M.Building[M.TileIndex(NX, NY)]) { Lawn = 1; break; }
				}
			}
			TownLawn[I] = Lawn;
		}
	}
}

// >>> rail (site fit): made ground (FWbPad in WbMapData.h)
namespace
{
	/** Where a point lies by a pad: metres along it from its land end, and sideways from its centre line. False for a pad of no length. */
	bool PadCoords(const FWbPad& Pad, double X, double Y, double& OutAlong, double& OutSide, double& OutLength)
	{
		const FVector2D Dir = Pad.To - Pad.From;
		OutLength = Dir.Size();
		if (OutLength < 1e-3) { return false; }
		const FVector2D U = Dir / OutLength, P(X - Pad.From.X, Y - Pad.From.Y);
		OutAlong = FVector2D::DotProduct(P, U);
		OutSide = FMath::Abs(P.X * U.Y - P.Y * U.X);
		return true;
	}

	bool OnPad(const FWbMapData& M, double X, double Y, double SideMargin, double EndMargin, const TArray<int32>* Only = nullptr)
	{
		if (Only)   // perf-cpu: only these pads (those near the row being worked out)
		{
			for (const int32 K : *Only)
			{
				const FWbPad& Pad = M.Pads[K];
				double Along = 0.0, Side = 0.0, Length = 0.0;
				if (!Pad.bCut && !Pad.bDeck && PadCoords(Pad, X, Y, Along, Side, Length) && Along >= 0.0 && Along <= Length + EndMargin && Side <= Pad.HalfWidth + SideMargin) { return true; }
			}
			return false;
		}
		for (const FWbPad& Pad : M.Pads)
		{
			double Along = 0.0, Side = 0.0, Length = 0.0;
			if (!Pad.bCut && !Pad.bDeck && PadCoords(Pad, X, Y, Along, Side, Length) && Along >= 0.0 && Along <= Length + EndMargin && Side <= Pad.HalfWidth + SideMargin) { return true; }
		}
		return false;
	}
}
// <<< rail

// water (night 5, the player): the shoreline from the water's own outline, smoothed at the scale of a
// tile on every map size. Before, the distance to the tile-shaped water was blurred by a number of cells, so its smoothing
// grew with the cells (2 m on a county, 8 m on the 32 km region), thin water blurred away and was put back tile-shaped:
// every river of the region drew as a staircase of 8 m steps. Now the water's cover is smoothed with a cubic B-spline a
// tile wide (the same in metres at any cell size), the shore is where that cover is one half (a tile's diagonal staircase
// becomes one straight line through the middle of its steps), and the distance to it is the cover's height over its slope.
// Thin water (a brook a tile wide, its tiles touching at the corners) keeps a lower threshold, so it stays one stream.
// Further than a few metres from the shore the distance to the tiles takes over again, so far fields read as before.
void FWbLand::SmoothShore(const TArray<uint8>& Wet, int32 N)
{
	const double Cell = DetailCell;
	// The kernel: a cubic B-spline 4 tiles wide (sigma 4.6 m), sampled at the cells, normalised.
	const double H = 8.0;
	const int32 R = FMath::Max(1, FMath::FloorToInt32(2.0 * H / Cell - 1e-6));
	TArray<float> Kern;
	Kern.SetNumUninitialized(2 * R + 1);
	{
		double Sum = 0.0;
		for (int32 K = -R; K <= R; ++K)
		{
			const double T = FMath::Abs(K * Cell / H);
			const double B = T < 1.0 ? (2.0 / 3.0 - T * T + 0.5 * T * T * T) : T < 2.0 ? FMath::Pow(2.0 - T, 3.0) / 6.0 : 0.0;
			Kern[K + R] = float(B);
			Sum += B;
		}
		for (float& K : Kern) { K = float(K / Sum); }
	}
	TArray<float> Cover, Tmp;
	Cover.SetNumUninitialized(N * N);
	Tmp.SetNumUninitialized(N * N);
	ParallelFor(N, [&](int32 J)
	{
		for (int32 I = 0; I < N; ++I)
		{
			float S = 0.0f;
			for (int32 K = -R; K <= R; ++K) { S += Kern[K + R] * float(Wet[J * N + FMath::Clamp(I + K, 0, N - 1)]); }
			Tmp[J * N + I] = S;
		}
	});
	ParallelFor(N, [&](int32 J)
	{
		for (int32 I = 0; I < N; ++I)
		{
			float S = 0.0f;
			for (int32 K = -R; K <= R; ++K) { S += Kern[K + R] * Tmp[FMath::Clamp(J + K, 0, N - 1) * N + I]; }
			Cover[J * N + I] = S;
		}
	});
	// The threshold: one half where the water is wide (its cover reaches 1 nearby), lower by thin water whose cover peaks
	// lower (a straight brook a tile wide 2/3, one stepping on the diagonal about 1/2), so it keeps about a tile's width.
	const int32 MR = FMath::Max(1, FMath::RoundToInt32(H / Cell));
	ParallelFor(N, [&](int32 J)
	{
		for (int32 I = 0; I < N; ++I)
		{
			float Mx = 0.0f;
			for (int32 K = -MR; K <= MR; ++K) { Mx = FMath::Max(Mx, Cover[J * N + FMath::Clamp(I + K, 0, N - 1)]); }
			Tmp[J * N + I] = Mx;
		}
	});
	TArray<float> Peak;
	Peak.SetNumUninitialized(N * N);
	ParallelFor(N, [&](int32 J)
	{
		for (int32 I = 0; I < N; ++I)
		{
			float Mx = 0.0f;
			for (int32 K = -MR; K <= MR; ++K) { Mx = FMath::Max(Mx, Tmp[FMath::Clamp(J + K, 0, N - 1) * N + I]); }
			Peak[J * N + I] = Mx;
		}
	});
	// The distance: (threshold - cover) / slope, near the shore; the tiles' own distance further out.
	const TArray<float> Raw = ShoreSD;
	const float MinSlope = 0.5f / 24.0f;   // (so at most 24 m where the cover lies flat)
	const float Inv2C = 1.0f / float(2.0 * Cell);
	bool bAnyMade = false;   // (built canals and locks: most maps have none)
	for (int32 T = 0; T < Map->WaterLevel.Num() && !bAnyMade; ++T)
	{
		if (Map->WaterLevel[T] == FWbMapData::NoWater) { continue; }
		const uint8 Work = Map->GroundVar[T] & wb::kWaterWorkMask;
		bAnyMade = Work == wb::kWorkCanal || Work == wb::kWorkLock;
	}
	ParallelFor(N, [&](int32 J)
	{
		for (int32 I = 0; I < N; ++I)
		{
			const int32 K = J * N + I;
			const float C = Cover[K];
			const float Threshold = 0.5f * FMath::Clamp(Peak[K] / 0.85f, 0.5f, 1.0f);
			const float GX = (Cover[J * N + FMath::Min(I + 1, N - 1)] - Cover[J * N + FMath::Max(I - 1, 0)]) * Inv2C;
			const float GY = (Cover[FMath::Min(J + 1, N - 1) * N + I] - Cover[FMath::Max(J - 1, 0) * N + I]) * Inv2C;
			const float Slope = FMath::Max(FMath::Sqrt(GX * GX + GY * GY), MinSlope);
			float Est = Peak[K] < 0.05f ? 48.0f : (Threshold - C) / Slope;
			const float A = FMath::Abs(Est), S = Est < 0.0f ? -1.0f : 1.0f;
			const bool bAgree = (Raw[K] < 0.0f) == (Est < 0.0f);
			const float Far = bAgree ? FMath::Abs(Raw[K]) - 2.0f : 0.0f;
			const float W = FMath::SmoothStep(2.0f, 5.0f, A);
			float SD = S * FMath::Max(FMath::Min(A, 6.0f), W * Far);
			// A built canal or lock is drawn as the kit's pieces, a tile each with its copings on the tile's edges: its
			// water keeps the tile's own shape (as before, narrow water at 0.6 of its depth), blended out over a tile round it.
			const double X = DetailMin + (I + 0.5) * Cell, Y = DetailMin + (J + 0.5) * Cell;
			const int32 TX = FMath::FloorToInt32(X / 8.0), TY = FMath::FloorToInt32(Y / 8.0);
			float Made = 0.0f;
			for (int32 DY = -1; DY <= 1 && bAnyMade && Made < 1.0f; ++DY)
			for (int32 DX = -1; DX <= 1; ++DX)
			{
				const int32 NX = TX + DX, NY = TY + DY;
				if (!Map->IsWater(NX, NY)) { continue; }
				const uint8 Work = Map->GroundVar[Map->TileIndex(NX, NY)] & wb::kWaterWorkMask;
				if (Work == wb::kWorkCanal || Work == wb::kWorkLock) { Made = FMath::Max(Made, (DX == 0 && DY == 0) ? 1.0f : 0.5f); }
			}
			if (Made > 0.0f) { SD = FMath::Lerp(SD, Raw[K] < 0.0f ? Raw[K] * 0.6f : Raw[K], Made); }
			ShoreSD[K] = FMath::Clamp(SD, -48.0f, 48.0f);
		}
	});
}

void FWbLand::RebuildMasks()
{
	const FWbMapData& M = *Map;
	const int32 N = DetailN;
	const double T0 = FPlatformTime::Seconds();

	// Where is water? Inside the map the tiles say; outside, the backdrop's cover (and the map's
	// edge tiles are carried outward a little so a river never stops at the edge).
	TArray<float> Soft;
	Soft.SetNumZeroed(N * N);
	TArray<float> Level;
	Level.Init(-1000.0f, N * N);
	TArray<int32> Queue;
	Queue.Reserve(N * N);
	// perf-cpu: the rows side by side (a 32 km map's masks took 2.6 s of its load); each row keeps its own water cells, joined
	// in row order after, so the flood below starts from the same queue as before.
	TArray<TArray<int32>> RowQueue;
	RowQueue.SetNum(N);
	ParallelFor(N, [&](int32 J)
	{
		// the made-ground pads that reach this row (their ends and sides with the margins below)
		TArray<int32> RowPads;
		const double RY = DetailMin + (J + 0.5) * DetailCell;
		for (int32 K = 0; K < M.Pads.Num(); ++K)
		{
			const FWbPad& Pad = M.Pads[K];
			if (Pad.bCut || Pad.bDeck) { continue; }
			const double R = Pad.HalfWidth + 2.5 + 1.0 + 1.0;
			if (RY >= FMath::Min(Pad.From.Y, Pad.To.Y) - R && RY <= FMath::Max(Pad.From.Y, Pad.To.Y) + R) { RowPads.Add(K); }
		}
		for (int32 I = 0; I < N; ++I)
		{
			const double X = DetailMin + (I + 0.5) * DetailCell, Y = DetailMin + (J + 0.5) * DetailCell;
			const int32 TX = FMath::FloorToInt32(X / 8.0), TY = FMath::FloorToInt32(Y / 8.0);
			bool bWater = false;
			if (M.HasTile(TX, TY))
			{
				bWater = M.IsWater(TX, TY) && !OnPad(M, X, Y, 2.5, 1.0, &RowPads) && !M.IsDock(TX, TY);   // rail (site fit): made ground is not water; water: nor a quay
				if (bWater)
				{
					Level[J * N + I] = float(M.WaterLevel[M.TileIndex(TX, TY)]) - float(M.WaterDrop);
					RowQueue[J].Add(J * N + I);
				}
			}
			else
			{
				const int32 CX = FMath::Clamp(TX, 0, M.W - 1), CY = FMath::Clamp(TY, 0, M.H - 1);
				const double Out = FMath::Max(FMath::Max(-X, X - M.SizeX()), FMath::Max(-Y, Y - M.SizeY()));
				if (Out < 40.0 && M.IsWater(CX, CY)) { bWater = true; }
				if (!bWater && M.BackCell > 0)
				{
					const int32 BI = FMath::RoundToInt32((X - M.BackX) / M.BackCell), BJ = FMath::RoundToInt32((Y - M.BackY) / M.BackCell);
					if (BI >= 0 && BJ >= 0 && BI < M.BackW && BJ < M.BackH)
					{
						bWater = M.BackCover[BJ * M.BackW + BI] == uint8(EWbGround::Water);
					}
				}
			}
			Soft[J * N + I] = bWater ? 1.0f : 0.0f;
		}
	});
	for (TArray<int32>& Row : RowQueue) { Queue.Append(Row); }
	RowQueue.Empty();
	// The shoreline. Distance to the tile-shaped water first, then the distance field itself is
	// smoothed: its zero line rounds the 8 m steps of the tiles into a flowing bank, and a river
	// one tile wide keeps its width (blurring the mask instead would thin it away).
	TArray<uint8> Wet, Dry;
	Wet.SetNumUninitialized(N * N);
	Dry.SetNumUninitialized(N * N);
	for (int32 K = 0; K < N * N; ++K)
	{
		Wet[K] = Soft[K] > 0.5f ? 1 : 0;
		Dry[K] = Wet[K] ? 0 : 1;
	}
	TArray<float> ToWater, ToLand;
	DistanceToMask(Wet, N, ToWater);
	DistanceToMask(Dry, N, ToLand);
	ShoreSD.SetNumUninitialized(N * N);
	for (int32 K = 0; K < N * N; ++K)
	{
		const float Cells = Wet[K] ? -(ToLand[K] - 0.5f) : (ToWater[K] - 0.5f);
		ShoreSD[K] = FMath::Clamp(Cells * float(DetailCell), -48.0f, 48.0f);
	}
	const int32 Smooth = FMath::RoundToInt32(FWbTune::Get().F(TEXT("land.shore_smooth_cells"), 2.0f));
	if (bSmoothShore)
	{
		SmoothShore(Wet, N);
	}
	else if (Smooth > 0)
	{
		TArray<float> Raw = ShoreSD;
		BoxBlur(ShoreSD, N, Smooth);
		BoxBlur(ShoreSD, N, Smooth);
		BoxBlur(ShoreSD, N, Smooth);
		// vehicles-engine (quality pass): water one tile wide (a dug canal, a lock's cut, a brook) blurred away to "dry":
		// the land was not carved and the water's sheet lay under the ground (the dry canal of v0.4). In narrow water (no
		// point within a tile more than 4.5 m from its bank) a water cell keeps at least 0.6 of its own depth; wider
		// water keeps its blurred, rounded shore.
		const int32 Reach = FMath::Max(1, FMath::CeilToInt32(8.0 / DetailCell));
		const float Narrow = 4.5f / float(DetailCell) + 0.5f;   // in cells of ToLand
		TArray<int32> NarrowCell;   // water: narrow water cells (coarse cells only)
		for (int32 K = 0; K < N * N; ++K)
		{
			if (!Wet[K] || ShoreSD[K] <= Raw[K] * 0.6f) { continue; }
			const int32 I = K % N, J = K / N;
			bool bWide = false;
			for (int32 DJ = -Reach; DJ <= Reach && !bWide; ++DJ)
			for (int32 DI = -Reach; DI <= Reach; ++DI)
			{
				const int32 I2 = I + DI, J2 = J + DJ;
				if (I2 < 0 || J2 < 0 || I2 >= N || J2 >= N) { continue; }
				const int32 K2 = J2 * N + I2;
				if (Wet[K2] && ToLand[K2] > Narrow) { bWide = true; break; }
			}
			if (!bWide) { ShoreSD[K] = Raw[K] * 0.6f; if (DetailCell >= 4.0 && bNarrowBanks) { NarrowCell.Add(K); } }
		}
		// water (2026-11-16): on coarse cells (4 and 8 m, the big maps) the land beside narrow water keeps its own distance too.
		// Blurred, it lay many metres "inland" right at the water's edge, so a brook one tile wide drew as a thin sliver, and
		// what showed of it was mostly the water's sheet over banks the map keeps at the water's level (lifted since, they hid
		// it: Stanby's brook in the 1905 showcase game fell into pools and its shipyard stood in a field).
		for (const int32 K : NarrowCell)
		{
			const int32 I = K % N, J = K / N;
			static const int32 DI4[4] = { 1, -1, 0, 0 }, DJ4[4] = { 0, 0, 1, -1 };
			for (int32 D = 0; D < 4; ++D)
			{
				const int32 I2 = I + DI4[D], J2 = J + DJ4[D];
				if (I2 < 0 || J2 < 0 || I2 >= N || J2 >= N) { continue; }
				const int32 K2 = J2 * N + I2;
				if (!Wet[K2]) { ShoreSD[K2] = FMath::Min(ShoreSD[K2], Raw[K2]); }
			}
		}
	}

	// Every cell learns the surface height of its nearest water: a flood from the water tiles.
	float Lowest = 1000.0f;
	for (int32 Index : Queue) { Lowest = FMath::Min(Lowest, Level[Index]); }
	if (Queue.Num() == 0) { Lowest = 0.0f; }
	for (int32 Head = 0; Head < Queue.Num(); ++Head)
	{
		const int32 Index = Queue[Head];
		const int32 I = Index % N, J = Index / N;
		const float L = Level[Index];
		static const int32 DI[4] = { 1, -1, 0, 0 }, DJ[4] = { 0, 0, 1, -1 };
		for (int32 D = 0; D < 4; ++D)
		{
			const int32 NI = I + DI[D], NJ = J + DJ[D];
			if (NI < 0 || NJ < 0 || NI >= N || NJ >= N) { continue; }
			const int32 NIndex = NJ * N + NI;
			if (Level[NIndex] < -999.0f)
			{
				Level[NIndex] = L;
				Queue.Add(NIndex);
			}
		}
	}
	for (float& L : Level) { if (L < -999.0f) { L = Lowest; } }
	BoxBlur(Level, N, 1);
	ShoreWaterZ = MoveTemp(Level);

	// Flat ground: full weight on the tile, a soft shoulder of a few metres around it. Worked out from the
	// tiles themselves (the distance to the nearest flat tile's square), so a change to a few tiles can be
	// redone on its own (UpdateFlat).
	MarkFormations(0, 0, M.W - 1, M.H - 1);
	FlatW.SetNumZeroed(N * N);
	{
		const float Shoulder = FWbTune::Get().F(TEXT("land.flat_shoulder_m"), 6.0f);
		ParallelFor(N, [&](int32 J)
		{
			const double Y = DetailMin + (J + 0.5) * DetailCell;
			if (Y < -8.0 || Y > M.SizeY() + 8.0) { return; }
			for (int32 I = 0; I < N; ++I) { FlatW[J * N + I] = FlatAt(DetailMin + (I + 0.5) * DetailCell, Y, Shoulder); }
		});
	}
	UE_LOG(LogWb, Display, TEXT("LogWb: land masks rebuilt in %.1f ms"), (FPlatformTime::Seconds() - T0) * 1000.0);
}

float FWbLand::FlatAt(double X, double Y, float Shoulder) const
{
	const FWbMapData& M = *Map;
	const int32 TX = FMath::FloorToInt32(X / 8.0), TY = FMath::FloorToInt32(Y / 8.0);
	double Best = 1e9;
	for (int32 DY = -1; DY <= 1; ++DY)
	{
		for (int32 DX = -1; DX <= 1; ++DX)
		{
			const int32 NX = TX + DX, NY = TY + DY;
			if (!M.HasTile(NX, NY) || !M.Flat[M.TileIndex(NX, NY)]) { continue; }
			const double OX = FMath::Max3(NX * 8.0 - X, 0.0, X - (NX + 1) * 8.0), OY = FMath::Max3(NY * 8.0 - Y, 0.0, Y - (NY + 1) * 8.0);
			Best = FMath::Min(Best, FMath::Sqrt(OX * OX + OY * OY));
		}
	}
	return Best > 1e8 ? 0.0f : 1.0f - FMath::SmoothStep(0.0f, Shoulder, float(Best));
}

void FWbLand::MarkFormations(int32 X0, int32 Y0, int32 X1, int32 Y1)
{
	const FWbMapData& M = *Map;
	if (M.Formation.Num() != M.W * M.H)
	{
		NearFormation.Reset();
		return;
	}
	if (NearFormation.Num() != M.W * M.H) { NearFormation.SetNumZeroed(M.W * M.H); }
	for (int32 Y = FMath::Max(Y0 - 2, 0); Y <= FMath::Min(Y1 + 2, M.H - 1); ++Y)
	{
		for (int32 X = FMath::Max(X0 - 2, 0); X <= FMath::Min(X1 + 2, M.W - 1); ++X)
		{
			uint8 Near = 0;
			for (int32 NY = FMath::Max(Y - 2, 0); NY <= FMath::Min(Y + 2, M.H - 1) && !Near; ++NY)
			{
				for (int32 NX = FMath::Max(X - 2, 0); NX <= FMath::Min(X + 2, M.W - 1); ++NX)
				{
					if (M.Formation[M.TileIndex(NX, NY)]) { Near = 1; break; }
				}
			}
			NearFormation[M.TileIndex(X, Y)] = Near;
		}
	}
}

double FWbLand::Earthworks(double X, double Y, double Natural) const
{
	const FWbMapData& M = *Map;
	const int32 TX = FMath::FloorToInt32(X / 8.0), TY = FMath::FloorToInt32(Y / 8.0);
	if (NearFormation.Num() == 0 || !M.HasTile(TX, TY) || !NearFormation[M.TileIndex(TX, TY)]) { return Natural; }
	// The natural ground may lie no lower than a bank falling from the nearest formation's edge and no higher than
	// a cutting's side rising from it.
	const double Slope = 1.0 / 1.5;
	double Lower = -1e9, Upper = 1e9;
	for (int32 NY = FMath::Max(TY - 2, 0); NY <= FMath::Min(TY + 2, M.H - 1); ++NY)
	{
		for (int32 NX = FMath::Max(TX - 2, 0); NX <= FMath::Min(TX + 2, M.W - 1); ++NX)
		{
			const int32 I = M.TileIndex(NX, NY);
			const uint8 Form = M.Formation[I];
			if (!Form) { continue; }
			// The formation's height at the point of its tile nearest to (X, Y), from its four corners (exact for a level
			// formation, a one-metre rise, a tilt under a climbing diagonal and a half level alike).
			const double PX = FMath::Clamp(X, NX * 8.0, (NX + 1) * 8.0), PY = FMath::Clamp(Y, NY * 8.0, (NY + 1) * 8.0);
			const double U = (PX - NX * 8.0) / 8.0, V = (PY - NY * 8.0) / 8.0;
			const int32 Level = M.FormationLevel[I];
			const double C0 = wb::formation_corner_mm(Form, Level, 0) / 1000.0, C1 = wb::formation_corner_mm(Form, Level, 1) / 1000.0;
			const double C2 = wb::formation_corner_mm(Form, Level, 2) / 1000.0, C3 = wb::formation_corner_mm(Form, Level, 3) / 1000.0;
			const double F = FMath::Lerp(FMath::Lerp(C0, C1, U), FMath::Lerp(C3, C2, U), V);
			const double D = FMath::Sqrt(FMath::Square(X - PX) + FMath::Square(Y - PY));
			Lower = FMath::Max(Lower, F - D * Slope);
			Upper = FMath::Min(Upper, F + D * Slope);
		}
	}
	if (Lower > Upper) { return 0.5 * (Lower + Upper); }   // two formations at different levels side by side: half way
	return FMath::Clamp(Natural, Lower, Upper);
}

double FWbLand::DockFill(double X, double Y, double Natural) const
{
	const FWbMapData& M = *Map;
	if (M.DockWater.Num() != M.W * M.H) { return Natural; }
	static const int32 DX[4] = { 0, 1, 0, -1 }, DY[4] = { -1, 0, 1, 0 };
	const int32 TX = FMath::FloorToInt32(X / 8.0), TY = FMath::FloorToInt32(Y / 8.0);
	double Fill = -1e9;
	for (int32 NY = TY - 1; NY <= TY + 1; ++NY)
	{
		for (int32 NX = TX - 1; NX <= TX + 1; ++NX)
		{
			if (!M.IsDock(NX, NY)) { continue; }
			const int32 I = M.TileIndex(NX, NY);
			const uint8 Face = M.DockFace[I];
			// A quay's top 1.2 m over the water (a canal wharf, a river quay at ordinary water); a shipyard's 1.5 m (its slip's design).
			const double Deck = double(M.DockWater[I]) - M.WaterDrop + ((Face & 4) ? 1.5 : 1.2);
			const double Out = (X - (NX * 8.0 + 4.0)) * DX[Face & 3] + (Y - (NY * 8.0 + 4.0)) * DY[Face & 3] - 4.0;
			if (Out > 0.0) { continue; }   // in front of the wall: the water's
			const double OX = FMath::Max3(NX * 8.0 - X, 0.0, X - (NX + 1) * 8.0), OY = FMath::Max3(NY * 8.0 - Y, 0.0, Y - (NY + 1) * 8.0);
			Fill = FMath::Max(Fill, Deck - FMath::Sqrt(OX * OX + OY * OY) / 1.5);
		}
	}
	return FMath::Max(Natural, Fill);
}

void FWbLand::UpdateFlat(int32 X0, int32 Y0, int32 X1, int32 Y1)
{
	MarkFormations(X0, Y0, X1, Y1);
	MarkTownLawn(X0 - 4, Y0 - 4, X1 + 4, Y1 + 4);   // rail (the decades): a new building turns the field round it to lawn (parks item: and its yards reach 4 tiles)
	if (FlatW.Num() != DetailN * DetailN) { return; }
	const float Shoulder = FWbTune::Get().F(TEXT("land.flat_shoulder_m"), 6.0f);
	const int32 I0 = FMath::Clamp(FMath::FloorToInt32(((X0 - 1) * 8.0 - DetailMin) / DetailCell), 0, DetailN - 1);
	const int32 I1 = FMath::Clamp(FMath::CeilToInt32(((X1 + 2) * 8.0 - DetailMin) / DetailCell), 0, DetailN - 1);
	const int32 J0 = FMath::Clamp(FMath::FloorToInt32(((Y0 - 1) * 8.0 - DetailMin) / DetailCell), 0, DetailN - 1);
	const int32 J1 = FMath::Clamp(FMath::CeilToInt32(((Y1 + 2) * 8.0 - DetailMin) / DetailCell), 0, DetailN - 1);
	for (int32 J = J0; J <= J1; ++J)
	{
		for (int32 I = I0; I <= I1; ++I) { FlatW[J * DetailN + I] = FlatAt(DetailMin + (I + 0.5) * DetailCell, DetailMin + (J + 0.5) * DetailCell, Shoulder); }
	}
}

bool FWbLand::DetailSample(const TArray<float>& Raster, double X, double Y, float& Out) const
{
	const double U = (X - DetailMin) / DetailCell - 0.5, V = (Y - DetailMin) / DetailCell - 0.5;
	if (U < -0.5 || V < -0.5 || U > DetailN - 0.5 || V > DetailN - 0.5 || Raster.Num() == 0)
	{
		return false;
	}
	const double CU = FMath::Clamp(U, 0.0, double(DetailN - 1) - 1e-6), CV = FMath::Clamp(V, 0.0, double(DetailN - 1) - 1e-6);
	const int32 I = FMath::FloorToInt32(CU), J = FMath::FloorToInt32(CV);
	const float FX = float(CU - I), FY = float(CV - J);
	const float* Row0 = &Raster[J * DetailN + I];
	const float* Row1 = Row0 + DetailN;
	Out = FMath::Lerp(FMath::Lerp(Row0[0], Row0[1], FX), FMath::Lerp(Row1[0], Row1[1], FX), FY);
	return true;
}

bool FWbLand::Shore(double X, double Y, float& OutDistance, float& OutWaterZ) const
{
	return DetailSample(ShoreSD, X, Y, OutDistance) && DetailSample(ShoreWaterZ, X, Y, OutWaterZ);
}

// >>> rail (site fit): a bank inside a water tile is seen as bank
bool FWbLand::ShoreSeen(double X, double Y, float& OutDistance, float& OutWaterZ) const
{
	if (!Shore(X, Y, OutDistance, OutWaterZ)) { return false; }
	if (OutDistance < 2.0f)
	{
		// On an ordinary bank the land rises a quarter of a metre per metre from the water: the same rule
		// turned round gives a distance for land that stands above the water inside the tile-shaped shore.
		const double Above = Height(X, Y) - double(OutWaterZ);
		if (Above > 0.2) { OutDistance = FMath::Max(OutDistance, float((Above - 0.05) * 2.5)); }
	}
	return true;
}

double FWbLand::RiverBed(double WaterZ, double Out)
{
	// rail (river bed)
	return WaterZ - 0.10 - 1.5 * FMath::SmoothStep(0.0, 2.0, Out) - 0.5 * FMath::SmoothStep(2.0, 9.0, Out);
}

void FWbLand::GroundSeen(double X, double Y, uint8& OutKind, uint8& OutVar) const
{
	GroundAt(X, Y, OutKind, OutVar);
	float SD = 0.0f, WZ = 0.0f;
	if (OutKind != uint8(EWbGround::Water))
	{
		// rail (river bed): a field's edge the rounded shore puts under the water is river bed (gravel and silt), not grass.
		if (Shore(X, Y, SD, WZ) && SD < -0.4f && Height(X, Y) < double(WZ) - 0.1) { OutKind = uint8(EWbGround::Water); }
		return;
	}
	if (Shore(X, Y, SD, WZ) && Height(X, Y) > double(WZ) + 0.25) { OutKind = uint8(EWbGround::Grass); }
}
// <<< rail

float FWbLand::FlatWeight(double X, double Y) const
{
	float W = 0.0f;
	return DetailSample(FlatW, X, Y, W) ? W : 0.0f;
}

double FWbLand::SmoothMapHeight(double X, double Y) const
{
	const FWbMapData& M = *Map;
	const double U = FMath::Clamp(X / 8.0, 0.0, double(M.W)), V = FMath::Clamp(Y / 8.0, 0.0, double(M.H));
	const int32 I = FMath::Min(FMath::FloorToInt32(U), M.W - 1), J = FMath::Min(FMath::FloorToInt32(V), M.H - 1);
	double WX[4], WY[4];
	SplineWeights(U - I, WX);
	SplineWeights(V - J, WY);
	double Sum = 0.0;
	for (int32 B = 0; B < 4; ++B)
	{
		double Row = 0.0;
		for (int32 A = 0; A < 4; ++A) { Row += WX[A] * M.CornerAt(I - 1 + A, J - 1 + B); }
		Sum += WY[B] * Row;
	}
	return Sum;
}

double FWbLand::TilePlaneHeight(double X, double Y) const
{
	const FWbMapData& M = *Map;
	const double U = FMath::Clamp(X / 8.0, 0.0, double(M.W)), V = FMath::Clamp(Y / 8.0, 0.0, double(M.H));
	const int32 I = FMath::Min(FMath::FloorToInt32(U), M.W - 1), J = FMath::Min(FMath::FloorToInt32(V), M.H - 1);
	const double FX = U - I, FY = V - J;
	return FMath::Lerp(FMath::Lerp(double(M.CornerAt(I, J)), double(M.CornerAt(I + 1, J)), FX),
	                   FMath::Lerp(double(M.CornerAt(I, J + 1)), double(M.CornerAt(I + 1, J + 1)), FX), FY);
}

double FWbLand::BackdropHeight(double X, double Y) const
{
	const FWbMapData& M = *Map;
	if (M.BackCell <= 0 || M.BackW < 2 || M.BackH < 2)
	{
		return SmoothMapHeight(X, Y);
	}
	const double U = FMath::Clamp((X - M.BackX) / M.BackCell, 0.0, double(M.BackW - 1) - 1e-6);
	const double V = FMath::Clamp((Y - M.BackY) / M.BackCell, 0.0, double(M.BackH - 1) - 1e-6);
	const int32 I = FMath::FloorToInt32(U), J = FMath::FloorToInt32(V);
	double WX[4], WY[4];
	SplineWeights(U - I, WX);
	SplineWeights(V - J, WY);
	double Sum = 0.0;
	for (int32 B = 0; B < 4; ++B)
	{
		const int32 JJ = FMath::Clamp(J - 1 + B, 0, M.BackH - 1);
		double Row = 0.0;
		for (int32 A = 0; A < 4; ++A) { Row += WX[A] * M.BackHeight[JJ * M.BackW + FMath::Clamp(I - 1 + A, 0, M.BackW - 1)]; }
		Sum += WY[B] * Row;
	}
	return Sum;
}

double FWbLand::Height(double X, double Y) const
{
	const FWbMapData& M = *Map;
	// Fade of everything shore-related toward the edge of the detail region.
	const double Edge = FMath::Min(FMath::Min(X - DetailMin, DetailMin + DetailSize - X), FMath::Min(Y - DetailMin, DetailMin + DetailSize - Y));
	const double EdgeFade = FMath::Clamp(Edge / 64.0, 0.0, 1.0);
	float SD = 0.0f, WZ = 0.0f;

	if (CoreHeight)
	{
		// The simulation's surface. Its river is tile-shaped: within a few metres of the smoothed
		// shoreline the ground follows a bank profile instead, so the water's edge flows.
		double H = CoreHeight(X, Y);
		// >>> rail (site fit): made ground (FWbPad). On it and on the lane running up to it there is no river
		// bank; the land rises to the pad's level over the last metres and holds it to the structure.
		double PadHold = 0.0, PadZ = -1e9, PadRise = 0.0, PadLevel = 0.0, PadCut = 1e9;
		for (const int32 PadK : PadsNear(X, Y))   // perf-cpu: the pads of this 32 m cell, not all of them
		{
			const FWbPad& Pad = M.Pads[PadK];
			double Along = 0.0, Side = 0.0, Length = 0.0;
			if (Pad.bDeck || !PadCoords(Pad, X, Y, Along, Side, Length) || Along < -9.0 || Along > Length + (Pad.bCut ? 9.0 : 2.0) || Side > Pad.HalfWidth + 9.0) { continue; }
			if (Pad.bCut)
			{
				// A level floor; beyond it the bed climbs back at 1 in 1.5 until it meets the land as it was.
				const double Out = FMath::Max3(Side - Pad.HalfWidth, -Along, Along - Length);
				PadCut = FMath::Min(PadCut, double(Pad.Level) + FMath::Max(Out, 0.0) / 1.5);
				continue;
			}
			PadHold = FMath::Max(PadHold, (1.0 - FMath::SmoothStep(Pad.HalfWidth + 0.5, Pad.HalfWidth + 3.5, Side)) * FMath::SmoothStep(-9.0, -5.5, Along));
			// The top is level, its sides fall at 1 in 1.2, and it ends under the structure that stands on it.
			const double Fill = double(Pad.Level) - FMath::Max(Side - Pad.HalfWidth, 0.0) / 1.8 - FMath::Max(Along - Length, 0.0) * 3.0;
			if (Along >= 0.0) { PadZ = FMath::Max(PadZ, Fill); }
			else if (Fill > PadLevel || PadRise <= 0.0) { PadRise = FMath::SmoothStep(-4.0, 0.0, Along); PadLevel = Fill; }
		}
		// <<< rail
		const bool bShore = EdgeFade > 0.0 && Shore(X, Y, SD, WZ);   // rail (river bed)
		if (bShore && FMath::Abs(SD) < 5.5f)
		{
			const double W = (1.0 - FMath::SmoothStep(1.2, 5.5, double(FMath::Abs(SD)))) * (1.0 - FlatWeight(X, Y)) * EdgeFade * (1.0 - PadHold);   // rail: PadHold
			const double Profile = WZ - 0.10 + (SD > 0.0f ? SD * 0.26 : SD * 0.34);
			H = FMath::Lerp(H, Profile, W);
		}
		// >>> rail (river bed): under the drawn water the ground never comes back up. The simulation's surface is
		// tile-shaped, so a few metres out from a rounded shore it is still the land of the bank's corners, and
		// it rose there as a row of grassy humps just under the surface (the "brown eggs"). The bed falls away
		// from the bank: 0.85 m down a metre out, 1.6 m at two, 2.1 m in mid-stream.
		if (bShore && SD < 0.0f)
		{
			const double W = (1.0 - FlatWeight(X, Y)) * EdgeFade * (1.0 - PadHold);
			H = FMath::Lerp(H, FMath::Min(H, RiverBed(WZ, -double(SD))), W);
		}
		// The water's sheet is drawn up to 7 m past the shoreline (WbTerrain; a cell of it when any corner is that near, so
		// up to a cell's diagonal further), flat at the water's level. Land the core keeps at exactly that level or below
		// (a beach, a street or a yard on the waterside, 302 road tiles in the 1972 showcase game) lay at or under the
		// sheet: the water showed through it in blotches, and cars on a waterfront street drove through the water. Dry land
		// rises out of the water as the bank profile above does (1 in 4) to 30 cm over it; past the sheet's reach it lets
		// go (the nearest water of a far field may lie high).
		const double Reach = 7.0 + DetailCell * 1.42;
		// (never on a tile the map has as water: under a road bridge the made ground takes the brook out of the shore's mask)
		if (bDryLift && bShore && SD > 0.0f && double(SD) < Reach + 6.0 && !M.IsWater(FMath::FloorToInt32(X / 8.0), FMath::FloorToInt32(Y / 8.0)))
		{
			const double Hold = EdgeFade * (1.0 - FMath::SmoothStep(Reach, Reach + 6.0, double(SD)));
			// On built ground (a street, a yard: flat tiles) it starts at the waterline; on open ground 2.5 m in, so a brook
			// drawn on coarse cells keeps its width between banks that the map has at the water's own level.
			const double Start = FMath::Lerp(2.5, 0.38, double(FlatWeight(X, Y)));
			H = FMath::Lerp(H, FMath::Max(H, double(WZ) + FMath::Min(0.26 * (double(SD) - Start), 0.30)), Hold);
		}
		// water (night 5): the simulation's surface is tile-shaped by the water too: a water tile's
		// corners are dug below its surface, so a few metres up from the smoothed shore the land still fell to the water in
		// 8 m steps (dark facets above a straight bank). On open ground near the water the land stands at least on the bank's
		// own profile (1 in 4 from the waterline) up to 0.9 m over the water, the height of a natural bank; higher land keeps
		// its own height, built ground and made ground are left alone.
		if (bSmoothShore && bShore && SD > 0.0f && double(SD) < 14.0)
		{
			const double Keep = EdgeFade * (1.0 - double(FlatWeight(X, Y))) * (1.0 - PadHold) * (1.0 - FMath::SmoothStep(10.0, 14.0, double(SD)));
			const double Bank = double(WZ) + FMath::Min(-0.10 + 0.26 * double(SD), 0.90);
			if (Keep > 0.0 && Bank > H) { H = FMath::Lerp(H, Bank, Keep); }
		}
		if (PadRise > 0.0) { H = FMath::Max(H, FMath::Lerp(H, PadLevel, PadRise)); }   // rail
		return DockFill(X, Y, Earthworks(X, Y, FMath::Min(FMath::Max(H, PadZ), PadCut)));   // rail; water: DockFill
	}

	const double DX = FMath::Max3(0.0, -X, X - M.SizeX()), DY = FMath::Max3(0.0, -Y, Y - M.SizeY());
	const double Out = FMath::Sqrt(DX * DX + DY * DY);
	double H = 0.0;
	const double Blend = 96.0;
	if (Out < Blend || M.BackCell <= 0)
	{
		H = SmoothMapHeight(X, Y);
		const float Flat = Out <= 0.0 ? FlatWeight(X, Y) : 0.0f;
		if (Flat > 0.0f)
		{
			H = FMath::Lerp(H, TilePlaneHeight(X, Y), double(Flat));
		}
	}
	if (Out > 0.0 && M.BackCell > 0)
	{
		const double T = FMath::SmoothStep(0.0, Blend, Out);
		H = FMath::Lerp(H, BackdropHeight(X, Y), T);
	}
	// Water: a bed below the surface, a bank rising out of it, blended back into the land.
	const double Bank = 6.5;
	if (Shore(X, Y, SD, WZ) && SD < Bank)
	{
		const double Bed = SD <= 0.0f ? RiverBed(WZ, -double(SD)) : WZ - 0.10 + SD * 0.21;   // rail (river bed): falls fast from the bank
		const double K = FMath::SmoothStep(0.8, Bank, double(SD));
		const double Carved = FMath::Lerp(Bed, FMath::Max(H, Bed), K);
		H = FMath::Lerp(H, Carved, EdgeFade);
	}
	return H;
}

void FWbLand::GroundAt(double X, double Y, uint8& OutKind, uint8& OutVar) const
{
	const FWbMapData& M = *Map;
	const int32 TX = FMath::FloorToInt32(X / 8.0), TY = FMath::FloorToInt32(Y / 8.0);
	if (M.HasTile(TX, TY))
	{
		OutKind = M.Ground[M.TileIndex(TX, TY)];
		OutVar = M.GroundVar[M.TileIndex(TX, TY)];
		OutKind = YardGround(TX, TY, OutKind);   // rail (the decades): the town's yards
		// rail (site fit): made ground carries its lane
		for (const int32 PadK : PadsNear(X, Y))   // perf-cpu
		{
			const FWbPad& Pad = M.Pads[PadK];
			double Along = 0.0, Side = 0.0, Length = 0.0;
			if (!Pad.bCut && PadCoords(Pad, X, Y, Along, Side, Length) && Along > -0.5 && Along < Length + 0.5 && Side < Pad.HalfWidth + (Pad.bDeck ? 0.0 : 1.0)) { OutKind = Pad.Kind; OutVar = 0; }
		}
		return;
	}
	OutKind = uint8(EWbGround::Grass);
	OutVar = 0;
	if (M.BackCell > 0)
	{
		const int32 BI = FMath::Clamp(FMath::RoundToInt32((X - M.BackX) / M.BackCell), 0, M.BackW - 1);
		const int32 BJ = FMath::Clamp(FMath::RoundToInt32((Y - M.BackY) / M.BackCell), 0, M.BackH - 1);
		OutKind = M.BackCover[BJ * M.BackW + BI];
		// A tone and a row direction per patch of backdrop, so distant fields differ too.
		const uint32 Hash = HashCombineFast(GetTypeHash(FMath::FloorToInt32(X / 96.0)), GetTypeHash(FMath::FloorToInt32(Y / 80.0)));
		OutVar = uint8((Hash & 1u) | (((Hash >> 4) & 15u) << 4));
	}
}
