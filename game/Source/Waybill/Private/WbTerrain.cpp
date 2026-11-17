#include "WbTerrain.h"
#include "WbLoadSteps.h"
#include "WbProfile.h"
#include "WbCamera.h"
#include "WbCommon.h"
#include "WbGameMode.h"
#include "WbGroundCover.h"
#include "WbMeshBuild.h"
#include "WbObjects.h"
#include "WbTune.h"
#include "WbWoods.h"
#include "WbHedges.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/PlayerController.h"
#include "Engine/GameViewportClient.h"
#include "UnrealClient.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "TextureResource.h"
#include "Async/Async.h"
#include "Async/ParallelFor.h"
#include "RenderingThread.h"

AWbTerrain::AWbTerrain()
{
	PrimaryActorTick.bCanEverTick = true;
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Static);
	SetRootComponent(Root);
}

AWbTerrain* AWbTerrain::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (World)
	{
		for (TActorIterator<AWbTerrain> It(World); It; ++It)
		{
			return *It;
		}
	}
	return nullptr;
}

// ---- The quadtree of chunks round the camera (big maps and memory) -------------------------------------------

AWbTerrain::FChunk AWbTerrain::MakeChunk(uint64 Key) const
{
	FChunk C;
	C.Level = KeyLevel(Key);
	C.Size = NodeSize(C.Level);
	C.Origin = FVector2D(RootMin + KeyI(Key) * C.Size, RootMin + KeyJ(Key) * C.Size);
	C.Cells = FMath::RoundToInt32(64.0 / FWbTune::Get().F(TEXT("terrain.cell0_m"), 1.0f));
	return C;
}

bool AWbTerrain::EyeNow(FVector& OutEyeM) const
{
	const UWorld* World = GetWorld();
	if (const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr; PC && PC->PlayerCameraManager)
	{
		OutEyeM = Wb::ToMap(PC->PlayerCameraManager->GetCameraLocation());
		// Before the camera is placed it sits at the origin: look at the map's middle from high up instead.
		if (OutEyeM.IsNearlyZero(1.0)) { OutEyeM = FVector(MapSizeM * 0.5, MapSizeM * 0.5, FMath::Max(400.0, MapSizeM * 0.4)); return false; }
		return true;
	}
	OutEyeM = FVector(MapSizeM * 0.5, MapSizeM * 0.5, FMath::Max(400.0, MapSizeM * 0.4));
	return false;
}

void AWbTerrain::SelectLod(const FVector& EyeM)
{
	Wanted.Reset();
	PrevSplit = MoveTemp(Split);
	Split.Reset();
	LastEye = EyeM;
	// How big a cell may look: the camera's own lens and the screen's width (the game's long lens makes far land big).
	EyeFwd = FVector(0.0, 0.0, -1.0);
	double FovDeg = 15.0, Width = 1920.0;
	const UWorld* World = GetWorld();
	if (const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr; PC && PC->PlayerCameraManager)
	{
		const FVector F = PC->PlayerCameraManager->GetCameraRotation().Vector();
		EyeFwd = FVector(F.X, -F.Y, F.Z).GetSafeNormal();
		FovDeg = FMath::Clamp(double(PC->PlayerCameraManager->GetFOVAngle()), 1.0, 170.0);
	}
	if (GEngine && GEngine->GameViewport && GEngine->GameViewport->Viewport) { Width = FMath::Max(320.0, double(GEngine->GameViewport->Viewport->GetSizeXY().X)); }
	const FWbTune& T = FWbTune::Get();
	PixelAngle = FMath::DegreesToRadians(FovDeg) / Width;
	CellPx = FMath::Max(2.0, double(T.F(TEXT("terrain.cell_px"), 12.0f)));
	CellPxOff = FMath::Max(CellPx, double(T.F(TEXT("terrain.cell_px_off"), 48.0f)));
	// What counts as in view: the lens's angle times this, so a turn of the camera finds the land already fine.
	ViewCos = FMath::Cos(FMath::Min(PI * 0.5, FMath::DegreesToRadians(FovDeg) * 0.5 * FMath::Max(1.0, double(T.F(TEXT("terrain.view_margin"), 2.5f)))));
	SelectNode(RootLevel, 0, 0, EyeM);
}

void AWbTerrain::SelectNode(int32 Level, int32 I, int32 J, const FVector& EyeM)
{
	const double S = NodeSize(Level);
	const double X0 = RootMin + I * S, Y0 = RootMin + J * S, X1 = X0 + S, Y1 = Y0 + S;
	const double DomainMax = KindMin + KindSize;
	if (X0 >= DomainMax || Y0 >= DomainMax || X1 <= KindMin || Y1 <= KindMin) { return; }   // beyond the scenery: nothing drawn
	// The finest level a node may split to: the map itself 0 (1 m cells), its first 512 m of scenery 2 (4 m), beyond 4 (16 m).
	auto Outside = [&](double M) { return X1 <= -M || Y1 <= -M || X0 >= MapSizeM + M || Y0 >= MapSizeM + M; };
	const int32 MinLevel = Outside(512.0) ? 4 : Outside(0.0) ? 2 : 0;
	const uint64 Key = NodeKey(Level, I, J);
	if (Level > MinLevel)
	{
		const double CX = FMath::Clamp(EyeM.X, X0, X1), CY = FMath::Clamp(EyeM.Y, Y0, Y1);
		const double GZ = Land.Height(CX, CY);
		const double DZ = FMath::Max(0.0, EyeM.Z - GZ);
		const double D = FMath::Max(1.0, FMath::Sqrt(FMath::Square(EyeM.X - CX) + FMath::Square(EyeM.Y - CY) + DZ * DZ));
		// In view: the node's middle within the widened lens, allowing for the node's own size.
		const FVector Mid((X0 + X1) * 0.5, (Y0 + Y1) * 0.5, GZ);
		const FVector To = Mid - EyeM;
		const double Dist = To.Size();
		const double Radius = S * 0.7071;
		bool bInView = Dist <= Radius * 1.05;
		if (!bInView)
		{
			const double C = FVector::DotProduct(To / Dist, EyeFwd);
			const double Spread = FMath::Asin(FMath::Min(1.0, Radius / Dist));
			bInView = FMath::Acos(FMath::Clamp(C, -1.0, 1.0)) - Spread <= FMath::Acos(ViewCos);
		}
		const double CellPixels = (S / 64.0) / (D * PixelAngle);
		// A node split last time stays split until its cells are a quarter under the limit: a camera that hovers at a
		// level's edge does not rebuild the same chunks back and forth.
		const double Limit = (bInView ? CellPx : CellPxOff) * (PrevSplit.Contains(Key) ? 0.75 : 1.0);
		if (CellPixels > Limit)
		{
			Split.Add(Key);
			for (int32 K = 0; K < 4; ++K) { SelectNode(Level - 1, I * 2 + (K & 1), J * 2 + (K >> 1), EyeM); }
			return;
		}
	}
	Wanted.Add(Key);
}

bool AWbTerrain::Covered(uint64 Key) const
{
	if (Wanted.Contains(Key)) { return Live.Contains(Key); }
	if (Split.Contains(Key))
	{
		const int32 L = KeyLevel(Key), I = KeyI(Key), J = KeyJ(Key);
		for (int32 K = 0; K < 4; ++K) { if (!Covered(NodeKey(L - 1, I * 2 + (K & 1), J * 2 + (K >> 1)))) { return false; } }
	}
	return true;
}

int32 AWbTerrain::NumMissingChunks() const
{
	int32 N = 0;
	for (uint64 K : Wanted) { N += Live.Contains(K) ? 0 : 1; }
	return N;
}

bool AWbTerrain::TrackReady()
{
	if (!SimBridge || SimBridge->HasTrackNow()) { TrackWaitSince = -1.0; return true; }
	const double Now = FPlatformTime::Seconds();
	if (TrackWaitSince < 0.0) { TrackWaitSince = Now; }
	if (Now - TrackWaitSince > 1.0) { TrackWaitSince = -1.0; return true; }   // (no railway to hand it over: the bridge builds it)
	return false;
}

bool AWbTerrain::IsCameraMovingFast() const
{
	const FWbTune& T = FWbTune::Get();
	return ZoomRate > T.F(TEXT("terrain.zooming_rate"), 0.4f) || PanRate > T.F(TEXT("terrain.panning_rate"), 0.4f);
}

void AWbTerrain::RetireChunkComponent(UStaticMeshComponent* Component)
{
	UStaticMesh* Mesh = Component->GetStaticMesh();
	ChunkComponents.Remove(Component);
	Component->DestroyComponent();
	// only the meshes made here (WbMesh::Finish with this actor as their outer), never an asset
	if (Mesh && Mesh->GetOuter() == this && FWbTune::Get().F(TEXT("terrain.retire_meshes"), 1.0f) > 0.5f) { RetiredPending.Add(Mesh); }
}

void AWbTerrain::StepRetired()
{
	if (RetiredReleasing.Num() > 0 && ReleasingFence.IsFenceComplete())
	{
		for (UStaticMesh* Mesh : RetiredReleasing) { if (Mesh) { Mesh->SetRenderData(nullptr); } }   // its GPU resources are gone: the CPU copy now
		RetiredReleasing.Reset();
	}
	if (RetiredSettling.Num() > 0 && SettlingFence.IsFenceComplete() && RetiredReleasing.Num() == 0)
	{
		for (UStaticMesh* Mesh : RetiredSettling) { if (Mesh) { Mesh->ReleaseResources(); } }
		RetiredReleasing = MoveTemp(RetiredSettling);
		RetiredSettling.Reset();
		ReleasingFence.BeginFence();
	}
	if (RetiredPending.Num() > 0 && RetiredSettling.Num() == 0)
	{
		RetiredSettling = MoveTemp(RetiredPending);
		RetiredPending.Reset();
		SettlingFence.BeginFence();
	}
}

void AWbTerrain::DropChunk(uint64 Key)
{
	if (FChunk* C = Live.Find(Key))
	{
		if (C->Component) { RetireChunkComponent(C->Component); }
		Live.Remove(Key);
		++Dropped;
	}
}

