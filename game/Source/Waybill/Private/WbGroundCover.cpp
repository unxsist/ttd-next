#include "WbGroundCover.h"
#include "WbRoads.h"
#include "WbProfile.h"
#include "WbAssets.h"
#include "WbCommon.h"
#include "WbGround.h"
#include "WbTerrain.h"
#include "WbTune.h"
#include "WbViewArea.h"

#include "Async/Async.h"
#include "Async/ParallelFor.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"

namespace
{
	// The terrain material's noise (wb_hlsl.py, WbFn), so plants and paint agree on where a border wanders.
	FORCEINLINE float CoverHash21(float X, float Y)
	{
		float PX = FMath::Frac(X * 0.1031f), PY = FMath::Frac(Y * 0.1030f);
		const float D = PX * (PY + 33.33f) + PY * (PX + 33.33f);
		PX += D; PY += D;
		return FMath::Frac((PX + PY) * PX);
	}
	float CoverNoise2(float X, float Y)
	{
		const float IX = FMath::FloorToFloat(X), IY = FMath::FloorToFloat(Y);
		float FX = X - IX, FY = Y - IY;
		FX = FX * FX * (3.0f - 2.0f * FX);
		FY = FY * FY * (3.0f - 2.0f * FY);
		return FMath::Lerp(FMath::Lerp(CoverHash21(IX, IY), CoverHash21(IX + 1.0f, IY), FX), FMath::Lerp(CoverHash21(IX, IY + 1.0f), CoverHash21(IX + 1.0f, IY + 1.0f), FX), FY);
	}
	FORCEINLINE uint32 CoverMix(uint32 H)
	{
		H ^= H >> 16; H *= 0x7FEB352Du; H ^= H >> 15; H *= 0x846CA68Bu; H ^= H >> 16;
		return H;
	}
	FORCEINLINE float CoverRand(uint32 I, uint32 J, uint32 Salt)
	{
		return float(CoverMix(I * 73856093u ^ J * 19349663u ^ Salt * 83492791u) & 0xFFFFFF) / float(0x1000000);
	}
	FORCEINLINE float CoverSmooth(float A, float B, float X)
	{
		const float T = FMath::Clamp((X - A) / (B - A), 0.0f, 1.0f);
		return T * T * (3.0f - 2.0f * T);
	}
}

AWbGroundCover::AWbGroundCover()
{
	PrimaryActorTick.bCanEverTick = true;
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Static);
	SetRootComponent(Root);
}

void AWbGroundCover::LoadPlants()
{
	// The plant, the widest view it is drawn in (metres per pixel), whether it casts a shadow.
	// (art/blender/flora: long unmown grass with seed heads; a tuft of blades; cow parsley, buttercups and campion;
	// a nettle bed with docks; common reed. The crops borrow the tuft and the herbs until they have plants of their own.)
	const bool bShadows = FWbTune::Get().F(TEXT("cover.shadows"), 1.0f) > 0.5f;
	Plants[TallGrass] = { TEXT("grass_tuft_b"), 0.24f, bShadows };
	Plants[ShortGrass] = { TEXT("grass_tuft_a"), 0.13f, false };
	Plants[Herbs] = { TEXT("flowers_patch_a"), 0.20f, bShadows };
	Plants[Nettles] = { TEXT("flowers_patch_b"), 0.20f, bShadows };
	Plants[Reeds] = { TEXT("reeds_clump_a"), 0.32f, bShadows };
	Plants[CropCereal] = { TEXT("grass_tuft_a"), 0.065f, false };
	Plants[CropRape] = { TEXT("flowers_patch_a"), 0.065f, false };

	const FWbTune& T = FWbTune::Get();
	const float PxScale = T.F(TEXT("cover.px_scale"), 1.0f);
	FWbAssets& Assets = FWbAssets::Get();
	UMaterialInterface* Master = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Generated/Materials/M_GroundCover.M_GroundCover"));
	if (!Master)
	{
		UE_LOG(LogWb, Warning, TEXT("LogWb: M_GroundCover not found: run the material build (ground cover keeps its imported materials and does not fade)"));
	}
	for (int32 P = 0; P < PlantCount; ++P)
	{
		FPlant& Plant = Plants[P];
		Plant.MaxPx *= PxScale;
		Plant.Mesh = Assets.Find(FName(Plant.Asset)) ? Assets.LoadMesh(FName(Plant.Asset)) : nullptr;
		if (!Plant.Mesh)
		{
			UE_LOG(LogWb, Warning, TEXT("LogWb: ground cover: no mesh for %s"), Plant.Asset);
			continue;
		}
		AllMeshes.AddUnique(Plant.Mesh);
		const TArray<FStaticMaterial>& Slots = Plant.Mesh->GetStaticMaterials();
		for (int32 S = 0; S < Slots.Num(); ++S)
		{
			UMaterialInstanceDynamic* MID = nullptr;
			if (Master)
			{
				MID = UMaterialInstanceDynamic::Create(Master, this);
				UTexture* Tex = nullptr;
				if (Slots[S].MaterialInterface && Slots[S].MaterialInterface->GetTextureParameterValue(FHashedMaterialParameterInfo(TEXT("BaseColor")), Tex) && Tex)
				{
					MID->SetTextureParameterValue(TEXT("BaseColor"), Tex);
				}
				// Herbs flower, die back to stems and vanish under snow; grass and reeds only change colour. A crop borrowing them does neither.
				const FString Slot = Slots[S].MaterialSlotName.ToString();
				const bool bHerb = (Slot.Contains(TEXT("herb")) || Slot.Contains(TEXT("dock")) || Slot.Contains(TEXT("petal")) || Slot.Contains(TEXT("lily"))) && P != CropRape;
				MID->SetScalarParameterValue(TEXT("Herb"), bHerb ? 1.0f : 0.0f);
				// Rapeseed borrows the herbs: its flowers take the crop's yellow. Reeds keep more of their own colour (brown heads, pale stems).
				MID->SetScalarParameterValue(TEXT("FlowerTint"), P == CropRape ? 1.0f : 0.0f);
				MID->SetScalarParameterValue(TEXT("OwnColour"), P == Reeds ? 0.9f : FWbTune::Get().F(TEXT("cover.own"), 0.45f));
				AllMaterials.Add(MID);
			}
			Plant.Materials.Add(MID);
		}
	}
}

