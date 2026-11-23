#include "WbLand.h"
#include "WbAssets.h"
#include "WbCover.h"
#include "WbCommon.h"
#include "WbGame.h"
#include "WbTune.h"
#include "WbBuildFx.h"   // r1b game helper: the land's raise and lower easing (see the marked lines below)

#include "Components/InstancedStaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

namespace
{
	// Colours as the shader reads them (linear, 0..1). Grass, a drier grass on slopes, the sand of the shore, the
	// stone of retaining walls, the earth of the map's edge.
	const FLinearColor Grass(0.118f, 0.205f, 0.052f);
	const FLinearColor GrassSlope(0.140f, 0.200f, 0.062f);
	const FLinearColor Sand(0.42f, 0.36f, 0.22f);
	const FLinearColor WallStone(0.30f, 0.27f, 0.22f);
	const FLinearColor EdgeEarth(0.16f, 0.12f, 0.08f);

	FColor Enc(const FLinearColor& C, float A) { return FColor(uint8(FMath::Clamp(C.R, 0.f, 1.f) * 255.f + 0.5f), uint8(FMath::Clamp(C.G, 0.f, 1.f) * 255.f + 0.5f), uint8(FMath::Clamp(C.B, 0.f, 1.f) * 255.f + 0.5f), uint8(A * 255.f + 0.5f)); }

	/** True: split along SW-NE; false: along SE-NW. The diagonal whose ends differ least (a lone raised or lowered
	 *  corner stays alone on its triangle); a tie goes to the higher pair (a ridge). h: SW, SE, NW, NE. */
	bool SplitSwNe(const int32 h[4])
	{
		const int32 A = FMath::Abs(h[0] - h[3]), B = FMath::Abs(h[1] - h[2]);
		if (A != B) { return A < B; }
		return h[0] + h[3] >= h[1] + h[2];
	}

	/** Height on a tile at local (u, v) in 0..1 from the drawn corners. */
	double TileHeight(const int32 h[4], double u, double v)
	{
		if (SplitSwNe(h))
		{
			// triangles SW-SE-NE (below the diagonal, u >= v) and SW-NE-NW
			if (u >= v) { return h[0] + (h[1] - h[0]) * u + (h[3] - h[1]) * v; }
			return h[0] + (h[3] - h[2]) * u + (h[2] - h[0]) * v;
		}
		// triangles SW-SE-NW (u + v <= 1) and SE-NE-NW
		if (u + v <= 1.0) { return h[0] + (h[1] - h[0]) * u + (h[2] - h[0]) * v; }
		return h[3] + (h[3] - h[2]) * (u - 1.0) + (h[3] - h[1]) * (v - 1.0);
	}

}

AWbLand::AWbLand()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

namespace { bool GArtWater = false; }

// The art's water sits at level 0 (the notes of step 1a-assets); the game's own plain water a little above, so the shore
// slopes cut a clean line.
double AWbLand::WaterLevel() { return FWbTune::Get().F(TEXT("water.level"), GArtWater ? 0.0f : 0.08f); }

void AWbLand::Init(UWbGame* InGame)
{
	Game = InGame;
	LandMid = UMaterialInstanceDynamic::Create(Game->Assets().LandMaterial(), this);
	FWbAssets& A = Game->Assets();
	// The art's instances MI_Land / MI_Water, else their masters (an import without the instances).
	ArtLand = A.ArtMaterial(TEXT("Land"));
	if (!ArtLand) { ArtLand = A.ArtMaterial(TEXT("TileLand")); }
	ArtWater = A.ArtMaterial(TEXT("Water"));
	if (!ArtWater) { ArtWater = A.ArtMaterial(TEXT("TileWater")); }
	ArtWall = A.ArtMaterial(TEXT("StoneWall"));
	// look pass 2: trees and ground cover drawn by AWbCover; the land's and the water's materials with the land.mat.* and
	// water.mat.* tune overrides (look-c: live)
	FActorSpawnParameters Sp;
	Sp.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Cover = GetWorld()->SpawnActor<AWbCover>(Sp);
	Cover->Init(Game, this);
	ArtLand = Cover->Tuned(ArtLand, TEXT("land.mat."));
	ArtWater = Cover->Tuned(ArtWater, TEXT("water.mat."));
	GArtWater = ArtWater != nullptr;
	GridMid = UMaterialInstanceDynamic::Create(A.GhostMaterial(), this);
	GridMid->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.02f, 0.03f, 0.02f));
	GridMid->SetScalarParameterValue(TEXT("Opacity"), FWbTune::Get().F(TEXT("grid.opacity"), 0.28f));
	UE_LOG(LogWb, Display, TEXT("LogWb: land drawn with %s, water %s, walls %s"), ArtLand ? TEXT("the art's MI_Land") : TEXT("M_WbLand"),
		ArtWater ? TEXT("the art's MI_Water") : TEXT("M_WbWater"), ArtWall ? TEXT("the art's MI_StoneWall") : TEXT("vertex colours"));
}

