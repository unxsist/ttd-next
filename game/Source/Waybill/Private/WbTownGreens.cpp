#include "WbTownGreens.h"
#include "WbCommon.h"
#include "WbTune.h"

#include "Async/ParallelFor.h"

// parks item (2026-11-16). See WbTownGreens.h for what this is and why.

namespace
{
	constexpr int32 Margin = 28;          // tiles read round the cells worked out: a park, a plot, a field the town shut in is seen whole
	constexpr int32 OwnerReach = 8;       // tiles from a building its ground can reach (the core's yards reach 4)
	static const int32 DX4[4] = { 0, 1, 0, -1 }, DY4[4] = { 1, 0, -1, 0 };   // north, east, south, west

	uint32 Mix(uint32 A, uint32 B = 0x9E3779B9u)
	{
		uint32 H = A * 0x85EBCA6Bu + B * 0xC2B2AE35u + 0x27D4EB2Fu;
		H ^= H >> 15; H *= 0x2C1B3C6Du; H ^= H >> 12; H *= 0x297A2D39u; H ^= H >> 15;
		return H;
	}
	float Unit(uint32 H) { return float(H & 0xFFFFFF) / float(0x1000000); }
	float CompassOf(const FVector2D& D) { float B = float(FMath::RadiansToDegrees(FMath::Atan2(D.X, D.Y))); return B < 0.0f ? B + 360.0f : B; }

	bool IsNatural(uint8 K)
	{
		// Open country the town may have shut in: grass, meadow, pasture, the fields, heath, marsh, scrub, park, the later crops.
		return K <= 6 || K == 16 || K == 17 || K == 20 || K == 23 || (K >= 24 && K <= 27);
	}

	FName TreeFor(int32 Year, uint32 H, bool bWet, bool bFormal)
	{
		const float R = Unit(H);
		if (bWet && R < 0.5f) { return (H >> 24) & 1 ? FName(TEXT("tree_willow_a")) : FName(TEXT("tree_willow_b")); }
		if (bFormal)
		{
			if (R < 0.42f) { return (H >> 25) & 1 ? FName(TEXT("tree_lime_a")) : FName(TEXT("tree_lime_b")); }
			if (R < 0.64f) { return (H >> 25) % 3 == 0 ? FName(TEXT("tree_oak_b")) : FName(TEXT("tree_oak_a")); }
			if (R < 0.86f) { return FName(TEXT("tree_beech_a")); }
			if (Year >= 1950 && R < 0.95f) { return (H >> 25) & 1 ? FName(TEXT("tree_birch_a")) : FName(TEXT("tree_birch_b")); }
			return (H >> 25) & 1 ? FName(TEXT("tree_poplar_a")) : FName(TEXT("tree_lime_a"));
		}
		if (Year >= 1950 && R < 0.40f) { return (H >> 25) & 1 ? FName(TEXT("tree_birch_a")) : FName(TEXT("tree_birch_b")); }
		if (R < 0.70f) { return (H >> 25) & 1 ? FName(TEXT("tree_lime_a")) : FName(TEXT("tree_lime_b")); }
		if (R < 0.88f) { return FName(TEXT("tree_oak_a")); }
		return FName(TEXT("tree_poplar_b"));
	}

	int32 YearOfId(const FString& S)
	{
		for (int32 i = 0; i + 4 < S.Len(); ++i)
		{
			if (S[i] == TEXT('_') && FChar::IsDigit(S[i + 1]) && FChar::IsDigit(S[i + 2]) && FChar::IsDigit(S[i + 3]) && FChar::IsDigit(S[i + 4])) { return FCString::Atoi(*S.Mid(i + 1, 4)); }
		}
		return 1880;
	}
}

int32& FWbTownGreens::Year()
{
	static int32 Y = 1905;
	return Y;
}

bool FWbTownGreens::ToBuilding(const FWbMapObject& O, FBuilding& Out)
{
	if (O.FootW == 0 || O.FootH == 0) { return false; }
	const FString Id = (O.TypeId.IsNone() ? O.Asset : O.TypeId).ToString();
	if (Id.StartsWith(TEXT("bridge_")) || Id.StartsWith(TEXT("weir")) || Id.StartsWith(TEXT("prop_")) || Id.StartsWith(TEXT("wind_turbine"))) { return false; }
	const int32 Q = ((FMath::RoundToInt32(O.Bearing / 90.0f) % 4) + 4) % 4;   // the front: 0 north, 1 east, 2 south, 3 west
	const bool bTurned = Q == 1 || Q == 3;
	const int32 BW = bTurned ? O.FootH : O.FootW, BH = bTurned ? O.FootW : O.FootH;
	Out.X0 = FMath::RoundToInt32(O.Pos.X / 8.0 - BW * 0.5);
	Out.Y0 = FMath::RoundToInt32(O.Pos.Y / 8.0 - BH * 0.5);
	Out.X1 = Out.X0 + BW - 1;
	Out.Y1 = Out.Y0 + BH - 1;
	Out.Front = uint8(Q);
	Out.Year = YearOfId(Id);
	Out.SimId = O.SimId;
	Out.Hash = Mix(uint32(Out.X0) * 7919u + uint32(Out.Y0) * 104729u, uint32(BW * 16 + BH));
	Out.Asset = O.Asset;
	if (Id.Contains(TEXT("cottage")) || Id.Contains(TEXT("timber")) || Id.Contains(TEXT("smithy"))) { Out.Class = Cottage; }
	else if (Id.Contains(TEXT("terrace"))) { Out.Class = Terrace; }
	else if (Id.StartsWith(TEXT("house_"))) { Out.Class = House; }
	else if (Id.StartsWith(TEXT("flats_")) || Id.StartsWith(TEXT("tower_")) || Id.StartsWith(TEXT("block_"))) { Out.Class = Flats; }
	else if (Id.StartsWith(TEXT("civic_")) || Id.StartsWith(TEXT("school")) || Id.StartsWith(TEXT("library")) || Id.StartsWith(TEXT("church")) || Id.StartsWith(TEXT("chapel"))
		|| Id.StartsWith(TEXT("baths")) || Id.StartsWith(TEXT("police")) || Id.StartsWith(TEXT("town_hall"))) { Out.Class = Civic; }
	else { Out.Class = Other; }
	return true;
}

void FWbTownGreens::IndexBuilding(const FBuilding& B, bool bAdd)
{
	const int32 Slot = BuildingSlot.FindRef(B.SimId);
	const int32 GX0 = (B.X0 - OwnerReach) >> 3, GX1 = (B.X1 + OwnerReach) >> 3, GY0 = (B.Y0 - OwnerReach) >> 3, GY1 = (B.Y1 + OwnerReach) >> 3;
	for (int32 GY = GY0; GY <= GY1; ++GY)
	{
		for (int32 GX = GX0; GX <= GX1; ++GX)
		{
			if (GX < 0 || GY < 0 || GX >= CW || GY >= CH) { continue; }
			TArray<int32>& L = BuildingGrid.FindOrAdd(GY * CW + GX);
			if (bAdd) { L.Add(Slot); } else { L.Remove(Slot); }
		}
	}
}

void FWbTownGreens::OnBuildings(const TArray<FWbMapObject>& Added, const TArray<FWbMapObject>& Removed)
{
	for (const FWbMapObject& O : Removed)
	{
		if (const int32* Slot = BuildingSlot.Find(O.SimId))
		{
			IndexBuilding(Buildings[*Slot], false);
			Buildings[*Slot].SimId = 0;
			BuildingSlot.Remove(O.SimId);
		}
	}
	for (const FWbMapObject& O : Added)
	{
		FBuilding B;
		if (O.SimId == 0 || BuildingSlot.Contains(O.SimId) || !ToBuilding(O, B)) { continue; }
		int32 Slot = Buildings.IndexOfByPredicate([](const FBuilding& X) { return X.SimId == 0; });
		if (Slot == INDEX_NONE) { Slot = Buildings.Add(B); } else { Buildings[Slot] = B; }
		BuildingSlot.Add(B.SimId, Slot);
		IndexBuilding(B, true);
	}
}

void FWbTownGreens::Build(const FWbMapData& M, const TArray<uint8>& Yards)
{
	const double T0 = FPlatformTime::Seconds();
	W = M.W; H = M.H;
	CW = (W + CellTiles - 1) / CellTiles; CH = (H + CellTiles - 1) / CellTiles;
	Green.Init(0, W * H);
	Tag.Init(0, W * H);
	Buildings.Reset(); BuildingSlot.Reset(); BuildingGrid.Reset(); Cells.Reset(); BigParks.Reset();
	{
		FScopeLock Lock(&PathLock);
		CellPaths.Reset();
	}
	DressYear = Year();
	if (Yards.Num() != W * H) { return; }
	for (const FWbMapObject& O : M.Objects)
	{
		FBuilding B;
		if (O.SimId == 0 || BuildingSlot.Contains(O.SimId) || !ToBuilding(O, B)) { continue; }
		const int32 Slot = Buildings.Add(B);
		BuildingSlot.Add(B.SimId, Slot);
		IndexBuilding(B, true);
	}
	bLogParks = true;
	// The map in blocks of 32 x 32 cells (256 m), each worked out on its own (with its margin), on all cores.
	const int32 Block = 32;
	const int32 BX = (CW + Block - 1) / Block, BY = (CH + Block - 1) / Block;
	TArray<TMap<int32, FCellOut>> Outs;
	Outs.SetNum(BX * BY);
	ParallelFor(BX * BY, [&](int32 K)
	{
		const int32 IX = K % BX, IY = K / BX;
		WorkCells(M, Yards, IX * Block, IY * Block, FMath::Min(CW, (IX + 1) * Block) - 1, FMath::Min(CH, (IY + 1) * Block) - 1, Outs[K]);
	});
	bLogParks = false;
	int32 Items = 0, Paths = 0;
	for (TMap<int32, FCellOut>& O : Outs)
	{
		for (TPair<int32, FCellOut>& P : O)
		{
			Items += P.Value.Items.Num();
			Paths += P.Value.Paths.Num();
			if (P.Value.Paths.Num() > 0) { FScopeLock Lock(&PathLock); CellPaths.Add(P.Key, P.Value.Paths); }
			Cells.Add(P.Key, MoveTemp(P.Value));
		}
	}
	BigParks.Sort([](const FVector3d& A, const FVector3d& B) { return FMath::Abs(A.Z) > FMath::Abs(B.Z); });
	for (int32 I = 0; I < FMath::Min(150, BigParks.Num()); ++I)
	{
		UE_LOG(LogWb, Display, TEXT("LogWb: greens: a %s of %d tiles at %.0f,%.0f"), BigParks[I].Z > 0 ? TEXT("park") : TEXT("estate green"), int32(FMath::Abs(BigParks[I].Z)), BigParks[I].X, BigParks[I].Y);
	}
	int32 Kinds[5] = { 0, 0, 0, 0, 0 };
	for (const uint8 G : Green) { ++Kinds[FMath::Min<int32>(G, 4)]; }
	UE_LOG(LogWb, Display, TEXT("LogWb: greens: %d buildings; tiles: %d park, %d estate green, %d lawn, %d garden; %d things placed, %d path pieces, %d cells, year %d, %.0f ms"),
		Buildings.Num(), Kinds[Park], Kinds[Estate], Kinds[Lawn], Kinds[Garden], Items, Paths, Cells.Num(), DressYear, (FPlatformTime::Seconds() - T0) * 1000.0);
}

