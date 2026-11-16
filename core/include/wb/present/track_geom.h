// Smooth track geometry ("the smooth grid"). The simulation knows straight
// pieces that meet at 45 degree kinks; here every kink becomes an arc tangent
// to the track on both sides, and gradient changes become vertical curves.
// The simulation's distances are measured along exactly these curves.
// See docs/core/api.md, "Track geometry".
#pragma once

#include <vector>

#include "wb/map.h"
#include "wb/present/vec.h"
#include "wb/track.h"

namespace wb::present {

struct RailSample {
    Vec3 pos;        // on the centre line, at the track base (rail top is kRailTopM higher)
    Vec3 tangent;    // unit, in the direction of increasing dist
    double dist = 0; // metres along the centre line from its first sample (plan length)
    float bank = 0;  // radians; positive leans to the left of the tangent (left rail lower)
    PieceRef piece = 0; // the track piece this sample lies on (undirected key)
    u8 layer = 0;    // Layer of that piece: surface, bridge or tunnel
};

enum class LineKind : u8 {
    Trunk = 0,      // plain track between junctions
    Connection = 1, // one way through a junction, from where the routes part to where they have parted
};

struct CentreLine {
    u64 id = 0;         // stable for as long as the track around it does not change
    u64 shape_hash = 0; // changes when the geometry changes (to rebuild only what changed)
    LineKind kind = LineKind::Trunk;
    bool closed = false; // a trunk that is a closed loop: the last sample meets the first
    PieceRef from = 0;   // Trunk: first and last piece, directed along the line.
    PieceRef to = 0;     // Connection: the piece arriving at the junction and the piece leaving it.
    std::vector<RailSample> samples;
};

struct JunctionBranch {
    u32 line = 0;        // index into TrackGeometry::lines (a Connection)
    PieceRef from = 0;   // directed towards the junction node
    PieceRef to = 0;     // directed away from it
    i8 turn = 0;         // -1 left, 0 straight on, +1 right, seen travelling from -> to
    float tangent_m = 0; // fillet tangent length (0 for straight on)
    float radius_m = 0;  // fillet radius (0 for straight on)
};

// A track node where routes part: more than one piece meets it on some side.
struct Junction {
    i32 hx = 0;  // node position in half-tile units
    i32 hy = 0;
    i32 level = 0;
    Vec3 pos;
    std::vector<JunctionBranch> branches;
};

// A bridge deck or a tunnel: a straight row of tiles.
struct StructureRun {
    u8 layer = 0; // kLayerBridge or kLayerTunnel
    u8 axis = 0;  // kAxisNS or kAxisEW
    i32 x = 0;    // first tile (south or west end)
    i32 y = 0;
    i32 tiles = 0;
    i32 level = 0;
    // Tunnels: how far in from each end the portal face stands, in metres along
    // the track: the first point where kTunnelBoreM of ground covers the track.
    // The stretch before it is an open cut. Equal to the full length when the
    // ground never gets that high.
    double portal_a_m = 0; // from the south or west end
    double portal_b_m = 0; // from the north or east end
};

// A pylon of an elevated guideway (docs/core/api.md 17.8): it stands on the line's centre at the
// middle of its tile's piece; the beams run from pylon to pylon (and to stations and ramps' feet)
// along the line's samples (lines whose pieces are on kLayerGuide).
struct GuidePylon {
    Vec3 top;           // the running surface over it, metres (the pylon's head is kGuideBeamMm below)
    double ground = 0;  // the ground at its foot, metres (the lowest corner of its tile)
    double yaw = 0;     // the line's direction there, radians from +x
    i32 x = 0, y = 0;   // its tile
    // Where its foot stands, metres: under `top`, or on a road tile at the road's verge
    // (kGuideVergeM from the road's centre line, on the beam's side; east or north when the beam
    // is over the middle), the head reaching across to the beam. On a track tile (the company's
    // own straight railway) the same, at the lineside: kGuideVergeM from the track's centre line.
    double foot_x = 0, foot_y = 0;
    bool on_road = false;
    bool on_track = false;
};
constexpr double kGuideVergeM = 3.4;

struct TrackGeometry {
    std::vector<CentreLine> lines;      // every layer's: a line on kLayerGuide (ref_layer of its pieces) is guideway beams
    std::vector<Junction> junctions;
    std::vector<StructureRun> structures;
    std::vector<GuidePylon> pylons;
};

// Fillet tangent length in metres for a kink of the given spacing (PathStep::kink).
// The simulation counts a diagonal piece as 5657 mm; this uses its exact length,
// so that a fillet limited by a diagonal run ends exactly at a node.
double kink_tangent_m(i32 spacing_mm);

struct GeometryOptions {
    double straight_step_m = 2.0; // longest gap between samples on straight level track
    double curve_step_m = 0.5;    // on arcs and on gradients
};

class Terrain;

// Builds the geometry of all track on the map. `terrain` (optional) is only
// used to find tunnel portals.
// `tiles` (optional): the indices (Map::tile_index) of every tile that may hold track, a bridge, a tunnel or a
// guideway, in any order; the others are not looked at (a 32 km map has 16.7 million tiles, its railway a few
// thousand: a caller that keeps that list saves a pass over the whole map). The result is the same.
void build_track_geometry(const Map& map, const Terrain* terrain, const GeometryOptions& options, TrackGeometry& out, const std::vector<u32>* tiles = nullptr);

// A big curve's centre line from its node A to its node B (docs/core/api.md 8.1), in plan metres,
// a point every `step_m` or closer: for the ghost of a plan (Plan::curves) before it is built.
// The heights come from the plan's items. False when the curve does not fit the map.
bool curve_line(const Map& map, const TrackCurve& curve, double step_m, std::vector<Vec2>& out);

// ---- Route curve: the smooth line along a sequence of pieces --------------------
// Shared by the static geometry above and by the vehicle poses.
class RouteCurve {
public:
    // steps: consecutive pieces in travel order, with PathStep::kink giving the
    // spacing of the kink at each step's entry node (0 = straight on).
    void build(const Map& map, const PathStep* steps, std::size_t count);