int32 AWbTerrain::StreamChunks(double BudgetMs, int32 MinBuilds)
{
	const double T0 = FPlatformTime::Seconds();
	TArray<TPair<double, uint64>> Missing;
	for (uint64 K : Wanted)
	{
		if (Live.Contains(K)) { continue; }
		const double S = NodeSize(KeyLevel(K));
		const double CX = RootMin + (KeyI(K) + 0.5) * S, CY = RootMin + (KeyJ(K) + 0.5) * S;
		// Nearest for its size first: what fills the most of the screen.
		Missing.Emplace(FVector::Dist(LastEye, FVector(CX, CY, LastEye.Z > 0 ? 0.0 : LastEye.Z)) / S, K);
	}
	Missing.Sort([](const TPair<double, uint64>& A, const TPair<double, uint64>& B) { return A.Key < B.Key; });
	int32 Built = 0;
	int32 Next = 0;
	const bool bSync = MinBuilds > 1000;   // the first build of a map: everything at once, here
	if (!bSync)
	{
		// big maps and memory: the geometry and the mesh description of a chunk are made by jobs on the worker threads
		// while the game goes on; here only finished jobs are made into meshes, inside the frame's budget.
		for (int32 J = 0; J < Jobs.Num();)
		{
			if (!Jobs[J]->bDone.load()) { ++J; continue; }
			// perf-cpu: stop before a chunk would run past the budget (by what finishing one has cost lately), not after
			if (Built >= MinBuilds && (FPlatformTime::Seconds() - T0) * 1000.0 + JobFinishMsAvg >= BudgetMs) { break; }
			const TSharedPtr<FChunkJob, ESPMode::ThreadSafe> Job = Jobs[J];
			Jobs.RemoveAt(J);
			if (Job->bStale || Job->Rev != LandRev) { continue; }   // the land changed meanwhile
			FChunk* Old = Job->bRebuild ? Live.Find(Job->Key) : nullptr;
			if (Job->bRebuild ? Old == nullptr : Live.Contains(Job->Key)) { continue; }   // gone since, or built already
			const double F0 = FPlatformTime::Seconds();
			UStaticMesh* Mesh = WbMesh::Finish(this, Job->Desc, Job->Bounds, TerrainMaterial, true);
			StreamMeshMs += (FPlatformTime::Seconds() - F0) * 1000.0;
			StreamGeoMs += Job->Ms;
			if (Old) { AttachChunkMesh(*Old, Mesh); }
			else
			{
				AttachChunkMesh(Job->Chunk, Mesh);
				Live.Add(Job->Key, Job->Chunk);
			}
			++Built;
			JobFinishMsAvg = FMath::Lerp(JobFinishMsAvg, (FPlatformTime::Seconds() - F0) * 1000.0, 0.1);
		}
		const int32 MaxJobs = FMath::Max(1, FMath::RoundToInt32(FWbTune::Get().F(TEXT("terrain.jobs"), 12.0f))) * (Missing.Num() > 48 ? 2 : 1);
		TSet<uint64> InFlight;   // perf-cpu: (a predicate over the jobs for each missing chunk: thousands a frame while zooming)
		for (const TSharedPtr<FChunkJob, ESPMode::ThreadSafe>& J : Jobs) { if (!J->bStale) { InFlight.Add(J->Key); } }
		for (const TPair<double, uint64>& M : Missing)
		{
			if (Jobs.Num() >= MaxJobs) { break; }
			if (InFlight.Contains(M.Value)) { continue; }
			TSharedPtr<FChunkJob, ESPMode::ThreadSafe> Job = MakeShared<FChunkJob, ESPMode::ThreadSafe>();
			Job->Key = M.Value;
			Job->Chunk = MakeChunk(M.Value);
			Job->Rev = LandRev;
			Jobs.Add(Job);
			const AWbTerrain* Self = this;
			Async(EAsyncExecution::ThreadPool, [Job, Self]()
			{
				const double G0 = FPlatformTime::Seconds();
				TArray<FWbMeshVertex> Verts;
				TArray<uint32> Inds;
				Self->ChunkGeometry(Job->Chunk, Verts, Inds);
				WbMesh::Describe(Verts, Inds, Job->Desc, Job->Bounds);
				Job->Ms = (FPlatformTime::Seconds() - G0) * 1000.0;
				Job->bDone.store(true);
			});
		}
		Next = Missing.Num();
	}
	while (Next < Missing.Num())
	{
		WbLoad::Pump();   // perf-cpu: the first build of a big map's land is seconds of this
		if (Built >= MinBuilds && (FPlatformTime::Seconds() - T0) * 1000.0 >= BudgetMs) { break; }
		// A batch: the geometry of several chunks worked out at once on the worker threads (the land's heights and
		// normals), then each made into a mesh here. As many as the time left is expected to hold.
		const double Left = FMath::Max(0.0, BudgetMs - (FPlatformTime::Seconds() - T0) * 1000.0);
		const int32 Want = FMath::Clamp(FMath::FloorToInt32(Left / FMath::Max(0.3, FinishMsAvg)), FMath::Max(1, MinBuilds - Built), 64);
		const int32 Count = FMath::Min(Want, Missing.Num() - Next);
		TArray<FChunk> Batch;
		TArray<FMeshDescription> Descs;
		TArray<FBox3f> Bounds;
		Batch.SetNum(Count); Descs.SetNum(Count); Bounds.SetNum(Count);
		for (int32 K = 0; K < Count; ++K) { Batch[K] = MakeChunk(Missing[Next + K].Value); }
		const double G0 = FPlatformTime::Seconds();
		ParallelFor(Count, [&](int32 K)
		{
			TArray<FWbMeshVertex> Verts;
			TArray<uint32> Inds;
			ChunkGeometry(Batch[K], Verts, Inds);
			WbMesh::Describe(Verts, Inds, Descs[K], Bounds[K]);
		});
		StreamGeoMs += (FPlatformTime::Seconds() - G0) * 1000.0;
		for (int32 K = 0; K < Count; ++K)
		{
			const double F0 = FPlatformTime::Seconds();
			UStaticMesh* Mesh = WbMesh::Finish(this, Descs[K], Bounds[K], TerrainMaterial, true);
			StreamMeshMs += (FPlatformTime::Seconds() - F0) * 1000.0;
			AttachChunkMesh(Batch[K], Mesh);
			FinishMsAvg = FMath::Lerp(FinishMsAvg, (FPlatformTime::Seconds() - F0) * 1000.0, 0.1);
			Live.Add(Missing[Next + K].Value, Batch[K]);
			++Built;
		}
		Next += Count;
	}
	if (Built > 0 || Missing.Num() == 0)
	{
		// Drop what is no longer wanted once what replaces it is there.
		TArray<uint64> Drop;
		for (const TPair<uint64, FChunk>& P : Live)
		{
			const uint64 K = P.Key;
			if (Wanted.Contains(K)) { continue; }
			if (Split.Contains(K)) { if (Covered(K)) { Drop.Add(K); } continue; }
			bool bReplaced = true;   // outside the domain now, unless an ancestor is wanted and not built yet
			for (int32 L = KeyLevel(K) + 1, I = KeyI(K) >> 1, J = KeyJ(K) >> 1; L <= RootLevel; ++L, I >>= 1, J >>= 1)
			{
				const uint64 A = NodeKey(L, I, J);
				if (Wanted.Contains(A)) { bReplaced = Live.Contains(A); break; }
			}
			if (bReplaced) { Drop.Add(K); }
		}
		for (uint64 K : Drop) { DropChunk(K); }
	}
	return Built;
}

void AWbTerrain::ForEachLiveIn(double X0, double Y0, double X1, double Y1, TFunctionRef<void(uint64)> Do) const
{
	TArray<uint64> Keys;
	for (const TPair<uint64, FChunk>& P : Live)
	{
		const FChunk& Chunk = P.Value;
		// One cell of margin: normals at a chunk's edge read their neighbours' heights.
		const double M = Chunk.Size / Chunk.Cells;
		if (Chunk.Origin.X - M < X1 && Chunk.Origin.X + Chunk.Size + M > X0 && Chunk.Origin.Y - M < Y1 && Chunk.Origin.Y + Chunk.Size + M > Y0) { Keys.Add(P.Key); }
	}
	for (uint64 K : Keys) { Do(K); }
}

namespace
{
	/** A texture of plain numbers the material reads as they are (no compression, no mips, never streamed). */
	UTexture2D* TerrainDataTexture(int32 N, const TArray<FColor>& Pixels, TextureFilter Filter, const TCHAR* Name)
	{
		UTexture2D* Tex = UTexture2D::CreateTransient(N, N, PF_B8G8R8A8, Name);
		Tex->SRGB = false;
		Tex->Filter = Filter;
		Tex->AddressX = TA_Clamp;
		Tex->AddressY = TA_Clamp;
		Tex->NeverStream = true;
		Tex->CompressionSettings = TC_VectorDisplacementmap;
		void* Data = Tex->GetPlatformData()->Mips[0].BulkData.Lock(LOCK_READ_WRITE);
		FMemory::Memcpy(Data, Pixels.GetData(), Pixels.Num() * sizeof(FColor));
		Tex->GetPlatformData()->Mips[0].BulkData.Unlock();
		Tex->UpdateResource();
		// big maps and memory: the texture is made from Pixels and later changed through UpdateTextureRegions from the same
		// arrays, so its own copy of the texels is not needed once the GPU has them (it was a third copy: 0.7 GB on the 4 km map).
		if (FWbTune::Get().F(TEXT("terrain.free_texel_copies"), 1.0f) > 0.5f)
		{
			FlushRenderingCommands();
			Tex->GetPlatformData()->Mips[0].BulkData.RemoveBulkData();
		}
		return Tex;
	}

	void TerrainUploadAll(UTexture2D* Tex, const TArray<FColor>& Pixels, int32 N)
	{
		FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(0, 0, 0, 0, N, N);
		Tex->UpdateTextureRegions(0, 1, Region, N * sizeof(FColor), sizeof(FColor), reinterpret_cast<uint8*>(const_cast<FColor*>(Pixels.GetData())),
			[](uint8*, const FUpdateTextureRegion2D* Regions) { delete Regions; });
	}
}

FBox2D AWbTerrain::GroundWindowAt(const FVector2D& Focus) const
{
	// big maps and memory: the ground's fine fields (0.5 m) cover a square round the camera, not the map. A map that
	// fits the square whole gets the whole map, as before (Hollowbrook, Marlvale at High).
	const double Size = FMath::Max(512.0, double(FWbTune::Get().F(TEXT("ground.window_m"), 2048.0f)));
	const double MapSize = Map.IsValid() ? FMath::Max(Map->SizeX(), Map->SizeY()) : 0.0;
	if (MapSize + 2.0 * FWbGround::Margin <= Size + 1e-3) { return FBox2D(ForceInit); }
	// On a 64 m grid, so a small pan does not move it.
	const double X0 = FMath::RoundToDouble((Focus.X - Size * 0.5) / 64.0) * 64.0, Y0 = FMath::RoundToDouble((Focus.Y - Size * 0.5) / 64.0) * 64.0;
	return FBox2D(FVector2D(X0, Y0), FVector2D(X0 + Size, Y0 + Size));
}

FVector2D AWbTerrain::FocusNow() const
{
	if (const AWbCameraPawn* Cam = AWbCameraPawn::Get(this)) { return Cam->GetPose().Look; }
	if (AWbCameraPawn::bHaveStartLook) { return AWbCameraPawn::StartLook; }
	return FVector2D(MapSizeM * 0.5, MapSizeM * 0.5);
}

void AWbTerrain::SetGroundParams()
{
	if (!TerrainMaterial) { return; }
	TerrainMaterial->SetTextureParameterValue(TEXT("GroundA"), GroundMapA);
	TerrainMaterial->SetTextureParameterValue(TEXT("GroundB"), GroundMapB);
	TerrainMaterial->SetVectorParameterValue(TEXT("GroundRect"),
		FLinearColor(float(Ground.Min * Wb::CmPerM), float(-(Ground.MinYM + Ground.Size()) * Wb::CmPerM), float(1.0 / (Ground.Size() * Wb::CmPerM)), float(Ground.N)));
}

void AWbTerrain::UploadGround()
{
	if (GroundMapA && GroundMapA->GetSizeX() == Ground.N)
	{
		TerrainUploadAll(GroundMapA, GroundPixelsA, Ground.N);
		TerrainUploadAll(GroundMapB, GroundPixelsB, Ground.N);
	}
	else
	{
		GroundMapA = TerrainDataTexture(Ground.N, GroundPixelsA, TF_Bilinear, TEXT("WbGroundMapA"));
		GroundMapB = TerrainDataTexture(Ground.N, GroundPixelsB, TF_Bilinear, TEXT("WbGroundMapB"));
		// perf-cpu: a square that follows the camera gets its back pair now, at load (the moves go to it a slice a frame)
		if (Ground.bWindowed && FWbTune::Get().F(TEXT("ground.sliced_upload"), 1.0f) > 0.5f)
		{
			GroundBackA = TerrainDataTexture(Ground.N, GroundPixelsA, TF_Bilinear, TEXT("WbGroundBackA"));
			GroundBackB = TerrainDataTexture(Ground.N, GroundPixelsB, TF_Bilinear, TEXT("WbGroundBackB"));
		}
	}
	SetGroundParams();
}

void AWbTerrain::BuildGround()
{
	WaitGround();
	TArray<FWbTrackLine> Lines;
	TArray<FWbTrackStructure> Structures;
	if (SimBridge)
	{
		SimBridge->GetTrack(Lines, Structures);
	}
	// perf-cpu: built on a worker while the window keeps answering (seconds on a big map); the land does not change meanwhile.
	const FBox2D Window = GroundWindowAt(FocusNow());
	WbLoad::Step(TEXT("Laying the ground"), 0.4f);
	WbLoad::OffThread([this, &Lines, Window]() { Ground.Build(Land, Lines, Window); Ground.Encode(GroundPixelsA, GroundPixelsB); });
	UploadGround();
}

