// Aircraft and airports on screen (docs/core/api.md 21). Floating point; never read by the
// simulation.
#pragma once

#include <string>
#include <vector>

#include "wb/air.h"
#include "wb/content.h"
#include "wb/present/pose.h"
#include "wb/present/vec.h"

namespace wb::present {

// One airport, as Snapshot::airports lists it.
struct AirportView {
    u32 station = kNoId;
    u16 layout = 0;          // index into Content::airports
    i32 x0 = 0, y0 = 0;      // the footprint's south-west tile ...
    i32 w = 0, h = 0;        // ... and its size (already rotated)
    u8 rot = 0;
    i32 level = 0;           // metres: the whole footprint stands at this level
    i32 built_year = 0;
    bool lights = false;     // runway and approach lights (from 1950)
    u8 wind_end = 0;         // the runway end aircraft land towards now (0: the layout's north end)
    double wind_heading_deg = 0; // where the wind blows from, degrees clockwise from north (the windsock points away)
    bool runway_busy = false;
    u16 stands = 0;          // stands in all ...
    u16 stands_taken = 0;    // ... and taken
};

// One aircraft, as Snapshot::aircraft lists it.
struct AircraftView {
    u32 id = 0;
    u16 type = 0;            // index into Content::vehicles; its asset is the mesh
    u8 owner = 0;
    u32 line = kNoId;
    u8 phase = 0;            // AirPhase
    u32 station = kNoId;     // the airport it is on (ground phases), else kNoId
    u32 next_station = kNoId;
    i16 stand = -1;
    u8 runway_end = 0;
    bool gear_down = true;
    bool on_ground = true;
    // Integer state at this tick and the one before (pose_aircraft interpolates).
    i64 px = 0, py = 0, pz = 0;           // 1/256 mm
    i64 prev_px = 0, prev_py = 0, prev_pz = 0;
    u16 heading = 0, prev_heading = 0;    // binary angle, 0 north, 16384 east
    i32 speed_q = 0;                       // Q16 mm a tick (negative pushing back)
    i32 climb_q = 0;                       // Q16 mm a tick, + up
    i32 turn = 0;                          // heading change in the last tick (binary angle)
    i64 rolled_mm = 0;
    u8 phase_flare = 0;                    // reserved
    // What the interface shows.
    u32 load_passengers = 0;
    u32 load_mail = 0;
    i64 income_month = 0, income_last_month = 0, income_total = 0;
    i64 cost_month = 0, cost_last_month = 0;
    i64 value = 0;
    i32 age_years = 0;
    bool to_hangar = false;
};

struct AircraftPose {
    Xform body;          // the asset's origin (main wheels' contact point with the gear down), forward, up
    double speed_m_s = 0;
    double rolled_m = 0; // wheel angle = rolled_m / radius
    double gear = 1;     // 0 up .. 1 down
    bool on_ground = true;
    double pitch_deg = 0, bank_deg = 0; // the same as in `body`, for sound and effects
};

// alpha: 0 the tick before, 1 this tick (as for trains).
void pose_aircraft(const AircraftView& view, double alpha, AircraftPose& out);

// What to draw for an airport: every piece is an art asset at a position, with a yaw
// (degrees counter-clockwise about +z, as object_yaw_deg: 0 = the asset's front faces south).
enum class AirPieceKind : u8 { Runway = 0, Taxiway = 1, Hold = 2, Apron = 3, Stand = 4, Grass = 5 };
struct AirportPiece {
    std::string asset;
    AirPieceKind kind = AirPieceKind::Grass;
    Vec3 pos;            // metres: the centre of the piece on the airport's level
    double yaw_deg = 0;
};
struct AirportDraw {
    std::vector<AirportPiece> pieces;   // one per runway row (the runway's full width), per taxiway, apron or stand tile
    std::vector<AirportPiece> objects;  // terminal, tower, hangar, shed, windsock: pos is the footprint's centre
    std::vector<AirportPiece> edge_lights;     // along both runway edges every 60 m (from 1950)
    std::vector<AirportPiece> approach_lights; // on the extended centre line before each threshold (from 1950)
};
void airport_draw(const Content& content, const AirportView& view, AirportDraw& out);

} // namespace wb::present
