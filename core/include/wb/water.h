// Water: what kind of water a tile is, which ships may use it, canals and locks
// (docs/mechanics/15-water.md, docs/core/api.md section 22).
#pragma once

#include <vector>

#include "wb/map.h"
#include "wb/types.h"

namespace wb {

// What a water tile is (the low two bits of Tile::ground_var on a Water tile; they are 0 on every
// natural water tile of the maps made before night 3, so those read as natural water).
enum WaterWork : u8 {
    kWorkNone = 0,  // natural water: a river, a pond, an estuary
    kWorkCanal = 1, // a canal: 6 m of water in a cut, copings 1 m above it, a towpath on one side
    kWorkLock = 2,  // a lock's tile
    kWorkSea = 3,   // natural water that is the sea (the county generator marks it)
};
constexpr u8 kWaterWorkMask = 0x03;
constexpr u8 kWaterEdgeShift = 2; // bits 2-3: an Edge (canal: its towpath side; lock: towards the high end)

// Which ships may use a tile (derived; docs/mechanics/15-water.md 4.1).
enum WaterClass : u8 { kWaterNone = 0, kWaterCanal = 1, kWaterRiver = 2, kWaterSea = 3 };

constexpr i32 kCanalDepth = 2;          // metres of water in a canal or lock
constexpr i32 kCanalBeamMm = 6000;      // canals and lock chambers take ships this wide at most
constexpr i32 kLockMinTiles = 3;
constexpr i32 kLockMaxTiles = 6;
constexpr i32 kLockMaxRise = 4;
constexpr i32 kCanalBankReach = 1;      // the land may lie this far below the copings (an embankment) ...
constexpr i32 kCanalCutReach = 3;       // ... and this far above them (a cutting)
constexpr i32 kQuayMaxTiles = 8;
constexpr i32 kQuayMaxHeight = 3;       // a quay's land stands at most this far over the water in front

inline bool is_water(const Tile& t) { return t.ground == static_cast<u8>(Ground::Water); }
inline u8 water_work(const Tile& t) { return is_water(t) ? static_cast<u8>(t.ground_var & kWaterWorkMask) : static_cast<u8>(kWorkNone); }
inline Edge water_work_edge(const Tile& t) { return static_cast<Edge>((t.ground_var >> kWaterEdgeShift) & 3u); }
inline u8 water_var(u8 work, int edge, u8 old_var = 0) {
    return static_cast<u8>((old_var & 0xF0u) | (work & kWaterWorkMask) | ((static_cast<u32>(edge) & 3u) << kWaterEdgeShift));
}
// A bridge deck over a tile (a rail bridge's, or a road's: core 1's kTileRoadDeck): its level, or kNoWater.
inline i32 deck_level(const Tile& t) { return (t.bridge != kAxisNone || (t.flags & kTileRoadDeck) != 0) ? t.bridge_level : kNoWater; }
// How much room a ship needs under a deck, metres over the water: a canal boat 2, anything bigger 7.
constexpr i32 kAirDraftCanal = 2;
constexpr i32 kAirDraftShip = 7;
inline bool is_natural_water(const Tile& t) { return is_water(t) && (water_work(t) == kWorkNone || water_work(t) == kWorkSea); }

// Natural water: how deep below the surface the lowest corner lies (0 on land), and whether the
// tile is open (at least two of its corners under the surface: a channel, not a reed edge).
i32 water_depth(const Map& m, i32 x, i32 y);
bool water_open(const Map& m, i32 x, i32 y);
u8 water_class(const Map& m, i32 x, i32 y);
inline bool water_is_sea(const Map& m, i32 x, i32 y) { return m.has_tile(x, y) && water_work(m.tile(x, y)) == kWorkSea; }

// ---- Locks ----------------------------------------------------------------------------------
enum class LockPhase : u8 {
    RestLow = 0,  // the chamber at the low level, the low gates open
    RestHigh = 1, // the chamber at the high level, the high gates open
    Closing = 2,  // both gates shutting (the open pair swings shut)
    Filling = 3,  // the chamber rising to the high level
    Emptying = 4, // the chamber falling to the low level
    Opening = 5,  // the gates at the level the chamber reached swinging open
};
constexpr u32 kLockGateTicks = 6 * kTicksPerSecond;   // to close or open a pair of gates
constexpr u32 kLockMetreTicks = 8 * kTicksPerSecond;  // to fill or empty a metre

struct Lock {
    u32 id = 0;        // the tile index of its low end tile (stable while it stands)
    u8 owner = 0;
    i16 x = 0, y = 0;  // its low end tile
    u8 up = 0;         // Edge: the direction from the low end towards the high end
    u8 length = 0;     // tiles
    i8 low = 0;        // water level beyond the low end (and of its tiles)
    u8 rise = 0;       // metres to the water beyond the high end
    LockPhase phase = LockPhase::RestLow;
    u8 heading = 0;    // 0 the chamber goes (or went) to low, 1 to high (what Closing leads to)
    u32 phase_from = 0; // ticks
    u32 phase_to = 0;
    u32 ship = kNoId;   // the ship in it, or that it is working for
    u32 idle_since = 0;
};
// The lock tile (x, y) belongs to: index into World::locks, or -1.
struct World;
i32 lock_index_at(const World& w, i32 x, i32 y);
// The chamber's surface now, in mm (between low and high as it fills or empties).
i32 lock_chamber_mm(const Lock& l, u32 tick);

// A coastal county's ports (docs/core/county.md, "The coast"): rows of 6 tiles of land whose fronts
// face east onto water dredged to sea depth. (x, y0) of each, from south to north.
std::vector<std::pair<i32, i32>> find_ports(const Map& map);

// ---- Tools (docs/core/api.md 22.2, 22.3) -------------------------------------------------------
struct Content;
struct Command;
namespace tool {
// A canal from tile (x0, y0) to (x1, y1): along x then y (bend_late: y then x). Its level is the water it
// starts from (on or beside its first tile), else the first tile's lowest corner less a metre.
Command drag_canal(const Map& map, const Content& content, i32 x0, i32 y0, i32 x1, i32 y1, bool bend_late = false);
// The same, following the land: where it rises or falls beyond the canal's reach, a lock of three
// tiles (rise 1 to 4 m) goes in, straight on (one command: one ghost, one price).
Command drag_waterway(const Map& map, const Content& content, i32 x0, i32 y0, i32 x1, i32 y1, bool bend_late = false);
Command lock(i32 x, i32 y, i32 up, i32 length);
// The best lock through or beside tile (x, y) (within 2 tiles): longest first, nearest. When none fits, a lock
// of three tiles at (x, y) all the same, whose plan says why (no water at an end, the land, ...).
Command suggest_lock(const Map& map, i32 x, i32 y);
} // namespace tool

} // namespace wb
