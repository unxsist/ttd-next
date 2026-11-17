#include "WbHedges.h"
#include "WbProfile.h"
#include "WbAssets.h"
#include "WbCommon.h"
#include "WbSky.h"
#include "WbTerrain.h"
#include "WbTune.h"
#include "WbViewArea.h"
#include "WbWeather.h"

#include "wb/map.h"

#include "Async/Async.h"
#include "Async/ParallelFor.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/PlayerController.h"

namespace
{
	float HedgeRand(uint32 Seed, uint32 Salt)
	{
		uint32 H = Seed * 0x9E3779B9u + Salt * 0x85EBCA6Bu + 0x3C6EF372u;
		H ^= H >> 15; H *= 0x2C1B3C6Du; H ^= H >> 12; H *= 0x297A2D39u; H ^= H >> 15;
		return float(H & 0xFFFFFF) / float(0x1000000);
	}
	enum : uint8 { FlagLeaf = 1, FlagEvergreen = 2 };
}

AWbHedges::AWbHedges()
{
	PrimaryActorTick.bCanEverTick = true;
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Static);
	SetRootComponent(Root);
}

bool AWbHedges::Build(AWbTerrain* InTerrain)
{
	Terrain = InTerrain;
	const FWbMapData& M = Terrain->GetLand().GetMap();
	if (M.Hedge.Num() != M.W * M.H) { return false; }
	KindAsset[1] = TEXT("hedge_8m_a_wood");
	KindAsset[2] = TEXT("hedge_8m_b_wood");
	KindAsset[3] = TEXT("prop_village_wall_stone_8m");
	const int32 Per = FWbMapData::HedgeCell;
	ChunksX = (M.W + Per - 1) / Per;
	ChunksY = (M.H + Per - 1) / Per;
	Chunks.SetNum(ChunksX * ChunksY);
	int32 Edges = 0, Used = 0;
	for (int32 CY = 0; CY < ChunksY; ++CY)
	{
		for (int32 CX = 0; CX < ChunksX; ++CX)
		{
			FChunk& C = Chunks[CY * ChunksX + CX];
			C.Cell = FIntPoint(CX, CY);
			C.MinZ = 1e9; C.MaxZ = -1e9;
			for (int32 TY = CY * Per; TY < FMath::Min(M.H, (CY + 1) * Per); ++TY)
			{
				for (int32 TX = CX * Per; TX < FMath::Min(M.W, (CX + 1) * Per); ++TX)
				{
					const uint8 H = M.Hedge[M.TileIndex(TX, TY)];
					if (H == 0) { continue; }
					Edges += ((H & 3) ? 1 : 0) + (((H >> 2) & 3) ? 1 : 0) + (((H >> 4) & 3) ? 1 : 0);
					C.bAny = true;
				}
			}
			// The chunk's height range from its corners and middle (enough to measure the camera's distance to it).
			for (int32 K = 0; K < 5; ++K)
			{
				const double X = (CX + (K == 4 ? 0.5 : (K & 1))) * ChunkM, Y = (CY + (K == 4 ? 0.5 : (K >> 1))) * ChunkM;
				const double Z = Terrain->HeightAt(FMath::Min(X, M.W * 8.0 - 1.0), FMath::Min(Y, M.H * 8.0 - 1.0));
				C.MinZ = FMath::Min(C.MinZ, Z - 10.0); C.MaxZ = FMath::Max(C.MaxZ, Z + 30.0);
			}
			Used += C.bAny ? 1 : 0;
			if (M.HedgeRev.IsValidIndex(CY * ChunksX + CX)) { C.Rev = M.HedgeRev[CY * ChunksX + CX]; }
		}
	}
	UE_LOG(LogWb, Display, TEXT("LogWb: hedges: %d edges of hedge and wall in %d of %d chunks of %.0f m; drawn round the camera"), Edges, Used, Chunks.Num(), ChunkM);
	return Edges > 0;
}