void AWbTerrain::WaitChunkJobs()
{
	// The jobs read the land: whatever changes it waits for them, and their meshes (of the old land) are not used.
	for (const TSharedPtr<FChunkJob, ESPMode::ThreadSafe>& J : Jobs) { while (!J->bDone.load()) { FPlatformProcess::Sleep(0.0f); } }
	Jobs.Reset();
	++LandRev;
}

void AWbTerrain::StaleJobsIn(double X0, double Y0, double X1, double Y1)
{
	for (const TSharedPtr<FChunkJob, ESPMode::ThreadSafe>& J : Jobs)
	{
		const FChunk& C = J->Chunk;
		if (C.Origin.X <= X1 && C.Origin.X + C.Size >= X0 && C.Origin.Y <= Y1 && C.Origin.Y + C.Size >= Y0) { J->bStale = true; }
	}
}

void AWbTerrain::QueueRebuildJob(uint64 Key)
{
	const FChunk* C = Live.Find(Key);
	if (!C) { return; }
	for (const TSharedPtr<FChunkJob, ESPMode::ThreadSafe>& J : Jobs) { if (J->Key == Key) { J->bStale = true; } }   // the newer land wins
	TSharedPtr<FChunkJob, ESPMode::ThreadSafe> Job = MakeShared<FChunkJob, ESPMode::ThreadSafe>();
	Job->Key = Key;
	Job->Chunk = *C;
	Job->Chunk.Component = nullptr;
	Job->Rev = LandRev;
	Job->bRebuild = true;
	Jobs.Add(Job);
	const AWbTerrain* Self = this;
	Async(EAsyncExecution::ThreadPool, [Job, Self]()
	{
		const double G0 = FPlatformTime::Seconds();
		TArray<FWbMeshVertex> Verts;
		TArray<uint32> Inds;
		Self->ChunkGeometry(Job->Chunk, Verts, Inds);
		WbMesh::Describe(Verts, Inds, Job->Desc, Job->Bounds);
		Job->Ms = (FPlatformTime::Seconds() - G0) * 1000.0;
		Job->bDone.store(true);
	});
}

void AWbTerrain::EndPlay(const EEndPlayReason::Type Reason)
{
	WaitGround();
	WaitChunkJobs();
	Super::EndPlay(Reason);
}

void AWbTerrain::WaitGround()
{
	while (GroundReaders.load() > 0) { FPlatformProcess::Sleep(0.0f); }   // the life's grid being built off the thread
	if (Jobs.Num() > 0) { WaitChunkJobs(); }
	if (!NextGround.IsValid()) { return; }
	GroundTask.Wait();
	FinishGround();
}

void AWbTerrain::FinishGround()
{
	// The square built on a worker thread takes over: its fields, its textures and their place in the material.
	TSharedPtr<FNextGround> Next = MoveTemp(NextGround);
	NextGround.Reset();
	GroundTask = TFuture<void>();
	if (!Next.IsValid()) { return; }
	if (RetiredGround.IsValid()) { RetiredFence.Wait(); RetiredGround.Reset(); }   // (rare: two moves inside a frame or two)
	Swap(Ground, Next->Ground);
	Swap(GroundPixelsA, Next->PixelsA);
	Swap(GroundPixelsB, Next->PixelsB);
	RetiredGround = Next;   // now the old square: freed by FollowGround off the game thread
	RetiredFence.BeginFence();
	if (Next->bSameSquare && GroundSlice < 0 && GroundMapA && GroundMapB && GroundMapA->GetSizeX() == Ground.N)
	{
		// perf-cpu: the square stayed where it was: only the rectangle that changed goes to the card (the whole square was
		// 2 x 64 MB on the render thread every few seconds while the towns built in view: 150-280 ms render frames)
		const FIntRect& D = Next->Diff;
		if (D.Min.X <= D.Max.X && D.Min.Y <= D.Max.Y)
		{
			for (int32 Pass = 0; Pass < 2; ++Pass)
			{
				FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(D.Min.X, D.Min.Y, D.Min.X, D.Min.Y, D.Max.X - D.Min.X + 1, D.Max.Y - D.Min.Y + 1);
				(Pass == 0 ? GroundMapA : GroundMapB)->UpdateTextureRegions(0, 1, Region, Ground.N * sizeof(FColor), sizeof(FColor),
					reinterpret_cast<uint8*>((Pass == 0 ? GroundPixelsA : GroundPixelsB).GetData()), [](uint8*, const FUpdateTextureRegion2D* Regions) { delete Regions; });
			}
		}
		SetGroundParams();
	}
	else if (GroundMapA && GroundMapA->GetSizeX() == Ground.N && GroundBackA && GroundBackA->GetSizeX() == Ground.N)
	{
		GroundSlice = 0;   // perf-cpu: the moved square into the back pair, a slice a frame (StepGroundSlices)
		StepGroundSlices();
	}
	else
	{
		UploadGround();
	}
	++GroundRevision;
	// perf-cpu: the places redone on the old fields while these were built (the land does not wait for this worker)
	DirtyPlaces.Append(PlacesDuringGround);
	PlacesDuringGround.Reset();
	UE_LOG(LogWb, Display, TEXT("LogWb: ground: the fine fields moved to (%.0f, %.0f) .. (%.0f, %.0f), built off the game thread in %.0f ms"),
		Ground.Min, Ground.MinYM, Ground.Min + Ground.Size(), Ground.MinYM + Ground.Size(), Next->Ms);
}

void AWbTerrain::StepGroundSlices()
{
	if (GroundSlice < 0 || !GroundBackA || !GroundBackB) { GroundSlice = -1; return; }
	const int32 N = Ground.N;
	const int32 J0 = GroundSlice * N / GroundSlices, J1 = (GroundSlice + 1) * N / GroundSlices;
	for (int32 Pass = 0; Pass < 2 && J1 > J0; ++Pass)
	{
		FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(0, J0, 0, J0, N, J1 - J0);
		(Pass == 0 ? GroundBackA : GroundBackB)->UpdateTextureRegions(0, 1, Region, N * sizeof(FColor), sizeof(FColor),
			reinterpret_cast<uint8*>((Pass == 0 ? GroundPixelsA : GroundPixelsB).GetData()), [](uint8*, const FUpdateTextureRegion2D* Regions) { delete Regions; });
	}
	if (++GroundSlice < GroundSlices) { return; }
	// complete: the material takes the new pair and the new square together; the old pair is the next back one
	Swap(GroundMapA, GroundBackA);
	Swap(GroundMapB, GroundBackB);
	SetGroundParams();
	GroundSlice = -1;
}

void AWbTerrain::FollowGround()
{
	if (RetiredGround.IsValid() && RetiredFence.IsFenceComplete())
	{
		Async(EAsyncExecution::ThreadPool, [Old = MoveTemp(RetiredGround)]() mutable { Old.Reset(); });
		RetiredGround.Reset();
	}
	if (GroundSlice >= 0) { StepGroundSlices(); return; }   // perf-cpu: a moved square still going to the card
	if (NextGround.IsValid())
	{
		if (GroundTask.IsReady() && GroundReaders.load() == 0) { FinishGround(); }
		return;
	}
	if (!Ground.IsValid() || !Map.IsValid()) { return; }
	const FVector2D Focus = FocusNow();
	const FBox2D Want = GroundWindowAt(Focus);
	// perf-cpu: the towns change kinds every second or so on a big map; the fields (1.5 s on a worker) follow at most every
	// few seconds (ground.dirty_every_s, 4): the old ones show meanwhile. A move of the window is never held back.
	bool bForDirty = bGroundDirty && FPlatformTime::Seconds() - GroundStartedAt >= FWbTune::Get().F(TEXT("ground.dirty_every_s"), 4.0f);
	if (!bForDirty)
	{
		if (!Want.bIsValid) { return; }
		// Move when the camera's look-at point is more than a fifth of the square from its middle (so the cover in view,
		// which grows only inside the square, always has half a kilometre of it ahead).
		const double Size = Ground.Size(), Q = Size * 0.3;
		if (Ground.bWindowed && Focus.X > Ground.Min + Q && Focus.X < Ground.Min + Size - Q && Focus.Y > Ground.MinYM + Q && Focus.Y < Ground.MinYM + Size - Q) { return; }
	}
	if (!TrackReady()) { return; }   // perf-cpu: the railway's geometry of the new track first (next frame)
	bGroundDirty = false;   // (a move reads the land as it is now: the kinds' change is in it too)
	GroundStartedAt = FPlatformTime::Seconds();
	TSharedPtr<FNextGround> Next = MakeShared<FNextGround>();
	if (SimBridge) { TArray<FWbTrackStructure> Structures; SimBridge->GetTrack(Next->Lines, Structures); }
	NextGround = Next;
	const FWbLand* LandPtr = &Land;
	// The worker reads the land and the map; everything that changes them waits for it first (WaitGround).
	// perf-cpu: the same square as now (a rebuild for the towns' changes, not a move): the worker also finds what differs
	const bool bSame = Ground.N > 0 && ((!Ground.bWindowed && !Want.bIsValid) || (Ground.bWindowed && Want.bIsValid
		&& FMath::IsNearlyEqual(FMath::FloorToDouble(Want.Min.X / FWbGround::Cell) * FWbGround::Cell, Ground.Min, 0.01)
		&& FMath::IsNearlyEqual(FMath::FloorToDouble(Want.Min.Y / FWbGround::Cell) * FWbGround::Cell, Ground.MinYM, 0.01)));
	Next->bSameSquare = bSame;
	const TArray<FColor>* OldA = bSame ? &GroundPixelsA : nullptr;
	const TArray<FColor>* OldB = bSame ? &GroundPixelsB : nullptr;
	GroundTask = Async(EAsyncExecution::ThreadPool, [Next, LandPtr, Want, OldA, OldB]()
	{
		const double T0 = FPlatformTime::Seconds();
		Next->Ground.Build(*LandPtr, Next->Lines, Want);
		Next->Ground.Encode(Next->PixelsA, Next->PixelsB);
		if (OldA && OldB && OldA->Num() == Next->PixelsA.Num() && OldB->Num() == Next->PixelsB.Num() && Next->Ground.N > 0)
		{
			// (the old arrays are the drawn ones: the game thread only touches them in a place's redo, which is played again on these)
			const int32 N = Next->Ground.N;
			FIntRect D(N, N, -1, -1);
			for (int32 J = 0; J < N; ++J)
			{
				const FColor* A0 = OldA->GetData() + J * N; const FColor* A1 = Next->PixelsA.GetData() + J * N;
				const FColor* B0 = OldB->GetData() + J * N; const FColor* B1 = Next->PixelsB.GetData() + J * N;
				if (FMemory::Memcmp(A0, A1, N * sizeof(FColor)) == 0 && FMemory::Memcmp(B0, B1, N * sizeof(FColor)) == 0) { continue; }
				D.Min.Y = FMath::Min(D.Min.Y, J); D.Max.Y = FMath::Max(D.Max.Y, J);
				for (int32 I = 0; I < N; ++I) { if (A0[I] != A1[I] || B0[I] != B1[I]) { D.Min.X = FMath::Min(D.Min.X, I); D.Max.X = FMath::Max(D.Max.X, I); } }
			}
			Next->Diff = D;
		}
		else { Next->bSameSquare = false; }
		Next->Ms = (FPlatformTime::Seconds() - T0) * 1000.0;
	});
}

