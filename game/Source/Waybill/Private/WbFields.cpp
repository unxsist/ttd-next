#include "WbFields.h"
#include "WbCover.h"
#include "WbAssets.h"
#include "WbCommon.h"
#include "WbGame.h"
#include "WbLand.h"
#include "WbTune.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

namespace
{
	/** As WbLand: the diagonal a tile's two triangles fold along (true: SW-NE). h: SW, SE, NW, NE. */
	bool FieldSplitSwNe(const int32 h[4])
	{
		const int32 A = FMath::Abs(h[0] - h[3]), B = FMath::Abs(h[1] - h[2]);
		if (A != B) { return A < B; }
		return h[0] + h[3] >= h[1] + h[2];
	}
	/** As WbLand: the height on a tile at (u, v) in 0..1 from its corners, on its two flat triangles. */
	double FieldTileHeight(const int32 h[4], double u, double v)
	{
		if (FieldSplitSwNe(h))
		{
			if (u >= v) { return h[0] + (h[1] - h[0]) * u + (h[3] - h[1]) * v; }
			return h[0] + (h[3] - h[2]) * u + (h[2] - h[0]) * v;
		}
		if (u + v <= 1.0) { return h[0] + (h[1] - h[0]) * u + (h[2] - h[0]) * v; }
		return h[3] + (h[3] - h[2]) * (u - 1.0) + (h[3] - h[1]) * (v - 1.0);
	}
	uint32 FieldHash(int32 X, int32 Y, uint32 A = 0)
	{
		uint32 H = uint32(X) * 0x8DA6B343u ^ uint32(Y) * 0xD8163841u ^ A * 0xCB1AB31Fu;
		H ^= H >> 15; H *= 0x2C1B3C6Du; H ^= H >> 12; H *= 0x297A2D39u; H ^= H >> 15;
		return H;
	}
	double FieldRand01(uint32 H) { return (H & 0xFFFFFF) / double(0xFFFFFF); }

	const TCHAR* const CropKeys[6] = { TEXT("wheat"), TEXT("barley"), TEXT("green"), TEXT("ploughed"), TEXT("hay"), TEXT("pasture") };
	const TCHAR* const CropArt[6] = { TEXT("Field_Wheat"), TEXT("Field_Barley"), TEXT("Field_Green"), TEXT("Field_Ploughed"), TEXT("Field_Hay"), TEXT("Field_Pasture") };
	// the stand-in's colours (linear), close to the art's textures
	const FLinearColor CropPlain[6] = { FLinearColor(0.52f, 0.36f, 0.09f), FLinearColor(0.56f, 0.46f, 0.22f), FLinearColor(0.10f, 0.22f, 0.05f),
		FLinearColor(0.20f, 0.11f, 0.05f), FLinearColor(0.34f, 0.32f, 0.12f), FLinearColor(0.11f, 0.24f, 0.05f) };
	const TCHAR* const EdgeArt[5] = { nullptr, TEXT("fd_hedge"), TEXT("fd_fence"), TEXT("fd_wall"), TEXT("fd_gate") };

	struct FCropSec
	{
		TArray<FVector> P, N;
		TArray<FVector2D> Uv0, Uv1, Uv2, Uv3;
		TArray<FColor> C;
		TArray<int32> I;
	};
}