const AWbHedges::FKind* AWbHedges::Kind(FName Asset)
{
	if (const FKind* Found = Kinds.Find(Asset)) { return Found; }
	FKind& K = Kinds.Add(Asset);
	FWbAssets& Assets = FWbAssets::Get();
	const FWbAssetInfo* Info = Assets.Resolve(Asset);
	if (!Info) { UE_LOG(LogWb, Warning, TEXT("LogWb: hedges: no art for %s"), *Asset.ToString()); return &K; }
	if (UStaticMesh* Wood = Assets.LoadMesh(Info->Id)) { K.Pieces.Add({ Wood, FVector::ZeroVector, false, Info->bEvergreen }); }
	for (const FWbAssetPart& Part : Info->Parts)
	{
		const bool bLeaf = Part.Kind == TEXT("foliage") || Part.Kind == TEXT("blossom");
		if (!bLeaf) { continue; }
		if (UStaticMesh* Mesh = Assets.LoadMesh(Part.Mesh)) { K.Pieces.Add({ Mesh, FWbAssets::AssetToUE(Part.At), true, Info->bEvergreen }); }
	}
	return &K;
}

void AWbHedges::Grow(const FChunk& Chunk, FGrown& Out) const
{
	// Pure: reads the map, the land and the kinds already made (the game thread makes the kinds first).
	const FWbMapData& M = Terrain->GetLand().GetMap();
	const int32 Per = FWbMapData::HedgeCell;
	const auto Add = [&](FName Asset, const FVector2D& Pos, double Bearing, double Length, double Scale, uint32 Seed, bool bAlongX = false)
	{
		const FKind* K = Kinds.Find(Asset);
		if (!K || K->Pieces.Num() == 0) { return; }
		// parks item: an old field's hedge or wall inside a town's ground (gardens, lawns, a park on both sides of it) is gone:
		// the plots have their own fences and walls (FWbTownGreens), the park its railings. The town's edge keeps its hedge.
		{
			const FWbLand& Land = Terrain->GetLand();
			bool bInside = true;
			for (int32 Q = 0; Q < 4 && bInside; ++Q)
			{
				const int32 QX = FMath::FloorToInt32((Pos.X + ((Q & 1) ? 1.5 : -1.5)) / 8.0), QY = FMath::FloorToInt32((Pos.Y + ((Q & 2) ? 1.5 : -1.5)) / 8.0);
				bInside = Land.GreenAt(QX, QY) != 0 || Land.YardAt(QX, QY) != 0;
			}
			if (bInside) { return; }
		}
		const double Z = Terrain->HeightAt(Pos.X, Pos.Y) - 0.03;
		// As the objects stand them (AWbObjects::Build): the front faces the bearing; an edge piece runs along the asset's y.
		const FTransform Xf(FRotator(0.0, FWbAssets::YawForBearing(Bearing), 0.0), Wb::ToUE(Pos.X, Pos.Y, Z), bAlongX ? FVector(Scale * Length, Scale, Scale) : FVector(Scale, Scale * Length, Scale));
		float Data[WbWeather::NumFloats];
		WbWeather::Fill(Data, HedgeRand(Seed, 1), 0.93f + 0.14f * HedgeRand(Seed, 2), FWbWeatherInstance());
		for (const FPiece& P : K->Pieces)
		{
			Out.Xf.FindOrAdd(P.Mesh).Add(FTransform(P.Offset) * Xf);
			const int32 Floats = P.bLeaf ? 3 : WbWeather::NumFloats;
			TArray<float>& D = Out.Data.FindOrAdd(P.Mesh);
			D.Append(Data, Floats);
			if (P.bLeaf) { D[D.Num() - 1] = 0.0f; }
			Out.Flags.FindOrAdd(P.Mesh) = uint8((P.bLeaf ? FlagLeaf : 0) | (P.bEvergreen ? FlagEvergreen : 0));
		}
	};
	// world (night 4): a field boundary at a shallow angle is a staircase of edge and diagonal pieces in the tile bits;
	// drawn as they lie it reads as a saw tooth from the game camera. Each piece is laid along its chain's line instead:
	// the chain is walked up to three pieces each way through corners where it goes on alone (same kind, no fork),
	// the piece turned to the line from one far end to the other, set on that line and stretched to its share of it.
	// A real corner (the two halves of the chain more than ~50 degrees apart) or a short chain keeps the piece as it is.
	struct FHedgePiece { int32 AX, AY, BX, BY; };       // corner coordinates (tiles)
	const auto HedgeAt = [&M](int32 X, int32 Y) -> uint8 { return (X >= 0 && Y >= 0 && X < M.W && Y < M.H) ? M.Hedge[M.TileIndex(X, Y)] : uint8(0); };
	// The pieces of one kind meeting at corner (CX, CY): S edges, W edges and the two diagonals, as tile and type.
	const auto Incident = [&HedgeAt](int32 CX, int32 CY, uint8 Kind, TArray<FHedgePiece, TInlineAllocator<8>>& Out)
	{
		Out.Reset();
		const auto S = [&](int32 X, int32 Y) { return (HedgeAt(X, Y) & 3) == Kind; };
		const auto W = [&](int32 X, int32 Y) { return ((HedgeAt(X, Y) >> 2) & 3) == Kind; };
		const auto D = [&](int32 X, int32 Y, bool bNwSe) { const uint8 H = HedgeAt(X, Y); return ((H >> 4) & 3) == Kind && ((H & 0x40) != 0) == bNwSe; };
		if (S(CX, CY)) { Out.Add({ CX, CY, CX + 1, CY }); }
		if (S(CX - 1, CY)) { Out.Add({ CX - 1, CY, CX, CY }); }
		if (W(CX, CY)) { Out.Add({ CX, CY, CX, CY + 1 }); }
		if (W(CX, CY - 1)) { Out.Add({ CX, CY - 1, CX, CY }); }
		if (D(CX, CY, false)) { Out.Add({ CX, CY, CX + 1, CY + 1 }); }
		if (D(CX - 1, CY - 1, false)) { Out.Add({ CX - 1, CY - 1, CX, CY }); }
		if (D(CX, CY - 1, true)) { Out.Add({ CX, CY, CX + 1, CY - 1 }); }
		if (D(CX - 1, CY, true)) { Out.Add({ CX - 1, CY + 1, CX, CY }); }
	};
	const auto Same = [](const FHedgePiece& A, const FHedgePiece& B) { return (A.AX == B.AX && A.AY == B.AY && A.BX == B.BX && A.BY == B.BY) || (A.AX == B.BX && A.AY == B.BY && A.BX == B.AX && A.BY == B.AY); };
	// From the piece's end (EX, EY) along its chain: the far corner reached and how many pieces were walked.
	const auto Walk = [&](const FHedgePiece& From, int32 EX, int32 EY, uint8 Kind, int32& OutX, int32& OutY) -> int32
	{
		FHedgePiece Cur = From;
		int32 CX = EX, CY = EY, Steps = 0;
		TArray<FHedgePiece, TInlineAllocator<8>> Around;
		for (; Steps < 3; ++Steps)
		{
			Incident(CX, CY, Kind, Around);
			const FHedgePiece* Next = nullptr;
			int32 Others = 0;
			for (const FHedgePiece& Q : Around) { if (!Same(Q, Cur)) { ++Others; Next = &Q; } }
			if (Others != 1 || !Next) { break; }
			const FHedgePiece N = *Next;
			Cur = N;
			if (N.AX == CX && N.AY == CY) { CX = N.BX; CY = N.BY; } else { CX = N.AX; CY = N.AY; }
		}
		OutX = CX; OutY = CY;
		return Steps;
	};
	for (int32 TY = Chunk.Cell.Y * Per; TY < FMath::Min(M.H, (Chunk.Cell.Y + 1) * Per); ++TY)
	{
		for (int32 TX = Chunk.Cell.X * Per; TX < FMath::Min(M.W, (Chunk.Cell.X + 1) * Per); ++TX)
		{
			const uint8 H = M.Hedge[M.TileIndex(TX, TY)];
			if (H == 0) { continue; }
			const uint32 Seed = uint32(TX) * 73856093u ^ uint32(TY) * 19349663u ^ 0x6A1u;
			// The edge-object rule of the core (wb::present::object_yaw_deg): east-west at bearing 90, north-south at 0.
			const struct { uint8 Kind; FVector2D Pos; double Bearing; double Length; int Edge; } Edges[3] = {
				{ uint8(H & 3), FVector2D(TX * 8.0 + 4.0, TY * 8.0), 90.0, 1.0, int(wb::kEdgeS) },
				{ uint8((H >> 2) & 3), FVector2D(TX * 8.0, TY * 8.0 + 4.0), 0.0, 1.0, int(wb::kEdgeW) },
				{ uint8((H >> 4) & 3), FVector2D(TX * 8.0 + 4.0, TY * 8.0 + 4.0), (H & 0x40) ? 135.0 : 45.0, UE_SQRT_2, 4 } };
			for (int32 E = 0; E < 3; ++E)
			{
				if (Edges[E].Kind == 0) { continue; }
				const uint32 S = Seed + uint32(E) * 0x51ED27u;
				// A piece turned end for end now and then, so a run of them is not one pattern repeated.
				const double Turn = HedgeRand(S, 3) < 0.5f ? 0.0 : 180.0;
				// The wall is a plain edge object (its length along the asset's x): a quarter turn more than a hedge (edge_y).
				const bool bWall = Edges[E].Kind == wb::kHedgeWall;
				FVector2D Pos = Edges[E].Pos;
				double Bearing = Edges[E].Bearing, Length = Edges[E].Length;
				{
					// The piece's corners, its chain's far ends, and the line between them (world: night 4, see above).
					const FHedgePiece P = E == 0 ? FHedgePiece{ TX, TY, TX + 1, TY } : E == 1 ? FHedgePiece{ TX, TY, TX, TY + 1 }
						: ((H & 0x40) != 0 ? FHedgePiece{ TX, TY + 1, TX + 1, TY } : FHedgePiece{ TX, TY, TX + 1, TY + 1 });
					int32 FAX = P.AX, FAY = P.AY, FBX = P.BX, FBY = P.BY;
					const int32 NA = Walk(P, P.AX, P.AY, Edges[E].Kind, FAX, FAY), NB = Walk(P, P.BX, P.BY, Edges[E].Kind, FBX, FBY);
					const FVector2D Fa(FAX * 8.0, FAY * 8.0), Fb(FBX * 8.0, FBY * 8.0), Mid((P.AX + P.BX) * 4.0, (P.AY + P.BY) * 4.0);
					const FVector2D Dir = Fb - Fa, H1 = Mid - Fa, H2 = Fb - Mid;
					const double Len = Dir.Size();
					const bool bLong = NA + NB >= 3 && Len > 20.0 && H1.Size() > 4.0 && H2.Size() > 4.0;
					const double Cos = bLong ? FVector2D::DotProduct(H1.GetSafeNormal(), H2.GetSafeNormal()) : -1.0;
					if (bLong && Cos > 0.64) // within ~50 degrees: a straight run, however it steps
					{
						const FVector2D U = Dir / Len;
						const FVector2D Own((P.BX - P.AX) * 8.0, (P.BY - P.AY) * 8.0);
						Pos = Fa + U * FVector2D::DotProduct(Mid - Fa, U);
						Bearing = FMath::RadiansToDegrees(FMath::Atan2(U.X, U.Y));
						Length = FMath::Abs(FVector2D::DotProduct(Own, U)) / 8.0 * 1.04; // (a hair long: no gaps where they meet)
					}
				}
				Add(KindAsset[Edges[E].Kind], Pos, Bearing + Turn + (bWall ? 90.0 : 0.0), Length, bWall ? 1.0 : 0.94 + 0.12 * HedgeRand(S, 4), S, bWall);
				// (A hedgerow's standard trees are the map's own sparse tile forest on the hedge's tile: the woods draw them.)
			}
		}
	}
}