void AWbGroundCover::Build(AWbTerrain* InTerrain)
{
	const double T0 = FPlatformTime::Seconds();
	Terrain = InTerrain;
	if (!Terrain || !Terrain->GetGround().IsValid())
	{
		return;
	}
	const FWbTune& T = FWbTune::Get();
	Density = T.F(TEXT("cover.density"), 1.0f);
	if (Density <= 0.0f)
	{
		UE_LOG(LogWb, Display, TEXT("LogWb: ground cover: off (cover.density = 0)"));
		return;
	}
	SeasonCollection = LoadObject<UMaterialParameterCollection>(nullptr, TEXT("/Game/Generated/Materials/MPC_Season.MPC_Season"));
	LoadPlants();

	const FWbMapData& M = Terrain->GetLand().GetMap();
	const int32 NX = FMath::CeilToInt32(M.SizeX() / ChunkSize), NY = FMath::CeilToInt32(M.SizeY() / ChunkSize);
	Chunks.SetNum(NX * NY);
	ChunksX = NX;
	for (int32 J = 0; J < NY; ++J)
	{
		for (int32 I = 0; I < NX; ++I) { Chunks[J * NX + I].Origin = FVector2D(I * ChunkSize, J * ChunkSize); }
	}
	// rail (the decades): a large map grows its cover round the camera's view only (Tick), from the first frame.
	bStream = Chunks.Num() > FMath::RoundToInt32(T.F(TEXT("cover.stream_from"), 1600.0f));
	if (bStream)
	{
		UE_LOG(LogWb, Display, TEXT("LogWb: ground cover: %d chunks: grown round the camera's view as it goes"), Chunks.Num());
		return;
	}
	TArray<FGrown> Grown;
	Grown.SetNum(Chunks.Num());
	ParallelFor(Chunks.Num(), [&](int32 C) { Grow(Chunks[C], Grown[C]); });
	const double T1 = FPlatformTime::Seconds();
	int32 Counts[PlantCount] = {};
	for (int32 C = 0; C < Chunks.Num(); ++C)
	{
		for (int32 P = 0; P < PlantCount; ++P) { Counts[P] += Grown[C].Transforms[P].Num(); }
		Plant(Chunks[C], Grown[C]);
	}
	UE_LOG(LogWb, Display, TEXT("LogWb: ground cover: %d plants in %d chunks (long grass %d, short grass %d, herbs %d, nettles %d, reeds %d, cereal %d, rape %d), grown in %.0f ms, planted in %.0f ms"),
		TotalInstances, Chunks.Num(), Counts[TallGrass], Counts[ShortGrass], Counts[Herbs], Counts[Nettles], Counts[Reeds], Counts[CropCereal], Counts[CropRape],
		(T1 - T0) * 1000.0, (FPlatformTime::Seconds() - T1) * 1000.0);
}

