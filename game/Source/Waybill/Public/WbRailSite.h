// The fit of the railway's structures to their site: which bridge a run gets, where a structure
// the map places stands, and the check that nothing drawn stands in the water, floats, is buried,
// leaves its station or fouls a track.
//
// Written after the first build laid a tall viaduct across a pond six metres below its deck and
// put platform ramps across the turnouts beyond the platform. Three rules came out of that:
//
//   1. A bridge is chosen by its clearance and assembled from a kit whose numbers are read from the
//      art's sidecars (docs/art/asset-contract.md, "Bridge kits"). Nothing about a kit is known here
//      but the algorithm.
//   2. Everything a station draws stays inside the station's own tiles and clear of every track's
//      loading gauge. What the player builds on the next tile is the player's business.
//   3. The check (FWbSiteFit) runs on every map load and after every change of the track, prints
//      one line per problem and a total. The total is zero on a map that is fit to ship.
#pragma once

#include "CoreMinimal.h"
#include "WbRailAssets.h"

#include "wb/map.h"
#include "wb/present/track_geom.h"

class AWbTerrain;
struct FWbPlacement;
struct FWbMapData;
struct FWbAssetInfo;
struct FWbWeatherInstance;

/** The site as a structure meets it: the drawn land and the water. Map metres, rail space. */
struct WAYBILL_API FWbSite
{
	static constexpr double NoWater = -1e9;

	TFunction<double(double, double)> Ground;   // the drawn land; under water, the bed
	TFunction<double(double, double)> Water;    // the water's surface, NoWater on dry land

	double GroundAt(double X, double Y) const { return Ground ? Ground(X, Y) : 0.0; }
	double WaterAt(double X, double Y) const { return Water ? Water(X, Y) : NoWater; }
	bool IsWet(double X, double Y) const { return WaterAt(X, Y) > GroundAt(X, Y) + 0.05; }
	/** What a thing let down from above meets first: the water where there is some, else the ground. */
	double SurfaceAt(double X, double Y) const { return FMath::Max(GroundAt(X, Y), WaterAt(X, Y)); }

	/** The site the terrain actor draws. Origin: the rail world's offset (WbRail::Origin()). */
	static FWbSite Of(const AWbTerrain* Terrain, const FVector& Origin = FVector::ZeroVector);
};

/** One bridge kit, as its pieces' sidecars describe it. Heights are relative to the deck (negative = below). */
struct WAYBILL_API FWbBridgeKit
{
	struct FSpan { FName Id; double Module = 8.0; };

	FName Name;
	double MinClearance = 0.0, MaxClearance = 1e9;   // the kit serves MinClearance <= C < MaxClearance
	double SpringingZ = -4.0;       // the top of the pier under the spans
	double ShaftUnit = 0.0;         // > 0: the pier is stacked from shaft units on a base
	TArray<FSpan> Spans;            // longest first
	FName Pier;                     // the one-piece pier
	double PierDepth = 0.0;         // its foot is this far below the deck
	TArray<FName> Shafts;           // the units, in the order to cycle them
	FName BaseLand, BaseWater;
	double BaseTop = 0.0, BaseDepth = 0.0;   // the plinth above and below its origin (the ground or water line)
	FName Abutment;
	double AbutmentDepth = 0.0, IntoBank = 5.0;
	double HalfWidth = 2.6;
	bool bRetired = false;          // the first viaduct's pieces, whose piers are part of the span and 17 m long

	bool IsUsable() const { return Spans.Num() > 0 && !Abutment.IsNone() && (bRetired || !Pier.IsNone() || (Shafts.Num() > 0 && !(BaseLand.IsNone() && BaseWater.IsNone()))); }
};

/** One bridge run, measured and laid out. */
struct WAYBILL_API FWbBridgePlan
{
	struct FPiece
	{
		FName Id;
		FWbRailFrame Frame;
	};
	struct FJoint
	{
		FVector At = FVector::ZeroVector;   // on the centre line at deck level
		double Ground = 0.0, Water = FWbSite::NoWater;
		double Top = 0.0, Foot = 0.0;       // of what stands there
	};

	FString Where;                 // "bridge at tile (25, 31), 10 tiles north, deck 9"
	double Clearance = 0.0;        // the deck over the lowest ground or water under the run
	const FWbBridgeKit* Kit = nullptr;
	TArray<FPiece> Pieces;
	TArray<FJoint> Joints;
	TArray<FString> Problems;
	FString Summary;               // one line for the log
};

namespace WbBridge
{
	/** Every kit the imported art describes, lowest clearance first; last the first viaduct's retired pieces as one kit, while they are still imported. */
	WAYBILL_API const TArray<FWbBridgeKit>& Kits();
	/**
	 * The kit whose range holds Clearance; below every range the lowest kit, above every range the highest.
	 * The retired pieces are chosen only when there is nothing else (or by WbSite::Before()). Null without art.
	 */
	WAYBILL_API const FWbBridgeKit* Choose(double Clearance, bool* bOutInRange = nullptr);
	/** Measures the run's clearance at every joint and mid-span, chooses its kit and lays spans, piers, bases and abutments. */
	WAYBILL_API FWbBridgePlan Plan(const wb::present::StructureRun& Run, const FWbSite& Site);
}

