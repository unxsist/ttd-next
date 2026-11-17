// The town greens (parks item, 2026-11-16): what the open ground between a town's buildings is, and how it is dressed.
#pragma once

#include "CoreMinimal.h"
#include "WbMapData.h"

/** A park path: a straight piece of its centre line, map metres, and half its width. */
struct FWbGreenPath
{
	FVector2D A = FVector2D::ZeroVector, B = FVector2D::ZeroVector;
	float Half = 1.2f;
};

/**
 *
 * The core says what each tile of open town ground is (its yards, docs/core/api.md 17.5: lawn, garden, paving, parking).
 * This works out from those yards, the buildings and the streets what a real town has there, and dresses it:
 *
 *  - a **back garden** is one house's plot: fenced or walled from its neighbours and the street (by the house's era), with
 *    a shed, a washing line, an apple tree, shrubs; the ground draws each plot in its own tone (GreenTag);
 *  - a **front garden** (a house's lawn): a low wall on the street in the older eras, open plan in the 1950s to 70s;
 *  - a **park**, where a town's lawn is wide enough (3 x 3 tiles of it and 12 tiles in all): railings or a hedge on the
 *    street (the railings went for scrap in 1940 and came back in the 1990s), paths from its gates to a middle with a
 *    bandstand, a flower bed or a playground by era, benches and lamps along the paths, lime, oak and beech round its
 *    edge and on the lawn;
 *  - an **estate green** (the lawn of flats and towers): trees, a playground from 1955, a path across;
 *  - other lawns (by civic buildings, offices, churches): trees and shrubs;
 *  - open land shut in by the town on three sides (beyond the core's yards) is a lawn too, never a meadow.
 *
 * Presentation only, and a pure function of the map, its yards and the year: the same save shows the same town, the
 * simulation never reads any of it. The paths are drawn by the land's material (FWbGround's Wear field in park ground,
 * wb_ground.py); everything else is placed as objects (AWbObjects) with ids in SimIdBase + cell, one group per 64 m cell,
 * so a cell's dressing can be taken down and put up again when the town changes there (Update).
 */
class WAYBILL_API FWbTownGreens
{
public:
	enum EGreen : uint8 { None = 0, Park = 1, Estate = 2, Lawn = 3, Garden = 4 };
	static constexpr int32 CellTiles = 8;
	static constexpr uint32 SimIdBase = 0xE0000000u;

	/** The year the dressing is for (the game's: lamps, railings, playgrounds, sheds). Set before Build. */
	static int32& Year();

	/** Everything, for the whole map. Yards: W*H (FWbLand's TownLawn, wb::Yard). */
	void Build(const FWbMapData& M, const TArray<uint8>& Yards);
	/** The dressing of the whole map, as placed objects (after Build). */
	void AllItems(TArray<FWbMapObject>& Out) const;

	/**
	 * The town changed in these tile rectangles (inclusive): the cells round them are worked out again, those within Reach
	 * metres of Focus (the camera) now, the others when the camera comes near. Out: what to take
	 * down (one stand-in per cell, by its SimId) and what to put up, and the map-metre box whose ground changed (invalid: none).
	 * Returns false when nothing changed.
	 */
	bool Update(const FWbMapData& M, const TArray<uint8>& Yards, const TArray<FIntRect>& Tiles, const FVector2D& Focus, double Reach, TArray<FWbMapObject>& OutAdded, TArray<FWbMapObject>& OutRemoved, TArray<FBox2D>& OutGround);
	/** The buildings changed (the towns built or took down): keep the owners' list in step. */
	void OnBuildings(const TArray<FWbMapObject>& Added, const TArray<FWbMapObject>& Removed);

	uint8 GreenAt(int32 X, int32 Y) const { return W > 0 && X >= 0 && Y >= 0 && X < W && Y < H ? Green[Y * W + X] : 0; }
	/** Garden: the plot's tone (1..255). Park and estate: bits 0-1 the paths' surface (0 gravel, 1 tarmac, 2 resin-bound), bits 2-7 the mowing's direction. */
	uint8 TagAt(int32 X, int32 Y) const { return W > 0 && X >= 0 && Y >= 0 && X < W && Y < H ? Tag[Y * W + X] : 0; }
	/** The park paths within a box (any thread). */
	void PathsIn(const FBox2D& Box, TArray<FWbGreenPath>& Out) const;
	int32 NumItems() const;

	struct FBuilding
	{
		int32 X0 = 0, Y0 = 0, X1 = -1, Y1 = -1;   // tiles, inclusive
		int32 Year = 1890;
		uint8 Class = 0;                          // EClass
		uint8 Front = 2;                          // 0 north, 1 east, 2 south, 3 west: the side its door is on
		uint32 SimId = 0;
		uint32 Hash = 0;
		FName Asset;
	};
	enum EClass : uint8 { House = 0, Cottage = 1, Terrace = 2, Flats = 3, Civic = 4, Other = 5 };

private:
	struct FCellOut
	{
		TArray<FWbMapObject> Items;
		TArray<FWbGreenPath> Paths;
		uint32 Sig = 0;
	};
	/** Works the cells in [CX0..CX1] x [CY0..CY1] out (Green and Tag of their tiles are written), reading a margin round them. */
	void WorkCells(const FWbMapData& M, const TArray<uint8>& Yards, int32 CX0, int32 CY0, int32 CX1, int32 CY1, TMap<int32, FCellOut>& Out);
	void IndexBuilding(const FBuilding& B, bool bAdd);
	static bool ToBuilding(const FWbMapObject& O, FBuilding& Out);

	int32 W = 0, H = 0, CW = 0, CH = 0;
	TArray<uint8> Green, Tag;
	TArray<FBuilding> Buildings;              // by slot; SimId 0 = free
	TMap<uint32, int32> BuildingSlot;         // SimId -> slot
	TMap<int32, TArray<int32>> BuildingGrid;  // 64 m cell -> slots whose plot reaches it
	TMap<int32, FCellOut> Cells;              // what each cell shows now
	TSet<int32> Pending;                      // cells to work out again (Update)
	mutable FCriticalSection PathLock;
	TMap<int32, TArray<FWbGreenPath>> CellPaths;
	int32 DressYear = 0;
	bool bLogParks = false;
	TArray<FVector3d> BigParks;   // (for the log: where the largest parks are) x, y, tiles (negative: an estate green)
};