void FWbTownGreens::AllItems(TArray<FWbMapObject>& Out) const
{
	for (const TPair<int32, FCellOut>& P : Cells) { Out.Append(P.Value.Items); }
}

int32 FWbTownGreens::NumItems() const
{
	int32 N = 0;
	for (const TPair<int32, FCellOut>& P : Cells) { N += P.Value.Items.Num(); }
	return N;
}

void FWbTownGreens::PathsIn(const FBox2D& Box, TArray<FWbGreenPath>& Out) const
{
	FScopeLock Lock(&PathLock);
	const int32 CX0 = FMath::Max(0, FMath::FloorToInt32(Box.Min.X / 64.0) - 1), CX1 = FMath::Min(CW - 1, FMath::FloorToInt32(Box.Max.X / 64.0) + 1);
	const int32 CY0 = FMath::Max(0, FMath::FloorToInt32(Box.Min.Y / 64.0) - 1), CY1 = FMath::Min(CH - 1, FMath::FloorToInt32(Box.Max.Y / 64.0) + 1);
	if ((CX1 - CX0 + 1) * (CY1 - CY0 + 1) > CellPaths.Num())
	{
		for (const TPair<int32, TArray<FWbGreenPath>>& P : CellPaths) { Out.Append(P.Value); }
		return;
	}
	for (int32 CY = CY0; CY <= CY1; ++CY)
	{
		for (int32 CX = CX0; CX <= CX1; ++CX)
		{
			if (const TArray<FWbGreenPath>* L = CellPaths.Find(CY * CW + CX)) { Out.Append(*L); }
		}
	}
}

bool FWbTownGreens::Update(const FWbMapData& M, const TArray<uint8>& Yards, const TArray<FIntRect>& Tiles, const FVector2D& Focus, double Reach, TArray<FWbMapObject>& OutAdded, TArray<FWbMapObject>& OutRemoved, TArray<FBox2D>& OutGround)
{
	// perf (night 5): a box per block of 4 x 4 cells, not one round all the blocks of a call: the terrain redoes every chunk
	// in the box, and blocks up to greens.reach_m apart made a box of kilometres (about 55 chunks a second rebuilt round a
	// still camera on the 2000 game).
	OutGround.Reset();
	TMap<int32, FBox2D> BlockGround;
	if (W != M.W || H != M.H || Yards.Num() != W * H) { return false; }
	if (Year() / 10 != DressYear / 10)
	{
		// a new decade: its railings, lamps and playgrounds, cell by cell over the next frames
		DressYear = Year();
		for (const TPair<int32, FCellOut>& P : Cells) { Pending.Add(P.Key); }
	}
	for (const FIntRect& R : Tiles)
	{
		// A building's yards reach 4 tiles and its plot up to 8; a park's paths run from its gates: a cell round that.
		const int32 CX0 = FMath::Max(0, (R.Min.X - OwnerReach) / CellTiles - 1), CX1 = FMath::Min(CW - 1, (R.Max.X + OwnerReach) / CellTiles + 1);
		const int32 CY0 = FMath::Max(0, (R.Min.Y - OwnerReach) / CellTiles - 1), CY1 = FMath::Min(CH - 1, (R.Max.Y + OwnerReach) / CellTiles + 1);
		for (int32 CY = CY0; CY <= CY1; ++CY) { for (int32 CX = CX0; CX <= CX1; ++CX) { Pending.Add(CY * CW + CX); } }
	}
	if (Pending.Num() == 0) { return false; }
	// Worked out in blocks of 4 x 4 cells (a block's cells share one reading of their surroundings), at most greens.blocks a call, and
	// only round the camera: a cell redressed hides its old things (AWbObjects keeps them, out of sight), so a town growing
	// far away waits until it is looked at, and is then redressed once however often it changed.
	TArray<int32> Blocks;
	// perf (night 5): blocks a call (greens.blocks, 2; it was 6): a call of 6 blocks was 6 to 15 ms in one frame on the 2000
	// game, about once a second while its towns grew. The game asks every 0.25 s, so a town is still redressed within seconds.
	const int32 MaxBlocks = FMath::Clamp(FMath::RoundToInt32(FWbTune::Get().F(TEXT("greens.blocks"), 2.0f)), 1, 64);
	{
		TSet<int32> Seen;
		const double R2 = Reach * Reach;
		for (const int32 C : Pending)
		{
			const FVector2D At((C % CW + 0.5) * 64.0, (C / CW + 0.5) * 64.0);
			if (FVector2D::DistSquared(At, Focus) > R2) { continue; }
			const int32 BK = ((C / CW) & ~3) * CW + ((C % CW) & ~3);
			if (!Seen.Contains(BK)) { Seen.Add(BK); Blocks.Add(BK); if (Blocks.Num() >= MaxBlocks) { break; } }
		}
	}
	if (Blocks.Num() == 0) { return false; }
	TMap<int32, FCellOut> Fresh;
	TArray<int32> Done;
	for (const int32 BK : Blocks)
	{
		const int32 BX0 = BK % CW, BY0 = BK / CW;
		for (int32 Y = BY0; Y < FMath::Min(CH, BY0 + 4); ++Y) { for (int32 X = BX0; X < FMath::Min(CW, BX0 + 4); ++X) { Done.Add(Y * CW + X); Pending.Remove(Y * CW + X); } }
		WorkCells(M, Yards, BX0, BY0, FMath::Min(CW, BX0 + 4) - 1, FMath::Min(CH, BY0 + 4) - 1, Fresh);
	}
	bool bChanged = false;
	for (const int32 C : Done)
	{
		FCellOut* Now = Fresh.Find(C);
		const FCellOut* Was = Cells.Find(C);
		const uint32 NowSig = Now ? Now->Sig : 0, WasSig = Was ? Was->Sig : 0;
		if (NowSig == WasSig) { continue; }
		bChanged = true;
		const FVector2D Centre((C % CW + 0.5) * 64.0, (C / CW + 0.5) * 64.0);
		if (Was && Was->Items.Num() > 0)
		{
			FWbMapObject Gone;
			Gone.SimId = SimIdBase + uint32(C);
			Gone.Pos = Centre;
			Gone.FootW = 8; Gone.FootH = 8;   // (AWbObjects::ApplyChanges looks this far round it)
			OutRemoved.Add(Gone);
		}
		if (Now)
		{
			OutAdded.Append(Now->Items);
			{
				FScopeLock Lock(&PathLock);
				if (Now->Paths.Num() > 0) { CellPaths.Add(C, Now->Paths); } else { CellPaths.Remove(C); }
			}
			Cells.Add(C, MoveTemp(*Now));
		}
		else
		{
			{ FScopeLock Lock(&PathLock); CellPaths.Remove(C); }
			Cells.Remove(C);
		}
		FBox2D& G = BlockGround.FindOrAdd(((C / CW) & ~3) * CW + ((C % CW) & ~3), FBox2D(ForceInit));
		G += FVector2D(Centre.X - 40.0, Centre.Y - 40.0);
		G += FVector2D(Centre.X + 40.0, Centre.Y + 40.0);
	}
	for (const TPair<int32, FBox2D>& G : BlockGround) { OutGround.Add(G.Value); }
	return bChanged;
}