namespace WbSite
{
	/**
	 * Tune "sitefit.before = 1": everything is placed as the first build placed it (ramps on the tile beyond
	 * the platform, the tall viaduct under every bridge, the road bridge on the river bed), so the check
	 * can be shown what it is for. Never set in the game.
	 */
	WAYBILL_API bool Before();

	/** The map's tiles, read through whichever copy of the map the caller has. */
	struct FTiles
	{
		TFunction<int32(int32, int32)> Corner;   // level of a tile corner
		TFunction<int32(int32, int32)> Water;    // water level of a tile, or MIN_int32 on land
	};
	WAYBILL_API FTiles TilesOf(const FWbMapData& Map);
	WAYBILL_API FTiles TilesOf(const wb::Map& Map);

	/**
	 * Structures a map places that do not stand on the ground under their origin. A road bridge stands at
	 * the level of the land at the two ends of its footprint, where the lane meets it (the core's
	 * present::road_bridge_level_m), not on the river bed under its middle. A weir stands with its crest
	 * at the upper water level. False for everything else: it stands on the ground.
	 * BearingDeg: the compass direction the asset's front faces.
	 */
	WAYBILL_API bool SeatHeight(FName Asset, const FVector2D& Pos, double BearingDeg, int32 FootW, int32 FootH, const FTiles& Tiles, double& OutZ);
	/**
	 * The water line for the weathering of something the map places (FWbWeatherInstance::Ground, bInWater): set when
	 * it stands in water and the water meets its mesh. A weir piece takes its lower water from its sidecar's `water`
	 * block (its wing wall stands in two waters: the lower one is the line that shows). OriginZ: where its origin was
	 * put. True when it stands in water (then it gets no land-only parts either).
	 */
	WAYBILL_API bool WaterLine(const FWbAssetInfo& Info, const FVector2D& Pos, double OriginZ, const AWbTerrain* Terrain, FWbWeatherInstance& InOut);
	/** Sets Pos.Z of those placements. */
	WAYBILL_API void SeatMapStructures(TArray<FWbPlacement>& Placements, const FWbMapData& Map);
	/**
	 * A road bridge is shorter than its footprint: between the bank at each end of the footprint and the
	 * bridge's own end the lane needs ground to run on. Adds that made ground to the map (FWbPad): level
	 * with the bridge's road, as wide as the lane, falling away at its sides. Call before the land is built.
	 */
	WAYBILL_API void AddPads(FWbMapData& Map);
}

/**
 * The site-fit check. Things are added as they are laid (the lineside) or read from the map (its
 * buildings and railway props); Run() then tests every one of them:
 *   - against the loading gauge of every track: a box 1.5 m either side of the centre line (wider
 *     on a curve, by the throw of a coach) from just above the rails to 4.45 m above the sleepers.
 *     A structure the track passes through (a tunnel portal, a bridge deck, a footbridge, the goods
 *     shed) declares the opening it leaves;
 *   - a station's own things against the station's tiles;
 *   - what stands on the ground against the ground and the water;
 *   - tunnel portals against the hill, bridges against their kit (WbBridge::Plan's findings).
 * Fouls() answers the first question for one thing before it is placed: optional furniture
 * (a telegraph pole, a water crane) is simply left out where it would not fit.
 */
class WAYBILL_API FWbSiteFit
{
public:
	struct FItem
	{
		FName Asset;
		FWbRailFrame Frame;
		uint16 Station = 0;        // drawn by this station: must stay inside its tiles
		bool bStands = false;      // stands on the ground: must not float, be buried or stand in water
		bool bMapObject = false;   // placed by the map, not laid by the renderer
	};

	/** Forgets everything and reads the tracks. Call before anything is added. */
	void Begin(const wb::Map& Map, const wb::present::TrackGeometry& Geometry);
	void Add(FName Asset, const FWbRailFrame& Frame, uint16 Station = 0, bool bStands = false, bool bMapObject = false);
	void AddProblem(const FString& Line) { Problems.Add(Line); }
	void AddPortal(const FWbRailFrame& Frame, const FString& Where) { Portals.Add({ Frame, Where }); }

	/** True when Asset placed at Frame would stand in a track's loading gauge. */
	bool Fouls(FName Asset, const FWbRailFrame& Frame, FString* OutWhy = nullptr) const;
	/** True when a point lies inside something already added whose id starts with Prefix (a platform, say). */
	bool InsideAny(const FVector& Point, const TCHAR* Prefix, FName* OutAsset = nullptr) const;

	/** Tests everything added, logs one line per problem and the total, and returns the total. */
	int32 Run(const wb::Map& Map, const FWbSite& Site);
	const TArray<FString>& GetProblems() const { return Problems; }
	int32 NumItems() const { return Items.Num(); }

private:
	struct FGauge      // a metre of one track's loading gauge
	{
		FVector C;                 // centre of the box
		FVector R, T, N;           // across (right), along, up: unit
		float HalfWidth = 1.5f;
		FVector2f On;              // the point of the centre line, for the report
	};
	struct FPortal { FWbRailFrame Frame; FString Where; };

	void Near(const FBox& MapBox, TArray<int32>& Out) const;

	TArray<FGauge> Gauge;
	TMap<int64, TArray<int32>> Grid;   // gauge boxes by 8 m tile
	TArray<FItem> Items;
	TArray<FPortal> Portals;
	TArray<FString> Problems;
};