void AWbGroundCover::Grow(const FChunk& Chunk, FGrown& Out) const
{
	const FWbLand& Land = Terrain->GetLand();
	const FWbGround& G = Terrain->GetGround();
	const FWbMapData& M = Land.GetMap();
	const FWbTune& T = FWbTune::Get();
	const float WarpScale = T.F(TEXT("ground.warp"), 1.0f);
	const float LaneW = T.F(TEXT("ground.lane_width"), 1.0f);
	const double Cell = FWbGround::Cell;
	// big maps and memory: cells are counted from the map's own corner (less the margin), not from the ground's window, so a
	// plant is the same plant wherever the window lies; the fields are read at the window's index (FI, FJ).
	const double Origin = -FWbGround::Margin;
	const int32 OffI = FMath::RoundToInt32((G.Min - Origin) / Cell), OffJ = FMath::RoundToInt32((G.MinYM - Origin) / Cell);
	const int32 I0 = FMath::RoundToInt32((Chunk.Origin.X - Origin) / Cell), J0 = FMath::RoundToInt32((Chunk.Origin.Y - Origin) / Cell);
	const int32 Cells = FMath::RoundToInt32(ChunkSize / Cell);

	float FieldDate = 0.5f;
	// Look: which ground photograph the plant takes its colour from: 0 grass, 1 lush, 2 pasture, 3 meadow, 4 rough, 5 worn, 6 young corn, 7 rapeseed.
	float Look = 0.0f;
	auto Add = [&](EPlant P, double X, double Y, float Scale, float ScaleZ, const FLinearColor& Tint, float Limit, float Kind, uint32 Seed)
	{
		if (!Plants[P].Mesh) { return; }
		const double Z = Land.Height(X, Y);
		Out.MinZ = FMath::Min(Out.MinZ, Z);
		Out.MaxZ = FMath::Max(Out.MaxZ, Z + 2.2);
		const float Yaw = float(Seed & 0xFFFF) * (360.0f / 65536.0f);
		Out.Transforms[P].Add(FTransform(FRotator(0.0f, Yaw, 0.0f), Wb::ToUE(X, Y, Z - 0.02), FVector(Scale, Scale, Scale * ScaleZ)));
		const float R = float((Seed >> 8) & 0xFFFF) / 65536.0f;
		Out.Data[P].Append({ R, Tint.R, Tint.G, Tint.B, Limit * Plants[P].MaxPx, Kind, Scale * ScaleZ, FieldDate, Look });
	};

	for (int32 DJ = 0; DJ < Cells; ++DJ)
	{
		const int32 J = J0 + DJ, FJ = J - OffJ;
		if (FJ < 1 || FJ >= G.N - 1) { continue; }
		for (int32 DI = 0; DI < Cells; ++DI)
		{
			const int32 I = I0 + DI, FI = I - OffI;
			if (FI < 1 || FI >= G.N - 1) { continue; }
			const uint32 UI = uint32(I), UJ = uint32(J);
			// A point somewhere in this half-metre cell.
			const double X = Origin + (I + CoverRand(UI, UJ, 1)) * Cell, Y = Origin + (J + CoverRand(UI, UJ, 2)) * Cell;
			if (!M.HasTile(FMath::FloorToInt32(X / 8.0), FMath::FloorToInt32(Y / 8.0))) { continue; }
			const int32 K = FJ * G.N + FI;
			// Within reach of a hedge, fence or wall the ground is read from further into the field on this side of it (as the material does).
			const float B0 = G.Sample(G.Barrier, X, Y, FWbGround::MaxBarrier);
			FVector2f Push(G.Sample(G.Barrier, X + 1.0, Y, FWbGround::MaxBarrier) - B0, G.Sample(G.Barrier, X, Y + 1.0, FWbGround::MaxBarrier) - B0);
			const float AwayLen = Push.Size();
			Push = AwayLen > 0.05f ? Push / AwayLen * ((1.0f - CoverSmooth(0.0f, 5.5f, B0)) * 5.0f) : FVector2f::ZeroVector;
			const int32 TX = FMath::Clamp(FMath::FloorToInt32((X + Push.X) / 8.0), 0, M.W - 1), TY = FMath::Clamp(FMath::FloorToInt32((Y + Push.Y) / 8.0), 0, M.H - 1);
			const float Wear = G.Wear[K], Building = G.Building[K], Track = G.Track[K], Barrier = G.Barrier[K], Wet = G.Wet[K], Tree = G.Tree[K];
			if (Building < 0.25f || Track < 1.95f || Wear > 0.5f) { continue; }
			uint8 Kind = M.Ground[M.TileIndex(TX, TY)];
			// colour (quality pass): core's kinds after Garden (16 heath .. 27 potato) grow what their nearest old kind
			// grows until they have plants of their own (the terrain shader draws them the same way, wb_ground.py)
			if (Kind >= 16) { static const uint8 Fallback[12] = { 1, 1, 9, 14, 1, 2, 15, 0, 5, 3, 4, 5 }; Kind = Fallback[FMath::Min<int32>(Kind - 16, 11)]; }
			Kind = Land.YardGround(TX, TY, Kind);   // rail (the decades): the town's yards (WbLand.h)
			// parks item: a town's lawn and its parks are mown: what grows on a garden, thinner and with fewer flowers (below)
			const bool bParkLawn = Kind == FWbLand::GroundPark;
			if (bParkLawn) { Kind = uint8(EWbGround::Garden); }
			float SD = 16.0f, WZ = 0.0f;
			Land.ShoreSeen(X, Y, SD, WZ);   // rail (site fit): a bank inside a water tile is bank, and grows (WbLand.h)
			if (SD < -1.3f) { continue; }
			if (Kind == uint8(EWbGround::Water)) { uint8 SeenVar = 0; Land.GroundSeen(X, Y, Kind, SeenVar); }   // rail (site fit)

			// Where the material draws its wandering borders (the same noise, the same amounts).
			const float FX = float(X), FY = float(Y);
			const float Built = Land.FlatWeight(X, Y);
			const FVector2f WarpLow(CoverNoise2(FX * 0.031f, FY * 0.031f) - 0.5f, CoverNoise2(FX * 0.031f + 37.0f, FY * 0.031f + 37.0f) - 0.5f);
			const FVector2f WarpMid(CoverNoise2(FX * 0.085f + 11.0f, FY * 0.085f + 11.0f) - 0.5f, CoverNoise2(FX * 0.085f + 71.0f, FY * 0.085f + 71.0f) - 0.5f);
			const FVector2f WarpFine = FVector2f(CoverNoise2(FX * 0.41f + 5.0f, FY * 0.41f + 5.0f) - 0.5f, CoverNoise2(FX * 0.41f + 31.0f, FY * 0.41f + 31.0f) - 0.5f) * 0.45f
				+ FVector2f(CoverNoise2(FX * 1.7f + 5.0f, FY * 1.7f + 5.0f) - 0.5f, CoverNoise2(FX * 1.7f + 31.0f, FY * 1.7f + 31.0f) - 0.5f) * 0.2f;
			const float Open = FMath::Clamp(1.0f - Built * 1.5f, 0.0f, 1.0f) * WarpScale;
			const FVector2f LaneWarp = (WarpLow * 2.2f + WarpMid * 0.5f + WarpFine * 0.5f) * (Open * CoverSmooth(2.0f, 6.0f, Track));
			const FVector2f Warp = (WarpLow * 2.4f + WarpMid * 0.9f + WarpFine) * (Open * CoverSmooth(0.5f, 3.5f, Barrier) * CoverSmooth(1.5f, 5.0f, Track));
			const float Edge = G.Sample(G.Edge, X + Warp.X + Push.X, Y + Warp.Y + Push.Y, FWbGround::MaxEdge);
			const float Road = FMath::Min(G.Sample(G.Road, X + LaneWarp.X, Y + LaneWarp.Y, 24.0f), 8.0f);

			const bool bLane = Kind == uint8(EWbGround::LaneDirt), bStreet = Kind == uint8(EWbGround::RoadCobble);
			const bool bGrassy = Kind == uint8(EWbGround::Grass) || Kind == uint8(EWbGround::Meadow) || Kind == uint8(EWbGround::Pasture) || Kind == uint8(EWbGround::Garden) || bLane || bStreet;
			const bool bCrop = Kind >= uint8(EWbGround::FieldCereal) && Kind <= uint8(EWbGround::FieldRoots);
			const bool bPloughed = Kind == uint8(EWbGround::FieldPloughed);
			const bool bYard = Kind == uint8(EWbGround::Gravel);
			const bool bSand = Kind == uint8(EWbGround::Sand);
			const bool bForest = Kind == uint8(EWbGround::ForestFloor);
			if (Kind == uint8(EWbGround::Paving) || Kind == uint8(EWbGround::Rock)) { continue; }
			// Nothing grows on a station's parts (runways, taxiways, aprons, stops, bays, quays, platforms): an airfield's grass
			// is the ground's own, mown (the core's station tiles, FWbMapData::Station).
			if (M.Station.Num() == M.W * M.H && M.Station[M.TileIndex(TX, TY)] != 0) { continue; }
			// roads-engine: nor on a motorway's carriageways, shoulders and verges (FWbMapData::RoadNear).
			if (M.RoadNear.Num() == M.W * M.H && M.RoadNear[M.TileIndex(TX, TY)] == 2) { continue; }
			// roads-engine: nothing grows on a street's carriageway, kerbs and footways, whichever tile the point is on: a
			// diagonal street and its footways reach over the corners of the tiles beside it (the band measured unwarped).
			{
				bool bStreetNear = bStreet;
				for (int32 NY = -1; NY <= 1 && !bStreetNear; ++NY)
				{
					for (int32 NX = -1; NX <= 1 && !bStreetNear; ++NX)
					{
						const int32 QX = FMath::FloorToInt32(X / 8.0) + NX, QY = FMath::FloorToInt32(Y / 8.0) + NY;
						bStreetNear = M.HasTile(QX, QY) && M.Ground[M.TileIndex(QX, QY)] == uint8(EWbGround::RoadCobble);
					}
				}
				const float RoadHere = G.Sample(G.Road, X, Y, 24.0f);
				if (bStreetNear && RoadHere < 4.1f) { continue; }
				if (!bLane && RoadHere < 1.4f) { continue; }   // any road's own band
				// With the roads drawn as surfaces (roads.surface) a lane is a strip of earth along the core's line, 1.5 m either
				// side: nothing grows through it (build-lead saw tufts down a new 1905 lane), on whatever tile the point is.
				if (FWbRoadKit::bModulesOff && RoadHere < 1.9f) { continue; }
			}
			if (bLane && Road < 1.55f * LaneW && !(Road < 0.30f)) { continue; }       // the trodden width, but for the strip between the ruts

			const FWbGround::FParcel Parcel = G.ParcelAt(X + Push.X, Y + Push.Y);
			const float Tone = Parcel.Tone / 255.0f, Date = Parcel.Date / 255.0f;
			FieldDate = Date;
			// Slow drifts: where growth is rank, where flowers come.
			const float N17 = CoverNoise2(FX / 17.0f + 1.3f, FY / 17.0f + 1.3f), N5 = CoverNoise2(FX / 5.3f + 9.0f, FY / 5.3f + 9.0f), N2 = CoverNoise2(FX / 1.9f + 21.0f, FY / 1.9f + 21.0f);
			const float Drift = CoverNoise2(FX / 9.0f + 33.0f, FY / 9.0f + 33.0f);
			const float NearWater = SD < 9.0f ? 1.0f - CoverSmooth(1.5f, 9.0f, SD) : 0.0f;
			const float Lush = FMath::Clamp(0.45f + (N17 - 0.5f) * 0.8f + Wet * 0.6f + NearWater * 0.4f + Tree * 0.2f, 0.0f, 1.0f);

			// The margin: along a boundary, a hedge, a wall, a building, a lane's shoulder, the railway's bank.
			const float VergeW = 0.7f + 1.9f * CoverNoise2(FX / 6.1f + 13.0f, FY / 6.1f + 13.0f) + 0.9f * (N2 - 0.5f);
			// rail (the decades): a town's yard has no fields in it, so no field margins (the parcels' edges) across its lawn.
			const bool bInYard = Land.YardAt(TX, TY) != 0;
			float Verge = FMath::Max3(bInYard ? 0.0f : 1.0f - CoverSmooth(VergeW * 0.55f, VergeW, Edge), 1.0f - CoverSmooth(0.7f, 1.7f + N5 * 0.9f, Barrier), (1.0f - CoverSmooth(0.7f, 1.4f + N5 * 0.9f, Building)) * 0.8f);
			if (bLane) { Verge = FMath::Max(Verge, CoverSmooth(1.5f * LaneW, 2.2f * LaneW, Road) * 0.8f); }
			if (Track < 6.2f && Track > 3.4f) { Verge = FMath::Max(Verge, 0.8f); }
			if (Barrier < 0.35f) { Verge = 0.0f; }         // right under the hedge nothing grows

			// Colours the plants share with the ground under them: lush is darker and bluer, dry is paler and yellower.
			// (multipliers on the ground photograph the plant reads: the material's own lush-and-dry drift, a little of the plant's own)
			const FLinearColor LushC(0.93f, 0.99f, 0.97f), DryC(1.07f, 1.01f, 0.88f);
			const FLinearColor Base = FMath::Lerp(DryC, LushC, Lush) * (0.90f + 0.20f * CoverRand(UI, UJ, 3)) * (1.0f + (Tone - 0.5f) * 0.25f);
			const bool bLushHere = Lush > 0.62f;
			const float R4 = CoverRand(UI, UJ, 4), R5 = CoverRand(UI, UJ, 5), R6 = CoverRand(UI, UJ, 6), R7 = CoverRand(UI, UJ, 7);
			const uint32 Seed = CoverMix(UI * 7919u + UJ * 104729u);

			// ---- reeds: where the land meets the water, in reaches, thick in the backwaters
			// Fresh, still water only: not by the sea (the core marks sea tiles, docs/core/api.md 22), nor beyond the map.
			bool bFresh = SD > -1.2f && SD < 0.9f && Built < 0.3f;
			if (bFresh)
			{
				const int32 RTX = FMath::FloorToInt32(X / 8.0), RTY = FMath::FloorToInt32(Y / 8.0);
				for (int32 DY = -3; DY <= 3 && bFresh; ++DY)
				{
					for (int32 DX = -3; DX <= 3 && bFresh; ++DX)
					{
						if (!M.HasTile(RTX + DX, RTY + DY)) { bFresh = false; break; }
						const int32 RI = M.TileIndex(RTX + DX, RTY + DY);
						if (M.Ground[RI] == uint8(EWbGround::Water) && (M.GroundVar[RI] & 0x03) == 3) { bFresh = false; }   // wb::kWorkSea
					}
				}
			}
			if (bFresh)
			{
				const float Reach = CoverSmooth(0.42f, 0.62f, CoverNoise2(FX / 14.0f + 40.0f, FY / 14.0f + 40.0f) * 0.7f + N5 * 0.3f);
				if (R4 < 0.07f * Reach * Density)
				{
					Look = 1.0f;
					Add(Reeds, X, Y, 0.6f + 0.45f * R5, 0.8f + 0.35f * R6, FLinearColor(0.95f, 1.0f, 0.90f) * (0.88f + 0.2f * R7), 0.6f + 0.4f * R5, 3.0f, Seed);
				}
			}
			if (SD < 0.35f) { continue; }

			if (bCrop || bPloughed)
			{
				// The margin of the corn: rough grass, poppies and cornflowers.
				if (Verge > 0.35f)
				{
					Look = bLushHere ? 1.0f : 4.0f;
					if (R4 < 0.30f * Verge * Density) { Add(TallGrass, X, Y, 0.7f + 0.5f * R5, 0.75f + 0.5f * R6, Base * 0.92f, 0.5f + 0.5f * R7, 0.0f, Seed); }
					else if (R4 > 0.965f && Drift > 0.45f) { Add(Herbs, X, Y, 0.6f + 0.4f * R5, 0.8f + 0.4f * R6, Base, 0.5f + 0.5f * R7, 0.0f, Seed); }
					continue;
				}
				if (bPloughed || Edge < 1.2f) { continue; }
				// The crop itself, in the field's own rows: half a metre apart, a plant every cell along them.
				const float Ang = Parcel.Angle * (UE_PI / 255.0f);
				const FVector2D Along(FMath::Cos(Ang), FMath::Sin(Ang)), Across(Along.Y, -Along.X);
				const double A = X * Across.X + Y * Across.Y;
				const double Row = FMath::RoundToDouble(A / 0.5) * 0.5;
				const double RX = X + Across.X * (Row - A) * 0.8, RY = Y + Across.Y * (Row - A) * 0.8;
				if (Kind == uint8(EWbGround::FieldRapeseed))
				{
					Look = 7.0f;
					if (R4 < 0.22f * Density) { Add(CropRape, RX, RY, 0.75f + 0.25f * R5, 1.15f + 0.3f * R6, FLinearColor(1.0f, 0.88f, 0.25f) * (0.9f + 0.2f * R7), 0.45f + 0.55f * R7, 2.0f, Seed); }
				}
				else if (R4 < (Kind == uint8(EWbGround::FieldRoots) ? 0.45f : 0.95f) * Density)
				{
					const bool bRoots = Kind == uint8(EWbGround::FieldRoots);
					const FLinearColor Young = FMath::Lerp(FLinearColor(0.80f, 1.02f, 1.06f), FLinearColor(1.08f, 1.06f, 0.80f), Date) * (0.92f + 0.16f * R7) * (1.0f + (Tone - 0.5f) * 0.3f);
					Look = 6.0f;
					Add(CropCereal, RX, RY, bRoots ? 0.75f : 0.95f + 0.2f * R5, bRoots ? 0.5f : 1.15f + 0.45f * R6 + 0.3f * Date, bRoots ? Young * 0.7f : Young, 0.45f + 0.55f * R7, 2.0f, Seed);
				}
				continue;
			}

			if (bYard || bSand || bForest)
			{
				// Weeds in the yard and at the edge of the ballast, grass taking hold on the gravel, a little under the trees.
				const float P = bYard ? 0.035f * CoverSmooth(0.45f, 0.7f, N5) : (bSand ? 0.10f * CoverSmooth(0.45f, 0.7f, N5 * 0.55f + N2 * 0.45f) : 0.04f);
				Look = bYard ? 5.0f : (bForest ? 1.0f : 0.0f);
				if (R4 < P * Density) { Add(ShortGrass, X, Y, 0.6f + 0.5f * R5, 0.7f + 0.6f * R6, Base * 0.9f, 0.5f + 0.5f * R7, 0.0f, Seed); }
				continue;
			}
			if (!bGrassy) { continue; }
			// The cess: thin dirty grass and weeds beside the ballast.
			if (Track < 3.4f)
			{
				Look = 5.0f;
				if (R4 < 0.10f * Density) { Add(ShortGrass, X, Y, 0.55f + 0.5f * R5, 0.6f + 0.6f * R6, Base * FLinearColor(0.9f, 0.88f, 0.8f), 0.5f + 0.5f * R7, 0.0f, Seed); }
				continue;
			}
			if (Wear > 0.28f)
			{
				continue;
			}

			const bool bMeadow = Kind == uint8(EWbGround::Meadow), bPasture = Kind == uint8(EWbGround::Pasture), bGarden = Kind == uint8(EWbGround::Garden);
			// Long grass: all of a meadow, every margin, drifts of it in open grass, the bank of the river.
			float Tall = bMeadow ? 0.26f : (bPasture ? 0.0f : (bGarden ? 0.0f : 0.11f * CoverSmooth(0.42f, 0.62f, N17 * 0.6f + N5 * 0.4f)));
			Tall = FMath::Max3(Tall, 0.34f * Verge, 0.30f * NearWater * (bGarden ? 0.0f : 1.0f));
			if (bPasture) { Tall = FMath::Max(Tall, 0.05f * CoverSmooth(0.72f, 0.82f, N5 * 0.6f + N2 * 0.4f)); }       // thistle clumps the stock leave
			// Tussocks come in drifts with clear turf between them, never sprinkled evenly.
			const float Tussocky = CoverSmooth(0.42f, 0.70f, CoverNoise2(FX / 11.0f + 61.0f, FY / 11.0f + 61.0f) * 0.65f + N5 * 0.35f);
			float Short = bMeadow ? 0.22f : (bPasture ? 0.07f * Tussocky * CoverSmooth(0.5f, 0.75f, N2) : (bGarden ? 0.06f : 0.30f * Tussocky));
			if (bLane && Road < 0.30f) { Tall = 0.0f; Short = 0.30f; }
			// Cow parsley, buttercups and campion: the foot of every hedge and wall, lane sides, the edge of the meadow, drifts in the hay.
			float Herb = 0.060f * Verge * CoverSmooth(0.25f, 0.60f, Drift) + (bMeadow ? 0.012f * CoverSmooth(0.45f, 0.75f, Drift) : 0.0f) + 0.02f * NearWater * CoverSmooth(0.4f, 0.7f, Drift);
			// Nettles and docks: where the ground is rich and nobody cuts: against buildings and walls, round gateways and troughs, under hedgerow trees.
			const float Rich = FMath::Max3(1.0f - CoverSmooth(0.6f, 2.2f, Building), CoverSmooth(0.05f, 0.22f, Wear), Tree * 0.6f);
			float Nettle = 0.050f * Rich * FMath::Max(Verge, 0.35f) * CoverSmooth(0.30f, 0.55f, N5);
			if (bPasture) { Herb *= 0.5f; }
			// colour (quality pass): gardens are full of flowers, in beds along their edges and against the house; hay meadows
			// show drifts of buttercup and clover in May. The share of the same plant budget, not more plants.
			if (bGarden) { Herb = 0.05f * FMath::Max(Verge, 1.0f - CoverSmooth(0.6f, 3.0f, Building)) * CoverSmooth(0.2f, 0.5f, Drift) + 0.012f; }
			if (bParkLawn) { Short = 0.010f; Herb = 0.003f + 0.015f * (1.0f - CoverSmooth(0.6f, 2.0f, Building)); Nettle *= 0.1f; Tall *= 0.2f; }
			if (bMeadow) { Herb += 0.02f * CoverSmooth(0.40f, 0.70f, Drift); }
			if (bStreet) { Herb *= 0.3f; Tall *= 0.5f; }
			const float Sum = Tall + Short + Herb + Nettle;
			const float Pick = R4 / FMath::Max(Density, 0.01f);
			if (Pick < Tall)
			{
				const float H = (bMeadow ? 0.85f : 0.75f) + 0.5f * R6 + 0.25f * Verge;
				Look = bMeadow ? 3.0f : ((NearWater > 0.4f || bLushHere) ? 1.0f : 4.0f);
				Add(TallGrass, X, Y, 0.7f + 0.55f * R5, H, Base * (Verge > 0.4f ? 0.92f : 1.0f), 0.45f + 0.55f * R7, bMeadow ? 1.0f : 0.0f, Seed);
			}
			else if (Pick < Tall + Short)
			{
				Look = (bStreet && Land.NearBuilding(TX, TY)) ? 1.0f : (bLane || bStreet) ? 5.0f : (bPasture ? 2.0f : (bMeadow ? 3.0f : (bLushHere ? 1.0f : 0.0f)));   // rail (the decades): a town street's verge is mown
				Add(ShortGrass, X, Y, (bPasture ? 0.8f : 0.7f) + 0.6f * R5, (bPasture ? 0.9f : 0.7f) + 0.6f * R6, Base, 0.45f + 0.55f * R7, bMeadow ? 1.0f : 0.0f, Seed);
			}
			else if (Pick < Tall + Short + Herb)
			{
				Look = bMeadow ? 3.0f : 1.0f;
				Add(Herbs, X, Y, 0.55f + 0.45f * R5, 0.75f + 0.45f * R6, Base, 0.45f + 0.55f * R7, bMeadow ? 1.0f : 0.0f, Seed);
			}
			else if (Pick < Sum)
			{
				Look = 1.0f;
				Add(Nettles, X, Y, 0.55f + 0.45f * R5, 0.7f + 0.5f * R6, Base * 0.95f, 0.45f + 0.55f * R7, 0.0f, Seed);
			}
		}
	}
}

