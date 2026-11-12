// Vehicle poses: from a train's position in the simulation to the world
// transforms of every vehicle body, bogie and axle, at any moment between two
// ticks. See docs/core/api.md, "Vehicles".
#pragma once

#include <vector>

#include "wb/content.h"
#include "wb/map.h"
#include "wb/present/track_geom.h"
#include "wb/present/vec.h"
#include "wb/track.h"

namespace wb::present {

// What the presentation needs to know about a train: a copy of the relevant
// simulation state at one tick. Filled by wb::Sim for every snapshot.
struct TrainView {
    u32 id = 0;
    u8 state = 0;          // TrainState
    u8 owner = 0;
    u32 line = kNoId;
    u32 station = kNoId;   // station it stands at or last left
    std::vector<u16> vehicles;   // vehicle type indices, front first
    std::vector<PathStep> path;  // the pieces under and around the train
    u32 head_idx = 0;      // the head is head_off + frac mm into path[head_idx]
    i32 head_off = 0;
    u32 frac_q = 0;
    i32 last_move_q = 0;   // Q16 mm moved during the tick that led to this state
    i32 speed_q = 0;       // Q16 mm per tick
    i64 odometer_mm = 0;
    i32 length_mm = 0;
};

struct Xform {
    Vec3 pos;
    Vec3 forward; // unit: the direction the vehicle faces (its front)
    Vec3 up;      // unit, perpendicular to forward
};

struct VehiclePose {
    u16 type = 0;              // vehicle type index
    Xform body;                // origin at mid length, on the track centre line, at rail top
    std::vector<Xform> bogies; // one per BogieDef: origin at the pivot, at rail top
    std::vector<Xform> axles;  // one per AxleDef: origin on the vehicle centre line under the axle, at rail top
};

struct TrainPose {
    u32 id = 0;
    double rolled_m = 0;  // distance every wheelset has rolled since the train was placed (angle = rolled / radius)
    double speed_m_s = 0;
    std::vector<VehiclePose> vehicles;
};

// alpha is the interpolation fraction between the previous tick (0) and the
// tick of this view (1). The map must be the one the view was taken with.
void pose_train(const Map& map, const Content& content, const TrainView& view, double alpha, TrainPose& out);

// The point on the smooth centre line `behind_m` metres behind the head, at rail top.
void pose_point(const Map& map, const TrainView& view, double alpha, double behind_m, RailSample& out);

} // namespace wb::present
