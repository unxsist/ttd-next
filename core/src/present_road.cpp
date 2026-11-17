// Road vehicles for the screen (wb/present/road_pose.h) and the lanes they drive (docs/core/api.md 24.3).
// Presentation only: floating point. The lane lengths match the simulation's integer ones
// (wb/road.h road_fill_geometry) to well under a millimetre per step.
#include "wb/present/road_pose.h"

#include <algorithm>
#include <cmath>

#include "wb/present/terrain.h"
#include "wb/road.h"

namespace wb::present {

namespace road_pose_impl {

constexpr double kPi = 3.14159265358979323846;
constexpr double kTile = 8.0;

// Edge midpoints relative to the tile's south-west corner, and the way in through each edge.
const double kMidX[4] = {4, 8, 4, 0};
const double kMidY[4] = {0, 4, 8, 4};
const double kInX[4] = {0, -1, 0, 1}; // entering by the south edge you head north, ...
const double kInY[4] = {1, 0, -1, 0};

double ground_z(const Map& map, const Terrain* terrain, double x, double y) {
    const i32 dtx = static_cast<i32>(std::floor(x / kTile)), dty = static_cast<i32>(std::floor(y / kTile));
    if (map.has_tile(dtx, dty) && (map.tile(dtx, dty).flags & kTileRoadDeck) != 0) return map.tile(dtx, dty).bridge_level; // on a road bridge
    if (terrain != nullptr) return terrain->height(x, y);
    const double fx = x / kTile;
    const double fy = y / kTile;
    const i32 cx = static_cast<i32>(std::floor(fx));
    const i32 cy = static_cast<i32>(std::floor(fy));
    const auto c = [&](i32 a, i32 b) {
        a = a < 0 ? 0 : (a > map.width() ? map.width() : a);
        b = b < 0 ? 0 : (b > map.height() ? map.height() : b);
        return static_cast<double>(map.corner(a, b));
    };
    const double tx = fx - cx;
    const double ty = fy - cy;
    return (c(cx, cy) * (1 - tx) + c(cx + 1, cy) * tx) * (1 - ty) + (c(cx, cy + 1) * (1 - tx) + c(cx + 1, cy + 1) * tx) * ty;
}

// Rotate (x, y) counter-clockwise by a.
inline void rot(double x, double y, double a, double& ox, double& oy) {
    const double c = std::cos(a), s = std::sin(a);
    ox = x * c - y * s;
    oy = x * s + y * c;
}

// Unit vector of a compass heading (0 N, 1 NE ... 7 NW).
inline void heading_vec(u32 h, double& x, double& y) {
    const double a = static_cast<double>(h & 7u) * kPi / 4; // clockwise from north
    x = std::sin(a);
    y = std::cos(a);
}

// A point of a fillet: the arc tangent to the line into node N (direction u_prev) and the line out, turning
// `turn` (45 degree steps, + right) with tangent t, at f (0 where it leaves the line in, 1 where it joins the
// line out), on the lane `lane` to the left.
void fillet_at(double nx0, double ny0, double upx, double upy, int turn, double t, double f, double lane, RoadLanePoint& out) {
    const double r = (turn == 1 || turn == -1) ? t / std::tan(kPi / 8) : t;
    const double side = turn > 0 ? -1.0 : 1.0; // the centre: right of travel for a right turn
    const double theta = std::abs(turn) * kPi / 4;
    const double t1x = nx0 - upx * t, t1y = ny0 - upy * t;
    const double cx = t1x - upy * side * r, cy = t1y + upx * side * r;
    const double rl = r - side * lane;
    const double ang = f * theta * side;
    double px, py, hx, hy;
    rot(t1x - cx, t1y - cy, ang, px, py);
    rot(upx, upy, ang, hx, hy);
    const double k = rl / r;
    out.x = cx + px * k;
    out.y = cy + py * k;
    out.hx = hx;
    out.hy = hy;
    out.curvature = side / (rl > 1e-6 ? rl : 1e-6);
    out.radius_m = rl;
    out.kind = kArcFillet;
}

// The lane of a piece step (no big curve): the part of a fillet behind it that reaches into it, the
// straight, the part of a fillet ahead of it.
void piece_lane(const Map& map, const RoadStep& s, double along_mm, double lane, RoadLanePoint& out) {
    const double ox = map.tile_x(s.tile) * kTile, oy = map.tile_y(s.tile) * kTile;
    const double p0x = ox + kMidX[s.entry], p0y = oy + kMidY[s.entry];
    const double p1x = ox + kMidX[s.exit], p1y = oy + kMidY[s.exit];
    const double dx = p1x - p0x, dy = p1y - p0y;
    const double L = std::sqrt(dx * dx + dy * dy);
    const double ux = dx / L, uy = dy / L;
    const double nx = -uy, ny = ux;
    const double Ls = road_step_on_piece(s) ? kPieceLenMm[road_piece_of(s.entry, s.exit)] / 1000.0 : L;
    struct Part {
        bool on = false;
        double t = 0, d = 0, c = 0, f0 = 0, f1 = 0, len = 0;
        int turn = 0;
    };
    const auto part = [&](int turn, u16 k, u16 d, bool entry) {
        Part q;
        if (turn == 0 || k <= d) return q;
        q.on = true;
        q.turn = turn;
        q.t = k / 1000.0;
        q.d = d / 1000.0;
        q.c = std::min(q.t - q.d, Ls);
        if (entry) { // the node d behind the entry: the step spans u in [d, d + L] of the fillet's [-t, t]
            q.f0 = (q.d + q.t) / (2 * q.t);
            q.f1 = (std::min(q.t, q.d + Ls) + q.t) / (2 * q.t);
        } else { // the node d beyond the exit: u in [-(d + L), -d]
            q.f0 = (std::max(-q.t, -(q.d + Ls)) + q.t) / (2 * q.t);
            q.f1 = (q.t - q.d) / (2 * q.t);
        }
        const double r = (turn == 1 || turn == -1) ? q.t / std::tan(kPi / 8) : q.t;
        const double rl = r + (turn > 0 ? lane : -lane);
        q.len = (rl > 0 ? rl : 0) * std::abs(turn) * kPi / 4 * (q.f1 - q.f0);
        return q;
    };
    const Part pin = part(s.turn_in, s.k_in, s.d_in, true);
    const Part pout = part(s.turn_out, s.k_out, s.d_out, false);
    const double straight = std::max(0.0, Ls - pin.c - pout.c);
    const double total = pin.len + straight + pout.len;
    const double sg = s.len > 0 ? along_mm / s.len * total : 0.0; // the geometry's metres
    out.kind = kArcStraight;
    out.curvature = 0;
    out.radius_m = 0;
    if (pin.on && pin.len > 0 && sg <= pin.len) {
        // The line in has the heading before the kink: u turned back by the turn.
        double upx, upy;
        rot(ux, uy, pin.turn * kPi / 4, upx, upy);
        fillet_at(p0x - ux * pin.d, p0y - uy * pin.d, upx, upy, pin.turn, pin.t, pin.f0 + (pin.f1 - pin.f0) * (sg / pin.len), lane, out);
        return;
    }
    if (pout.on && pout.len > 0 && sg >= pin.len + straight) {
        const double g = pout.len > 0 ? (sg - pin.len - straight) / pout.len : 0.0;
        fillet_at(p1x + ux * pout.d, p1y + uy * pout.d, ux, uy, pout.turn, pout.t, pout.f0 + (pout.f1 - pout.f0) * g, lane, out);
        return;
    }
    const double d = pin.c + (sg - pin.len);
    out.x = p0x + ux * d + nx * lane;
    out.y = p0y + uy * d + ny * lane;
    out.hx = ux;
    out.hy = uy;
}

// A big curve's lane, by the lane distance from its node A towards B, `lane` to the left of A-to-B travel.
void curve_lane(const TrackCurve& c, const CurveInfo& info, double s, double lane, RoadLanePoint& out) {
    const u32 hin = c.heading, hout = (c.heading + static_cast<u32>(c.turn + 8)) & 7u;
    double uix, uiy, uox, uoy;
    heading_vec(hin, uix, uiy);
    heading_vec(hout, uox, uoy);
    const double r = c.radius_mm / 1000.0;
    const double t = r * std::tan(kPi / 8);
    const double px = c.hx * 4.0, py = c.hy * 4.0; // the corner node
    const double t1x = px - uix * t, t1y = py - uiy * t;
    const double t2x = px + uox * t, t2y = py + uoy * t;
    const double ax = info.ahx * 4.0, ay = info.ahy * 4.0;
    const double bx = info.bhx * 4.0, by = info.bhy * 4.0;
    const double l1 = std::sqrt((t1x - ax) * (t1x - ax) + (t1y - ay) * (t1y - ay));
    const double l2 = std::sqrt((bx - t2x) * (bx - t2x) + (by - t2y) * (by - t2y));
    const int turn = c.turn > 0 ? 1 : -1;
    const double rl = r + (turn > 0 ? lane : -lane);
    const double larc = rl * kPi / 4;
    out.kind = kArcCurve;
    if (s < l1) {
        out.x = ax + uix * s - uiy * lane;
        out.y = ay + uiy * s + uix * lane;
        out.hx = uix;
        out.hy = uiy;
        out.curvature = 0;
        out.radius_m = 0;
        return;
    }
    if (s < l1 + larc) {
        fillet_at(px, py, uix, uiy, turn, t, (s - l1) / larc, lane, out); // the curve's arc is a 45 degree fillet of tangent t at the corner
        out.kind = kArcCurve;
        return;
    }
    const double d = s - l1 - larc;
    out.x = t2x + uox * (d < l2 ? d : l2) - uoy * lane;
    out.y = t2y + uoy * (d < l2 ? d : l2) + uox * lane;
    out.hx = uox;
    out.hy = uoy;
    out.curvature = 0;
    out.radius_m = 0;
}

// The three-point turn of a dead end or a bay (kMoveTurn, kMoveBay): in 0.5 m, forward right through 90
// degrees, back through 45 turning on, forward right through 45, then straight out by the other lane.
void turn_lane(const Map& map, const RoadStep& s, double along_mm, double lane, RoadLanePoint& out) {
    const double ox = map.tile_x(s.tile) * kTile, oy = map.tile_y(s.tile) * kTile;
    const double ix = kInX[s.entry], iy = kInY[s.entry]; // heading in
    const double lx = -iy, ly = ix;                      // left of it
    // Local frame: x to the right of the way in, y along it; the entry edge's middle is the origin.
    const double r = kTurnRadiusMm / 1000.0;
    const double a0 = 0.5;
    const double geo = 4.0 + r * kPi;
    double sg = s.len > 0 ? along_mm / s.len * geo : 0.0;
    double x = 0, y = 0, th = 0; // th: heading, clockwise from the way in
    bool reverse = false;
    double curv = 0;
    const double x0 = -lane;
    const double q1 = r * kPi / 2, q2 = r * kPi / 4, q3 = r * kPi / 4;
    if (sg < a0) {
        x = x0;
        y = sg;
    } else if ((sg -= a0) < q1) { // forward, right
        th = sg / r;
        x = x0 + r * (1 - std::cos(th));
        y = a0 + r * std::sin(th);
        curv = -1 / r;
    } else if ((sg -= q1) < q2) { // back, the nose swinging on to the right
        const double sx = x0 + r, sy = a0 + r;
        th = kPi / 2 + sg / r;
        x = sx + r * (std::cos(th) - std::cos(kPi / 2));
        y = sy - r * (std::sin(th) - std::sin(kPi / 2));
        reverse = true;
        curv = 1 / r;
    } else if ((sg -= q2) < q3) { // forward, right again
        const double sx = x0 + r + r * (std::cos(3 * kPi / 4)), sy = a0 + r - r * (std::sin(3 * kPi / 4) - 1);
        th = 3 * kPi / 4 + sg / r;
        x = sx + r * (std::cos(3 * kPi / 4) - std::cos(th));
        y = sy + r * (std::sin(th) - std::sin(3 * kPi / 4));
        curv = -1 / r;
    } else { // straight out
        sg -= q3;
        const double ex = x0 + r * (1 - 0.70710678 + 0.29289322), ey = a0 + r * (1 + 0.29289322 - 0.70710678);
        th = kPi;
        x = ex;
        y = ey - sg;
    }
    // Back to the map: right of the way in is -left.
    const double wx = ox + kMidX[s.entry] + (-lx) * x + ix * y;
    const double wy = oy + kMidY[s.entry] + (-ly) * x + iy * y;
    out.x = wx;
    out.y = wy;
    rot(ix, iy, -th, out.hx, out.hy); // clockwise by th
    out.curvature = curv;
    out.radius_m = curv != 0 ? r : 0;
    out.reverse = reverse;
    out.kind = s.move == kMoveBay ? kArcBay : kArcTurn;
}

// The curvature along a step, as up to three runs of constant curvature (in the step's own millimetres):
// what a long vehicle's swing is worked out from.
struct KSeg {
    double a = 0, b = 0, k = 0;
};
int rb_step(const Map& map, const RoadStep& s, i32& cx, i32& cy, int& arm, int& arm_out); // (roundabouts, below)
int step_segments(const Map& map, const RoadStep& s, double lane, KSeg* out) {
    if (s.len == 0) return 0;
    if (s.move == kMoveLink) return 0; // (its gentle taper: no swing)
    {
        i32 jx = 0, jy = 0;
        int arm = 0, arm_out = 0;
        const int rb = rb_step(map, s, jx, jy, arm, arm_out);
        if (rb == 2) { out[0] = KSeg{0, static_cast<double>(s.len), -1.0 / 7.5}; return 1; } // round the ring (kRbRing), clockwise
        if (rb != 0) return 0;                                                                 // onto or off it: gentle
    }
    if (s.curve != 0 && s.curve <= map.road_curves.size() && map.road_curve_info[s.curve - 1u].ok && s.cpos < map.road_curve_info[s.curve - 1u].pieces.size()
        && ref_tile(map.road_curve_info[s.curve - 1u].pieces[s.cpos]) == s.tile) { // (a step filled before the curve changed: its own piece)
        const TrackCurve& c = map.road_curves[s.curve - 1u];
        const CurveInfo& info = map.road_curve_info[s.curve - 1u];
        u32 dir = 0;
        const int p = road_piece_of(s.entry, s.exit, &dir);
        const bool fwd = s.cpos < info.pieces.size() && info.pieces[s.cpos] == make_ref(s.tile, kLayerSurface, static_cast<Piece>(p < 0 ? 0 : p), dir);
        const double ln = fwd ? lane : -lane;
        const i64 total = road_curve_lane_len_mm(info, fwd ? c.turn : -c.turn, 1500);
        const i64 sum = info.cum.back();
        const double s0 = static_cast<double>(total * info.cum[s.cpos] / sum), s1 = static_cast<double>(total * info.cum[s.cpos + 1u] / sum);
        const double r = c.radius_mm / 1000.0, t = r * std::tan(kPi / 8);
        const double rl = r + (c.turn > 0 ? ln : -ln);
        // the arc's range along A to B, lane metres, then the simulation's millimetres
        const double ax = info.ahx * 4.0, ay = info.ahy * 4.0, px = c.hx * 4.0, py = c.hy * 4.0;
        const double l1 = std::sqrt((px - ax) * (px - ax) + (py - ay) * (py - ay)) - t;
        const double geo = info.len_mm / 1000.0 - r * kPi / 4 + rl * kPi / 4;
        const double scale = (static_cast<double>(total) / 1000.0) / geo; // geometry metres to simulation metres
        const double a0 = l1 * scale * 1000.0, a1 = (l1 + rl * kPi / 4) * scale * 1000.0;
        double lo = std::max(s0, a0), hi = std::min(s1, a1);
        if (hi <= lo) return 0;
        const double k = (c.turn > 0 ? -1.0 : 1.0) / rl * (fwd ? 1.0 : -1.0);
        out[0] = fwd ? KSeg{lo - s0, hi - s0, k} : KSeg{s1 - hi, s1 - lo, k};
        return 1;
    }
    if (!road_step_on_piece(s)) return 0;
    const double Ls = kPieceLenMm[road_piece_of(s.entry, s.exit)] / 1000.0;
    int n = 0;
    double geo_in = 0, geo_out = 0, c_in = 0, c_out = 0, k_in = 0, k_out = 0;
    const auto part = [&](int turn, u16 kk, u16 d, double& len, double& c, double& k) {
        if (turn == 0 || kk <= d) return;
        const double t = kk / 1000.0, dd = d / 1000.0;
        c = std::min(t - dd, Ls);
        const double r = (turn == 1 || turn == -1) ? t / std::tan(kPi / 8) : t;
        const double rl = std::max(0.5, r + (turn > 0 ? lane : -lane));
        len = rl * std::abs(turn) * kPi / 4 * c / (2 * t);
        k = (turn > 0 ? -1.0 : 1.0) / rl;
    };
    part(s.turn_in, s.k_in, s.d_in, geo_in, c_in, k_in);
    part(s.turn_out, s.k_out, s.d_out, geo_out, c_out, k_out);
    const double straight = std::max(0.0, Ls - c_in - c_out);
    const double total = geo_in + straight + geo_out;
    if (total <= 0) return 0;
    const double sc = s.len / total; // geometry metres to the step's millimetres
    if (geo_in > 0) out[n++] = KSeg{0, geo_in * sc, k_in};
    if (geo_out > 0) out[n++] = KSeg{(geo_in + straight) * sc, total * sc, k_out};
    return n;
}

// The integral of a tent (0 at x0 and x2, 1 at x1) from x0 to x.
double tent_cum(double x0, double x1, double x2, double x) {
    if (x <= x0) return 0;
    if (x <= x1) return (x - x0) * (x - x0) / (2 * (x1 - x0));
    if (x <= x2) return (x1 - x0) / 2 + ((x2 - x1) * (x2 - x1) - (x2 - x) * (x2 - x)) / (2 * (x2 - x1));
    return (x2 - x0) / 2;
}

// Where the front is (step index, mm into it) at alpha, and a point `back_mm` behind it.
bool locate(const RoadVehicleView& v, double alpha, double back_mm, u32& idx, double& off) {
    if (v.path.empty() || v.head_idx >= v.path.size()) return false;
    const double moved = v.last_move_q / 65536.0;
    double d = (1.0 - alpha) * moved + back_mm;
    idx = v.head_idx;
    off = v.head_off;
    while (d > off && idx > 0) {
        d -= off;
        --idx;
        off = v.path[idx].len;
    }
    off -= d;
    if (off < 0) off = 0;
    return true;
}

// ---- Roundabouts (night 5, docs/mechanics/14 section 9) ------------------------------------------------
// A roundabout takes the 24 m square round its junction tile: a central island of 4 m radius and a ring 7 m wide, driven
// clockwise seen from above (keep left), one lane at 7.5 m from the middle. Its four arm tiles carry the way onto the ring
// (an easy left from the arm's lane, from the arm's far edge 12 m out) and off it; the junction tile's step is the arc of
// the ring between them. The simulation's step lengths are kept: a point is found by the fraction of the step travelled.
constexpr double kRbRing = 7.5;          // the lane round the island
constexpr double kRbArm = 12.0;          // an arm tile's far edge from the middle
constexpr double kRbSkew = kPi / 6;      // the ring is joined 30 degrees past the arm, and left 30 degrees before the next
const double kOutX[4] = {0, 1, 0, -1};   // from the middle out through edge e (S, E, N, W)
const double kOutY[4] = {-1, 0, 1, 0};

bool rb_tile(const Map& map, i32 x, i32 y) {
    if (!map.has_tile(x, y)) return false;
    const u16 r = map.tile(x, y).road;
    if (!road_ordinary(r) || road_arm_count(r) != 4) return false;
    return road_junction_kind(map, x, y) == RoadJunctionKind::Roundabout;
}

// What a step is to a roundabout: 0 nothing, 1 onto the ring (on an arm tile), 2 round the ring, 3 off it. `cx, cy`: the
// junction tile; `arm`: the junction's edge of the arm (1, 3) or the entry edge (2); `arm_out`: the exit edge (2).
int rb_step(const Map& map, const RoadStep& s, i32& cx, i32& cy, int& arm, int& arm_out) {
    if (s.bridge != 0 || s.tile >= map.tile_count() || s.move > kMoveTurn) return 0;
    const i32 x = map.tile_x(s.tile), y = map.tile_y(s.tile);
    if (rb_tile(map, x, y)) {
        cx = x; cy = y; arm = s.entry & 3; arm_out = s.exit & 3;
        return 2;
    }
    if (s.move != kMoveStraight) return 0;
    const i32 ox = x + kEdgeDx[s.exit & 3], oy = y + kEdgeDy[s.exit & 3];
    const i32 ix = x + kEdgeDx[s.entry & 3], iy = y + kEdgeDy[s.entry & 3];
    const bool to = rb_tile(map, ox, oy), from = rb_tile(map, ix, iy);
    if (to == from) return 0; // neither, or an arm between two roundabouts: drawn straight
    if (to) { cx = ox; cy = oy; arm = (s.exit + 2) & 3; arm_out = arm; return 1; }
    cx = ix; cy = iy; arm = (s.entry + 2) & 3; arm_out = arm;
    return 3;
}

// A cubic from p0 (heading t0) to p3 (heading t3), handles 0.4 of the chord: its point and derivatives at u.
struct RbCurve {
    double p[4][2];
    void at(double u, double& x, double& y, double& dx, double& dy, double& ddx, double& ddy) const {
        const double a = 1 - u;
        x = a * a * a * p[0][0] + 3 * a * a * u * p[1][0] + 3 * a * u * u * p[2][0] + u * u * u * p[3][0];
        y = a * a * a * p[0][1] + 3 * a * a * u * p[1][1] + 3 * a * u * u * p[2][1] + u * u * u * p[3][1];
        dx = 3 * a * a * (p[1][0] - p[0][0]) + 6 * a * u * (p[2][0] - p[1][0]) + 3 * u * u * (p[3][0] - p[2][0]);
        dy = 3 * a * a * (p[1][1] - p[0][1]) + 6 * a * u * (p[2][1] - p[1][1]) + 3 * u * u * (p[3][1] - p[2][1]);
        ddx = 6 * a * (p[2][0] - 2 * p[1][0] + p[0][0]) + 6 * u * (p[3][0] - 2 * p[2][0] + p[1][0]);
        ddy = 6 * a * (p[2][1] - 2 * p[1][1] + p[0][1]) + 6 * u * (p[3][1] - 2 * p[2][1] + p[1][1]);
    }
    double len(double* cum) const { // 16 chords; cum[0..16] when given
        double px = p[0][0], py = p[0][1], total = 0, dx, dy, ddx, ddy, x, y;
        if (cum) cum[0] = 0;
        for (int k = 1; k <= 16; ++k) {
            at(k / 16.0, x, y, dx, dy, ddx, ddy);
            total += std::hypot(x - px, y - py);
            if (cum) cum[k] = total;
            px = x; py = y;
        }
        return total;
    }
};

// The ring's centre and the curve onto it from arm `arm` (kind 1) or off it to arm `arm` (kind 3), for lane `lane`.
RbCurve rb_curve(double mx, double my, int arm, int kind, double lane) {
    RbCurve c;
    const double ox = kOutX[arm], oy = kOutY[arm];
    const double phi = std::atan2(oy, ox);
    if (kind == 1) {
        const double th = phi - kRbSkew;
        const double sx = mx + ox * kRbArm + oy * lane, sy = my + oy * kRbArm - ox * lane; // left of the way in (-o)
        const double ex = mx + kRbRing * std::cos(th), ey = my + kRbRing * std::sin(th);
        const double tx = std::sin(th), ty = -std::cos(th); // clockwise
        const double h = 0.4 * std::hypot(ex - sx, ey - sy);
        c.p[0][0] = sx; c.p[0][1] = sy;
        c.p[1][0] = sx - ox * h; c.p[1][1] = sy - oy * h;
        c.p[2][0] = ex - tx * h; c.p[2][1] = ey - ty * h;
        c.p[3][0] = ex; c.p[3][1] = ey;
    } else {
        const double th = phi + kRbSkew;
        const double sx = mx + kRbRing * std::cos(th), sy = my + kRbRing * std::sin(th);
        const double tx = std::sin(th), ty = -std::cos(th);
        const double ex = mx + ox * kRbArm - oy * lane, ey = my + oy * kRbArm + ox * lane; // left of the way out (o)
        const double h = 0.4 * std::hypot(ex - sx, ey - sy);
        c.p[0][0] = sx; c.p[0][1] = sy;
        c.p[1][0] = sx + tx * h; c.p[1][1] = sy + ty * h;
        c.p[2][0] = ex - ox * h; c.p[2][1] = ey - oy * h;
        c.p[3][0] = ex; c.p[3][1] = ey;
    }
    return c;
}

// The ring's sweep (radians, clockwise) from the way in by `in` to the way out by `out`.
double rb_sweep(int in, int out) {
    const double a = std::atan2(kOutY[in], kOutX[in]) - kRbSkew, b = std::atan2(kOutY[out], kOutX[out]) + kRbSkew;
    double sw = std::fmod(a - b, 2 * kPi);
    if (sw <= 1e-6) sw += 2 * kPi;
    return sw;
}

// The lane of a step at a roundabout: its geometric length (metres), and the point at `f` (0..1) of it when `out` is
// given. False when the step is not one of a roundabout's.
bool rb_lane(const Map& map, const RoadStep& s, double lane, double f, double& len_m, RoadLanePoint* out) {
    i32 jx = 0, jy = 0;
    int arm = 0, arm_out = 0;
    const int kind = rb_step(map, s, jx, jy, arm, arm_out);
    if (kind == 0) return false;
    const double mx = jx * kTile + 4.0, my = jy * kTile + 4.0;
    f = f < 0 ? 0 : (f > 1 ? 1 : f);
    if (kind == 2) {
        const double sw = rb_sweep(arm, arm_out);
        len_m = kRbRing * sw;
        if (out) {
            const double th = std::atan2(kOutY[arm], kOutX[arm]) - kRbSkew - sw * f;
            out->x = mx + kRbRing * std::cos(th);
            out->y = my + kRbRing * std::sin(th);
            out->hx = std::sin(th);
            out->hy = -std::cos(th);
            out->curvature = -1.0 / kRbRing;
            out->radius_m = kRbRing;
            out->kind = kArcCurve;
        }
        return true;
    }
    const RbCurve c = rb_curve(mx, my, arm, kind, lane);
    double cum[17];
    len_m = c.len(cum);
    if (out) {
        const double want = f * len_m;
        int k = 1;
        while (k < 16 && cum[k] < want) ++k;
        const double u = ((k - 1) + (cum[k] > cum[k - 1] ? (want - cum[k - 1]) / (cum[k] - cum[k - 1]) : 0.0)) / 16.0;
        double x, y, dx, dy, ddx, ddy;
        c.at(u, x, y, dx, dy, ddx, ddy);
        const double n = std::hypot(dx, dy);
        out->x = x;
        out->y = y;
        out->hx = n > 0 ? dx / n : kOutX[arm];
        out->hy = n > 0 ? dy / n : kOutY[arm];
        out->curvature = n > 0 ? (dx * ddy - dy * ddx) / (n * n * n) : 0;
        out->radius_m = out->curvature != 0 ? 1.0 / std::abs(out->curvature) : 0;
        out->kind = kArcFillet;
    }
    return true;
}

} // namespace road_pose_impl

double road_roundabout_len_m(const Map& map, const RoadStep& s, double lane) {
    double len = 0;
    return road_pose_impl::rb_lane(map, s, lane, 0.0, len, nullptr) ? len : -1.0;
}

double road_lane_offset_m(u8 surface, u8 cls, i32 year) {
    if (cls == kRoadMain && year >= 1990) return 0.9;    // a cycle street
    if (cls == kRoadStreet && year >= 2030) return 1.0;  // a shared street
    if (cls >= kRoadMain && surface >= kSurfaceMarked) return 1.85;
    switch (surface) {
    case kSurfaceEarth:
    case kSurfaceGravel: return 0.75;
    case kSurfaceSetts: return 1.15;
    case kSurfaceTarmac: return year < 1950 ? 1.4 : 1.5;
    default: return 1.5;
    }
}

void road_lane_at(const Map& map, const Terrain* terrain, const RoadStep& s, double along_mm, double lane, RoadLanePoint& out) {
    using namespace road_pose_impl;
    out = RoadLanePoint();
    if (s.tile >= map.tile_count()) return;
    if (along_mm < 0) along_mm = 0;
    if (along_mm > s.len) along_mm = s.len;
    if (s.move == kMoveLink) { // a slip-road link: its lane eases sideways from its start's lane to its end's
        if (s.bridge == 0 || s.bridge > map.road_links.size()) return;
        const RoadLink& l = map.road_links[s.bridge - 1u];
        double ux, uy;
        heading_vec(l.heading, ux, uy);
        const double nx = -uy, ny = ux;
        const double dx = (l.bx - l.ax) * 4.0, dy = (l.by - l.ay) * 4.0;
        const double L = dx * ux + dy * uy;
        const double D = dx * nx + dy * ny + (l.lane_b_mm - l.lane_a_mm) / 1000.0;
        const double la = l.lane_a_mm / 1000.0;
        // t from the distance along, by the same 16 chords the simulation measured
        double cum[17];
        cum[0] = 0;
        for (int k = 1; k <= 16; ++k) {
            const double t0 = (k - 1) / 16.0, t1 = k / 16.0;
            const double d0 = D * (3 * t0 * t0 - 2 * t0 * t0 * t0), d1 = D * (3 * t1 * t1 - 2 * t1 * t1 * t1);
            cum[k] = cum[k - 1] + std::hypot(L / 16.0, d1 - d0);
        }
        const double want = s.len > 0 ? along_mm / s.len * cum[16] : 0.0;
        int k = 1;
        while (k < 16 && cum[k] < want) ++k;
        const double t = ((k - 1) + (cum[k] > cum[k - 1] ? (want - cum[k - 1]) / (cum[k] - cum[k - 1]) : 0.0)) / 16.0;
        const double sd = 3 * t * t - 2 * t * t * t, slope = D * 6 * t * (1 - t) / (L != 0 ? L : 1);
        const double ax0 = l.ax * 4.0, ay0 = l.ay * 4.0;
        out.x = ax0 + ux * L * t + nx * (la + D * sd);
        out.y = ay0 + uy * L * t + ny * (la + D * sd);
        const double hn = std::sqrt(1 + slope * slope);
        out.hx = (ux + nx * slope) / hn;
        out.hy = (uy + ny * slope) / hn;
        const double k2 = D * (6 - 12 * t) / ((L != 0 ? L : 1) * (L != 0 ? L : 1));
        out.curvature = k2 / (hn * hn * hn);
        out.radius_m = out.curvature != 0 ? 1.0 / std::abs(out.curvature) : 0;
        out.kind = kArcFillet;
        out.z = ground_z(map, terrain, out.x, out.y);
        return;
    }
    if (s.curve != 0 && s.curve <= map.road_curves.size() && map.road_curve_info[s.curve - 1u].ok && s.cpos < map.road_curve_info[s.curve - 1u].pieces.size()
        && ref_tile(map.road_curve_info[s.curve - 1u].pieces[s.cpos]) == s.tile) { // (a step filled before the curve changed: its own piece)
        const TrackCurve& c = map.road_curves[s.curve - 1u];
        const CurveInfo& info = map.road_curve_info[s.curve - 1u];
        u32 dir = 0;
        const int p = road_piece_of(s.entry, s.exit, &dir);
        const bool fwd = s.cpos < info.pieces.size() && info.pieces[s.cpos] == make_ref(s.tile, kLayerSurface, static_cast<Piece>(p < 0 ? 0 : p), dir);
        const double ln = fwd ? lane : -lane; // keep left of the way it travels
        const i64 total = road_curve_lane_len_mm(info, fwd ? c.turn : -c.turn, 1500);
        const i64 sum = info.cum.back();
        const i64 k = fwd ? s.cpos : s.cpos; // the piece's share, in A-to-B order
        const double s0 = static_cast<double>(total * info.cum[static_cast<std::size_t>(k)] / sum);
        const double s1 = static_cast<double>(total * info.cum[static_cast<std::size_t>(k) + 1] / sum);
        // The geometric lane length of the whole curve for this lane, to scale the simulation's millimetres.
        RoadLanePoint dummy;
        const double r = c.radius_mm / 1000.0;
        const double tt = r * std::tan(kPi / 8);
        const double geo_c = info.len_mm / 1000.0; // centre line A to B
        const double geo = geo_c - r * kPi / 4 + (r + (c.turn > 0 ? ln : -ln)) * kPi / 4;
        (void)tt;
        (void)dummy;
        const double scale = geo / (static_cast<double>(total) / 1000.0);
        const double sm = fwd ? (s0 + along_mm) : (s1 - along_mm); // mm from A
        curve_lane(c, info, sm / 1000.0 * scale, ln, out);
        if (!fwd) {
            out.hx = -out.hx;
            out.hy = -out.hy;
            out.curvature = -out.curvature;
        }
    } else if (double rb_len = 0; (s.move == kMoveStraight || s.move == kMoveTurn || road_step_on_piece(s))
               && rb_lane(map, s, lane, s.len > 0 ? along_mm / s.len : 0.0, rb_len, &out)) {
        // night 5: onto, round and off a roundabout (the fraction of the simulation's step, on the ring's own lane)
    } else if (road_step_on_piece(s)) {
        piece_lane(map, s, along_mm, lane, out);
    } else if (s.move == kMoveTurn || s.move == kMoveBay) {
        turn_lane(map, s, along_mm, lane, out);
    } else { // out of a depot or in at its door: from the middle to the door, or back, on the lane of the way it goes
        const double ox = map.tile_x(s.tile) * kTile, oy = map.tile_y(s.tile) * kTile;
        const double cx = ox + 4.0, cy = oy + 4.0;
        const double dx = kMidX[s.entry] + ox - cx, dy = kMidY[s.entry] + oy - cy; // towards the door
        const double n = std::sqrt(dx * dx + dy * dy);
        const double ux = dx / n, uy = dy / n;
        const double f = s.len > 0 ? along_mm / s.len : 0.0;
        if (s.move == kMoveDepotOut) {
            out.x = cx + ux * 4.0 * f + (-uy) * lane;
            out.y = cy + uy * 4.0 * f + ux * lane;
            out.hx = ux;
            out.hy = uy;
        } else {
            out.x = cx + ux * 4.0 * (1 - f) + uy * lane;
            out.y = cy + uy * 4.0 * (1 - f) - ux * lane;
            out.hx = -ux;
            out.hy = -uy;
        }
        out.kind = kArcDepot;
    }
    if (s.bridge != 0 && s.bridge <= map.road_bridges.size()) { // on a bridge: its road's own profile, eased over its changes of grade
        const RoadBridge& b = map.road_bridges[s.bridge - 1u];
        double ux, uy;
        heading_vec(b.heading, ux, uy);
        const double along = ((out.x - b.hx * 4.0) * ux + (out.y - b.hy * 4.0) * uy) * 1000.0;
        const double len = road_bridge_len_mm(b);
        double z = 0;
        for (int k = -2; k <= 2; ++k) z += road_bridge_z_mm(b, static_cast<i32>(std::clamp(along + k * 3000.0, 0.0, len)));
        out.z = z / 5000.0;
        return;
    }
    out.z = s.deck_mm >= 0 ? s.deck_mm / 1000.0 : ground_z(map, terrain, out.x, out.y);
}

void road_place(const Map& map, const RoadVehicleView& v, double alpha, double behind_m, RoadPlace& out) {
    using namespace road_pose_impl;
    out = RoadPlace();
    u32 idx = 0;
    double off = 0;
    if (!locate(v, alpha, behind_m * 1000.0, idx, off)) return;
    const RoadStep& s = v.path[idx];
    out.entry = s.entry;
    out.exit = s.exit;
    out.move = s.move;
    out.along = s.len > 0 ? off / s.len : 0;
    out.deck_m = s.deck_mm >= 0 ? s.deck_mm / 1000.0 : -1.0;
    out.valid = true;
    out.x = map.tile_x(s.tile);
    out.y = map.tile_y(s.tile);
}

void pose_road_vehicle(const Map& map, const Content& content, const RoadVehicleView& v, double alpha, RoadVehiclePose& out, const Terrain* terrain, double lane) {
    using namespace road_pose_impl;
    out = RoadVehiclePose();
    out.id = v.id;
    out.lane_m = lane;
    out.speed_m_s = v.speed_q / 65536.0 * kTicksPerSecond / 1000.0;
    out.rolled_m = (static_cast<double>(v.odometer_mm) - (1.0 - alpha) * v.last_move_q / 65536.0) / 1000.0;
    if (v.path.empty() || v.state == static_cast<u8>(RoadState::InDepot)) {
        out.visible = false;
        return;
    }
    const VehicleType* vt = v.type < content.vehicles.size() ? &content.vehicles[v.type] : nullptr;
    const double len = vt != nullptr ? vt->length_mm : v.length_mm;
    // At a kerbside stop it pulls in to the kerb over the last 12 m and out again over the first 12 m after.
    {
        const double width = len > 6500 ? 2.5 : 1.9;
        const double kerb = std::max(lane, 2 * lane - 0.3 - width / 2);
        const double moved = (1.0 - alpha) * v.last_move_q / 65536.0;
        double f = 0;
        const auto ease = [](double d) {
            const double x = std::clamp(1.0 - d / 12000.0, 0.0, 1.0);
            return x * x * (3 - 2 * x);
        };
        if (v.kerb_ahead_mm >= 0) f = std::max(f, ease(v.kerb_ahead_mm + moved));
        if (v.kerb_behind_mm >= 0) f = std::max(f, ease(v.kerb_behind_mm - moved));
        lane += (kerb - lane) * f;
        out.lane_m = lane;
    }
    // A point of the lane `back_mm` behind the front.
    // The lane's offset at a point of the path: on a motorway its lane (eased through a change of lane), elsewhere
    // the road's lane; eased over 30 m either side of where a motorway meets another road.
    const auto step_offset = [&](const RoadStep& s) {
        const i32 gen = road_step_motorway(map, s);
        if (gen < 0) return lane;
        const double to = motorway_lane_offset_mm(gen, v.mlane) / 1000.0, from = motorway_lane_offset_mm(gen, v.mlane_from) / 1000.0;
        if (v.mlane_t == 0) return to;
        double f = 1.0 - std::max(0.0, v.mlane_t - alpha) / kLaneChangeTicks;
        f = f * f * (3 - 2 * f);
        return from + (to - from) * f;
    };
    const auto lane_of = [&](u32 idx, double off) {
        const double base = step_offset(v.path[idx]);
        const bool mw = road_step_motorway(map, v.path[idx]) >= 0;
        double result = base;
        // the nearest change ahead and behind within 30 m
        double d = v.path[idx].len - off;
        for (u32 k = idx + 1; k < v.path.size() && d < 30000; d += v.path[k++].len)
            if (v.path[k].move == kMoveLink || v.path[idx].move == kMoveLink) break; // a link eases by itself
            else if ((road_step_motorway(map, v.path[k]) >= 0) != mw) {
                result += (step_offset(v.path[k]) - base) * 0.5 * (1.0 - d / 30000.0);
                break;
            }
        d = off;
        for (u32 k = idx; k-- > 0 && d < 30000; d += v.path[k].len)
            if (v.path[k].move == kMoveLink || v.path[idx].move == kMoveLink) break;
            else if ((road_step_motorway(map, v.path[k]) >= 0) != mw) {
                result += (step_offset(v.path[k]) - base) * 0.5 * (1.0 - d / 30000.0);
                break;
            }
        return result;
    };
    const auto at = [&](double back_mm, RoadLanePoint& p) {
        u32 idx = 0;
        double off = 0;
        locate(v, alpha, back_mm, idx, off);
        const RoadStep& st = v.path[idx];
        road_lane_at(map, terrain, st, off, lane_of(idx, off), p);
        if (st.move == kMoveBay && st.len > 0) { // a bay's two places side by side: its manoeuvre moved to its own side,
            // eased in over the first 3 m and out over the last (where it meets the road's lane)
            const double ix = kInX[st.entry], iy = kInY[st.entry]; // into the bay
            const double rx = iy, ry = -ix;                         // to the right of the way in
            const double e = std::clamp(std::min(off, st.len - off) / 3000.0, 0.0, 1.0);
            const double shift = (v.slot == 0 ? -1.3 : 1.3) * e * e * (3 - 2 * e);
            p.x += rx * shift;
            p.y += ry * shift;
        }
    };
    const double front = vt != nullptr ? vt->guide_front_mm : 1000;
    const double rear = vt != nullptr && vt->guide_rear_mm > 0 ? vt->guide_rear_mm : len - 1000;
    RoadLanePoint pf, pr, pm;
    at(front, pf);
    at(rear, pr);
    // A long vehicle swings out before a tight turn and while in it, so that its rear wheels clear the
    // kerb: the front axle runs outside its lane by wheelbase^2 / (2 R), R taken as the lane's curvature
    // averaged over a tent from 2 m behind the front axle to 8 m ahead of it (peak 2 m ahead). It is worked
    // out exactly from the steps' arcs, so it eases in and out without a jump.
    const double wheelbase = (rear - front) / 1000.0;
    if (wheelbase > 4.0) {
        u32 idx = 0;
        double off = 0;
        locate(v, alpha, front, idx, off);
        const double x0 = -2000, x1 = 2000, x2 = 8000;
        double acc = 0;
        KSeg segs[3];
        // Behind the front axle within the step it is in, and the steps before.
        double start = -off; // where step idx begins, relative to the front axle (mm)
        for (u32 k = idx + 1; k-- > 0;) {
            if (k != idx) start -= v.path[k].len;
            if (start + v.path[k].len < x0) break;
            const int n = step_segments(map, v.path[k], lane, segs);
            for (int i = 0; i < n; ++i) acc += segs[i].k * (tent_cum(x0, x1, x2, start + segs[i].b) - tent_cum(x0, x1, x2, start + segs[i].a));
            if (v.path[k].move == kMoveTurn || v.path[k].move == kMoveBay) break;
        }
        start = -off + v.path[idx].len; // and ahead
        for (u32 k = idx + 1; k < v.path.size() && start < x2; ++k) {
            const int n = step_segments(map, v.path[k], lane, segs);
            for (int i = 0; i < n; ++i) acc += segs[i].k * (tent_cum(x0, x1, x2, start + segs[i].b) - tent_cum(x0, x1, x2, start + segs[i].a));
            start += v.path[k].len;
        }
        const double kavg = acc / ((x2 - x0) / 2); // 1/m, + left
        double sw = wheelbase * wheelbase * std::abs(kavg) / 2.0;
        sw = sw > 1.2 ? 1.2 : sw;
        if (!pf.reverse && sw > 0) {
            const double left = kavg > 0 ? -sw : sw; // outwards: out of a left turn is to the right
            out.swing_m = sw;
            pf.x += -pf.hy * left;
            pf.y += pf.hx * left;
        }
    }
    Vec3 fwd{pf.x - pr.x, pf.y - pr.y, pf.z - pr.z};
    double n = std::sqrt(fwd.x * fwd.x + fwd.y * fwd.y + fwd.z * fwd.z);
    if (n < 1e-6) fwd = Vec3{pf.hx, pf.hy, 0};
    else fwd = Vec3{fwd.x / n, fwd.y / n, fwd.z / n};
    at(len / 2, pm);
    const bool turning = pm.kind == kArcTurn || pm.kind == kArcBay;
    if (turning) { // a three-point turn: placed by its middle, facing the way the manoeuvre says (backing too)
        pf = pm;
        pr = pm;
        fwd = Vec3{pm.hx, pm.hy, 0};
    }
    const Vec3 side = cross3(Vec3{0, 0, 1}, fwd);
    Vec3 up = cross3(fwd, side);
    const double un = std::sqrt(dot3(up, up));
    up = un > 1e-6 ? mul3(up, 1.0 / un) : Vec3{0, 0, 1};
    out.body.pos = turning ? Vec3{pm.x, pm.y, pm.z} : Vec3{(pf.x + pr.x) / 2, (pf.y + pr.y) / 2, (pf.z + pr.z) / 2};
    out.body.forward = fwd;
    out.body.up = up;
    out.curvature = pf.curvature;
    {
        u32 fi = 0;
        double fo = 0;
        locate(v, alpha, front, fi, fo);
        out.lane_m = lane_of(fi, fo);
    }
    out.reversing = pf.reverse;
    // Front wheels: the angle that puts the front axle on the lane's curvature (bicycle model).
    out.steer_rad = std::atan(wheelbase * pf.curvature);
    // How much is still in a depot.
    u32 idx = 0;
    double off = 0;
    locate(v, alpha, 0, idx, off);
    double inside = 0;
    for (u32 k = 0; k <= idx && k < v.path.size(); ++k) {
        const RoadStep& s = v.path[k];
        if (s.move == kMoveDepotOut && k == idx) inside = len / 1000.0 - (off / 1000.0);
        if (s.move == kMoveDepotOut && k < idx) inside = len / 1000.0 - s.len / 1000.0;
    }
    if (v.path[idx].move == kMoveDepotIn) inside = off / 1000.0;
    out.inside_m = inside < 0 ? 0 : (inside > len / 1000.0 ? len / 1000.0 : inside);
    out.visible = out.inside_m < len / 1000.0 - 0.01;
    // An articulated lorry's trailer: its kingpin on the tractor's path, its body trailing behind.
    if (vt != nullptr && !vt->trailer_asset.empty() && vt->trailer_length_mm > 0) {
        RoadLanePoint pk, pt;
        at(vt->trailer_hitch_mm, pk);
        at(vt->trailer_hitch_mm + vt->trailer_length_mm - 3000.0, pt);
        Vec3 tf{pk.x - pt.x, pk.y - pt.y, pk.z - pt.z};
        double tn = std::sqrt(dot3(tf, tf));
        tf = tn > 1e-6 ? mul3(tf, 1.0 / tn) : fwd;
        const Vec3 ts = cross3(Vec3{0, 0, 1}, tf);
        Vec3 tu = cross3(tf, ts);
        const double tun = std::sqrt(dot3(tu, tu));
        tu = tun > 1e-6 ? mul3(tu, 1.0 / tun) : Vec3{0, 0, 1};
        out.has_trailer = true;
        out.trailer.pos = sub3(Vec3{pk.x, pk.y, pk.z}, mul3(tf, vt->trailer_length_mm / 2000.0 - 1.5));
        out.trailer.forward = tf;
        out.trailer.up = tu;
        out.trailer_steer_rad = std::atan2(fwd.x * tf.y - fwd.y * tf.x, fwd.x * tf.x + fwd.y * tf.y) * -1.0;
    }
}

bool road_step_start(const Map& map, i32 x, i32 y, int piece, u32 dir, RoadStep& out) {
    out = RoadStep();
    if (!map.has_tile(x, y) || piece < 0 || piece >= kPieceCount) return false;
    const u16 road = map.tile(x, y).road;
    if ((road_pieces(road) & (1u << piece)) == 0) return false;
    out.tile = map.tile_index(x, y);
    out.entry = static_cast<u8>(dir == 0 ? kPieceEndA[piece] : kPieceEndB[piece]);
    out.exit = static_cast<u8>(dir == 0 ? kPieceEndB[piece] : kPieceEndA[piece]);
    out.move = road_move_of(out.entry, out.exit);
    out.len = kMoveLenMm[out.move];
    if ((map.tile(x, y).flags & kTileRoadDeck) != 0) out.deck_mm = map.tile(x, y).bridge_level * 1000;
    return true;
}

namespace road_pose_impl {
// The step over piece `k` (from A) of a road bridge, travelled from A to B or back.
RoadStep bridge_step(const Map& map, std::size_t bi, i32 k, bool back) {
    const RoadBridge& b = map.road_bridges[bi];
    i32 x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    road_bridge_node(b, k, x0, y0);
    road_bridge_node(b, k + 1, x1, y1);
    if (back) {
        std::swap(x0, x1);
        std::swap(y0, y1);
    }
    const i32 tx = (x0 + x1) / 4, ty = (y0 + y1) / 4;
    RoadStep s;
    s.tile = map.tile_index(tx, ty);
    for (u8 e = 0; e < 4; ++e) {
        if (kEdgeHx[e] == x0 - 2 * tx && kEdgeHy[e] == y0 - 2 * ty) s.entry = e;
        if (kEdgeHx[e] == x1 - 2 * tx && kEdgeHy[e] == y1 - 2 * ty) s.exit = e;
    }
    s.move = road_move_of(s.entry, s.exit);
    s.bridge = static_cast<u16>(bi + 1);
    const i32 step = (b.heading & 1) != 0 ? kDiagonalMm : kStraightMm;
    s.len = static_cast<u16>(step);
    s.deck_mm = road_bridge_z_mm(b, k * step + step / 2);
    return s;
}
} // namespace road_pose_impl

void road_next_steps(const Map& map, const RoadStep& from, RoadStepList& out) {
    using namespace road_pose_impl;
    out.n = 0;
    if (from.tile >= map.tile_count()) return;
    u8 edge = from.exit;
    const u32 tile = from.tile;
    if (from.move == kMoveTurn || from.move == kMoveBay) edge = from.entry; // out again the way it came
    const i32 nhx = 2 * map.tile_x(tile) + kEdgeHx[edge], nhy = 2 * map.tile_y(tile) + kEdgeHy[edge]; // the node it leaves by
    if (from.move == kMoveLink) { // off a link: on along the road beyond its end (handled below, from that tile's edge)
        if (from.bridge == 0 || from.bridge > map.road_links.size()) return;
        const RoadLink& l = map.road_links[from.bridge - 1u];
        const i32 tx = map.tile_x(from.tile), ty = map.tile_y(from.tile);
        const u16 road = map.tile(tx, ty).road;
        const u8 in = from.entry;
        for (u8 o = 0; o < 4 && out.n < 4; ++o) {
            if ((road & (1u << o)) == 0 || o == in) continue;
            RoadStep& s = out.v[out.n++];
            s = RoadStep();
            s.tile = from.tile;
            s.entry = in;
            s.exit = o;
            s.move = road_move_of(in, o);
            s.len = kMoveLenMm[s.move];
        }
        (void)l;
        return;
    }
    if (road_step_on_piece(from) && !map.road_links.empty()) { // a slip-road link leaving the node in its heading
        const i32 li = road_link_from(map, nhx, nhy, road_step_heading(from));
        if (li >= 0) {
            const RoadLink& l = map.road_links[static_cast<std::size_t>(li)];
            const i32 fx = (2 * l.bx + kHeadingHx[l.heading]) / 4, fy = (2 * l.by + kHeadingHy[l.heading]) / 4;
            if (map.has_tile(fx, fy)) {
                RoadStep& s = out.v[out.n++];
                s = RoadStep();
                s.tile = map.tile_index(fx, fy);
                for (u8 e = 0; e < 4; ++e)
                    if (kEdgeHx[e] == l.bx - 2 * fx && kEdgeHy[e] == l.by - 2 * fy) s.entry = s.exit = e;
                s.move = kMoveLink;
                s.bridge = static_cast<u16>(li + 1);
                s.len = static_cast<u16>(std::min(l.len_mm, 65535));
            }
        }
    }
    if (from.bridge != 0 && from.move != kMoveLink && from.bridge <= map.road_bridges.size()) { // on a bridge: the next piece, or off it at the far bank
        const RoadBridge& b = map.road_bridges[from.bridge - 1u];
        const bool back = road_step_heading(from) != b.heading;
        i32 k = 0; // the node's place from A
        for (; k <= b.pieces; ++k) {
            i32 x = 0, y = 0;
            road_bridge_node(b, k, x, y);
            if (x == nhx && y == nhy) break;
        }
        if (back ? k > 0 : k < b.pieces) {
            out.v[out.n++] = bridge_step(map, from.bridge - 1u, back ? k - 1 : k, back);
            return;
        }
    } else if (road_step_on_piece(from) && !map.road_bridges.empty()) { // a bridge leaving the node it goes out by, in line
        bool from_b = false;
        const i32 bi = road_bridge_from(map, nhx, nhy, road_step_heading(from), &from_b);
        if (bi >= 0) {
            out.v[out.n++] = bridge_step(map, static_cast<std::size_t>(bi), from_b ? map.road_bridges[static_cast<std::size_t>(bi)].pieces - 1 : 0, from_b);
            return;
        }
    }
    const i32 x = map.tile_x(tile) + kEdgeDx[edge], y = map.tile_y(tile) + kEdgeDy[edge];
    if (!map.has_tile(x, y)) return;
    const u16 road = map.tile(x, y).road;
    const u8 back = static_cast<u8>((edge + 2) & 3u);
    if (road_class(road) == kRoadNone || (road & (1u << back)) == 0) return;
    const u32 nt = map.tile_index(x, y);
    const bool deck = (map.tile(x, y).flags & kTileRoadDeck) != 0;
    for (u8 o = 0; o < 4 && out.n < 4; ++o) {
        if ((road & (1u << o)) == 0) continue;
        if (o == back && road_arm_count(road) != 1) continue; // turning round only at a dead end
        RoadStep& s = out.v[out.n++];
        s = RoadStep();
        s.tile = nt;
        s.entry = back;
        s.exit = o;
        s.move = road_move_of(back, o);
        s.len = kMoveLenMm[s.move];
        if (deck) s.deck_mm = map.tile(x, y).bridge_level * 1000;
    }
}

bool road_movements_conflict(u16 road, u8 entry_a, u8 exit_a, u8 entry_b, u8 exit_b) {
    return wb::road_movements_conflict(road, entry_a, exit_a, entry_b, exit_b);
}

} // namespace wb::present
