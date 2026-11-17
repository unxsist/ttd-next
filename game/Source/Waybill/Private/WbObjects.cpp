#include "WbObjects.h"
#include "WbLoadSteps.h"
#include "WbProfile.h"
#include "WbAssets.h"
#include "WbCommon.h"
#include "WbLife.h"
#include "WbSky.h"
#include "WbTerrain.h"
#include "WbTune.h"
#include "WbWeather.h"
#include "WbRailSite.h"   // rail (site fit): the water line of what stands in water

#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"

namespace
{
	float Rand01(uint32 Seed, uint32 Salt)
	{
		uint32 H = Seed * 0x9E3779B9u + Salt * 0x85EBCA6Bu + 0x165667B1u;
		H ^= H >> 15; H *= 0x2C1B3C6Du; H ^= H >> 12; H *= 0x297A2D39u; H ^= H >> 15;
		return float(H & 0xFFFFFF) / float(0x1000000);
	}
}

AWbObjects::AWbObjects()
{
	PrimaryActorTick.bCanEverTick = true;
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Static);
	SetRootComponent(Root);
}

AWbObjects* AWbObjects::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (World)
	{
		for (TActorIterator<AWbObjects> It(World); It; ++It)
		{
			return *It;
		}
	}
	return nullptr;
}

TArray<FWbPlacement> AWbObjects::FromMap(const FWbMapData& Map)
{
	TArray<FWbPlacement> Out;
	Out.Reserve(Map.Objects.Num());
	for (const FWbMapObject& O : Map.Objects)
	{
		Out.Add(FromMapObject(O));
	}
	return Out;
}

FName AWbObjects::StandInBuilding(FName Id, uint8 W, uint8 H)
{
	// rail (the decades): an imported building of the same footprint (either way round), the nearest in years; else the
	// nearest footprint. Only buildings people live and work in stand in (no station, industry, bridge or church).
	static TMap<FName, FName> Cache;
	if (const FName* Known = Cache.Find(Id)) { return *Known; }
	if (W == 0) { return NAME_None; }
	const auto YearOf = [](const FString& S)
	{
		for (int32 i = 0; i + 4 < S.Len(); ++i) { if (S[i] == TEXT('_') && FChar::IsDigit(S[i + 1]) && FChar::IsDigit(S[i + 4])) { return FCString::Atoi(*S.Mid(i + 1, 4)); } }
		return 1890;
	};
	const FString Name = Id.ToString();
	const int32 Year = YearOf(Name);
	static const TCHAR* Kinds[] = { TEXT("house_"), TEXT("flats_"), TEXT("tower_"), TEXT("block_"), TEXT("shop_"), TEXT("office_") };
	FName Best;
	int64 BestScore = MAX_int64;
	for (const TPair<FName, FWbAssetInfo>& Pair : FWbAssets::Get().All())
	{
		const FWbAssetInfo& I = Pair.Value;
		const FString Other = Pair.Key.ToString();
		bool bKind = false;
		for (const TCHAR* K : Kinds) { bKind |= Other.StartsWith(K); }
		if (!bKind || I.FootprintTiles.X <= 0 || Pair.Key == Id) { continue; }
		const bool bSame = (I.FootprintTiles.X == W && I.FootprintTiles.Y == H) || (I.FootprintTiles.X == H && I.FootprintTiles.Y == W);
		// world (quality pass): never a building of a later era: a town hall of 1880 without its art stood in as an office
		// tower of the 1960s in a town of 1905. A newer one stands in only when no building of its time or before is imported.
		const int32 OtherYear = YearOf(Other);
		const int64 Later = OtherYear > Year + 15 ? 100000000 + int64(OtherYear - Year) * 1000 : 0;
		const int64 Score = Later + (bSame ? 0 : 100000 + int64(FMath::Abs(I.FootprintTiles.X * I.FootprintTiles.Y - int32(W) * int32(H))) * 1000)
			+ FMath::Abs(OtherYear - Year) * 4 + (Other.StartsWith(Name.Left(Name.Find(TEXT("_")) + 1)) ? 0 : 50);
		if (Score < BestScore || (Score == BestScore && Other < Best.ToString())) { BestScore = Score; Best = Pair.Key; }
	}
	Cache.Add(Id, Best);
	return Best;
}

FWbPlacement AWbObjects::FromMapObject(const FWbMapObject& O)
{
	FWbPlacement P;
	P.Asset = O.Asset;
	// rail (the decades): the registry (content/objects.wbreg) still names an 1890s house as the stand-in of every era
	// building; the type's own art is drawn as soon as it is imported.
	if (!O.TypeId.IsNone() && O.TypeId != O.Asset && FWbAssets::Get().Resolve(O.TypeId)) { P.Asset = O.TypeId; }
	// (The towers' sisters, tower_1965_point_a and _b, are the registry's own types since a4a0f0a: the core mixes them.)
	P.Pos = FVector(O.Pos.X, O.Pos.Y, -1e9);
	P.Bearing = O.Bearing;
	P.Scale = O.Scale;
	P.Seed = O.Seed;
	P.FootW = O.FootW;
	P.FootH = O.FootH;
	P.bOnWater = O.bOnWater;
	P.SimId = O.SimId;   // rail (chunks)
	// popin (night 5): a low prop whose ground slab is sunk into the land with
	// its top flush with it (an allotment's dug earth, a bay's paint) fought the ground for the same pixels: lifted 3 cm
	// (objects.flush_lift), clear of the ground's own levels of detail. Its sunk sides still meet the land.
	if (const FWbAssetInfo* Info = FWbAssets::Get().Resolve(P.Asset))
	{
		if (Info->Category != TEXT("building") && Info->BoundsM.IsValid && Info->BoundsM.Min.Z < -0.02 && Info->BoundsM.Max.Z < 6.0 && !O.bOnWater)
		{
			P.Lift = FWbTune::Get().F(TEXT("objects.flush_lift"), 0.03f);
		}
	}
	return P;
}

