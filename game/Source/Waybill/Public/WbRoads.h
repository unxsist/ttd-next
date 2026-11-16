// The roads in the world: the network the map's road tiles make, and the ways traffic drives through each tile.
//
// One road tile is what the simulation states (docs/core/api.md, roads: class, the edges it continues by, its
// surface). Until the core's roads land, the map's ground kinds stand in: a dirt lane is a class 1 lane of earth,
// cobbles a class 2 street of setts, paving and gravel a yard or square that traffic does not drive into.
//
// The ways through a tile follow the road kit's geometry (docs/art/asset-contract.md, "Roads"): a vehicle enters
// by one edge and leaves by another, keeping left, on the lane centre its surface gives; a turn is a smooth curve
// from one lane to the other, a dead end a turn on the spot. Everything is in map metres (x east, y north).
#pragma once

#include "CoreMinimal.h"
#include "WbInstanceChunks.h"

class AActor;
struct FWbMapData;
namespace wb { class Map; }

namespace WbRoad
{
	// Edges, as the core numbers them: S 1, E 2, N 4, W 8. Index 0..3 is S, E, N, W (bit = 1 << index).
	constexpr int32 DX[4] = { 0, 1, 0, -1 };
	constexpr int32 DY[4] = { -1, 0, 1, 0 };
	inline int32 Opposite(int32 Edge) { return (Edge + 2) & 3; }
	/** The middle of an edge, from the tile's centre. */
	inline FVector2D EdgeMid(int32 Edge) { return FVector2D(DX[Edge] * 4.0, DY[Edge] * 4.0); }
	/** Unit, from that edge into the tile. */
	inline FVector2D Inward(int32 Edge) { return FVector2D(-DX[Edge], -DY[Edge]); }

	enum class ESurface : uint8 { Earth = 0, Gravel = 1, Cobbles = 2, Tarmac = 3, Marked = 4 };
}

/** One road tile. */
struct FWbRoadTile
{
	int32 X = 0, Y = 0;
	uint8 Edges = 0;          // S 1, E 2, N 4, W 8: the neighbours the road continues to (or the map's edge)
	uint8 Class = 1;          // 1 lane, 2 street, 3 main, 4 arterial
	uint8 Surface = 0;        // WbRoad::ESurface
	bool bCrossing = false;   // a level crossing: straight track across a straight road
	bool bDeck = false;       // Engine A (night 3): on a road bridge's deck (docs/core/api.md 20.4b), at DeckZ
	float DeckZ = 0.0f;
	int32 Degree() const { return FMath::CountBits(Edges); }
	FVector2D Centre() const { return FVector2D(X * 8.0 + 4.0, Y * 8.0 + 4.0); }
};

class WAYBILL_API FWbRoadNet
{
public:
	/**
	 * The road tiles of the simulation's map (Tile::road, docs/core/api.md 17.4). A map without any road (made before
	 * the core had them) has its lanes and cobbled streets read from the drawn ground's kinds instead. A straight
	 * road with track across it is a level crossing.
	 */
	void Build(const wb::Map& Rails, const FWbMapData& Ground, TFunctionRef<bool(int32 X, int32 Y)> HasTrack);
	bool IsFromCore() const { return bFromCore; }
	/**
	 * roads-engine: only these tiles' roads changed (a town's new street): they are read again in place. A tile whose road
	 * is gone stays in the list as a dead entry (no edges, class 0) so every index stays what it was. False when the net
	 * is not the simulation's (then Build again).
	 */
	bool Patch(const wb::Map& Rails, const TSet<FIntPoint>& Changed, TFunctionRef<bool(int32 X, int32 Y)> HasTrack);
	/** Track was laid or lifted: which road tiles are level crossings now. */
	void MarkCrossings(TFunctionRef<bool(int32 X, int32 Y)> HasTrack);

	const TArray<FWbRoadTile>& Tiles() const { return Roads; }
	int32 IndexAt(int32 X, int32 Y) const { const int32* I = Index.Find(FIntPoint(X, Y)); return I ? *I : INDEX_NONE; }
	/** The road tile beyond an edge of tile I, or INDEX_NONE (the map's edge, or no road there). */
	int32 Beyond(int32 I, int32 Edge) const { const FWbRoadTile& T = Roads[I]; return IndexAt(T.X + WbRoad::DX[Edge], T.Y + WbRoad::DY[Edge]); }

	/** Engine A (night 3): the deck's surface when (X, Y) (map metres) is on a road bridge's deck. */
	bool DeckAt(double X, double Y, double& OutZ) const
	{
		if (Decks.Num() == 0) { return false; }
		const float* Z = Decks.Find(FIntPoint(FMath::FloorToInt32(X / 8.0), FMath::FloorToInt32(Y / 8.0)));
		if (!Z) { return false; }
		OutZ = double(*Z);
		return true;
	}