void AWbHedges::Plant(FChunk& Chunk, FGrown& Grown)
{
	for (TPair<UStaticMesh*, TArray<FTransform>>& Pair : Grown.Xf)
	{
		const uint8 Flags = Grown.Flags.FindRef(Pair.Key);
		const int32 Floats = (Flags & FlagLeaf) ? 3 : WbWeather::NumFloats;
		UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(this);
		C->SetMobility(EComponentMobility::Static);
		C->SetStaticMesh(Pair.Key);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetGenerateOverlapEvents(false);
		C->SetCanEverAffectNavigation(false);
		C->SetCastShadow(true);
		C->bAffectDistanceFieldLighting = false;   // perf-cpu: (as the cover: a dozen hedge chunks a second while panning updated the distance-field scene, 17-40 ms on the render thread)
		C->SetNumCustomDataFloats(Floats);
		C->SetupAttachment(GetRootComponent());
		C->AddInstances(Pair.Value, false, true);
		const TArray<float>& D = Grown.Data.FindRef(Pair.Key);
		for (int32 I = 0; I < Pair.Value.Num() && (I + 1) * Floats <= D.Num(); ++I) { C->SetCustomData(I, MakeArrayView(&D[I * Floats], Floats), false); }
		if ((Flags & FlagLeaf) && !(Flags & FlagEvergreen))
		{
			C->ComponentTags.Add(TEXT("leaf"));
			C->SetVisibility(bLeavesShown);
		}
		C->RegisterComponent();   // after the instances and their numbers: one render state, not one per change
		Chunk.Components.Add(C);
		AllComponents.Add(C);
		Instances += Pair.Value.Num();
	}
	Chunk.bGrown = true;
	++Live;
}

