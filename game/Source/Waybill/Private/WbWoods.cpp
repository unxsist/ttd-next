#include "WbWoods.h"
#include "WbProfile.h"
#include "WbAssets.h"
#include "WbCommon.h"
#include "WbSky.h"
#include "WbTerrain.h"
#include "WbTune.h"
#include "WbViewArea.h"
#include "WbWeather.h"

#include "Async/Async.h"
#include "Async/ParallelFor.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/PlayerController.h"

namespace
{
	float WoodRand(uint32 Seed, uint32 Salt)
	{
		uint32 H = Seed * 0x9E3779B9u + Salt * 0x85EBCA6Bu + 0x5A17E2B3u;
		H ^= H >> 15; H *= 0x2C1B3C6Du; H ^= H >> 12; H *= 0x297A2D39u; H ^= H >> 15;
		return float(H & 0xFFFFFF) / float(0x1000000);
	}
	enum : uint8 { FlagLeaf = 1, FlagEvergreen = 2 };
}

AWbWoods::AWbWoods()
{
	PrimaryActorTick.bCanEverTick = true;
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Static);
	SetRootComponent(Root);
}

bool AWbWoods::Build(AWbTerrain* InTerrain)
{
	Terrain = InTerrain;
	const FWbMapData& M = Terrain->GetLand().GetMap();
	if (M.ForestType.Num() != M.W * M.H) { return false; }
	const int32 TilesPer = FMath::RoundToInt32(ChunkM / 8.0);
	ChunksX = (M.W + TilesPer - 1) / TilesPer;
	ChunksY = (M.H + TilesPer - 1) / TilesPer;
	Chunks.SetNum(ChunksX * ChunksY);
	int32 Forest = 0, Used = 0;
	for (int32 CY = 0; CY < ChunksY; ++CY)
	{
		for (int32 CX = 0; CX < ChunksX; ++CX)
		{
			FChunk& C = Chunks[CY * ChunksX + CX];
			C.Cell = FIntPoint(CX, CY);
			C.MinZ = 1e9; C.MaxZ = -1e9;
			for (int32 TY = CY * TilesPer; TY < FMath::Min(M.H, (CY + 1) * TilesPer); ++TY)
			{
				for (int32 TX = CX * TilesPer; TX < FMath::Min(M.W, (CX + 1) * TilesPer); ++TX) { C.Trees += M.ForestType[M.TileIndex(TX, TY)] != 0 ? 1 : 0; }
			}
			// perf-cpu: the height range from the corners and the middle (the land's height at every forest tile was 10 s of a
			// 32 km region's load); enough to measure the camera's distance, with a margin.
			if (C.Trees > 0)
			{
				for (int32 K = 0; K < 5; ++K)
				{
					const double X = FMath::Min((CX + (K == 4 ? 0.5 : (K & 1))) * ChunkM, M.W * 8.0 - 1.0), Y = FMath::Min((CY + (K == 4 ? 0.5 : (K >> 1))) * ChunkM, M.H * 8.0 - 1.0);
					const double Z = Terrain->HeightAt(X, Y);
					C.MinZ = FMath::Min(C.MinZ, Z - 15.0); C.MaxZ = FMath::Max(C.MaxZ, Z + 45.0);
				}
			}
			Forest += C.Trees;
			Used += C.Trees > 0 ? 1 : 0;
		}
	}
	// perf-cpu: every forest type's art loaded now, so the kinds never change while worker threads grow chunks from them
	{
		bool bSeen[256] = {};
		for (const uint8 Ty : M.ForestType) { bSeen[Ty] = true; }
		for (int32 Ty = 1; Ty < 256; ++Ty) { if (bSeen[Ty]) { KindFor(uint8(Ty)); } }
	}
	UE_LOG(LogWb, Display, TEXT("LogWb: woods: %d forest tiles in %d of %d chunks of %.0f m; grown round the camera"), Forest, Used, Chunks.Num(), ChunkM);
	return Forest > 0;
}

