// Ships and locks for the screen (docs/core/api.md 22.5). Floating point, never read by the
// simulation.
#pragma once

#include <vector>

#include "wb/present/vec.h"
#include "wb/world.h"

namespace wb::present {

struct ShipView {
    u32 id = 0;
    u16 type = 0;        // index into Content::vehicles; VehicleType::asset is the mesh
    u8 owner = 0;
    u32 line = kNoId;
    ShipState state = ShipState::InDepot;
    WaitReason reason = WaitReason::None;
    u32 station = kNoId; // berthed at (or heading for) this station's quay ...
    u8 quay = 0;         // ... part index
    bool berthed = false;
    u32 lock = kNoId;    // the lock it waits for or is in
    u32 depot = kNoId;
    u32 next_station = kNoId; // the station of the line stop it heads for (or lies at)
    i32 speed_q = 0;
    u32 load = 0;        // units aboard
    u32 capacity = 0;
    i64 income_month = 0;
    i64 income_last_month = 0;
    i64 cost_month = 0;
    i64 cost_last_month = 0;
    i64 income_total = 0;
    i32 age_years = 0;
    i32 life_years = 0;
    i64 value = 0;          // what it would fetch if sold now
    // Opaque: for pose_ship.
    std::vector<ShipPoint> points; // the route from one point before where it is to a few beyond
    u32 seg = 0;                   // it moves from points[seg] to points[seg + 1] ...
    i32 seg_off = 0;               // ... this far along
    i32 last_move_q = 0;
    u16 heading = 0;
    u16 turn_from = 0;
    i32 turn_by = 0;
    u32 turn_left = 0;
    u32 turn_total = 0;
    i32 z_mm = 0;
    i32 z_prev_mm = 0;
};

struct ShipPose {
    Vec3 pos;      // the middle of the hull, on the waterline (metres)
    Vec3 forward;  // unit, horizontal: the way the bow points
    Vec3 up{0, 0, 1};
    double heading_deg = 0; // counter-clockwise from east
    double speed_m_s = 0;
    bool visible = true;    // false while in its shipyard
};

struct LockView {
    u32 id = 0;           // the low end tile's index
    i32 x = 0, y = 0;     // the low end tile
    u8 up = 0;            // Edge towards the high end
    u8 length = 0;        // tiles
    i32 low = 0;          // metres
    i32 rise = 0;
    LockPhase phase = LockPhase::RestLow;
    u8 heading = 0;       // 1: working towards the high level
    u32 phase_from = 0, phase_to = 0, tick = 0;
    u32 ship = kNoId;
};

struct LockPose {
    double chamber_z = 0;      // the chamber's water surface, metres
    double gate_low_open = 0;  // 0 shut .. 1 open
    double gate_high_open = 0;
};

// Where the ship is between the last tick (alpha 0) and this one (alpha 1). Corners are rounded
// with circular arcs (up to 40 m before and after, never more than half of either stretch).
void pose_ship(const Map& map, const Content& content, const ShipView& view, double alpha, ShipPose& out);
void pose_lock(const LockView& view, double alpha, LockPose& out);

} // namespace wb::present
