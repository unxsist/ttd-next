// Aircraft and airports (docs/mechanics/18-aircraft-and-airports.md, docs/core/api.md 21).
//
// An airport is a fixed layout (Content::airports) placed as one station part. Aircraft fly
// between airports in integer state: position in 1/256 mm, heading as a binary angle, speed
// in Q16 mm per tick. Everything here is deterministic.
#pragma once

#include <string>
#include <vector>

#include "wb/types.h"

namespace wb {

// ---- Layouts (content/airports.wbdata) --------------------------------------------------
enum AirTile : u8 {
    kAirGrass = 0,  // '.'
    kAirRunway = 1, // 'R'
    kAirTaxi = 2,   // 'T'
    kAirHold = 3,   // 'H': taxiway beside the runway, where departures wait and arrivals leave it
    kAirApron = 4,  // 'A'
    kAirStand = 5,  // 'S'
    kAirBuilding = 6 // 'B'
};
enum AirSurface : u8 { kAirSurfaceGrass = 0, kAirSurfacePaved = 1, kAirSurfaceJet = 2 };

struct AirportObject {
    std::string asset;
    u16 x = 0, y = 0;              // south-west tile ...
    u8 w = 1, h = 1;               // ... and footprint and footprint, at the layout's rotation 0
    u8 rot = 0;                    // its own rotation at the layout's rotation 0
};

struct AirportLayout {
    std::string id;
    std::string name;
    i32 year_from = 0;
    u8 surface = kAirSurfaceGrass;
    u16 w = 0, h = 0;         // footprint at rotation 0 (x extent, y extent)
    u8 rw_x0 = 0, rw_w = 0;   // the runway's columns ...
    u16 rw_y0 = 0, rw_len = 0; // ... and rows
    u8 noise_side = 0;        // the noise footprint: the runway widened by this many tiles ...
    u16 noise_end = 0;        // ... and lengthened by this many beyond each end
    i32 price = 0;            // base price (Medium)
    u16 hangar_x = 0, hangar_y = 0; // the tile at the hangar door
    std::vector<u8> grid;     // AirTile per tile, row-major from the south row, w * h
    std::vector<AirportObject> objects;
    // Derived at load:
    std::vector<u32> stands;  // tile index (y * w + x) of each stand, in reading order (south first, then west)
    std::vector<u32> holds;   // tile index of each hold point, south first
    u8 at(i32 x, i32 y) const { return grid[static_cast<std::size_t>(y * w + x)]; }
};

// load_airports_text is in wb/content.h with the other content parsers.

// Footprint of a layout placed at rotation `rot` (0..3): its x and y extent in tiles.
inline void airport_extent(const AirportLayout& l, int rot, i32& w, i32& h) {
    w = (rot & 1) != 0 ? l.h : l.w;
    h = (rot & 1) != 0 ? l.w : l.h;
}
// A layout tile (lx, ly) at rotation 0 -> map tile offset from the footprint's south-west tile
// when placed at `rot` (quarter turns counter-clockwise).
inline void airport_to_map(const AirportLayout& l, int rot, i32 lx, i32 ly, i32& mx, i32& my) {
    switch (rot & 3) {
    case 0: mx = lx; my = ly; break;
    case 1: mx = l.h - 1 - ly; my = lx; break;            // (x, y) -> (-y, x)
    case 2: mx = l.w - 1 - lx; my = l.h - 1 - ly; break;
    default: mx = ly; my = l.w - 1 - lx; break;           // (x, y) -> (y, -x)
    }
}
inline void airport_from_map(const AirportLayout& l, int rot, i32 mx, i32 my, i32& lx, i32& ly) {
    switch (rot & 3) {
    case 0: lx = mx; ly = my; break;
    case 1: lx = my; ly = l.h - 1 - mx; break;
    case 2: lx = l.w - 1 - mx; ly = l.h - 1 - my; break;
    default: lx = l.w - 1 - my; ly = mx; break;
    }
}

// ---- Integer angles ------------------------------------------------------------------
// A binary angle: 65536 to the turn, 0 = north (+y), 16384 = east (+x): clockwise seen from above.
using Angle = u16;
constexpr i32 kAngleOne = 65536;
i32 isin_q14(Angle a); // sin * 16384
i32 icos_q14(Angle a);
Angle iatan2(i64 dx, i64 dy); // the heading from the origin towards (dx, dy) (x east, y north)
constexpr i32 angle_diff(Angle to, Angle from) { return static_cast<i16>(static_cast<u16>(to - from)); }

// ---- Aircraft ---------------------------------------------------------------------------
enum class AirPhase : u8 {
    InHangar = 0,    // bought, waiting for a free stand
    AtStand = 1,     // parked: unloading, loading
    TaxiOut = 2,     // pushback, then to the hold point
    HoldShort = 3,   // waiting for the runway
    TakeoffRoll = 4,
    Climb = 5,
    Cruise = 6,
    Descent = 7,
    Holding = 8,     // circling the hold fix
    Approach = 9,    // on the extended centre line, down the glide
    Landing = 10,    // flare, touch down, roll out to the exit
    TaxiIn = 11,     // to the stand
    Count = 12
};

// The flight figures of an aircraft type (VehicleType::air).
struct AirSpec {
    i32 approach_mm_s = 0;
    i32 cruise_level_m = 0;  // game altitude
    u8 runway_surface = 0;   // 0 grass (any runway), 1 paved only
    u16 runway_tiles = 0;    // length needed
    i32 landing_fee = 0;
    i32 climb_permille = 125; // gradient climbing (1 in 8)
    i32 sink_permille = 83;   // gradient descending (1 in 12)
    i32 turn_rate = 30;       // binary angle per tick in the air (5 degrees a second: game turns, tighter than a real rate-one turn)
};

// AirportState and Aircraft (the running state) are in wb/world.h.

} // namespace wb
