#include "WbRoads.h"
#include "WbAssets.h"
#include "WbCommon.h"
#include "WbMapData.h"
#include "WbRailAssets.h"
#include "WbWeather.h"
#include "WbTune.h"

#include "Dom/JsonObject.h"
#include "wb/map.h"

using namespace WbRoad;

void FWbRoadNet::Build(const wb::Map& Rails, const FWbMapData& Map, TFunctionRef<bool(int32 X, int32 Y)> HasTrack)
{
	Roads.Reset();
	Index.Reset();
	// The simulation's roads, when the map has any.
	bFromCore = false;
	for (wb::u32 i = 0; i < Rails.tile_count() && !bFromCore; ++i) { bFromCore = wb::road_class(Rails.tile_at(i).road) != wb::kRoadNone; }
	if (bFromCore)
	{
		for (int32 Y = 0; Y < Rails.height(); ++Y)
		{
			for (int32 X = 0; X < Rails.width(); ++X)
			{
				const wb::u16 Road = Rails.tile(X, Y).road;
				if (wb::road_class(Road) == wb::kRoadNone) { continue; }
				FWbRoadTile T;
				T.X = X;
				T.Y = Y;
				T.Edges = wb::road_edges(Road);
				T.Class = wb::road_class(Road);
				T.Surface = wb::road_surface(Road);
				const bool bStraight = T.Edges == (1 | 4) || T.Edges == (2 | 8);
				T.bCrossing = bStraight && HasTrack(X, Y);
				Index.Add(FIntPoint(X, Y), Roads.Add(T));
			}
		}
		return;
	}
	const auto IsRoad = [&Map](int32 X, int32 Y, uint8& Kind) -> bool
	{
		if (!Map.HasTile(X, Y)) { return false; }
		Kind = Map.Ground[Map.TileIndex(X, Y)];
		return Kind == uint8(EWbGround::RoadCobble) || Kind == uint8(EWbGround::LaneDirt);
	};
	for (int32 Y = 0; Y < Map.H; ++Y)
	{
		for (int32 X = 0; X < Map.W; ++X)
		{
			uint8 Kind = 0;
			if (!IsRoad(X, Y, Kind)) { continue; }
			FWbRoadTile T;
			T.X = X;
			T.Y = Y;
			T.Class = Kind == uint8(EWbGround::RoadCobble) ? 2 : 1;
			T.Surface = uint8(Kind == uint8(EWbGround::RoadCobble) ? ESurface::Cobbles : ESurface::Earth);
			for (int32 E = 0; E < 4; ++E)
			{
				const int32 NX = X + DX[E], NY = Y + DY[E];
				uint8 Other = 0;
				// A road that reaches the map's edge goes on beyond it (as the ground draws it).
				if (!Map.HasTile(NX, NY) || IsRoad(NX, NY, Other)) { T.Edges |= uint8(1 << E); }
			}
			const bool bStraight = T.Edges == (1 | 4) || T.Edges == (2 | 8);
			T.bCrossing = bStraight && HasTrack(X, Y);
			Index.Add(FIntPoint(X, Y), Roads.Add(T));
		}
	}
}

void FWbRoadNet::MarkCrossings(TFunctionRef<bool(int32 X, int32 Y)> HasTrack)
{
	for (FWbRoadTile& T : Roads)
	{
		const bool bStraight = T.Edges == (1 | 4) || T.Edges == (2 | 8);
		T.bCrossing = bStraight && HasTrack(T.X, T.Y);
	}
}

double FWbRoadNet::LaneOffset(const FWbRoadTile& T)
{
	// The kit's lanes: an earth lane is one track wide (oncoming carts pass close), setts 4.5 m, tarred 5.5 m, tarmac 6.0 m
	// (with a cycle lane along each kerb the cars keep to 3.6 m), a shared street no lanes, a main road 7.3 m; a narrowed
	// street's lanes come in with its kerbs (FWbRoadKit::Across).
	const FName Family = FWbRoadKit::SurfaceName(T, FWbRoadKit::LaidYear, FWbRoadKit::bLaidFromCore);
	const double Base = Family == FName(TEXT("lane")) ? 0.75 : Family == FName(TEXT("cobble")) ? 1.15 : Family == FName(TEXT("tarred")) ? 1.4
		: Family == FName(TEXT("cycle")) ? 0.9 : Family == FName(TEXT("shared")) ? 1.0 : Family == FName(TEXT("main")) ? 1.85 : 1.5;
	return Base * FWbRoadKit::Across(T, Family);
}

