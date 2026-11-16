// What the renderer knows about the map: a plain copy of the simulation's land.
#pragma once

#include "CoreMinimal.h"

/** Ground kinds. The values are wb::Ground (core/include/wb/map.h); the terrain material indexes by them. */
enum class EWbGround : uint8
{
	Grass = 0, Meadow = 1, Pasture = 2, FieldCereal = 3, FieldRapeseed = 4, FieldRoots = 5, FieldPloughed = 6,
	ForestFloor = 7, Rock = 8, Sand = 9, Water = 10, RoadCobble = 11, LaneDirt = 12, Paving = 13, Gravel = 14, Garden = 15,
	Count = 16
};

struct FWbMapObject
{
	FName Asset;                // asset id (docs/art/asset-contract.md)
	FVector2D Pos = FVector2D::ZeroVector;   // map metres (x east, y north)
	float Bearing = 180.0f;     // compass direction the front faces; 180 = south = unrotated
	float Scale = 1.0f;
	uint32 Seed = 0;
	uint8 FootW = 0, FootH = 0; // footprint in tiles, 0 = none
	bool bOnWater = false;      // floats: stands on the water surface, not on the bed
	uint32 SimId = 0;           // rail (chunks): the simulation's object id + 1 (0: not one of the simulation's objects)
	FName TypeId;               // rail (the decades): the type's own id, drawn instead of Asset (the registry's stand-in) once its art is imported
};

/**
 * rail (site fit): ground the land shapes for a structure the map places (WbRailSite.h, WbSite::AddPads).
 *  - Made ground, held level, with a lane on it: the approach to a road bridge. The bridge stands on
 *    water tiles, its arch in the middle of them; between the bank and the bridge's end the lane
 *    needs something to run on.
 *  - A cut (bCut): the river bed lowered under a weir, whose stones go down into it. The map makes a
 *    weir as a sill in the bed as high as the upper water, which would stand above the crest stones.
 */
struct FWbPad
{
	FVector2D From = FVector2D::ZeroVector;   // made ground: on the bank, where the lane arrives. A cut: one end of its centre line
	FVector2D To = FVector2D::ZeroVector;     // made ground: where the structure takes over. A cut: the other end
	float HalfWidth = 2.9f;                   // of the level top (or the level floor of a cut)
	float Level = 0.0f;                       // metres
	uint8 Kind = 12;                          // made ground: the ground drawn on it, the lane's
	bool bCut = false;
	// A road bridge's deck: the land under it is left as it is, but the ground's kind and the lane's centre line
	// run on across it, so the land's own material, put on the bridge's carriageway, draws the lane there.
	// RoadNarrow: how much nearer its edge the carriageway's surface ends than the lane's does.
	bool bDeck = false;
	float RoadNarrow = 0.0f;
	// A weir's cut also says where the river's level steps: on the crest line, which lies Crest metres from the
	// cut's centre line along Down (the way the water falls). Above it the surface is WaterUpper, below WaterLower.
	FVector2D Down = FVector2D(1.0, 0.0);
	float Crest = 0.0f;
	float WaterUpper = 0.0f, WaterLower = 0.0f;   // equal: no step
};

/**
 * The land as the presentation layer reads it. Filled from the simulation's map (or, until that
 * cannot be loaded, from the stand-in); the renderer never looks at simulation types directly:
 * FWbSimBridge::MakeMapData() is the one place that reads wb::Map.
 *
 * Tile (x, y) covers [x, x+1] x [y, y+1] tiles, x east, y north; corner (x, y) is its
 * south-west corner. One tile is 8 m, one level 1 m.
 */
struct WAYBILLCORE_API FWbMapData
{
	static constexpr int8 NoWater = -128;