void AWbTerrain::ApplyTune()
{
	// The ground's look constants, live: wb.Set ground.<key> <value> or a --tune file (docs/spikes/08-ground.md).
	const FWbTune& T = FWbTune::Get();
	TuneRevision = T.Revision;
	if (!TerrainMaterial)
	{
		return;
	}
	FLinearColor C = T.C(TEXT("ground.grass_tint"), FLinearColor(1.0f, 1.0f, 1.0f));
	TerrainMaterial->SetVectorParameterValue(TEXT("Tune0"), FLinearColor(C.R, C.G, C.B, T.F(TEXT("ground.mottle"), 1.0f)));
	TerrainMaterial->SetVectorParameterValue(TEXT("Tune1"), FLinearColor(T.F(TEXT("ground.verge_width"), 1.0f), T.F(TEXT("ground.verge_dark"), 1.0f),
		T.F(TEXT("ground.headland"), 1.0f), T.F(TEXT("ground.lines"), 1.0f)));
	C = T.C(TEXT("ground.soil_tint"), FLinearColor(1.0f, 1.0f, 1.0f));
	TerrainMaterial->SetVectorParameterValue(TEXT("Tune2"), FLinearColor(C.R, C.G, C.B, T.F(TEXT("ground.wet_dark"), 1.0f)));
	TerrainMaterial->SetVectorParameterValue(TEXT("Tune3"), FLinearColor(T.F(TEXT("ground.detail"), 1.0f), T.F(TEXT("ground.relief"), 1.0f),
		T.F(TEXT("ground.puddles"), 1.0f), T.F(TEXT("ground.wear"), 1.0f)));
	C = T.C(TEXT("ground.crop_tint"), FLinearColor(1.0f, 1.0f, 1.0f));
	TerrainMaterial->SetVectorParameterValue(TEXT("Tune4"), FLinearColor(C.R, C.G, C.B, T.F(TEXT("ground.saturation"), 1.0f)));
	TerrainMaterial->SetVectorParameterValue(TEXT("Tune5"), FLinearColor(T.F(TEXT("ground.debug"), 0.0f), T.F(TEXT("ground.lane_width"), 1.0f),
		T.F(TEXT("ground.warp"), 1.0f), T.F(TEXT("ground.flowers"), 1.0f)));
	// big maps and memory: the aerial look from far up (wb_ground.py, farF): strength, from (metres a pixel), over (metres a pixel).
	TerrainMaterial->SetVectorParameterValue(TEXT("Tune6"), FLinearColor(T.F(TEXT("ground.far_soft"), 1.0f), T.F(TEXT("ground.far_from_mpp"), 0.5f),
		T.F(TEXT("ground.far_over_mpp"), 2.0f), T.F(TEXT("ground.canopy_from_mpp"), 0.25f)));
	// colour with perf-gpu: the ground's level of detail (wb_ground.py, lod1..3): the metres a pixel past which the fine noises,
	// the second grass photograph, and the normals, ORM and extra layers are left out; ground.lod 0 turns it off for an A/B.
	TerrainMaterial->SetVectorParameterValue(TEXT("Tune7"), FLinearColor(T.F(TEXT("ground.lod_px1"), 0.6f), T.F(TEXT("ground.lod_px2"), 1.5f),
		T.F(TEXT("ground.lod_px3"), 4.0f), T.F(TEXT("ground.lod"), 1.0f)));
}

void AWbTerrain::BuildWorld(const TSharedRef<FWbMapData>& InMap, TFunction<double(double, double)> CoreHeight, FWbSimBridge* Bridge)
{
	const double T0 = FPlatformTime::Seconds();
	Map = InMap;
	SimBridge = Bridge;
	MapSizeM = FMath::Max(InMap->SizeX(), InMap->SizeY());
	// perf-cpu: each stage's time (the 32 km region's terrain took 24 s of a 44 s load)
	double StageT = T0;
	const auto Stage = [&StageT](const TCHAR* Name) { const double Now = FPlatformTime::Seconds(); UE_LOG(LogWb, Display, TEXT("LogWb: terrain: build stage %s %.0f ms"), Name, (Now - StageT) * 1000.0); StageT = Now; WbLoad::Pump(); };
	Land.Build(InMap, MoveTemp(CoreHeight));
	Stage(TEXT("land"));
	BuildGround();
	Stage(TEXT("ground"));
	AWbCameraPawn::GroundHeight = [this](double X, double Y) { return Land.Height(X, Y); };

	const double MT0 = FPlatformTime::Seconds();   // perf (night 5)
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Generated/Materials/M_Terrain.M_Terrain"));
	UE_LOG(LogWb, Display, TEXT("LogWb: terrain: its material loaded in %.0f ms"), (FPlatformTime::Seconds() - MT0) * 1000.0);
	if (!Base)
	{
		UE_LOG(LogWb, Warning, TEXT("LogWb: M_Terrain not found: run Tools/Editor/build_all.py (the land shows the engine's default material)"));
		Base = UMaterial::GetDefaultMaterial(MD_Surface);
	}
	TerrainMaterial = UMaterialInstanceDynamic::Create(Base, this);
	// rail (building): the kind map covers the map and 1792 m round it, in whole far chunks (256 m).
	KindSize = FMath::Max(4096.0, FMath::CeilToDouble((FMath::Max(Map->SizeX(), Map->SizeY()) - 2.0 * KindMin) / 256.0) * 256.0);
	// big maps and memory: past 8 km the kind map's cells are 4 m (an 8 m tile is still two cells; 16 km would be 1.3 GB at 2 m).
	KindCell = FMath::Max(Map->SizeX(), Map->SizeY()) > FWbTune::Get().F(TEXT("terrain.kind_2m_max_m"), 8192.0f) ? 4.0 : 2.0;
	KindN = FMath::RoundToInt32(KindSize / KindCell);
	BuildKindMap();
	Stage(TEXT("kind map"));
	TerrainMaterial->SetTextureParameterValue(TEXT("KindMap"), KindMap);
	TerrainMaterial->SetVectorParameterValue(TEXT("KindRect"),
		FLinearColor(float(KindMin * Wb::CmPerM), float(-(KindMin + KindSize) * Wb::CmPerM), float(1.0 / (KindSize * Wb::CmPerM)), float(KindN)));
	TerrainMaterial->SetTextureParameterValue(TEXT("ParcelMap"), ParcelMap);
	SetGroundParams();
	TerrainMaterial->SetScalarParameterValue(TEXT("MapSize"), float(FMath::Max(Map->SizeX(), Map->SizeY())));
	ApplyTune();

	// The quadtree's root covers the map and its scenery (the kind map's square), in 64 m chunks times a power of two.
	RootMin = KindMin;
	RootLevel = 0;
	while (NodeSize(RootLevel) < KindSize - 1e-3) { ++RootLevel; }
	FVector Eye;
	EyeNow(Eye);
	SelectLod(Eye);
	StreamChunks(1e9, 1 << 30);
	Stage(TEXT("first chunks"));
	int32 Triangles = 0;
	for (const TPair<uint64, FChunk>& P : Live) { Triangles += P.Value.Cells * P.Value.Cells * 2; }
	const int32 NumChunks = Live.Num();
	FirstViewClock = 0.0;
	BuildWater();
	Stage(TEXT("water"));
	UE_LOG(LogWb, Display, TEXT("LogWb: terrain built: %d chunks round (%.0f, %.0f, %.0f m), %d triangles, quadtree %d levels, cells %.0f px in view and %.0f px out of it, %.0f ms"), NumChunks, Eye.X, Eye.Y, Eye.Z, Triangles, RootLevel + 1, CellPx, CellPxOff, (FPlatformTime::Seconds() - T0) * 1000.0);
	// What grows on it (not on the gallery's review floor).
	if (FCString::Strifind(FCommandLine::Get(), TEXT("-gallery")) == nullptr)
	{
		Cover = GetWorld()->SpawnActor<AWbGroundCover>(AWbGroundCover::StaticClass(), FTransform::Identity);
		Cover->Build(this);
		// big maps and memory: the core's tile forest, grown as trees round the camera (WbWoods.h)
		if (Map->ForestType.Num() == Map->W * Map->H && FWbTune::Get().F(TEXT("woods.on"), 1.0f) > 0.5f)
		{
			Woods = GetWorld()->SpawnActor<AWbWoods>(AWbWoods::StaticClass(), FTransform::Identity);
			if (!Woods->Build(this)) { Woods->Destroy(); Woods = nullptr; }
		}
		// perf-cpu: the core's field boundaries as tile bits (a region made by the core's generator), drawn round the camera
		if (Map->Hedge.Num() == Map->W * Map->H && FWbTune::Get().F(TEXT("hedges.on"), 1.0f) > 0.5f)
		{
			Hedges = GetWorld()->SpawnActor<AWbHedges>(AWbHedges::StaticClass(), FTransform::Identity);
			if (!Hedges->Build(this)) { Hedges->Destroy(); Hedges = nullptr; }
		}
	}
}

void AWbTerrain::BuildChunk(FChunk& Chunk)
{
	TArray<FWbMeshVertex> Vertices;
	TArray<uint32> Indices;
	ChunkGeometry(Chunk, Vertices, Indices);
	FinishChunk(Chunk, Vertices, Indices);
}

void AWbTerrain::ChunkGeometry(const FChunk& Chunk, TArray<FWbMeshVertex>& Vertices, TArray<uint32>& Indices) const
{
	const int32 N = Chunk.Cells;
	const double Cell = Chunk.Size / N;
	const int32 S = N + 3;   // one extra sample all round, for the normals
	const double NormalStep = 4.0;
	TArray<float> H;
	H.SetNumUninitialized(S * S);
	// big maps and memory: a big chunk at the scenery's edge is cut to it (its cells past the edge fold onto it).
	const double Lo = KindMin, Hi = KindMin + KindSize;
	auto Px = [&](int32 I) { return FMath::Clamp(Chunk.Origin.X + I * Cell, Lo, Hi); };
	auto Py = [&](int32 J) { return FMath::Clamp(Chunk.Origin.Y + J * Cell, Lo, Hi); };
	for (int32 J = 0; J < S; ++J)
	{
		for (int32 I = 0; I < S; ++I)
		{
			H[J * S + I] = float(Land.Height(Chunk.Origin.X + (I - 1) * Cell, Chunk.Origin.Y + (J - 1) * Cell));
		}
	}

	Vertices.Reset();
	Indices.Reset();
	Vertices.Reserve((N + 1) * (N + 1) + 4 * (N + 1));
	Indices.Reserve(N * N * 6 + 4 * N * 12);
	for (int32 J = 0; J <= N; ++J)
	{
		for (int32 I = 0; I <= N; ++I)
		{
			const int32 K = (J + 1) * S + (I + 1);
			float DzDx = (H[K + 1] - H[K - 1]) / float(2.0 * Cell);
			float DzDy = (H[K + S] - H[K - S]) / float(2.0 * Cell);
			if (Cell > NormalStep)
			{
				// big maps and memory: a coarse chunk's normals are the land's own at a few metres, not its cells', so the
				// light on a slope does not change when the level of detail does.
				const double X = Chunk.Origin.X + I * Cell, Y = Chunk.Origin.Y + J * Cell;
				DzDx = float((Land.Height(X + NormalStep, Y) - Land.Height(X - NormalStep, Y)) / (2.0 * NormalStep));
				DzDy = float((Land.Height(X, Y + NormalStep) - Land.Height(X, Y - NormalStep)) / (2.0 * NormalStep));
			}
			FWbMeshVertex V;
			// Local space: x east, Unreal y south, so map north is -Y.
			const double X = Px(I), Y = Py(J);
			const float Z = (X == Chunk.Origin.X + I * Cell && Y == Chunk.Origin.Y + J * Cell) ? H[K] : float(Land.Height(X, Y));
			V.Position = FVector3f(float((X - Chunk.Origin.X) * Wb::CmPerM), -float((Y - Chunk.Origin.Y) * Wb::CmPerM), Z * float(Wb::CmPerM));
			V.Normal = FVector3f(-DzDx, DzDy, 1.0f).GetSafeNormal();
			V.UV = FVector2f(float(X / 8.0), float(Y / 8.0));
			Vertices.Add(V);
		}
	}
	auto At = [N](int32 I, int32 J) { return uint32(J * (N + 1) + I); };
	for (int32 J = 0; J < N; ++J)
	{
		for (int32 I = 0; I < N; ++I)
		{
			const uint32 A = At(I, J), B = At(I + 1, J), C = At(I, J + 1), D = At(I + 1, J + 1);
			Indices.Append({ A, B, C, B, D, C });
		}
	}
	// A skirt hides the hairline gaps where rings of different resolution meet.
	// Levels meet with twice the cells on one side: the skirt drops further than the gap can open on a slope.
	const float Drop = float(FMath::Max(Cell * 2.0, 2.0) * Wb::CmPerM);
	auto Skirt = [&](int32 I0, int32 J0, int32 DI, int32 DJ)
	{
		uint32 PrevTop = 0, PrevLow = 0;
		for (int32 K = 0; K <= N; ++K)
		{
			const uint32 Top = At(I0 + DI * K, J0 + DJ * K);
			FWbMeshVertex Low = Vertices[Top];
			Low.Position.Z -= Drop;
			const uint32 LowIndex = uint32(Vertices.Add(Low));
			if (K > 0)
			{
				Indices.Append({ PrevTop, Top, PrevLow, Top, LowIndex, PrevLow, PrevTop, PrevLow, Top, Top, PrevLow, LowIndex });
			}
			PrevTop = Top;
			PrevLow = LowIndex;
		}
	};
	Skirt(0, 0, 1, 0);
	Skirt(0, N, 1, 0);
	Skirt(0, 0, 0, 1);
	Skirt(N, 0, 0, 1);
}

