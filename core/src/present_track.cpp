// Smooth track geometry. Presentation only: floating point is allowed here
// and nothing in this file is ever read by the simulation.
#include "wb/present/track_geom.h"

#include <algorithm>
#include <cmath>
#include <map>

#include "wb/hash.h"
#include "wb/present/terrain.h"

namespace wb::present {

namespace track_geom_impl {

// tan(pi / 8): fillet radius = tangent length / kTan22.
const double kTan22 = 0.41421356237309503;
// A fillet arc is this much shorter than its two tangents, per unit of tangent length.
const double kArcShorten = 1.0 - (kPiD / 4.0) / (2.0 * kTan22);
const double kMaxBankRad = 4.0 * kPiD / 180.0;

double smoothstep01(double t) {
    if (t <= 0.0) return 0.0;
    if (t >= 1.0) return 1.0;
    return t * t * (3.0 - 2.0 * t);
}

Vec2 node_pos(const Map& m, PieceRef r, Edge e) {
    const u32 ti = ref_tile(r);
    return Vec2{(m.tile_x(ti) * 2 + kEdgeHx[e]) * (kTileM / 2.0), (m.tile_y(ti) * 2 + kEdgeHy[e]) * (kTileM / 2.0)};
}

// Gradient of the track at one end of a piece: a ramp keeps its gradient only
// where the next tile along continues the same ramp (see Terrain::build).
double end_gradient(const Map& m, PieceRef r, Edge e, double gradient) {
    if (ref_layer(r) != kLayerSurface || gradient == 0.0) return 0.0;
    const u32 ti = ref_tile(r);
    const int x = m.tile_x(ti);
    const int y = m.tile_y(ti);
    const int nx = x + kEdgeDx[e];
    const int ny = y + kEdgeDy[e];
    if (!m.has_tile(nx, ny)) return 0.0;
    // The climb carries on where the next tile's formation climbs the same way: a ramp under a
    // straight, or the tilt under a diagonal run (whose pieces alternate from tile to tile).
    const u8 kind = form_kind(m.tile(x, y).formation);
    if (kind <= kFormFlat || form_kind(m.tile(nx, ny).formation) != kind || m.tile(nx, ny).track == 0) return 0.0;
    return gradient;
}

// The one piece a route on `r` continues onto when the node beyond is plain
// track: exactly one piece on each side, connected. Junctions and ends return false.
bool plain_next(const Map& m, PieceRef r, PieceRef& next) {
    const u32 ti = ref_tile(r);
    const int x = m.tile_x(ti);
    const int y = m.tile_y(ti);
    const Edge e = ref_exit_edge(r);
    const i32 level = ref_node_mm(m, r, e);
    RefList own;
    pieces_from_edge(m, x, y, e, level, own);
    RefList beyond;
    pieces_from_edge(m, x + kEdgeDx[e], y + kEdgeDy[e], opposite_edge(e), level, beyond);
    if (own.n != 1 || beyond.n != 1 || heading_turn(ref_heading(r), ref_heading(beyond.v[0])) == 2) return false;
    next = beyond.v[0];
    return true;
}

bool exit_is_junction(const Map& m, PieceRef r) {
    const u32 ti = ref_tile(r);
    const int x = m.tile_x(ti);
    const int y = m.tile_y(ti);
    const Edge e = ref_exit_edge(r);
    const i32 level = ref_node_mm(m, r, e);
    RefList own;
    pieces_from_edge(m, x, y, e, level, own);
    RefList beyond;
    pieces_from_edge(m, x + kEdgeDx[e], y + kEdgeDy[e], opposite_edge(e), level, beyond);
    return own.n > 1 || beyond.n > 1;
}

// How far back from its exit node the piece `r` is shared by routes that part there:
// the longest fillet tangent among the kinked connections it has at that node.
double junction_reach_m(const Map& m, PieceRef r) {
    if (!exit_is_junction(m, r)) return 0.0;
    RefList next;
    successors(m, r, next);
    double reach = 0.0;
    for (int i = 0; i < next.n; ++i) {
        if (ref_heading(next.v[i]) == ref_heading(r)) continue;
        reach = max_of(reach, kink_tangent_m(kink_spacing(m, r, next.v[i])));
    }
    return reach;
}

void sample_range(const RouteCurve& rc, double s0, double s1, const GeometryOptions& opt, std::vector<RailSample>& out) {
    std::vector<double> cuts;
    rc.breakpoints(s0, s1, cuts);
    double dist = 0.0;
    RailSample sample;
    for (std::size_t k = 0; k + 1 < cuts.size(); ++k) {
        const double a = cuts[k];
        const double b = cuts[k + 1];
        const double mid = 0.5 * (a + b);
        const bool fine = rc.on_curve_or_grade(mid);
        double step = fine ? opt.curve_step_m : opt.straight_step_m;
        const double big = rc.big_radius_at(mid);
        if (big > 0.0) step = clamp_of(big / 200.0, opt.curve_step_m, opt.straight_step_m); // a big curve: a fine step for its radius
        const int n = max_of(1, static_cast<int>(std::ceil((b - a) / max_of(step, 0.05) - 1e-9)));
        for (int i = 0; i < n; ++i) {
            const double s = a + (b - a) * i / n;
            rc.eval(s, sample);
            if (!out.empty()) {
                const RailSample& prev = out.back();
                dist += std::hypot(sample.pos.x - prev.pos.x, sample.pos.y - prev.pos.y);
            }
            sample.dist = dist;
            out.push_back(sample);
        }
    }
    rc.eval(s1, sample);
    if (!out.empty()) {
        const RailSample& prev = out.back();
        dist += std::hypot(sample.pos.x - prev.pos.x, sample.pos.y - prev.pos.y);
    }
    sample.dist = dist;
    out.push_back(sample);
}

u64 shape_hash_of(const std::vector<RailSample>& samples) {
    Hasher64 h(0x534841504Eull);
    for (const RailSample& s : samples) {
        const i64 q[4] = {static_cast<i64>(std::llround(s.pos.x * 10000.0)), static_cast<i64>(std::llround(s.pos.y * 10000.0)),
                          static_cast<i64>(std::llround(s.pos.z * 10000.0)), static_cast<i64>(std::llround(s.bank * 100000.0))};
        h.bytes(q, sizeof(q));
    }
    return h.finish();
}

// ---- The guideway's ramps -----------------------------------------------------------
// The simulation keeps a guideway's levels in whole metres per node, so a steady climb is a run of
// 1 m steps (docs/core/api.md 17.8). The screen and the trains see it as one straight slope: the
// line through the middles of the steps of a climb (steps of one way within kRampGapM of each
// other), easing onto and off its level runs over half a step's spacing (kRampDefaultM for a
// lone step). Worked out from the map alone, a little way each side, so that the beams, the
// pylons and every train's pose agree wherever their own stretch of line begins.
constexpr double kRampGapM = 64.0;
constexpr double kRampDefaultM = 32.0; // a lone 1 m step: a slope of 1 in 32
constexpr int kRampWalk = 32;          // pieces walked each way

struct RampPiece {
    PieceRef r;
    double x0, len;   // along the window, metres
    double z0, z1;    // its node levels
    bool station;
};

// The window of plain guideway round `r` (in r's direction), and r's place in it.
void ramp_window(const Map& m, PieceRef r, std::vector<RampPiece>& out, std::size_t& at, bool& open_back, bool& open_ahead) {
    std::vector<PieceRef> back;
    PieceRef cur = ref_reverse(r);
    open_back = true;
    for (int k = 0; k < kRampWalk; ++k) {
        PieceRef nx = 0;
        if (!plain_next(m, cur, nx)) {
            open_back = false;
            break;
        }
        back.push_back(ref_reverse(nx));
        cur = nx;
    }
    std::vector<PieceRef> seq(back.rbegin(), back.rend());
    at = seq.size();
    seq.push_back(r);
    cur = r;
    open_ahead = true;
    for (int k = 0; k < kRampWalk; ++k) {
        PieceRef nx = 0;
        if (!plain_next(m, cur, nx)) {
            open_ahead = false;
            break;
        }
        seq.push_back(nx);
        cur = nx;
    }
    out.clear();
    double x = 0.0;
    for (const PieceRef p : seq) {
        const Vec2 a = node_pos(m, p, ref_entry_edge(p));
        const Vec2 b = node_pos(m, p, ref_exit_edge(p));
        const double len = std::hypot(b.x - a.x, b.y - a.y);
        out.push_back(RampPiece{p, x, len, ref_entry_mm(m, p) / 1000.0, ref_exit_mm(m, p) / 1000.0, m.tile_at(ref_tile(p)).station != 0});
        x += len;
    }
}

// The smoothed heights at `count` places `u[k]` metres into guideway piece `r` (`on[k]` false where
// a place is not on a ramp). False when none is.
bool guide_ramp_z(const Map& m, PieceRef r, const double* u, int count, double* z, bool* on) {
    if (ref_layer(r) != kLayerGuide) return false;
    std::vector<RampPiece> w;
    std::size_t at = 0;
    bool open_back = false, open_ahead = false;
    ramp_window(m, r, w, at, open_back, open_ahead);
    struct Step {
        double mid, zmid;
        int sign;
    };
    std::vector<Step> st;
    for (const RampPiece& p : w)
        if (p.z0 != p.z1) st.push_back(Step{p.x0 + p.len / 2.0, (p.z0 + p.z1) / 2.0, p.z1 > p.z0 ? 1 : -1});
    for (int k = 0; k < count; ++k) on[k] = false;
    if (st.empty()) return false;
    const double end = w.back().x0 + w.back().len;
    // The room a ramp has from a step's middle, back (dir -1) or ahead (+1): to the next station piece,
    // to a junction or the line's end, and half way to a step it does not share a climb with.
    const auto room = [&](std::size_t si, int dir) {
        double lim = 1e9;
        const double mid = st[si].mid;
        for (const RampPiece& p : w) {
            if (!p.station) continue;
            if (dir > 0 && p.x0 >= mid) lim = std::min(lim, p.x0 - mid);
            if (dir < 0 && p.x0 + p.len <= mid) lim = std::min(lim, mid - (p.x0 + p.len));
        }
        if (dir > 0 && !open_ahead) lim = std::min(lim, end - mid);
        if (dir < 0 && !open_back) lim = std::min(lim, mid);
        if (dir > 0 && si + 1 < st.size()) lim = std::min(lim, (st[si + 1].mid - mid) / 2.0);
        if (dir < 0 && si > 0) lim = std::min(lim, (mid - st[si - 1].mid) / 2.0);
        return lim;
    };
    const auto climb = [&](std::size_t a, std::size_t b) { return st[a].sign == st[b].sign && st[b].mid - st[a].mid <= kRampGapM; };
    // The grade at a climb's end step: from its neighbour in the climb, else a lone step's.
    const auto spacing = [&](std::size_t si, int dir) { // dir: the side the ramp runs to
        if (dir > 0 && si > 0 && climb(si - 1, si)) return st[si].mid - st[si - 1].mid;
        if (dir < 0 && si + 1 < st.size() && climb(si, si + 1)) return st[si + 1].mid - st[si].mid;
        return kRampDefaultM;
    };
    const auto one = [&](double x, double& out) {
        std::size_t b = 0;
        while (b < st.size() && st[b].mid <= x) ++b; // st[b]: the first step ahead
        if (b > 0 && b < st.size() && climb(b - 1, b)) { // between two steps of a climb: the straight line
            const Step& s0 = st[b - 1];
            const Step& s1 = st[b];
            out = s0.zmid + (s1.zmid - s0.zmid) * (x - s0.mid) / (s1.mid - s0.mid);
            return true;
        }
        if (b > 0) { // after a climb's last step: onto the level
            const std::size_t a = b - 1;
            const double ext = std::min(spacing(a, 1) / 2.0, room(a, 1));
            if (ext > 0.0 && x <= st[a].mid + ext) {
                out = st[a].zmid + st[a].sign * 0.5 * (x - st[a].mid) / ext;
                return true;
            }
        }
        if (b < st.size()) { // before a climb's first step: off the level
            const double ext = std::min(spacing(b, -1) / 2.0, room(b, -1));
            if (ext > 0.0 && x >= st[b].mid - ext) {
                out = st[b].zmid - st[b].sign * 0.5 * (st[b].mid - x) / ext;
                return true;
            }
        }
        return false;
    };
    bool any = false;
    for (int k = 0; k < count; ++k) {
        on[k] = one(w[at].x0 + u[k], z[k]);
        any = any || on[k];
    }
    return any;
}

} // namespace track_geom_impl

double kink_tangent_m(i32 spacing_mm) {
    if (spacing_mm <= 0) return 0.0;
    double spacing = spacing_mm / 1000.0;
    // A run is all straight pieces or all diagonal pieces, so a spacing that is
    // a whole number of diagonals is a diagonal run.
    if (spacing_mm % kDiagonalMm == 0 && spacing_mm % kStraightMm != 0) spacing = (spacing_mm / kDiagonalMm) * (kTileM / 2.0) * 1.4142135623730951;
    return min_of(spacing / 2.0, kKinkTangentCapMm / 1000.0);
}

// ---- RouteCurve ------------------------------------------------------------

void RouteCurve::build(const Map& map, const PathStep* steps, std::size_t count) {
    using namespace track_geom_impl;
    node_.assign(count + 1, Vec2());
    dir_.assign(count, Vec2());
    s_.assign(count + 1, 0.0);
    base_.assign(count, 0.0);
    smooth_.assign(count, 0.0);
    t_.assign(count + 1, 0.0);
    prof_.assign(count, Profile());
    ref_.assign(count, 0);
    arcs_.clear();
    on_arc_.assign(count, OnArc());
    std::vector<i32> arc_of_curve;
    for (std::size_t i = 0; i < count; ++i) {
        const PieceRef r = steps[i].ref;
        ref_[i] = r;
        const Vec2 a = node_pos(map, r, ref_entry_edge(r));
        const Vec2 b = node_pos(map, r, ref_exit_edge(r));
        node_[i] = a;
        if (i + 1 == count) node_[count] = b;
        const double len = std::hypot(b.x - a.x, b.y - a.y);
        base_[i] = len;
        dir_[i] = Vec2{(b.x - a.x) / len, (b.y - a.y) / len};
        s_[i + 1] = s_[i] + len;
        if (i > 0 && steps[i].kink != 0) t_[i] = kink_tangent_m(steps[i].kink);
        Profile& p = prof_[i];
        p.z0 = ref_entry_mm(map, r) / 1000.0;
        p.z1 = ref_exit_mm(map, r) / 1000.0;
        const double gradient = (p.z1 - p.z0) / len;
        p.m0 = end_gradient(map, r, ref_entry_edge(r), gradient);
        p.m1 = end_gradient(map, r, ref_exit_edge(r), gradient);
        if (ref_layer(r) == kLayerGuide) { // its smoothed ramp (the same wherever a line or a train sees it)
            double u[5], zr[5];
            bool on[5];
            for (int k = 0; k < 5; ++k) u[k] = len * k / 4.0;
            p.ramp = guide_ramp_z(map, r, u, 5, zr, on);
            for (int k = 0; k < 5; ++k) {
                const double tt = k / 4.0; // off a ramp: the cubic through the node levels, as below
                const double h0 = (2.0 * tt - 3.0) * tt * tt + 1.0;
                p.rz[k] = on[k] ? zr[k] : h0 * p.z0 + (1.0 - h0) * p.z1;
            }
        }
        // On a big curve?
        i32 pos = 0;
        const i32 ci = map.curve_index.empty() ? -1 : curve_at(map, r, &pos);
        if (ci < 0) continue;
        if (arc_of_curve.empty()) arc_of_curve.assign(map.curves.size(), -1);
        if (arc_of_curve[static_cast<std::size_t>(ci)] < 0) {
            const TrackCurve& c = map.curves[static_cast<std::size_t>(ci)];
            const CurveInfo& info = map.curve_info[static_cast<std::size_t>(ci)];
            const int hout = (c.heading + c.turn) & 7;
            const auto unit = [](int h) {
                const double l = std::hypot(static_cast<double>(kHeadingHx[h]), static_cast<double>(kHeadingHy[h]));
                return Vec2{kHeadingHx[h] / l, kHeadingHy[h] / l};
            };
            Arc arc;
            arc.r = c.radius_mm / 1000.0;
            arc.din = unit(c.heading);
            arc.dout = unit(hout);
            arc.side = (arc.din.x * arc.dout.y - arc.din.y * arc.dout.x) >= 0.0 ? 1.0 : -1.0;
            const double t = arc.r * kTan22;
            const Vec2 corner{c.hx * (kTileM / 2.0), c.hy * (kTileM / 2.0)};
            arc.a = Vec2{info.ahx * (kTileM / 2.0), info.ahy * (kTileM / 2.0)};
            arc.t1 = Vec2{corner.x - arc.din.x * t, corner.y - arc.din.y * t};
            arc.t2 = Vec2{corner.x + arc.dout.x * t, corner.y + arc.dout.y * t};
            arc.centre = Vec2{arc.t1.x - arc.din.y * arc.side * arc.r, arc.t1.y + arc.din.x * arc.side * arc.r};
            const Vec2 bn{info.bhx * (kTileM / 2.0), info.bhy * (kTileM / 2.0)};
            arc.l1 = std::hypot(arc.t1.x - arc.a.x, arc.t1.y - arc.a.y);
            arc.larc = arc.r * kPiD / 4.0;
            arc.len = arc.l1 + arc.larc + std::hypot(bn.x - arc.t2.x, bn.y - arc.t2.y);
            arc.cum = info.cum;
            arc_of_curve[static_cast<std::size_t>(ci)] = static_cast<i32>(arcs_.size());
            arcs_.push_back(std::move(arc));
        }
        OnArc& o = on_arc_[i];
        o.arc = arc_of_curve[static_cast<std::size_t>(ci)];
        o.pos = pos;
        o.fwd = map.curve_info[static_cast<std::size_t>(ci)].pieces[static_cast<std::size_t>(pos)] == r;
    }
    for (std::size_t i = 0; i < count; ++i) {
        if (on_arc_[i].arc >= 0) { // a big curve's share of its smooth length
            const Arc& a = arcs_[static_cast<std::size_t>(on_arc_[i].arc)];
            const std::size_t p = static_cast<std::size_t>(on_arc_[i].pos);
            smooth_[i] = a.len * (a.cum[p + 1] - a.cum[p]) / a.cum.back();
            continue;
        }
        double overlap = 0.0;
        const std::size_t j0 = i > 4 ? i - 4 : 1;
        for (std::size_t j = max_of<std::size_t>(j0, 1); j < count && j <= i + 5; ++j) {
            if (t_[j] <= 0.0) continue;
            const double lo = max_of(s_[i], s_[j] - t_[j]);
            const double hi = min_of(s_[i + 1], s_[j] + t_[j]);
            if (hi > lo) overlap += hi - lo;
        }
        smooth_[i] = base_[i] - kArcShorten * overlap;
    }
}

std::size_t RouteCurve::step_at(double s) const {
    const std::size_t n = base_.size();
    if (n == 0) return 0;
    std::size_t lo = 0;
    std::size_t hi = n - 1;
    while (lo < hi) {
        const std::size_t mid = (lo + hi + 1) / 2;
        if (s_[mid] <= s) lo = mid;
        else hi = mid - 1;
    }
    return lo;
}

void RouteCurve::Arc::at(double u, Vec2& pos, Vec2& dir, double& bank) const {
    using namespace track_geom_impl;
    bank = 0.0;
    if (u <= l1) {
        pos = Vec2{a.x + din.x * u, a.y + din.y * u};
        dir = din;
        return;
    }
    if (u >= l1 + larc) {
        const double v = u - l1 - larc;
        pos = Vec2{t2.x + dout.x * v, t2.y + dout.y * v};
        dir = dout;
        return;
    }
    const double frac = (u - l1) / larc;
    const double phi = side * frac * (kPiD / 4.0);
    const double c = std::cos(phi);
    const double sn = std::sin(phi);
    const double rx = t1.x - centre.x;
    const double ry = t1.y - centre.y;
    pos = Vec2{centre.x + rx * c - ry * sn, centre.y + rx * sn + ry * c};
    dir = Vec2{din.x * c - din.y * sn, din.x * sn + din.y * c};
    bank = side * min_of(kMaxBankRad, (60.0 / r) * kPiD / 180.0) * smoothstep01(frac / 0.15) * smoothstep01((1.0 - frac) / 0.15);
}

double RouteCurve::arc_u(std::size_t i, double u) const {
    const OnArc& o = on_arc_[i];
    const Arc& a = arcs_[static_cast<std::size_t>(o.arc)];
    const std::size_t p = static_cast<std::size_t>(o.pos);
    const double f = clamp_of(u / base_[i], 0.0, 1.0);
    const double w = a.cum[p + 1] - a.cum[p];
    const double c = o.fwd ? a.cum[p] + f * w : a.cum[p + 1] - f * w;
    return a.len * c / a.cum.back();
}

double RouteCurve::big_radius_at(double s) const {
    if (arcs_.empty() || base_.empty()) return 0.0;
    const std::size_t i = step_at(s);
    return on_arc_[i].arc >= 0 ? arcs_[static_cast<std::size_t>(on_arc_[i].arc)].r : 0.0;
}

double RouteCurve::logical_from_smooth(std::size_t i, double smooth_m) const {
    using namespace track_geom_impl;
    const std::size_t count = base_.size();
    if (on_arc_[i].arc >= 0) return smooth_[i] > 0.0 ? clamp_of(smooth_m / smooth_[i], 0.0, 1.0) * base_[i] : 0.0;
    double pos = 0.0; // logical offset reached
    double acc = 0.0; // smooth length used
    if (smooth_m <= 0.0) return 0.0;
    const std::size_t j0 = i > 4 ? i - 4 : 1;
    for (std::size_t j = max_of<std::size_t>(j0, 1); j < count && j <= i + 5; ++j) {
        if (t_[j] <= 0.0) continue;
        const double a = max_of(0.0, s_[j] - t_[j] - s_[i]);
        const double b = min_of(base_[i], s_[j] + t_[j] - s_[i]);
        if (b <= a) continue;
        if (smooth_m <= acc + (a - pos)) return pos + (smooth_m - acc);
        acc += a - pos;
        pos = a;
        const double arc = (b - a) * (1.0 - kArcShorten);
        if (smooth_m <= acc + arc) return a + (smooth_m - acc) / (1.0 - kArcShorten);
        acc += arc;
        pos = b;
    }
    return min_of(base_[i], pos + (smooth_m - acc));
}

void RouteCurve::eval(double s, RailSample& out) const {
    using namespace track_geom_impl;
    const std::size_t count = base_.size();
    out = RailSample();
    if (count == 0) return;
    const std::size_t i = step_at(s);
    const double u = s - s_[i]; // may run past either end: the line continues straight
    out.piece = ref_key(ref_[i]);
    out.layer = static_cast<u8>(ref_layer(ref_[i]));

    // Height along the piece: a cubic through the two node levels (a guideway on a ramp: its line).
    const Profile& p = prof_[i];
    const double tt = clamp_of(u / base_[i], 0.0, 1.0);
    double z = p.z0;
    double dzds = 0.0;
    if (p.ramp) {
        const int k = min_of(3, static_cast<int>(tt * 4.0));
        const double f = tt * 4.0 - k;
        z = p.rz[k] + (p.rz[k + 1] - p.rz[k]) * f;
        dzds = (p.rz[k + 1] - p.rz[k]) / (base_[i] / 4.0);
    } else if (p.z0 != p.z1) {
        const double h0 = (2.0 * tt - 3.0) * tt * tt + 1.0;
        const double g0 = ((tt - 2.0) * tt + 1.0) * tt;
        const double g1 = (tt - 1.0) * tt * tt;
        z = h0 * p.z0 + (1.0 - h0) * p.z1 + base_[i] * (g0 * p.m0 + g1 * p.m1);
        dzds = (6.0 * tt * tt - 6.0 * tt) * (p.z0 - p.z1) / base_[i] + (3.0 * tt * tt - 4.0 * tt + 1.0) * p.m0 + (3.0 * tt * tt - 2.0 * tt) * p.m1;
    }

    // On a big curve?
    if (on_arc_[i].arc >= 0 && u >= 0.0 && u <= base_[i]) {
        const Arc& a = arcs_[static_cast<std::size_t>(on_arc_[i].arc)];
        Vec2 pos;
        Vec2 dir;
        double bank = 0.0;
        a.at(arc_u(i, u), pos, dir, bank);
        const double k = smooth_[i] / base_[i]; // plan metres per logical metre
        const double sgn = on_arc_[i].fwd ? 1.0 : -1.0;
        out.pos = Vec3{pos.x, pos.y, z};
        out.tangent = unit3(Vec3{dir.x * k * sgn, dir.y * k * sgn, dzds});
        out.bank = static_cast<float>(bank * sgn);
        return;
    }
    // Inside a fillet?
    const std::size_t j0 = i > 4 ? i - 4 : 1;
    for (std::size_t j = max_of<std::size_t>(j0, 1); j < count && j <= i + 5; ++j) {
        const double t = t_[j];
        if (t <= 0.0 || s <= s_[j] - t || s >= s_[j] + t) continue;
        const Vec2 din = dir_[j - 1];
        const Vec2 dout = dir_[j];
        const double side = (din.x * dout.y - din.y * dout.x) >= 0.0 ? 1.0 : -1.0; // +1: turns left
        const double radius = t / kTan22;
        const Vec2 t1{node_[j].x - din.x * t, node_[j].y - din.y * t};
        const Vec2 centre{t1.x - din.y * side * radius, t1.y + din.x * side * radius};
        const double frac = (s - (s_[j] - t)) / (2.0 * t);
        const double phi = side * frac * (kPiD / 4.0);
        const double c = std::cos(phi);
        const double sn = std::sin(phi);
        const double rx = t1.x - centre.x;
        const double ry = t1.y - centre.y;
        out.pos = Vec3{centre.x + rx * c - ry * sn, centre.y + rx * sn + ry * c, z};
        const double k = 1.0 - kArcShorten; // plan metres per logical metre on the arc
        out.tangent = unit3(Vec3{(din.x * c - din.y * sn) * k, (din.x * sn + din.y * c) * k, dzds});
        const double bank = min_of(kMaxBankRad, (60.0 / radius) * kPiD / 180.0);
        out.bank = static_cast<float>(side * bank * smoothstep01(frac / 0.3) * smoothstep01((1.0 - frac) / 0.3));
        return;
    }
    out.pos = Vec3{node_[i].x + dir_[i].x * u, node_[i].y + dir_[i].y * u, z};
    out.tangent = unit3(Vec3{dir_[i].x, dir_[i].y, dzds});
}

void RouteCurve::breakpoints(double s0, double s1, std::vector<double>& out) const {
    out.clear();
    out.push_back(s0);
    for (std::size_t i = 0; i < s_.size(); ++i) {
        if (s_[i] > s0 && s_[i] < s1) out.push_back(s_[i]);
        if (t_[i] > 0.0) {
            const double a = s_[i] - t_[i];
            const double b = s_[i] + t_[i];
            if (a > s0 && a < s1) out.push_back(a);
            if (b > s0 && b < s1) out.push_back(b);
        }
    }
    out.push_back(s1);
    std::sort(out.begin(), out.end());
    std::size_t kept = 1;
    for (std::size_t i = 1; i < out.size(); ++i)
        if (out[i] - out[kept - 1] > 1e-6) out[kept++] = out[i];
    out.resize(kept);
    if (out.size() < 2) out.push_back(s1);
}

bool RouteCurve::on_curve_or_grade(double s) const {
    const std::size_t count = base_.size();
    if (count == 0) return false;
    const std::size_t i = step_at(s);
    if (prof_[i].z0 != prof_[i].z1 || prof_[i].ramp || on_arc_[i].arc >= 0) return true;
    const std::size_t j0 = i > 4 ? i - 4 : 1;
    for (std::size_t j = max_of<std::size_t>(j0, 1); j < count && j <= i + 5; ++j)
        if (t_[j] > 0.0 && s > s_[j] - t_[j] && s < s_[j] + t_[j]) return true;
    return false;
}

bool curve_line(const Map& map, const TrackCurve& c, double step_m, std::vector<Vec2>& out) {
    using namespace track_geom_impl;
    out.clear();
    CurveInfo info;
    if (!curve_walk(map, c, info)) return false;
    const auto unit = [](int h) {
        const double l = std::hypot(static_cast<double>(kHeadingHx[h]), static_cast<double>(kHeadingHy[h]));
        return Vec2{kHeadingHx[h] / l, kHeadingHy[h] / l};
    };
    const Vec2 din = unit(c.heading);
    const Vec2 dout = unit((c.heading + c.turn) & 7);
    const double r = c.radius_mm / 1000.0;
    const double side = (din.x * dout.y - din.y * dout.x) >= 0.0 ? 1.0 : -1.0;
    const double t = r * kTan22;
    const Vec2 corner{c.hx * (kTileM / 2.0), c.hy * (kTileM / 2.0)};
    const Vec2 a{info.ahx * (kTileM / 2.0), info.ahy * (kTileM / 2.0)};
    const Vec2 b{info.bhx * (kTileM / 2.0), info.bhy * (kTileM / 2.0)};
    const Vec2 t1{corner.x - din.x * t, corner.y - din.y * t};
    const Vec2 t2{corner.x + dout.x * t, corner.y + dout.y * t};
    const Vec2 centre{t1.x - din.y * side * r, t1.y + din.x * side * r};
    out.push_back(a);
    out.push_back(t1);
    const double arc = r * kPiD / 4.0;
    const int n = max_of(2, static_cast<int>(std::ceil(arc / max_of(step_m, 0.05))));
    for (int i = 1; i < n; ++i) {
        const double phi = side * (kPiD / 4.0) * i / n;
        const double rx = t1.x - centre.x;
        const double ry = t1.y - centre.y;
        out.push_back(Vec2{centre.x + rx * std::cos(phi) - ry * std::sin(phi), centre.y + rx * std::sin(phi) + ry * std::cos(phi)});
    }
    out.push_back(t2);
    out.push_back(b);
    return true;
}

// ---- Whole-map geometry ------------------------------------------------------

void build_track_geometry(const Map& map, const Terrain* terrain, const GeometryOptions& options, TrackGeometry& out, const std::vector<u32>* tile_list) {
    using namespace track_geom_impl;
    out.lines.clear();
    out.junctions.clear();
    out.structures.clear();

    // Every piece on the map, in ascending key order.
    std::vector<PieceRef> keys;
    const u32 tiles = tile_list ? static_cast<u32>(tile_list->size()) : map.tile_count();
    for (u32 k = 0; k < tiles; ++k) {
        const u32 ti = tile_list ? (*tile_list)[k] : k;
        if (ti >= map.tile_count()) continue;
        const Tile& t = map.tile_at(ti);
        if (t.track == 0 && t.bridge == kAxisNone && t.tunnel == kAxisNone && t.guide == 0) continue;
        for (int p = 0; p < kPieceCount; ++p)
            if ((t.track & (1u << p)) != 0) keys.push_back(make_ref(ti, kLayerSurface, static_cast<Piece>(p), 0));
        if (t.bridge != kAxisNone) keys.push_back(make_ref(ti, kLayerBridge, axis_piece(t.bridge), 0));
        if (t.tunnel != kAxisNone) keys.push_back(make_ref(ti, kLayerTunnel, axis_piece(t.tunnel), 0));
        for (int p = 0; p < kPieceCount; ++p)
            if ((t.guide & (1u << p)) != 0) keys.push_back(make_ref(ti, kLayerGuide, static_cast<Piece>(p), 0));
    }
    std::sort(keys.begin(), keys.end());
    keys.erase(std::unique(keys.begin(), keys.end()), keys.end()); // (a caller's list may name a tile twice)
    const auto index_of = [&](PieceRef r) {
        return static_cast<std::size_t>(std::lower_bound(keys.begin(), keys.end(), ref_key(r)) - keys.begin());
    };

    // Trunks: chains of pieces joined by plain nodes.
    std::vector<u8> visited(keys.size(), 0);
    std::vector<PathStep> steps;
    for (std::size_t k = 0; k < keys.size(); ++k) {
        if (visited[k] != 0) continue;
        PieceRef first = keys[k]; // direction 0
        bool closed = false;
        for (;;) { // walk back to the start of the chain
            PieceRef prev = 0;
            if (!plain_next(map, ref_reverse(first), prev)) break;
            prev = ref_reverse(prev);
            if (ref_key(prev) == keys[k]) {
                closed = true;
                break;
            }
            first = prev;
        }
        if (closed) first = keys[k];
        std::vector<PieceRef> chain;
        for (PieceRef cur = first;;) {
            chain.push_back(cur);
            visited[index_of(cur)] = 1;
            PieceRef next = 0;
            if (!plain_next(map, cur, next) || ref_key(next) == ref_key(first)) break;
            cur = next;
        }
        const std::size_t n = chain.size();
        const std::size_t wrap = closed ? min_of<std::size_t>(4, n) : 0; // context round the join of a loop
        steps.assign(n + 2 * wrap, PathStep());
        for (std::size_t i = 0; i < wrap; ++i) steps[i].ref = chain[n - wrap + i];
        for (std::size_t i = 0; i < n; ++i) steps[wrap + i].ref = chain[i];
        for (std::size_t i = 0; i < wrap; ++i) steps[wrap + n + i].ref = chain[i];
        finish_path_steps(map, steps, 0, 0);
        RouteCurve rc;
        rc.build(map, steps.data(), steps.size());
        double s0 = rc.logical_start(wrap);
        double s1 = rc.logical_start(wrap + n - 1) + rc.base_len(wrap + n - 1);
        if (!closed) {
            s0 += junction_reach_m(map, ref_reverse(chain.front()));
            s1 -= junction_reach_m(map, chain.back());
        }
        if (s1 - s0 < 1e-4) continue; // the whole chain lies inside junction curves
        CentreLine line;
        line.kind = LineKind::Trunk;
        line.closed = closed;
        line.from = chain.front();
        line.to = chain.back();
        line.id = (static_cast<u64>(1) << 60) | static_cast<u64>(chain.front());
        sample_range(rc, s0, s1, options, line.samples);
        line.shape_hash = shape_hash_of(line.samples);
        out.lines.push_back(std::move(line));
    }

    // Connections: every way through every junction node.
    std::map<u64, u32> junction_index;
    for (std::size_t k = 0; k < keys.size(); ++k) {
        for (u32 dir = 0; dir < 2; ++dir) {
            const PieceRef a = keys[k] | dir;
            if (!exit_is_junction(map, a)) continue;
            RefList next;
            successors(map, a, next);
            for (int ni = 0; ni < next.n; ++ni) {
                const PieceRef b = next.v[ni];
                if (ref_key(a) >= ref_key(b)) continue; // each connection once
                const double reach_a = junction_reach_m(map, a);
                const double reach_b = junction_reach_m(map, ref_reverse(b));
                // The route: back along a's straight run, forward along b's.
                std::vector<PieceRef> back;
                double got = 0.0;
                for (PieceRef cur = ref_reverse(a);;) {
                    back.push_back(ref_reverse(cur));
                    got += ref_base_len(cur) / 1000.0;
                    PieceRef more = 0;
                    if (got >= reach_a + 0.5 || !plain_next(map, cur, more) || ref_heading(more) != ref_heading(cur)) break;
                    cur = more;
                }
                steps.clear();
                for (std::size_t i = back.size(); i-- > 0;) {
                    PathStep st;
                    st.ref = back[i];
                    steps.push_back(st);
                }
                const std::size_t node_step = steps.size();
                got = 0.0;
                for (PieceRef cur = b;;) {
                    PathStep st;
                    st.ref = cur;
                    steps.push_back(st);
                    got += ref_base_len(cur) / 1000.0;
                    PieceRef more = 0;
                    if (got >= reach_b + 0.5 || !plain_next(map, cur, more) || ref_heading(more) != ref_heading(cur)) break;
                    cur = more;
                }
                const int turn = heading_turn(ref_heading(a), ref_heading(b));
                i32 spacing = 0;
                if (turn != 0) {
                    spacing = kink_spacing(map, a, b);
                    steps[node_step].kink = static_cast<u16>(spacing);
                }
                RouteCurve rc;
                rc.build(map, steps.data(), steps.size());
                const double sj = rc.logical_start(node_step);

                JunctionBranch branch;
                branch.from = a;
                branch.to = b;
                branch.turn = static_cast<i8>(turn);
                branch.tangent_m = static_cast<float>(kink_tangent_m(spacing));
                branch.radius_m = static_cast<float>(kink_tangent_m(spacing) / kTan22);
                branch.line = 0xFFFFFFFFu;
                if (reach_a + reach_b > 1e-4) {
                    CentreLine line;
                    line.kind = LineKind::Connection;
                    line.from = a;
                    line.to = b;
                    line.id = (static_cast<u64>(2) << 60) | (static_cast<u64>(a) << 30) | static_cast<u64>(b);
                    sample_range(rc, sj - reach_a, sj + reach_b, options, line.samples);
                    line.shape_hash = shape_hash_of(line.samples);
                    branch.line = static_cast<u32>(out.lines.size());
                    out.lines.push_back(std::move(line));
                }

                const u32 ti = ref_tile(a);
                const Edge e = ref_exit_edge(a);
                const i32 hx = map.tile_x(ti) * 2 + kEdgeHx[e];
                const i32 hy = map.tile_y(ti) * 2 + kEdgeHy[e];
                const i32 level_mm = ref_node_mm(map, a, e);
                const i32 level = level_mm / 1000;
                const u64 node_key = (static_cast<u64>(hx) << 40) | (static_cast<u64>(hy) << 16) | static_cast<u64>(level_mm & 0xFFFF);
                auto found = junction_index.find(node_key);
                if (found == junction_index.end()) {
                    Junction j;
                    j.hx = hx;
                    j.hy = hy;
                    j.level = level;
                    j.pos = Vec3{hx * (kTileM / 2.0), hy * (kTileM / 2.0), level_mm / 1000.0};
                    found = junction_index.emplace(node_key, static_cast<u32>(out.junctions.size())).first;
                    out.junctions.push_back(std::move(j));
                }
                out.junctions[found->second].branches.push_back(branch);
            }
        }
    }

    // The guideway's pylons: under the drawn line at the middle of their piece (on a big curve the
    // line runs off the piece's straight chord).
    out.pylons.clear();
    std::map<u32, std::pair<double, double>> span; // pylon piece key -> (first, last) distance along its line
    std::map<u32, std::size_t> line_of;
    if (!map.curve_index.empty())
        for (u32 ti = 0; ti < tiles; ++ti) {
            const Tile& t = map.tile_at(ti);
            if ((t.flags & kTilePylon) == 0 || t.guide == 0) continue;
            int p = 0;
            while ((t.guide & (1u << p)) == 0) ++p;
            const PieceRef r = make_ref(ti, kLayerGuide, static_cast<Piece>(p), 0);
            if (curve_at(map, r) >= 0) span[ref_key(r)] = {1e30, -1e30};
        }
    if (!span.empty()) {
        for (std::size_t li = 0; li < out.lines.size(); ++li)
            for (const RailSample& sm : out.lines[li].samples) {
                const auto it = span.find(sm.piece);
                if (it == span.end() || sm.layer != kLayerGuide) continue;
                if (line_of.count(sm.piece) != 0 && line_of[sm.piece] != li) continue;
                line_of[sm.piece] = li;
                it->second.first = min_of(it->second.first, sm.dist);
                it->second.second = max_of(it->second.second, sm.dist);
            }
    }
    for (u32 ti = 0; ti < tiles; ++ti) {
        const Tile& t = map.tile_at(ti);
        if ((t.flags & kTilePylon) == 0 || t.guide == 0) continue;
        int p = 0;
        while ((t.guide & (1u << p)) == 0) ++p;
        const PieceRef r = make_ref(ti, kLayerGuide, static_cast<Piece>(p), 0);
        const Vec2 a = node_pos(map, r, ref_entry_edge(r));
        const Vec2 b = node_pos(map, r, ref_exit_edge(r));
        GuidePylon py;
        py.top = Vec3{(a.x + b.x) / 2.0, (a.y + b.y) / 2.0, (ref_node_mm(map, r, ref_entry_edge(r)) + ref_node_mm(map, r, ref_exit_edge(r))) / 2000.0};
        py.ground = map.tile_low(map.tile_x(ti), map.tile_y(ti));
        { // on a ramp: under the beam's line
            const double mid = std::hypot(b.x - a.x, b.y - a.y) / 2.0;
            double zr = 0.0;
            bool on = false;
            if (guide_ramp_z(map, r, &mid, 1, &zr, &on)) py.top.z = zr;
        }
        py.yaw = std::atan2(b.y - a.y, b.x - a.x);
        py.x = map.tile_x(ti);
        py.y = map.tile_y(ti);
        if (const auto it = line_of.find(ref_key(r)); it != line_of.end()) { // on a big curve: the drawn line's middle over the piece
            const double mid = 0.5 * (span[ref_key(r)].first + span[ref_key(r)].second);
            const std::vector<RailSample>& sm = out.lines[it->second].samples;
            std::size_t best = 0;
            for (std::size_t k = 0; k < sm.size(); ++k)
                if (std::abs(sm[k].dist - mid) < std::abs(sm[best].dist - mid)) best = k;
            py.top = sm[best].pos;
            py.yaw = std::atan2(sm[best].tangent.y, sm[best].tangent.x);
        }
        py.foot_x = py.top.x;
        py.foot_y = py.top.y;
        if (t.road != 0 || t.track != 0) { // at the verge of a straight road, or the lineside of straight track, beside the traffic
            py.on_road = t.road != 0;
            py.on_track = t.road == 0;
            const double cx = (py.x + 0.5) * kTileM;
            const double cy = (py.y + 0.5) * kTileM;
            const bool ns = t.road != 0 ? (road_edges(t.road) & 5) != 0 : (t.track & (1u << kPieceNS)) != 0;
            if (ns) py.foot_x = cx + (py.top.x < cx - 0.01 ? -kGuideVergeM : kGuideVergeM); // a north-south road
            else py.foot_y = cy + (py.top.y < cy - 0.01 ? -kGuideVergeM : kGuideVergeM);
        }
        out.pylons.push_back(py);
    }

    // Bridges and tunnels.
    for (int pass = 0; pass < 2; ++pass) {
        for (int y = 0; y < map.height(); ++y) {
            for (int x = 0; x < map.width(); ++x) {
                const Tile& t = map.tile(x, y);
                const u8 axis = pass == 0 ? t.bridge : t.tunnel;
                const i32 level = pass == 0 ? t.bridge_level : t.tunnel_level;
                if (axis == kAxisNone) continue;
                const int dx = axis == kAxisEW ? 1 : 0;
                const int dy = axis == kAxisNS ? 1 : 0;
                const auto same = [&](int tx, int ty) {
                    if (!map.has_tile(tx, ty)) return false;
                    const Tile& o = map.tile(tx, ty);
                    return pass == 0 ? (o.bridge == axis && o.bridge_level == level) : (o.tunnel == axis && o.tunnel_level == level);
                };
                if (same(x - dx, y - dy)) continue;
                StructureRun run;
                run.layer = pass == 0 ? kLayerBridge : kLayerTunnel;
                run.axis = axis;
                run.x = x;
                run.y = y;
                run.level = level;
                run.tiles = 1;
                while (same(x + dx * run.tiles, y + dy * run.tiles)) ++run.tiles;
                if (pass == 1) {
                    const double length = run.tiles * kTileM;
                    run.portal_a_m = length;
                    run.portal_b_m = length;
                    if (terrain != nullptr) {
                        const double ox = axis == kAxisEW ? x * kTileM : (x + 0.5) * kTileM;
                        const double oy = axis == kAxisNS ? y * kTileM : (y + 0.5) * kTileM;
                        for (double d = 0.0; d <= length; d += 0.25) {
                            if (terrain->natural_height(ox + dx * d, oy + dy * d) >= level + kTunnelBoreM) {
                                run.portal_a_m = d;
                                break;
                            }
                        }
                        for (double d = 0.0; d <= length; d += 0.25) {
                            if (terrain->natural_height(ox + dx * (length - d), oy + dy * (length - d)) >= level + kTunnelBoreM) {
                                run.portal_b_m = d;
                                break;
                            }
                        }
                    }
                }
                out.structures.push_back(run);
            }
        }
    }
}

} // namespace wb::present
