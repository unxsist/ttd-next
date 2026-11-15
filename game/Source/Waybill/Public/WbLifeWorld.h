// Ambient life, the world as those who walk it see it: derived from the map, never authored.
#pragma once

#include "CoreMinimal.h"

#include <memory>

class AWbTerrain;
class FWbRailSim;
namespace wb { struct Snapshot; }

/** A way that is not on the ground: over the footbridge (seen), or through a building (not seen). */
struct FWbLifeLink
{
	FVector2D A = FVector2D::ZeroVector, B = FVector2D::ZeroVector;   // its two ends, standing places
	TArray<FVector> Points;      // the way from A to B in map metres with real heights; empty = out of sight
	double Seconds = 5.0;        // how long somebody is out of sight
	double Length = 0.0;
	int32 CellA = -1, CellB = -1;
};

struct FWbLifePathPoint
{
	FVector2D P = FVector2D::ZeroVector;
	int32 Link = -1;             // >= 0: from here the link is taken to its other end (the next point)
	bool bReverse = false;       // the link is walked from B to A
};

/** A door: where somebody goes out of sight and comes back. */
struct FWbLifeDoor
{
	FVector2D Out = FVector2D::ZeroVector;    // standing place outside
	FVector2D In = FVector2D::ZeroVector;     // on the threshold
	double YawOut = 0.0;                      // compass radians, facing out of the door
	FName Building;
	FVector2D Centre = FVector2D::ZeroVector; // of the building
	uint8 Kind = 0;                           // 0 house, 1 shop, 2 inn, 3 church, 4 school, 5 smithy, 6 station, 7 farm or barn
	bool bPlatformSide = false;               // opens onto a platform
};

/** A run of platform beside one track. */
struct FWbLifePlatform
{
	FVector2D Start = FVector2D::ZeroVector;  // on the track centre line, at the low end of the run
	FVector2D Along = FVector2D(0, 1);        // unit, the way the run goes
	FVector2D Side = FVector2D(1, 0);         // unit, from the track to the platform
	double Length = 0.0;
	uint32 Station = 0;
	/** The standing place Dist along the run and Across from the track centre (1.55 = the edge, 4.0 = the back). */
	FVector2D At(double Dist, double Across) const { return Start + Along * Dist + Side * Across; }
};

/**
 * Everything is worked out once from what the map gives: the ground kinds, the distance fields the
 * ground already keeps (to hedges, fences and walls, to roads, to the track, to buildings), the
 * water's edge, the objects with their bounds and anchors, and the station tiles.
 *
 *  - A grid of 1 m cells: where a person can walk and what it costs (streets and lanes are cheap,
 *    standing crops dear), where stock cannot go, what is water.
 *  - Decks: platforms with their end ramps and road bridges are walked on above the ground.
 *  - Links: the footbridge (stairs, deck, stairs) and the way through the station building.
 *  - Doors, platforms, and the routes between any two places (A* on the grid, then straightened
 *    without leaving the kind of ground the route chose).
 *
 * Nobody is ever routed through a wall, a fence, a hedge, water, a building or along the rails;
 * the rails are crossed at level crossings and across a yard's sidings only.
 */
class WAYBILL_API FWbLifeWorld
{
public:
	enum : uint8 { Blocked = 1, Water = 2, Road = 4, Rails = 8, Deck = 16, Crossing = 32, Tight = 64, Soft = 128 };

	void Build(const AWbTerrain& InTerrain, FWbRailSim* Rail, bool bKeepPlaces = false);
	/** The same from a snapshot taken on the game thread: safe on a worker thread while nothing changes the land and the ground. */
	void BuildFrom(const AWbTerrain& InTerrain, std::shared_ptr<const wb::Snapshot> Snap, bool bKeepPlaces);
	bool IsValid() const { return NX > 0; }

