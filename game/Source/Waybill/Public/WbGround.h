// What the ground knows about its surroundings: parcels, and how far it is to everything.
#pragma once

#include "CoreMinimal.h"
#include "WbMapData.h"
#include "Math/Float16.h"

class FWbLand;
struct FWbTrackLine;

/**
 * The map says what kind of ground each 8 m tile is. Real land is not made of tiles: a field has
 * a headland and a ragged margin, a lane is two ruts with grass between, grass is worn bare at a
 * gate and rank at the foot of a hedge. All of that depends on what is *near*, so this class
 * works out, once per map (and again when the land changes):
 *
 *  - **Parcels.** Tiles of the same worked ground (pasture, a crop) that touch without a hedge,
 *    fence or wall between them are one field. Each field gets a tone, a "date" (how far along
 *    its crop is compared with its neighbours), the direction of its rows and its stage.
 *    Natural ground (grass, meadow, wood floor) is one continuous cover and never shows tiles.
 *  - **Distance fields** at 0.5 m per cell over the map and a margin, in metres:
 *      Edge      to the nearest field boundary (where the margin, the verge and the headland are)
 *      Barrier   to the nearest hedge, fence or wall
 *      Road      to the centre line of the nearest lane or street (yards and squares count as 0)
 *      Track     to the nearest railway centre line on the ground
 *      Building  to the nearest wall of a building
 *    and three masks, 0 to 1:
 *      Tree      under a tree's crown
 *      Wear      trodden by feet, hooves and wheels: gateways, troughs, doors, paths to the street
 *      Wet       low and damp: hollows, flat ground beside water, round troughs
 *
 * The terrain material reads them as two textures (Encode); the growth scatter reads them here.
 * Everything is exact distance to the map's own lines (no rasterised masks), so a rut 25 cm
 * wide stays 25 cm wide.
 *
 * Scaling. Hollowbrook (64 x 64 tiles) is one 1280 x 1280 pair of textures, built in well under
 * a second. A 2048 x 2048 map would hold these per terrain chunk (128 x 128 cells for a 64 m
 * chunk, 128 KB for both textures) around the camera only; every field here is local (nothing
 * reaches further than 24 m), so a chunk can be built from its own tiles and a three-tile rim.
 */
/** big maps and memory: the fields are stored as half floats (2 cm at 16 m; half the memory of float). */
using FWbField = TArray<FFloat16>;

class WAYBILL_API FWbGround
{
public:
	static constexpr double Cell = 0.5;
	static constexpr double Margin = 64.0;
	static constexpr float MaxEdge = 16.0f;
	static constexpr float MaxBarrier = 8.0f;
	static constexpr float MaxRoad = 8.0f;
	static constexpr float MaxTrack = 16.0f;
	static constexpr float MaxBuilding = 8.0f;

	struct FParcel
	{
		uint8 Kind = 0;
		uint8 Tone = 128;    // brightness and hue: no two neighbours alike
		uint8 Date = 128;    // sown, grazed or cut earlier or later than the field next door
		uint8 Angle = 0;     // direction of the rows, 0..255 = 0..180 degrees from east, counter-clockwise
		uint8 Stage = 0;     // the tile's crop stage bits (0 follows the season)
		uint8 Hash = 0;      // tells parcels apart in the kind map
		int32 Tiles = 0;
	};

	/**
	 * Works everything out. Window (map metres), when valid, limits the fields to that square (big maps and memory:
	 * the terrain keeps one round the camera and builds the next on a worker thread); otherwise the map and its margin.
	 * Parcels always cover the whole map.
	 */
	void Build(const FWbLand& Land, const TArray<FWbTrackLine>& TrackLines, const FBox2D& Window = FBox2D(ForceInit));
	bool IsValid() const { return N > 0; }

	int32 N = 0;             // cells per side
	double Min = 0.0;        // west edge, map metres
	double MinYM = 0.0;      // south edge, map metres (the window need not sit on the diagonal)
	bool bWindowed = false;  // a square round the camera (Build's Window), not the whole map
	static constexpr double FadeM = 96.0;   // a window's textures fade to "far from everything" over this much of its edge
	double Size() const { return N * Cell; }

	// Row 0 is the south edge. Distances are clamped at the Max values above (Road at 24 m here, 8 m in the texture).
	FWbField Edge, Barrier, Road, Track, Building, Tree, Wear, Wet;

	/** Bilinear sample of a field at a map position; Outside beyond the region. */
	float Sample(const FWbField& Field, double X, double Y, float Outside) const;

	/** The field a position lies in. Beyond the map: one made up per patch of backdrop. */
	FParcel ParcelAt(double X, double Y) const;

	/**
	 * The two textures the material reads, row 0 at the north (Unreal +Y runs south):
	 *   A: R Edge / 16 m, G Barrier / 8 m, B Wear, A Wet
	 *   B: R Road / 8 m,  G Track / 16 m,  B Building / 8 m, A Tree
	 * The outermost ring of texels is "far from everything", so clamped sampling beyond the region is right.
	 */
	void Encode(TArray<FColor>& OutA, TArray<FColor>& OutB) const;

	/**
	 * rail (building): track was laid or lifted inside the rectangle (map metres) and nothing else changed.
	 * The Track field is worked out again there and for 16 m round it, and the same texels of texture B are
	 * encoded again into PixelsB. Out: the texel rectangle to upload (X, Y of its top-left texel, width, height).
	 */
	void UpdateTrack(const TArray<FWbTrackLine>& TrackLines, double MinX, double MinY, double MaxX, double MaxY, TArray<FColor>& PixelsB, FIntRect& OutTexels);

	/** Gateways, for the growth scatter and for paths: position and the direction through the gate. */
	struct FGate { FVector2D Pos; FVector2D Through; };
	TArray<FGate> Gates;

private:
	void SplatSegment(FWbField& Field, const FVector2D& A, const FVector2D& B, float MaxD) const;
	void SplatBox(FWbField& Field, const FVector2D& Centre, const FVector2D& LocalMin, const FVector2D& LocalMax, double YawCw, float MaxD) const;
	void SplatCapsule(FWbField& Field, const FVector2D& A, const FVector2D& B, double R0, double R1, float Value) const;

	const FWbMapData* Map = nullptr;
	TArray<int32> TileParcel;
	TArray<FParcel> Parcels;
};
