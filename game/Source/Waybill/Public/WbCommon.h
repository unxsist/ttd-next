// Waybill: shared units, the coordinate mapping, and the log category.
#pragma once

#include "CoreMinimal.h"

DECLARE_LOG_CATEGORY_EXTERN(LogWb, Log, All);

/**
 * Coordinates (the notes of step 1a-land-and-track, sections 1 and 2).
 *
 * The core works in tiles and height levels: x east, y north, a tile is 16 m, a level 5 m. Blender uses the same
 * right-handed axes in metres. Unreal is left-handed, in centimetres. The one mapping used everywhere is
 *
 *     Unreal = (x * 1600, -y * 1600, level * 500)      for map positions in tiles and levels
 *     Unreal = (x, -y, z) * 100                        for metres (Blender)
 *
 * so an asset whose +X runs along a line is turned by the line's direction only (yaw = -angle from east).
 */
namespace Wb
{
	constexpr double TileUU = 1600.0;    // one tile, Unreal units (16 m)
	constexpr double LevelUU = 500.0;    // one height level (5 m)
	constexpr double CmPerM = 100.0;

	/** Map position in tiles (x east, y north) and levels to Unreal. */
	inline FVector ToUE(double Tx, double Ty, double Level) { return FVector(Tx * TileUU, -Ty * TileUU, Level * LevelUU); }
	/** Unreal to map tiles (x, y) and levels (z). */
	inline FVector ToMap(const FVector& UE) { return FVector(UE.X / TileUU, -UE.Y / TileUU, UE.Z / LevelUU); }
	/** Unreal yaw of something that points along a map direction given in degrees counter-clockwise from east. */
	inline double YawFromMapDeg(double MapDeg) { return -MapDeg; }

	/** Where every run writes its results (-wbout=), or Saved/Run when not given. */
	WAYBILL_API const FString& OutDir();
	/** Content/Data: plain text the game reads at run time (staged as loose files). */
	WAYBILL_API FString DataDir();
}
