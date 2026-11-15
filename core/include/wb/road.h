// Roads the player builds, road stops and depots, road vehicles (docs/core/api.md 20,
// docs/mechanics/14-road-vehicles.md section 7). Keep left.
#pragma once

#include <vector>

#include "wb/command.h"
#include "wb/map.h"
#include "wb/types.h"

namespace wb {

// ---- Prices (Medium base; the tier scales them) ----------------------------------
namespace road_balance {
constexpr i64 kPriceArm[5] = {0, 30, 40, 70, 110}; // per arm laid, by class: lane, street, main road, arterial
constexpr i64 kPriceCrossing = 150;    // a level crossing (the road across a track)
constexpr i64 kPriceDriveThrough = 300;
constexpr i64 kPriceBay = 900;
constexpr i64 kPriceRoadDepot = 1200;
constexpr i64 kSalvagePercent = 20;    // back on removal
constexpr i64 kUpkeepArm = 2;          // a year, for the company's own arms
constexpr i64 kUpkeepDriveThrough = 20;
constexpr i64 kUpkeepBay = 40;
constexpr i64 kUpkeepRoadDepot = 150;
constexpr i32 kMaxClimbM = 3;          // a road tile's corners differ by at most this
} // namespace road_balance

// ---- Movements through a tile (keeping left) ----------------------------------------
constexpr i32 kRoadLaneMm = 1500;   // the lane centre off the road's centre line, for lengths
constexpr i32 kRoadMinGapMm = 1500; // between bumpers
constexpr u16 kMoveLenMm[7] = {8000, 3927, 8639, 12712, 12712, 4000, 4000}; // by RoadMove
// RoadMove for coming in by edge `entry` and leaving by `exit` (equal: turning round).
constexpr u8 road_move_of(u8 entry, u8 exit) {
    const u8 d = static_cast<u8>((exit - entry) & 3u);
    return d == 0 ? 3 : (d == 2 ? 0 : (d == 3 ? 1 : 2)); // kMoveTurn, kMoveStraight, kMoveLeft, kMoveRight
}
// Speed caps, mm/s: the road's by its surface and class, and the movements'.
constexpr i32 road_speed_mm_s(u16 road) {
    const u8 s = road_surface(road);
    if (road_class(road) >= kRoadArterial && s >= kSurfaceTarmac) return 30556; // 110 km/h
    return s == kSurfaceEarth ? 8333 : (s <= kSurfaceSetts ? 13889 : (s == kSurfaceTarmac ? 22222 : 27778)); // 30, 50, 80, 100
}
constexpr i32 kMoveSpeedMmS[7] = {0, 4167, 5556, 2222, 2222, 4167, 4167}; // 0: the road's
// The surface a new road of this class gets in a calendar year (docs/mechanics/14 7.1).
constexpr u8 road_era_surface(i32 cls, i32 year) {
    if (cls >= kRoadMain) return year < 1920 ? kSurfaceGravel : (year < 1950 ? kSurfaceTarmac : kSurfaceMarked);
    if (cls == kRoadStreet) return year < 1920 ? kSurfaceGravel : kSurfaceTarmac;
    return year < 1900 ? kSurfaceEarth : (year < 1950 ? kSurfaceGravel : kSurfaceTarmac);
}

// One tile of a BuildRoad or RemoveRoad command: the arms laid or taken away (S 1, E 2, N 4, W 8).
struct RoadItem {
    i32 x = 0;
    i32 y = 0;
    u8 arms = 0;
    bool deck = false; // BuildRoad: this tile is a bridge deck (a straight; the run of decks spans from bank to bank)
};
constexpr i32 kRoadBridgeMaxTiles = 16; // the longest road bridge
void road_items_of(const Command& c, std::vector<RoadItem>& out);

namespace cmd {
// a0 class (1 lane .. 4 arterial), a1 surface (-1: the era's); ext: x, y, arms per tile.
Command build_road(const std::vector<RoadItem>& items, i32 cls = kRoadStreet, i32 surface = -1);
Command remove_road(const std::vector<RoadItem>& items);
// kind: kPartBusStop, kPartLorryStop (on a straight road; rot ignored), kPartBusBay, kPartLorryBay (on free
// land, opening to edge rot). station: -1 join the company's station within 4 tiles, -2 a new one, else that one.
inline Command build_road_stop(i32 x, i32 y, i32 kind, i32 rot, i32 station = -1) { return make(CmdType::BuildRoadStop, x, y, kind, rot, station); }
inline Command remove_road_stop(i32 x, i32 y) { return make(CmdType::RemoveRoadStop, x, y); }
inline Command build_road_depot(i32 x, i32 y, i32 door) { return make(CmdType::BuildRoadDepot, x, y, door); }
inline Command buy_road_vehicle(u32 line, u32 depot) { return make(CmdType::BuyRoadVehicle, static_cast<i32>(line), static_cast<i32>(depot)); }
inline Command sell_road_vehicle(u32 v) { return make(CmdType::SellRoadVehicle, static_cast<i32>(v)); }
inline Command road_vehicle_set_line(u32 v, u32 line) { return make(CmdType::RoadVehicleSetLine, static_cast<i32>(v), static_cast<i32>(line)); }
inline Command road_vehicle_to_depot(u32 v, u32 depot = kNoId) { return make(CmdType::RoadVehicleToDepot, static_cast<i32>(v), static_cast<i32>(depot)); }
} // namespace cmd

namespace tool {
struct RoadDragOptions {
    bool bend_late = false; // false: along x first, then y; true: along y first
    i32 cls = kRoadStreet;  // kRoadStreet or kRoadMain (lanes and arterials too)
    i32 surface = -1;       // -1: the era's
    // Find a way round water, buildings, stations, steep ground and track it cannot cross (the
    // cheapest, preferring roads that are there and few bends) instead of the one-corner route. When
    // there is none, the one-corner route is returned and its plan says what is in the way.
    bool route = false;
    // Bridge water (and ground too low for the road) on a straight stretch from bank to bank, up to
    // kRoadBridgeMaxTiles, where both banks are at one level.
    bool bridges = true;
};
// A road from tile (ax, ay) to tile (bx, by): along the axes with at most one right-angle corner.
// Every tile of the route gets the arms that join it to its neighbours on the route.
Command drag_road(const Map& map, i32 ax, i32 ay, i32 bx, i32 by, const RoadDragOptions& opt = {});
// A stop where the pointer is (tile x, y), the way a player means it: on a road tile, a drive-through
// stop (a bus stop for passenger kinds, else a lorry stop); on free land, a bay facing the road beside it
// (a straight road first, then the edge nearest the pointer's position within the tile, x_mm/y_mm; -1 none).
// `lorry`: a lorry stop or bay rather than a bus one. The station is joined as cmd::build_road_stop says.
Command road_stop(const Map& map, i32 x, i32 y, bool lorry, i32 x_mm = -1, i32 y_mm = -1, i32 station = -1);
// A road depot at (x, y), its door facing the road beside it (as road_stop's bays).
Command road_depot(const Map& map, i32 x, i32 y, i32 x_mm = -1, i32 y_mm = -1);
// The same route as a RemoveRoad command, for the arms that are there.
Command drag_road_remove(const Map& map, i32 ax, i32 ay, i32 bx, i32 by, const RoadDragOptions& opt = {});
} // namespace tool

} // namespace wb