void AWbObjects::AddBackdropTrees(const FWbMapData& Map, TArray<FWbPlacement>& InOut)
{
	if (Map.BackCell <= 0)
	{
		return;
	}
	const FWbTune& T = FWbTune::Get();
	const double Reach = T.F(TEXT("backdrop.tree_reach_m"), 1400.0f);       // beyond this the haze has them
	const int32 PerForestCell = FMath::RoundToInt32(T.F(TEXT("backdrop.trees_per_cell"), 7.0f) * FMath::Square(Map.BackCell / 64.0));
	static const TCHAR* Conifers[] = { TEXT("tree_spruce_a"), TEXT("tree_spruce_b"), TEXT("tree_spruce_c"), TEXT("tree_pine_a") };
	static const TCHAR* Broadleaf[] = { TEXT("tree_oak_a"), TEXT("tree_oak_b"), TEXT("tree_oak_c"), TEXT("tree_beech_a"), TEXT("tree_birch_a"), TEXT("tree_lime_a") };
	const double SX = Map.SizeX(), SY = Map.SizeY();
	int32 Added = 0;
	for (int32 J = 0; J < Map.BackH; ++J)
	{
		for (int32 I = 0; I < Map.BackW; ++I)
		{
			const double CX = Map.BackX + I * double(Map.BackCell), CY = Map.BackY + J * double(Map.BackCell);
			const double Out = FMath::Max(FMath::Max(-CX, CX - SX), FMath::Max(-CY, CY - SY));
			if (Out < Map.BackCell * 0.5 || Out > Reach)
			{
				continue;       // inside the map every tree is an object of the simulation
			}
			const uint8 Cover = Map.BackCover[J * Map.BackW + I];
			const uint32 Seed = uint32(I * 7919 + J * 104729 + 17);
			const bool bForest = Cover == uint8(EWbGround::ForestFloor);
			const bool bOpen = Cover == uint8(EWbGround::Grass) || Cover == uint8(EWbGround::Meadow) || Cover == uint8(EWbGround::Pasture);
			const int32 Count = bForest ? PerForestCell : (bOpen && Rand01(Seed, 5) < 0.45f ? 1 + int32(Rand01(Seed, 6) * 2.5f) : 0);
			for (int32 K = 0; K < Count; ++K)
			{
				FWbPlacement P;
				const float R = Rand01(Seed, 100 + K);
				P.Asset = bForest ? FName(R < 0.82f ? Conifers[int32(Rand01(Seed, 200 + K) * 3.999f)] : Broadleaf[int32(Rand01(Seed, 300 + K) * 5.999f)])
				                  : FName(Broadleaf[int32(Rand01(Seed, 300 + K) * 5.999f)]);
				P.Pos = FVector(CX + (Rand01(Seed, 400 + K) - 0.5) * Map.BackCell, CY + (Rand01(Seed, 500 + K) - 0.5) * Map.BackCell, -1e9);
				if (P.Pos.X > -6.0 && P.Pos.X < SX + 6.0 && P.Pos.Y > -6.0 && P.Pos.Y < SY + 6.0)
				{
					continue;
				}
				P.Bearing = Rand01(Seed, 600 + K) * 360.0f;
				P.Scale = 0.85f + 0.45f * Rand01(Seed, 700 + K);
				P.Seed = Seed * 31u + uint32(K);
				InOut.Add(P);
				++Added;
			}
		}
	}
	UE_LOG(LogWb, Display, TEXT("LogWb: backdrop: %d trees beyond the map edge"), Added);
}