	/** Half the gap between the two lanes' centres: how far left of the centre line traffic keeps. */
	static double LaneOffset(const FWbRoadTile& T);
	/** The way through tile T from edge In to edge Out (Out == In: it turns round), keeping left. */
	double WayLength(const FWbRoadTile& T, int32 In, int32 Out) const;
	/** A point S metres along that way (map metres) and the heading there (unit). */
	void WayPoint(const FWbRoadTile& T, int32 In, int32 Out, double S, FVector2D& OutPos, FVector2D& OutDir) const;
	/** roads-engine: the same, with the curvature there (1/m, + turning left), evaluated on the way's curve itself (no facets). */
	void WayPointK(const FWbRoadTile& T, int32 In, int32 Out, double S, FVector2D& OutPos, FVector2D& OutDir, double& OutCurvature) const;
	/** roads-engine: the tightest radius along that way (metres; a straight is very large). */
	double WayMinRadius(const FWbRoadTile& T, int32 In, int32 Out) const;
	/** roads-engine: two ways through a junction tile conflict when they end in the same lane or their lane lines cross. */
	bool WaysConflict(const FWbRoadTile& T, int32 InA, int32 OutA, int32 InB, int32 OutB) const;

private:
	// roads-engine: a cubic from lane end to lane end, sampled by arc length; points are evaluated on the cubic itself.
	struct FWay { TArray<FVector2D> Points; TArray<double> Along, Params; FVector2D C[4]; double Length = 0.0, MinRadius = 1e6; };
	static void Cubic(const FWay& W, double T, FVector2D& P, FVector2D& D1, FVector2D& D2);
	double ParamAt(const FWay& W, double S) const;
	mutable TMap<uint32, bool> Conflicts;
	const FWay& WayOf(int32 In, int32 Out, double Offset) const;

	TArray<FWbRoadTile> Roads;
	TMap<FIntPoint, int32> Index;
	TMap<FIntPoint, float> Decks;   // road bridge deck tiles and their deck's level
	bool bFromCore = false;
	mutable TMap<uint32, FWay> Ways;   // local ways by (in, out, offset in centimetres)
};

/**
 * The era's road kit laid on the net (docs/art/asset-contract.md, "Roads"): on every road tile the module its edges
 * ask for (straight, curve, t, x, end), turned in quarter turns, of the surface the decade gives, tilted onto the
 * ground's plane; the era's lamps on the furniture spots of every other street tile. A module that is not imported
 * yet is left out, and the ground's own lane shows there as before.
 */
class WAYBILL_API FWbRoadKit
{
public:
	/** Lays (or lays again) every module; cheap to call again when the decade or the roads change. */
	/** bDecadePaves: the decade decides the surfaces (a map without roads, or a year tried with decade.year). */
	/**
	 * rail (chunks): Near, when given, holds the tiles whose road changed since the last build: only they and the tiles
	 * beside them are looked at again (the rest keep what they were laid with). Without it, or when the era's surfaces
	 * or lamps changed since, every road tile is.
	 */
	void Build(AActor* Owner, const FWbRoadNet& Net, int32 Year, TFunctionRef<double(double X, double Y)> GroundAt, bool bDecadePaves = false,
		const TSet<FIntPoint>* Near = nullptr);
	/** The surface a tile shows in a year: the core's, or (until the core has roads) the decade's for its class. */
	static FName SurfaceName(const FWbRoadTile& T, int32 Year, bool bFromCore);
	/**
	 * rail (the decades): how much of the tile's width a straight of this road is paved (the kit's cross-section scaled
	 * across; 1 = kerb to the tile's edges). Lanes and streets are narrower than the tile, so a strip of verge or front
	 * grass shows either side (the road tile's own ground); main roads, shared streets and earth lanes keep the kit's width.
	 */
	static double Across(const FWbRoadTile& T, FName Family);
	/** The year and the source of surfaces the kit was last laid for (the traffic's lanes follow it). */
	static int32 LaidYear;
	static bool bLaidFromCore;
	static bool bLaidNarrow;   // roads.narrow, as the kit was last laid (read once a build, not per tile and vehicle)
	/** roads-engine: the road surfaces are drawn as geometry (FWbRoadSurface): the kit lays only its lamps and trees. */
	static bool bModulesOff;
	/** roads-engine: how far the drawn road surfaces lie above the land (vehicles ride on them by as much). */
	static constexpr double SurfaceLift = 0.08;
	static double RideLift() { return bModulesOff ? SurfaceLift : 0.0; }
	/** The module for a tile's edges and the quarter turns (anticlockwise) that fit it; NAME_None when none does. */
	static FName KindFor(uint8 Edges, int32& OutTurns);
	int32 Laid() const { return LaidCount; }
	int32 Missing() const { return MissingCount; }

private:
	FWbInstanceChunks Modules, Furniture;
	// rail (chunks): what each road tile was laid with, and its pieces, so a rebuild lays only the tiles that changed.
	struct FInst { FName Mesh; FTransform Xf; float Custom[16] = {}; };
	struct FLaidTile
	{
		uint32 Stamp = 0;
		TArray<FInst> Modules, Furniture;
		int32 Trees = 0, Lamps = 0;
		bool bMissing = false, bNarrowed = false;
	};
	TMap<FIntPoint, FLaidTile> LaidTiles;
	// rail (chunks): which road tiles have pieces in each component chunk, so a dirty chunk is put together from its own
	// tiles; the kit's totals, kept as tiles are laid and lifted; what the era asked of the kit at the last build.
	TMap<FIntPoint, TSet<FIntPoint>> ModuleTiles, FurnitureTiles;
	int32 LaidCount = 0, MissingCount = 0, NarrowedCount = 0, TreeCount = 0, LampCount = 0;
	uint32 EraKey = 0;
};
