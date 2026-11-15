// Stations made of parts (docs/core/api.md 20.1): a station's platforms (Station::tiles) and its
// other parts, each a rectangle of tiles (road stops and bays, quays, an airport). Catchment,
// acceptance, ratings and waiting cargo belong to the station, whatever part a vehicle uses.
#pragma once

#include "wb/content.h"
#include "wb/types.h"

namespace wb {

enum StationPartKind : u8 {
    kPartRail = 0,      // views only: the platforms stay Station::tiles
    kPartBusStop = 1,   // drive-through, on a straight road tile: a place at each kerb
    kPartLorryStop = 2, // the same for lorries
    kPartBusBay = 3,    // off the road, opening onto it: two places side by side
    kPartLorryBay = 4,
    kPartQuay = 5,      // core 4 (water): a row along the shore, rot = the edge facing the water
    kPartAirport = 6,   // core 5 (air): one part for the whole layout, extra = the layout
    kPartKinds = 7
};

struct StationPart {
    u8 kind = 0;          // StationPartKind
    i16 x0 = 0, y0 = 0;   // south-west tile
    u16 w = 1, h = 1;     // tiles along x and y (an airport is hundreds long)
    // A drive-through stop: 0 the road runs north-south, 1 east-west. A bay, a quay: the edge its
    // opening faces (0 S, 1 E, 2 N, 3 W: the MapObject::rot sense, the art's -Y front faces it).
    u8 rot = 0;
    i16 built_year = 0;   // the calendar year it was built (its look)
    u32 extra = 0;        // per kind (an airport's layout)
    bool contains(i32 x, i32 y) const { return x >= x0 && y >= y0 && x < x0 + w && y < y0 + h; }
};

constexpr bool part_is_road(u8 kind) { return kind >= kPartBusStop && kind <= kPartLorryBay; }
constexpr bool part_is_bay(u8 kind) { return kind == kPartBusBay || kind == kPartLorryBay; }
constexpr bool part_is_drive_through(u8 kind) { return kind == kPartBusStop || kind == kPartLorryStop; }
constexpr bool part_for_buses(u8 kind) { return kind == kPartBusStop || kind == kPartBusBay; }

constexpr i32 kStationJoinTiles = 4;     // a new part joins the company's station this near (nearest first)
constexpr i32 kStationJoinFarTiles = 16; // ... or a station named, this near
constexpr i32 kRoadStopPlaces = 2;       // standing places of a road part: one per direction, or two side by side

// How far round its tiles a part collects and delivers (a platform tile: balance::kReachTiles).
constexpr i32 part_reach_tiles(u8 kind) {
    switch (kind) {
    case kPartBusStop:
    case kPartLorryStop:
    case kPartBusBay:
    case kPartLorryBay: return 8;
    case kPartQuay: return 8;
    case kPartAirport: return 40; // an airport draws on a wide area (320 m round its whole field): people come to it from the town
    default: return 12;
    }
}

// Does a part of this kind handle the cargo? Bus parts: passengers and mail; lorry parts: freight
// and mail; quays and airports: everything (their owners narrow it).
inline bool part_takes(const Content& c, u8 kind, i32 cargo) {
    if (!part_is_road(kind)) return true;
    if (cargo == c.mail) return true;
    return part_for_buses(kind) ? cargo == c.passengers : cargo != c.passengers;
}

// The mode of vehicle a part serves.
constexpr u8 part_mode(u8 kind) { return part_is_road(kind) ? kModeRoad : (kind == kPartQuay ? kModeWater : (kind == kPartAirport ? kModeAir : kModeRail)); }

// Comfort a part adds to its station (the rating's room-to-wait term).
constexpr i32 part_comfort(u8 kind) { return part_is_road(kind) ? 30 * kRoadStopPlaces : 0; }

} // namespace wb