void AWbObjects::Build(const TArray<FWbPlacement>& Placements, const AWbTerrain* Terrain)
{
	const double T0 = FPlatformTime::Seconds();
	FWbAssets& Assets = FWbAssets::Get();
	const bool bMarkers = FParse::Param(FCommandLine::Get(), TEXT("markers"));

	struct FBatch
	{
		TArray<FTransform> Transforms;
		TArray<uint32> Seeds;
		TArray<FWbWeatherInstance> Weather;
		TArray<FName> Owners;        // rail (building): whose instance each is, for HideWhere
		TArray<uint32> Ids;          // rail (chunks): and the simulation's id of its owner, for ApplyChanges
		TArray<float> Bearings;
		TArray<float> Grounds;       // rail (building): the ground it was set on (-1e9: a height of its own, or afloat), for Reseat
		bool bSeasonal = false, bEvergreen = false, bBlossom = false;
	};
	TMap<UStaticMesh*, FBatch> Batches;
	TMap<FName, int32> Missing;
	UStaticMesh* Cube = bMarkers ? LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")) : nullptr;
	UStaticMesh* Cone = bMarkers ? LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cone.Cone")) : nullptr;
	UMaterialInterface* MarkerMaterial = bMarkers ? LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Generated/Materials/M_Marker.M_Marker")) : nullptr;
	int32 Placed = 0;
	int32 Footings = 0;   // rail (the decades): buildings on a foundation
	TMap<FName, int32> StoodIn;   // rail (the decades): building types without art, drawn as another of their footprint
	TArray<FWbPlacement> AnchorPlants;   // rail (the decades): the plants on buildings' anchors, placed after them
	const bool bAnchorPlants = FWbTune::Get().F(TEXT("objects.anchor_plants"), 1.0f) > 0.5f;
	// The people, animals and birds that can move are drawn by the life system, not as placed meshes.
	AWbLife* Life = AWbLife::Get(this);
	int32 Alive = 0;

	// rail (the decades): the fields' hedges, walls and fences stop where a block of flats, a tower or an office stands: none
	// on its plot or the tile round it (the town's lawns there; until the core says what each yard is).
	TSet<FIntPoint> BigPlots;
	for (const FWbPlacement& B : Placements)
	{
		if (B.FootW == 0 || int32(B.FootW) * int32(B.FootH) < 4) { continue; }
		const FString Id = B.Asset.ToString();
		if (!(Id.StartsWith(TEXT("flats_")) || Id.StartsWith(TEXT("tower_")) || Id.StartsWith(TEXT("block_")) || Id.StartsWith(TEXT("office_")))) { continue; }
		const bool bTurned = FMath::Abs(FMath::Fmod(double(B.Bearing) + 360.0, 180.0) - 90.0) < 45.0;
		const int32 W = bTurned ? B.FootH : B.FootW, H = bTurned ? B.FootW : B.FootH;
		const int32 TX0 = FMath::FloorToInt32(B.Pos.X / 8.0 - W * 0.5 + 0.5) - 1, TY0 = FMath::FloorToInt32(B.Pos.Y / 8.0 - H * 0.5 + 0.5) - 1;
		for (int32 Y = TY0; Y < TY0 + H + 2; ++Y) { for (int32 X = TX0; X < TX0 + W + 2; ++X) { BigPlots.Add(FIntPoint(X, Y)); } }
	}
	int32 HedgesOff = 0;
	int32 Pumped = 0;
	for (const FWbPlacement& Given : Placements)
	{
		if ((++Pumped & 2047) == 0) { WbLoad::Pump(); }   // perf-cpu: the window keeps answering while a big map's objects are placed
		if (BigPlots.Num() > 0 && Given.FootW == 0)
		{
			const FString Id = Given.Asset.ToString();
			if ((Id.StartsWith(TEXT("hedge_")) || Id.StartsWith(TEXT("prop_village_wall")) || Id.StartsWith(TEXT("prop_rail_fence")))
				&& BigPlots.Contains(FIntPoint(FMath::FloorToInt32(Given.Pos.X / 8.0), FMath::FloorToInt32(Given.Pos.Y / 8.0))))
			{
				++HedgesOff;
				continue;
			}
		}
		// rail (the decades): a building whose art is not imported never leaves a hole: an imported building of its
		// footprint stands in (the nearest in years), logged once.
		FWbPlacement P = Given;
		if (P.FootW > 0 && !Assets.Resolve(P.Asset))
		{
			const FName Sub = StandInBuilding(P.Asset, P.FootW, P.FootH);
			if (!Sub.IsNone()) { StoodIn.FindOrAdd(P.Asset)++; P.Asset = Sub; }
		}
		double Ground = P.Pos.Z > -1e8 ? P.Pos.Z : (Terrain ? Terrain->HeightAt(P.Pos.X, P.Pos.Y) : 0.0);
		if (!P.bOnWater && P.FootW == 0 && Terrain && P.Pos.Z < -1e8)
		{
			// Nothing free-standing grows out of open water (backdrop trees near the river).
			float SD = 0.0f, WZ = 0.0f;
			if (Terrain->GetLand().Shore(P.Pos.X, P.Pos.Y, SD, WZ) && SD < -1.5f && !Terrain->GetLand().GetMap().HasTile(FMath::FloorToInt32(P.Pos.X / 8.0), FMath::FloorToInt32(P.Pos.Y / 8.0)))
			{
				continue;
			}
		}
		if (P.bOnWater && Terrain)
		{
			// Boats, ducks and lily pads ride on the water, wherever the bed is.
			float SD = 0.0f, WZ = 0.0f;
			if (Terrain->GetLand().Shore(P.Pos.X, P.Pos.Y, SD, WZ)) { Ground = FMath::Max(Ground, double(WZ)); }
		}
		const float OnGround = P.Pos.Z > -1e8 || P.bOnWater ? -1e9f : float(Ground);   // rail (building): what follows the land
		Ground += P.Lift;
		if (Life && Life->Claim(P, Ground)) { ++Alive; continue; }
		// >>> rail (the decades): a building on land out of level (up to 2 m, docs/core/api.md 17.4) stands at the height
		// of its highest corner, on a foundation (FoundationFor below). Only once the foundation kit is imported.
		const FWbAssetInfo* Footing = nullptr;
		FName FootingWall, FootingSteps;
		if (P.FootW > 0 && Terrain && P.Pos.Z < -1e8 && !P.bOnWater)
		{
			const FWbAssetInfo* BuildingInfo = Assets.Resolve(P.Asset);
			const FString Id = P.Asset.ToString();
			const bool bStone = Id.Contains(TEXT("cottage")) || Id.Contains(TEXT("farm")) || Id.Contains(TEXT("barn")) || Id.Contains(TEXT("chapel")) || Id.Contains(TEXT("church")) || Id.Contains(TEXT("smithy"));
			int32 BuiltIn = 0;
			for (int32 i = 0; i + 4 < Id.Len(); ++i) { if (Id[i] == TEXT('_') && FChar::IsDigit(Id[i + 1]) && FChar::IsDigit(Id[i + 4])) { BuiltIn = FCString::Atoi(*Id.Mid(i + 1, 4)); break; } }
			const TCHAR* Material = BuiltIn >= 1950 ? TEXT("concrete") : bStone ? TEXT("stone") : TEXT("brick");
			FootingWall = FName(*FString::Printf(TEXT("prop_foundation_%s_a"), Material));
			FootingSteps = FName(*FString::Printf(TEXT("prop_foundation_steps_%s_a"), Material));
			if (BuildingInfo && Assets.Find(FootingWall) && BuildingInfo->BoundsM.IsValid)
			{
				const FTransform Turn(FRotator(0.0, FWbAssets::YawForBearing(P.Bearing), 0.0), Wb::ToUE(P.Pos.X, P.Pos.Y, 0.0), FVector(P.Scale));
				const FBox& Bx = BuildingInfo->BoundsM;
				double High = -1e9, Low = 1e9;
				for (int32 k = 0; k < 4; ++k)
				{
					const FVector Local((k & 1) ? Bx.Max.X : Bx.Min.X, (k & 2) ? Bx.Max.Y : Bx.Min.Y, 0.0);
					const FVector Map = Wb::ToMap(Turn.TransformPosition(FWbAssets::AssetToUE(Local)));
					const double H = Terrain->HeightAt(Map.X, Map.Y);
					High = FMath::Max(High, H);
					Low = FMath::Min(Low, H);
				}
				if (High - Low > 0.15)
				{
					Footing = BuildingInfo;
					Ground = High + 0.02 + P.Lift;
				}
			}
		}
		// <<< rail
		const FVector Location = Wb::ToUE(P.Pos.X, P.Pos.Y, Ground);
		const FRotator Rotation(0.0, FWbAssets::YawForBearing(P.Bearing), 0.0);
		const FTransform Transform(Rotation, Location, FVector(P.Scale));

		const FWbAssetInfo* Info = Assets.Resolve(P.Asset);
		UStaticMesh* Mesh = Info ? Assets.LoadMesh(Info->Id) : nullptr;
		if (!Mesh)
		{
			Missing.FindOrAdd(P.Asset)++;
			if (bMarkers && Cube && Cone)
			{
				// A plain stand-in of about the right size: a box on the footprint, or a cone for a tree.
				const bool bBuilding = P.FootW > 0;
				const FVector Size = bBuilding ? FVector(P.FootW * 8.0 - 1.5, P.FootH * 8.0 - 1.5, 6.5) : FVector(5.0, 5.0, 9.0) * P.Scale;
				FTransform T(Rotation, Location + FVector(0, 0, Size.Z * 50.0), Size);
				FBatch& B = Batches.FindOrAdd(bBuilding ? Cube : Cone);
				B.Transforms.Add(T);
				B.Seeds.Add(P.Seed);
				B.Weather.AddDefaulted();
			}
			continue;
		}
		++Placed;
		// How this one has weathered: from where it stands, so it is the same in every run. Damper by the water.
		float NearWater = 0.0f;
		if (Terrain && Info->FootprintTiles.X > 0)
		{
			float SD = 0.0f, WZ = 0.0f;
			if (Terrain->GetLand().Shore(P.Pos.X, P.Pos.Y, SD, WZ)) { NearWater = FMath::Clamp(1.0f - SD / 40.0f, 0.0f, 1.0f); }
		}
		FWbWeatherInstance Weather = Info->Category == TEXT("rolling") ? WbWeather::ForVehicle(*Info, P.Seed) : WbWeather::ForPlaced(*Info, P.Pos, NearWater);
		if (P.Age >= 0.0f) { Weather.Age = P.Age; }
		if (P.Soot >= 0.0f) { Weather.Soot = P.Soot; }
		// rail (site fit): whatever stands in water is told where the water is: the wet band and the green of its weathering (WbRailSite.h)
		const bool bInWater = WbSite::WaterLine(*Info, FVector2D(P.Pos.X, P.Pos.Y), Ground, Terrain, Weather);
		FBatch& Main = Batches.FindOrAdd(Mesh);
		Main.Transforms.Add(Transform);
		Main.Owners.Add(P.Asset); Main.Bearings.Add(P.Bearing); Main.Grounds.Add(OnGround); Main.Ids.Add(P.SimId);   // rail (building, chunks)
		Main.Seeds.Add(P.Seed);
		Main.Weather.Add(Weather);
		// >>> rail (the decades): the foundation. Wall segments hang from the floor (their top is the floor, the ground
		// hides the rest) along every side where the land falls away, a metre apart; steps down from the door.
		if (Footing)
		{
			const FBox& Bx = Footing->BoundsM;
			UStaticMesh* WallMesh = Assets.LoadMesh(FootingWall);
			UStaticMesh* StepMesh = Assets.Find(FootingSteps) ? Assets.LoadMesh(FootingSteps) : nullptr;
			const auto Lay = [&](UStaticMesh* PieceMesh, FName PieceId, const FVector& Local, double TurnDeg, double ScaleX)
			{
				// TurnDeg: anticlockwise in the asset's (Blender's) frame, which is clockwise in Unreal's.
				const FTransform Piece = FTransform(FQuat(FVector::UpVector, FMath::DegreesToRadians(-TurnDeg)), FWbAssets::AssetToUE(Local), FVector(ScaleX, 1.0, 1.0)) * Transform;
				FBatch& B = Batches.FindOrAdd(PieceMesh);
				B.Transforms.Add(Piece);
				B.Owners.Add(P.Asset); B.Bearings.Add(P.Bearing); B.Grounds.Add(-1e9f); B.Ids.Add(P.SimId);
				B.Seeds.Add(P.Seed);
				const FWbAssetInfo* PieceInfo = Assets.Find(PieceId);
				B.Weather.Add(PieceInfo ? WbWeather::ForPlaced(*PieceInfo, P.Pos) : Weather);
			};
			struct FSide { FVector A, B; double Turn; };
			const FSide Sides[4] = {
				{ FVector(Bx.Min.X, Bx.Min.Y, 0), FVector(Bx.Max.X, Bx.Min.Y, 0), 0.0 },     // the front, facing -Y
				{ FVector(Bx.Max.X, Bx.Max.Y, 0), FVector(Bx.Min.X, Bx.Max.Y, 0), 180.0 },   // the back
				{ FVector(Bx.Max.X, Bx.Min.Y, 0), FVector(Bx.Max.X, Bx.Max.Y, 0), 90.0 },    // the right, facing +X
				{ FVector(Bx.Min.X, Bx.Max.Y, 0), FVector(Bx.Min.X, Bx.Min.Y, 0), -90.0 } }; // the left, facing -X
			int32 Laid = 0;
			for (const FSide& S : Sides)
			{
				const double Len = FVector::Dist(S.A, S.B);
				const int32 N = FMath::Max(1, FMath::RoundToInt32(Len));
				for (int32 i = 0; i < N && WallMesh; ++i)
				{
					const FVector Local = FMath::Lerp(S.A, S.B, (i + 0.5) / N);
					const FVector Map = Wb::ToMap(Transform.TransformPosition(FWbAssets::AssetToUE(Local)));
					if (Terrain->HeightAt(Map.X, Map.Y) > Ground - 0.05) { continue; }   // buried here: the land is up to the floor
					Lay(WallMesh, FootingWall, Local, S.Turn, Len / N);
					++Laid;
				}
			}
			// Steps down from the door (or the front's middle) where the street lies more than a step or two below.
			FVector Door(0.5 * (Bx.Min.X + Bx.Max.X), Bx.Min.Y, 0.0);
			if (const FVector* Anchor = Footing->Anchors.Find(FName(TEXT("door")))) { Door = FVector(Anchor->X, Bx.Min.Y, 0.0); }
			const FVector DoorMap = Wb::ToMap(Transform.TransformPosition(FWbAssets::AssetToUE(Door + FVector(0, -1.0, 0))));
			if (StepMesh && Ground - Terrain->HeightAt(DoorMap.X, DoorMap.Y) > 0.3) { Lay(StepMesh, FootingSteps, Door, 0.0, 1.0); ++Laid; }
			if (Laid > 0) { ++Footings; }
		}
		// <<< rail

		// Parts, and the parts of parts (a bogie carries its wheelsets).
		TFunction<void(const TArray<TSharedPtr<FJsonValue>>*, const FTransform&)> NestedParts;
		auto AddPart = [&](FName PartId, const FString& Kind, const FVector& At, const FVector& Axis, const TSharedPtr<FJsonObject>& Json, const FTransform& Parent)
		{
			const FTransform PartTransform = FTransform(FWbAssets::AssetToUE(At)) * Parent;
			UStaticMesh* PartMesh = Assets.LoadMesh(PartId);
			if (PartMesh)
			{
				const bool bFoliage = Kind == TEXT("foliage") || Kind == TEXT("blossom");
				if (bFoliage)
				{
					FBatch& B = Batches.FindOrAdd(PartMesh);
					B.Transforms.Add(PartTransform);
					B.Owners.Add(P.Asset); B.Bearings.Add(P.Bearing); B.Grounds.Add(OnGround); B.Ids.Add(P.SimId);   // rail (building, chunks)
					B.Seeds.Add(P.Seed);       // the same seed as the wood: one tree, one autumn colour
					B.Weather.AddDefaulted();
					B.bSeasonal = true;
					B.bEvergreen = Info->bEvergreen;
					B.bBlossom = PartId.ToString().Contains(TEXT("blossom"));
				}
				else
				{
					// Something that moves: its own component at the pivot. An instanced one with a single
					// instance, so it carries the same per-instance numbers as its owner (a wheel is as dirty
					// as its wagon).
					UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(this);
					C->SetMobility(EComponentMobility::Movable);
					C->SetStaticMesh(PartMesh);
					C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
					C->SetNumCustomDataFloats(WbWeather::NumFloats);
					C->SetupAttachment(GetRootComponent());
					C->SetWorldTransform(PartTransform);
					C->RegisterComponent();
					const int32 Index = C->AddInstance(FTransform::Identity);
					float Data[WbWeather::NumFloats];
					WbWeather::Fill(Data, Rand01(P.Seed, 1), 0.93f + 0.14f * Rand01(P.Seed, 2), Weather);
					C->SetCustomData(Index, MakeArrayView(Data, WbWeather::NumFloats), true);
					PartComponents.Add(C);
					FMovingPart M;
					M.Component = C;
					M.Kind = Kind;
					M.AxisUE = FWbAssets::AssetToUE(Axis).GetSafeNormal();
					M.BaseRotation = PartTransform.Rotator();
					M.Json = Json;
					M.Owner = Info->Id;
					M.Phase = Rand01(P.Seed, 77) * 360.0;
					M.Parent = Parent;
					M.PivotUE = FWbAssets::AssetToUE(At);
					M.PosM = FVector(P.Pos.X, P.Pos.Y, Ground);
					M.FrontM = FVector(FMath::Sin(FMath::DegreesToRadians(P.Bearing)), FMath::Cos(FMath::DegreesToRadians(P.Bearing)), 0.0);
					M.SimId = P.SimId;   // rail (chunks)
					double Number = 0.0;
					if (Json.IsValid() && Json->TryGetNumberField(TEXT("rest_deg"), Number))
					{
						M.bPosed = true;
						M.RestDeg = M.Angle = M.Target = Number;
						if (Json->TryGetNumberField(TEXT("clear_deg"), Number)) { M.bSignal = true; M.ClearDeg = Number; }
					}
					else if (PartId.ToString().Contains(TEXT("weathercock")))
					{
						M.bPosed = M.bVane = true;   // points into the wind and wanders a little; it does not spin
					}
					else if (Json.IsValid() && Json->TryGetNumberField(TEXT("spin"), Number))
					{
						// rail (industries): a sheave on a headframe: it turns with the winding (Tick), never on its own.
						M.bPosed = M.bWinding = true;
						M.Spin = Number >= 0.0 ? 1.0 : -1.0;
						if (Json->TryGetNumberField(TEXT("radius"), Number) && Number > 0.2) { M.WindRadius = Number; }
					}
					MovingParts.Add(M);
				}
			}
			const TArray<TSharedPtr<FJsonValue>>* Nested = nullptr;
			if (Json.IsValid() && Json->TryGetArrayField(TEXT("parts"), Nested)) { NestedParts(Nested, PartTransform); }
		};
		NestedParts = [&](const TArray<TSharedPtr<FJsonValue>>* List, const FTransform& Parent)
		{
			for (const TSharedPtr<FJsonValue>& V : *List)
			{
				const TSharedPtr<FJsonObject> J = V->AsObject();
				if (!J.IsValid()) { continue; }
				FString Kind;
				J->TryGetStringField(TEXT("kind"), Kind);
				FVector At = FVector::ZeroVector;
				const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
				if (J->TryGetArrayField(TEXT("at"), A) && A->Num() >= 3) { At = FVector((*A)[0]->AsNumber(), (*A)[1]->AsNumber(), (*A)[2]->AsNumber()); }
				AddPart(FName(*J->GetStringField(TEXT("mesh"))), Kind, At, FVector(0, 0, 1), J, Parent);
			}
		};
		for (const FWbAssetPart& Part : Info->Parts)
		{
			AddPart(Part.Mesh, Part.Kind, Part.At, Part.Axis, Part.Json, Transform);
		}
		// >>> rail (site fit): parts an asset has on land only (a stone's grass collar, "land_only_parts"): never in
		// water. Grass, so drawn like foliage, but it does not go with the leaves in autumn.
		const TArray<TSharedPtr<FJsonValue>>* LandOnly = nullptr;
		if (!bInWater && Info->Sidecar.IsValid() && Info->Sidecar->TryGetArrayField(TEXT("land_only_parts"), LandOnly))
		{
			for (const TSharedPtr<FJsonValue>& V : *LandOnly)
			{
				const TSharedPtr<FJsonObject> J = V->AsObject();
				UStaticMesh* PartMesh = J.IsValid() ? Assets.LoadMesh(FName(*J->GetStringField(TEXT("mesh")))) : nullptr;
				if (!PartMesh) { continue; }
				FVector At = FVector::ZeroVector;
				const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
				if (J->TryGetArrayField(TEXT("at"), A) && A->Num() >= 3) { At = FVector((*A)[0]->AsNumber(), (*A)[1]->AsNumber(), (*A)[2]->AsNumber()); }
				FBatch& B = Batches.FindOrAdd(PartMesh);
				B.Transforms.Add(FTransform(FWbAssets::AssetToUE(At)) * Transform);
				B.Owners.Add(P.Asset); B.Bearings.Add(P.Bearing); B.Grounds.Add(OnGround); B.Ids.Add(P.SimId);   // rail (building, chunks)
				B.Seeds.Add(P.Seed);
				B.Weather.AddDefaulted();
				B.bSeasonal = true;
				B.bEvergreen = true;
			}
		}
		// <<< rail
		// >>> rail (the decades): plants on a building's anchors (sidecar shrub_NN and tree_NN: terraces, planters, a
		// court's trees): a flora bush at planter size or a small tree, chosen and turned by the building's seed and the
		// anchor's name, drawn with the season like any tree. They go with the building (its SimId).
		if (Info->FootprintTiles.X > 0 && Info->Anchors.Num() > 0 && bAnchorPlants)
		{
			static const TCHAR* Bushes[] = { TEXT("bush_a"), TEXT("bush_b"), TEXT("bush_c") };
			static const TCHAR* Trees[] = { TEXT("tree_apple_a"), TEXT("tree_apple_b"), TEXT("tree_birch_a"), TEXT("tree_birch_b") };
			for (const TPair<FName, FVector>& Anchor : Info->Anchors)
			{
				const FString Name = Anchor.Key.ToString();
				const bool bShrub = Name.StartsWith(TEXT("shrub_")), bTree = Name.StartsWith(TEXT("tree_"));
				if (!bShrub && !bTree) { continue; }
				const uint32 Seed = HashCombineFast(P.Seed, GetTypeHash(Anchor.Key));
				FWbPlacement Plant;
				if (bShrub)
				{
					Plant.Asset = FName(Bushes[FMath::Min(int32(Rand01(Seed, 1) * 3.0f), 2)]);
					Plant.Scale = 0.32f + 0.14f * Rand01(Seed, 2);   // a planter's shrub, about 1.2 to 1.6 m
				}
				else
				{
					const int32 K = FMath::Min(int32(Rand01(Seed, 1) * 4.0f), 3);
					Plant.Asset = FName(Trees[K]);
					Plant.Scale = K >= 2 ? 0.26f + 0.08f * Rand01(Seed, 2) : 0.75f + 0.2f * Rand01(Seed, 2);   // four to six metres
				}
				if (!Assets.Resolve(Plant.Asset)) { continue; }
				Plant.Pos = Wb::ToMap(Transform.TransformPosition(FWbAssets::AssetToUE(Anchor.Value)));   // its own height: a terrace's
				Plant.Bearing = 360.0f * Rand01(Seed, 3);
				Plant.Seed = Seed;
				Plant.SimId = P.SimId;
				AnchorPlants.Add(Plant);
			}
		}
		// <<< rail
	}

	// perf (night 5): one component per mesh and square of objects.cell_m (1024 m), not one per mesh for the whole map. A
	// town's new buildings and greens (about once a second) are added to a component; the renderer then puts every instance
	// of that component into the distance-field scene again. With one component per mesh over a 32 km map (262k instances
	// from 161 meshes) that was 85 to 190 ms on the render thread each time (PrepareDistanceFieldScene, the 2000 game).
	const double CellM = FMath::Max(64.0, double(FWbTune::Get().F(TEXT("objects.cell_m"), 1024.0f)));
	TMap<FWbObjKey, FBatch> Split;
	for (auto& Pair : Batches)
	{
		const FBatch& Src = Pair.Value;
		for (int32 i = 0; i < Src.Transforms.Num(); ++i)
		{
			const FVector M = Wb::ToMap(Src.Transforms[i].GetLocation());
			FBatch& D = Split.FindOrAdd(FWbObjKey(Pair.Key, FIntPoint(FMath::FloorToInt32(M.X / CellM), FMath::FloorToInt32(M.Y / CellM))));
			D.bSeasonal = Src.bSeasonal; D.bEvergreen = Src.bEvergreen; D.bBlossom = Src.bBlossom;
			D.Transforms.Add(Src.Transforms[i]);
			if (Src.Seeds.IsValidIndex(i)) { D.Seeds.Add(Src.Seeds[i]); }
			if (Src.Weather.IsValidIndex(i)) { D.Weather.Add(Src.Weather[i]); }
			if (Src.Owners.IsValidIndex(i)) { D.Owners.Add(Src.Owners[i]); }
			if (Src.Ids.IsValidIndex(i)) { D.Ids.Add(Src.Ids[i]); }
			if (Src.Bearings.IsValidIndex(i)) { D.Bearings.Add(Src.Bearings[i]); }
			if (Src.Grounds.IsValidIndex(i)) { D.Grounds.Add(Src.Grounds[i]); }
		}
	}
	for (auto& Pair : Split)
	{
		UStaticMesh* Mesh = Pair.Key.Key;
		FBatch& B = Pair.Value;
		// rail (chunks): a later Build (the towns' new buildings) adds to the mesh's component when it has one.
		if (UInstancedStaticMeshComponent* Have = Components.FindRef(Pair.Key))
		{
			const int32 Base = Have->GetInstanceCount();
			const int32 HaveFloats = Have->NumCustomDataFloats;
			Have->AddInstances(B.Transforms, false, true);
			for (int32 i = 0; i < B.Seeds.Num(); ++i)
			{
				float Data[WbWeather::NumFloats];
				WbWeather::Fill(Data, Rand01(B.Seeds[i], 1), 0.93f + 0.14f * Rand01(B.Seeds[i], 2), B.Weather.IsValidIndex(i) ? B.Weather[i] : FWbWeatherInstance());
				if (HaveFloats == 3) { Data[2] = 0.0f; }
				Have->SetCustomData(Base + i, MakeArrayView(Data, FMath::Min(HaveFloats, int32(WbWeather::NumFloats))), i + 1 == B.Seeds.Num());
			}
			for (int32 i = 0; i < B.Owners.Num() && i < B.Transforms.Num(); ++i)
			{
				const FVector M = Wb::ToMap(B.Transforms[i].GetLocation());
				FPlaced Ref;
				Ref.Component = Have;
				Ref.Index = Base + i;
				Ref.Pos = FVector2D(M.X, M.Y);
				Ref.Bearing = B.Bearings[i];
				Ref.Owner = B.Owners[i];
				Ref.Ground = B.Grounds.IsValidIndex(i) ? B.Grounds[i] : -1e9f;
				Ref.SimId = B.Ids.IsValidIndex(i) ? B.Ids[i] : 0;
				Measure(Ref, Mesh, B.Transforms[i]);   // see
				PlacedByCell.FindOrAdd(FIntPoint(FMath::FloorToInt32(M.X / 32.0), FMath::FloorToInt32(M.Y / 32.0))).Add(Ref);
			}
			continue;
		}
		// see: plain instanced components take an instance moved in or out (the cutaway) as that one instance; a hierarchical
		// one is rebuilt for the renderer each time (7 ms on the render thread while the pointer wandered). Nanite culls
		// per instance on the GPU either way. objects.hism 1 is the old kind.
		UInstancedStaticMeshComponent* C = FWbTune::Get().F(TEXT("objects.hism"), 0.0f) > 0.5f ? NewObject<UHierarchicalInstancedStaticMeshComponent>(this) : NewObject<UInstancedStaticMeshComponent>(this);
		C->SetMobility(EComponentMobility::Static);
		C->SetStaticMesh(Mesh);
		if ((Mesh == Cube || Mesh == Cone) && MarkerMaterial)
		{
			C->SetMaterial(0, MarkerMaterial);
		}
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetGenerateOverlapEvents(false);
		C->SetCanEverAffectNavigation(false);
		C->SetCastShadow(true);
		// Leaves and stand-ins need only the first three floats; everything else is weathered.
		const int32 Floats = B.bSeasonal || Mesh == Cube || Mesh == Cone ? 3 : WbWeather::NumFloats;
		C->SetNumCustomDataFloats(Floats);
		C->SetupAttachment(GetRootComponent());
		C->RegisterComponent();
		C->AddInstances(B.Transforms, false, true);
		for (int32 i = 0; i < B.Seeds.Num(); ++i)
		{
			float Data[WbWeather::NumFloats];
			WbWeather::Fill(Data, Rand01(B.Seeds[i], 1), 0.93f + 0.14f * Rand01(B.Seeds[i], 2), B.Weather.IsValidIndex(i) ? B.Weather[i] : FWbWeatherInstance());
			if (Floats == 3) { Data[2] = 0.0f; }
			C->SetCustomData(i, MakeArrayView(Data, Floats), false);
		}
		C->MarkRenderStateDirty();
		Components.Add(Pair.Key, C);
		AllComponents.Add(C);
		// rail (building): where each instance stands, for HideWhere
		for (int32 i = 0; i < B.Owners.Num() && i < B.Transforms.Num(); ++i)
		{
			const FVector M = Wb::ToMap(B.Transforms[i].GetLocation());
			FPlaced Ref;
			Ref.Component = C;
			Ref.Index = i;
			Ref.Pos = FVector2D(M.X, M.Y);
			Ref.Bearing = B.Bearings[i];
			Ref.Owner = B.Owners[i];
			Ref.Ground = B.Grounds.IsValidIndex(i) ? B.Grounds[i] : -1e9f;
			Ref.SimId = B.Ids.IsValidIndex(i) ? B.Ids[i] : 0;   // rail (chunks)
			Measure(Ref, Mesh, B.Transforms[i]);   // see
			PlacedByCell.FindOrAdd(FIntPoint(FMath::FloorToInt32(M.X / 32.0), FMath::FloorToInt32(M.Y / 32.0))).Add(Ref);
		}
		if (B.bSeasonal && !B.bEvergreen)
		{
			C->ComponentTags.Add(B.bBlossom ? TEXT("blossom") : TEXT("leaf"));
			LeafComponents.Add(C);
		}
	}

	if (AnchorPlants.Num() > 0)
	{
		UE_LOG(LogWb, Display, TEXT("LogWb: objects: %d plants on buildings' anchors"), AnchorPlants.Num());
		Build(AnchorPlants, Terrain);   // rail (the decades): with the components above (a later Build adds to them)
	}
	for (const TPair<FName, int32>& Pair : StoodIn)
	{
		if (!LoggedStandIns.Contains(Pair.Key))
		{
			LoggedStandIns.Add(Pair.Key);
			UE_LOG(LogWb, Display, TEXT("LogWb: objects: %s has no art yet: drawn as %s (x%d)"), *Pair.Key.ToString(), *StandInBuilding(Pair.Key, 0, 0).ToString(), Pair.Value);
		}
	}
	TArray<FString> MissingList;
	for (const auto& Pair : Missing) { MissingList.Add(FString::Printf(TEXT("%s x%d"), *Pair.Key.ToString(), Pair.Value)); }
	MissingList.Sort();
	UE_LOG(LogWb, Display, TEXT("LogWb: objects: %d placed from %d meshes, %d moving parts, %d handed to the life system, %d on a foundation, %d hedges and walls left off big buildings' plots, %.0f ms"), Placed, Batches.Num(), MovingParts.Num(), Alive, Footings, HedgesOff, (FPlatformTime::Seconds() - T0) * 1000.0);
	if (MissingList.Num() > 0)
	{
		UE_LOG(LogWb, Display, TEXT("LogWb: objects without an asset yet (%s): %s"), bMarkers ? TEXT("drawn as markers") : TEXT("not drawn; -markers shows boxes"), *FString::Join(MissingList, TEXT(", ")));
	}
}