AWbFields::AWbFields()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void AWbFields::Init(UWbGame* InGame)
{
	Game = InGame;
	FWbAssets& A = Game->Assets();
	PlainMat = A.LitMaterial();
	const FWbTune& Tune = FWbTune::Get();
	CropMats.SetNum(6);
	for (int32 c = 0; c < 6; ++c)
	{
		UMaterialInterface* M = A.ArtMaterial(CropArt[c]);
		const FLinearColor Tint = Tune.C(*FString::Printf(TEXT("field.%s"), CropKeys[c]), FLinearColor(-1, -1, -1, -1));
		if (M)
		{
			UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(M, this);
			if (Tint.R >= 0.0f) { D->SetVectorParameterValue(TEXT("Tint"), Tint); }
			D->SetScalarParameterValue(TEXT("Sat"), Tune.F(TEXT("field.saturation"), 0.8f));
			D->SetScalarParameterValue(TEXT("TexMetres"), FMath::Max(1.0f, Tune.F(TEXT("field.texture_m"), 8.0f)));
			// day nature-look: the share of wheat blocks drawn harvested (stubble with stooks), the same blocks as BuildChunk's
			if (c == 0) { D->SetScalarParameterValue(TEXT("Harvest"), Tune.F(TEXT("field.harvest"), 0.3f)); }
			// day nature-look: field.mat.<Parameter> for every crop, then field.mat.<crop>.<Parameter>, live
			if (AWbLand* L = Game->GetLand()) { if (AWbCover* Cv = L->GetCover())
			{
				Cv->TuneLive(D, TEXT("field.mat."));
				Cv->TuneLive(D, FString::Printf(TEXT("field.mat.%s."), CropKeys[c]));
			} }
			M = D;
		}
		CropMats[c] = M;
	}
	UE_LOG(LogWb, Display, TEXT("LogWb: fields drawn with %s"), CropMats[0] ? *CropMats[0]->GetName() : TEXT("(stand-in colours)"));
}

void AWbFields::RebuildAll()
{
	W = Game->Core().width();
	H = Game->Core().height();
	ChunksX = (W + Chunk - 1) / Chunk;
	ChunksY = (H + Chunk - 1) / Chunk;
	for (UProceduralMeshComponent* C : Chunks) { if (C) { C->ClearAllMeshSections(); } }
	Chunks.SetNum(ChunksX * ChunksY);
	for (auto& Set : ChunkSets) { for (auto& KV : Set) { if (KV.Value) { KV.Value->ClearInstances(); } } }
	ChunkSets.SetNum(ChunksX * ChunksY);
	ChunkCount.Init(0, ChunksX * ChunksY);
	const double T0 = FPlatformTime::Seconds();
	for (int32 Cy = 0; Cy < ChunksY; ++Cy) { for (int32 Cx = 0; Cx < ChunksX; ++Cx) { BuildChunk(Cx, Cy); } }
	Count = 0;
	for (int32 N : ChunkCount) { Count += N; }
	UE_LOG(LogWb, Display, TEXT("LogWb: fields drawn in %.1f ms: %d field tiles"), (FPlatformTime::Seconds() - T0) * 1000.0, Count);
}

void AWbFields::RebuildChunk(int32 C)
{
	if (ChunksX == 0 || C < 0 || C >= ChunksX * ChunksY) { return; }
	BuildChunk(C % ChunksX, C / ChunksX);
	Count = 0;
	for (int32 N : ChunkCount) { Count += N; }
}

void AWbFields::ChunksOf(const TArray<FIntPoint>& Tiles, TSet<int32>& Set) const
{
	if (ChunksX == 0) { return; }
	for (const FIntPoint& T : Tiles)
	{
		for (int32 Dy = -1; Dy <= 1; ++Dy)
		{
			for (int32 Dx = -1; Dx <= 1; ++Dx)
			{
				const int32 X = T.X + Dx, Y = T.Y + Dy;
				if (X < 0 || Y < 0 || X >= W || Y >= H) { continue; }
				Set.Add((Y / Chunk) * ChunksX + X / Chunk);
			}
		}
	}
}

void AWbFields::Rebuild(const TArray<FIntPoint>& Tiles)
{
	if (ChunksX == 0) { return; }
	TSet<int32> Set;
	for (const FIntPoint& T : Tiles)
	{
		// a tile's edge boundaries depend on its neighbours: the chunks of the tiles round it too
		for (int32 Dy = -1; Dy <= 1; ++Dy)
		{
			for (int32 Dx = -1; Dx <= 1; ++Dx)
			{
				const int32 X = T.X + Dx, Y = T.Y + Dy;
				if (X < 0 || Y < 0 || X >= W || Y >= H) { continue; }
				Set.Add((Y / Chunk) * ChunksX + X / Chunk);
			}
		}
	}
	for (int32 C : Set) { BuildChunk(C % ChunksX, C / ChunksX); }
	Count = 0;
	for (int32 N : ChunkCount) { Count += N; }
}