int32 AWbLand::Point(int32 X, int32 Y) const
{
	return Game->Core().point(FMath::Clamp(X, 0, W), FMath::Clamp(Y, 0, H));
}

void AWbLand::DrawnCorners(int32 X, int32 Y, int32 Out[4]) const
{
	Out[0] = Point(X, Y); Out[1] = Point(X + 1, Y); Out[2] = Point(X, Y + 1); Out[3] = Point(X + 1, Y + 1);
	if (X < 0 || Y < 0 || X >= W || Y >= H) { return; }
	const wbg::Tile T = Game->Core().tile(X, Y);
	// Bridge heads and tunnel mouths keep their natural ground: the kit's heads stand on it with their own walls, and
	// the kit's mouth tile is the whole tile (its land is not drawn here: BuildChunk skips it).
	// playtest (2026-11-22): a head the land could not carry stands on a foundation (TTD): the land under it is drawn at
	// the head's own shape, flat under a ramp head, an incline under a level head, closed by the foundation's banks
	if (T.bridge_head && T.foundation)
	{
		const wbg::BridgeView B = Game->Core().bridge_view(T.structure);
		for (int32 i = 0; i < 2; ++i)
		{
			const wbg::BridgeHeadView& Hd = B.heads[i];
			if (Hd.x != X || Hd.y != Y) { continue; }
			const int32 Top = FMath::RoundToInt32(Hd.z_outer);
			// the outer edge's corners: W (0, 2) or S (0, 1) for the first head, E (1, 3) or N (2, 3) for the second
			const bool bX = B.axis == 0;
			const int32 O0 = i == 0 ? 0 : (bX ? 1 : 2), O1 = i == 0 ? (bX ? 2 : 1) : 3;
			for (int32 k = 0; k < 4; ++k) { Out[k] = FMath::Max(Out[k], (k == O0 || k == O1 || Hd.ramp) ? Top : Top - 1); }
		}
		return;
	}
	if (T.tunnel_mouth || T.bridge_head) { return; }
	if (T.pieces == 0) { return; }
	// Track: each piece lies on its two edges at the edges' heights (the higher corner of each edge); the corners of
	// those edges are raised to it. What is raised stands on a foundation, closed by walls.
	static const int32 EdgeCorners[4][2] = { { 0, 2 }, { 1, 3 }, { 0, 1 }, { 2, 3 } };   // W, E, S, N
	static const int32 PieceEdges[6][2] = { { 0, 1 }, { 2, 3 }, { 2, 0 }, { 2, 1 }, { 0, 3 }, { 1, 3 } };   // WE, SN, SW, SE, NW, NE
	const int32 Nat[4] = { Out[0], Out[1], Out[2], Out[3] };
	for (int32 p = 0; p < 6; ++p)
	{
		if (!(T.pieces & (1 << p))) { continue; }
		for (int32 e = 0; e < 2; ++e)
		{
			const int32* C = EdgeCorners[PieceEdges[p][e]];
			const int32 He = FMath::Max(Nat[C[0]], Nat[C[1]]);
			Out[C[0]] = FMath::Max(Out[C[0]], He);
			Out[C[1]] = FMath::Max(Out[C[1]], He);
		}
	}
}

double AWbLand::GroundLevel(double X, double Y) const
{
	const int32 Tx = FMath::Clamp(FMath::FloorToInt32(X), 0, FMath::Max(W - 1, 0)), Ty = FMath::Clamp(FMath::FloorToInt32(Y), 0, FMath::Max(H - 1, 0));
	const int32 h[4] = { Point(Tx, Ty), Point(Tx + 1, Ty), Point(Tx, Ty + 1), Point(Tx + 1, Ty + 1) };
	return TileHeight(h, FMath::Clamp(X - Tx, 0.0, 1.0), FMath::Clamp(Y - Ty, 0.0, 1.0));
}

double AWbLand::SurfaceLevel(double X, double Y) const
{
	if (W <= 0) { return 0.0; }
	const int32 Tx = FMath::Clamp(FMath::FloorToInt32(X), 0, W - 1), Ty = FMath::Clamp(FMath::FloorToInt32(Y), 0, H - 1);
	int32 h[4];
	DrawnCorners(Tx, Ty, h);
	const double G = TileHeight(h, FMath::Clamp(X - Tx, 0.0, 1.0), FMath::Clamp(Y - Ty, 0.0, 1.0));
	return FMath::Max(G, WaterLevel());
}