int32 FWbRoadKit::LaidYear = 1905;
bool FWbRoadKit::bLaidFromCore = true;

double FWbRoadKit::Across(const FWbRoadTile& T, FName Family)
{
	static const FName Lane(TEXT("lane")), Shared(TEXT("shared")), Main(TEXT("main")), Cobble(TEXT("cobble")), Tarred(TEXT("tarred"));
	if (FWbTune::Get().F(TEXT("roads.narrow"), 1.0f) < 0.5f || T.Class >= 3 || Family == Lane || Family == Shared || Family == Main) { return 1.0; }
	const bool bLane = T.Class <= 1;
	if (Family == Cobble) { return bLane ? 0.60 : 0.72; }   // a back lane of setts; a Victorian street, 5.8 m kerb to kerb with its flags
	if (Family == Tarred) { return bLane ? 0.62 : 0.76; }
	return bLane ? 0.66 : 0.80;                              // tarmac and cycle streets: 6.4 m and a grass strip each side
}

const FWbRoadNet::FWay& FWbRoadNet::WayOf(int32 In, int32 Out, double Offset) const
{
	const uint32 Key = uint32(In) | (uint32(Out) << 2) | (uint32(FMath::RoundToInt32(Offset * 100.0)) << 4);
	if (const FWay* Found = Ways.Find(Key)) { return *Found; }
	// Keeping left: the left of a heading D is (-D.y, D.x).
	const auto Left = [](const FVector2D& D) { return FVector2D(-D.Y, D.X); };
	const FVector2D DirIn = Inward(In);
	const FVector2D DirOut = In == Out ? -DirIn : -Inward(Out);
	const FVector2D P0 = EdgeMid(In) + Left(DirIn) * Offset;
	const FVector2D P3 = EdgeMid(Out) + Left(DirOut) * Offset;
	// A cubic from lane to lane: a straight is a line, a turn a near-circular sweep, a dead end a loop round its head.
	double K = 0.0;
	if (In == Out) { K = 4.5; }
	else if (FVector2D::DotProduct(DirIn, DirOut) > 0.5) { K = FVector2D::Distance(P0, P3) / 3.0; }
	else { K = FVector2D::Distance(P0, P3) * 0.39; }
	const FVector2D P1 = P0 + DirIn * K, P2 = P3 - DirOut * K;
	FWay Way;
	constexpr int32 Steps = 12;
	for (int32 I = 0; I <= Steps; ++I)
	{
		const double T = double(I) / Steps, U = 1.0 - T;
		const FVector2D P = P0 * (U * U * U) + P1 * (3.0 * U * U * T) + P2 * (3.0 * U * T * T) + P3 * (T * T * T);
		Way.Along.Add(Way.Points.Num() == 0 ? 0.0 : Way.Along.Last() + FVector2D::Distance(Way.Points.Last(), P));
		Way.Points.Add(P);
	}
	Way.Length = Way.Along.Last();
	return Ways.Add(Key, MoveTemp(Way));
}

double FWbRoadNet::WayLength(const FWbRoadTile& T, int32 In, int32 Out) const
{
	return WayOf(In, Out, LaneOffset(T)).Length;
}

void FWbRoadNet::WayPoint(const FWbRoadTile& T, int32 In, int32 Out, double S, FVector2D& OutPos, FVector2D& OutDir) const
{
	const FWay& Way = WayOf(In, Out, LaneOffset(T));
	const double C = FMath::Clamp(S, 0.0, Way.Length);
	int32 I = 1;
	while (I < Way.Along.Num() - 1 && Way.Along[I] < C) { ++I; }
	const double Seg = FMath::Max(Way.Along[I] - Way.Along[I - 1], 1e-6);
	const double F = FMath::Clamp((C - Way.Along[I - 1]) / Seg, 0.0, 1.0);
	OutPos = T.Centre() + FMath::Lerp(Way.Points[I - 1], Way.Points[I], F);
	OutDir = (Way.Points[I] - Way.Points[I - 1]).GetSafeNormal();
}

