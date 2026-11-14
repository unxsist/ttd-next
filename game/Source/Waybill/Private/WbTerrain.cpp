#include "WbTerrain.h"
#include "WbCamera.h"
#include "WbCommon.h"
#include "WbGameMode.h"
#include "WbGroundCover.h"
#include "WbMeshBuild.h"
#include "WbObjects.h"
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
		return Tex;
	}

	void TerrainUploadAll(UTexture2D* Tex, const TArray<FColor>& Pixels, int32 N)
	{
		FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(0, 0, 0, 0, N, N);
		Tex->UpdateTextureRegions(0, 1, Region, N * sizeof(FColor), sizeof(FColor), reinterpret_cast<uint8*>(const_cast<FColor*>(Pixels.GetData())),
			[](uint8*, const FUpdateTextureRegion2D* Regions) { delete Regions; });
	}
}

void AWbTerrain::BuildGround()
{
	TArray<FWbTrackLine> Lines;
	TArray<FWbTrackStructure> Structures;
	if (SimBridge)
	{
		SimBridge->GetTrack(Lines, Structures);
	}
	Ground.Build(Land, Lines);
	Ground.Encode(GroundPixelsA, GroundPixelsB);
	if (GroundMapA && GroundMapA->GetSizeX() == Ground.N)
	{
		TerrainUploadAll(GroundMapA, GroundPixelsA, Ground.N);
		TerrainUploadAll(GroundMapB, GroundPixelsB, Ground.N);
	}
	else
	{
		GroundMapA = TerrainDataTexture(Ground.N, GroundPixelsA, TF_Bilinear, TEXT("WbGroundMapA"));
		GroundMapB = TerrainDataTexture(Ground.N, GroundPixelsB, TF_Bilinear, TEXT("WbGroundMapB"));
	}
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
}

void AWbTerrain::BuildWorld(const TSharedRef<FWbMapData>& InMap, TFunction<double(double, double)> CoreHeight, FWbSimBridge* Bridge)
{
	const double T0 = FPlatformTime::Seconds();
	Map = InMap;
	SimBridge = Bridge;
	Land.Build(InMap, MoveTemp(CoreHeight));
	BuildGround();
	AWbCameraPawn::GroundHeight = [this](double X, double Y) { return Land.Height(X, Y); };

	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Generated/Materials/M_Terrain.M_Terrain"));
	if (!Base)
	{
		UE_LOG(LogWb, Warning, TEXT("LogWb: M_Terrain not found: run Tools/Editor/build_all.py (the land shows the engine's default material)"));
		Base = UMaterial::GetDefaultMaterial(MD_Surface);
	}
	TerrainMaterial = UMaterialInstanceDynamic::Create(Base, this);
	// rail (building): the kind map covers the map and 1792 m round it, in whole far chunks (256 m).
	KindSize = FMath::Max(4096.0, FMath::CeilToDouble((FMath::Max(Map->SizeX(), Map->SizeY()) - 2.0 * KindMin) / 256.0) * 256.0);
	KindN = FMath::RoundToInt32(KindSize / KindCell);
	BuildKindMap();
	TerrainMaterial->SetTextureParameterValue(TEXT("KindMap"), KindMap);
	TerrainMaterial->SetVectorParameterValue(TEXT("KindRect"),
		FLinearColor(float(KindMin * Wb::CmPerM), float(-(KindMin + KindSize) * Wb::CmPerM), float(1.0 / (KindSize * Wb::CmPerM)), float(KindN)));
	TerrainMaterial->SetTextureParameterValue(TEXT("ParcelMap"), ParcelMap);
	TerrainMaterial->SetTextureParameterValue(TEXT("GroundA"), GroundMapA);
	TerrainMaterial->SetTextureParameterValue(TEXT("GroundB"), GroundMapB);
	TerrainMaterial->SetVectorParameterValue(TEXT("GroundRect"),
		FLinearColor(float(Ground.Min * Wb::CmPerM), float(-(Ground.Min + Ground.Size()) * Wb::CmPerM), float(1.0 / (Ground.Size() * Wb::CmPerM)), float(Ground.N)));
	TerrainMaterial->SetScalarParameterValue(TEXT("MapSize"), float(FMath::Max(Map->SizeX(), Map->SizeY())));
	ApplyTune();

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
	// What grows on it (not on the gallery's review floor).
	if (FCString::Strifind(FCommandLine::Get(), TEXT("-gallery")) == nullptr)
	{
		Cover = GetWorld()->SpawnActor<AWbGroundCover>(AWbGroundCover::StaticClass(), FTransform::Identity);
		Cover->Build(this);
	}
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
	return FColor(Kind, Parcel.Hash, uint8(FMath::Clamp(FMath::RoundToInt32(128.0f + SD * 7.9f), 0, 255)), uint8(FMath::RoundToInt32(Flat * 255.0f)));
}