UStaticMesh* AWbFields::PartMesh(FName Name)
{
	FWbAssets& A = Game->Assets();
	if (A.HasArt(Name)) { return A.Mesh(Name); }
	if (TObjectPtr<UStaticMesh>* Found = StandIns.Find(Name)) { return Found->Get(); }
	// plain stand-ins (Blender axes, metres, +X along the edge)
	FWbKit K;
	const FString N = Name.ToString();
	const FColor Leaf(46, 78, 36), Wood(122, 96, 70), Stone(152, 148, 138), Straw(196, 168, 96), White(226, 224, 216);
	if (N == TEXT("fd_hedge")) { K.Box(FVector3f(0, 0, 0.75f), FVector3f(16.0f, 1.3f, 1.5f), Leaf); }
	else if (N == TEXT("fd_fence"))
	{
		for (int32 i = 0; i <= 8; ++i) { K.Box(FVector3f(-8.0f + i * 2.0f, 0, 0.6f), FVector3f(0.14f, 0.14f, 1.2f), Wood); }
		for (float Z : { 0.55f, 1.05f }) { K.Box(FVector3f(0, 0, Z), FVector3f(16.0f, 0.08f, 0.1f), Wood); }
	}
	else if (N == TEXT("fd_wall")) { K.Box(FVector3f(0, 0, 0.5f), FVector3f(16.0f, 0.7f, 1.0f), Stone); }
	else if (N == TEXT("fd_gate"))
	{
		for (float S : { -1.0f, 1.0f }) { K.Box(FVector3f(S * 5.0f, 0, 0.75f), FVector3f(6.0f, 1.3f, 1.5f), Leaf); }
		for (int32 i = 0; i < 5; ++i) { K.Box(FVector3f(0, 0, 0.25f + i * 0.22f), FVector3f(3.6f, 0.08f, 0.08f), White); }
	}
	else if (N == TEXT("fd_hedge_tree"))
	{
		K.Prism(FVector3f(0, 0, 0), 0.25f, 4.0f, 6, Wood);
		K.Blob(FVector3f(0, 0, 6.0f), FVector3f(3.2f, 3.2f, 3.0f), FColor(52, 86, 40));
	}
	else if (N == TEXT("fd_stook")) { K.Cone(FVector3f(0, 0, 0), 0.6f, 1.4f, 6, Straw); }
	else if (N == TEXT("fd_haystack"))
	{
		K.Prism(FVector3f(0, 0, 0), 2.2f, 2.4f, 10, Straw);
		K.Cone(FVector3f(0, 0, 2.4f), 2.5f, 2.2f, 10, Straw);
	}
	else { return nullptr; }
	UStaticMesh* M = K.Build(this, PlainMat);
	StandIns.Add(Name, M);
	return M;
}

bool AWbFields::HoleBlock(int32 X, int32 Y, wbg::Field& Out) const
{
	// day nature-look: a non-field tile inside a block (three or four of its neighbours that block's field tiles), that
	// holds nothing built: rocks, a lone tree or bare land. Out: that block's field, without edges, stooks or a haystack.
	const wbg::Core& Core = Game->Core();
	if (FWbTune::Get().F(TEXT("field.fill_holes"), 1.0f) < 0.5f) { return false; }
	if (X < 0 || Y < 0 || X >= W || Y >= H) { return false; }
	const wbg::Tile T = Core.tile(X, Y);
	if (T.field || T.water || T.taken() || T.pieces != 0 || T.structure != 0 || T.station != 0 || T.depot != 0 || T.bridge_head || T.tunnel_mouth
		|| T.foundation || T.under_bridge || T.trees > 1) { return false; }
	static const FIntPoint Nb[4] = { FIntPoint(-1, 0), FIntPoint(1, 0), FIntPoint(0, -1), FIntPoint(0, 1) };
	wbg::Field Fs[4];
	int32 Num = 0;
	for (const FIntPoint& D : Nb)
	{
		const int32 Nx = X + D.X, Ny = Y + D.Y;
		if (Nx < 0 || Ny < 0 || Nx >= W || Ny >= H || !Core.tile(Nx, Ny).field) { continue; }
		const wbg::Field Fn = Core.field(Nx, Ny);
		if (Fn.field && Fn.crop <= 5) { Fs[Num++] = Fn; }
	}
	for (int32 i = 0; i < Num; ++i)
	{
		int32 Same = 0;
		for (int32 j = 0; j < Num; ++j) { Same += Fs[j].block == Fs[i].block ? 1 : 0; }
		if (Same >= 3)
		{
			Out = Fs[i];
			for (uint8& E : Out.edge) { E = 0; }
			Out.edge_tree = 0; Out.stooks = 0; Out.haystack = false;
			return true;
		}
	}
	return false;
}

