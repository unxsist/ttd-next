// Waybill: shared units, the coordinate mapping, and the log category.
#pragma once

#include "CoreMinimal.h"

DECLARE_LOG_CATEGORY_EXTERN(LogWb, Log, All);

/**
 * Coordinates.
 *
 * The simulation, the map files and Blender all use the same right-handed space in metres:
 * +X east, +Y north, +Z up. Unreal is left-handed, in centimetres. The one mapping used
 * everywhere, for map positions and for imported assets alike, is
 *
 *     Unreal = (x, -y, z) * 100
 *
 * so an asset whose front faces Blender -Y faces map south (Unreal +Y) unrotated.
 * Compass bearings are degrees clockwise from north (0 = north, 90 = east).
 */
namespace Wb
{
	constexpr double TileM = 8.0;       // one tile, metres
	constexpr double LevelM = 1.0;      // one height level, metres
	constexpr double CmPerM = 100.0;

	inline FVector ToUE(double X, double Y, double Z) { return FVector(X * CmPerM, -Y * CmPerM, Z * CmPerM); }
	inline FVector ToUE(const FVector& MapM) { return FVector(MapM.X * CmPerM, -MapM.Y * CmPerM, MapM.Z * CmPerM); }
	inline FVector ToMap(const FVector& UE) { return FVector(UE.X / CmPerM, -UE.Y / CmPerM, UE.Z / CmPerM); }

	/** Unreal yaw of something that points along a compass bearing. North is Unreal -Y, east is +X. */
	inline double YawFromBearing(double BearingDeg) { return BearingDeg - 90.0; }
	inline double BearingFromYaw(double YawDeg) { return YawDeg + 90.0; }

	/** Unit vector (Unreal space) pointing along a compass bearing, raised by Elevation degrees. */
	inline FVector DirFromBearing(double BearingDeg, double ElevationDeg = 0.0)
	{
		const double B = FMath::DegreesToRadians(BearingDeg), E = FMath::DegreesToRadians(ElevationDeg);
		return FVector(FMath::Sin(B) * FMath::Cos(E), -FMath::Cos(B) * FMath::Cos(E), FMath::Sin(E));
	}

	/** Where every run writes its results (-wbout=), or Saved/Run when not given. */
	WAYBILL_API const FString& OutDir();

	/** Content/Data: plain text the game reads at run time (staged as loose files). */
	WAYBILL_API FString DataDir();

	/** A shot list made by the game itself for this run (the gallery); empty otherwise. */
	WAYBILL_API FString& ShotListOverride();
}
