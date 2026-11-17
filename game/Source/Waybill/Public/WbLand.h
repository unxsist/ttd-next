// The land's shape as it is drawn: smooth, with water carved in.
#pragma once

#include "CoreMinimal.h"
#include "WbMapData.h"
#include "WbTownGreens.h"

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
	/**
	 * The detail region: where shore, bank and flat masks exist. Map metres. It is the map and 512 m
	 * round it: 1536 m for Hollowbrook, 3072 m for a county of 256 tiles (Build sets the size).
	 */
	static constexpr double DetailMin = -512.0;
	static inline double DetailCell = 2.0;   // big maps and memory: 4 m past 8 km, 8 m past 16 km (Build)
	static inline bool bNarrowBanks = true;  // water: on coarse cells the land beside narrow water keeps its own shore distance (water.narrow_banks)
	static inline bool bDryLift = true;      // water: dry land stands above the water's sheet (tune water.dry_lift, read in Build)
	static inline bool bSmoothShore = true;  // water (night 5): the shoreline from the tiles' smoothed outline, on every cell size (water.smooth_shore)
	static inline double DetailSize = 1536.0;
	static inline int32 DetailN = 768;
	/**
	 * CoreHeight, when given, is the simulation's own smooth surface (wb::present::Terrain through
	 * the bridge): exact under track and buildings, with tunnel cuts and the backdrop. The land
	 * then only adds what the simulation leaves to the renderer: the shape of the water's edge.
	 * Without it (the stand-in map) the surface is a spline of the corner levels.
	 */
	void Build(const TSharedRef<FWbMapData>& InMap, TFunction<double(double, double)> InCoreHeight = nullptr);
	/** After corner heights, water or flat flags changed inside a tile rectangle. */
	void RebuildMasks();
	void SmoothShore(const TArray<uint8>& Wet, int32 N);   // water (night 5): ShoreSD from the smoothed outline (bSmoothShore)
	/**
	 * rail (building): after the flat flags of the tiles in [X0..X1] x [Y0..Y1] changed (track was laid or
	 * lifted) and nothing else: only the flat weights round those tiles are worked out again.
	 */
	void UpdateFlat(int32 X0, int32 Y0, int32 X1, int32 Y1);
	/** rail (the decades): the town's yards again over a tile rectangle (and two tiles round it, when guessed). */
	void UpdateTownLawn(int32 X0, int32 Y0, int32 X1, int32 Y1) { MarkTownLawn(X0, Y0, X1, Y1); }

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
	/** rail (river bed): the bed's height Out metres out from the shore under water whose surface is at WaterZ. */
	static double RiverBed(double WaterZ, double Out);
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
	float FlatAt(double X, double Y, float Shoulder) const;   // 1 on a flat tile, falling to 0 over Shoulder metres beside it
	/**
	 * rail (building): earthworks. On a tile with a formation the ground is the formation; beside it the
	 * natural ground is kept between a bank falling away from the formation's edge and a cutting's side
	 * rising from it (both at 1 in 1.5), so fill and cut appear as the plan priced them.
	 */
	double Earthworks(double X, double Y, double Natural) const;
	/** water (2026-11-16): made ground under a quay or a shipyard (FWbMapData::DockWater): a level deck over the water it faces,
	 *  its back and sides falling 1 in 1.5 to the land; nothing beyond its front edge (the quay's wall stands there). */
	double DockFill(double X, double Y, double Natural) const;
	void MarkFormations(int32 X0, int32 Y0, int32 X1, int32 Y1);

	TSharedPtr<FWbMapData> Map;
	TFunction<double(double, double)> CoreHeight;
	TArray<float> ShoreSD;     // DetailN^2, metres, clamped
	TArray<float> ShoreWaterZ; // DetailN^2, metres
	TArray<float> FlatW;       // DetailN^2, 0..1
	TArray<uint8> NearFormation;   // per tile: 1 when a tile within two tiles of it has a formation
	// rail (the decades): per tile, the town's yard (wb::Yard: 1 lawn, 2 paving, 3 parking, 4 garden; 0 none): the core's
	// (FWbMapData::Yard), or on a map without them a lawn on any field, meadow or pasture with a building within two tiles.
	// Built with the masks, redone round changes.
	TArray<uint8> TownLawn;
	void MarkTownLawn(int32 X0, int32 Y0, int32 X1, int32 Y1);
	// perf-cpu: the made-ground pads (FWbMapData::Pads) by 32 m cell over the map, as offsets into one list: every height
	// and ground lookup looked at all of them (hundreds on a 32 km region), and the land is looked up everywhere.
	static constexpr double PadCellM = 32.0;
	int32 PadGridW = 0, PadGridH = 0;
	TArray<int32> PadCellStart, PadCellItems;
	void IndexPads();
	TArrayView<const int32> PadsNear(double X, double Y) const
	{
		const int32 CX = FMath::FloorToInt32(X / PadCellM), CY = FMath::FloorToInt32(Y / PadCellM);
		if (CX < 0 || CY < 0 || CX >= PadGridW || CY >= PadGridH) { return TArrayView<const int32>(); }
		const int32 C = CY * PadGridW + CX;
		return TArrayView<const int32>(PadCellItems.GetData() + PadCellStart[C], PadCellStart[C + 1] - PadCellStart[C]);
	}
public:
	/** rail (the decades): a building stands within two tiles of tile (X, Y) (a street there is a town street). */
	bool NearBuilding(int32 X, int32 Y) const;
	/** rail (the decades): the town's yard on tile (X, Y) (wb::Yard; 0 none). */
	uint8 YardAt(int32 X, int32 Y) const { return X >= 0 && X < Map->W && TownLawn.IsValidIndex(Y * Map->W + X) ? TownLawn[Y * Map->W + X] : 0; }
	/**
	 * rail (the decades): the ground kind a tile of kind Kind shows with its yard: forecourts and parking courts as paving.
	 * parks item (2026-11-16): back gardens as garden (each plot its own, GreenTagAt); lawns, parks, estate greens and the
	 * open land a town shuts in as park (23: mown lawn, with the parks' paths, wb_ground.py), never as meadow or field.
	 */
	static constexpr uint8 GroundPark = 23;
	uint8 YardGround(int32 X, int32 Y, uint8 Kind) const
	{
		if (const uint8 G = Greens.IsValid() ? Greens->GreenAt(X, Y) : 0) { return G == FWbTownGreens::Garden ? uint8(EWbGround::Garden) : GroundPark; }
		const uint8 Yard = YardAt(X, Y);
		return Yard == 0 ? Kind : (Yard == 2 || Yard == 3) ? uint8(EWbGround::Paving) : Yard == 1 ? GroundPark : uint8(EWbGround::Garden);
	}
	/** parks item: what the open town ground is (FWbTownGreens::EGreen) and its tag (a plot's tone, a park's paths and mowing). */
	uint8 GreenAt(int32 X, int32 Y) const { return Greens.IsValid() ? Greens->GreenAt(X, Y) : 0; }
	uint8 GreenTagAt(int32 X, int32 Y) const { return Greens.IsValid() ? Greens->TagAt(X, Y) : 0; }
	/** parks item: the town greens, worked out with the yards (Build); AWbGameMode places their dressing and keeps them in step. */
	TSharedPtr<FWbTownGreens> Greens;
	const TArray<uint8>& GetTownLawn() const { return TownLawn; }
private:
};