int32 AWbObjects::HideWhere(const FBox2D& Area, TFunctionRef<bool(FName Asset, const FVector2D& PosM, float Bearing)> Pred)
{
	// rail (building). An instance taken out of sight keeps its slot (nothing else is renumbered): it is shrunk to
	// nothing far below the land.
	static const FTransform Away(FQuat::Identity, FVector(0.0, 0.0, -1.0e7), FVector(0.001));
	int32 Hidden = 0;
	TSet<UInstancedStaticMeshComponent*> Touched;
	for (int32 CY = FMath::FloorToInt32(Area.Min.Y / 32.0); CY <= FMath::FloorToInt32(Area.Max.Y / 32.0); ++CY)
	{
		for (int32 CX = FMath::FloorToInt32(Area.Min.X / 32.0); CX <= FMath::FloorToInt32(Area.Max.X / 32.0); ++CX)
		{
			TArray<FPlaced>* Cell = PlacedByCell.Find(FIntPoint(CX, CY));
			if (!Cell) { continue; }
			for (FPlaced& Ref : *Cell)
			{
				if (Ref.bHidden || !Area.IsInside(Ref.Pos) || !Ref.Component.IsValid() || !Pred(Ref.Owner, Ref.Pos, Ref.Bearing)) { continue; }
				Ref.bHidden = true;
				Ref.Component->UpdateInstanceTransform(Ref.Index, Away, true, false, true);
				Touched.Add(Ref.Component.Get());
				++Hidden;
			}
		}
	}
	for (UInstancedStaticMeshComponent* C : Touched) { C->MarkRenderStateDirty(); }
	return Hidden;
}