void AWbGroundCover::Plant(FChunk& Chunk, FGrown& Grown)
{
	GrownSet.Add(int32(&Chunk - Chunks.GetData()));   // perf-cpu
	Chunk.MinZ = Grown.MinZ;
	Chunk.MaxZ = Grown.MaxZ;
	Chunk.Instances = 0;
	for (int32 P = 0; P < PlantCount; ++P)
	{
		if (Chunk.Components[P])
		{
			AllComponents.Remove(Chunk.Components[P]);
			Chunk.Components[P]->ClearInstances();   // perf-cpu: its instances freed now, not at the next garbage collection
			Chunk.Components[P]->DestroyComponent();
			Chunk.Components[P] = nullptr;
		}
		const int32 Count = Grown.Transforms[P].Num();
		if (Count == 0 || !Plants[P].Mesh)
		{
			continue;
		}
		UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(this);
		C->SetMobility(EComponentMobility::Static);
		C->SetStaticMesh(Plants[P].Mesh);
		for (int32 S = 0; S < Plants[P].Materials.Num(); ++S)
		{
			if (Plants[P].Materials[S]) { C->SetMaterial(S, Plants[P].Materials[S]); }
		}
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetGenerateOverlapEvents(false);
		C->SetCanEverAffectNavigation(false);
		C->SetCastShadow(Plants[P].bShadow);
		// Shadows of swaying plants would redraw their shadow pages every frame: they are cast from the rest position.
		C->ShadowCacheInvalidationBehavior = EShadowCacheInvalidationBehavior::Static;
		C->bAffectDynamicIndirectLighting = false;
		C->bAffectDistanceFieldLighting = false;
		C->SetVisibleInRayTracing(false);
		C->bReceivesDecals = false;
		C->SetNumCustomDataFloats(9);
		C->SetupAttachment(GetRootComponent());
		C->AddInstances(Grown.Transforms[P], false, true);
		const TArray<float>& Data = Grown.Data[P];
		for (int32 I = 0; I < Count; ++I)
		{
			C->SetCustomData(I, MakeArrayView(&Data[I * 9], 9), false);
		}
		C->RegisterComponent();
		Chunk.Components[P] = C;
		AllComponents.Add(C);
		Chunk.Instances += Count;
	}
	TotalInstances += Chunk.Instances;
	Chunk.bGrown = true;   // rail (the decades)
}