void AWbTerrain::FinishChunk(FChunk& Chunk, const TArray<FWbMeshVertex>& Vertices, const TArray<uint32>& Indices)
{
	const double M0 = FPlatformTime::Seconds();
	UStaticMesh* Mesh = WbMesh::Build(this, Vertices, Indices, TerrainMaterial, true);
	StreamMeshMs += (FPlatformTime::Seconds() - M0) * 1000.0;
	AttachChunkMesh(Chunk, Mesh);
}

void AWbTerrain::AttachChunkMesh(FChunk& Chunk, UStaticMesh* Mesh)
{

	// A fresh static component per build: the old one is dropped. Static mobility keeps the
	// chunk in every cache (shadows, Lumen) between edits.
	if (Chunk.Component) { RetireChunkComponent(Chunk.Component); }
	UStaticMeshComponent* Comp = NewObject<UStaticMeshComponent>(this);
	Comp->SetMobility(EComponentMobility::Static);
	Comp->SetStaticMesh(Mesh);
	Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Comp->SetGenerateOverlapEvents(false);
	Comp->SetCanEverAffectNavigation(false);
	Comp->SetCastShadow(true);
	Comp->bAffectDistanceFieldLighting = false;
	Comp->bReceivesDecals = true;
	Comp->SetupAttachment(GetRootComponent());
	Comp->SetRelativeLocation(Wb::ToUE(Chunk.Origin.X, Chunk.Origin.Y, 0.0));
	Comp->RegisterComponent();
	Chunk.Component = Comp;
	ChunkComponents.Add(Comp);
}

FColor AWbTerrain::KindTexel(double X, double Y, FColor& OutParcel) const
{
	uint8 Kind = 0, Var = 0;
	Land.GroundSeen(X, Y, Kind, Var);   // rail (site fit): a bank inside a water tile is bank (WbLand.h)
	const FWbGround::FParcel Parcel = Ground.ParcelAt(X, Y);
	// R tone, G date, B row direction, A crop stage.
	OutParcel = FColor(Parcel.Tone, Parcel.Date, Parcel.Angle, uint8(Parcel.Stage * 64));
	float SD = 48.0f, WZ = 0.0f;
	if (!Land.ShoreSeen(X, Y, SD, WZ))   // rail (site fit)
	{
		SD = Kind == uint8(EWbGround::Water) ? -16.0f : 16.0f;
	}
	const float Flat = Land.FlatWeight(X, Y);
	// R kind, G which field, B shore distance (-16..+16 m around 128), A built-up weight.
	// rail (the decades): on a street (kind RoadCobble) G says whether it is a town street (a building within two tiles): its
	// verge is then mown grass, not the worn strip of a country road (wb_ground.py).
	if (Kind == uint8(EWbGround::RoadCobble))
	{
		const bool bTown = Land.NearBuilding(FMath::FloorToInt32(X / 8.0), FMath::FloorToInt32(Y / 8.0));
		return FColor(Kind, bTown ? 255 : 0, uint8(FMath::Clamp(FMath::RoundToInt32(128.0f + SD * 7.9f), 0, 255)), uint8(FMath::RoundToInt32(Flat * 255.0f)));
	}
	// rail (the decades): on paving G says whether it is a parking court (wb::kYardParking): laid concrete, not flags.
	if (Kind == uint8(EWbGround::Paving))
	{
		const bool bParking = Land.YardAt(FMath::FloorToInt32(X / 8.0), FMath::FloorToInt32(Y / 8.0)) == 3;
		return FColor(Kind, bParking ? 255 : 0, uint8(FMath::Clamp(FMath::RoundToInt32(128.0f + SD * 7.9f), 0, 255)), uint8(FMath::RoundToInt32(Flat * 255.0f)));
	}
	// parks item: town lawn, parks and back gardens are not the fields the town was built on: no field's tone, date or rows.
	// G is the green's tag (FWbTownGreens): a plot's own tone in a garden, a park's path surface and mowing direction.
	if (Kind == FWbLand::GroundPark || Kind == uint8(EWbGround::Garden))
	{
		const int32 TX = FMath::FloorToInt32(X / 8.0), TY = FMath::FloorToInt32(Y / 8.0);
		if (Land.YardAt(TX, TY) != 0 || Land.GreenAt(TX, TY) != 0)
		{
			const uint8 Tg = Land.GreenTagAt(TX, TY);
			OutParcel = FColor(128, 128, Parcel.Angle, 0);
			return FColor(Kind, Tg, uint8(FMath::Clamp(FMath::RoundToInt32(128.0f + SD * 7.9f), 0, 255)), uint8(FMath::RoundToInt32(Flat * 255.0f)));
		}
	}
	return FColor(Kind, Parcel.Hash, uint8(FMath::Clamp(FMath::RoundToInt32(128.0f + SD * 7.9f), 0, 255)), uint8(FMath::RoundToInt32(Flat * 255.0f)));
}

void AWbTerrain::BuildKindMap()
{
	const double KT0 = FPlatformTime::Seconds();   // perf (night 5): the stage was 13 s of the 2000 save's load; what in it
	KindPixels.SetNumUninitialized(KindN * KindN);
	ParcelPixels.SetNumUninitialized(KindN * KindN);
	ParallelFor(KindN, [this](int32 J)
	{
		// Row J runs along Unreal +Y, which is map south.
		const double Y = (KindMin + KindSize) - (J + 0.5) * KindCell;
		for (int32 I = 0; I < KindN; ++I)
		{
			KindPixels[J * KindN + I] = KindTexel(KindMin + (I + 0.5) * KindCell, Y, ParcelPixels[J * KindN + I]);
		}
	});
	const double KT1 = FPlatformTime::Seconds();
	KindMap = TerrainDataTexture(KindN, KindPixels, TF_Nearest, TEXT("WbKindMap"));
	ParcelMap = TerrainDataTexture(KindN, ParcelPixels, TF_Nearest, TEXT("WbParcelMap"));
	UE_LOG(LogWb, Display, TEXT("LogWb: terrain: kind map %d x %d texels: worked out in %.0f ms, made into textures in %.0f ms"), KindN, KindN, (KT1 - KT0) * 1000.0, (FPlatformTime::Seconds() - KT1) * 1000.0);
	// big maps and memory: the card has them now; a change works out only its own texels again (UpdateKindMapRegion).
	KindPixels.Empty();
	ParcelPixels.Empty();
}

void AWbTerrain::UpdateKindMapRegion(double MinX, double MinY, double MaxX, double MaxY)
{
	if (!KindMap)
	{
		return;
	}
	const int32 I0 = FMath::Clamp(FMath::FloorToInt32((MinX - KindMin) / KindCell), 0, KindN - 1);
	const int32 I1 = FMath::Clamp(FMath::CeilToInt32((MaxX - KindMin) / KindCell), 0, KindN - 1);
	const int32 J0 = FMath::Clamp(FMath::FloorToInt32(((KindMin + KindSize) - MaxY) / KindCell), 0, KindN - 1);
	const int32 J1 = FMath::Clamp(FMath::CeilToInt32(((KindMin + KindSize) - MinY) / KindCell), 0, KindN - 1);
	// big maps and memory: only the region's texels are worked out, into buffers the upload frees when it is done.
	const int32 W = I1 - I0 + 1, H = J1 - J0 + 1;
	FColor* Kinds = new FColor[W * H];
	FColor* Parcels = new FColor[W * H];
	for (int32 J = J0; J <= J1; ++J)
	{
		const double Y = (KindMin + KindSize) - (J + 0.5) * KindCell;
		for (int32 I = I0; I <= I1; ++I)
		{
			const int32 K = (J - J0) * W + (I - I0);
			Kinds[K] = KindTexel(KindMin + (I + 0.5) * KindCell, Y, Parcels[K]);
		}
	}
	for (int32 Pass = 0; Pass < 2; ++Pass)
	{
		FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(I0, J0, 0, 0, W, H);
		(Pass == 0 ? KindMap : ParcelMap)->UpdateTextureRegions(0, 1, Region, W * sizeof(FColor), sizeof(FColor),
			reinterpret_cast<uint8*>(Pass == 0 ? Kinds : Parcels), [](uint8* Data, const FUpdateTextureRegion2D* Regions) { delete[] reinterpret_cast<FColor*>(Data); delete Regions; });
	}
}

double AWbTerrain::EditHeights(int32 MinX, int32 MinY, int32 MaxX, int32 MaxY, TFunctionRef<void(FWbMapData&)> Edit, int32* OutChunks)
{
	WaitGround();   // big maps: the ground's worker reads the land this changes
	const double T0 = FPlatformTime::Seconds();
	Edit(*Map);
	// A corner moves the spline up to two tiles away.
	const double X0 = (MinX - 2) * 8.0, Y0 = (MinY - 2) * 8.0, X1 = (MaxX + 2) * 8.0, Y1 = (MaxY + 2) * 8.0;
	int32 Count = 0;
	ForEachLiveIn(X0, Y0, X1, Y1, [&](uint64 K) { BuildChunk(Live[K]); ++Count; });
	if (OutChunks)
	{
		*OutChunks = Count;
	}
	return (FPlatformTime::Seconds() - T0) * 1000.0;
}