	uint8 Flags(double X, double Y) const { const int32 C = CellOf(X, Y); return C >= 0 ? Flag[C] : uint8(Blocked); }
	bool Free(double X, double Y) const { return (Flags(X, Y) & Blocked) == 0; }
	/** Height of the walking surface above the ground: platforms, ramps, bridges. */
	double Lift(double X, double Y) const;
	/** Height of what somebody stands on at a place, metres. */
	double SurfaceZ(double X, double Y) const;
	double GroundZ(double X, double Y) const;
	/** Water surface and signed distance to the shore (negative in water); false far from water. */
	bool Shore(double X, double Y, float& OutDistance, float& OutWaterZ) const;

	/** Something that stands in the way and came to light after Build (a placed figure that cannot move). */
	void AddObstacle(const FVector2D& Pos, double Radius);

	/** For one search: whoever stands about just now is in the way too (x, y, radius). TempClear() puts the grid back. */
	void TempBlock(const TArray<FVector3d>& Discs);
	void TempClear();

	/** A route on foot. False when there is none (then nobody sets out). */
	bool FindPath(const FVector2D& From, const FVector2D& To, TArray<FWbLifePathPoint>& Out, double* OutLength = nullptr, bool bWide = false);
	/** After the last AddObstacle: marks the cells with something standing within a metre and a half (a cart keeps out of them). */
	void MarkTight();
	/** The nearest place to stand within MaxR metres. */
	bool NearestFree(FVector2D& InOut, double MaxR) const;
	/** A straight walk between two places is free (and stays on ground no dearer than MaxCost). */
	bool Clear(const FVector2D& A, const FVector2D& B, int32 MaxCost = 255) const;

	// ---- for the herds: a field is its parcel, less water, track, buildings and fences ----
	/** Tells one field from another (the ground's parcel at a place). */
	uint32 ParcelKey(double X, double Y) const;
	bool StockFree(double X, double Y) const;

	/** Set before Build when trolleys are moved about by the life: they are then not standing obstacles. */
	bool bThingsMove = false;
	TArray<FWbLifeLink> Links;
	TArray<FWbLifeDoor> Doors;
	TArray<FWbLifePlatform> Platforms;
	int32 NX = 0, NY = 0;
	int32 OX = 0, OY = 0;        // big maps and memory: the grid's south-west corner, map metres (the ground's window)
	int32 Searches = 0;
	double SearchMs = 0.0;

	/** A place given in an object's own space (Blender metres, front -Y), on the map. */
	static FVector2D ObjectToMap(const FVector2D& ObjectPos, double BearingDeg, const FVector2D& Local);

private:
	struct FDeck
	{
		FVector2D C, Ax, Ay;         // centre, unit axes
		double Hx = 0, Hy = 0;       // half sizes
		double Z0 = 0, Z1 = 0;       // lift at -Hy and +Hy
		double Crown = 0;            // added in the middle (a humpback bridge)
		bool bAbsolute = false;      // Z0, Z1 are heights, not lifts
	};
	int32 CellOf(double X, double Y) const
	{
		const int32 Cx = FMath::FloorToInt32(X) - OX, Cy = FMath::FloorToInt32(Y) - OY;
		return (Cx >= 0 && Cy >= 0 && Cx < NX && Cy < NY) ? Cy * NX + Cx : -1;
	}
	void AddDeck(const FDeck& D);
	bool Step(int32 From, int32 To) const;

	const AWbTerrain* Terrain = nullptr;
	TArray<uint8> Flag, Cost;
	TArray<float> CellLift;
	TArray<FDeck> Decks;
	TMultiMap<int32, int32> TileDecks;
	TMultiMap<int32, int32> CellLinks;
	// A* scratch, kept between searches
	TArray<float> G;
	TArray<int32> Parent;
	TArray<uint32> Stamp;
	uint32 SearchId = 0;
	TArray<TPair<int32, uint8>> Saved;
	uint8 Avoid = Blocked;       // what the search in hand may not enter
};