void AWbObjects::ApplyChanges(const TArray<FWbMapObject>& Added, const TArray<FWbMapObject>& Removed, const AWbTerrain* Terrain)
{
	// rail (chunks)
	const double T0 = FPlatformTime::Seconds();
	static const FTransform Away(FQuat::Identity, FVector(0.0, 0.0, -1.0e7), FVector(0.001));
	int32 Hidden = 0;
	if (Removed.Num() > 0)
	{
		TMap<uint32, FVector2D> Gone;
		double Reach = 12.0;
		for (const FWbMapObject& O : Removed)
		{
			Gone.Add(O.SimId, O.Pos);
			Reach = FMath::Max(Reach, FMath::Max<double>(O.FootW, O.FootH) * 4.0 + 12.0);   // a foundation's wall reaches the footprint's edge
		}
		TSet<FIntPoint> Cells;
		for (const FWbMapObject& O : Removed)
		{
			for (int32 CY = FMath::FloorToInt32((O.Pos.Y - Reach) / 32.0); CY <= FMath::FloorToInt32((O.Pos.Y + Reach) / 32.0); ++CY)
			{
				for (int32 CX = FMath::FloorToInt32((O.Pos.X - Reach) / 32.0); CX <= FMath::FloorToInt32((O.Pos.X + Reach) / 32.0); ++CX) { Cells.Add(FIntPoint(CX, CY)); }
			}
		}
		for (const FIntPoint& Cell : Cells)
		{
			TArray<FPlaced>* List = PlacedByCell.Find(Cell);
			if (!List) { continue; }
			for (FPlaced& Ref : *List)
			{
				if (Ref.bHidden || Ref.SimId == 0 || !Gone.Contains(Ref.SimId) || !Ref.Component.IsValid()) { continue; }
				Ref.bHidden = true;
				Ref.Component->UpdateInstanceTransform(Ref.Index, Away, true, true, true);
				++Hidden;
			}
		}
		for (FMovingPart& Part : MovingParts)
		{
			if (Part.SimId != 0 && Gone.Contains(Part.SimId) && Part.Component) { Part.Component->SetVisibility(false); }
		}
	}
	if (Added.Num() > 0)
	{
		TArray<FWbPlacement> New;
		New.Reserve(Added.Num());
		for (const FWbMapObject& O : Added)
		{
			// People and animals are the life system's, which places them when the world starts; the towns build houses.
			const FString Id = O.Asset.ToString();
			if (Id.StartsWith(TEXT("person_")) || Id.StartsWith(TEXT("animal_"))) { continue; }
			New.Add(FromMapObject(O));
		}
		Build(New, Terrain);
	}
	UE_LOG(LogWb, Display, TEXT("LogWb: objects: the simulation built %d and took down %d (%d instances out of sight), %.2f ms"), Added.Num(), Removed.Num(), Hidden, (FPlatformTime::Seconds() - T0) * 1000.0);
}

