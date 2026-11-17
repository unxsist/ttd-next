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
    // At a kerbside stop it pulls to the kerb (docs/core/api.md 24.7): how far its front still has to go to where it
    // stops (-1: none ahead within 50 m), and how far it has come since it pulled away from one (-1: none within 50 m).
    i32 kerb_ahead_mm = -1;
    i32 kerb_behind_mm = -1;
    // On a motorway: its lane (0 the outer), the lane it is changing from and the ticks left of the change (of 90).
    u8 mlane = 0, mlane_from = 0;
    u16 mlane_t = 0;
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
    double trailer_steer_rad = 0; // the trailer's angle to the tractor, positive to the left
    double curvature = 0; // of the lane at the front axle, 1/m, positive turning left
    bool reversing = false; // backing in a three-point turn
    double lane_m = 0;    // the lane centre's offset from the road's centre line (keep left: to the left of travel)
    double swing_m = 0;   // how far a long vehicle swings out of its lane before a tight turn (outwards)
    bool visible = true;  // false while it is wholly inside a depot
    double inside_m = 0;  // how much of it is still inside a depot it is leaving or entering (draw only the part outside)
};

// The half-lane offset ambient traffic uses (docs/core/api.md 20.3): by the road's surface, class and the year.
double road_lane_offset_m(u8 surface, u8 cls, i32 year);

// Places the vehicle. Heights from `terrain` when given, else from the map's corners.
void pose_road_vehicle(const Map& map, const Content& content, const RoadVehicleView& view, double alpha, RoadVehiclePose& out,
                       const Terrain* terrain = nullptr, double lane_m = 1.5);

// ---- A lane (docs/core/api.md 24.3): where a step's lane is, exactly as the simulation measures it ----
enum RoadArc : u8 { kArcStraight = 0, kArcFillet = 1, kArcCurve = 2, kArcTurn = 3, kArcBay = 4, kArcDepot = 5 };
struct RoadLanePoint {
    double x = 0, y = 0, z = 0; // metres (z from the terrain, the map's corners, or the deck)
    double hx = 0, hy = 1;      // heading, unit
    double curvature = 0;       // 1/m along the lane, positive turning left
    u8 kind = kArcStraight;     // RoadArc
    double radius_m = 0;        // of the arc it is on (0 straight)
    bool reverse = false;       // backing (the middle part of a three-point turn): the heading is the way it faces
};
// `along_mm` into the step (0 .. step.len, the simulation's millimetres), `lane_m` to the left of the centre line.
void road_lane_at(const Map& map, const Terrain* terrain, const RoadStep& step, double along_mm, double lane_m, RoadLanePoint& out);
// night 5: a step onto, round or off a roundabout: its lane's length in metres (the ring is one lane at 7.5 m round a 4 m
// island, driven clockwise); -1 when the step is not one of a roundabout's. road_lane_at draws such a step by its fraction.
double road_roundabout_len_m(const Map& map, const RoadStep& step, double lane_m);

// ---- Walking the road (ambient traffic, the engine's own vehicles) ----------------------------------
struct RoadStepList {
    RoadStep v[4];
    int n = 0;
};
// A step along piece `piece` of tile (x, y) travelled in `dir` (0: from its end A to B), or false when the road has no such piece.
bool road_step_start(const Map& map, i32 x, i32 y, int piece, u32 dir, RoadStep& out);
// Every step that may follow `from` (on the road beyond its exit edge; at a dead end, turning round).
// Only tile, entry, exit and move are set: finish each with road_fill_step(map, &prev, step, &next) once its
// successor is chosen (wb/road.h), exactly as the simulation does.
void road_next_steps(const Map& map, const RoadStep& from, RoadStepList& out);
// Do two movements through one junction tile (entry and exit edges) conflict, so that they may not be in it at once
// (their lanes cross, or they end in one lane: the box rule, docs/mechanics/14 8.3)? One behind the other in one lane never does.
bool road_movements_conflict(u16 road, u8 entry_a, u8 exit_a, u8 entry_b, u8 exit_b);

} // namespace wb::present