void AWbTerrain::BuildWater()
{
	// One mesh: 4 m cells wherever there is water or bank in the detail region, and the backdrop's
	// water cells beyond it. The surface height comes from the land's water-level field, so a
	// weir is simply a step in it.
	// big maps and memory: twice the land masks' cells (4 m up to 8 km, 16 m on a 32 km map: a sheet that big at 4 m
	// would be tens of millions of cells looked at).
	const double Cell = FMath::Max(4.0, FWbLand::DetailCell * 2.0);
	const int32 N = int32(FWbLand::DetailSize / Cell);
	TArray<FWbMeshVertex> Vertices;
	TArray<uint32> Indices;
	TMap<int32, uint32> Lookup;
	auto Vertex = [&](int32 I, int32 J) -> uint32
	{
		const int32 Key = J * (N + 1) + I;
		if (const uint32* Found = Lookup.Find(Key))
		{
			return *Found;
		}
		const double X = FWbLand::DetailMin + I * Cell, Y = FWbLand::DetailMin + J * Cell;
		float SD = 0.0f, WZ = 0.0f;
		Land.Shore(X, Y, SD, WZ);
		FWbMeshVertex V;
		V.Position = FVector3f(Wb::ToUE(X, Y, WZ));
		V.Normal = FVector3f(0, 0, 1);
		V.UV = FVector2f(float(X), float(Y));
		const uint32 Index = uint32(Vertices.Add(V));
		Lookup.Add(Key, Index);
		return Index;
	};
	// perf-cpu: the weirs' cuts by 256 m cell (a 32 km map has hundreds, and every water cell of the sea looked at all of
	// them: 3 s of the region's load)
	TMap<FIntPoint, TArray<int32>> PadCells;
	for (int32 K = 0; K < Map->Pads.Num(); ++K)
	{
		const FWbPad& Pad = Map->Pads[K];
		if (!Pad.bCut || Pad.WaterUpper <= Pad.WaterLower) { continue; }
		const double R = FMath::Abs(double(Pad.Crest)) + 2.0 * Pad.HalfWidth + 16.0;   // (the test below reaches that far from the line)
		const double X0 = FMath::Min(Pad.From.X, Pad.To.X) - R, X1 = FMath::Max(Pad.From.X, Pad.To.X) + R;
		const double Y0 = FMath::Min(Pad.From.Y, Pad.To.Y) - R, Y1 = FMath::Max(Pad.From.Y, Pad.To.Y) + R;
		for (int32 GY = FMath::FloorToInt32(Y0 / 256.0); GY <= FMath::FloorToInt32(Y1 / 256.0); ++GY)
		{
			for (int32 GX = FMath::FloorToInt32(X0 / 256.0); GX <= FMath::FloorToInt32(X1 / 256.0); ++GX) { PadCells.FindOrAdd(FIntPoint(GX, GY)).Add(K); }
		}
	}
	for (int32 J = 0; J < N; ++J)
	{
		if ((J & 63) == 0) { WbLoad::Pump(); }
		for (int32 I = 0; I < N; ++I)
		{
			float MinSD = 1000.0f, MinWZ = 1e9f, MaxWZ = -1e9f;
			for (int32 C = 0; C < 4; ++C)
			{
				float SD = 1000.0f, WZ = 0.0f;
				Land.Shore(FWbLand::DetailMin + (I + (C & 1)) * Cell, FWbLand::DetailMin + (J + (C >> 1)) * Cell, SD, WZ);
				MinSD = FMath::Min(MinSD, SD);
				MinWZ = FMath::Min(MinWZ, WZ);
				MaxWZ = FMath::Max(MaxWZ, WZ);
			}
			if (MinSD < 7.0f)
			{
				// >>> rail (the weir, WbRailWeir.h): where the water's level steps, a cell does not slope from one
				// level to the other (a tilted slab of water through the weir's stones): it is flat at the level
				// of the water its own middle lies in, and the step is a clean edge on the tile line. The sheet
				// that falls over the weir joins the two.
				// By a weir (FWbPad, a cut with two water levels) the crest line decides, also where the map has
				// bank below the weir's end: above the line the pool, below it the lower water.
				const double CX = FWbLand::DetailMin + (I + 0.5) * Cell, CY = FWbLand::DetailMin + (J + 0.5) * Cell;
				float WeirLevel = 0.0f;
				bool bByWeir = false;
				static const TArray<int32> NoPads;
				const TArray<int32>* Near = PadCells.Find(FIntPoint(FMath::FloorToInt32(CX / 256.0), FMath::FloorToInt32(CY / 256.0)));
				for (const int32 PadIndex : Near ? *Near : NoPads)
				{
					const FWbPad& Pad = Map->Pads[PadIndex];
					const FVector2D Along = Pad.To - Pad.From;
					const double Length = Along.Size();
					if (Length < 0.1) { continue; }
					const FVector2D P(CX - Pad.From.X, CY - Pad.From.Y);
					const double A = FVector2D::DotProduct(P, Along / Length);
					const double D = FVector2D::DotProduct(P, Pad.Down) - double(Pad.Crest);   // metres below the crest line
					if (A < -0.01 || A > Length + 0.01 || D < -8.0 || D > 2.0 * Pad.HalfWidth + 6.0) { continue; }
					WeirLevel = D >= 0.0 ? Pad.WaterLower : Pad.WaterUpper;
					bByWeir = true;
				}
				if (bByWeir || MaxWZ - MinWZ > 0.2f)
				{
					const int32 TX = FMath::FloorToInt32(CX / 8.0), TY = FMath::FloorToInt32(CY / 8.0);
					float SD = 0.0f, Level = 0.0f;
					Land.Shore(CX, CY, SD, Level);
					const float Drop = float(Map->WaterDrop);
					Level = bByWeir ? WeirLevel : Map->IsWater(TX, TY) ? float(Map->WaterLevel[Map->TileIndex(TX, TY)]) - Drop : FMath::RoundToFloat(Level + Drop) - Drop;
					const uint32 Base = uint32(Vertices.Num());
					for (int32 C = 0; C < 4; ++C)
					{
						const double X = FWbLand::DetailMin + (I + (C & 1)) * Cell, Y = FWbLand::DetailMin + (J + (C >> 1)) * Cell;
						FWbMeshVertex V;
						V.Position = FVector3f(Wb::ToUE(X, Y, Level));
						V.Normal = FVector3f(0, 0, 1);
						V.UV = FVector2f(float(X), float(Y));
						Vertices.Add(V);
					}
					Indices.Append({ Base, Base + 1, Base + 2, Base + 1, Base + 3, Base + 2 });
					continue;
				}
				// <<< rail
				const uint32 A = Vertex(I, J), B = Vertex(I + 1, J), C = Vertex(I, J + 1), D = Vertex(I + 1, J + 1);
				Indices.Append({ A, B, C, B, D, C });
			}
		}
	}
	// Beyond the detail region: the backdrop's water, as flat cells.
	const FWbMapData& M = *Map;
	float FarZ = 0.0f, FarSD = 0.0f;
	Land.Shore(FWbLand::DetailMin + 1.0, M.SizeY() * 0.5, FarSD, FarZ);
	for (int32 BJ = 0; BJ < M.BackH; ++BJ)
	{
		for (int32 BI = 0; BI < M.BackW; ++BI)
		{
			if (M.BackCover[BJ * M.BackW + BI] != uint8(EWbGround::Water))
			{
				continue;
			}
			const double X = M.BackX + BI * double(M.BackCell), Y = M.BackY + BJ * double(M.BackCell);
			const double Half = M.BackCell * 0.75;
			const bool bInside = X > FWbLand::DetailMin + 40.0 && X < FWbLand::DetailMin + FWbLand::DetailSize - 40.0
				&& Y > FWbLand::DetailMin + 40.0 && Y < FWbLand::DetailMin + FWbLand::DetailSize - 40.0;
			if (bInside)
			{
				continue;
			}
			const uint32 Base = uint32(Vertices.Num());
			for (int32 C = 0; C < 4; ++C)
			{
				FWbMeshVertex V;
				const double VX = X + ((C & 1) ? Half : -Half), VY = Y + ((C >> 1) ? Half : -Half);
				V.Position = FVector3f(Wb::ToUE(VX, VY, FarZ - 0.01));
				V.Normal = FVector3f(0, 0, 1);
				V.UV = FVector2f(float(VX), float(VY));
				Vertices.Add(V);
			}
			Indices.Append({ Base, Base + 1, Base + 2, Base + 1, Base + 3, Base + 2 });
		}
	}
	if (Indices.Num() == 0)
	{
		return;
	}
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Generated/Materials/M_Water.M_Water"));
	if (!Base)
	{
		Base = UMaterial::GetDefaultMaterial(MD_Surface);
	}
	WaterMaterial = UMaterialInstanceDynamic::Create(Base, this);
	WaterMaterial->SetTextureParameterValue(TEXT("KindMap"), KindMap);
	WaterMaterial->SetVectorParameterValue(TEXT("KindRect"),
		FLinearColor(float(KindMin * Wb::CmPerM), float(-(KindMin + KindSize) * Wb::CmPerM), float(1.0 / (KindSize * Wb::CmPerM)), float(KindN)));
	UStaticMesh* Mesh = WbMesh::Build(this, Vertices, Indices, WaterMaterial, false, false);
	if (WaterComponent)
	{
		WaterComponent->DestroyComponent();
	}
	WaterComponent = NewObject<UStaticMeshComponent>(this);
	WaterComponent->SetMobility(EComponentMobility::Static);
	WaterComponent->SetStaticMesh(Mesh);
	WaterComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	WaterComponent->SetCastShadow(false);
	WaterComponent->bAffectDynamicIndirectLighting = false;
	WaterComponent->bAffectDistanceFieldLighting = false;
	WaterComponent->bVisibleInRayTracing = false;
	WaterComponent->SetupAttachment(GetRootComponent());
	WaterComponent->RegisterComponent();
	UE_LOG(LogWb, Display, TEXT("LogWb: water built: %d triangles"), Indices.Num() / 3);
}

double AWbTerrain::OnMapChanged(const FWbMapData& NewMap, int32* OutChunks)
{
	WaitGround();   // big maps: the ground's worker reads the land this changes
	const double T0 = FPlatformTime::Seconds();
	FWbMapData& Old = *Map;
	if (Old.W != NewMap.W || Old.H != NewMap.H)
	{
		return 0.0;
	}
	// What differs: the corner rectangle to rebuild, and whether the shore or the built-up masks moved.
	int32 X0 = MAX_int32, Y0 = MAX_int32, X1 = MIN_int32, Y1 = MIN_int32;
	bool bMasks = false;
	bool bKinds = false;   // rail (building): ground kinds, water or flat flags changed (not only heights)
	for (int32 Y = 0; Y <= Old.H; ++Y)
	{
		for (int32 X = 0; X <= Old.W; ++X)
		{
			if (Old.Corner[Y * (Old.W + 1) + X] != NewMap.Corner[Y * (Old.W + 1) + X])
			{
				X0 = FMath::Min(X0, X); Y0 = FMath::Min(Y0, Y); X1 = FMath::Max(X1, X); Y1 = FMath::Max(Y1, Y);
			}
		}
	}
	for (int32 Y = 0; Y < Old.H; ++Y)
	{
		for (int32 X = 0; X < Old.W; ++X)
		{
			const int32 I = Y * Old.W + X;
			const bool bWater = Old.WaterLevel[I] != NewMap.WaterLevel[I] || Old.Flat[I] != NewMap.Flat[I]
				|| (Old.DockWater.Num() == Old.W * Old.H && NewMap.DockWater.Num() == Old.W * Old.H && Old.DockWater[I] != NewMap.DockWater[I]);   // water: a quay built or removed
			if (bWater || Old.Ground[I] != NewMap.Ground[I] || Old.GroundVar[I] != NewMap.GroundVar[I])
			{
				X0 = FMath::Min(X0, X); Y0 = FMath::Min(Y0, Y); X1 = FMath::Max(X1, X + 1); Y1 = FMath::Max(Y1, Y + 1);
				bMasks |= bWater;
				bKinds = true;
			}
		}
	}
	// rail (building): the made ground (FWbPad) is the presentation's own and is not in the simulation's copy.
	TArray<FWbPad> KeepPads = MoveTemp(Old.Pads);
	Old = NewMap;
	Old.Pads = MoveTemp(KeepPads);
	const int32 Count = RedoLandRect(X0, Y0, X1, Y1, bMasks, bKinds);   // rail (chunks)
	if (OutChunks)
	{
		*OutChunks = Count;
	}
	const double Ms = (FPlatformTime::Seconds() - T0) * 1000.0;
	if (X1 >= X0) { UE_LOG(LogWb, Display, TEXT("LogWb: land: the map's land changed at corners %d..%d, %d..%d%s%s: %d chunks to redo (%.1f ms)"), X0, X1, Y0, Y1, bKinds ? TEXT(", kinds") : TEXT(""), bMasks ? TEXT(", water") : TEXT(""), Count, Ms); }   // rail (building)
	if (TestSteps > 0 || TestPending > 0)
	{
		TestMs.Add(Ms);
		UE_LOG(LogWb, Display, TEXT("LogWb: terraform edit %d: %d chunks rebuilt, %.2f ms"), TestMs.Num(), Count, Ms);
		TestPending = 0;
	}
	return Ms;
}

void AWbTerrain::OnGreensChanged(const FBox2D& Box)
{
	// parks item: a park's paths and ground, a plot's tone: the kind map, the fields (paths are in the Wear field) and the cover
	if (!Box.bIsValid || !Map.IsValid()) { return; }
	RedoLandRect(FMath::FloorToInt32(Box.Min.X / 8.0), FMath::FloorToInt32(Box.Min.Y / 8.0), FMath::CeilToInt32(Box.Max.X / 8.0), FMath::CeilToInt32(Box.Max.Y / 8.0), false, true);
}