const AWbWoods::FKind* AWbWoods::KindFor(uint8 Type)
{
	if (const FKind* Found = Kinds.Find(Type)) { return Found; }
	FKind& K = Kinds.Add(Type);
	const FWbMapData& M = Terrain->GetLand().GetMap();
	if (Type == 0 || int32(Type) - 1 >= M.ForestAsset.Num()) { return &K; }
	FWbAssets& Assets = FWbAssets::Get();
	const FWbAssetInfo* Info = Assets.Resolve(M.ForestAsset[Type - 1]);
	if (!Info) { UE_LOG(LogWb, Warning, TEXT("LogWb: woods: no art for %s"), *M.ForestAsset[Type - 1].ToString()); return &K; }
	if (UStaticMesh* Wood = Assets.LoadMesh(Info->Id)) { K.Pieces.Add({ Wood, FVector::ZeroVector, false, Info->bEvergreen }); }
	for (const FWbAssetPart& Part : Info->Parts)
	{
		const bool bLeaf = Part.Kind == TEXT("foliage") || Part.Kind == TEXT("blossom");
		if (!bLeaf) { continue; }
		if (UStaticMesh* Mesh = Assets.LoadMesh(Part.Mesh)) { K.Pieces.Add({ Mesh, FWbAssets::AssetToUE(Part.At), true, Info->bEvergreen }); }
	}
	return &K;
}

void AWbWoods::Grow(const FChunk& Chunk, float Share, FGrown& Out) const
{
	// Pure: reads the map, the land and the kinds already made (the game thread makes the kinds first).
	const FWbMapData& M = Terrain->GetLand().GetMap();
	const FWbTune& T = FWbTune::Get();
	const float PerTile = T.F(TEXT("woods.trees_per_tile"), 1.4f);
	const int32 TilesPer = FMath::RoundToInt32(ChunkM / 8.0);
	for (int32 TY = Chunk.Cell.Y * TilesPer; TY < FMath::Min(M.H, (Chunk.Cell.Y + 1) * TilesPer); ++TY)
	{
		for (int32 TX = Chunk.Cell.X * TilesPer; TX < FMath::Min(M.W, (Chunk.Cell.X + 1) * TilesPer); ++TX)
		{
			const int32 I = M.TileIndex(TX, TY);
			const uint8 Type = M.ForestType[I];
			if (Type == 0) { continue; }
			const FKind* K = Kinds.Find(Type);
			if (!K || K->Pieces.Num() == 0) { continue; }
			// Never on or beside anything built: a building, an industry, a station's part, a road, the railway (a tile that is
			// any of those, or touches one, grows no tree).
			bool bClear = true;
			for (int32 DY = -1; DY <= 1 && bClear; ++DY)
			{
				for (int32 DX = -1; DX <= 1 && bClear; ++DX)
				{
					if (!M.HasTile(TX + DX, TY + DY)) { continue; }
					const int32 N = M.TileIndex(TX + DX, TY + DY);
					const uint8 G = M.Ground[N];
					const bool bRoad = G == uint8(EWbGround::RoadCobble) || G == uint8(EWbGround::LaneDirt) || G == uint8(EWbGround::Paving) || G == uint8(EWbGround::Gravel);
					if (M.Flat[N] != 0 || bRoad || (M.Building.Num() == M.W * M.H && M.Building[N] != 0) || (M.Station.Num() == M.W * M.H && M.Station[N] != 0)) { bClear = false; }
				}
			}
			// roads-engine: nor within a motorway's corridor (its verges reach past the tiles beside it).
			if (bClear && M.RoadNear.Num() == M.W * M.H && M.RoadNear[I] != 0) { bClear = false; }
			if (!bClear) { continue; }
			const uint32 Seed = uint32(TX) * 73856093u ^ uint32(TY) * 19349663u ^ 0x2F1u;
			const float Want = PerTile * float(M.ForestDensity[I]) / 255.0f;
			const int32 Count = FMath::FloorToInt32(Want) + (WoodRand(Seed, 1) < FMath::Frac(Want) ? 1 : 0);
			for (int32 N = 0; N < Count; ++N)
			{
				if (WoodRand(Seed, 70 + N) > Share) { continue; }   // towards the edge of the range the wood thins into the canopy
				const double X = TX * 8.0 + 0.6 + 6.8 * WoodRand(Seed, 10 + N), Y = TY * 8.0 + 0.6 + 6.8 * WoodRand(Seed, 20 + N);
				const double Z = Terrain->HeightAt(X, Y) - 0.05;
				const float Scale = 0.82f + 0.42f * WoodRand(Seed, 30 + N);
				const FTransform Tree(FRotator(0.0, WoodRand(Seed, 40 + N) * 360.0, 0.0), Wb::ToUE(X, Y, Z), FVector(Scale));
				float Data[WbWeather::NumFloats];
				WbWeather::Fill(Data, WoodRand(Seed, 50 + N), 0.93f + 0.14f * WoodRand(Seed, 60 + N), FWbWeatherInstance());
				for (const FPiece& P : K->Pieces)
				{
					Out.Xf.FindOrAdd(P.Mesh).Add(FTransform(P.Offset) * Tree);
					const int32 Floats = P.bLeaf ? 3 : WbWeather::NumFloats;
					TArray<float>& D = Out.Data.FindOrAdd(P.Mesh);
					D.Append(Data, Floats);
					if (P.bLeaf) { D[D.Num() - 1] = 0.0f; }   // the third float of a crown, as the objects set it
					Out.Flags.FindOrAdd(P.Mesh) = uint8((P.bLeaf ? FlagLeaf : 0) | (P.bEvergreen ? FlagEvergreen : 0));
				}
			}
		}
	}
}