// ---- The road kit -------------------------------------------------------------------------------------------

FName FWbRoadKit::SurfaceName(const FWbRoadTile& T, int32 Year, bool bFromCore)
{
	// The core's surfaces: 0 earth and 1 gravel a lane, 2 setts, 3 tarmac, 4 tarmac with markings and kerbs (a main
	// road for class 3 and 4). The map's lanes stand in until the core has roads, and then the decade paves them:
	// town streets go from setts to tarmac in the twenties, lanes take tarmac after the war.
	uint8 Surface = T.Surface;
	if (bFromCore) {}   // the simulation's surface is the road's (it renews them as the towns grow)
	else if (Surface == uint8(ESurface::Cobbles) && Year >= 1925) { Surface = uint8(Year >= 1950 ? ESurface::Marked : ESurface::Tarmac); }
	else if (Surface == uint8(ESurface::Earth) && Year >= 1950 && T.Class >= 2) { Surface = uint8(ESurface::Tarmac); }
	// rail (the decades): the era's family of a tarmac road, where the kit has it (docs/art/asset-contract.md, "Roads"):
	// tarred before 1950, a shared street of pale paving from 2030, a cycle street on main roads in town from 1990.
	static TMap<FName, bool> Have;
	const auto Kit = [](const TCHAR* Family)
	{
		const FName Id(*FString::Printf(TEXT("road_%s_straight"), Family));
		bool* Known = Have.Find(Id);
		return Known ? *Known : Have.Add(Id, FWbAssets::Get().Find(Id) != nullptr);
	};
	switch (ESurface(Surface))
	{
	case ESurface::Earth:
	case ESurface::Gravel: return FName(TEXT("lane"));
	case ESurface::Cobbles: return FName(TEXT("cobble"));
	case ESurface::Tarmac:
		if (Year < 1950 && Kit(TEXT("tarred"))) { return FName(TEXT("tarred")); }
		if (Year >= 2030 && T.Class == 2 && Kit(TEXT("shared"))) { return FName(TEXT("shared")); }
		if (Year >= 1990 && T.Class == 3 && Kit(TEXT("cycle"))) { return FName(TEXT("cycle")); }
		return FName(TEXT("tarmac"));
	default:
		if (T.Class >= 3) { return FName(Year >= 1990 && T.Class == 3 && Kit(TEXT("cycle")) ? TEXT("cycle") : TEXT("main")); }
		if (Year < 1950 && Kit(TEXT("tarred"))) { return FName(TEXT("tarred")); }
		if (Year >= 2030 && Kit(TEXT("shared"))) { return FName(TEXT("shared")); }
		return FName(TEXT("tarmac"));
	}
}

FName FWbRoadKit::KindFor(uint8 Edges, int32& OutTurns)
{
	// The modules as modelled (S 0, E 1, N 2, W 3): a quarter turn anticlockwise takes edge e to e + 1.
	static const TPair<const TCHAR*, uint8> Kinds[] = { { TEXT("straight"), 1 | 4 }, { TEXT("curve"), 1 | 2 }, { TEXT("t"), 8 | 2 | 1 }, { TEXT("x"), 15 }, { TEXT("end"), 1 } };
	for (const TPair<const TCHAR*, uint8>& K : Kinds)
	{
		uint8 Mask = K.Value;
		for (int32 Turn = 0; Turn < 4; ++Turn)
		{
			if (Mask == Edges) { OutTurns = Turn; return FName(K.Key); }
			Mask = uint8(((Mask << 1) | (Mask >> 3)) & 15);
		}
	}
	OutTurns = 0;
	return NAME_None;
}

static_assert(WbWeather::NumFloats <= 16, "FWbRoadKit::FInst keeps 16 custom floats");