	int32 W = 0, H = 0;
	int32 Year = 0;             // parks item: the game's year when this was made (0: not known)
	TArray<int8> Corner;        // (W+1)*(H+1) levels
	TArray<uint8> Ground;       // W*H EWbGround
	TArray<uint8> GroundVar;    // W*H: bits 0-1 row direction (0 east-west, 1 north-south, 2 NE-SW, 3 NW-SE), 2-3 crop stage, 4-7 tone
	TArray<int8> WaterLevel;    // W*H: surface level of a water tile, or NoWater
	TArray<uint8> Flat;         // W*H: 1 = show exactly the tile plane (buildings, track, paving)
	TArray<uint8> Building;     // rail (the decades): W*H, or empty: 1 = a building stands on the tile (blocked, no track, station or depot)
	TArray<uint8> ForestType;   // big maps and memory (night 3): W*H, or empty: the core's tile forest, the tree's object type + 1 (0 none)
	TArray<uint8> ForestDensity;   // W*H, or empty: how thick that forest is (0-255)
	TArray<FName> ForestAsset;  // the tree's asset by object type (ForestType - 1)
	TArray<uint8> Station;      // big maps and memory (night 3): W*H, or empty: 1 where a station part stands (platforms, stops, bays, quays, airport parts)
	// perf-cpu: the field boundaries as the core keeps them on its tiles (docs/core/api.md 23.3), as drawn (wb::hedge_drawn:
	// open land on both sides): W*H, or empty. Bits 0-1 the south edge's kind, 2-3 the west edge's, 4-5 the diagonal's,
	// bit 6 the diagonal runs north-west to south-east. Kinds: 1 hedge, 2 hedgerow, 3 dry-stone wall. HedgeRev counts
	// the changes per 16-tile (128 m) cell, row by row ((W + 15) / 16 a row), so what draws them redoes only those.
	TArray<uint8> Hedge;
	TArray<uint32> HedgeRev;
	// roads-engine: W*H, or empty: the tiles a road's drawn corridor covers (carriageways, hard shoulders, verges): 1 a road
	// tile or a main road's verge beside it, 2 within a motorway's (up to three tiles from its tiles). No tree, hedge or
	// ground cover is drawn there.
	TArray<uint8> RoadNear;
	static constexpr int32 HedgeCell = 16;
	TArray<uint8> Yard;         // rail (the decades): W*H, or empty: the core's yard (wb::Yard: 1 lawn, 2 paving, 3 parking, 4 garden) on open town ground, else 0
	// rail (building): the formation of a tile that is built on (wb::Tile::formation, formation_level): 0 none,
	// 1 level, 2..5 rising one level to the north, east, south, west; and its (low) level in metres. The land
	// is drawn at the formation's height there, with banks and cuttings down or up to the ground (FWbLand).
	TArray<uint8> Formation;        // W*H, or empty
	TArray<int8> FormationLevel;    // W*H, or empty
	// water (2026-11-16): made ground for the tiles a quay or a shipyard stands on: W*H, or empty. DockWater: the surface
	// level of the water its front faces (NoWater: no dock); DockFace: bits 0-1 the edge it faces (0 S, 1 E, 2 N, 3 W),
	// bit 2 a shipyard (else a quay). The land holds a level deck there over that water (FWbLand::Height), never water.
	TArray<int8> DockWater;
	TArray<uint8> DockFace;
	TArray<FWbMapObject> Objects;
	TArray<FWbPad> Pads;        // rail (site fit): made ground (see FWbPad); presentation only

	// The backdrop: a coarse grid that continues the land beyond the map edge.
	int32 BackCell = 0, BackX = 0, BackY = 0, BackW = 0, BackH = 0;   // metres; samples per row, rows
	TArray<float> BackHeight;   // metres
	TArray<uint8> BackCover;    // EWbGround per sample

	FString Source;
	/** How far below its tile level the water surface is drawn. The simulation's maps say exactly where the surface is (0). */
	double WaterDrop = 0.0;
	/** Presentation season (0 = late spring) the map starts in. */
	float StartSeason = 0.0f;

	double SizeX() const { return W * 8.0; }
	double SizeY() const { return H * 8.0; }
	int32 TileIndex(int32 X, int32 Y) const { return Y * W + X; }
	bool HasTile(int32 X, int32 Y) const { return X >= 0 && Y >= 0 && X < W && Y < H; }
	int32 CornerAt(int32 X, int32 Y) const { return Corner[FMath::Clamp(Y, 0, H) * (W + 1) + FMath::Clamp(X, 0, W)]; }
	bool IsWater(int32 X, int32 Y) const { return HasTile(X, Y) && WaterLevel[TileIndex(X, Y)] != NoWater; }
	bool IsDock(int32 X, int32 Y) const { return HasTile(X, Y) && DockWater.Num() == W * H && DockWater[TileIndex(X, Y)] != NoWater; }

	/** The stand-in map (no simulation behind it): used when the real one cannot be loaded. */
	static TSharedRef<FWbMapData> LoadStandIn();
	/** Flat grass, for the asset gallery. */
	static TSharedRef<FWbMapData> MakeFlat(int32 Tiles = 64, int32 Level = 4);
};