void AWbFields::BuildChunk(int32 Cx, int32 Cy)
{
	const wbg::Core& Core = Game->Core();
	AWbLand* Land = Game->GetLand();
	const FWbTune& Tune = FWbTune::Get();
	const double Ts = Wb::TileUU, L = Wb::LevelUU;
	const double Lift = Tune.F(TEXT("field.lift_cm"), 5.0f);
	const double TexM = FMath::Max(1.0, double(Tune.F(TEXT("field.texture_m"), 8.0f)));   // metres one texture covers
	const double Jitter = Tune.F(TEXT("field.block_jitter"), 0.10f);  // brightness from block to block
	FCropSec Sec[6];
	TMap<FName, TArray<FTransform>> Inst;
	int32 N = 0;
	const int32 X0 = Cx * Chunk, Y0 = Cy * Chunk, X1 = FMath::Min(X0 + Chunk, W), Y1 = FMath::Min(Y0 + Chunk, H);
	for (int32 Y = Y0; Y < Y1; ++Y)
	{
		for (int32 X = X0; X < X1; ++X)
		{
			// day nature-look: a tile the block went round (rocks, a lone tree, a bare tile inside it) is drawn with the
			// block's crop too, cleared in a ragged round patch of rough grass (the material's headland round its middle),
			// instead of a ruler-straight square hole in the crop; drawing only (field.fill_holes)
			wbg::Field F;
			bool bHole = false;
			if (Core.tile(X, Y).field)
			{
				F = Core.field(X, Y);
				if (!F.field || F.crop > 5) { continue; }
			}
			else
			{
				if (!HoleBlock(X, Y, F)) { continue; }
				bHole = true;
			}
			if (!bHole) { ++N; }
			int32 h[4];
			if (Land) { Land->DrawnCorners(X, Y, h); }
			else { h[0] = Core.point(X, Y); h[1] = Core.point(X + 1, Y); h[2] = Core.point(X, Y + 1); h[3] = Core.point(X + 1, Y + 1); }
			auto Ground = [&](double U, double V) { return FieldTileHeight(h, U, V) * L; };

			// ---- the crop: the tile's two triangles on the land
			FCropSec& S = Sec[F.crop];
			const bool bArt = CropMats[F.crop] != nullptr;
			const double Bj = 1.0 + Jitter * (FieldRand01(FieldHash(int32(F.block), 0, 991u)) * 2.0 - 1.0);
			// the art: UV1.x the block's brightness (1: as painted), UV1.y its number; the stand-in: the crop's colour
			const FLinearColor Plain = Tune.C(*FString::Printf(TEXT("field.%s"), CropKeys[F.crop]), FLinearColor(1, 1, 1)) * CropPlain[F.crop] * float(Bj);
			const FColor Col = bArt ? FColor::White : Plain.ToFColor(true);
			const FVector2D Off(FieldRand01(FieldHash(int32(F.block), 1, 17u)) * 7.0, FieldRand01(FieldHash(int32(F.block), 2, 19u)) * 7.0);
			// day nature-look: which of the tile's edges are the block's border (bit 1 W, 2 E, 4 S, 8 N; + 16 when the rows
			// run along map Y) and the block's own hash, for the material's headland, strips and shade (UV2); the position
			// on the tile in map axes (UV3)
			int32 Mask = F.rows_y ? 16 : 0;
			{
				static const FIntPoint Nb[4] = { FIntPoint(-1, 0), FIntPoint(1, 0), FIntPoint(0, -1), FIntPoint(0, 1) };
				for (int32 e = 0; e < 4; ++e)
				{
					const int32 Nx = X + Nb[e].X, Ny = Y + Nb[e].Y;
					bool bSame = false;
					if (Nx >= 0 && Ny >= 0 && Nx < W && Ny < H)
					{
						wbg::Field Fn;
						if (Core.tile(Nx, Ny).field) { Fn = Core.field(Nx, Ny); bSame = Fn.field && Fn.block == F.block; }
						else if (HoleBlock(Nx, Ny, Fn)) { bSame = Fn.block == F.block; }    // day nature-look: a filled hole
					}
					if (!bSame) { Mask |= 1 << e; }
				}
			}
			const double BlockHash = FieldRand01(FieldHash(int32(F.block), 3, 23u));
			const int32 Base = S.P.Num();
			for (int32 k = 0; k < 4; ++k)
			{
				const double U = double(k & 1), V = double(k >> 1);
				const FVector P((X + U) * Ts, -(Y + V) * Ts, Ground(U, V) + Lift);
				const double Mx = (X + U) * 16.0, My = (Y + V) * 16.0;    // metres on the map
				// the texture's rows run along V: along the block's axis
				const FVector2D Uv = F.rows_y ? FVector2D(Mx / TexM, My / TexM) : FVector2D(My / TexM, Mx / TexM);
				S.P.Add(P);
				S.Uv0.Add(Uv + Off);
				S.Uv1.Add(FVector2D(Bj, double(F.block & 1023u)));
				S.Uv2.Add(FVector2D(double(Mask | (bHole ? 32 : 0)), BlockHash));
				S.Uv3.Add(FVector2D(U, V));
				// day nature-look: on a filled hole the vertex colour says where its clearing is (R, G: the middle on the
				// tile, B: the radius / 16 m); the material reads it when UV2.x has bit 32
				S.C.Add(bHole ? FColor(128, 128, uint8(FMath::Clamp(Tune.F(TEXT("field.hole_m"), 5.5f) / 16.0f, 0.0f, 1.0f) * 255.f)) : Col);
				S.N.Add(FVector::UpVector);
			}
			// the fold as the land's; smooth normals at the corners from the land round them (no tile-sized facets in a
			// field's even colour)
			const bool bSwNe = FieldSplitSwNe(h);
			const int32 T0[3] = { 0, 1, bSwNe ? 3 : 2 }, T1[3] = { bSwNe ? 0 : 1, 3, 2 };
			auto Face = [&](const int32 (&Tr)[3])
			{
				const FVector A = S.P[Base + Tr[0]], B = S.P[Base + Tr[1]], C = S.P[Base + Tr[2]];
				// Unreal's front face: (b - a) x (c - a) points down for an up-facing surface
				if (FVector::CrossProduct(B - A, C - A).Z > 0.0) { S.I.Append({ Base + Tr[0], Base + Tr[2], Base + Tr[1] }); }
				else { S.I.Append({ Base + Tr[0], Base + Tr[1], Base + Tr[2] }); }
			};
			Face(T0);
			Face(T1);
			for (int32 k = 0; k < 4; ++k)
			{
				const int32 Px = X + (k & 1), Py = Y + (k >> 1);
				const double Dx = (Core.point(Px + 1, Py) - Core.point(Px - 1, Py)) * L / (2.0 * Ts);
				const double Dy = (Core.point(Px, Py + 1) - Core.point(Px, Py - 1)) * L / (2.0 * Ts);
				S.N[Base + k] = FVector(-Dx, Dy, 1.0).GetSafeNormal();     // map y runs to Unreal -Y
			}

			// ---- the edges: a hedge, fence, wall or gate along each edge the core gives a boundary
			static const int32 EC[4][2] = { { 0, 2 }, { 1, 3 }, { 0, 1 }, { 2, 3 } };   // the edge's corners (SW, SE, NW, NE), along +X or +Y
			// day nature-look: where a field was cleared beside it (track laid, land shaped) the core draws no boundary; a
			// hedge closes the gap along track and along plain land left by a cleared field (drawn only, field.gap_hedges)
			uint8 EdgeKind[4] = { F.edge[0], F.edge[1], F.edge[2], F.edge[3] };
			if (!bHole && Tune.F(TEXT("field.gap_hedges"), 1.0f) > 0.5f)
			{
				static const FIntPoint Nb2[4] = { FIntPoint(-1, 0), FIntPoint(1, 0), FIntPoint(0, -1), FIntPoint(0, 1) };
				for (int32 e = 0; e < 4; ++e)
				{
					if (EdgeKind[e] != 0 || !(Mask & (1 << e))) { continue; }
					const int32 Nx = X + Nb2[e].X, Ny = Y + Nb2[e].Y;
					if (Nx < 0 || Ny < 0 || Nx >= W || Ny >= H) { continue; }
					const wbg::Tile Tn = Core.tile(Nx, Ny);
					const bool bTrack = Tn.pieces != 0 && !Tn.road && !Tn.bridge_head && !Tn.tunnel_mouth && Tn.station == 0 && Tn.depot == 0;
					const bool bPlain = Tn.pieces == 0 && !Tn.water && !Tn.taken() && Tn.structure == 0 && Tn.station == 0 && Tn.depot == 0 && Tn.rocks == 0
						&& Tn.trees == 0 && Tn.field == 0 && !Tn.under_bridge;
					if (bTrack || bPlain) { EdgeKind[e] = 1; }
				}
			}
			for (int32 e = 0; e < 4; ++e)
			{
				if (EdgeKind[e] == 0 || EdgeKind[e] > 4) { continue; }
				const bool bAlongY = e < 2;
				const double Ha = h[EC[e][0]] * L, Hb = h[EC[e][1]] * L;
				const double Mu = e == 0 ? 0.0 : e == 1 ? 1.0 : 0.5, Mv = e == 2 ? 0.0 : e == 3 ? 1.0 : 0.5;
				const FVector Mid((X + Mu) * Ts, -(Y + Mv) * Ts, (Ha + Hb) * 0.5);
				const double Pitch = FMath::RadiansToDegrees(FMath::Atan2(Hb - Ha, Ts));
				const double Yaw = Wb::YawFromMapDeg(bAlongY ? 90.0 : 0.0);
				const uint32 Eh = FieldHash(X, Y, 300u + e);
				// flipped end for end now and then (no two runs alike); a flipped run's slope flips with it
				const bool bFlip = (Eh >> 3) & 1;
				// day nature-look: a grown hedge is not one height: each run its own height and width (walls and fences as made)
				const bool bHedge = EdgeKind[e] == 1;
				const FVector Grow = bHedge ? FVector(1.0, 0.85 + 0.4 * FieldRand01(Eh >> 21), 0.7 + 0.65 * FieldRand01(Eh >> 25)) : FVector(1.0);
				Inst.FindOrAdd(EdgeArt[EdgeKind[e]]).Add(FTransform(FRotator(bFlip ? -Pitch : Pitch, Yaw + (bFlip ? 180.0 : 0.0), 0), Mid, Grow));
				// day nature-look: more hedgerow trees (drawn only): one hedge run in four without the core's tree gets one
				const bool bExtraTree = F.edge[e] == 1 && !(F.edge_tree & (1 << e)) && (Eh >> 27) % 4u == 0u && Tune.F(TEXT("field.hedge_trees"), 1.0f) > 0.5f;
				if ((F.edge_tree & (1 << e)) || bExtraTree)
				{
					const double T = 0.2 + 0.6 * FieldRand01(Eh >> 7);
					const double U = bAlongY ? Mu : T, V = bAlongY ? T : Mv;
					const double Sc = 0.8 + 0.4 * FieldRand01(Eh >> 13);
					Inst.FindOrAdd(TEXT("fd_hedge_tree")).Add(FTransform(FRotator(0, FieldRand01(Eh >> 17) * 360.0, 0), FVector((X + U) * Ts, -(Y + V) * Ts, Ground(U, V) - 5.0), FVector(Sc)));
				}
			}

			// ---- hay: stooks in rows along the block's axis, or a haystack (day nature-look: and a harvested wheat block,
			// drawn only: stooks on the stubble the material draws there)
			const bool bHarvested = !bHole && F.crop == 0 && BlockHash < Tune.F(TEXT("field.harvest"), 0.3f);
			if (bHarvested)
			{
				const int32 Stooks = 2 + int32(FieldHash(X, Y, 720u) % 2u);
				for (int32 k = 0; k < Stooks * 2; ++k)
				{
					const uint32 R = FieldHash(X, Y, 730u + k);
					const double A = 0.12 + 0.76 * (double(k) + FieldRand01(R) * 0.5) / (Stooks * 2), B = 0.18 + 0.64 * double((k * 5 + (R & 3)) % 4) / 3.0;
					const double U = F.rows_y ? B : A, V = F.rows_y ? A : B;
					Inst.FindOrAdd(TEXT("fd_stook")).Add(FTransform(FRotator(0, FieldRand01(R >> 7) * 360.0, 0), FVector((X + U) * Ts, -(Y + V) * Ts, Ground(U, V) - 3.0), FVector(0.85 + 0.3 * FieldRand01(R >> 15))));
				}
			}
			if (F.crop == 4)
			{
				const uint32 Hh = FieldHash(X, Y, 700u);
				if (F.haystack)
				{
					const double U = 0.3 + 0.4 * FieldRand01(Hh), V = 0.3 + 0.4 * FieldRand01(Hh >> 9);
					Inst.FindOrAdd(TEXT("fd_haystack")).Add(FTransform(FRotator(0, FieldRand01(Hh >> 5) * 360.0, 0), FVector((X + U) * Ts, -(Y + V) * Ts, Ground(U, V)), FVector(0.9 + 0.2 * FieldRand01(Hh >> 15))));
				}
				else
				{
					for (int32 k = 0; k < F.stooks * 2; ++k)
					{
						const uint32 R = FieldHash(X, Y, 710u + k);
						const double A = 0.12 + 0.76 * (double(k) + FieldRand01(R) * 0.5) / FMath::Max(1, F.stooks * 2), B = 0.18 + 0.64 * double((k * 5 + (R & 3)) % 4) / 3.0;
						const double U = F.rows_y ? B : A, V = F.rows_y ? A : B;
						Inst.FindOrAdd(TEXT("fd_stook")).Add(FTransform(FRotator(0, FieldRand01(R >> 7) * 360.0, 0), FVector((X + U) * Ts, -(Y + V) * Ts, Ground(U, V) - 3.0), FVector(0.85 + 0.3 * FieldRand01(R >> 15))));
					}
				}
			}
		}
	}
	ChunkCount[Cy * ChunksX + Cx] = N;

	TObjectPtr<UProceduralMeshComponent>& Comp = Chunks[Cy * ChunksX + Cx];
	bool bAny = false;
	for (const FCropSec& S : Sec) { bAny |= S.I.Num() > 0; }
	if (!Comp && bAny)
	{
		Comp = NewObject<UProceduralMeshComponent>(this);
		Comp->SetupAttachment(RootComponent);
		Comp->bUseAsyncCooking = false;
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Comp->SetCastShadow(false);
		Comp->RegisterComponent();
	}
	if (Comp)
	{
		const TArray<FProcMeshTangent> NoTan;
		for (int32 c = 0; c < 6; ++c)
		{
			FCropSec& S = Sec[c];
			if (S.I.Num() == 0) { Comp->ClearMeshSection(c); continue; }
			Comp->CreateMeshSection(c, S.P, S.I, S.N, S.Uv0, S.Uv1, S.Uv2, S.Uv3, S.C, NoTan, false);
			Comp->SetMaterial(c, CropMats[c] ? CropMats[c].Get() : PlainMat.Get());
		}
	}

	TMap<FName, TObjectPtr<UInstancedStaticMeshComponent>>& Set = ChunkSets[Cy * ChunksX + Cx];
	for (auto& KV : Set) { if (KV.Value) { KV.Value->ClearInstances(); } }
	for (const auto& KV : Inst)
	{
		TObjectPtr<UInstancedStaticMeshComponent>& C = Set.FindOrAdd(KV.Key);
		if (!C)
		{
			UStaticMesh* M = PartMesh(KV.Key);
			if (!M) { continue; }
			C = NewObject<UInstancedStaticMeshComponent>(this);
			C->SetupAttachment(RootComponent);
			C->SetStaticMesh(M);
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetCastShadow(true);
			C->RegisterComponent();
			AllComponents.Add(C);
		}
		C->AddInstances(KV.Value, false, false, false);
	}
}