void AWbGroundCover::Release(FChunk& Chunk)
{
	GrownSet.Remove(int32(&Chunk - Chunks.GetData()));   // perf-cpu
	// rail (the decades): a chunk far out of view lets its plants go (they grow again when the view comes back).
	for (int32 P = 0; P < PlantCount; ++P)
	{
		if (!Chunk.Components[P]) { continue; }
		AllComponents.Remove(Chunk.Components[P]);
		Chunk.Components[P]->ClearInstances();   // perf-cpu: its instances freed now, not at the next garbage collection
		Chunk.Components[P]->DestroyComponent();
		Chunk.Components[P] = nullptr;
	}
	TotalInstances -= Chunk.Instances;
	Chunk.Instances = 0;
	Chunk.bGrown = false;
}

double AWbGroundCover::RebuildArea(double MinX, double MinY, double MaxX, double MaxY)
{
	const double T0 = FPlatformTime::Seconds();
	TArray<int32> Touched;
	for (int32 C = 0; C < Chunks.Num(); ++C)
	{
		// A plant's rules reach as far as the ground fields do (24 m).
		const FChunk& Chunk = Chunks[C];
		if (Chunk.Origin.X - 24.0 < MaxX && Chunk.Origin.X + ChunkSize + 24.0 > MinX && Chunk.Origin.Y - 24.0 < MaxY && Chunk.Origin.Y + ChunkSize + 24.0 > MinY)
		{
			Touched.Add(C);
		}
	}
	TArray<FGrown> Grown;
	Grown.SetNum(Touched.Num());
	ParallelFor(Touched.Num(), [&](int32 I) { Grow(Chunks[Touched[I]], Grown[I]); });
	for (int32 I = 0; I < Touched.Num(); ++I)
	{
		TotalInstances -= Chunks[Touched[I]].Instances;
		Plant(Chunks[Touched[I]], Grown[I]);
	}
	const int32 Count = Touched.Num();
	const double Ms = (FPlatformTime::Seconds() - T0) * 1000.0;
	UE_LOG(LogWb, Display, TEXT("LogWb: ground cover: %d chunks regrown in %.1f ms (%d plants now)"), Count, Ms, TotalInstances);
	return Ms;
}