void AWbTerrain::BuildKindMap()
{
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
	KindMap = TerrainDataTexture(KindN, KindPixels, TF_Nearest, TEXT("WbKindMap"));
	ParcelMap = TerrainDataTexture(KindN, ParcelPixels, TF_Nearest, TEXT("WbParcelMap"));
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
			KindPixels[J * KindN + I] = KindTexel(KindMin + (I + 0.5) * KindCell, Y, ParcelPixels[J * KindN + I]);
		}
	}
	for (int32 Pass = 0; Pass < 2; ++Pass)
	{
		FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(I0, J0, I0, J0, I1 - I0 + 1, J1 - J0 + 1);
		(Pass == 0 ? KindMap : ParcelMap)->UpdateTextureRegions(0, 1, Region, KindN * sizeof(FColor), sizeof(FColor),
			reinterpret_cast<uint8*>((Pass == 0 ? KindPixels : ParcelPixels).GetData()), [](uint8*, const FUpdateTextureRegion2D* Regions) { delete Regions; });
	}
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
				for (const FWbPad& Pad : Map->Pads)
				{
					if (!Pad.bCut || Pad.WaterUpper <= Pad.WaterLower) { continue; }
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
			const bool bWater = Old.WaterLevel[I] != NewMap.WaterLevel[I] || Old.Flat[I] != NewMap.Flat[I];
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

int32 AWbTerrain::RedoLandRect(int32 X0, int32 Y0, int32 X1, int32 Y1, bool bMasks, bool bKinds)
{
	// rail (chunks): what OnMapChanged did once it knew the corner rectangle that changed.
	int32 Count = 0;
	if (X1 >= X0)
	{
		if (bMasks)
		{
			Land.RebuildMasks();
		}
		// The smooth surface reaches three tiles from a changed corner.
		const double MX0 = (X0 - 3) * 8.0, MY0 = (Y0 - 3) * 8.0, MX1 = (X1 + 3) * 8.0, MY1 = (Y1 + 3) * 8.0;
		// Parcels, margins and damp follow the ground's kinds: redone (the whole map) only when kinds, water or flat
		// flags changed. A change of heights alone (the terraform tool) leaves them be. rail (building)
		if (bKinds) { BuildGround(); }
		UpdateKindMapRegion(MX0, MY0, MX1, MY1);
		// rail (building): the chunks in reach a frame at a time (Tick), and the ground cover the same way.
		for (int32 C = 0; C < Chunks.Num(); ++C)
		{
			const FChunk& Chunk = Chunks[C];
			const double M = Chunk.Size / Chunk.Cells;
			if (Chunk.Origin.X - M < MX1 && Chunk.Origin.X + Chunk.Size + M > MX0 && Chunk.Origin.Y - M < MY1 && Chunk.Origin.Y + Chunk.Size + M > MY0)
			{
				DirtyChunks.AddUnique(C);
				++Count;
			}
		}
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
	for (const FIntRect& R : Areas)
	{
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
					X0 = FMath::Min(X0, X); Y0 = FMath::Min(Y0, Y); X1 = FMath::Max(X1, X); Y1 = FMath::Max(Y1, Y);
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
					X0 = FMath::Min(X0, X); Y0 = FMath::Min(Y0, Y); X1 = FMath::Max(X1, X + 1); Y1 = FMath::Max(Y1, Y + 1);
					bMasks |= bWater;
					bKinds = true;
				}
				// Built-up flags: a town's house, or track (whose formation changes with it, and which the railway tells
				// the land about itself: AWbRailWorld::TellLand).
				const bool bFormChanged = bForm && (OldForm[K] != M.Formation[I] || OldFormLevel[K] != M.FormationLevel[I]);
				if (OldFlat[K] != M.Flat[I] && !bFormChanged) { FlatTiles.Add(FIntPoint(X, Y)); }
			}
		}
	}
	int32 Count = 0;
	if (X1 >= X0)
	{
		Count = RedoLandRect(X0, Y0, X1, Y1, bMasks, bKinds);
	}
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
	}
}

double AWbTerrain::OnTilesChanged(const TArray<FIntPoint>& Tiles, TFunctionRef<void(FWbMapData&)> Edit)
{
	const double T0 = FPlatformTime::Seconds();
	if (!Map || Tiles.Num() == 0) { return 0.0; }
	Edit(*Map);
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
	for (int32 C = 0; C < Chunks.Num(); ++C)
	{
		const FChunk& Chunk = Chunks[C];
		const double M = Chunk.Size / Chunk.Cells;
		if (Chunk.Origin.X - M < MX1 && Chunk.Origin.X + Chunk.Size + M > MX0 && Chunk.Origin.Y - M < MY1 && Chunk.Origin.Y + Chunk.Size + M > MY0) { DirtyChunks.AddUnique(C); }
	}
	if (Cover) { Cover->QueueArea(X0 - 8.0, Y0 - 8.0, X1 + 8.0, Y1 + 8.0); }
}

void AWbTerrain::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (DirtyPlaces.Num() > 0)
	{
		// rail (building): a place or two a frame (tune terrain.places_per_frame, 2): its ground maps, then its chunks and cover are queued.
		TArray<FWbTrackLine> Lines;
		TArray<FWbTrackStructure> Structures;
		if (SimBridge) { SimBridge->GetTrack(Lines, Structures); }
		const int32 Count = FMath::Min(DirtyPlaces.Num(), FMath::Max(1, FMath::RoundToInt32(FWbTune::Get().F(TEXT("terrain.places_per_frame"), 2.0f))));
		for (int32 I = 0; I < Count; ++I) { RedoPlace(DirtyPlaces[I], Lines); }
		DirtyPlaces.RemoveAt(0, Count, EAllowShrinking::No);
	}
	else if (DirtyChunks.Num() > 0)
	{
		// rail (building): the chunks a change reached, a few a frame (tune terrain.rebuild_per_frame, 1).
		const int32 Count = FMath::Min(DirtyChunks.Num(), FMath::Max(1, FMath::RoundToInt32(FWbTune::Get().F(TEXT("terrain.rebuild_per_frame"), 1.0f))));
		for (int32 I = 0; I < Count; ++I) { BuildChunk(Chunks[DirtyChunks[I]]); }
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