int32 AWbTerrain::RedoLandRect(int32 X0, int32 Y0, int32 X1, int32 Y1, bool bMasks, bool bKinds)
{
	// rail (chunks): what OnMapChanged did once it knew the corner rectangle that changed.
	int32 Count = 0;
	if (X1 >= X0)
	{
		if (bMasks)
		{
			WaitGround();   // (water: rare, the land tool or a canal) the workers read the masks this rebuilds
			Land.RebuildMasks();
		}
		// The smooth surface reaches three tiles from a changed corner.
		const double MX0 = (X0 - 3) * 8.0, MY0 = (Y0 - 3) * 8.0, MX1 = (X1 + 3) * 8.0, MY1 = (Y1 + 3) * 8.0;
		// Parcels, margins and damp follow the ground's kinds: redone (the whole map) only when kinds, water or flat
		// flags changed. A change of heights alone (the terraform tool) leaves them be. rail (building)
		// big maps and memory: redone on a worker thread (FollowGround); the old fields show until it is done.
		// perf-cpu: only a change inside the fields' square (2 km round the camera) needs them again; the rest of a 32 km map
		// is drawn from the kind map below.
		if (bKinds && (!Ground.bWindowed || (MX1 >= Ground.Min && MX0 <= Ground.Min + Ground.Size() && MY1 >= Ground.MinYM && MY0 <= Ground.MinYM + Ground.Size()))) { bGroundDirty = true; }
		UpdateKindMapRegion(MX0, MY0, MX1, MY1);
		// rail (building): the chunks in reach a frame at a time (Tick), and the ground cover the same way.
		ForEachLiveIn(MX0, MY0, MX1, MY1, [&](uint64 K) { DirtyChunks.AddUnique(K); ++Count; });
		if (bMasks)
		{
			BuildWater();
		}
		if (Cover)
		{
			Cover->QueueArea(MX0, MY0, MX1, MY1);
		}
		// What stands on the ground follows it (rail (building)).
		if (AWbObjects* Objects = AWbObjects::Get(this))
		{
			Objects->Reseat(FBox2D(FVector2D(MX0, MY0), FVector2D(MX1, MY1)), [this](double X, double Y) { return Land.Height(X, Y); });
		}
	}
	return Count;
}

double AWbTerrain::OnLandChunks(const TArray<FIntRect>& Areas, TFunctionRef<void(FWbMapData&, const FIntRect&)> Fill)
{
	// perf-cpu: no waiting here. The towns change the land every second or two on a big map, and waiting for the ground's
	// worker (1.5 s for the fields) or the terrain's chunk jobs made 200-550 ms frames. The workers read on: a chunk job
	// over a changed place is dropped (and asked for again), the fields being built get the changed places again when
	// they take over (PlacesDuringGround), and the kinds' change waits for the next build of the fields. Only a change of
	// water waits (RedoLandRect).
	WB_SCOPE(TerrainLandChange);
	for (const FIntRect& R : Areas) { StaleJobsIn((R.Min.X - 3) * 8.0, (R.Min.Y - 3) * 8.0, (R.Max.X + 3) * 8.0, (R.Max.Y + 3) * 8.0); }
	// rail (chunks): the simulation's map changed in these chunks (docs/core/api.md 12.1). Each is compared with what is
	// drawn: a town's new house changes only built-up flags, which are redone round those tiles (as track is); heights,
	// ground kinds and water (the land tool) are redone as OnMapChanged does, over the rectangle they span.
	const double T0 = FPlatformTime::Seconds();
	if (!Map.IsValid() || Areas.Num() == 0) { return 0.0; }
	FWbMapData& M = *Map;
	const bool bForm = M.Formation.Num() == M.W * M.H && M.FormationLevel.Num() == M.W * M.H;
	int32 X0 = MAX_int32, Y0 = MAX_int32, X1 = MIN_int32, Y1 = MIN_int32;
	bool bMasks = false, bKinds = false;
	TArray<FIntPoint> FlatTiles;
	TArray<int8> OldCorner, OldWater;
	TArray<uint8> OldGround, OldVar, OldFlat, OldForm;
	TArray<int8> OldFormLevel;
	// perf-cpu: each changed area is redone over its own rectangle (the towns level their plots all over the map every
	// month: one rectangle round all of them was 2,000 x 2,400 tiles, 1,400 terrain chunks, 0.3-3 s in one frame)
	struct FRedo { int32 X0, Y0, X1, Y1; bool bMasks, bKinds; };
	TArray<FRedo> Redos;
	for (const FIntRect& R : Areas)
	{
		int32 LX0 = MAX_int32, LY0 = MAX_int32, LX1 = MIN_int32, LY1 = MIN_int32;
		bool bLMasks = false, bLKinds = false;
		const int32 AX0 = FMath::Clamp(R.Min.X, 0, M.W), AY0 = FMath::Clamp(R.Min.Y, 0, M.H), AX1 = FMath::Clamp(R.Max.X, 0, M.W), AY1 = FMath::Clamp(R.Max.Y, 0, M.H);
		if (AX1 <= AX0 || AY1 <= AY0) { continue; }
		const int32 CW = AX1 - AX0 + 1, TW = AX1 - AX0;
		OldCorner.Reset(); OldWater.Reset(); OldGround.Reset(); OldVar.Reset(); OldFlat.Reset(); OldForm.Reset(); OldFormLevel.Reset();
		for (int32 Y = AY0; Y <= AY1; ++Y) { for (int32 X = AX0; X <= AX1; ++X) { OldCorner.Add(M.Corner[Y * (M.W + 1) + X]); } }
		for (int32 Y = AY0; Y < AY1; ++Y)
		{
			for (int32 X = AX0; X < AX1; ++X)
			{
				const int32 I = Y * M.W + X;
				OldGround.Add(M.Ground[I]); OldVar.Add(M.GroundVar[I]); OldWater.Add(M.WaterLevel[I]); OldFlat.Add(M.Flat[I]);
				OldForm.Add(bForm ? M.Formation[I] : uint8(0)); OldFormLevel.Add(bForm ? M.FormationLevel[I] : int8(0));
			}
		}
		Fill(M, FIntRect(AX0, AY0, AX1, AY1));
		for (int32 Y = AY0; Y <= AY1; ++Y)
		{
			for (int32 X = AX0; X <= AX1; ++X)
			{
				if (OldCorner[(Y - AY0) * CW + (X - AX0)] != M.Corner[Y * (M.W + 1) + X])
				{
					LX0 = FMath::Min(LX0, X); LY0 = FMath::Min(LY0, Y); LX1 = FMath::Max(LX1, X); LY1 = FMath::Max(LY1, Y);
				}
			}
		}
		for (int32 Y = AY0; Y < AY1; ++Y)
		{
			for (int32 X = AX0; X < AX1; ++X)
			{
				const int32 I = Y * M.W + X, K = (Y - AY0) * TW + (X - AX0);
				const bool bWater = OldWater[K] != M.WaterLevel[I];
				if (bWater || OldGround[K] != M.Ground[I] || OldVar[K] != M.GroundVar[I])
				{
					LX0 = FMath::Min(LX0, X); LY0 = FMath::Min(LY0, Y); LX1 = FMath::Max(LX1, X + 1); LY1 = FMath::Max(LY1, Y + 1);
					bLMasks |= bWater;
					bLKinds = true;
				}
				// Built-up flags: a town's house, or track (whose formation changes with it, and which the railway tells
				// the land about itself: AWbRailWorld::TellLand).
				const bool bFormChanged = bForm && (OldForm[K] != M.Formation[I] || OldFormLevel[K] != M.FormationLevel[I]);
				if (OldFlat[K] != M.Flat[I] && !bFormChanged) { FlatTiles.Add(FIntPoint(X, Y)); }
			}
		}
		if (LX1 >= LX0)
		{
			Redos.Add({ LX0, LY0, LX1, LY1, bLMasks, bLKinds });
			X0 = FMath::Min(X0, LX0); Y0 = FMath::Min(Y0, LY0); X1 = FMath::Max(X1, LX1); Y1 = FMath::Max(Y1, LY1);
			bMasks |= bLMasks; bKinds |= bLKinds;
		}
	}
	int32 Count = 0;
	for (const FRedo& D : Redos) { Count += RedoLandRect(D.X0, D.Y0, D.X1, D.Y1, D.bMasks, D.bKinds); }
	if (FlatTiles.Num() > 0)
	{
		QueuePlaces(FlatTiles);
	}
	const double Ms = (FPlatformTime::Seconds() - T0) * 1000.0;
	if (X1 >= X0 || FlatTiles.Num() > 0)
	{
		UE_LOG(LogWb, Display, TEXT("LogWb: land: %d chunks of the map changed: %s%d built-up tiles; %d terrain chunks to redo now (%.2f ms)"), Areas.Num(),
			X1 >= X0 ? *FString::Printf(TEXT("corners %d..%d, %d..%d%s%s, "), X0, X1, Y0, Y1, bKinds ? TEXT(" kinds") : TEXT(""), bMasks ? TEXT(" water") : TEXT("")) : TEXT(""),
			FlatTiles.Num(), Count, Ms);
	}
	if (X1 >= X0 && (TestSteps > 0 || TestPending > 0))
	{
		TestMs.Add(Ms);
		UE_LOG(LogWb, Display, TEXT("LogWb: terraform edit %d: %d chunks rebuilt, %.2f ms"), TestMs.Num(), Count, Ms);
		TestPending = 0;
	}
	return Ms;
}

void AWbTerrain::QueuePlaces(const TArray<FIntPoint>& Tiles)
{
	// The tiles in clusters of one terrain chunk (64 m): each cluster's rectangle is redone on its own, so a
	// long diagonal costs what lies along it and not the square round it.
	TMap<FIntPoint, FIntRect> Clusters;
	for (const FIntPoint& T : Tiles)
	{
		FIntRect& R = Clusters.FindOrAdd(FIntPoint(T.X >> 3, T.Y >> 3), FIntRect(T.X, T.Y, T.X, T.Y));
		R.Min.X = FMath::Min(R.Min.X, T.X); R.Min.Y = FMath::Min(R.Min.Y, T.Y);
		R.Max.X = FMath::Max(R.Max.X, T.X); R.Max.Y = FMath::Max(R.Max.Y, T.Y);
	}
	// At once, because what stands on the land asks for its height this frame: the flat weights and the formations
	// (cheap). The ground's maps, the terrain chunks and the cover of each place follow over the next frames.
	for (const TPair<FIntPoint, FIntRect>& Pair : Clusters)
	{
		Land.UpdateFlat(Pair.Value.Min.X, Pair.Value.Min.Y, Pair.Value.Max.X, Pair.Value.Max.Y);
		DirtyPlaces.Add(Pair.Value);
		if (NextGround.IsValid()) { PlacesDuringGround.Add(Pair.Value); }   // perf-cpu: the fields being built may not have it
	}
}

double AWbTerrain::OnTilesChanged(const TArray<FIntPoint>& Tiles, TFunctionRef<void(FWbMapData&)> Edit)
{
	// perf-cpu: as OnLandChunks, no waiting for the workers: jobs over these tiles are dropped and asked for again.
	const double T0 = FPlatformTime::Seconds();
	if (!Map || Tiles.Num() == 0) { return 0.0; }
	for (const FIntPoint& T : Tiles) { StaleJobsIn((T.X - 3) * 8.0, (T.Y - 3) * 8.0, (T.X + 4) * 8.0, (T.Y + 4) * 8.0); }
	Edit(*Map);
	if (Woods) { Woods->OnTilesChanged(Tiles); }   // track (night 5): no tree grown before the track stays on it
	const int32 Before = DirtyPlaces.Num();
	QueuePlaces(Tiles);   // rail (chunks): shared with OnLandChunks
	const double Ms = (FPlatformTime::Seconds() - T0) * 1000.0;
	UE_LOG(LogWb, Display, TEXT("LogWb: land: %d tiles changed in %d places: flat weights and formations %.2f ms; the ground maps, terrain and cover of those places follow"),
		Tiles.Num(), DirtyPlaces.Num() - Before, Ms);
	return Ms;
}