int32 AWbObjects::Reseat(const FBox2D& Area, TFunctionRef<double(double X, double Y)> GroundAt)
{
	// rail (building)
	int32 Moved = 0;
	TSet<UInstancedStaticMeshComponent*> Touched;
	for (int32 CY = FMath::FloorToInt32(Area.Min.Y / 32.0); CY <= FMath::FloorToInt32(Area.Max.Y / 32.0); ++CY)
	{
		for (int32 CX = FMath::FloorToInt32(Area.Min.X / 32.0); CX <= FMath::FloorToInt32(Area.Max.X / 32.0); ++CX)
		{
			TArray<FPlaced>* Cell = PlacedByCell.Find(FIntPoint(CX, CY));
			if (!Cell) { continue; }
			for (FPlaced& Ref : *Cell)
			{
				if (Ref.bHidden || Ref.Ground < -1e8f || !Area.IsInside(Ref.Pos) || !Ref.Component.IsValid()) { continue; }
				const float Now = float(GroundAt(Ref.Pos.X, Ref.Pos.Y));
				if (FMath::Abs(Now - Ref.Ground) < 0.005f) { continue; }
				FTransform Xf;
				if (!Ref.Component->GetInstanceTransform(Ref.Index, Xf, false)) { continue; }
				Xf.AddToTranslation(FVector(0.0, 0.0, double(Now - Ref.Ground) * Wb::CmPerM));
				Ref.Component->UpdateInstanceTransform(Ref.Index, Xf, false, false, true);
				Ref.Ground = Now;
				Touched.Add(Ref.Component.Get());
				++Moved;
			}
		}
	}
	for (UInstancedStaticMeshComponent* C : Touched) { C->MarkRenderStateDirty(); }
	return Moved;
}