bool AWbLand::Trace(const FVector& O, const FVector& D, FVector& OutHit) const
{
	if (W <= 0 || D.Z > -1e-5) { return false; }
	// From where the ray comes down through the highest possible land to where it reaches below the lowest.
	const double Top = (15.5) * Wb::LevelUU, Bottom = -0.5 * Wb::LevelUU;
	double T0 = FMath::Max(0.0, (Top - O.Z) / D.Z), T1 = (Bottom - O.Z) / D.Z;
	if (T1 <= T0) { return false; }
	const double Horizontal = FMath::Max(FVector2D(D.X, D.Y).Size(), 1e-6);
	const double Step = (Wb::TileUU * 0.2) / Horizontal;
	auto Below = [&](double T)
	{
		const FVector P = O + D * T;
		const FVector M = Wb::ToMap(P);
		return M.Z <= SurfaceLevel(M.X, M.Y);
	};
	double Prev = T0;
	for (double T = T0; T <= T1 + Step; T += Step)
	{
		const double Tc = FMath::Min(T, T1);
		if (Below(Tc))
		{
			double A = Prev, B = Tc;
			for (int32 i = 0; i < 20; ++i) { const double M = 0.5 * (A + B); if (Below(M)) { B = M; } else { A = M; } }
			OutHit = O + D * B;
			const FVector M = Wb::ToMap(OutHit);
			return M.X >= 0.0 && M.Y >= 0.0 && M.X <= W && M.Y <= H;
		}
		Prev = Tc;
	}
	return false;
}

void AWbLand::SetGrid(bool bOn)
{
	if (bGrid == bOn) { return; }
	bGrid = bOn;
	// The grid is its own faint band along every tile edge (the art's land material has no grid of its own).
	for (int32 Cy = 0; Cy < ChunksY; ++Cy) { for (int32 Cx = 0; Cx < ChunksX; ++Cx) { BuildChunk(Cx, Cy); } }
}

void AWbLand::RebuildAll()
{
	for (UProceduralMeshComponent* C : Chunks) { if (C) { C->DestroyComponent(); } }
	Chunks.Reset();
	W = Game->Core().width();
	H = Game->Core().height();
	ChunksX = (W + Chunk - 1) / Chunk;
	ChunksY = (H + Chunk - 1) / Chunk;
	TreeBlocksX = (W + TreeBlock - 1) / TreeBlock;
	TreeBlocksY = (H + TreeBlock - 1) / TreeBlock;
	Chunks.SetNum(ChunksX * ChunksY);
	const double T0 = FPlatformTime::Seconds();
	for (int32 Cy = 0; Cy < ChunksY; ++Cy) { for (int32 Cx = 0; Cx < ChunksX; ++Cx) { BuildChunk(Cx, Cy); } }
	Cover->RebuildAll();
	UE_LOG(LogWb, Display, TEXT("LogWb: land %d x %d drawn in %.1f ms (%d chunks)"), W, H, (FPlatformTime::Seconds() - T0) * 1000.0, Chunks.Num());
}

void AWbLand::Rebuild(const TArray<FIntPoint>& Tiles)
{
	TSet<int32> ChunkSet, TreeSet;
	for (const FIntPoint& T : Tiles)
	{
		// The tile's own chunk, and a neighbour's when the tile is on a chunk's edge (its walls are drawn there).
		for (const FIntPoint& D : { FIntPoint(0, 0), FIntPoint(-1, 0), FIntPoint(1, 0), FIntPoint(0, -1), FIntPoint(0, 1) })
		{
			const int32 X = T.X + D.X, Y = T.Y + D.Y;
			if (X < 0 || Y < 0 || X >= W || Y >= H) { continue; }
			ChunkSet.Add((Y / Chunk) * ChunksX + X / Chunk);
			TreeSet.Add((Y / TreeBlock) * TreeBlocksX + X / TreeBlock);     // the cover reads its neighbours (wood edges)
		}
		if (T.X >= 0 && T.Y >= 0 && T.X < W && T.Y < H) { TreeSet.Add((T.Y / TreeBlock) * TreeBlocksX + T.X / TreeBlock); }
	}
	for (int32 C : ChunkSet) { BuildChunk(C % ChunksX, C / ChunksX); }
	for (int32 B : TreeSet) { BuildTrees(B % TreeBlocksX, B / TreeBlocksX); }
}

// ---- r1b game helper, build animation: the land chunks of some tiles, every frame while their points ease ----
void AWbLand::RebuildGround(const TArray<FIntPoint>& Tiles)
{
	TSet<int32> ChunkSet;
	for (const FIntPoint& T : Tiles)
	{
		if (T.X < 0 || T.Y < 0 || T.X >= W || T.Y >= H) { continue; }
		ChunkSet.Add((T.Y / Chunk) * ChunksX + T.X / Chunk);
	}
	for (int32 C : ChunkSet) { BuildChunk(C % ChunksX, C / ChunksX); }
}
// ---- end r1b game helper ----

