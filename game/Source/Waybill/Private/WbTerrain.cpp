#include "WbTerrain.h"
#include "WbCamera.h"
#include "WbCommon.h"
#include "WbGameMode.h"
#include "WbMeshBuild.h"
#include "WbTune.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "TextureResource.h"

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

void AWbTerrain::AddRing(int32 Ring, double Min, double Max, double HoleMin, double HoleMax, double ChunkSize, int32 Cells)
{
	for (double Y = Min; Y < Max - 1e-3; Y += ChunkSize)
	{
		for (double X = Min; X < Max - 1e-3; X += ChunkSize)
		{
			const bool bInHole = X >= HoleMin - 1e-3 && X + ChunkSize <= HoleMax + 1e-3 && Y >= HoleMin - 1e-3 && Y + ChunkSize <= HoleMax + 1e-3;
			if (bInHole)
			{
				continue;
			}
			FChunk C;
			C.Origin = FVector2D(X, Y);
			C.Size = ChunkSize;
			C.Cells = Cells;
			C.Ring = Ring;
			Chunks.Add(C);
		}
	}
}

void AWbTerrain::BuildWorld(const TSharedRef<FWbMapData>& InMap, TFunction<double(double, double)> CoreHeight)
{
	const double T0 = FPlatformTime::Seconds();
	Map = InMap;
	Land.Build(InMap, MoveTemp(CoreHeight));
	AWbCameraPawn::GroundHeight = [this](double X, double Y) { return Land.Height(X, Y); };

	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Generated/Materials/M_Terrain.M_Terrain"));
	if (!Base)
	{
		UE_LOG(LogWb, Warning, TEXT("LogWb: M_Terrain not found: run Tools/Editor/build_all.py (the land shows the engine's default material)"));
		Base = UMaterial::GetDefaultMaterial(MD_Surface);
	}
	TerrainMaterial = UMaterialInstanceDynamic::Create(Base, this);
	BuildKindMap();
	TerrainMaterial->SetTextureParameterValue(TEXT("KindMap"), KindMap);
	TerrainMaterial->SetVectorParameterValue(TEXT("KindRect"),
		FLinearColor(float(KindMin * Wb::CmPerM), float(-(KindMin + KindSize) * Wb::CmPerM), float(1.0 / (KindSize * Wb::CmPerM)), float(KindN)));

	const FWbTune& T = FWbTune::Get();
	const double MapSize = FMath::Max(Map->SizeX(), Map->SizeY());
	const int32 Cells0 = FMath::RoundToInt32(64.0 / T.F(TEXT("terrain.cell0_m"), 1.0f));
	AddRing(0, 0.0, MapSize, 1.0, 0.0, 64.0, Cells0);
	AddRing(1, -512.0, MapSize + 512.0, 0.0, MapSize, 256.0, 64);
	AddRing(2, KindMin, KindMin + KindSize, -512.0, MapSize + 512.0, 256.0, 16);
	int32 Triangles = 0;
	for (FChunk& Chunk : Chunks)
	{
		BuildChunk(Chunk);
		Triangles += Chunk.Cells * Chunk.Cells * 2;
	}
	BuildWater();
	UE_LOG(LogWb, Display, TEXT("LogWb: terrain built: %d chunks, %d triangles, %.0f ms"), Chunks.Num(), Triangles, (FPlatformTime::Seconds() - T0) * 1000.0);
}

