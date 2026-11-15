// Road vehicles for the screen (docs/core/api.md 20.3): what the snapshot says about each, and
// where to draw it at any moment between two ticks. Keep left.
#pragma once

#include <vector>

#include "wb/content.h"
#include "wb/map.h"
#include "wb/present/pose.h"
#include "wb/present/vec.h"
#include "wb/world.h"

namespace wb::present {

class Terrain;

struct RoadVehicleView {
    u32 id = 0;             // its id among the road vehicles (Event::mode kModeRoad)
    u8 state = 0;           // RoadState
    u8 reason = 0;          // WaitReason
    u8 owner = 0;
    u16 type = 0;           // index into Content::vehicles: asset is the body, trailer_asset an articulated lorry's trailer
    u32 line = kNoId;
    u32 station = kNoId;    // where it stands or last stood
    u32 next_station = kNoId;
    u32 depot = kNoId;      // the depot it is in or leaving
    u32 depot_target = kNoId;
    u8 slot = 0;            // at a stop: its place (a drive-through: 0 the kerb going north or east, 1 south or west; a bay's two places side by side)
    bool at_stop = false;
    std::vector<RoadStep> path; // opaque: give the view to pose_road_vehicle / road_place
    u32 head_idx = 0;
    i32 head_off = 0;
    i32 last_move_q = 0;
    i32 speed_q = 0;
    i64 odometer_mm = 0;
    i32 length_mm = 0;
    u32 load = 0;           // units aboard
    u32 capacity = 0;
    i64 income_month = 0, income_last_month = 0, income_total = 0;
    i64 cost_month = 0, cost_last_month = 0;
    i64 value = 0;
    i32 age_years = 0;
    i32 life_years = 30;
    i32 reliability = 1000;
};

// The raw placement of a point of the vehicle: which tile, coming in and going out by which edge,
// how far through the movement (0..1), and what movement it is.
struct RoadPlace {
    i32 x = 0, y = 0;   // tile
    u8 entry = 0;       // Edge (0 S, 1 E, 2 N, 3 W)
    u8 exit = 0;        // equal to entry: turning round, in a bay, or at a depot door
    u8 move = 0;        // RoadMove: straight, left, right, turn round, bay, out of a depot, into a depot
    double along = 0;   // 0..1 through the movement
    double deck_m = -1; // on a bridge (a road deck, or a town's stone bridge): the road's height there; -1 on the ground
    bool valid = false;
};

// `behind_m` metres behind the front, at `alpha` between the previous tick (0) and this one (1).
void road_place(const Map& map, const RoadVehicleView& view, double alpha, double behind_m, RoadPlace& out);

struct RoadVehiclePose {
    u32 id = 0;
    Xform body;          // origin at mid length, on the ground at the lane centre; forward, up with the gradient
    bool has_trailer = false;
    Xform trailer;       // an articulated lorry's trailer: origin at its mid length
    double rolled_m = 0; // how far the wheels have rolled (angle = rolled / radius)
    double speed_m_s = 0;
    double steer_rad = 0; // front wheels, positive to the left
    double lane_m = 0;    // the lane centre's offset from the road's centre line (keep left: to the left of travel)
    bool visible = true;  // false while it is wholly inside a depot
    double inside_m = 0;  // how much of it is still inside a depot it is leaving or entering (draw only the part outside)
};

// The half-lane offset ambient traffic uses (docs/core/api.md 20.3): by the road's surface, class and the year.
double road_lane_offset_m(u8 surface, u8 cls, i32 year);

// Places the vehicle. Heights from `terrain` when given, else from the map's corners.
void pose_road_vehicle(const Map& map, const Content& content, const RoadVehicleView& view, double alpha, RoadVehiclePose& out,
                       const Terrain* terrain = nullptr, double lane_m = 1.5);

// A point and heading of a movement through a tile, in metres (x east, y north) on the ground plane.
void road_move_point(const RoadStep& step, i32 map_w, double along_mm, double lane_m, double& x, double& y, double& hx, double& hy);

} // namespace wb::present