void FWbRoadKit::Build(AActor* Owner, const FWbRoadNet& Net, int32 Year, TFunctionRef<double(double X, double Y)> GroundAt, bool bDecadePaves)
{
	// rail (chunks): every road tile's pieces (its module, lamps and street trees) are kept by tile with what they were
	// laid from; a tile is laid again only when that changes (its road, the era's surface or lamp, its ground), so a town's
	// new street costs its own tiles. The components are written again only in the chunks whose instances differ.
	const double T0 = FPlatformTime::Seconds();
	FWbAssets& Assets = FWbAssets::Get();
	TMap<FName, FWbRailBatch> Batches, Lamps;
	LaidCount = MissingCount = 0;
	LaidYear = Year;   // rail (the decades): the traffic's lanes follow the kit's widths
	bLaidFromCore = Net.IsFromCore() && !bDecadePaves;
	int32 Narrowed = 0, Trees = 0, Relaid = 0;
	const FVector Origin = WbRail::Origin();
	const TCHAR* Lamp = Year < 1925 ? TEXT("prop_road_lamp_gas") : Year < 1955 ? TEXT("prop_road_lamp_1930") : Year < 2000 ? TEXT("prop_road_lamp_1960")
		: (Year >= 2030 && Assets.Find(FName(TEXT("prop_road_lamp_2040")))) ? TEXT("prop_road_lamp_2040") : TEXT("prop_road_lamp_led");   // rail (the decades): the 2040 lamp
	const FWbAssetInfo* LampInfo = Assets.Find(FName(Lamp));
	const auto Add = [](TArray<FInst>& Out, FName Mesh, const FTransform& Xf, const FWbWeatherInstance& Weather)
	{
		FInst& I = Out.AddDefaulted_GetRef();
		I.Mesh = Mesh;
		I.Xf = Xf;
		WbWeather::Fill(I.Custom, 0.5f, 1.0f, Weather);
	};
	TSet<FIntPoint> Seen;
	// rail (chunks): the chunks a relaid tile's pieces were in and are in now; only they are written again.
	TSet<FIntPoint> DirtyModules, DirtyFurniture;
	const bool bFirst = LaidTiles.Num() == 0;
	const auto MarkDirty = [&](const FLaidTile& Tile)
	{
		for (const FInst& I : Tile.Modules) { DirtyModules.Add(Modules.ChunkOf(I.Xf.GetLocation())); }
		for (const FInst& I : Tile.Furniture) { DirtyFurniture.Add(Furniture.ChunkOf(I.Xf.GetLocation())); }
	};
	for (const FWbRoadTile& T : Net.Tiles())
	{
		const FIntPoint Key(T.X, T.Y);
		Seen.Add(Key);
		int32 Turns = 0;
		const FName Kind = T.bCrossing ? NAME_None : KindFor(T.Edges, Turns);   // a level crossing keeps the ground's lane under the track
		const FName Surface = SurfaceName(T, Year, Net.IsFromCore() && !bDecadePaves);
		const FVector2D C = T.Centre();
		const double Z = GroundAt(C.X, C.Y);
		const bool bStraight = Kind == FName(TEXT("straight"));
		const double Width = bStraight ? Across(T, Surface) : 1.0;
		uint32 Stamp = HashCombineFast(GetTypeHash(Kind), GetTypeHash(Surface));
		Stamp = HashCombineFast(Stamp, (uint32(T.Edges) << 8) | (uint32(Turns) << 4) | uint32(T.Class));
		Stamp = HashCombineFast(Stamp, HashCombineFast(GetTypeHash(FName(Lamp)), uint32(FMath::RoundToInt32(Z * 100.0)) ^ (uint32(FMath::RoundToInt32(Width * 1000.0)) << 20)));
		FLaidTile& Tile = LaidTiles.FindOrAdd(Key);
		const bool bRelaidNow = Tile.Stamp != Stamp || Tile.Stamp == 0;
		if (bRelaidNow)
		{
			++Relaid;
			MarkDirty(Tile);
			Tile = FLaidTile();
			Tile.Stamp = Stamp == 0 ? 1u : Stamp;
			const FName Id = Kind.IsNone() ? NAME_None : FName(*FString::Printf(TEXT("road_%s_%s"), *Surface.ToString(), *Kind.ToString()));
			const FWbAssetInfo* Info = Kind.IsNone() ? nullptr : Assets.Find(Id);
			Tile.bMissing = !Kind.IsNone() && !Info;
			if (Info)
			{
				// On the ground's plane at the tile: its height in the middle and its slope across three metres either way.
				const double DzDx = (GroundAt(C.X + 3.0, C.Y) - GroundAt(C.X - 3.0, C.Y)) / 6.0;
				const double DzDy = (GroundAt(C.X, C.Y + 3.0) - GroundAt(C.X, C.Y - 3.0)) / 6.0;
				const FVector Up = FVector(-DzDx, -DzDy, 1.0).GetSafeNormal();
				static const FVector2D North[4] = { FVector2D(0, 1), FVector2D(-1, 0), FVector2D(0, -1), FVector2D(1, 0) };   // the module's +Y after its turns
				const FWbRailFrame Frame = FWbRailFrame::Along(FVector(C.X, C.Y, Z) - Origin, FVector(North[Turns].X, North[Turns].Y, North[Turns].X * DzDx + North[Turns].Y * DzDy), Up);
				// rail (the decades): a minor street's straight is narrower than its tile (Across): its cross-section scaled
				// across, the tile's own ground (a verge, a front strip) showing either side. Junctions, curves and ends keep the kit's width.
				FTransform Xf = Frame.ToUE();
				if (Width < 0.999) { Xf.SetScale3D(Xf.GetScale3D() * FVector(Width, 1.0, 1.0)); Tile.bNarrowed = true; }
				Add(Tile.Modules, Id, Xf, WbWeather::ForPlaced(*Info, FVector(C.X, C.Y, Z)));
				// rail (the decades): street trees on the kit's tree spots (shared streets, boulevards): a young lime or birch.
				const TArray<TSharedPtr<FJsonValue>>* TreeSpots = nullptr;
				if (Info->Sidecar.IsValid() && Info->Sidecar->TryGetArrayField(TEXT("trees"), TreeSpots))
				{
					for (const TSharedPtr<FJsonValue>& V : *TreeSpots)
					{
						const TArray<TSharedPtr<FJsonValue>>& P = V->AsArray();
						if (P.Num() < 2) { continue; }
						const FVector Spot = Frame.Point(FVector(P[0]->AsNumber() * Width, P[1]->AsNumber(), 0.0)) + Origin;
						const uint32 Seed = HashCombineFast(GetTypeHash(FIntPoint(FMath::RoundToInt32(Spot.X * 10.0), FMath::RoundToInt32(Spot.Y * 10.0))), 7u);
						const FName TreeId((Seed & 1u) ? TEXT("tree_lime_a") : TEXT("tree_birch_a"));
						const FWbAssetInfo* TreeInfo = Assets.Resolve(TreeId);
						if (!TreeInfo) { continue; }
						const double Scale = ((Seed & 1u) ? 0.42 : 0.55) + 0.1 * double((Seed >> 8) & 255u) / 255.0;
						const FWbRailFrame TreeFrame = FWbRailFrame::Along(FVector(Spot.X, Spot.Y, GroundAt(Spot.X, Spot.Y)) - Origin, FVector(1, 0, 0), FVector::UpVector).AboutZ(double((Seed >> 16) & 1023u) / 1023.0 * UE_DOUBLE_TWO_PI);
						const auto AddTreeMesh = [&](FName MeshId, const FVector& LocalAt)
						{
							FTransform TXf = TreeFrame.Child(LocalAt * Scale).ToUE();
							TXf.SetScale3D(TXf.GetScale3D() * Scale);
							Add(Tile.Furniture, MeshId, TXf, WbWeather::ForPlaced(*TreeInfo, Spot));
						};
						AddTreeMesh(TreeInfo->Id, FVector::ZeroVector);
						for (const FWbAssetPart& Part : TreeInfo->Parts) { if (Part.Kind == TEXT("foliage") || Part.Kind == TEXT("blossom")) { AddTreeMesh(Part.Mesh, Part.At); } }
						++Tile.Trees;
					}
				}
				// The era's lamps on every other street tile's furniture spots (not on a country lane).
				const TArray<TSharedPtr<FJsonValue>>* Spots = nullptr;
				if (LampInfo && Surface != FName(TEXT("lane")) && ((T.X + T.Y) & 1) == 0 && Info->Sidecar.IsValid() && Info->Sidecar->TryGetArrayField(TEXT("furniture"), Spots))
				{
					for (const TSharedPtr<FJsonValue>& V : *Spots)
					{
						const TArray<TSharedPtr<FJsonValue>>& P = V->AsArray();
						if (P.Num() < 3) { continue; }
						const FVector Local(P[0]->AsNumber() * Width, P[1]->AsNumber(), 0.0);   // rail (the decades): on the narrowed footway
						const FVector World = Frame.Point(Local) + Origin;
						const double Ground = GroundAt(World.X, World.Y);
						// The spot's turn (0: facing -Y, the road) on top of the module's.
						const FWbRailFrame Spot = FWbRailFrame::Along(FVector(World.X, World.Y, Ground) - Origin, Frame.Y, FVector::UpVector).AboutZ(FMath::DegreesToRadians(P[2]->AsNumber()));
						Add(Tile.Furniture, LampInfo->Id, Spot.ToUE(), WbWeather::ForPlaced(*LampInfo, FVector(World.X, World.Y, Ground)));
						++Tile.Lamps;
					}
				}
			}
		}
		if (bRelaidNow) { MarkDirty(Tile); }   // and the chunks of its new pieces
		MissingCount += Tile.bMissing ? 1 : 0;
		LaidCount += Tile.Modules.Num();
		Narrowed += Tile.bNarrowed ? 1 : 0;
		Trees += Tile.Trees;
	}
	// Tiles whose road is gone.
	for (auto It = LaidTiles.CreateIterator(); It; ++It) { if (!Seen.Contains(It.Key())) { MarkDirty(It.Value()); It.RemoveCurrent(); ++Relaid; } }
	// Everything again the first time and when much has changed (a new era's surfaces or lamps); else the dirty chunks.
	const bool bAll = bFirst || Relaid * 4 > LaidTiles.Num();
	for (const TPair<FIntPoint, FLaidTile>& Pair : LaidTiles)
	{
		for (const FInst& I : Pair.Value.Modules)
		{
			if (!bAll && !DirtyModules.Contains(Modules.ChunkOf(I.Xf.GetLocation()))) { continue; }
			FWbRailBatch& B = Batches.FindOrAdd(I.Mesh);
			B.Transforms.Add(I.Xf);
			B.Custom.Append(I.Custom, WbWeather::NumFloats);
		}
		for (const FInst& I : Pair.Value.Furniture)
		{
			if (!bAll && !DirtyFurniture.Contains(Furniture.ChunkOf(I.Xf.GetLocation()))) { continue; }
			FWbRailBatch& B = Lamps.FindOrAdd(I.Mesh);
			B.Transforms.Add(I.Xf);
			B.Custom.Append(I.Custom, WbWeather::NumFloats);
		}
	}
	if (bAll || DirtyModules.Num() > 0) { Modules.Commit(Owner, Batches, WbWeather::NumFloats, true, nullptr, bAll ? nullptr : &DirtyModules); }
	if (bAll || DirtyFurniture.Num() > 0) { Furniture.Commit(Owner, Lamps, WbWeather::NumFloats, true, nullptr, bAll ? nullptr : &DirtyFurniture); }
	UE_LOG(LogWb, Display, TEXT("LogWb: roads: %d modules for %d, %d tiles laid anew (%d tiles without their module yet, %d straights narrowed to their street's width), %d lamps, %d street trees, %.1f ms"),
		LaidCount, Year, Relaid, MissingCount, Narrowed, Lamps.Contains(FName(Lamp)) ? Lamps[FName(Lamp)].Transforms.Num() : 0, Trees, (FPlatformTime::Seconds() - T0) * 1000.0);
}