    std::size_t size() const { return base_.size(); }
    double logical_start(std::size_t i) const { return s_[i]; } // metres from the start of step 0
    double base_len(std::size_t i) const { return base_[i]; }
    double smooth_len(std::size_t i) const { return smooth_[i]; }
    double tangent_at_node(std::size_t i) const { return t_[i]; } // fillet tangent at the entry node of step i

    // Logical offset (metres along the straight piece) for a smooth distance into step i.
    double logical_from_smooth(std::size_t i, double smooth_m) const;
    // Point on the smooth line at logical distance s from the start of step 0.
    void eval(double s, RailSample& out) const;
    // Where the fillets begin and end (logical distances), and the step boundaries.
    void breakpoints(double s0, double s1, std::vector<double>& out) const;
    bool on_curve_or_grade(double s) const;
    // The radius of the big curve (docs/core/api.md 8.1) at logical distance s, or 0.
    double big_radius_at(double s) const;

private:
    // A big curve's smooth line, in plan metres: A straight to T1, the arc to T2, straight to B.
    struct Arc {
        Vec2 a, t1, centre, t2, din, dout;
        double r = 0, side = 1, l1 = 0, larc = 0, len = 0;
        std::vector<i32> cum; // the curve's pieces' base lengths, summed
        void at(double u, Vec2& pos, Vec2& dir, double& bank) const;
    };
    struct OnArc {
        i32 arc = -1;     // index into arcs_, or -1
        i32 pos = 0;      // the piece's place along the curve
        bool fwd = true;  // travelled from A towards B
    };
    std::vector<Arc> arcs_;
    std::vector<OnArc> on_arc_; // per step
    double arc_u(std::size_t i, double u) const; // curve distance for logical offset u into step i
    struct Profile {
        double z0 = 0; // level at the entry node, metres
        double z1 = 0;
        double m0 = 0; // gradient at the entry node, metres per metre
        double m1 = 0;
        bool ramp = false; // a guideway piece on a smoothed ramp: its height at u = 0, 1/4 .. 1 of its length
        double rz[5] = {0, 0, 0, 0, 0};
    };
    std::size_t step_at(double s) const;
    std::vector<Vec2> node_;     // count + 1 nodes
    std::vector<Vec2> dir_;      // unit direction per step
    std::vector<double> s_;      // count + 1 cumulative logical lengths
    std::vector<double> base_;   // per step
    std::vector<double> smooth_; // per step
    std::vector<double> t_;      // count + 1: fillet tangent at each node (0 at the ends)
    std::vector<Profile> prof_;
    std::vector<PieceRef> ref_;
};

} // namespace wb::present