void AWbWoods::Plant(FChunk& Chunk, FGrown& Grown)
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
		C->SetNumCustomDataFloats(Floats);
		C->SetupAttachment(GetRootComponent());
		C->RegisterComponent();
		C->AddInstances(Pair.Value, false, true);
		const TArray<float>& D = Grown.Data.FindRef(Pair.Key);
		for (int32 I = 0; I < Pair.Value.Num() && (I + 1) * Floats <= D.Num(); ++I)
		{
			C->SetCustomData(I, MakeArrayView(&D[I * Floats], Floats), I + 1 == Pair.Value.Num());
		}
		if ((Flags & FlagLeaf) && !(Flags & FlagEvergreen))
		{
			C->ComponentTags.Add(TEXT("leaf"));
			C->SetVisibility(bLeavesShown);
		}
		Chunk.Components.Add(C);
		AllComponents.Add(C);
		Instances += Pair.Value.Num();
	}
	Chunk.bGrown = true;
	Chunk.bStale = false;
	++Live;
}

void AWbWoods::OnTilesChanged(const TArray<FIntPoint>& Tiles)
{
	// track (night 5): a tree grows on no tile that is, or touches, track (Grow); the chunks grown before the track was
	// laid are grown again (three tiles round: the forest a big curve's line clears beside its staircase).
	if (ChunksX <= 0 || ChunksY <= 0) { return; }
	const int32 TilesPer = FMath::RoundToInt32(ChunkM / 8.0);
	for (const FIntPoint& T : Tiles)
	{
		for (int32 CY = FMath::Max(0, (T.Y - 3) / TilesPer); CY <= FMath::Min(ChunksY - 1, (T.Y + 3) / TilesPer); ++CY)
		{
			for (int32 CX = FMath::Max(0, (T.X - 3) / TilesPer); CX <= FMath::Min(ChunksX - 1, (T.X + 3) / TilesPer); ++CX)
			{
				FChunk& C = Chunks[CY * ChunksX + CX];
				if (C.Trees == 0 || C.bStale) { continue; }
				C.bStale = true;
				++C.Gen;
				bPending = true;
			}
		}
	}
}

void AWbWoods::Release(FChunk& Chunk)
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

void AWbWoods::EndPlay(const EEndPlayReason::Type Reason)
{
	for (const TSharedPtr<FJob, ESPMode::ThreadSafe>& J : Jobs) { while (!J->bDone.load()) { FPlatformProcess::Sleep(0.0f); } }   // perf-cpu
	Jobs.Reset();
	Super::EndPlay(Reason);
}