void AWbObjects::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	WB_SCOPE(Objects);
	UpdateCutaway(DeltaTime);   // see (WbCutaway.cpp)
	const AWbSky* Sky = AWbSky::Get(this);
	if (Sky)
	{
		// Bare crowns and spent blossom are not drawn at all.
		const bool bLeaves = Sky->GetState().Leaf > 0.004f;
		const bool bBlossom = Sky->GetState().Blossom > 0.004f;
		// perf (night 5): looked at only when the season turns or components come (there are many more by square)
		const int32 LeafKey = (bLeaves ? 1 : 0) | (bBlossom ? 2 : 0) | (LeafComponents.Num() << 2);
		if (LeafKey != LeafShownKey)
		for (UInstancedStaticMeshComponent* C : LeafComponents)
		{
			const bool bShow = C->ComponentHasTag(TEXT("blossom")) ? bBlossom : bLeaves;
			if (C->IsVisible() != bShow)
			{
				C->SetVisibility(bShow);
			}
		}
		LeafShownKey = LeafKey;
	}
	// Rotors without set angles (sails, fantail) turn on their own until the wind drives them. Rotors
	// with set angles are posed: a weighted arm moves smartly to its target and settles with a small
	// bounce (signals; their target comes from the railway), levers and gates rest where the art says.
	const double Speed = FWbTune::Get().F(TEXT("rotor.deg_per_s"), 28.0f);
	const double WindFrom = FWbTune::Get().F(TEXT("wind.from_deg"), 250.0f);
	const float Dt = FMath::Clamp(DeltaTime, 0.0f, 0.1f);
	Clock += DeltaTime;
	for (FMovingPart& M : MovingParts)
	{
		// >>> modes (engine C, night 3): a pumpjack's beam rocks (kind rocker: amplitude_deg, period_s); a crane slews to and
		// fro between loads (a rotor about Z whose part is a crane), never round and round. Both stand when the works is idle.
		const bool bRocker = M.Kind == TEXT("rocker");
		const bool bCrane = M.Kind == TEXT("rotor") && !M.bPosed && M.Component && FMath::Abs(M.AxisUE.Z) > 0.9
			&& M.Component->GetStaticMesh() && M.Component->GetStaticMesh()->GetName().Contains(TEXT("crane"));
		if ((bRocker || bCrane) && M.Component)
		{
			bool bIdle = false;
			for (const FVector2D& I : IdleAt) { bIdle = bIdle || FVector2D::Distance(I, FVector2D(M.PosM.X, M.PosM.Y)) < 60.0; }
			double Amp = bRocker ? 18.0 : 70.0, Period = bRocker ? 6.0 : 48.0;
			if (M.Json.IsValid()) { M.Json->TryGetNumberField(TEXT("amplitude_deg"), Amp); M.Json->TryGetNumberField(TEXT("period_s"), Period); }
			const double T = Clock / FMath::Max(Period, 0.5) + M.Phase / 360.0;
			// the crane: a quarter of each cycle swinging out, a pause to load, back, a pause; the beam: a steady stroke
			const double Wave = bRocker ? FMath::Sin(T * UE_DOUBLE_TWO_PI) : FMath::Clamp(FMath::Sin(T * UE_DOUBLE_TWO_PI) * 1.6, -1.0, 1.0);
			const double Want = bIdle ? M.Angle * 0.98 : Amp * Wave;
			if (FMath::Abs(Want - M.Angle) < 1e-3 && M.bApplied) { continue; }
			M.Angle = Want;
			M.bApplied = true;
			const FQuat Local(M.AxisUE, -FMath::DegreesToRadians(M.Angle));
			M.Component->SetWorldTransform(FTransform(Local, M.PivotUE) * M.Parent);
			continue;
		}
		// <<< modes
		if (M.Kind != TEXT("rotor") || !M.Component) { continue; }
		if (!M.bPosed)
		{
			M.Phase += Speed * DeltaTime;
			const FQuat Spin(M.BaseRotation.Quaternion().RotateVector(M.AxisUE), FMath::DegreesToRadians(M.Phase));
			M.Component->SetWorldRotation(Spin * M.BaseRotation.Quaternion());
			continue;
		}
		const double Before = M.Angle;
		if (M.bWinding)
		{
			// rail (industries): a wind every minute: three seconds to speed, a run, three seconds to a stop, then the
			// cages are changed; the next wind goes the other way. Each colliery keeps its own time (its phase).
			const double Cycle = 60.0;
			const double T = Clock + M.Phase / 360.0 * Cycle;
			const double In = FMath::Fmod(T, Cycle);
			const double Way = (FMath::FloorToInt64(T / Cycle) & 1) == 0 ? 1.0 : -1.0;
			bool bIdle = false;
			for (const FVector2D& I : IdleAt) { bIdle = bIdle || FVector2D::Distance(I, FVector2D(M.PosM.X, M.PosM.Y)) < 2.0; }
			const double Effort = bIdle ? 0.0 : In < 3.0 ? FMath::SmoothStep(0.0, 3.0, In) : In < 27.0 ? 1.0 : In < 30.0 ? 1.0 - FMath::SmoothStep(27.0, 30.0, In) : 0.0;
			M.Rate = Effort;
			const double RopeMS = FWbTune::Get().F(TEXT("industry.wind_m_s"), 8.0f);
			M.Angle += M.Spin * Way * Effort * FMath::RadiansToDegrees(RopeMS / M.WindRadius) * Dt;
		}
		else if (M.bVane)
		{
			// The head (+X at 0 degrees) points into the wind whichever way the building faces.
			const double BuildingYaw = FMath::RadiansToDegrees(FMath::Atan2(M.FrontM.X, -M.FrontM.Y));   // counter-clockwise, 0 = front south
			const double Into = 90.0 - WindFrom;   // compass bearing the wind comes from, as a counter-clockwise angle from +X (east)
			M.Angle = Into - BuildingYaw + 7.0 * FMath::Sin(Clock * 0.31 + M.Phase) + 2.5 * FMath::Sin(Clock * 1.13 + M.Phase * 2.0);
		}
		else
		{
			// perf-cpu: in steps of at most 10 ms (the spring is unstable at long steps: the fastest speed's)
			const int32 Sub = FMath::Clamp(FMath::CeilToInt32(double(Dt) / 0.01), 1, 16);
			const double H = double(Dt) / Sub;
			for (int32 K = 0; K < Sub; ++K)
			{
				const double Accel = 150.0 * (M.Target - M.Angle) - 13.0 * M.Rate;
				M.Rate += Accel * H;
				M.Angle += M.Rate * H;
			}
			if (!FMath::IsFinite(M.Angle) || !FMath::IsFinite(M.Rate)) { M.Angle = M.Target; M.Rate = 0.0; }
		}
		if (M.bApplied && FMath::Abs(M.Angle - Before) < 1e-4) { continue; }
		M.bApplied = true;
		// Unreal is the asset's space mirrored in y, so a turn of +a about an asset axis is -a about the mirrored axis.
		const FQuat Local(M.AxisUE, -FMath::DegreesToRadians(M.Angle));
		M.Component->SetWorldTransform(FTransform(Local, M.PivotUE) * M.Parent);
	}
}