void AWbGroundCover::QueueArea(double MinX, double MinY, double MaxX, double MaxY)
{
	for (int32 C = 0; C < Chunks.Num(); ++C)
	{
		const FChunk& Chunk = Chunks[C];
		if (Chunk.Origin.X - 24.0 < MaxX && Chunk.Origin.X + ChunkSize + 24.0 > MinX && Chunk.Origin.Y - 24.0 < MaxY && Chunk.Origin.Y + ChunkSize + 24.0 > MinY)
		{
			Queued.AddUnique(C);
		}
	}
}

void AWbGroundCover::EndPlay(const EEndPlayReason::Type Reason)
{
	// perf-cpu: the growing jobs read this actor's chunks and the land: they finish first.
	for (const TSharedPtr<FCoverJob, ESPMode::ThreadSafe>& J : CoverJobs) { while (!J->bDone.load()) { FPlatformProcess::Sleep(0.0f); } }
	CoverJobs.Reset();
	Super::EndPlay(Reason);
}

void AWbGroundCover::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	WB_SCOPE(GroundCover);
	if (Queued.Num() > 0)
	{
		// rail (building): a few of the chunks that wait, grown side by side and planted here.
		// rail (the decades): streaming in as the view moves takes more a frame than a regrowth after building.
		const int32 PerFrame = FMath::RoundToInt32(FWbTune::Get().F(bStream ? TEXT("cover.stream_per_frame") : TEXT("cover.regrow_per_frame"), bStream ? 8.0f : 2.0f)) * (bStream && Queued.Num() > 16 ? 3 : 2) / 2;   // perf-cpu: catching up after a zoom
		// perf-cpu: as many as fit the frame's budget (cover.stream_ms, 3 ms) by what a chunk has cost lately: following a train
		// fast, eight chunks a frame made frames of 90-180 ms.
		// The growing (40-90 ms a chunk) on worker threads, PerFrame of them at a time; here only the planting of the grown
		// ones, as many as fit the budget (at least one).
		while (CoverJobs.Num() < FMath::Max(1, PerFrame) && Queued.Num() > 0)
		{
			const int32 Index = Queued[0];
			Queued.RemoveAt(0, 1, EAllowShrinking::No);
			if (CoverJobs.ContainsByPredicate([Index](const TSharedPtr<FCoverJob, ESPMode::ThreadSafe>& J) { return J->Chunk == Index; })) { continue; }
			TSharedPtr<FCoverJob, ESPMode::ThreadSafe> Job = MakeShared<FCoverJob, ESPMode::ThreadSafe>();
			Job->Chunk = Index;
			CoverJobs.Add(Job);
			if (Terrain) { Terrain->PinGround(); }   // the fields stay as they are while it reads them
			AWbGroundCover* Self = this;
			Async(EAsyncExecution::ThreadPool, [Self, Job]()
			{
				Self->Grow(Self->Chunks[Job->Chunk], Job->Grown);
				if (Self->Terrain) { Self->Terrain->UnpinGround(); }
				Job->bDone.store(true);
			});
		}
	}
	if (CoverJobs.Num() > 0)
	{
		const double Budget = FWbTune::Get().F(TEXT("cover.stream_ms"), 3.0f) * (CoverJobs.Num() + Queued.Num() > 16 && !(Terrain && Terrain->IsCameraMovingFast()) ? 1.5 : 1.0);   // perf-cpu: more while catching up
		const double C0 = FPlatformTime::Seconds();
		int32 Planted = 0;
		for (int32 J = 0; J < CoverJobs.Num();)
		{
			if (!CoverJobs[J]->bDone.load()) { ++J; continue; }
			if (Planted > 0 && (FPlatformTime::Seconds() - C0) * 1000.0 >= Budget) { break; }
			// perf-cpu: and at most a few chunks a frame (each is several new primitives: the render thread's visibility and ray
			// tracing paid 60-140 ms for a dozen at once while panning)
			if (Planted >= FMath::RoundToInt32(FWbTune::Get().F(TEXT("cover.plant_max"), 3.0f))) { break; }
			const TSharedPtr<FCoverJob, ESPMode::ThreadSafe> Job = CoverJobs[J];
			CoverJobs.RemoveAt(J);
			TotalInstances -= Chunks[Job->Chunk].Instances;
			Plant(Chunks[Job->Chunk], Job->Grown);
			++Planted;
		}
		if (Planted > 0) { ChunkMsAvg = FMath::Lerp(ChunkMsAvg, (FPlatformTime::Seconds() - C0) * 1000.0 / Planted, 0.25); }
	}
	if (TuneRevision != FWbTune::Get().Revision)
	{
		// The plants take the same tint as the grass they stand in (ground.grass_tint).
		TuneRevision = FWbTune::Get().Revision;
		const FLinearColor Tint = FWbTune::Get().C(TEXT("ground.grass_tint"), FLinearColor(1.0f, 1.0f, 1.0f));
		for (UMaterialInstanceDynamic* MID : AllMaterials)
		{
			if (!MID) { continue; }
			MID->SetVectorParameterValue(TEXT("GroundTint"), Tint);
			MID->SetScalarParameterValue(TEXT("Brightness"), FWbTune::Get().F(TEXT("cover.brightness"), 1.0f));
			MID->SetScalarParameterValue(TEXT("Occlusion"), FWbTune::Get().F(TEXT("cover.occlusion"), 0.6f));
		}
	}
	const APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	if (!PC || !PC->PlayerCameraManager || Chunks.Num() == 0)
	{
		return;
	}
	int32 ViewX = 1920, ViewY = 1080;
	PC->GetViewportSize(ViewX, ViewY);
	const double Fov = PC->PlayerCameraManager->GetFOVAngle();
	// Metres per pixel, per metre of distance from the camera: what "how large on screen" is measured in.
	const double PxPerM = 2.0 * FMath::Tan(FMath::DegreesToRadians(Fov * 0.5)) / FMath::Max(ViewX, 1);
	// popin (night 5): the plants are grown within cover.stream_max (1,000 m) of the camera, but each sinks into the ground
	// only at its own size on screen (M_GroundCover, up to 3 km away through the long lens): zooming out past 1 km every
	// plant in the picture went at once. Now, as the middle of the picture nears that reach, the size the plants are
	// told (GroundPx) grows, so they sink one by one, each at its own moment, and are all down before the reach ends.
	// cover.fade 0: the old way.
	double Sink = 1.0;
	if (bStream && Terrain && FWbTune::Get().F(TEXT("cover.fade"), 1.0f) > 0.5f)
	{
		const AWbTerrain* Ter = Terrain;
		const FWbViewArea Area = FWbViewArea::Now(GetWorld(), [Ter](double X, double Y) { return Ter->HeightAt(X, Y); });
		if (Area.bValid)
		{
			const double Reach = FWbTune::Get().F(TEXT("cover.stream_max_m"), 1000.0f);
			const double LookD = Area.MPerPx / FMath::Max(PxPerM, 1e-9);   // the camera's distance to the middle of the picture
			float MaxPx = 0.0f;
			for (int32 P = 0; P < PlantCount; ++P) { MaxPx = FMath::Max(MaxPx, Plants[P].MaxPx); }
			// all down at the picture's far edge (a tenth further than its middle through the long lens) by 0.85 of the reach
			const double Need = FMath::Max(1.0, double(MaxPx) / (Reach * 0.85 * 1.1 * FMath::Max(PxPerM, 1e-9)));
			Sink = FMath::Lerp(1.0, Need, FMath::SmoothStep(Reach * FWbTune::Get().F(TEXT("cover.fade_from"), 0.65f), Reach * 0.85, LookD));
		}
	}
	if (SeasonCollection)
	{
		if (UMaterialParameterCollectionInstance* P = GetWorld()->GetParameterCollectionInstance(SeasonCollection))
		{
			P->SetScalarParameterValue(TEXT("GroundPx"), float(PxPerM * Sink));
		}
	}
	const FVector Cam = Wb::ToMap(PC->PlayerCameraManager->GetCameraLocation());
	if (bStream && Terrain)
	{
		// >>> rail (the decades): the cover is grown only where it can be seen: within the distance from the camera at which
		// the tall grass still covers a pixel (its MaxPx at this view's metres per pixel; cover.stream_px overrides), the box
		// of a chunk measured as the drawing below measures it; let go 30 % further. Nothing beyond would ever be drawn.
		const double StreamPx = FWbTune::Get().F(TEXT("cover.stream_px"), Plants[TallGrass].MaxPx);
		const double Range = FMath::Clamp(StreamPx / FMath::Max(PxPerM, 1e-7), double(FWbTune::Get().F(TEXT("cover.stream_min_m"), 150.0f)), double(FWbTune::Get().F(TEXT("cover.stream_max_m"), 1000.0f)));
		const FVector2D Look(Cam.X, Cam.Y);
		TArray<int32> Want;
		// perf-cpu: only the chunks in the square the range reaches (and, below, the grown ones to let go), not the map's all
		const double Reach = Range * 1.3 + ChunkSize;
		const int32 NY = ChunksX > 0 ? Chunks.Num() / ChunksX : 0;
		const int32 I0 = FMath::Clamp(FMath::FloorToInt32((Cam.X - Reach) / ChunkSize), 0, FMath::Max(ChunksX - 1, 0)), I1 = FMath::Clamp(FMath::FloorToInt32((Cam.X + Reach) / ChunkSize), 0, FMath::Max(ChunksX - 1, 0));
		const int32 J0 = FMath::Clamp(FMath::FloorToInt32((Cam.Y - Reach) / ChunkSize), 0, FMath::Max(NY - 1, 0)), J1 = FMath::Clamp(FMath::FloorToInt32((Cam.Y + Reach) / ChunkSize), 0, FMath::Max(NY - 1, 0));
		TArray<int32> Around;
		for (int32 J = J0; J <= J1 && ChunksX > 0; ++J) { for (int32 I = I0; I <= I1; ++I) { Around.Add(J * ChunksX + I); } }
		for (const int32 G : GrownSet) { if ((G % FMath::Max(ChunksX, 1)) < I0 || (G % FMath::Max(ChunksX, 1)) > I1 || G / FMath::Max(ChunksX, 1) < J0 || G / FMath::Max(ChunksX, 1) > J1) { Around.Add(G); } }
		int32 CoverReleased = 0;
		const double Now = FPlatformTime::Seconds();
		const double KeepS = FWbTune::Get().F(TEXT("cover.keep_s"), 6.0f);
		TSet<int32> QueuedSet;
		for (const TSharedPtr<FCoverJob, ESPMode::ThreadSafe>& J : CoverJobs) { QueuedSet.Add(J->Chunk); }   // perf-cpu: those being grown
		for (const int32 C : Around)
		{
			FChunk& Chunk = Chunks[C];
			const double DX = FMath::Max3(Chunk.Origin.X - Cam.X, Cam.X - (Chunk.Origin.X + ChunkSize), 0.0);
			const double DY = FMath::Max3(Chunk.Origin.Y - Cam.Y, Cam.Y - (Chunk.Origin.Y + ChunkSize), 0.0);
			const double DZ = FMath::Max3(Chunk.MinZ - Cam.Z, Cam.Z - Chunk.MaxZ, 0.0);
			const double D = FMath::Sqrt(DX * DX + DY * DY + DZ * DZ);
			// big maps and memory: only where the ground's window knows the margins and hedges (the rest grows when it moves there).
			const FWbGround& G = Terrain->GetGround();
			const double In = FWbGround::FadeM;
			const bool bKnown = !G.bWindowed || (Chunk.Origin.X > G.Min + In && Chunk.Origin.Y > G.MinYM + In
				&& Chunk.Origin.X + ChunkSize < G.Min + G.Size() - In && Chunk.Origin.Y + ChunkSize < G.MinYM + G.Size() - In);
			if (!Chunk.bGrown && D < Range && bKnown && !QueuedSet.Contains(C)) { Want.Add(C); }
			else if (Chunk.bGrown && D > Range * 1.3)
			{
				// perf-cpu: kept cover.keep_s before it goes (zooming out and in again), then a few dozen a frame
				if (Chunk.FarSince < 0.0) { Chunk.FarSince = Now; }
				else if (Now - Chunk.FarSince > KeepS && CoverReleased < 32) { Release(Chunk); Chunk.FarSince = -1.0; ++CoverReleased; }
			}
			else { Chunk.FarSince = -1.0; }
		}
		if (!bStreamStarted && Want.Num() > 0)
		{
			// The first frame: everything in view at once, so no recording opens on bare ground.
			bStreamStarted = true;
			TArray<FGrown> Grown;
			Grown.SetNum(Want.Num());
			ParallelFor(Want.Num(), [&](int32 I) { Grow(Chunks[Want[I]], Grown[I]); });
			for (int32 I = 0; I < Want.Num(); ++I) { Plant(Chunks[Want[I]], Grown[I]); }
			UE_LOG(LogWb, Display, TEXT("LogWb: ground cover: %d chunks grown round the first view (%.0f m), %d plants"), Want.Num(), Range, TotalInstances);
		}
		else
		{
			// The nearest first. perf-cpu: the queue is what is wanted now, nearest first (it was appended to: after a zoom the chunks
			// asked for a moment ago, now out of sight, were grown before the ones in front of the camera); regrowths after
			// building (grown chunks queued by QueueArea) stay behind them.
			Want.Sort([&](int32 A, int32 B) { return FVector2D::DistSquared(Chunks[A].Origin, Look) < FVector2D::DistSquared(Chunks[B].Origin, Look); });
			for (const int32 Q : Queued) { if (Chunks[Q].bGrown) { Want.AddUnique(Q); } }
			Queued = MoveTemp(Want);
		}
	}
	// <<< rail
	for (const int32 G : GrownSet)   // perf-cpu: the grown chunks only (an ungrown one has nothing to show or hide)
	{
		FChunk& Chunk = Chunks[G];
		const double DX = FMath::Max3(Chunk.Origin.X - Cam.X, Cam.X - (Chunk.Origin.X + ChunkSize), 0.0);
		const double DY = FMath::Max3(Chunk.Origin.Y - Cam.Y, Cam.Y - (Chunk.Origin.Y + ChunkSize), 0.0);
		const double DZ = FMath::Max3(Chunk.MinZ - Cam.Z, Cam.Z - Chunk.MaxZ, 0.0);
		const double Px = FMath::Sqrt(DX * DX + DY * DY + DZ * DZ) * PxPerM * Sink;
		for (int32 P = 0; P < PlantCount; ++P)
		{
			if (UInstancedStaticMeshComponent* C = Chunk.Components[P])
			{
				const bool bShow = Px < Plants[P].MaxPx;
				if (C->IsVisible() != bShow) { C->SetVisibility(bShow); }
			}
		}
	}
}