void AWbWoods::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	WB_SCOPE(Woods);
	if (!Terrain || Chunks.Num() == 0) { return; }
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!PC || !PC->PlayerCameraManager) { return; }
	const FVector Cam = Wb::ToMap(PC->PlayerCameraManager->GetCameraLocation());
	const FWbTune& T = FWbTune::Get();
	const double Range = T.F(TEXT("woods.range_m"), 2500.0f);
	// Bare crowns in winter, as the objects' trees.
	if (const AWbSky* Sky = AWbSky::Get(this))
	{
		const bool bLeaves = Sky->GetState().Leaf > 0.004f;
		if (bLeaves != bLeavesShown)
		{
			bLeavesShown = bLeaves;
			for (UInstancedStaticMeshComponent* C : AllComponents) { if (C && C->ComponentHasTag(TEXT("leaf"))) { C->SetVisibility(bLeaves); } }
		}
	}
	// The chunks are looked at again when the camera has moved 16 m (65,536 of them on a 32 km map), or while some wait.
	// popin: or turned (the view area moves with the bearing and the pitch while the camera stays nearly put).
	const FRotator CamRot = PC->PlayerCameraManager->GetCameraRotation();
	const bool bTurned = FMath::Abs(FRotator::NormalizeAxis(CamRot.Yaw - LastRot.Yaw)) > 1.0 || FMath::Abs(CamRot.Pitch - LastRot.Pitch) > 1.0;
	if (FVector::DistSquared(Cam, LastCam) < 256.0 && !bPending && !bTurned) { return; }
	LastCam = Cam;
	LastRot = CamRot;
	// The trees are grown for the ground the picture shows and a margin round it (FWbViewArea), all of them, at every
	// zoom: nothing in view thins, swaps or goes when the camera's distance crosses a line. woods.view 0 is the old way
	// (a sphere round the camera).
	const bool bView = T.F(TEXT("woods.view"), 1.0f) > 0.5f;
	FWbViewArea Area;
	FBox2D Near(ForceInit);
	bool bTooFar = false;
	if (bView)
	{
		const AWbTerrain* Ter = Terrain;
		Area = FWbViewArea::Now(GetWorld(), [Ter](double X, double Y) { return Ter->HeightAt(X, Y); });
		if (!Area.bValid) { return; }
		// so far out that a tree is a pixel or two (the overview): the ground's canopy has it (ground.canopy_from_mpp)
		bTooFar = Area.MPerPx > T.F(TEXT("woods.max_mpp"), 2.5f);
		Near = Area.Bounds(Area.Margin + ChunkM);
	}
	const double LetGo = Area.Margin * T.F(TEXT("woods.let_go"), 1.6f) + ChunkM;
	TArray<TPair<double, int32>> Want;
	// perf-cpu: zooming lets hundreds of chunks go (or thins them) at once: a few dozen a frame
	const int32 MaxRelease = FMath::Max(1, FMath::RoundToInt32(T.F(TEXT("woods.release_per_frame"), 24.0f)));
	int32 Released = 0;
	bool bMoreToRelease = false, bKept = false;
	const double Now = FPlatformTime::Seconds();
	const double KeepS = T.F(TEXT("woods.keep_s"), 6.0f);
	for (int32 I = 0; I < Chunks.Num(); ++I)
	{
		FChunk& C = Chunks[I];
		if (C.Trees == 0) { continue; }
		const double X0 = C.Cell.X * ChunkM, Y0 = C.Cell.Y * ChunkM;
		if (bView)
		{
			const FVector2D Min(X0, Y0), Max(X0 + ChunkM, Y0 + ChunkM);
			// (past its own far point it goes at once, not after keep_s: the hand-over follows the zoom chunk by chunk)
			const bool bPast = !bTooFar && Area.PastFar(C.Cell, 1u, C.bGrown);
			const bool bNear = !bTooFar && !bPast && Near.Intersect(FBox2D(Min, Max));
			if (!C.bGrown && !bNear) { continue; }
			const double DV = bNear ? Area.DistToRect(Min, Max) : 1e9;
			if (C.bGrown)
			{
				if (DV > LetGo)
				{
					if (C.FarSince < 0.0) { C.FarSince = bPast ? Now - KeepS : Now; }
					if (Now - C.FarSince < KeepS) { bKept = true; }
					else if (Released < MaxRelease) { Release(C); ++Released; }
					else { bMoreToRelease = true; }
				}
				else
				{
					C.FarSince = -1.0;
					if (C.bStale) { C.WantShare = 1.0f; Want.Emplace(DV, I); }   // track (night 5): its tiles changed (kept or not, it is grown again)
					else if (C.Share < 0.99f && DV <= Area.Margin) { C.WantShare = 1.0f; Want.Emplace(1e7 + DV, I); }   // grown thin the old way
				}
			}
			else if (DV <= Area.Margin)
			{
				// in view first, the middle first; then the margin, the nearest to the view first
				const double Key = DV > 0.0 ? 1e6 + DV : FVector2D::Distance(FVector2D(X0 + ChunkM * 0.5, Y0 + ChunkM * 0.5), Area.Look);
				C.WantShare = 1.0f; C.FarSince = -1.0; Want.Emplace(Key, I);
			}
			continue;
		}
		const double DX = FMath::Max3(X0 - Cam.X, Cam.X - (X0 + ChunkM), 0.0), DY = FMath::Max3(Y0 - Cam.Y, Cam.Y - (Y0 + ChunkM), 0.0);
		const double DZ = FMath::Max3(C.MinZ - Cam.Z, Cam.Z - C.MaxZ, 0.0);
		const double D = FMath::Sqrt(DX * DX + DY * DY + DZ * DZ);
		// The outer quarter of the range thins out (a share of the trees), so the wood fades into the canopy the ground
		// draws beyond it instead of stopping at a line; a chunk that comes nearer is grown again fuller.
		const float Share = 1.0f - 0.85f * float(FMath::SmoothStep(Range * 0.7, Range * 1.05, D));
		// A chunk out of range is kept woods.keep_s (6 s) before it goes, so zooming out and in again finds its trees still
		// there; one whose share changes is grown again and swapped when the new one is ready (it was let go first: a hole
		// in the wood until it grew back)
		if (C.bGrown)
		{
			if (D > Range * 1.3)
			{
				if (C.FarSince < 0.0) { C.FarSince = Now; }
				if (Now - C.FarSince < KeepS) { bKept = true; }
				else if (Released < MaxRelease) { Release(C); ++Released; }
				else { bMoreToRelease = true; }
			}
			else
			{
				C.FarSince = -1.0;
				if (C.bStale) { C.WantShare = D < Range * 1.05 ? Share : C.Share; Want.Emplace(D, I); }   // track (night 5): its tiles changed
				else if (FMath::Abs(Share - C.Share) > 0.25f && D < Range * 1.05) { C.WantShare = Share; Want.Emplace(D + Range, I); }   // (after the bare ones)   // fuller as it nears, thinner as it goes
			}
		}
		if (!C.bGrown && D < Range * 1.05) { C.WantShare = Share; C.FarSince = -1.0; Want.Emplace(D, I); }
	}
	// perf-cpu: the grown ones planted first, as many as fit the frame's budget (woods.plant_ms, 3 ms; at least one)
	int32 Planted = 0;
	{
		// (perf-cpu: more while many wait, as after a zoom: the frame time the fixes won goes to filling the wood sooner)
		const double Budget = T.F(TEXT("woods.plant_ms"), 3.0f) * (Jobs.Num() + Want.Num() > 16 && !Terrain->IsCameraMovingFast() ? 1.7 : 1.0);
		const double P0 = FPlatformTime::Seconds();
		for (int32 J = 0; J < Jobs.Num();)
		{
			if (!Jobs[J]->bDone.load()) { ++J; continue; }
			if (Planted > 0 && (FPlatformTime::Seconds() - P0) * 1000.0 >= Budget) { break; }
			// perf-cpu: and at most a few chunks a frame (each is several new primitives: the render thread's visibility and ray
			// tracing paid 60-140 ms for a dozen at once while panning)
			if (Planted >= FMath::RoundToInt32(T.F(TEXT("woods.plant_max"), 4.0f))) { break; }
			const TSharedPtr<FJob, ESPMode::ThreadSafe> Job = Jobs[J];
			Jobs.RemoveAt(J);
			FChunk& C = Chunks[Job->Chunk];
			if (Job->Gen != C.Gen) { continue; }   // track (night 5): grown from tiles that changed since; asked for again
			if (C.bGrown && !C.bStale && FMath::Abs(C.Share - Job->Share) < 0.01f) { continue; }
			if (C.bGrown) { Release(C); }   // perf-cpu: the new share takes the old one's place in the same frame
			C.Share = Job->Share;
			Plant(C, Job->Grown);
			++Planted;
		}
		if (Planted > 0) { PlantMsAvg = FMath::Lerp(PlantMsAvg, (FPlatformTime::Seconds() - P0) * 1000.0 / Planted, 0.25); }
	}
	if (Want.Num() > 0)
	{
		Want.Sort([](const TPair<double, int32>& A, const TPair<double, int32>& B) { return A.Key < B.Key; });
		// The first view all at once (no recording opens on bare woods), then grown on worker threads a few at a time, the
		// nearest first (perf-cpu: zooming asked for dozens a frame, grown and planted here).
		const bool bFirst = Live == 0 && Jobs.Num() == 0;
		const int32 InFlight = FMath::Max(1, FMath::RoundToInt32(T.F(TEXT("woods.chunks_per_frame"), 4.0f))) * (Want.Num() > 16 ? 3 : 1);   // perf-cpu: catching up after a zoom
		if (!bFirst)
		{
			Want.RemoveAll([this](const TPair<double, int32>& W) { return Jobs.ContainsByPredicate([&W](const TSharedPtr<FJob, ESPMode::ThreadSafe>& J) { return J->Chunk == W.Value; }); });
		}
		const int32 Count = bFirst ? Want.Num() : FMath::Min(FMath::Max(0, InFlight - Jobs.Num()), Want.Num());
		for (int32 K = 0; K < Count; ++K)
		{
			// The kinds (meshes) are loaded here, on the game thread, before the growing on the workers.
			const FChunk& C = Chunks[Want[K].Value];
			const FWbMapData& M = Terrain->GetLand().GetMap();
			const int32 TilesPer = FMath::RoundToInt32(ChunkM / 8.0);
			for (int32 TY = C.Cell.Y * TilesPer; TY < FMath::Min(M.H, (C.Cell.Y + 1) * TilesPer); ++TY)
			{
				for (int32 TX = C.Cell.X * TilesPer; TX < FMath::Min(M.W, (C.Cell.X + 1) * TilesPer); ++TX) { if (const uint8 Ty = M.ForestType[M.TileIndex(TX, TY)]) { KindFor(Ty); } }
			}
		}
		if (bFirst)
		{
			TArray<FGrown> Grown;
			Grown.SetNum(Count);
			for (int32 K = 0; K < Count; ++K) { Chunks[Want[K].Value].Share = Chunks[Want[K].Value].WantShare; }
			ParallelFor(Count, [&](int32 K) { Grow(Chunks[Want[K].Value], Chunks[Want[K].Value].Share, Grown[K]); });
			for (int32 K = 0; K < Count; ++K) { Plant(Chunks[Want[K].Value], Grown[K]); }
			Planted += Count;
		}
		else
		{
			for (int32 K = 0; K < Count; ++K)
			{
				TSharedPtr<FJob, ESPMode::ThreadSafe> Job = MakeShared<FJob, ESPMode::ThreadSafe>();
				Job->Chunk = Want[K].Value;
				Job->Share = Chunks[Job->Chunk].WantShare;
				Job->Gen = Chunks[Job->Chunk].Gen;
				Jobs.Add(Job);
				const AWbWoods* Self = this;
				Async(EAsyncExecution::ThreadPool, [Self, Job]() { Self->Grow(Self->Chunks[Job->Chunk], Job->Share, Job->Grown); Job->bDone.store(true); });
			}
		}
	}
	bPending = Want.Num() > 0 || Jobs.Num() > 0 || bMoreToRelease || bKept;
	LogClock += DeltaTime;
	if (LogClock > 10.0)
	{
		LogClock = 0.0;
		UE_LOG(LogWb, Display, TEXT("LogWb: woods: %d chunks grown, %d trees' pieces, %d chunks wanted"), Live, Instances, Want.Num());
	}
}