float AWbObjects::WindingNear(const FVector2D& PosM) const
{
	// rail (industries)
	float Effort = 0.0f;
	for (const FMovingPart& M : MovingParts)
	{
		if (M.bWinding && FVector2D::Distance(PosM, FVector2D(M.PosM.X, M.PosM.Y)) < 40.0) { Effort = FMath::Max(Effort, float(M.Rate)); }
	}
	return Effort;
}

TArray<FWbPlacement> AWbObjects::Gallery(const FString& Filter, FString& OutShotList)
{
	FWbAssets& Assets = FWbAssets::Get();
	TArray<const FWbAssetInfo*> Roots;
	for (const auto& Pair : Assets.All())
	{
		const FWbAssetInfo& Info = Pair.Value;
		if (!Info.PartOf.IsNone() || (!Filter.IsEmpty() && !Info.Id.ToString().StartsWith(Filter)))
		{
			continue;
		}
		Roots.Add(&Info);
	}
	Roots.Sort([](const FWbAssetInfo& A, const FWbAssetInfo& B)
	{
		return A.Category != B.Category ? A.Category < B.Category : A.Id.LexicalLess(B.Id);
	});

	TArray<FWbPlacement> Out;
	OutShotList = TEXT("# Generated by the gallery (-gallery): one orbit per asset.\n");
	const bool bFigure = Assets.Find(TEXT("person_man_a")) != nullptr;
	double X = 40.0, Y = 60.0, RowDepth = 0.0;
	FString Category;
	int32 Index = 0;
	for (const FWbAssetInfo* Info : Roots)
	{
		// The whole thing, parts included, in Blender metres.
		FBox Box = Info->BoundsM;
		for (const FWbAssetPart& Part : Info->Parts)
		{
			if (const FWbAssetInfo* P = Assets.Find(Part.Mesh)) { Box += P->BoundsM.ShiftBy(Part.At); }
		}
		const FVector Size = Box.GetSize();
		const double Width = FMath::Max(Size.X, 1.0), Depth = FMath::Max(Size.Y, 1.0), Height = FMath::Max(Size.Z, 0.5);
		const double Gap = FMath::Clamp(Width * 0.9, 6.0, 30.0);     // room enough that a neighbour stays out of the asset's frame
		if (X + Width + Gap > 470.0 || (Info->Category != Category && !Category.IsEmpty()))
		{
			X = 40.0;
			Y += RowDepth + FMath::Clamp(RowDepth * 0.8, 10.0, 26.0);
			RowDepth = 0.0;
		}
		Category = Info->Category;
		const double CX = X + Width * 0.5 - Box.GetCenter().X;      // put the asset's box, not its origin, in the slot
		FWbPlacement P;
		P.Asset = Info->Id;
		P.Pos = FVector(CX, Y, -1e9);
		P.Bearing = 180.0f;
		P.Seed = uint32(Index * 7919 + 13);
		Out.Add(P);
		if (bFigure)
		{
			FWbPlacement F;
			F.Asset = TEXT("person_man_a");
			F.Pos = FVector(X + Width + 0.9, Y + Box.Min.Y + 0.3, -1e9);     // at the front right corner (Blender -Y is the front; map y is Blender y)
			F.Bearing = 180.0f;
			F.Seed = uint32(Index);
			Out.Add(F);
		}
		const double Span = FMath::Max3(Width, Depth, Height * 1.3);
		const double Dist = FMath::Clamp(Span * 5.4, 16.0, 420.0);
		OutShotList += FString::Printf(TEXT("shot %s dur=3.5 look=%.2f,%.2f,%.2f dist=%.1f bearing=-38>38 pitch=30 fov=15 blur=1.0 still=0.32\n"),
			*Info->Id.ToString(), X + Width * 0.5, Y + Box.GetCenter().Y, 4.0 + Height * 0.42, Dist);
		X += Width + Gap + 2.0;
		RowDepth = FMath::Max(RowDepth, Depth);
		++Index;
	}
	UE_LOG(LogWb, Display, TEXT("LogWb: gallery: %d assets"), Roots.Num());
	return Out;
}