void AWbTerrain::RedoPlace(const FIntRect& R, const TArray<FWbTrackLine>& Lines)
{
	const double X0 = R.Min.X * 8.0, Y0 = R.Min.Y * 8.0, X1 = (R.Max.X + 1) * 8.0, Y1 = (R.Max.Y + 1) * 8.0;
	FIntRect Texels;
	Ground.UpdateTrack(Lines, X0 - 8.0, Y0 - 8.0, X1 + 8.0, Y1 + 8.0, GroundPixelsB, Texels);
	if (GroundMapB && Texels.Width() > 0 && Texels.Height() > 0)
	{
		FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(Texels.Min.X, Texels.Min.Y, Texels.Min.X, Texels.Min.Y, Texels.Width(), Texels.Height());
		GroundMapB->UpdateTextureRegions(0, 1, Region, Ground.N * sizeof(FColor), sizeof(FColor), reinterpret_cast<uint8*>(GroundPixelsB.GetData()),
			[](uint8*, const FUpdateTextureRegion2D* Regions) { delete Regions; });
	}
	UpdateKindMapRegion(X0 - 8.0, Y0 - 8.0, X1 + 8.0, Y1 + 8.0);
	// The formation's banks and cuttings reach three tiles from it.
	const double MX0 = X0 - 24.0, MY0 = Y0 - 24.0, MX1 = X1 + 24.0, MY1 = Y1 + 24.0;
	ForEachLiveIn(MX0, MY0, MX1, MY1, [&](uint64 K) { DirtyChunks.AddUnique(K); });
	if (Cover) { Cover->QueueArea(X0 - 8.0, Y0 - 8.0, X1 + 8.0, Y1 + 8.0); }
}

void AWbTerrain::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	WB_SCOPE(Terrain);
	StepRetired();
	{ WB_SCOPE(TerrainGround); FollowGround(); }
	// big maps and memory: the chunks follow the camera, a few a frame (a bigger budget for the first seconds of a map).
	if (RootLevel > 0 || Live.Num() > 0)
	{
		FVector Eye;
		EyeNow(Eye);
		const double Moved = FVector::Dist(Eye, LastEye);
		FVector Fwd = EyeFwd;
		if (const APlayerController* PC = GetWorld()->GetFirstPlayerController(); PC && PC->PlayerCameraManager) { const FVector F = PC->PlayerCameraManager->GetCameraRotation().Vector(); Fwd = FVector(F.X, -F.Y, F.Z).GetSafeNormal(); }
		if (Moved > FMath::Max(4.0, 0.02 * FMath::Max(0.0, Eye.Z)) || FVector::DotProduct(Fwd, EyeFwd) < 0.9986 || FWbTune::Get().Revision != LodRevision)
		{
			LodRevision = FWbTune::Get().Revision;
			WB_SCOPE(TerrainLod);
			SelectLod(Eye);
		}
		FirstViewClock += DeltaTime;
		const FWbTune& T = FWbTune::Get();
		// After a cut (a shot list, a jump on the minimap) much of the view is coarse at once: spend more of the frame then,
		// so the land is whole within a few frames rather than refining for seconds on screen.
		const int32 Behind = NumMissingChunks();
		double Budget = FirstViewClock < 8.0 ? T.F(TEXT("terrain.build_ms_first"), 30.0f)
			: Behind > 48 ? T.F(TEXT("terrain.build_ms_burst"), 5.0f) : T.F(TEXT("terrain.build_ms"), 3.0f);
		// perf-cpu: while the camera's height changes fast (a zoom), the land refines a moment later instead of in the
		// zooming frames (the chunks it has stay until their replacements are made, so nothing opens up)
		const double Height = FMath::Max(10.0, Eye.Z - Land.Height(Eye.X, Eye.Y));
		const double Rate = DeltaTime > 0.0 ? FMath::Abs(Height - LastEyeHeight) / (Height * DeltaTime) : 0.0;
		LastEyeHeight = Height;
		ZoomRate = FMath::Lerp(ZoomRate, Rate, 0.3);
		if (FirstViewClock >= 8.0 && ZoomRate > T.F(TEXT("terrain.zooming_rate"), 0.4f)) { Budget = FMath::Min(Budget, double(T.F(TEXT("terrain.build_ms_zooming"), 1.5f))); }
		// perf-cpu: and while it pans fast (over its own height of ground every 1.25 s or faster: 5.8 ms a frame of chunks
		// at 1.2 km/s): the land it crosses is drawn coarse until the pan slows (the coarse chunks stay till the fine ones exist)
		const double Pan = DeltaTime > 0.0 ? FVector2D::Distance(FVector2D(Eye.X, Eye.Y), FVector2D(LastPanEye.X, LastPanEye.Y)) / (Height * DeltaTime) : 0.0;
		LastPanEye = Eye;
		PanRate = FMath::Lerp(PanRate, FMath::Min(Pan, 20.0), 0.3);
		if (FirstViewClock >= 8.0 && PanRate > T.F(TEXT("terrain.panning_rate"), 0.4f)) { Budget = FMath::Min(Budget, double(T.F(TEXT("terrain.build_ms_panning"), 2.0f))); }
		const double S0 = FPlatformTime::Seconds();
		int32 Built = 0;
		{ WB_SCOPE(TerrainStream); Built = StreamChunks(Budget, 1); }
		WB_COUNT(TerrainBuilt, Built);
		if (Built > 0) { StreamBuilt += Built; StreamMs += (FPlatformTime::Seconds() - S0) * 1000.0; }
		StreamLogClock += DeltaTime;
		if (StreamLogClock >= 10.0)
		{
			StreamLogClock = 0.0;
			UE_LOG(LogWb, Display, TEXT("LogWb: terrain: %d chunks drawn, %d wanted not built, eye (%.0f, %.0f, %.0f m); %d built in the last 10 s (%.2f ms each: geometry %.2f on the workers, mesh %.2f, the rest in the component), %d dropped"),
				Live.Num(), NumMissingChunks(), Eye.X, Eye.Y, Eye.Z, StreamBuilt, StreamBuilt ? StreamMs / StreamBuilt : 0.0, StreamBuilt ? StreamGeoMs / StreamBuilt : 0.0, StreamBuilt ? StreamMeshMs / StreamBuilt : 0.0, Dropped);
			StreamBuilt = 0; StreamMs = 0.0; StreamGeoMs = 0.0; StreamMeshMs = 0.0; Dropped = 0;
		}
	}
	if (DirtyPlaces.Num() > 0 && GroundSlice < 0 && (!SimBridge || SimBridge->GetTrackRevision() == PlacesTrackRev || TrackReady()))   // perf-cpu: (while the moved square goes to the card, its places wait; and for the railway's new geometry)
	{
		// rail (building): a place or two a frame (tune terrain.places_per_frame, 2): its ground maps, then its chunks and cover are queued.
		WB_SCOPE(TerrainPlaces);
		// perf-cpu: the track's lines kept here per track revision (copying them every frame a place was redone: 0.7 ms)
		if (SimBridge && (PlacesTrackRev == 0 || SimBridge->GetTrackRevision() != PlacesTrackRev))
		{
			TArray<FWbTrackStructure> Structures;
			SimBridge->GetTrack(PlacesLines, Structures);
			PlacesTrackRev = SimBridge->GetTrackRevision();
		}
		const TArray<FWbTrackLine>& Lines = PlacesLines;
		const int32 Count = FMath::Min(DirtyPlaces.Num(), FMath::Max(1, FMath::RoundToInt32(FWbTune::Get().F(TEXT("terrain.places_per_frame"), 2.0f))));
		for (int32 I = 0; I < Count; ++I) { RedoPlace(DirtyPlaces[I], Lines); }
		DirtyPlaces.RemoveAt(0, Count, EAllowShrinking::No);
	}
	else if (DirtyChunks.Num() > 0)
	{
		// rail (building): the chunks a change reached. perf-cpu: made again on the worker threads (a chunk's geometry is
		// ~40 ms), the old mesh showing until the new one is ready; a few started a frame (terrain.rebuild_per_frame, 8).
		WB_SCOPE(TerrainRebuild);
		const int32 Count = FMath::Min(DirtyChunks.Num(), FMath::Max(1, FMath::RoundToInt32(FWbTune::Get().F(TEXT("terrain.rebuild_per_frame"), 8.0f))));
		for (int32 I = 0; I < Count; ++I) { QueueRebuildJob(DirtyChunks[I]); }
		DirtyChunks.RemoveAt(0, Count, EAllowShrinking::No);
	}
	if (TuneRevision != FWbTune::Get().Revision)
	{
		ApplyTune();
	}
	if (TestSteps <= 0 || !Map.IsValid() || TestPending > 0)
	{
		return;
	}
	// wb.TerraformTest: every sixth frame, raise one more ring of a hill by a level, as a player
	// dragging the terraform tool would, and record what each edit cost. With the simulation the
	// edit is a command: the rebuild happens when the changed map comes back (OnMapChanged).
	if ((TestFrame++ % 6) != 0)
	{
		return;
	}
	const FWbTune& T = FWbTune::Get();
	const int32 CX = FMath::RoundToInt32(T.F(TEXT("terraform.test_x"), 11.0f)), CY = FMath::RoundToInt32(T.F(TEXT("terraform.test_y"), 26.0f));
	const int32 Radius = 1 + (TestStep++ % 3);
	FWbSimBridge* Sim = AWbGameMode::GetSim(this);
	if (Sim)
	{
		int32 Accepted = 0;
		for (int32 Y = CY - Radius; Y <= CY + Radius; ++Y)
		{
			for (int32 X = CX - Radius; X <= CX + Radius; ++X)
			{
				if (FMath::Square(X - CX) + FMath::Square(Y - CY) <= Radius * Radius && Sim->Terraform(X, Y, +1)) { ++Accepted; }
			}
		}
		TestPending = Accepted > 0 ? 1 : 0;
		if (Accepted == 0)
		{
			UE_LOG(LogWb, Display, TEXT("LogWb: terraform test: the simulation refused every corner around (%d, %d)"), CX, CY);
		}
	}
	else
	{
		int32 Rebuilt = 0;
		const double Ms = EditHeights(CX - Radius, CY - Radius, CX + Radius, CY + Radius, [&](FWbMapData& M)
		{
			for (int32 Y = CY - Radius; Y <= CY + Radius; ++Y)
			{
				for (int32 X = CX - Radius; X <= CX + Radius; ++X)
				{
					if (X >= 0 && Y >= 0 && X <= M.W && Y <= M.H && FMath::Square(X - CX) + FMath::Square(Y - CY) <= Radius * Radius)
					{
						int8& C = M.Corner[Y * (M.W + 1) + X];
						C = int8(FMath::Min(int32(C) + 1, 40));
					}
				}
			}
		}, &Rebuilt);
		TestMs.Add(Ms);
		UE_LOG(LogWb, Display, TEXT("LogWb: terraform edit %d: %d chunks rebuilt, %.2f ms"), TestMs.Num(), Rebuilt, Ms);
	}
	if (--TestSteps == 0)
	{
		double Sum = 0.0, Worst = 0.0;
		for (double V : TestMs) { Sum += V; Worst = FMath::Max(Worst, V); }
		UE_LOG(LogWb, Display, TEXT("LogWb: terraform test done: %d edits, average %.2f ms, worst %.2f ms"), TestMs.Num(), TestMs.Num() ? Sum / TestMs.Num() : 0.0, Worst);
	}
}

static FAutoConsoleCommandWithWorldAndArgs GWbTerraformTest(
	TEXT("wb.TerraformTest"), TEXT("wb.TerraformTest [steps]: raise a hill step by step at run time and log what each edit costs."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (AWbTerrain* Terrain = AWbTerrain::Get(World))
		{
			Terrain->StartTerraformTest(Args.Num() >= 1 ? FCString::Atoi(*Args[0]) : 16);
		}
	}));
