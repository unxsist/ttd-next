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
};

/**
 * The land as the presentation layer reads it. Filled from the simulation's map (or, until that
 * exists, from the stand-in in WaybillCore); the renderer never looks at simulation types
 * directly, so swapping the source touches one loader function.
 *
 * Tile (x, y) covers [x, x+1] x [y, y+1] tiles, x east, y north; corner (x, y) is its
 * south-west corner. One tile is 8 m, one level 1 m.
 */
struct WAYBILL_API FWbMapData
{
	static constexpr int8 NoWater = -128;

	int32 W = 0, H = 0;
	TArray<int8> Corner;        // (W+1)*(H+1) levels
	TArray<uint8> Ground;       // W*H EWbGround
	TArray<uint8> GroundVar;    // W*H: bits 0-1 row direction (0 east-west, 1 north-south, 2 NE-SW, 3 NW-SE), 2-3 crop stage, 4-7 tone
	TArray<int8> WaterLevel;    // W*H: surface level of a water tile, or NoWater
	TArray<uint8> Flat;         // W*H: 1 = show exactly the tile plane (buildings, track, paving)
	TArray<FWbMapObject> Objects;

	// The backdrop: a coarse grid that continues the land beyond the map edge.
	int32 BackCell = 0, BackX = 0, BackY = 0, BackW = 0, BackH = 0;   // metres; samples per row, rows
	TArray<float> BackHeight;   // metres
	TArray<uint8> BackCover;    // EWbGround per sample

	FString Source;

	double SizeX() const { return W * 8.0; }
	double SizeY() const { return H * 8.0; }
	int32 TileIndex(int32 X, int32 Y) const { return Y * W + X; }
	bool HasTile(int32 X, int32 Y) const { return X >= 0 && Y >= 0 && X < W && Y < H; }
	int32 CornerAt(int32 X, int32 Y) const { return Corner[FMath::Clamp(Y, 0, H) * (W + 1) + FMath::Clamp(X, 0, W)]; }
	bool IsWater(int32 X, int32 Y) const { return HasTile(X, Y) && WaterLevel[TileIndex(X, Y)] != NoWater; }

	/** The map the game shows: the simulation's when it can be loaded, the stand-in otherwise. */
	static TSharedRef<FWbMapData> Load();
	static TSharedRef<FWbMapData> LoadStandIn();
	/** Flat grass, for the asset gallery. */
	static TSharedRef<FWbMapData> MakeFlat(int32 Tiles = 64, int32 Level = 4);
};