void AWbHedges::Release(FChunk& Chunk)
{
	for (UInstancedStaticMeshComponent* C : Chunk.Components)
	{
		if (!C) { continue; }
		Instances -= C->GetInstanceCount();
		AllComponents.Remove(C);
		C->ClearInstances();   // perf-cpu: its instances freed now, not at the next garbage collection
		C->DestroyComponent();
	}
	Chunk.Components.Reset();
	Chunk.bGrown = false;
	--Live;
}

void AWbHedges::EndPlay(const EEndPlayReason::Type Reason)
{
	for (const TSharedPtr<FJob, ESPMode::ThreadSafe>& J : Jobs) { while (!J->bDone.load()) { FPlatformProcess::Sleep(0.0f); } }   // perf-cpu
	Jobs.Reset();
	Super::EndPlay(Reason);
}

void AWbHedges::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	WB_SCOPE(Hedges);
	if (!Terrain || Chunks.Num() == 0) { return; }
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!PC || !PC->PlayerCameraManager) { return; }
	const FVector Cam = Wb::ToMap(PC->PlayerCameraManager->GetCameraLocation());
	const FWbTune& T = FWbTune::Get();
	const double Range = T.F(TEXT("hedges.range_m"), 2500.0f);
	const FWbMapData& M = Terrain->GetLand().GetMap();
	if (const AWbSky* Sky = AWbSky::Get(this))
	{
		const bool bLeaves = Sky->GetState().Leaf > 0.004f;
		if (bLeaves != bLeavesShown)
		{
			bLeavesShown = bLeaves;
			for (UInstancedStaticMeshComponent* C : AllComponents) { if (C && C->ComponentHasTag(TEXT("leaf"))) { C->SetVisibility(bLeaves); } }
		}
	}
	// The grown chunks whose hedges changed (a field built over or cleared) are grown again: looked at twice a second.
	RevClock += DeltaTime;
	bool bChanged = false;
	if (RevClock > 0.5 && M.HedgeRev.Num() == Chunks.Num())
	{
		RevClock = 0.0;
		for (int32 I = 0; I < Chunks.Num(); ++I)
		{
			FChunk& C = Chunks[I];
			if (C.Rev == M.HedgeRev[I]) { continue; }
			C.Rev = M.HedgeRev[I];
			C.bAny = true;
			if (C.bGrown) { C.bStale = true; bChanged = true; }
		}
	}
	const FRotator CamRot = PC->PlayerCameraManager->GetCameraRotation();
	const bool bTurned = FMath::Abs(FRotator::NormalizeAxis(CamRot.Yaw - LastRot.Yaw)) > 1.0 || FMath::Abs(CamRot.Pitch - LastRot.Pitch) > 1.0;
	if (FVector::DistSquared(Cam, LastCam) < 256.0 && !bPending && !bChanged && !bTurned) { return; }
	LastCam = Cam;
	LastRot = CamRot;
	// popin (night 5): as the woods, grown for the ground in view and a margin round it (FWbViewArea), not a sphere round
	// the camera that the whole picture crossed at once while zooming. hedges.view 0: the old way.
	const bool bView = T.F(TEXT("hedges.view"), 1.0f) > 0.5f;
	FWbViewArea Area;
	FBox2D Near(ForceInit);
	bool bTooFar = false;
	if (bView)
	{
		const AWbTerrain* Ter = Terrain;
		Area = FWbViewArea::Now(GetWorld(), [Ter](double X, double Y) { return Ter->HeightAt(X, Y); });
		if (!Area.bValid) { return; }
		bTooFar = Area.MPerPx > T.F(TEXT("hedges.max_mpp"), 2.5f);
		Near = Area.Bounds(Area.Margin + ChunkM);
	}
	const double LetGo = Area.Margin * T.F(TEXT("woods.let_go"), 1.6f) + ChunkM;
	TArray<TPair<double, int32>> Want;
	// perf-cpu: zooming out lets hundreds of chunks go at once (thousands of components): a few dozen a frame
	const int32 MaxRelease = FMath::Max(1, FMath::RoundToInt32(T.F(TEXT("hedges.release_per_frame"), 24.0f)));
	int32 Released = 0;
	bool bMoreToRelease = false, bKept = false;
	const double Now = FPlatformTime::Seconds();
	const double KeepS = T.F(TEXT("hedges.keep_s"), 6.0f);
	for (int32 I = 0; I < Chunks.Num(); ++I)
	{
		FChunk& C = Chunks[I];
		if (!C.bAny) { continue; }
		const double X0 = C.Cell.X * ChunkM, Y0 = C.Cell.Y * ChunkM;
		if (bView)
		{
			const FVector2D Min(X0, Y0), Max(X0 + ChunkM, Y0 + ChunkM);
			// (past its own far point it goes at once, not after keep_s: the hand-over follows the zoom chunk by chunk)
			const bool bPast = !bTooFar && Area.PastFar(C.Cell, 2u, C.bGrown);
			const bool bNear = !bTooFar && !bPast && Near.Intersect(FBox2D(Min, Max));
			if (!C.bGrown && !bNear) { continue; }
			const double DV = bNear ? Area.DistToRect(Min, Max) : 1e9;
			if (C.bGrown && DV > LetGo)
			{
				if (C.FarSince < 0.0) { C.FarSince = bPast ? Now - KeepS : Now; }
				if (Now - C.FarSince < KeepS) { bKept = true; }
				else if (Released < MaxRelease) { Release(C); ++Released; }
				else { bMoreToRelease = true; }
				continue;
			}
			C.FarSince = -1.0;
			const double Key = DV > 0.0 ? 1e6 + DV : FVector2D::Distance(FVector2D(X0 + ChunkM * 0.5, Y0 + ChunkM * 0.5), Area.Look);
			if (!C.bGrown && DV <= Area.Margin) { Want.Emplace(Key, I); }
			else if (C.bGrown && C.bStale && DV <= Area.Margin) { Want.Emplace(Key + 2e6, I); }
			continue;
		}
		const double DX = FMath::Max3(X0 - Cam.X, Cam.X - (X0 + ChunkM), 0.0), DY = FMath::Max3(Y0 - Cam.Y, Cam.Y - (Y0 + ChunkM), 0.0);
		const double DZ = FMath::Max3(C.MinZ - Cam.Z, Cam.Z - C.MaxZ, 0.0);
		const double D = FMath::Sqrt(DX * DX + DY * DY + DZ * DZ);
		// Kept a few seconds out of range before they go
		if (C.bGrown && D > Range * 1.3)
		{
			if (C.FarSince < 0.0) { C.FarSince = Now; }
			if (Now - C.FarSince < KeepS) { bKept = true; }
			else if (Released < MaxRelease) { Release(C); ++Released; }
			else { bMoreToRelease = true; }
			continue;
		}
		C.FarSince = -1.0;
		if (!C.bGrown && D < Range) { Want.Emplace(D, I); }
		else if (C.bGrown && C.bStale && D < Range) { Want.Emplace(D + Range, I); }
	}
	// perf-cpu: the grown ones planted first, as many as fit the frame's budget (hedges.plant_ms, 3 ms; at least one)
	int32 Planted = 0;
	{
		const double Budget = T.F(TEXT("hedges.plant_ms"), 3.0f) * (Jobs.Num() + Want.Num() > 16 && !Terrain->IsCameraMovingFast() ? 1.7 : 1.0);   // perf-cpu: more while catching up
		const double P0 = FPlatformTime::Seconds();
		for (int32 J = 0; J < Jobs.Num();)
		{
			if (!Jobs[J]->bDone.load()) { ++J; continue; }
			if (Planted > 0 && (FPlatformTime::Seconds() - P0) * 1000.0 >= Budget) { break; }
			// perf-cpu: and at most a few chunks a frame (each is several new primitives: the render thread's visibility and ray
			// tracing paid 60-140 ms for a dozen at once while panning)
			if (Planted >= FMath::RoundToInt32(T.F(TEXT("hedges.plant_max"), 4.0f))) { break; }
			const TSharedPtr<FJob, ESPMode::ThreadSafe> Job = Jobs[J];
			Jobs.RemoveAt(J);
			FChunk& C = Chunks[Job->Chunk];
			if (C.bGrown && !Job->bSwap) { continue; }
			if (C.bGrown) { Release(C); }   // perf-cpu: the changed hedges take the old ones' place in the same frame
			Plant(C, Job->Grown);
			++Planted;
		}
		if (Planted > 0) { PlantMsAvg = FMath::Lerp(PlantMsAvg, (FPlatformTime::Seconds() - P0) * 1000.0 / Planted, 0.25); }
	}
	if (Want.Num() > 0)
	{
		Want.Sort([](const TPair<double, int32>& A, const TPair<double, int32>& B) { return A.Key < B.Key; });
		for (const FName& A : KindAsset) { if (!A.IsNone()) { Kind(A); } }   // the meshes are loaded here, before the workers grow
		if (Live == 0 && Jobs.Num() == 0)
		{
			// The first view all at once (no recording opens on bare fields).
			TArray<FGrown> Grown;
			Grown.SetNum(Want.Num());
			ParallelFor(Want.Num(), [&](int32 K) { Grow(Chunks[Want[K].Value], Grown[K]); });
			for (int32 K = 0; K < Want.Num(); ++K) { Plant(Chunks[Want[K].Value], Grown[K]); }
			Planted += Want.Num();
		}
		else
		{
			// perf-cpu: then grown on worker threads, a few at a time, the nearest first (zooming asked for dozens a frame)
			const int32 InFlight = FMath::Max(1, FMath::RoundToInt32(T.F(TEXT("hedges.chunks_per_frame"), 6.0f))) * (Want.Num() > 16 ? 2 : 1);
			for (const TPair<double, int32>& W : Want)
			{
				if (Jobs.Num() >= InFlight) { break; }
				if (Jobs.ContainsByPredicate([&W](const TSharedPtr<FJob, ESPMode::ThreadSafe>& J) { return J->Chunk == W.Value; })) { continue; }
				TSharedPtr<FJob, ESPMode::ThreadSafe> Job = MakeShared<FJob, ESPMode::ThreadSafe>();
				Job->Chunk = W.Value;
				Job->bSwap = Chunks[W.Value].bGrown;
				Chunks[W.Value].bStale = false;
				Jobs.Add(Job);
				const AWbHedges* Self = this;
				Async(EAsyncExecution::ThreadPool, [Self, Job]() { Self->Grow(Self->Chunks[Job->Chunk], Job->Grown); Job->bDone.store(true); });
			}
		}
	}
	bPending = Want.Num() > 0 || Jobs.Num() > 0 || bMoreToRelease || bKept;
	WB_COUNT(HedgeChunksPlanted, Planted);
	LogClock += DeltaTime;
	if (LogClock > 10.0)
	{
		LogClock = 0.0;
		UE_LOG(LogWb, Display, TEXT("LogWb: hedges: %d chunks drawn, %d pieces, %d chunks wanted"), Live, Instances, Want.Num());
	}
}