void FWbTownGreens::WorkCells(const FWbMapData& M, const TArray<uint8>& Yards, int32 CX0, int32 CY0, int32 CX1, int32 CY1, TMap<int32, FCellOut>& Out)
{
	const int32 Yr = Year();
	// The tiles of the cells, and the window read round them.
	const int32 RX0 = CX0 * CellTiles, RY0 = CY0 * CellTiles, RX1 = FMath::Min(W - 1, (CX1 + 1) * CellTiles - 1), RY1 = FMath::Min(H - 1, (CY1 + 1) * CellTiles - 1);
	const int32 WX0 = FMath::Max(0, RX0 - Margin), WY0 = FMath::Max(0, RY0 - Margin), WX1 = FMath::Min(W - 1, RX1 + Margin), WY1 = FMath::Min(H - 1, RY1 + Margin);
	const int32 WW = WX1 - WX0 + 1, WH = WY1 - WY0 + 1;
	const auto In = [&](int32 X, int32 Y) { return X >= WX0 && Y >= WY0 && X <= WX1 && Y <= WY1; };
	const auto L = [&](int32 X, int32 Y) { return (Y - WY0) * WW + (X - WX0); };
	const auto InCells = [&](int32 X, int32 Y) { return X >= RX0 && Y >= RY0 && X <= RX1 && Y <= RY1; };
	const bool bBuildingMask = M.Building.Num() == W * H, bForest = M.ForestType.Num() == W * H, bStation = M.Station.Num() == W * H;

	// ---- What each tile is.
	enum : uint8 { TNone = 0, TOpenYard = 1, TStreet = 2, TBuilt = 3, TWater = 4, TNatural = 5, THard = 6 };
	TArray<uint8> What, Yd;
	What.SetNumZeroed(WW * WH);
	Yd.SetNumZeroed(WW * WH);
	for (int32 Y = WY0; Y <= WY1; ++Y)
	{
		for (int32 X = WX0; X <= WX1; ++X)
		{
			const int32 I = Y * W + X, K = L(X, Y);
			const uint8 G = M.Ground[I];
			const uint8 Yard = Yards[I];
			Yd[K] = Yard;
			uint8 T = TNone;
			if (M.WaterLevel[I] != FWbMapData::NoWater || G == uint8(EWbGround::Water)) { T = TWater; }
			else if (bBuildingMask && M.Building[I]) { T = TBuilt; }
			else if (G == uint8(EWbGround::RoadCobble) || G == uint8(EWbGround::LaneDirt)) { T = TStreet; }
			else if (bStation && M.Station[I]) { T = THard; }
			else if (Yard == 1 || Yard == 4) { T = (bForest && M.ForestType[I] != 0) ? THard : TOpenYard; }
			else if (Yard == 2 || Yard == 3) { T = THard; }
			else if ((G == uint8(EWbGround::Garden) || G == 22) && !M.Flat[I] && !(bForest && M.ForestType[I] != 0)) { T = TOpenYard; Yd[K] = 4; }   // the region's own gardens and allotments, beyond the yards
			else if (G == uint8(EWbGround::Paving) && !M.Flat[I]) { T = TStreet; }   // a square
			else if (M.Flat[I]) { T = THard; }   // track, a yard of gravel or setts
			else if (IsNatural(G) && !(bForest && M.ForestType[I] != 0)) { T = TNatural; }
			else { T = THard; }
			What[K] = T;
		}
	}

	// ---- Owners: the nearest building (Chebyshev), ties to the one further south, then west (as the core's yards).
	TArray<int32> Bs;   // building slots that can reach the window
	{
		TSet<int32> Seen;
		for (int32 GY = (WY0 - OwnerReach) >> 3; GY <= (WY1 + OwnerReach) >> 3; ++GY)
		{
			for (int32 GX = (WX0 - OwnerReach) >> 3; GX <= (WX1 + OwnerReach) >> 3; ++GX)
			{
				if (const TArray<int32>* List = BuildingGrid.Find(GY * CW + GX)) { for (const int32 S : *List) { if (!Seen.Contains(S)) { Seen.Add(S); Bs.Add(S); } } }
			}
		}
		Bs.Sort();
	}
	TArray<int32> Own;
	TArray<uint8> Dist;
	Own.Init(-1, WW * WH);
	Dist.Init(255, WW * WH);
	const auto Better = [&](int32 A, int32 B)
	{
		if (B < 0) { return true; }
		const FBuilding& BA = Buildings[A];
		const FBuilding& BB = Buildings[B];
		return BA.Y0 < BB.Y0 || (BA.Y0 == BB.Y0 && BA.X0 < BB.X0);
	};
	for (const int32 S : Bs)
	{
		const FBuilding& B = Buildings[S];
		if (B.SimId == 0) { continue; }
		for (int32 Y = FMath::Max(B.Y0, WY0); Y <= FMath::Min(B.Y1, WY1); ++Y)
		{
			for (int32 X = FMath::Max(B.X0, WX0); X <= FMath::Min(B.X1, WX1); ++X)
			{
				const int32 K = L(X, Y);
				if (Dist[K] != 0 || Better(S, Own[K])) { Dist[K] = 0; Own[K] = Own[K] < 0 || Better(S, Own[K]) ? S : Own[K]; }
			}
		}
	}
	for (int32 D = 1; D <= OwnerReach; ++D)
	{
		for (int32 Y = WY0; Y <= WY1; ++Y)
		{
			for (int32 X = WX0; X <= WX1; ++X)
			{
				const int32 K = L(X, Y);
				if (Dist[K] != D - 1) { continue; }
				for (int32 NY = Y - 1; NY <= Y + 1; ++NY)
				{
					for (int32 NX = X - 1; NX <= X + 1; ++NX)
					{
						if (!In(NX, NY)) { continue; }
						const int32 NK = L(NX, NY);
						if (Dist[NK] < D) { continue; }
						if (Dist[NK] > D) { Dist[NK] = uint8(D); Own[NK] = Own[K]; }
						else if (Better(Own[K], Own[NK])) { Own[NK] = Own[K]; }
					}
				}
			}
		}
	}

	// ---- Lawns and gardens. Open country the town shuts in on three sides is a lawn too.
	TArray<uint8> Kind;   // EGreen, before parks are found: Lawn or Garden
	Kind.SetNumZeroed(WW * WH);
	for (int32 Y = WY0; Y <= WY1; ++Y)
	{
		for (int32 X = WX0; X <= WX1; ++X)
		{
			const int32 K = L(X, Y);
			if (What[K] == TOpenYard)
			{
				Kind[K] = Yd[K] == 4 ? uint8(Garden) : uint8(Lawn);
				// behind the shops, pubs and works of the old town: their back yards and gardens, not a lawn
				if (Kind[K] == Lawn && Own[K] >= 0)
				{
					const FBuilding& B = Buildings[Own[K]];
					const int32 Bk = (B.Front + 2) & 3;
					const bool bBehind = Bk == 0 ? Y > B.Y1 : Bk == 1 ? X > B.X1 : Bk == 2 ? Y < B.Y0 : X < B.X0;
					if (B.Class == Other && B.Year < 1950 && bBehind) { Kind[K] = Garden; }
				}
				continue;
			}
			if (What[K] != TNatural) { continue; }
			// near the houses: shut in on three sides within 12 tiles; further in (a field the town grew round): on all four within 24
			const bool bNear = Dist[K] <= OwnerReach;
			const int32 Reach = bNear ? 12 : 24;
			int32 Shut = 0;
			for (int32 E = 0; E < 4; ++E)
			{
				for (int32 S = 1; S <= Reach; ++S)
				{
					const int32 QX = X + DX4[E] * S, QY = Y + DY4[E] * S;
					if (!In(QX, QY)) { break; }
					const uint8 T = What[L(QX, QY)];
					if (T == TBuilt || T == TOpenYard || T == TStreet) { ++Shut; break; }
					if (T == TWater) { break; }
				}
			}
			if (Shut >= (bNear ? 3 : 4)) { Kind[K] = Lawn; }
		}
	}
	const auto IsLawn = [&](int32 X, int32 Y) { return In(X, Y) && Kind[L(X, Y)] == Lawn; };

	// ---- Back gardens: each building's plot runs straight back from it, as wide as it is, up to five tiles (a strip; the
	// nearest building alone made plots that stepped round each other, a maze of fences along a diagonal street). What no
	// strip reaches: a small piece goes to the plot it touches most, a larger piece of a block's middle is allotments.
	TArray<int32> Plot;   // building slot, or AllotBase - n for the n-th allotment ground, or -1
	TArray<FIntPoint> AllotFirst;
	constexpr int32 AllotBase = -2;
	Plot.Init(-1, WW * WH);
	{
		TArray<uint8> PDepth;
		PDepth.Init(255, WW * WH);
		for (int32 D = 1; D <= 5; ++D)
		{
			for (const int32 S : Bs)
			{
				const FBuilding& B = Buildings[S];
				if (B.SimId == 0) { continue; }
				const int32 BackE = (B.Front + 2) & 3;
				const bool bNS = BackE == 0 || BackE == 2;
				const int32 N0 = bNS ? B.X0 : B.Y0, N1 = bNS ? B.X1 : B.Y1;
				for (int32 C = N0; C <= N1; ++C)
				{
					const int32 X = bNS ? C : (BackE == 1 ? B.X1 + D : B.X0 - D);
					const int32 Y = bNS ? (BackE == 0 ? B.Y1 + D : B.Y0 - D) : C;
					if (!In(X, Y)) { continue; }
					const int32 K = L(X, Y);
					if (Kind[K] != Garden) { continue; }
					if (D > 1)
					{
						const int32 PX = X - DX4[BackE], PY = Y - DY4[BackE];
						if (!In(PX, PY) || Plot[L(PX, PY)] != S) { continue; }
					}
					if (Plot[K] < 0 || (PDepth[K] == D && Better(S, Plot[K]))) { Plot[K] = S; PDepth[K] = uint8(D); }
				}
			}
		}
		// what no strip reached
		TArray<int32> Comp, Stack;
		Comp.Init(-1, WW * WH);
		int32 Allots = 0;
		for (int32 K0 = 0; K0 < WW * WH; ++K0)
		{
			if (Kind[K0] != Garden || Plot[K0] >= 0 || Comp[K0] >= 0) { continue; }
			TArray<int32> Tiles;
			Stack.Reset();
			Stack.Add(K0);
			Comp[K0] = K0;
			while (Stack.Num() > 0)
			{
				const int32 K = Stack.Pop(EAllowShrinking::No);
				Tiles.Add(K);
				const int32 TX = WX0 + K % WW, TY = WY0 + K / WW;
				for (int32 E = 0; E < 4; ++E)
				{
					const int32 NX = TX + DX4[E], NY = TY + DY4[E];
					if (!In(NX, NY)) { continue; }
					const int32 NK = L(NX, NY);
					if (Kind[NK] == Garden && Plot[NK] < 0 && Comp[NK] < 0) { Comp[NK] = K0; Stack.Add(NK); }
				}
			}
			if (Tiles.Num() >= 6 && Yr >= 1890)
			{
				const int32 Id = AllotBase - Allots++;
				for (const int32 K : Tiles) { Plot[K] = Id; }
				AllotFirst.Add(FIntPoint(WX0 + K0 % WW, WY0 + K0 / WW));   // its first tile (south-west): the same in every window
			}
		}
		for (int32 Pass = 0; Pass < 4; ++Pass)
		{
			for (int32 K = 0; K < WW * WH; ++K)
			{
				if (Kind[K] != Garden || Plot[K] != -1) { continue; }
				const int32 TX = WX0 + K % WW, TY = WY0 + K / WW;
				int32 Best = -1, BestN = 0;
				for (int32 E = 0; E < 4; ++E)
				{
					const int32 NX = TX + DX4[E], NY = TY + DY4[E];
					if (!In(NX, NY)) { continue; }
					const int32 Q = Plot[L(NX, NY)];
					if (Q < 0) { continue; }
					int32 Nn = 0;
					for (int32 E2 = 0; E2 < 4; ++E2) { const int32 MX = TX + DX4[E2], MY = TY + DY4[E2]; Nn += In(MX, MY) && Plot[L(MX, MY)] == Q ? 1 : 0; }
					if (Nn > BestN || (Nn == BestN && Best >= 0 && Better(Q, Best))) { Best = Q; BestN = Nn; }
				}
				if (Best >= 0) { Plot[K] = Best; }
			}
		}
		for (int32 K = 0; K < WW * WH; ++K) { if (Kind[K] == Garden && Plot[K] == -1) { Plot[K] = Own[K]; } }
	}
	const auto AllotHash = [&](int32 Id) { const FIntPoint F = AllotFirst[AllotBase - Id]; return Mix(uint32(F.X) * 2654435761u, uint32(F.Y) + 991u); };

	// ---- Parks: lawn three tiles wide (and the lawn within a tile of that), twelve tiles at least.
	TArray<uint8> Core, Cand;
	Core.SetNumZeroed(WW * WH);
	Cand.SetNumZeroed(WW * WH);
	for (int32 Y = WY0; Y <= WY1; ++Y)
	{
		for (int32 X = WX0; X <= WX1; ++X)
		{
			bool bAll = IsLawn(X, Y);
			for (int32 NY = Y - 1; NY <= Y + 1 && bAll; ++NY) { for (int32 NX = X - 1; NX <= X + 1 && bAll; ++NX) { bAll = IsLawn(NX, NY); } }
			Core[L(X, Y)] = bAll ? 1 : 0;
		}
	}
	for (int32 Y = WY0; Y <= WY1; ++Y)
	{
		for (int32 X = WX0; X <= WX1; ++X)
		{
			if (!IsLawn(X, Y)) { continue; }
			bool bNear = false;
			for (int32 NY = Y - 1; NY <= Y + 1 && !bNear; ++NY) { for (int32 NX = X - 1; NX <= X + 1 && !bNear; ++NX) { bNear = In(NX, NY) && Core[L(NX, NY)]; } }
			Cand[L(X, Y)] = bNear ? 1 : 0;
		}
	}
	struct FComp { TArray<int32> Tiles; uint8 Kind = Park; uint32 Hash = 0; int32 MinX = 0, MinY = 0; };
	TArray<FComp> Comps;
	TArray<int32> CompOf;
	CompOf.Init(-1, WW * WH);
	{
		TArray<int32> Stack;
		for (int32 Y = WY0; Y <= WY1; ++Y)
		{
			for (int32 X = WX0; X <= WX1; ++X)
			{
				const int32 K0 = L(X, Y);
				if (!Cand[K0] || CompOf[K0] >= 0) { continue; }
				FComp C;
				const int32 Id = Comps.Num();
				Stack.Reset();
				Stack.Add(K0);
				CompOf[K0] = Id;
				C.MinX = X; C.MinY = Y;
				while (Stack.Num() > 0)
				{
					const int32 K = Stack.Pop(EAllowShrinking::No);
					C.Tiles.Add(K);
					const int32 TX = WX0 + K % WW, TY = WY0 + K / WW;
					for (int32 E = 0; E < 4; ++E)
					{
						const int32 NX = TX + DX4[E], NY = TY + DY4[E];
						if (!In(NX, NY)) { continue; }
						const int32 NK = L(NX, NY);
						if (Cand[NK] && CompOf[NK] < 0) { CompOf[NK] = Id; Stack.Add(NK); }
					}
				}
				C.Tiles.Sort();
				const int32 First = C.Tiles[0];
				C.MinX = WX0 + First % WW; C.MinY = WY0 + First / WW;
				C.Hash = Mix(uint32(C.MinX) * 92821u + uint32(C.MinY), 77u);
				int32 FlatsOwned = 0;
				for (const int32 K : C.Tiles) { if (Own[K] >= 0 && Buildings[Own[K]].Class == Flats) { ++FlatsOwned; } }
				C.Kind = FlatsOwned * 2 > C.Tiles.Num() ? uint8(Estate) : uint8(Park);
				Comps.Add(MoveTemp(C));
			}
		}
	}
	for (FComp& C : Comps)
	{
		if (C.Tiles.Num() < 12) { for (const int32 K : C.Tiles) { CompOf[K] = -1; } C.Tiles.Reset(); continue; }
		for (const int32 K : C.Tiles) { Kind[K] = C.Kind; }
		if (bLogParks && InCells(C.MinX, C.MinY) && C.Tiles.Num() >= 30)
		{
			FVector2D Sum(0, 0);
			for (const int32 K : C.Tiles) { Sum += FVector2D((WX0 + K % WW) * 8.0 + 4.0, (WY0 + K / WW) * 8.0 + 4.0); }
			FScopeLock Lock(&PathLock);
			BigParks.Add(FVector3d(Sum.X / C.Tiles.Num(), Sum.Y / C.Tiles.Num(), double(C.Tiles.Num() * (C.Kind == Park ? 1 : -1))));
		}
	}

	// ---- What the ground shows (Green, Tag) for the cells' own tiles.
	const uint8 Surface = Yr < 1925 ? 0 : (Yr < 2025 ? 1 : 2);
	for (int32 Y = RY0; Y <= RY1; ++Y)
	{
		for (int32 X = RX0; X <= RX1; ++X)
		{
			const int32 K = L(X, Y), I = Y * W + X;
			Green[I] = Kind[K];
			uint8 T = 0;
			if (Kind[K] == Garden && Plot[K] >= 0) { T = uint8((Buildings[Plot[K]].Hash >> 8) | 1u); }
			else if (Kind[K] == Garden && Plot[K] <= AllotBase) { T = 8; }   // (wb_ground.py: a plot of vegetables)
			else if (Kind[K] == Park || Kind[K] == Estate)
			{
				const FComp& C = Comps[CompOf[K]];
				T = uint8((Kind[K] == Estate ? 1 : Surface) | ((C.Hash & 0x3Fu) << 2));
			}
			Tag[I] = T;
		}
	}

	// ---- Dressing.
	const auto CellOf = [&](int32 X, int32 Y) { return (Y / CellTiles) * CW + (X / CellTiles); };
	const auto Place = [&](int32 TX, int32 TY, FName Asset, const FVector2D& Pos, float Bearing, uint32 Seed, float Scale = 1.0f)
	{
		if (!InCells(TX, TY)) { return; }
		const int32 C = CellOf(TX, TY);
		FWbMapObject O;
		O.Asset = Asset;
		O.Pos = Pos;
		O.Bearing = FMath::Fmod(Bearing + 360.0f, 360.0f);
		O.Seed = Seed;
		O.Scale = Scale;
		O.SimId = SimIdBase + uint32(C);
		FCellOut& Cell = Out.FindOrAdd(C);
		Cell.Items.Add(O);
		Cell.Sig = Mix(Cell.Sig ^ GetTypeHash(Asset), uint32(FMath::RoundToInt32(Pos.X * 10.0)) * 31u + uint32(FMath::RoundToInt32(Pos.Y * 10.0)) + uint32(Bearing));
	};
	const auto Centre = [](int32 X, int32 Y) { return FVector2D(X * 8.0 + 4.0, Y * 8.0 + 4.0); };
	const auto TileAt = [](const FVector2D& P) { return FIntPoint(FMath::FloorToInt32(P.X / 8.0), FMath::FloorToInt32(P.Y / 8.0)); };
	const auto NearWater = [&](int32 X, int32 Y)
	{
		for (int32 NY = Y - 2; NY <= Y + 2; ++NY) { for (int32 NX = X - 2; NX <= X + 2; ++NX) { if (In(NX, NY) && What[L(NX, NY)] == TWater) { return true; } } }
		return false;
	};

	// Boundaries on tile edges: what stands between a tile and its neighbour, and which side puts it up.
	struct FEdge { FName Asset; int32 Rank = 0; bool bAlongY = false; };
	const FName Fence(TEXT("prop_garden_fence_8m")), Brick(TEXT("prop_village_wall_brick_8m")), Stone(TEXT("prop_village_wall_stone_8m")), Picket(TEXT("prop_village_fence_picket_8m"));
	const FName Hedge(TEXT("hedge_8m_a")), HedgeB(TEXT("hedge_8m_b")), Railing(TEXT("prop_park_railing_8m")), Dwarf(TEXT("prop_park_wall_8m"));
	const auto BuildingOf = [&](int32 K) -> const FBuilding* { return Own[K] >= 0 ? &Buildings[Own[K]] : nullptr; };
	const auto Divider = [&](const FBuilding& B, uint32 Hh) -> FEdge
	{
		const int32 Yb = FMath::Min(B.Year, Yr);
		if (Yb < 1919) { return { B.Class == Cottage ? Stone : Brick, 3, false }; }
		if (Hh % 10 == 0) { return { Hedge, 3, true }; }
		return { Fence, 3, false };
	};
	const auto StreetSide = [&](const FBuilding& B, uint32 Hh) -> FEdge
	{
		const int32 Yb = FMath::Min(B.Year, Yr);
		if (Yb < 1940) { return { B.Class == Cottage ? (Hh % 2 ? Stone : Picket) : Brick, 4, false }; }
		const uint32 R = Hh % 10;
		if (R < 4) { return { Fence, 4, false }; }
		if (R < 7) { return { Hedge, 4, true }; }
		return { Brick, 4, false };
	};
	const auto FrontSide = [&](const FBuilding& B, uint32 Hh) -> FEdge
	{
		const int32 Yb = FMath::Min(B.Year, Yr);
		if (Yb < 1940) { return { B.Class == Cottage ? (Hh % 2 ? Stone : Picket) : Brick, 4, false }; }
		if (Yb < 1980) { return Hh % 10 < 3 ? FEdge{ Brick, 4, false } : FEdge{}; }   // open-plan fronts
		return Hh % 10 < 4 ? FEdge{ Brick, 4, false } : FEdge{};
	};
	const auto ParkSide = [&](uint32 Hh) -> FEdge
	{
		if (Yr < 1940) { return { Railing, 5, false }; }
		if (Yr < 1960) { return { Dwarf, 5, false }; }
		if (Yr < 1990) { return Hh % 2 ? FEdge{ Dwarf, 5, false } : FEdge{ HedgeB, 5, true }; }
		return Hh % 2 ? FEdge{ Railing, 5, false } : FEdge{ HedgeB, 5, true };
	};
	const auto IsHouse = [](const FBuilding* B) { return B && (B->Class == House || B->Class == Cottage || B->Class == Terrace); };
	const auto EdgeFor = [&](int32 X, int32 Y, int32 E) -> FEdge
	{
		const int32 NX = X + DX4[E], NY = Y + DY4[E];
		if (!In(X, Y) || !In(NX, NY)) { return {}; }
		const int32 K = L(X, Y), NK = L(NX, NY);
		const uint8 A = Kind[K], B = Kind[NK], NT = What[NK];
		const uint32 Hh = Mix(uint32(X * 2 + (E & 1)) * 31337u + uint32(Y * 2 + (E >> 1)), 5u);
		const FBuilding* Ob = BuildingOf(K);
		const FBuilding* Nb = BuildingOf(NK);
		if (A == Garden)
		{
			const int32 Pk = Plot[K];
			const FBuilding* Pb = Pk >= 0 ? &Buildings[Pk] : nullptr;
			if (B == Garden)
			{
				if (Plot[NK] == Pk) { return {}; }
				return Pb ? Divider(*Pb, Mix(Pb->Hash ^ (Plot[NK] >= 0 ? Buildings[Plot[NK]].Hash : 0u))) : FEdge{};   // (allotments: the plot's fence)
			}
			if (NT == TStreet) { return Pb ? StreetSide(*Pb, Pb->Hash) : FEdge{ Hedge, 4, true }; }
			if (B == Lawn || B == Park || B == Estate) { return Pb ? Divider(*Pb, Pb->Hash) : FEdge{ Hedge, 3, true }; }
			if (NT == TNatural) { return { Hedge, 2, true }; }
			if (NT == THard && Yd[NK] >= 2) { return { Fence, 3, false }; }
			return {};
		}
		if (A == Park)
		{
			const uint8 GN = M.Ground[NY * W + NX];
			if (NT == TStreet || (NT == THard && (GN == uint8(EWbGround::Paving) || GN == uint8(EWbGround::Gravel) || Yd[NK] == 2))) { return ParkSide(Comps[CompOf[K]].Hash); }
			if (NT == TNatural && B == None) { return { Hedge, 2, true }; }
			return {};
		}
		if (A == Lawn && IsHouse(Ob))
		{
			if (NT == TStreet) { return FrontSide(*Ob, Ob->Hash); }
			if (B == Lawn && IsHouse(Nb) && Own[NK] != Own[K] && FMath::Min(Ob->Year, Yr) < 1940) { FEdge F = FrontSide(*Ob, Ob->Hash); F.Rank = 1; return F; }
			return {};
		}
		return {};
	};

	// Park paths first: the gates leave gaps in the railings.
	TSet<int64> Gates;   // tile index * 4 + edge
	const auto GateKey = [&](int32 X, int32 Y, int32 E) { return (int64(Y) * W + X) * 4 + E; };
	for (int32 CI = 0; CI < Comps.Num(); ++CI)
	{
		FComp& C = Comps[CI];
		if (C.Tiles.Num() == 0) { continue; }
		const bool bFormal = C.Kind == Park;
		// Does this park show in the cells? (its tiles, or what stands at its edge)
		bool bTouches = false;
		for (const int32 K : C.Tiles)
		{
			const int32 X = WX0 + K % WW, Y = WY0 + K / WW;
			if (X >= RX0 - 2 && X <= RX1 + 2 && Y >= RY0 - 2 && Y <= RY1 + 2) { bTouches = true; break; }
		}
		if (!bTouches) { continue; }
		const auto InComp = [&](const FVector2D& P)
		{
			const FIntPoint T = TileAt(P);
			return In(T.X, T.Y) && CompOf[L(T.X, T.Y)] == CI;
		};
		// The middle: the tile nearest the centroid.
		FVector2D Sum(0, 0);
		for (const int32 K : C.Tiles) { Sum += Centre(WX0 + K % WW, WY0 + K / WW); }
		const FVector2D Mid = Sum / double(C.Tiles.Num());
		int32 HubK = C.Tiles[0];
		double HubD = 1e18;
		for (const int32 K : C.Tiles)
		{
			const double D = FVector2D::DistSquared(Centre(WX0 + K % WW, WY0 + K / WW), Mid);
			// a middle well inside (all eight round it in the park) if there is one
			const double Pen = Core[K] ? 0.0 : 1e6;
			if (D + Pen < HubD) { HubD = D + Pen; HubK = K; }
		}
		const int32 HX = WX0 + HubK % WW, HY = WY0 + HubK / WW;
		const FVector2D Hub = Centre(HX, HY);
		// The gates: on each side the park meets a street, the edge nearest the middle of that side's frontage.
		struct FGate { int32 X, Y, E; FVector2D At; };
		TArray<FGate> Sides[4];
		for (const int32 K : C.Tiles)
		{
			const int32 X = WX0 + K % WW, Y = WY0 + K / WW;
			for (int32 E = 0; E < 4; ++E)
			{
				const int32 NX = X + DX4[E], NY = Y + DY4[E];
				if (!In(NX, NY)) { continue; }
				const int32 NK = L(NX, NY);
				const uint8 GN = M.Ground[NY * W + NX];
				// a gate onto a street, or onto a square or yard of setts, flags or gravel (not a building's)
				const bool bWay = What[NK] == TStreet || (What[NK] == THard && (GN == uint8(EWbGround::Paving) || GN == uint8(EWbGround::Gravel) || Yd[NK] == 2));
				if (bWay) { Sides[E].Add({ X, Y, E, Centre(X, Y) + FVector2D(DX4[E], DY4[E]) * 4.0 }); }
			}
		}
		TArray<FGate> Entries;
		for (int32 E = 0; E < 4; ++E)
		{
			if (Sides[E].Num() == 0) { continue; }
			FVector2D S(0, 0);
			for (const FGate& G : Sides[E]) { S += G.At; }
			S /= double(Sides[E].Num());
			const FGate* Best = nullptr;
			double BD = 1e18;
			for (const FGate& G : Sides[E]) { const double D = FVector2D::DistSquared(G.At, S); if (D < BD) { BD = D; Best = &G; } }
			bool bFar = true;
			for (const FGate& G : Entries) { bFar &= FVector2D::Distance(G.At, Best->At) > 20.0; }
			if (bFar) { Entries.Add(*Best); }
		}
		if (!bFormal && Entries.Num() > 2)
		{
			// an estate green has one path across, between its two gates furthest apart
			int32 A0 = 0, B0 = 1;
			double FD = -1.0;
			for (int32 A = 0; A < Entries.Num(); ++A) { for (int32 B = A + 1; B < Entries.Num(); ++B) { const double D = FVector2D::Distance(Entries[A].At, Entries[B].At); if (D > FD) { FD = D; A0 = A; B0 = B; } } }
			Entries = { Entries[A0], Entries[B0] };
		}
		if (!bFormal && C.Tiles.Num() < 16) { Entries.Reset(); }   // (one gate: a path in to the middle, where the playground is)
		const float Half = bFormal ? 1.25f : 0.9f;
		// The feature in the middle, by era and size.
		bool bAll5 = true;
		for (int32 NY = HY - 2; NY <= HY + 2 && bAll5; ++NY) { for (int32 NX = HX - 2; NX <= HX + 2 && bAll5; ++NX) { bAll5 = In(NX, NY) && CompOf[L(NX, NY)] == CI; } }
		const bool bBandstand = bFormal && bAll5 && C.Tiles.Num() >= 40 && Yr >= 1880 && Yr <= 1970;
		const double Ring = bBandstand ? 12.5 : (bFormal ? 4.6 : 0.0);
		TArray<TArray<FVector2D>> Lines;
		const auto Clear = [&](const FVector2D& P, double Side)
		{
			// the point and the path's width round it in the park (or the gate's street)
			for (int32 S = 0; S < 5; ++S)
			{
				const double A = S * UE_TWO_PI / 5.0;
				if (!InComp(P + FVector2D(FMath::Cos(A), FMath::Sin(A)) * Side)) { return false; }
			}
			return InComp(P);
		};
		for (const FGate& G : Entries)
		{
			const FVector2D Into(DX4[G.E], DY4[G.E]);
			const FVector2D Start = G.At - Into * 0.0;            // on the park's edge
			const FVector2D Inner = G.At - Into * 6.0;            // straight in through the gate first
			TArray<FVector2D> Pts;
			// Direct, with a gentle bend.
			const FVector2D End = Hub;
			const FVector2D Dir = (End - Inner);
			const double Len = Dir.Size();
			bool bOk = Len > 1.0;
			const FVector2D Perp = Len > 1.0 ? FVector2D(-Dir.Y, Dir.X) / Len : FVector2D(0, 0);
			const double Bow = (Unit(Mix(C.Hash, uint32(G.E))) - 0.5) * 0.30 * Len;
			TArray<FVector2D> Curve;
			const int32 Steps = FMath::Max(2, FMath::CeilToInt32(Len / 3.0));
			for (int32 S = 0; S <= Steps && bOk; ++S)
			{
				const double T = double(S) / Steps;
				const FVector2D P = Inner + Dir * T + Perp * (Bow * 4.0 * T * (1.0 - T));
				if (T > 0.0 && T < 1.0 && !Clear(P, Half + 0.6)) { bOk = false; }
				Curve.Add(P);
			}
			if (!bOk)
			{
				// Along the park's tiles: the shortest way, pulled straight where it can see further.
				TArray<int32> Prev;
				Prev.Init(-2, C.Tiles.Num());
				TMap<int32, int32> Index;
				for (int32 T = 0; T < C.Tiles.Num(); ++T) { Index.Add(C.Tiles[T], T); }
				const int32 From = Index.FindRef(L(G.X, G.Y)), To = Index.FindRef(HubK);
				TArray<int32> Queue;
				Queue.Add(From);
				Prev[From] = -1;
				for (int32 Q = 0; Q < Queue.Num() && Prev[To] == -2; ++Q)
				{
					const int32 K = C.Tiles[Queue[Q]];
					const int32 X = WX0 + K % WW, Y = WY0 + K / WW;
					for (int32 E = 0; E < 4; ++E)
					{
						const int32 NX = X + DX4[E], NY = Y + DY4[E];
						if (!In(NX, NY)) { continue; }
						const int32* NI = Index.Find(L(NX, NY));
						if (NI && Prev[*NI] == -2) { Prev[*NI] = Queue[Q]; Queue.Add(*NI); }
					}
				}
				if (Prev[To] == -2) { continue; }
				TArray<FVector2D> Grid;
				for (int32 T = To; T >= 0; T = Prev[T]) { const int32 K = C.Tiles[T]; Grid.Insert(Centre(WX0 + K % WW, WY0 + K / WW), 0); }
				Grid[0] = Start;
				Curve.Reset();
				Curve.Add(Grid[0]);
				int32 At = 0;
				while (At < Grid.Num() - 1)
				{
					int32 Next = At + 1;
					for (int32 Q = Grid.Num() - 1; Q > At + 1; --Q)
					{
						bool bSee = true;
						const int32 N = FMath::CeilToInt32(FVector2D::Distance(Grid[At], Grid[Q]) / 1.5);
						for (int32 S = 1; S < N && bSee; ++S) { bSee = Clear(FMath::Lerp(Grid[At], Grid[Q], double(S) / N), Half + 0.4); }
						if (bSee) { Next = Q; break; }
					}
					Curve.Add(Grid[Next]);
					At = Next;
				}
				// soften the corners once
				if (Curve.Num() > 2)
				{
					TArray<FVector2D> Soft;
					Soft.Add(Curve[0]);
					for (int32 S = 0; S + 1 < Curve.Num(); ++S)
					{
						const FVector2D Q1 = FMath::Lerp(Curve[S], Curve[S + 1], 0.25), Q2 = FMath::Lerp(Curve[S], Curve[S + 1], 0.75);
						if (S > 0) { Soft.Add(Q1); }
						if (S + 1 < Curve.Num() - 1) { Soft.Add(Q2); }
					}
					Soft.Add(Curve.Last());
					bool bSoftOk = true;
					for (const FVector2D& P : Soft) { bSoftOk &= InComp(P); }
					if (bSoftOk) { Curve = Soft; }
				}
				Pts = Curve;
			}
			else
			{
				Pts.Add(Start);
				Pts.Append(Curve);
			}
			// Stop at the ring round the middle.
			if (Ring > 0.0)
			{
				while (Pts.Num() > 1 && FVector2D::Distance(Pts.Last(), Hub) < Ring)
				{
					const FVector2D A = Pts[Pts.Num() - 2], B = Pts.Last();
					if (FVector2D::Distance(A, Hub) >= Ring)
					{
						// cut at the ring
						double Lo = 0.0, Hi = 1.0;
						for (int32 It = 0; It < 20; ++It) { const double Mi = 0.5 * (Lo + Hi); if (FVector2D::Distance(FMath::Lerp(A, B, Mi), Hub) > Ring) { Lo = Mi; } else { Hi = Mi; } }
						Pts.Last() = FMath::Lerp(A, B, Lo + 0.02);
						break;
					}
					Pts.Pop();
				}
			}
			if (Pts.Num() >= 2)
			{
				Lines.Add(Pts);
				Gates.Add(GateKey(G.X, G.Y, G.E));
			}
		}
		// The ring path round the bandstand or the flower bed.
		if (Ring > 0.0 && (Lines.Num() > 0 || (bFormal && C.Tiles.Num() >= 24)))
		{
			TArray<FVector2D> R;
			bool bOk = true;
			const int32 N = Ring > 8.0 ? 28 : 14;
			for (int32 S = 0; S <= N; ++S)
			{
				const double A = S * UE_TWO_PI / N;
				const FVector2D P = Hub + FVector2D(FMath::Cos(A), FMath::Sin(A)) * Ring;
				bOk &= Clear(P, Half + 0.3);
				R.Add(P);
			}
			if (bOk) { Lines.Add(R); }
		}
		// The paths go to the ground (each piece to the cell under its middle).
		for (const TArray<FVector2D>& Pts : Lines)
		{
			for (int32 S = 0; S + 1 < Pts.Num(); ++S)
			{
				const FVector2D Mp = (Pts[S] + Pts[S + 1]) * 0.5;
				const FIntPoint T = TileAt(Mp);
				if (!InCells(T.X, T.Y)) { continue; }
				FCellOut& Cell = Out.FindOrAdd(CellOf(T.X, T.Y));
				Cell.Paths.Add({ Pts[S], Pts[S + 1], Half });
				Cell.Sig = Mix(Cell.Sig, uint32(FMath::RoundToInt32(Mp.X * 4.0)) * 131u + uint32(FMath::RoundToInt32(Mp.Y * 4.0)));
			}
		}
		const auto PathDist = [&](const FVector2D& P)
		{
			double Best = 1e9;
			for (const TArray<FVector2D>& Pts : Lines)
			{
				for (int32 S = 0; S + 1 < Pts.Num(); ++S)
				{
					const FVector2D AB = Pts[S + 1] - Pts[S];
					const double T = FMath::Clamp(FVector2D::DotProduct(P - Pts[S], AB) / FMath::Max(AB.SizeSquared(), 1e-6), 0.0, 1.0);
					Best = FMath::Min(Best, FVector2D::Distance(P, Pts[S] + AB * T));
				}
			}
			return Best;
		};
		TArray<FVector2D> Taken;   // trees, features: what keeps the next one off
		const auto Room = [&](const FVector2D& P, double R) { for (const FVector2D& Q : Taken) { if (FVector2D::Distance(P, Q) < R) { return false; } } return true; };
		// The middle.
		if (bBandstand)
		{
			const FVector2D To = Entries.Num() > 0 ? Entries[0].At : Hub + FVector2D(0, -1);
			Place(HX, HY, FName(TEXT("park_1890_bandstand_a")), Hub, CompassOf(To - Hub), C.Hash);
			Taken.Add(Hub);
		}
		else if (bFormal && (Lines.Num() > 0 || C.Tiles.Num() >= 24))
		{
			if (Yr >= 2030) { Place(HX, HY, FName(TEXT("prop_town_planter_2030_a")), Hub, float((C.Hash >> 4) % 4) * 90.0f, C.Hash); }
			else if (Yr >= 1965 && (C.Hash >> 6) % 2) { Place(HX, HY, FName(TEXT("prop_town_planter_1965_a")), Hub, float((C.Hash >> 4) % 4) * 90.0f, C.Hash); }
			else
			{
				// a round bed of flowers
				Place(HX, HY, FName(TEXT("flowers_patch_a")), Hub, 0.0f, C.Hash, 1.3f);
				for (int32 S = 0; S < 6; ++S)
				{
					const double A = S * UE_TWO_PI / 6.0 + Unit(C.Hash) * 1.0;
					Place(HX, HY, FName(S % 2 ? TEXT("flowers_patch_b") : TEXT("flowers_patch_a")), Hub + FVector2D(FMath::Cos(A), FMath::Sin(A)) * 2.2, float(S * 60), Mix(C.Hash, S), 0.9f);
				}
			}
			Taken.Add(Hub);
		}
		// A playground (1955 on), on a tile near the middle clear of the paths.
		if (Yr >= 1955 && Yr <= 2015 && C.Tiles.Num() >= 16 && (!bFormal || !bBandstand))   // (the kit's playground is of 1955-1999, kept a while)
		{
			int32 BestK = -1;
			double BestD = 1e18;
			for (const int32 K : C.Tiles)
			{
				const int32 X = WX0 + K % WW, Y = WY0 + K / WW;
				const FVector2D P = Centre(X, Y);
				if (PathDist(P) < Half + 4.4 || !Clear(P, 4.0) || !Room(P, 9.0)) { continue; }
				const double D = FVector2D::DistSquared(P, Hub) + (Mix(K, C.Hash) & 63);
				if (D < BestD) { BestD = D; BestK = K; }
			}
			if (BestK >= 0)
			{
				const int32 X = WX0 + BestK % WW, Y = WY0 + BestK / WW;
				const FVector2D P = Centre(X, Y);
				Place(X, Y, FName(TEXT("prop_town_playground_1965_a")), P, CompassOf(Hub - P), Mix(C.Hash, 3));
				Taken.Add(P);
				if (!bFormal)
				{
					for (int32 S = 0; S < 2; ++S)
					{
						const FVector2D Side = FVector2D(S ? 1.0 : -1.0, 0.0) * 5.2;
						const FVector2D BP = P + Side;
						if (Clear(BP, 0.8)) { Place(X, Y, FName(TEXT("prop_life_bench_a")), BP, CompassOf(-Side), Mix(C.Hash, 9 + S)); }
					}
				}
			}
		}
		// Benches and lamps along the paths (not the estate's: its own street lamps light it).
		int32 LineNo = 0;
		for (const TArray<FVector2D>& Pts : Lines)
		{
			const bool bRing = &Pts == &Lines.Last() && Ring > 0.0 && Lines.Num() > Entries.Num();
			double Run = 0.0;
			double NextBench = bRing ? 3.0 : 8.0 + Unit(Mix(C.Hash, LineNo)) * 4.0, NextLamp = bRing ? 9.0 : 15.0;
			int32 Side = LineNo % 2 ? 1 : -1;
			for (int32 S = 0; S + 1 < Pts.Num(); ++S)
			{
				const FVector2D A = Pts[S], B = Pts[S + 1];
				const double Seg = FVector2D::Distance(A, B);
				if (Seg < 1e-3) { continue; }
				const FVector2D Dir = (B - A) / Seg, Nrm(-Dir.Y, Dir.X);
				while (NextBench < Run + Seg || NextLamp < Run + Seg)
				{
					const bool bBench = NextBench <= NextLamp;
					const double At = (bBench ? NextBench : NextLamp) - Run;
					const FVector2D P = A + Dir * At;
					if (bRing) { Side = -1; }   // round the middle: on the ring's outer side, facing in (the bandstand has its own railing and chairs)
					if (bBench)
					{
						const FVector2D BP = P + Nrm * (Half + 0.75) * double(Side);
						const FIntPoint T = TileAt(BP);
						if (bFormal && InComp(BP) && PathDist(BP) > Half + 0.5 && Room(BP, 3.0)) { Place(T.X, T.Y, FName(TEXT("prop_life_bench_a")), BP, CompassOf(-Nrm * double(Side)), Mix(C.Hash, uint32(At * 10.0) + LineNo * 1000)); }
						NextBench += bRing ? 9.5 : 19.0;
						Side = -Side;
					}
					else
					{
						const FVector2D LP = P - Nrm * (Half + 0.45) * double(bRing ? 1 : Side);
						const FIntPoint T = TileAt(LP);
						if (bFormal && Yr >= 1870 && InComp(LP) && PathDist(LP) > Half + 0.2)
						{
							const TCHAR* Lamp = Yr < 1925 ? TEXT("prop_road_lamp_gas") : (Yr < 2025 ? TEXT("prop_road_lamp_1930") : TEXT("prop_road_lamp_2040"));
							Place(T.X, T.Y, FName(Lamp), LP, CompassOf(Nrm * double(bRing ? 1 : Side)), Mix(C.Hash, uint32(At * 10.0) + 77));
						}
						NextLamp += bRing ? 1e9 : 27.0;
					}
				}
				Run += Seg;
			}
			++LineNo;
		}
		// Trees: round the edge of a park, and here and there on its lawn; on an estate green, scattered.
		for (const int32 K : C.Tiles)
		{
			const int32 X = WX0 + K % WW, Y = WY0 + K / WW;
			const uint32 Hh = Mix(uint32(X) * 6271u + uint32(Y), C.Hash);
			FVector2D Out2(0, 0);
			bool bEdge = false, bByBuilding = false;
			for (int32 E = 0; E < 4; ++E)
			{
				const int32 NX = X + DX4[E], NY = Y + DY4[E];
				if (!In(NX, NY) || CompOf[L(NX, NY)] != CI) { bEdge = true; Out2 += FVector2D(DX4[E], DY4[E]); }
			}
			for (int32 NY = Y - 1; NY <= Y + 1; ++NY) { for (int32 NX = X - 1; NX <= X + 1; ++NX) { bByBuilding |= In(NX, NY) && What[L(NX, NY)] == TBuilt; } }
			FVector2D P = Centre(X, Y) + FVector2D(Unit(Hh >> 3) - 0.5, Unit(Hh >> 9) - 0.5) * 3.0;
			bool bTree = false;
			if (bFormal)
			{
				if (bEdge) { P = Centre(X, Y) + Out2.GetSafeNormal() * 1.6 + FVector2D(Unit(Hh >> 3) - 0.5, Unit(Hh >> 9) - 0.5) * 1.2; bTree = (Hh % 10) < 5; }
				else { bTree = (Hh % 10) < 2; }
			}
			else { bTree = !bByBuilding && (Hh % 10) < 4; }
			if (!bTree || PathDist(P) < Half + 2.6 || !Room(P, bFormal ? 7.5 : 8.5) || !InComp(P)) { continue; }
			Place(X, Y, TreeFor(Yr, Mix(Hh, 11), NearWater(X, Y), bFormal), P, Unit(Hh >> 5) * 360.0f, Hh, 0.85f + 0.3f * Unit(Hh >> 13));
			Taken.Add(P);
		}
		// Shrubs either side of each gate, a telephone kiosk by one (1935-1985).
		if (bFormal)
		{
			int32 GN = 0;
			for (const FGate& G : Entries)
			{
				if (!Gates.Contains(GateKey(G.X, G.Y, G.E))) { continue; }
				const FVector2D Into(DX4[G.E], DY4[G.E]), Along(-DY4[G.E], DX4[G.E]);
				for (int32 S = -1; S <= 1; S += 2)
				{
					const FVector2D P = G.At - Into * 1.6 + Along * (Half + 1.6) * double(S);
					const FIntPoint T = TileAt(P);
					if (InComp(P)) { Place(T.X, T.Y, FName(S < 0 ? TEXT("bush_a") : TEXT("bush_c")), P, float(Mix(C.Hash, GN * 2 + S + 2) % 360), Mix(C.Hash, 40 + GN * 2 + S)); }
				}
				if (GN == 0 && Yr >= 1935 && Yr <= 1985 && C.Tiles.Num() >= 24 && (C.Hash >> 9) % 3 == 0)
				{
					const FVector2D P = G.At - Into * 2.2 + Along * (Half + 3.6);
					const FIntPoint T = TileAt(P);
					if (InComp(P)) { Place(T.X, T.Y, FName(TEXT("prop_town_kiosk_1935_a")), P, CompassOf(-Along), Mix(C.Hash, 99)); }
				}
				++GN;
			}
		}
	}

	// Edges: walls, fences, railings and hedges.
	for (int32 Y = RY0; Y <= RY1; ++Y)
	{
		for (int32 X = RX0; X <= RX1; ++X)
		{
			const int32 K = L(X, Y);
			if (Kind[K] == None) { continue; }
			for (int32 E = 0; E < 4; ++E)
			{
				const FEdge Mine = EdgeFor(X, Y, E);
				if (Mine.Asset.IsNone()) { continue; }
				const int32 NX = X + DX4[E], NY = Y + DY4[E];
				const FEdge Theirs = EdgeFor(NX, NY, (E + 2) & 3);
				const bool bMine = Theirs.Asset.IsNone() || Mine.Rank > Theirs.Rank || (Mine.Rank == Theirs.Rank && (E == 0 || E == 1));
				if (!bMine) { continue; }
				if (Gates.Contains(GateKey(X, Y, E))) { continue; }
				const FVector2D Dir(DX4[E], DY4[E]);
				const bool bStreetEdge = What[L(NX, NY)] == TStreet;
				const FVector2D Pos = Centre(X, Y) + Dir * (bStreetEdge ? 3.7 : 4.0);
				const float Bearing = float(E * 90) + (Mine.bAlongY ? 90.0f : 0.0f);
				Place(X, Y, Mine.Asset, Pos, Bearing, Mix(uint32(X) * 7u + uint32(E), uint32(Y)));
			}
		}
	}

	// Back gardens: each plot its own; front gardens; other lawns.
	TMap<int32, TArray<int32>> Plots;   // owner slot -> garden tiles (window), sorted
	for (int32 Y = WY0; Y <= WY1; ++Y)
	{
		for (int32 X = WX0; X <= WX1; ++X)
		{
			const int32 K = L(X, Y);
			if (Kind[K] == Garden && Plot[K] >= 0) { Plots.FindOrAdd(Plot[K]).Add(K); }
		}
	}
	TArray<int32> PlotKeys;
	Plots.GetKeys(PlotKeys);
	PlotKeys.Sort();
	for (const int32 Slot : PlotKeys)
	{
		const TArray<int32>& Tiles = Plots[Slot];
		const FBuilding& B = Buildings[Slot];
		const uint32 R = Mix(B.Hash, 1234u);
		const FVector2D BC((B.X0 + B.X1 + 1) * 4.0, (B.Y0 + B.Y1 + 1) * 4.0);
		// tiles by how far from the house (far first), then by index
		TArray<int32> ByFar = Tiles;
		ByFar.Sort([&](int32 A, int32 Bk) { return Dist[A] != Dist[Bk] ? Dist[A] > Dist[Bk] : A < Bk; });
		const auto Away = [&](int32 K)
		{
			const FVector2D D = Centre(WX0 + K % WW, WY0 + K / WW) - BC;
			return FMath::Abs(D.X) > FMath::Abs(D.Y) ? FVector2D(FMath::Sign(D.X), 0.0) : FVector2D(0.0, FMath::Sign(D.Y));
		};
		TSet<int32> Used;
		const int32 N = Tiles.Num();
		const int32 Yb = FMath::Min(B.Year, Yr);
		int32 Far = ByFar[0];
		const FVector2D A0 = Away(Far), S0(-A0.Y, A0.X);
		const int32 FX = WX0 + Far % WW, FY = WY0 + Far / WW;
		if (Yr >= 1914 && Yr <= 1955 && N >= 3 && R % 10 >= 7)
		{
			Place(FX, FY, FName(TEXT("prop_town_allotment_a")), Centre(FX, FY), CompassOf(-A0), R);   // dug for vegetables
			Used.Add(Far);
		}
		else if (Yr >= 1910 && N >= 2 && R % 10 < 7)
		{
			const double SideS = (R >> 4) & 1 ? 1.0 : -1.0;
			Place(FX, FY, FName(TEXT("prop_garden_shed_a")), Centre(FX, FY) + A0 * 2.3 + S0 * 2.0 * SideS, CompassOf(-A0), R);
		}
		if (N >= 2 && (R >> 8) % 10 < 5)
		{
			const int32 TK = ByFar[FMath::Min(1, N - 1)] == Far && Used.Contains(Far) && N > 2 ? ByFar[2] : ByFar[FMath::Min(1, N - 1)];
			if (!Used.Contains(TK))
			{
				const int32 TX = WX0 + TK % WW, TY = WY0 + TK / WW;
				const FVector2D P = Centre(TX, TY) + FVector2D(Unit(R >> 3) - 0.5, Unit(R >> 11) - 0.5) * 2.5;
				Place(TX, TY, FName((R >> 12) & 1 ? TEXT("tree_apple_a") : TEXT("tree_apple_b")), P, Unit(R >> 7) * 360.0f, Mix(R, 5), 0.9f + 0.25f * Unit(R >> 17));
				Used.Add(TK);
			}
		}
		const int32 Near = ByFar.Last();
		{
			const int32 TX = WX0 + Near % WW, TY = WY0 + Near / WW;
			const FVector2D A1 = Away(Near), S1(-A1.Y, A1.X);
			if ((R >> 16) % 10 < 6 && !Used.Contains(Near))
			{
				// the washing line runs down the garden from near the back door
				Place(TX, TY, FName(TEXT("prop_life_clothesline")), Centre(TX, TY) + S1 * 1.6 * ((R >> 20) & 1 ? 1.0 : -1.0), CompassOf(A1) + 90.0f, Mix(R, 7));
			}
			if ((R >> 21) % 10 < 4) { Place(TX, TY, FName(TEXT("flowers_patch_a")), Centre(TX, TY) - A1 * 2.6 + S1 * 2.4, Unit(R >> 2) * 360.0f, Mix(R, 8), 0.8f); }
			if (Yb < 1950 && (R >> 24) % 10 == 0) { Place(TX, TY, FName(TEXT("prop_life_woodpile")), Centre(TX, TY) - A1 * 3.0 - S1 * 2.0, CompassOf(-A1), Mix(R, 9)); }
			if ((R >> 26) % 12 == 0) { Place(TX, TY, FName(TEXT("prop_life_wheelbarrow")), Centre(TX, TY) + S1 * -2.6 + A1 * 1.0, Unit(R >> 6) * 360.0f, Mix(R, 10)); }
		}
		// shrubs along the plot's sides
		const int32 Shrubs = 1 + int32((R >> 13) % 3);
		for (int32 S = 0; S < Shrubs && S < N; ++S)
		{
			const int32 TK = ByFar[(S * 2 + 1) % N];
			if (Used.Contains(TK)) { continue; }
			const int32 TX = WX0 + TK % WW, TY = WY0 + TK / WW;
			const FVector2D A2 = Away(TK), S2(-A2.Y, A2.X);
			const uint32 Hs = Mix(R, 20 + S);
			const FVector2D P = Centre(TX, TY) + S2 * 3.0 * (Hs & 1 ? 1.0 : -1.0) + A2 * (Unit(Hs >> 3) - 0.5) * 4.0;
			static const TCHAR* Bushes[3] = { TEXT("bush_a"), TEXT("bush_b"), TEXT("bush_c") };
			Place(TX, TY, FName(Bushes[(Hs >> 5) % 3]), P, Unit(Hs >> 7) * 360.0f, Hs, 0.7f + 0.3f * Unit(Hs >> 11));
		}
		if (Yb < 1960 && (R >> 28) % 16 == 0 && N >= 3)
		{
			const int32 TK = ByFar[FMath::Min(2, N - 1)];
			const int32 TX = WX0 + TK % WW, TY = WY0 + TK / WW;
			Place(TX, TY, FName(TEXT("prop_life_beehives")), Centre(TX, TY) + Away(TK) * 2.5, CompassOf(-Away(TK)), Mix(R, 30));
		}
	}
	// Allotments: a plot dug on most tiles, all laid the same way, a fruit tree or a shed between
	for (int32 Y = RY0; Y <= RY1; ++Y)
	{
		for (int32 X = RX0; X <= RX1; ++X)
		{
			const int32 K = L(X, Y);
			if (Kind[K] != Garden || Plot[K] > AllotBase) { continue; }
			// popin (night 5): the way the plots are laid and what stands on each
			// tile came from the allotment ground's first tile, which moves whenever the town builds beside the ground: every
			// plot turned 90 degrees and the sheds and trees moved in one frame, again and again as the town grew. Now from
			// the tile's own 64 m square (popin.allot_cell, tiles), which never changes (greens.allot_stable 0: the old way).
			const int32 Ac = FMath::Max(1, FMath::RoundToInt32(FWbTune::Get().F(TEXT("popin.allot_cell"), 8.0f)));
			const bool bStable = FWbTune::Get().F(TEXT("greens.allot_stable"), 1.0f) > 0.5f;
			const uint32 Ah = bStable ? Mix(uint32(FMath::FloorToInt32(float(X) / Ac)) * 2654435761u, uint32(FMath::FloorToInt32(float(Y) / Ac)) + 991u) : AllotHash(Plot[K]);
			const uint32 Hh = Mix(uint32(X) * 7121u + uint32(Y), Ah);
			if (Hh % 10 < 8) { Place(X, Y, FName(TEXT("prop_town_allotment_a")), Centre(X, Y), float((Ah >> 3) % 4) * 90.0f, Hh); }
			else if (Hh % 10 == 8) { Place(X, Y, FName((Hh >> 5) & 1 ? TEXT("tree_apple_a") : TEXT("tree_apple_b")), Centre(X, Y) + FVector2D(Unit(Hh >> 7) - 0.5, Unit(Hh >> 11) - 0.5) * 2.0, Unit(Hh >> 13) * 360.0f, Hh, 0.9f); }
			else { Place(X, Y, FName(TEXT("prop_garden_shed_a")), Centre(X, Y) + FVector2D(Unit(Hh >> 7) - 0.5, Unit(Hh >> 11) - 0.5) * 3.0, float((Ah >> 3) % 4) * 90.0f, Hh); }
		}
	}
	for (int32 Y = RY0; Y <= RY1; ++Y)
	{
		for (int32 X = RX0; X <= RX1; ++X)
		{
			const int32 K = L(X, Y);
			if (Kind[K] != Lawn) { continue; }
			const FBuilding* Ob = BuildingOf(K);
			const uint32 Hh = Mix(uint32(X) * 4099u + uint32(Y), 31u);
			bool bByBuilding = false, bByStreet = false;
			for (int32 NY = Y - 1; NY <= Y + 1; ++NY) { for (int32 NX = X - 1; NX <= X + 1; ++NX) { if (In(NX, NY)) { bByBuilding |= What[L(NX, NY)] == TBuilt; bByStreet |= What[L(NX, NY)] == TStreet; } } }
			if (IsHouse(Ob))
			{
				// a front garden: a shrub or two against the house, flowers
				const FVector2D BC((Ob->X0 + Ob->X1 + 1) * 4.0, (Ob->Y0 + Ob->Y1 + 1) * 4.0);
				const FVector2D ToHouse = (BC - Centre(X, Y)).GetSafeNormal();
				if (Hh % 10 < 4) { Place(X, Y, FName((Hh >> 4) & 1 ? TEXT("bush_b") : TEXT("bush_c")), Centre(X, Y) + ToHouse * 2.4 + FVector2D(-ToHouse.Y, ToHouse.X) * 2.5 * ((Hh >> 5) & 1 ? 1.0 : -1.0), Unit(Hh >> 6) * 360.0f, Hh, 0.6f + 0.25f * Unit(Hh >> 9)); }
				if ((Hh >> 12) % 10 < 3) { Place(X, Y, FName(TEXT("flowers_patch_a")), Centre(X, Y) + ToHouse * 2.8, Unit(Hh >> 14) * 360.0f, Mix(Hh, 2), 0.75f); }
			}
			else
			{
				// a lawn by flats, a school, a church, offices: trees and shrubs on it
				if (!bByBuilding && Hh % 10 < 3)
				{
					const FVector2D P = Centre(X, Y) + FVector2D(Unit(Hh >> 3) - 0.5, Unit(Hh >> 9) - 0.5) * 2.5;
					Place(X, Y, TreeFor(Yr, Mix(Hh, 3), NearWater(X, Y), false), P, Unit(Hh >> 5) * 360.0f, Hh, 0.8f + 0.3f * Unit(Hh >> 13));
				}
				else if (Hh % 10 == 3 && !bByStreet)
				{
					Place(X, Y, FName(TEXT("bush_a")), Centre(X, Y) + FVector2D(Unit(Hh >> 3) - 0.5, Unit(Hh >> 9) - 0.5) * 3.0, Unit(Hh >> 5) * 360.0f, Hh, 0.8f);
				}
			}
		}
	}
	// The cells' signatures: their tiles' kinds too (a lawn that became a park shows a new ground even with the same things on it).
	for (int32 CY = CY0; CY <= CY1; ++CY)
	{
		for (int32 CX = CX0; CX <= CX1; ++CX)
		{
			uint32 S = 0;
			bool bAny = false;
			for (int32 Y = CY * CellTiles; Y < FMath::Min(H, (CY + 1) * CellTiles); ++Y)
			{
				for (int32 X = CX * CellTiles; X < FMath::Min(W, (CX + 1) * CellTiles); ++X)
				{
					const int32 I = Y * W + X;
					if (Green[I] || Tag[I]) { bAny = true; S = Mix(S ^ (uint32(Green[I]) << 8 | Tag[I]), uint32(I)); }
				}
			}
			if (bAny) { FCellOut& Cell = Out.FindOrAdd(CY * CW + CX); Cell.Sig = Mix(Cell.Sig, S); }
		}
	}
}
