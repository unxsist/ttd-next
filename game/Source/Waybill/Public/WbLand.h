// The land's shape as it is drawn: smooth, with water carved in.
#pragma once

#include "CoreMinimal.h"
#include "WbMapData.h"

/**
 * Turns the simulation's stepped tile corners into the rolling surface the player sees, and
 * answers "how high is the ground here" for everything that stands on it.
 *
 *  - Between corners the height is a cubic B-spline of the corner levels: no visible tiles,
 *    no creases. It does not pass exactly through the corners (it is up to about half a level
 *    off on sharp ground), which is why ...
 *  - ... tiles marked flat (track, buildings, paving) pull the surface onto their exact tile
 *    plane, with a soft shoulder into the neighbours.
 *  - Water tiles become a bed below the water surface with a sloped bank; the shoreline is the
 *    intersection, rounded off, never the tile edge.
 *  - Beyond the map edge the land continues from the map's backdrop grid.
 *
 * All positions are map metres (x east, y north, z up). Queries are const and thread-safe.
 * This is presentation only: the simulation never reads it.
 */
class WAYBILL_API FWbLand
{
public:
	/** The detail region: where shore, bank and flat masks exist. Map metres. */
	static constexpr double DetailMin = -512.0;
	static constexpr double DetailSize = 1536.0;
	static constexpr double DetailCell = 2.0;
	static constexpr int32 DetailN = 768;
	/**
	 * CoreHeight, when given, is the simulation's own smooth surface (wb::present::Terrain through
	 * the bridge): exact under track and buildings, with tunnel cuts and the backdrop. The land
	 * then only adds what the simulation leaves to the renderer: the shape of the water's edge.
	 * Without it (the stand-in map) the surface is a spline of the corner levels.
	 */
	void Build(const TSharedRef<FWbMapData>& InMap, TFunction<double(double, double)> InCoreHeight = nullptr);
	/** After corner heights, water or flat flags changed inside a tile rectangle. */
	void RebuildMasks();

	const FWbMapData& GetMap() const { return *Map; }
	bool IsValid() const { return Map.IsValid(); }

	/** The drawn ground height. */
	double Height(double X, double Y) const;
	/** Signed distance to the shoreline in metres (negative in water) and the water surface height there. False far from any water. */
	bool Shore(double X, double Y, float& OutDistance, float& OutWaterZ) const;
	/**
	 * rail (site fit): the shore and the ground as they are seen. Inside a water tile the land can stand well
	 * above the water (the bank under a road bridge's approach, where the lane's level is held up to the bridge):
	 * that is bank, not river bed. Its kind is grass and its distance to the water follows its height above it,
	 * so the material and the ground cover grow it over down to the water. Elsewhere as Shore() and GroundAt().
	 */
	bool ShoreSeen(double X, double Y, float& OutDistance, float& OutWaterZ) const;
	void GroundSeen(double X, double Y, uint8& OutKind, uint8& OutVar) const;
	/** 1 where the surface is held on the exact tile plane. */
	float FlatWeight(double X, double Y) const;
	/** Ground kind and variation at a position (map tiles inside, backdrop cover outside). */
	void GroundAt(double X, double Y, uint8& OutKind, uint8& OutVar) const;

	double SmoothMapHeight(double X, double Y) const;   // the spline alone
	double TilePlaneHeight(double X, double Y) const;   // the simulation's exact surface
	double BackdropHeight(double X, double Y) const;

private:
	bool DetailSample(const TArray<float>& Raster, double X, double Y, float& Out) const;

	TSharedPtr<FWbMapData> Map;
	TFunction<double(double, double)> CoreHeight;
	TArray<float> ShoreSD;     // DetailN^2, metres, clamped
	TArray<float> ShoreWaterZ; // DetailN^2, metres
	TArray<float> FlatW;       // DetailN^2, 0..1
};