void AWbLand::BuildChunk(int32 Cx, int32 Cy)
{
	TArray<FVector> Pos, WPos;
	TArray<FVector> Nrm, WNrm;
	TArray<FVector2D> Uv, WUv;
	TArray<FColor> Col, WCol;
	TArray<int32> Idx, WIdx;
	TArray<FProcMeshTangent> Tan;
	TArray<FVector> XPos, XNrm, GPos, GNrm;
	TArray<FVector2D> XUv, GUv;
	TArray<FColor> XCol, GCol;
	TArray<int32> XIdx, GIdx;
	const double L = Wb::LevelUU, Ts = Wb::TileUU;
	const double WaterZ = WaterLevel() * L;
	// ---- r1b game helper, build animation: a grid point that just moved eases to its new height (AWbBuildFx) ----
	auto P3 = [&](double X, double Y, double Lv) { return FVector(X * Ts, -Y * Ts, (Lv + AWbBuildFx::LandEase(FMath::RoundToInt32(X), FMath::RoundToInt32(Y))) * L); };
	// A triangle in map terms (counter-clockwise seen from above in map axes = clockwise in Unreal's, which Unreal
	// draws as the front: see FWbKit::Tri). Corners in Unreal space; colours per corner.
	// Shading normals (art helper): the slopes keep TTD's flat facets in shape, but their light is softened towards
	// the height field's normal at each grid point, so a tile's two triangles and its neighbours do not read as
	// separate facets (land.smooth 0 = hard facets, 1 = fully rounded light).
	const double Smooth = FMath::Clamp(double(FWbTune::Get().F(TEXT("land.smooth"), 0.7f)), 0.0, 1.0);
	auto Soft = [&](const FVector& V, const FVector& Face)
	{
		if (Smooth <= 0.0) { return Face; }
		const int32 Gx = FMath::RoundToInt(V.X / Ts), Gy = FMath::RoundToInt(-V.Y / Ts);
		const double Gdx = (Point(Gx + 1, Gy) - Point(Gx - 1, Gy)) * L / (2.0 * Ts);
		const double Gdy = (Point(Gx, Gy + 1) - Point(Gx, Gy - 1)) * L / (2.0 * Ts);
		const FVector Hn = FVector(-Gdx, Gdy, 1.0).GetSafeNormal();
		return FMath::Lerp(Face, Hn, Smooth).GetSafeNormal();
	};
	// ---- day nature-look: the land's form at each grid point for the land material (UV1.x): the mean of the eight
	// points round it minus its own, in levels (over 0 a hollow or a slope's foot, under 0 a crest or a slope's brow) ----
	TArray<FVector2D> Uv1;
	auto Curv = [&](const FVector& V)
	{
		const int32 Gx = FMath::RoundToInt(V.X / Ts), Gy = FMath::RoundToInt(-V.Y / Ts);
		int32 Sum = 0;
		for (int32 Dy = -1; Dy <= 1; ++Dy) { for (int32 Dx = -1; Dx <= 1; ++Dx) { Sum += Point(Gx + Dx, Gy + Dy); } }
		return FVector2D((Sum - 9 * Point(Gx, Gy)) / 8.0, 0.0);
	};
	// ---- end day nature-look ----
	auto Tri = [&](const FVector& A, const FVector& B, const FVector& C, const FColor& Ca, const FColor& Cb, const FColor& Cc)
	{
		FVector N = FVector::CrossProduct(B - A, C - A);
		// Unreal's front face: (b - a) x (c - a) along the outward normal. A map-counter-clockwise triangle is
		// clockwise in Unreal's mirrored axes, so its cross product points down: turn it round.
		// Unreal's front face has (b - a) x (c - a) pointing down for a surface that faces up.
		FVector Bb = B, Cc2 = C;
		FColor Cb2 = Cb, Cc3 = Cc;
		if (N.Z > 0.0) { Swap(Bb, Cc2); Swap(Cb2, Cc3); } else { N = -N; }
		N.Normalize();
		const int32 Base = Pos.Num();
		Pos.Append({ A, Bb, Cc2 });
		Nrm.Append({ Soft(A, N), Soft(Bb, N), Soft(Cc2, N) });
		Uv.Append({ FVector2D(A.X / Ts, A.Y / Ts), FVector2D(Bb.X / Ts, Bb.Y / Ts), FVector2D(Cc2.X / Ts, Cc2.Y / Ts) });
		Col.Append({ Ca, Cb2, Cc3 });
		Uv1.Append({ Curv(A), Curv(Bb), Curv(Cc2) });   // day nature-look
		Idx.Append({ Base, Base + 1, Base + 2 });
	};
	// A wall quad: top edge A-B, bottom edge D-C (D under A, C under B), facing Out (horizontal). Retaining walls go
	// to the walls section (the art's stone); the map's edge to the land (the art's land shows its bank there).
	auto Wall = [&](const FVector& A, const FVector& B, const FVector& C, const FVector& D, const FVector& Out, const FColor& Cw, bool bStone, double BankBatter = 0.0,
		FVector* FootA = nullptr, FVector* FootB = nullptr)
	{
		TArray<FVector>& P = bStone ? XPos : Pos; TArray<FVector>& Nn = bStone ? XNrm : Nrm; TArray<FVector2D>& U = bStone ? XUv : Uv;
		TArray<FColor>& Cl = bStone ? XCol : Col; TArray<int32>& I = bStone ? XIdx : Idx;
		const int32 Base = P.Num();
		// Foundations (art helper): a battered retaining wall, its foot stepped out by part of its height, so it catches
		// the sky's light and reads as a low wall instead of a dark slab. The map's edge stays plumb.
		// land adjusts (day 2026-11-22): a foundation that remains is a grassy bank in the land's own material (BankBatter).
		const double Batter = bStone ? FWbTune::Get().F(TEXT("wall.batter"), 0.35f) : BankBatter;
		const FVector O = Out.GetSafeNormal();
		const FVector Cb = C + O * Batter * FMath::Max(0.0, B.Z - C.Z), Db = D + O * Batter * FMath::Max(0.0, A.Z - D.Z);
		if (FootA) { *FootA = Db; }
		if (FootB) { *FootB = Cb; }
		P.Append({ A, B, Cb, Db });
		if (!bStone) { Uv1.Append({ FVector2D::ZeroVector, FVector2D::ZeroVector, FVector2D::ZeroVector, FVector2D::ZeroVector }); }   // day nature-look
		const FVector N = (O + FVector::UpVector * Batter).GetSafeNormal();
		Nn.Append({ N, N, N, N });
		U.Append({ FVector2D(0, 0), FVector2D(1, 0), FVector2D(1, 1), FVector2D(0, 1) });
		Cl.Append({ Cw, Cw, Cw, Cw });
		// Orient so (b - a) x (c - a) points against Out (Unreal's front face).
		// land adjusts (day 2026-11-22): each triangle on its own. A wedge (a wall of no height at one end) has a zero-area
		// triangle; deciding both from (B - A) x (C - A) wound the wedges whose zero end is at B backwards: his "black
		// wedge" (2026-11-22) was a foundation wall seen from behind.
		const FVector Q[4] = { A, B, Cb, Db };
		auto Face = [&](int32 I0, int32 I1, int32 I2)
		{
			const FVector X = FVector::CrossProduct(Q[I1] - Q[I0], Q[I2] - Q[I0]);
			if (X.SizeSquared() < 1e-6) { return; }   // the wedge's empty half
			if (FVector::DotProduct(X, N) < 0.0) { I.Append({ Base + I0, Base + I1, Base + I2 }); }
			else { I.Append({ Base + I0, Base + I2, Base + I1 }); }
		};
		Face(0, 1, 2);
		Face(0, 2, 3);
	};
	// The grid (G): a thin band along a tile edge, a little above the drawn land.
	const double GridW = FWbTune::Get().F(TEXT("grid.width_cm"), 9.0f);
	auto GridLine = [&](const FVector& A0, const FVector& B0)
	{
		const FVector A = A0 + FVector(0, 0, 4.0), B = B0 + FVector(0, 0, 4.0);
		const FVector Side = FVector::CrossProduct((B - A).GetSafeNormal(), FVector::UpVector).GetSafeNormal() * (GridW * 0.5);
		const FVector Q[4] = { A - Side, B - Side, B + Side, A + Side };
		FVector N = FVector::CrossProduct(Q[1] - Q[0], Q[2] - Q[0]);
		const int32 Base = GPos.Num();
		GPos.Append({ Q[0], Q[1], Q[2], Q[3] });
		GNrm.Append({ FVector::UpVector, FVector::UpVector, FVector::UpVector, FVector::UpVector });
		GUv.Append({ FVector2D(0, 0), FVector2D(1, 0), FVector2D(1, 1), FVector2D(0, 1) });
		GCol.Append({ FColor::White, FColor::White, FColor::White, FColor::White });
		if (N.Z > 0.0) { GIdx.Append({ Base, Base + 2, Base + 1, Base, Base + 3, Base + 2 }); }
		else { GIdx.Append({ Base, Base + 1, Base + 2, Base, Base + 2, Base + 3 }); }
	};
	const FColor WallCol = Enc(WallStone, 0.0f), EdgeCol = Enc(EdgeEarth, 0.0f);
	const int32 X0 = Cx * Chunk, Y0 = Cy * Chunk, X1 = FMath::Min(X0 + Chunk, W), Y1 = FMath::Min(Y0 + Chunk, H);
	for (int32 Y = Y0; Y < Y1; ++Y)
	{
		for (int32 X = X0; X < X1; ++X)
		{
			int32 h[4];
			DrawnCorners(X, Y, h);
			const wbg::Tile T = Game->Core().tile(X, Y);
			const FVector Sw = P3(X, Y, h[0]), Se = P3(X + 1, Y, h[1]), Nw = P3(X, Y + 1, h[2]), Ne = P3(X + 1, Y + 1, h[3]);
			const bool bFlat = h[0] == h[1] && h[1] == h[2] && h[2] == h[3];
			auto CornerCol = [&](int32 Lv, int32 Px, int32 Py)
			{
				// Sand where the land meets the water (level 0 at the shore), grass elsewhere; slopes a little drier.
				const bool bSand = Lv == 0 && (T.shore || T.water);
				// flora-2: the art's land material reads the flower drifts, the long grass and the wood from the colour
				if (ArtLand) { return AWbCover::GroundCode(Game, Px, Py, bSand); }
				if (bSand) { return Enc(Sand, 0.6f); }
				// look pass 2: the wood's density in the blue (0.3 + 0.7 x density) for the art's wood floor
				FLinearColor G = bFlat ? Grass : GrassSlope;
				const float Wood = AWbCover::WoodAt(Game, Px, Py);
				if (Wood > 0.02f) { G.B = 0.3f + 0.7f * Wood; }
				return Enc(G, 1.0f);
			};
			const FColor C0 = CornerCol(h[0], X, Y), C1 = CornerCol(h[1], X + 1, Y), C2 = CornerCol(h[2], X, Y + 1), C3 = CornerCol(h[3], X + 1, Y + 1);
			if (bGrid)
			{
				auto Wz = [&](const FVector& V) { return FVector(V.X, V.Y, FMath::Max(V.Z, WaterZ)); };
				GridLine(Wz(Sw), Wz(Se));
				GridLine(Wz(Sw), Wz(Nw));
				if (X == W - 1) { GridLine(Wz(Se), Wz(Ne)); }
				if (Y == H - 1) { GridLine(Wz(Nw), Wz(Ne)); }
			}
			// The kit's tunnel mouth tile brings its own ground; world-game: a river tile's channel is drawn by AWbWorld.
			if (T.tunnel_mouth || T.river) { continue; }
			if (SplitSwNe(h)) { Tri(Sw, Se, Ne, C0, C1, C3); Tri(Sw, Ne, Nw, C0, C3, C2); }
			else { Tri(Sw, Se, Nw, C0, C1, C2); Tri(Se, Ne, Nw, C1, C3, C2); }
			// Walls on the four edges where this tile stands above its neighbour (or the map's edge).
			struct FEdge { int32 A, B; FIntPoint N; int32 NA, NB; FVector Out; };
			const FEdge Edges[4] = {
				{ 0, 2, FIntPoint(X - 1, Y), 1, 3, FVector(-1, 0, 0) },   // W: my SW, NW against the west tile's SE, NE
				{ 1, 3, FIntPoint(X + 1, Y), 0, 2, FVector(1, 0, 0) },    // E
				{ 0, 1, FIntPoint(X, Y - 1), 2, 3, FVector(0, 1, 0) },    // S (map south is Unreal +Y)
				{ 2, 3, FIntPoint(X, Y + 1), 0, 1, FVector(0, -1, 0) },   // N
			};
			const FVector Cs[4] = { Sw, Se, Nw, Ne };
			// land adjusts: where two battered walls meet at a raised corner their feet part and left a hole down to the
			// sky below the land (the black kite at Barrek, 2026-11-22): the feet at each corner, for a cap
			FVector Feet[4][2];
			int32 NFeet[4] = { 0, 0, 0, 0 };
			bool bCapStone = false;
			const FColor TopCol[4] = { C0, C1, C2, C3 };
			for (const FEdge& E : Edges)
			{
				const bool bOutside = E.N.X < 0 || E.N.Y < 0 || E.N.X >= W || E.N.Y >= H;
				int32 Nh[4] = { -2, -2, -2, -2 };
				if (!bOutside) { DrawnCorners(E.N.X, E.N.Y, Nh); }
				const int32 Ba = bOutside ? -2 : Nh[E.NA], Bb = bOutside ? -2 : Nh[E.NB];
				if (h[E.A] <= Ba && h[E.B] <= Bb) { continue; }
				const FVector A = Cs[E.A], B = Cs[E.B];
				const FVector D(A.X, A.Y, FMath::Min<double>(Ba, h[E.A]) * L), C(B.X, B.Y, FMath::Min<double>(Bb, h[E.B]) * L);
				// land adjusts: a foundation's side is a neat grassy bank in the land's material, lit like the land (it was a
				// stone wall that read as a black wedge with a bare tan face); found.bank 0 brings the stone wall back
				const bool bBank = !bOutside && ArtLand && FWbTune::Get().F(TEXT("found.bank"), 1.0f) > 0.5f;
				FVector Fa, Fb;
				if (bBank) { Wall(A, B, C, D, E.Out, TopCol[E.A], false, FWbTune::Get().F(TEXT("found.bank_batter"), 0.9f), &Fa, &Fb); }
				else { Wall(A, B, C, D, E.Out, bOutside ? EdgeCol : WallCol, !bOutside || !ArtLand, 0.0, &Fa, &Fb); }
				if (bOutside) { continue; }
				bCapStone = !bBank;
				if (A.Z > D.Z + 1.0 && NFeet[E.A] < 2) { Feet[E.A][NFeet[E.A]++] = Fa; }
				if (B.Z > C.Z + 1.0 && NFeet[E.B] < 2) { Feet[E.B][NFeet[E.B]++] = Fb; }
			}
			// the caps: a triangle from the raised corner down to the two feet, sloping outward like the walls
			for (int32 k = 0; k < 4; ++k)
			{
				if (NFeet[k] != 2) { continue; }
				const FVector Top = Cs[k], F0 = Feet[k][0], F1 = Feet[k][1];
				const FVector Xc = FVector::CrossProduct(F0 - Top, F1 - Top);
				if (Xc.SizeSquared() < 1e-3) { continue; }   // plumb walls meet: no gap
				FVector Hd = (F0 + F1) * 0.5 - Top;
				Hd.Z = 0.0;
				const FVector N = (Hd.GetSafeNormal() + FVector::UpVector * 0.6).GetSafeNormal();
				TArray<FVector>& P = bCapStone ? XPos : Pos; TArray<FVector>& Nn = bCapStone ? XNrm : Nrm; TArray<FVector2D>& U = bCapStone ? XUv : Uv;
				TArray<FColor>& Cl = bCapStone ? XCol : Col; TArray<int32>& I = bCapStone ? XIdx : Idx;
				const FColor Cc = bCapStone ? WallCol : TopCol[k];
				const int32 Base = P.Num();
				P.Append({ Top, F0, F1 });
				if (!bCapStone) { Uv1.Append({ FVector2D::ZeroVector, FVector2D::ZeroVector, FVector2D::ZeroVector }); }   // day nature-look
				Nn.Append({ N, N, N });
				U.Append({ FVector2D(0.5, 0), FVector2D(0, 1), FVector2D(1, 1) });
				Cl.Append({ Cc, Cc, Cc });
				if (FVector::DotProduct(Xc, N) < 0.0) { I.Append({ Base, Base + 1, Base + 2 }); }
				else { I.Append({ Base, Base + 2, Base + 1 }); }
			}
			// Water over water and shore tiles.
			if (T.water || T.shore)
			{
				const FVector A(X * Ts, -Y * Ts, WaterZ), B((X + 1) * Ts, -Y * Ts, WaterZ), C((X + 1) * Ts, -(Y + 1) * Ts, WaterZ), D(X * Ts, -(Y + 1) * Ts, WaterZ);
				const int32 Base = WPos.Num();
				WPos.Append({ A, B, C, D });
				WNrm.Append({ FVector::UpVector, FVector::UpVector, FVector::UpVector, FVector::UpVector });
				WUv.Append({ FVector2D(X, Y), FVector2D(X + 1, Y), FVector2D(X + 1, Y + 1), FVector2D(X, Y + 1) });
				// Openness per corner (art helper): how far the nearest land is, for the water's deeper colour offshore.
				auto Open = [&](int32 Px, int32 Py)
				{
					double Best = 4.0;
					for (int32 dy = -4; dy < 4; ++dy)
					{
						for (int32 dx = -4; dx < 4; ++dx)
						{
							const int32 Tx = Px + dx, Ty = Py + dy;
							if (Tx < 0 || Ty < 0 || Tx >= W || Ty >= H || Game->Core().tile(Tx, Ty).water) { continue; }
							Best = FMath::Min(Best, FVector2D(Tx + 0.5 - Px, Ty + 0.5 - Py).Size() - 0.5);
						}
					}
					// look-b: G is the land's level under the corner / 2 (the water's real depth near a bank, for its foam line)
					return FColor(uint8(FMath::Clamp((Best - 0.3) / 3.0, 0.0, 1.0) * 255.0), uint8(FMath::Clamp(Point(Px, Py), 0, 2) * 127), 255, 255);
				};
				WCol.Append({ Open(X, Y), Open(X + 1, Y), Open(X + 1, Y + 1), Open(X, Y + 1) });
				// A, B, C run west to east then north: clockwise from above in Unreal's axes is (A, B, C) with
				// (B - A) x (C - A) = +Z; keep that order.
				// look-b: split along the same diagonal as the land under it, so the depth in G follows the bank
				const FVector N = FVector::CrossProduct(B - A, C - A);
				const bool bFront = N.Z < 0.0;
				auto WTri = [&](int32 I0, int32 I1, int32 I2) { if (bFront) { WIdx.Append({ Base + I0, Base + I1, Base + I2 }); } else { WIdx.Append({ Base + I0, Base + I2, Base + I1 }); } };
				if (SplitSwNe(h)) { WTri(0, 1, 2); WTri(0, 2, 3); }
				else { WTri(0, 1, 3); WTri(1, 2, 3); }
				// The map's edge under water: a wall down to the base.
				const bool bEdgeW = X == 0, bEdgeE = X == W - 1, bEdgeS = Y == 0, bEdgeN = Y == H - 1;
				auto EdgeWall = [&](const FVector& Ea, const FVector& Eb, const FVector& Out)
				{
					Wall(Ea, Eb, FVector(Eb.X, Eb.Y, -2.0 * L), FVector(Ea.X, Ea.Y, -2.0 * L), Out, Enc(FLinearColor(0.05f, 0.09f, 0.11f), 0.0f), !ArtLand);
				};
				if (bEdgeW) { EdgeWall(D, A, FVector(-1, 0, 0)); }
				if (bEdgeE) { EdgeWall(B, C, FVector(1, 0, 0)); }
				if (bEdgeS) { EdgeWall(A, B, FVector(0, 1, 0)); }
				if (bEdgeN) { EdgeWall(C, D, FVector(0, -1, 0)); }
			}
		}
	}
	TObjectPtr<UProceduralMeshComponent>& Comp = Chunks[Cy * ChunksX + Cx];
	if (!Comp)
	{
		Comp = NewObject<UProceduralMeshComponent>(this);
		Comp->SetupAttachment(RootComponent);
		Comp->bUseAsyncCooking = false;
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Comp->SetCastShadow(true);
		Comp->RegisterComponent();
	}
	Comp->CreateMeshSection(0, Pos, Idx, Nrm, Uv, Uv1, TArray<FVector2D>(), TArray<FVector2D>(), Col, Tan, false);   // day nature-look: UV1 the form
	Comp->SetMaterial(0, ArtLand ? ArtLand.Get() : LandMid.Get());
	if (WIdx.Num() > 0)
	{
		Comp->CreateMeshSection(1, WPos, WIdx, WNrm, WUv, WCol, Tan, false);
		Comp->SetMaterial(1, ArtWater ? ArtWater.Get() : Game->Assets().WaterMaterial());
	}
	else { Comp->ClearMeshSection(1); }
	if (XIdx.Num() > 0)
	{
		Comp->CreateMeshSection(2, XPos, XIdx, XNrm, XUv, XCol, Tan, false);
		Comp->SetMaterial(2, ArtWall ? ArtWall.Get() : Game->Assets().LitMaterial());
	}
	else { Comp->ClearMeshSection(2); }
	if (GIdx.Num() > 0)
	{
		Comp->CreateMeshSection(3, GPos, GIdx, GNrm, GUv, GCol, Tan, false);
		Comp->SetMaterial(3, GridMid);
		Comp->SetMeshSectionVisible(3, true);
	}
	else { Comp->ClearMeshSection(3); }
}

// world-game: the material river banks are drawn in (the same as the land's)
UMaterialInterface* AWbLand::WaterMaterialUsed() const { return ArtWater ? ArtWater.Get() : (Game ? Game->Assets().WaterMaterial() : nullptr); }     // game-age 2b
UMaterialInterface* AWbLand::GroundMaterial() const { return ArtLand ? ArtLand.Get() : static_cast<UMaterialInterface*>(LandMid.Get()); }

void AWbLand::BuildTrees(int32 Bx, int32 By)
{
	// look pass 2: trees, undergrowth, meadow and shore plants are drawn by AWbCover (WbCover.cpp), in blocks of the
	// same size
	static_assert(AWbCover::Block == TreeBlock, "the cover's blocks are the land's tree blocks");
	if (Cover) { Cover->RebuildBlock(Bx, By); }
}
