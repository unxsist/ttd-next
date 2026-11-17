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
    // Slice 1: what the interface shows about a train.
    u32 next_station = kNoId; // the station it is bound for (`station` is where it stands or was last)
    u8 reason = 0;            // WaitReason: why it stands, when it stands
    u32 blocked_by = kNoId;   // the train in its way, when reason is TrackOccupied
    u32 depot = kNoId;        // the depot it is in or leaving
    std::vector<u8> vehicle_flags; // per vehicle: bit 0 = faces backwards (draw it turned end for end)
    std::vector<u32> load;         // per vehicle: units aboard
    i64 income_month = 0;     // earned this economy month, last month, and ever
    i64 income_last_month = 0;
    i64 income_total = 0;
    i64 cost_month = 0;       // running cost charged this month and last
    i64 cost_last_month = 0;
    // While a train leaves a depot its rear is still inside: vehicles further back than this
    // many millimetres behind the head are not on the map yet. -1 when the whole train is out.
    i32 emerged_mm = -1;
    // Path signals: the track the train holds ahead runs to the end of path[held_idx] (the ribbon
    // of its reserved path); `path` reaches at least that far. When the train waits for track,
    // `wait_ref` is the piece it could not have.
    u32 held_idx = 0;
    PieceRef wait_ref = 0;
    // Slice 2: depots and selling.
    u32 depot_target = kNoId; // the depot it is running to, when it was sent to one
    i64 value = 0;            // what it would fetch if sold now (it must be in a depot to be sold)
    u8 fix = 0;               // in a deadlock: 1 sending this train back would free the others, 2 recalling it would
    i32 age_years = 0;        // since it was built, whole calendar years
    i32 life_years = 30;      // its design life
    i32 reliability = 1000;   // per mille, now (it falls with age)
    // A wreck (state TrainState::Crashed, docs/mechanics/20-train-crashes.md): where it stands, as it stood
    // (path, head, vehicles), until it is cleared in this many ticks; 0 otherwise.
    u32 wreck_left = 0;
};

struct Xform {
    Vec3 pos;
    Vec3 forward; // unit: the direction the vehicle faces (its front)
    Vec3 up;      // unit, perpendicular to forward
};

struct VehiclePose {
    u16 type = 0;              // vehicle type index
    Xform body;                // origin at mid length, on the chord between its two guides, at rail top (a rigid body)
    // trains (night 5): the vehicle bent along the track under it. `mid` is the track's own point and direction at the
    // vehicle's mid length (rail top). bend[k] is the track's heading against mid's (radians, + turning left) at
    // s = (k - 4) / 4 * half its length ahead of mid, towards its own front (k = 0..8; bend[4] is 0): a body drawn
    // with `mid` and bent by that heading, read as straight lines between the nine, lies on the track from end to
    // end, its couplings meeting the next vehicle's. All zero on straight track. Drawn rigid, `body` is the better pose.
    static constexpr int kBendSamples = 9;
    Xform mid;
    double bend[kBendSamples] = {};
    std::vector<Xform> bogies; // one per BogieDef: origin at the pivot, at rail top
    std::vector<Xform> axles;  // one per AxleDef: origin on the vehicle centre line under the axle, at rail top
    bool reversed = false;     // the vehicle faces against the direction of travel: `body.forward` is
                               // already its own front, so draw it as usual (only wheels roll backwards)
    bool visible = true;       // false while it is still inside the depot the train is leaving
    u32 load = 0;              // units aboard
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

// trains (night 5): a vehicle bent along the track (VehiclePose::bend): its centre line's frame `ahead_m` metres ahead
// of its mid (negative: behind), `half_len_m` being half its length. The same sum as the bending vertex shader
// (game/Tools/Editor/car_materials.py): the heading is read as straight lines between the nine samples (and beyond the
// ends, as the last stretch), and summed over eight steps.
double bend_heading(const VehiclePose& vp, double half_len_m, double ahead_m);
Xform bent_frame(const VehiclePose& vp, double half_len_m, double ahead_m);

// The point on the smooth centre line `behind_m` metres behind the head, at rail top.
void pose_point(const Map& map, const TrainView& view, double alpha, double behind_m, RailSample& out);

} // namespace wb::present
