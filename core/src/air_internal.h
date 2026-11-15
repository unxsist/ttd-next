// Internal interfaces of the air module (docs/mechanics/18). Not installed.
#pragma once

#include "wb/world.h"

namespace wb {

// A runway used in one direction: threshold (where aircraft land and start the roll), far end,
// the heading of travel, in mm on the map.
struct RunwayGeo {
    i64 tx = 0, ty = 0; // threshold
    i64 ex = 0, ey = 0; // far end
    Angle heading = 0;
    i64 len_mm = 0;
    i64 level_mm = 0;
};
// An aircraft type's holding circle at a runway end: tangent to the extended centre line at the
// entry point P, flown with left turns.
struct HoldGeo {
    i64 px = 0, py = 0; // the entry point
    i64 p_along = 0;    // its distance along the runway direction from the threshold (negative)
    i64 cx = 0, cy = 0; // the circle's centre
    i64 r = 0;          // its radius, mm
};

void airport_point_mm(const AirportLayout& l, const AirportState& ap, i64 lx_mm, i64 ly_mm, i64& x_mm, i64& y_mm);
void airport_tile_centre_mm(const AirportLayout& l, const AirportState& ap, i32 lx, i32 ly, i64& x_mm, i64& y_mm);
Angle airport_north(const AirportState& ap); // the map heading of the layout's north (the runway, end 0)
RunwayGeo runway_geo(const AirportLayout& l, const AirportState& ap, u8 end);
void runway_frame(const RunwayGeo& g, i64 x_mm, i64 y_mm, i64& along, i64& across);
void runway_point(const RunwayGeo& g, i64 along, i64 across, i64& x_mm, i64& y_mm);
HoldGeo hold_geo(const RunwayGeo& g, const VehicleType& vt);
u32 departure_hold(const AirportLayout& l, u8 end);

AirportState* airport_of_station(World& w, u32 station);
const AirportState* airport_of_station(const World& w, u32 station);
bool aircraft_fits(const World& w, const VehicleType& vt, const AirportState& ap); // the runway suits the type
const VehicleType* aircraft_type(const World& w, const Aircraft& a);
Angle wind_heading(const World& w, u32 month);
u8 wind_end_for(const World& w, const AirportState& ap);

// air.cpp
void air_step(World& w);                   // once a tick, after the trains
void aircraft_step(World& w, u32 slot);
void air_grant_runways(World& w);

// air_economy.cpp
void aircraft_exchange(World& w, Aircraft& a, u32 id);       // one loading step at a stand
void aircraft_called_at(World& w, Aircraft& a, u32 id);       // it has parked at a stand of a.airport
void aircraft_landing_fee(World& w, Aircraft& a, u32 id);
void air_close_month(World& w);                               // running costs and airport upkeep
i64 aircraft_value(const World& w, const Aircraft& a);

// air_build.cpp
bool air_handles(CmdType t);
Plan air_command(World& w, const Command& c, bool exec);
bool air_undo_blocked(const World& w, const UndoRecord& rec);  // an aircraft is on the airport the record built
void air_undo(World& w, const UndoRecord& rec);                // takes back the airport the record built

// air_state.cpp: the air state in the save stream, a tagged block (only when there is any)
constexpr u32 kSaveBlockAir = 0x53524941u; // 'AIRS': after 'ROAD', before 'DEST' (which saves the aircraft's cargo records) and 'WATR'
void air_save_block(const World& w, std::vector<u8>& out);
bool air_load_block(World& w, const u8* data, std::size_t n);

} // namespace wb