void AWbTerrain::BuildChunk(FChunk& Chunk)
{
	const int32 N = Chunk.Cells;
	const double Cell = Chunk.Size / N;
	const int32 S = N + 3;   // one extra sample all round, for the normals
	TArray<float> H;
	H.SetNumUninitialized(S * S);
	for (int32 J = 0; J < S; ++J)
	{
		for (int32 I = 0; I < S; ++I)
		{
			H[J * S + I] = float(Land.Height(Chunk.Origin.X + (I - 1) * Cell, Chunk.Origin.Y + (J - 1) * Cell));
		}
	}

	TArray<FWbMeshVertex> Vertices;
	TArray<uint32> Indices;
	Vertices.Reserve((N + 1) * (N + 1) + 4 * (N + 1));
	Indices.Reserve(N * N * 6 + 4 * N * 12);
	const float CmCell = float(Cell * Wb::CmPerM);
	for (int32 J = 0; J <= N; ++J)
	{
		for (int32 I = 0; I <= N; ++I)
		{
			const int32 K = (J + 1) * S + (I + 1);
			const float DzDx = (H[K + 1] - H[K - 1]) / float(2.0 * Cell);
			const float DzDy = (H[K + S] - H[K - S]) / float(2.0 * Cell);
			FWbMeshVertex V;
			// Local space: x east, Unreal y south, so map north is -Y.
			V.Position = FVector3f(I * CmCell, -(J * CmCell), H[K] * float(Wb::CmPerM));
			V.Normal = FVector3f(-DzDx, DzDy, 1.0f).GetSafeNormal();
			V.UV = FVector2f(float((Chunk.Origin.X + I * Cell) / 8.0), float((Chunk.Origin.Y + J * Cell) / 8.0));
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
	const float Drop = float(FMath::Max(Cell * 0.75, 1.0) * Wb::CmPerM);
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

	UStaticMesh* Mesh = WbMesh::Build(this, Vertices, Indices, TerrainMaterial, true);

	// A fresh static component per build: the old one is dropped. Static mobility keeps the
	// chunk in every cache (shadows, Lumen) between edits.
	if (Chunk.Component)
	{
		ChunkComponents.Remove(Chunk.Component);
		Chunk.Component->DestroyComponent();
	}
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

FColor AWbTerrain::KindTexel(double X, double Y) const
{
	uint8 Kind = 0, Var = 0;
	Land.GroundAt(X, Y, Kind, Var);
	float SD = 48.0f, WZ = 0.0f;
	if (!Land.Shore(X, Y, SD, WZ))
	{
		SD = Kind == uint8(EWbGround::Water) ? -16.0f : 16.0f;
	}
	const float Flat = Land.FlatWeight(X, Y);
	// R kind, G variation, B shore distance (-16..+16 m around 128), A built-up weight.
	return FColor(Kind, Var, uint8(FMath::Clamp(FMath::RoundToInt32(128.0f + SD * 7.9f), 0, 255)), uint8(FMath::RoundToInt32(Flat * 255.0f)));
}

void AWbTerrain::BuildKindMap()
{
	KindPixels.SetNumUninitialized(KindN * KindN);
	ParallelFor(KindN, [this](int32 J)
	{
		// Row J runs along Unreal +Y, which is map south.
		const double Y = (KindMin + KindSize) - (J + 0.5) * KindCell;
		for (int32 I = 0; I < KindN; ++I)
		{
			KindPixels[J * KindN + I] = KindTexel(KindMin + (I + 0.5) * KindCell, Y);
		}
	});
	KindMap = UTexture2D::CreateTransient(KindN, KindN, PF_B8G8R8A8, TEXT("WbKindMap"));
	KindMap->SRGB = false;
	KindMap->Filter = TF_Nearest;
	KindMap->AddressX = TA_Clamp;
	KindMap->AddressY = TA_Clamp;
	KindMap->NeverStream = true;
	KindMap->CompressionSettings = TC_VectorDisplacementmap;
	void* Data = KindMap->GetPlatformData()->Mips[0].BulkData.Lock(LOCK_READ_WRITE);
	FMemory::Memcpy(Data, KindPixels.GetData(), KindPixels.Num() * sizeof(FColor));
	KindMap->GetPlatformData()->Mips[0].BulkData.Unlock();
	KindMap->UpdateResource();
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
	for (int32 J = J0; J <= J1; ++J)
	{
		const double Y = (KindMin + KindSize) - (J + 0.5) * KindCell;
		for (int32 I = I0; I <= I1; ++I)
		{
			KindPixels[J * KindN + I] = KindTexel(KindMin + (I + 0.5) * KindCell, Y);
		}
	}
	FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(I0, J0, I0, J0, I1 - I0 + 1, J1 - J0 + 1);
	KindMap->UpdateTextureRegions(0, 1, Region, KindN * sizeof(FColor), sizeof(FColor), reinterpret_cast<uint8*>(KindPixels.GetData()),
		[](uint8*, const FUpdateTextureRegion2D* Regions) { delete Regions; });
}

double AWbTerrain::EditHeights(int32 MinX, int32 MinY, int32 MaxX, int32 MaxY, TFunctionRef<void(FWbMapData&)> Edit, int32* OutChunks)
{
	const double T0 = FPlatformTime::Seconds();
	Edit(*Map);
	// A corner moves the spline up to two tiles away.
	const double X0 = (MinX - 2) * 8.0, Y0 = (MinY - 2) * 8.0, X1 = (MaxX + 2) * 8.0, Y1 = (MaxY + 2) * 8.0;
	int32 Count = 0;
	for (FChunk& Chunk : Chunks)
	{
		// One cell of margin: normals at a chunk's edge read their neighbours' heights.
		const double M = Chunk.Size / Chunk.Cells;
		if (Chunk.Origin.X - M < X1 && Chunk.Origin.X + Chunk.Size + M > X0 && Chunk.Origin.Y - M < Y1 && Chunk.Origin.Y + Chunk.Size + M > Y0)
		{
			BuildChunk(Chunk);
			++Count;
		}
	}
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
	const double Cell = 4.0;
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
	for (int32 J = 0; J < N; ++J)
	{
		for (int32 I = 0; I < N; ++I)
		{
			float MinSD = 1000.0f;
			for (int32 C = 0; C < 4; ++C)
			{
				float SD = 1000.0f, WZ = 0.0f;
				Land.Shore(FWbLand::DetailMin + (I + (C & 1)) * Cell, FWbLand::DetailMin + (J + (C >> 1)) * Cell, SD, WZ);
				MinSD = FMath::Min(MinSD, SD);
			}
			if (MinSD < 7.0f)
			{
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
	const double T0 = FPlatformTime::Seconds();
	FWbMapData& Old = *Map;
	if (Old.W != NewMap.W || Old.H != NewMap.H)
	{
		return 0.0;
	}
	// What differs: the corner rectangle to rebuild, and whether the shore or the built-up masks moved.
	int32 X0 = MAX_int32, Y0 = MAX_int32, X1 = MIN_int32, Y1 = MIN_int32;
	bool bMasks = false;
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
			const bool bWater = Old.WaterLevel[I] != NewMap.WaterLevel[I] || Old.Flat[I] != NewMap.Flat[I];
			if (bWater || Old.Ground[I] != NewMap.Ground[I] || Old.GroundVar[I] != NewMap.GroundVar[I])
			{
				X0 = FMath::Min(X0, X); Y0 = FMath::Min(Y0, Y); X1 = FMath::Max(X1, X + 1); Y1 = FMath::Max(Y1, Y + 1);
				bMasks |= bWater;
			}
		}
	}
	Old = NewMap;
	int32 Count = 0;
	if (X1 >= X0)
	{
		if (bMasks)
		{
			Land.RebuildMasks();
		}
		// The smooth surface reaches three tiles from a changed corner.
		const double MX0 = (X0 - 3) * 8.0, MY0 = (Y0 - 3) * 8.0, MX1 = (X1 + 3) * 8.0, MY1 = (Y1 + 3) * 8.0;
		UpdateKindMapRegion(MX0, MY0, MX1, MY1);
		for (FChunk& Chunk : Chunks)
		{
			const double M = Chunk.Size / Chunk.Cells;
			if (Chunk.Origin.X - M < MX1 && Chunk.Origin.X + Chunk.Size + M > MX0 && Chunk.Origin.Y - M < MY1 && Chunk.Origin.Y + Chunk.Size + M > MY0)
			{
				BuildChunk(Chunk);
				++Count;
			}
		}
		if (bMasks)
		{
			BuildWater();
		}
	}
	if (OutChunks)
	{
		*OutChunks = Count;
	}
	const double Ms = (FPlatformTime::Seconds() - T0) * 1000.0;
	if (TestSteps > 0 || TestPending > 0)
	{
		TestMs.Add(Ms);
		UE_LOG(LogWb, Display, TEXT("LogWb: terraform edit %d: %d chunks rebuilt, %.2f ms"), TestMs.Num(), Count, Ms);
		TestPending = 0;
	}
	return Ms;
}

void AWbTerrain::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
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
