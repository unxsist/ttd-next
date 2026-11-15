// The road network's geometry for drawing (docs/core/api.md 24.3): centre lines in eight directions,
// kinks as arcs, big curves, junctions and dead ends. Exactly the lines the vehicles' lanes are offset
// from (wb/present/road_pose.h road_lane_at). Presentation only: floating point.
#pragma once

#include <vector>

#include "wb/map.h"
#include "wb/present/vec.h"

namespace wb::present {

class Terrain;

struct RoadSample {
    Vec3 pos;            // on the centre line, at the road's surface (the terrain, or a deck)
    Vec2 dir;            // unit, the way the line runs
    double dist = 0;     // metres along the line from its first sample
    float curvature = 0; // 1/m, positive turning left
};

enum class RoadLineKind : u8 {
    Run = 0,      // plain road (tiles with two arms) from a junction, dead end, change of class or surface, or the rectangle's edge, to the next
    Movement = 1, // one way through a junction tile, node to node, with the arcs into and out of it
};

struct RoadLine {
    u64 id = 0;          // stable for as long as the road it starts on does not change
    u64 shape_hash = 0;  // changes when its geometry changes
    RoadLineKind kind = RoadLineKind::Run;
    u8 cls = 0;          // RoadClass
    u8 surface = 0;      // RoadSurface (a motorway: its generation)
    bool deck = false;   // on a bridge deck (pos.z is the deck)
    i32 x0 = 0, y0 = 0;  // the tile it starts in
    std::vector<RoadSample> samples;
};

struct RoadJunctionView {
    i32 x = 0, y = 0;
    u8 arms = 0;             // S 1, E 2, N 4, W 8
    Vec3 centre;             // the tile's centre at the road's surface
    std::vector<u32> movements; // indices into RoadGeometry::lines
    // The centre-line radius of the turn round each corner between two arms (0 S-E, 1 E-N, 2 N-W, 3 W-S),
    // 0 where the tile has not both arms. The kerb's radius is this less the road's half width.
    float corner_radius_m[4] = {0, 0, 0, 0};
};

struct RoadDeadEnd {
    i32 x = 0, y = 0;
    u8 arm = 0;               // the edge its road leaves by
    Vec3 centre;              // where the road ends: the tile's centre
    float head_radius_m = 6;  // the turning head (a three-point turn fits it)
};

// A road bridge (docs/core/api.md 24.5): a straight deck from bank A to bank B in one of the eight headings,
// its road climbing a metre per 8 m from each bank to its top (draw the low ends as banks or as a viaduct;
// RoadLine::deck samples carry the heights, eased).
struct RoadBridgeView {
    u32 index = 0;          // in Map::road_bridges
    Vec3 a, b;              // its ends at the road's height (the banks)
    u8 heading = 0;         // 0 N .. 7 NW, from A to B
    i32 pieces = 0;
    double top_m = 0;       // its deck's highest
    u8 kind = 0;            // Content::bridges: its look
    u8 cls = 0, surface = 0;
    u32 line = 0;           // its RoadLine (deck true)
};

struct RoadGeometry {
    std::vector<RoadLine> lines;
    std::vector<RoadBridgeView> bridges;
    std::vector<RoadJunctionView> junctions;
    std::vector<RoadDeadEnd> dead_ends;
};

// Everything in the tile rectangle [x0, x1) x [y0, y1) (a chunk, or the whole map). A run is cut at the
// rectangle's edge (at the node there) and goes on in the next rectangle from the same point in the same
// direction. Straights are sampled every `step_m` (and at every node), arcs every 0.5 m or closer.
void build_road_geometry(const Map& map, const Terrain* terrain, i32 x0, i32 y0, i32 x1, i32 y1, RoadGeometry& out, double step_m = 2.0);

} // namespace wb::present
