// Ships and locks posed for the screen (docs/core/api.md 22.5).
#include <cmath>

#include "wb/present/ship.h"

#include "wb/api.h"
#include "sim_internal.h"
#include "water_internal.h"
#include "wb/water.h"

namespace wb::present {

namespace ship_pose_impl {

constexpr double kFilletM = 40.0;
constexpr double kTau = 6.283185307179586;

struct P2 {
    double x, y;
};

P2 at(const ShipPoint& p) { return P2{p.x / 1000.0, p.y / 1000.0}; }
double len2(P2 a, P2 b) { return std::sqrt((b.x - a.x) * (b.x - a.x) + (b.y - a.y) * (b.y - a.y)); }

// The fillet's half length at an inner point k (0 where the route turns sharply back, or at a stop).
double fillet(const std::vector<ShipPoint>& pts, std::size_t k) {
    if (k == 0 || k + 1 >= pts.size()) return 0;
    if (pts[k].kind != kPointCorner && pts[k].kind != kPointWay) return 0;
    const P2 a = at(pts[k - 1]), b = at(pts[k]), c = at(pts[k + 1]);
    const double l0 = len2(a, b), l1 = len2(b, c);
    if (l0 < 1e-6 || l1 < 1e-6) return 0;
    const double dot = ((b.x - a.x) * (c.x - b.x) + (b.y - a.y) * (c.y - b.y)) / (l0 * l1);
    if (dot < -0.2) return 0; // sharper than about 100 degrees: the sim turns it on the spot
    return std::fmin(kFilletM, std::fmin(l0 / 2, l1 / 2));
}

bool wet(const Map& m, double x, double y) {
    const i32 tx = static_cast<i32>(std::floor(x / 8.0)), ty = static_cast<i32>(std::floor(y / 8.0));
    return m.has_tile(tx, ty) && is_water(m.tile(tx, ty));
}

// water (night 5): how far a hull of length `hull` with its middle at c, along
// d, must slide along its own length so that it lies over water from stern to bow (0 when it does; 0 when no slide up to
// half its length does). A ship berths with its middle at the quay's middle; where the water in front of a short quay
// ends to one side (a shipyard beside it, a bend), its overhang lay over the bank.
double berth_slide(const Map& m, P2 c, P2 d, double hull) {
    const double half = hull * 0.5 - 1.0;
    const auto fits = [&](double o) {
        for (double t = -half; t <= half + 1e-9; t += 2.0)
            if (!wet(m, c.x + d.x * (o + t), c.y + d.y * (o + t))) return false;
        return wet(m, c.x + d.x * (o + half), c.y + d.y * (o + half));
    };
    if (fits(0)) return 0;
    for (double o = 0.5; o <= hull * 0.5 + 1e-9; o += 0.5) {
        if (fits(o)) return o;
        if (fits(-o)) return -o;
    }
    // A hull longer than the straight water in front (a long ship at a short quay on a bend): the slide that leaves the
    // least of it over land.
    const auto wet_count = [&](double o) {
        int n = 0;
        for (double t = -half; t <= half + 1e-9; t += 2.0) n += wet(m, c.x + d.x * (o + t), c.y + d.y * (o + t)) ? 1 : 0;
        return n;
    };
    double best = 0;
    int most = wet_count(0);
    for (double o = 0.5; o <= hull * 0.5 + 1e-9; o += 0.5)
        for (const double oo : {o, -o}) {
            const int n = wet_count(oo);
            if (n > most) { most = n; best = oo; }
        }
    return best;
}

// The slide of a hull berthed at b (berth_slide), along the quay: a quay is a row along x or y, and the berth lies just
// off its edge, so land is within a beam on one side across the quay's axis. Not at a quay (no land that near, or none
// of the slides fits): no slide.
P2 berth_offset(const Map& m, P2 b, double hull, double half_beam) {
    P2 best{0, 0};
    double best_abs = 1e9;
    for (int axis = 0; axis < 2; ++axis) {
        const P2 d = axis == 0 ? P2{1, 0} : P2{0, 1};
        const P2 n{-d.y, d.x};
        const double r = half_beam + 1.5;
        if (wet(m, b.x + n.x * r, b.y + n.y * r) && wet(m, b.x - n.x * r, b.y - n.y * r)) continue;
        const double o = berth_slide(m, b, d, hull);
        bool lies_wet = o == 0;   // (no slide: it lies over water already, or nothing helps)
        for (double t = -(hull * 0.5 - 1.0); lies_wet && t <= hull * 0.5 - 1.0 + 1e-9; t += 2.0) lies_wet = wet(m, b.x + d.x * t, b.y + d.y * t);
        if ((o != 0 || lies_wet) && std::fabs(o) < best_abs) {
            best_abs = std::fabs(o);
            best = P2{d.x * o, d.y * o};
        }
    }
    return best;
}

// The fillet, as tight as the water needs (water, 2026-11-16: "boats in canals are weird"). A 40 m fillet rounds a corner
// up to 16 m inside it: on a canal or brook one tile wide the hull swept over the bank. The curve is drawn in (down to the
// corner tile's own half) until its middle and quarters, and the hull's inner side there, lie over water tiles.
double fillet_in_water(const Map& m, const std::vector<ShipPoint>& pts, std::size_t k, double half_beam) {
    double h = fillet(pts, k);
    if (h <= 4.0) return h;
    const P2 p0 = at(pts[k - 1]), p1 = at(pts[k]), p2 = at(pts[k + 1]);
    const double li = len2(p0, p1), lo = len2(p1, p2);
    const P2 di{(p1.x - p0.x) / li, (p1.y - p0.y) / li}, dout{(p2.x - p1.x) / lo, (p2.y - p1.y) / lo};
    P2 in{dout.x - di.x, dout.y - di.y};
    const double il = std::sqrt(in.x * in.x + in.y * in.y);
    if (il < 1e-6) return h;
    in = P2{in.x / il, in.y / il};
    for (int tries = 0; tries < 8 && h > 4.0; ++tries) {
        const P2 A{p1.x - di.x * h, p1.y - di.y * h}, B{p1.x + dout.x * h, p1.y + dout.y * h};
        bool ok = true;
        for (const double t : {0.25, 0.5, 0.75}) {
            const double mt = 1 - t;
            const P2 q{mt * mt * A.x + 2 * mt * t * p1.x + t * t * B.x, mt * mt * A.y + 2 * mt * t * p1.y + t * t * B.y};
            if (!wet(m, q.x, q.y) || !wet(m, q.x + in.x * half_beam, q.y + in.y * half_beam)) {
                ok = false;
                break;
            }
        }
        if (ok) return h;
        h = std::fmax(4.0, h * 0.6);
    }
    return h;
}

} // namespace ship_pose_impl

void pose_ship(const Map& map, const Content& content, const ShipView& v, double alpha, ShipPose& out) {
    using namespace ship_pose_impl;
    alpha = alpha < 0 ? 0 : (alpha > 1 ? 1 : alpha);
    out = ShipPose();
    out.visible = v.state != ShipState::InDepot;
    out.pos.z = (v.z_prev_mm + (v.z_mm - v.z_prev_mm) * alpha) / 1000.0;
    out.speed_m_s = v.speed_q / 65536.0 * kTicksPerSecond;
    const std::vector<ShipPoint>& pts = v.points;
    if (pts.empty()) return;
    // Distance along the route from points[0], at alpha.
    double s = 0;
    for (std::size_t k = 0; k < v.seg && k + 1 < pts.size(); ++k) s += len2(at(pts[k]), at(pts[k + 1]));
    s += v.seg_off / 1000.0 - (1.0 - alpha) * (v.last_move_q / 65536.0) / 1000.0;
    if (s < 0) s = 0;
    const double half_beam = (v.type < content.vehicles.size() && content.vehicles[v.type].beam_mm > 0 ? content.vehicles[v.type].beam_mm / 2000.0 : 2.5) + 0.8;
    // Where the route puts a point s metres from points[0], and its way there (corners rounded).
    const auto path_at = [&](double s_at, P2& pos, P2& dir) {
        // Find the stretch it is on.
        std::size_t k = 0;
        double base = 0;
        while (k + 1 < pts.size()) {
            const double l = len2(at(pts[k]), at(pts[k + 1]));
            if (s_at <= base + l || k + 2 >= pts.size()) break;
            base += l;
            ++k;
        }
        pos = at(pts[k]);
        dir = P2{1, 0};
        if (k + 1 < pts.size()) {
            const P2 a = at(pts[k]), b = at(pts[k + 1]);
            const double l = len2(a, b);
            const double u = l > 1e-9 ? std::fmin(std::fmax((s_at - base) / l, 0.0), 1.0) : 0.0;
            pos = P2{a.x + (b.x - a.x) * u, a.y + (b.y - a.y) * u};
            if (l > 1e-9) dir = P2{(b.x - a.x) / l, (b.y - a.y) / l};
            // Round the corner at the stretch's end or start.
            const double along = s_at - base;
            const double h1 = fillet_in_water(map, pts, k + 1, half_beam); // the corner ahead
            const double h0 = fillet_in_water(map, pts, k, half_beam);     // the corner behind
            int corner = -1;
            double t = 0;
            if (h1 > 0 && along > l - h1) {
                corner = static_cast<int>(k + 1);
                t = (along - (l - h1)) / (2 * h1);
            } else if (h0 > 0 && along < h0) {
                corner = static_cast<int>(k);
                t = 0.5 + along / (2 * h0);
            }
            if (corner > 0) {
                const std::size_t c = static_cast<std::size_t>(corner);
                const double h = corner == static_cast<int>(k + 1) ? h1 : h0;
                const P2 p0 = at(pts[c - 1]), p1 = at(pts[c]), p2 = at(pts[c + 1]);
                const double li = len2(p0, p1), lo = len2(p1, p2);
                const P2 di{(p1.x - p0.x) / li, (p1.y - p0.y) / li}, dout{(p2.x - p1.x) / lo, (p2.y - p1.y) / lo};
                const P2 A{p1.x - di.x * h, p1.y - di.y * h}, B{p1.x + dout.x * h, p1.y + dout.y * h};
                // A quadratic Bezier from A through the corner's pull to B: tangent to both stretches.
                const double m = 1 - t;
                pos = P2{m * m * A.x + 2 * m * t * p1.x + t * t * B.x, m * m * A.y + 2 * m * t * p1.y + t * t * B.y};
                const P2 tan{2 * m * (p1.x - A.x) + 2 * t * (B.x - p1.x), 2 * m * (p1.y - A.y) + 2 * t * (B.y - p1.y)};
                const double tl = std::sqrt(tan.x * tan.x + tan.y * tan.y);
                if (tl > 1e-9) dir = P2{tan.x / tl, tan.y / tl};
            }
        }
    };
    P2 pos{0, 0}, dir{1, 0};
    path_at(s, pos, dir);
    // A hull lies along the water over its own length. On a brook one tile wide the route is a staircase with a
    // corner every 8 m, and a 38 m barge swung its whole length to each one. Its heading is the line from its stern's
    // place on the route to its bow's, its middle between the two and its own place; near a stop (a berth, a lock, a
    // shipyard, the start) this eases back to the route's own way, which the simulation turns it from.
    const double hull = v.type < content.vehicles.size() ? content.vehicles[v.type].length_mm / 1000.0 : 0.0;
    if (hull > 6.0 && pts.size() >= 2) {
        double hard_before = -1e9, hard_after = 1e9, run = 0;
        for (std::size_t q = 0; q < pts.size(); ++q) {
            if (q > 0) run += len2(at(pts[q - 1]), at(pts[q]));
            const bool hard = q == pts.size() - 1 || (pts[q].kind != kPointCorner && pts[q].kind != kPointWay);
            if (hard && run <= s) hard_before = run;
            if (hard && run >= s && hard_after > 1e8) hard_after = run;
        }
        const double total = run;
        const double reach = hull * 0.42;
        const auto along_at = [&](double sa, P2& pa) {
            P2 da{1, 0};
            if (sa < 0) {
                path_at(0, pa, da);
                pa = P2{pa.x + da.x * sa, pa.y + da.y * sa};
            } else if (sa > total) {
                path_at(total, pa, da);
                pa = P2{pa.x + da.x * (sa - total), pa.y + da.y * (sa - total)};
            } else {
                path_at(sa, pa, da);
            }
        };
        P2 stern{0, 0}, bow{0, 0};
        along_at(s - reach, stern);
        along_at(s + reach, bow);
        const double cl = len2(stern, bow);
        const double near_stop = std::fmin(s - hard_before, hard_after - s);
        const double wgt = near_stop <= 0 ? 0.0 : std::fmin(1.0, near_stop / (0.6 * hull));
        const double ease = wgt * wgt * (3 - 2 * wgt);
        if (cl > 1.0 && ease > 0) {
            const P2 cd{(bow.x - stern.x) / cl, (bow.y - stern.y) / cl};
            const P2 mixed{dir.x + (cd.x - dir.x) * ease, dir.y + (cd.y - dir.y) * ease};
            const double ml = std::sqrt(mixed.x * mixed.x + mixed.y * mixed.y);
            if (ml > 1e-6) dir = P2{mixed.x / ml, mixed.y / ml};
            const P2 mid{(stern.x + bow.x) * 0.5, (stern.y + bow.y) * 0.5};
            pos = P2{pos.x + (mid.x - pos.x) * 0.5 * ease, pos.y + (mid.y - pos.y) * 0.5 * ease};
        }
    }
    double heading = std::atan2(dir.y, dir.x);
    const bool still = v.state == ShipState::Turning || v.state == ShipState::Berthed || v.state == ShipState::InLock || v.state == ShipState::WaitingLock ||
                       v.state == ShipState::WaitingBerth || v.state == ShipState::NoRoute || v.state == ShipState::Idle || v.state == ShipState::Leaving;
    if (still) { // standing or turning on the spot: its own heading
        double hd = v.heading;
        if (v.state == ShipState::Turning && v.turn_total > 0) {
            const double done = (static_cast<double>(v.turn_total - v.turn_left) - (1.0 - alpha)) / v.turn_total;
            hd = v.turn_from + v.turn_by * std::fmin(std::fmax(done, 0.0), 1.0);
        }
        heading = hd / 65536.0 * kTau;
    }
    // water (night 5): at a berth the hull slides along the quay onto the water in front of it (berth_offset), eased in over
    // the last stretch of the way there and out over the first of the way away; under way it keeps to its route. The
    // slide is worked out from the berth alone, so it is the same at every frame (the pose stays continuous).
    if (hull > 6.0) {
        const double ease_m = std::fmin(0.5 * hull, 24.0);
        P2 off{0, 0};
        double wgt = 0;
        if (pts.back().kind == kPointBerth) {
            double total = 0;
            for (std::size_t q = 1; q < pts.size(); ++q) total += len2(at(pts[q - 1]), at(pts[q]));
            const double nb = 1.0 - std::fmin(1.0, std::fmax(0.0, total - s) / ease_m);
            if (nb > 0) { off = berth_offset(map, at(pts.back()), hull, half_beam); wgt = nb; }
        }
        if (wgt <= 0 && pts.front().kind == kPointStart && pts.size() >= 2) {
            double reach = len2(at(pts[0]), at(pts[1]));
            if (pts.size() >= 3) reach += len2(at(pts[1]), at(pts[2]));
            const double ns = 1.0 - std::fmin(1.0, s / std::fmin(ease_m, reach));
            if (ns > 0) { off = berth_offset(map, at(pts.front()), hull, half_beam); wgt = ns; }
        }
        if (wgt > 0) {
            const double e = wgt * wgt * (3 - 2 * wgt);
            pos = P2{pos.x + off.x * e, pos.y + off.y * e};
        }
    }
    out.pos.x = pos.x;
    out.pos.y = pos.y;
    out.forward = Vec3{std::cos(heading), std::sin(heading), 0};
    out.heading_deg = heading * 360.0 / kTau;
}

void pose_lock(const LockView& v, double alpha, LockPose& out) {
    alpha = alpha < 0 ? 0 : (alpha > 1 ? 1 : alpha);
    const double t = v.tick - 1 + alpha; // between the last tick and this one
    const double span = v.phase_to > v.phase_from ? static_cast<double>(v.phase_to - v.phase_from) : 1.0;
    double f = (t - v.phase_from) / span;
    f = f < 0 ? 0 : (f > 1 ? 1 : f);
    const double lo = v.low, hi = static_cast<double>(v.low + v.rise);
    out = LockPose();
    switch (v.phase) {
    case LockPhase::RestLow:
        out.chamber_z = lo;
        out.gate_low_open = 1;
        break;
    case LockPhase::RestHigh:
        out.chamber_z = hi;
        out.gate_high_open = 1;
        break;
    case LockPhase::Closing: // the open pair swings shut
        out.chamber_z = v.heading == 1 ? lo : hi;
        if (v.heading == 1) out.gate_low_open = 1 - f;
        else out.gate_high_open = 1 - f;
        break;
    case LockPhase::Filling: out.chamber_z = lo + (hi - lo) * f; break;
    case LockPhase::Emptying: out.chamber_z = hi - (hi - lo) * f; break;
    case LockPhase::Opening:
        out.chamber_z = v.heading == 1 ? hi : lo;
        if (v.heading == 1) out.gate_high_open = f;
        else out.gate_low_open = f;
        break;
    }
}

} // namespace wb::present

namespace wb {

void water_publish(const World& w, Snapshot& snap) {
    snap.locks.reserve(w.locks.size());
    for (const Lock& l : w.locks) {
        present::LockView v;
        v.id = l.id;
        v.x = l.x;
        v.y = l.y;
        v.up = l.up;
        v.length = l.length;
        v.low = l.low;
        v.rise = l.rise;
        v.phase = l.phase;
        v.heading = l.heading;
        v.phase_from = l.phase_from;
        v.phase_to = l.phase_to;
        v.tick = w.tick;
        v.ship = l.ship;
        snap.locks.push_back(v);
    }
    snap.ships.reserve(w.ships.live_count());
    for (u32 i = 0; i < w.ships.slot_count(); ++i) {
        if (!w.ships.alive_at(i)) continue;
        const Ship& s = w.ships.at(i);
        present::ShipView v;
        v.id = w.ships.id_at(i);
        v.type = s.vehicles.empty() ? 0 : s.vehicles[0];
        v.owner = s.owner;
        v.line = s.line;
        v.state = s.state;
        v.reason = s.reason;
        v.station = s.quay_station;
        v.quay = s.quay_part;
        v.berthed = s.state == ShipState::Berthed || (s.state == ShipState::Turning && s.after_turn == ShipState::Berthed);
        v.lock = s.lock_wait;
        v.depot = s.depot;
        if (const Line* line = w.lines.get(s.line); line != nullptr && !line->stops.empty()) v.next_station = line->stops[s.next_stop % line->stops.size()].station;
        v.speed_q = s.speed_q;
        for (const CargoLoad& c : s.cargo) v.load += c.amount;
        if (!s.vehicles.empty() && s.vehicles[0] < w.content->vehicles.size()) v.capacity = static_cast<u32>(w.content->vehicles[s.vehicles[0]].capacity);
        v.income_month = s.month.income;
        v.income_last_month = s.last_month.income;
        v.cost_month = s.month.cost;
        v.cost_last_month = s.last_month.cost;
        v.income_total = s.income_total;
        v.age_years = static_cast<i32>(train_age_q16(w, s) >> 16);
        if (!s.vehicles.empty() && s.vehicles[0] < w.content->vehicles.size()) v.life_years = w.content->vehicles[s.vehicles[0]].life_years;
        v.value = ship_value_of(w, s);
        if (!s.route.empty()) { // a point before where it is, and a few beyond, for the corners
            const u32 first = s.seg > 0 ? s.seg - 1 : 0;
            const u32 last = min_of<u32>(static_cast<u32>(s.route.size()), s.seg + 5);
            v.points.assign(s.route.begin() + first, s.route.begin() + last);
            v.seg = s.seg - first;
        }
        v.seg_off = s.seg_off;
        v.last_move_q = s.last_move_q;
        v.heading = s.heading;
        v.turn_from = s.turn_from;
        v.turn_by = s.turn_by;
        v.turn_left = s.turn_left;
        v.turn_total = s.turn_total;
        v.z_mm = s.z_mm;
        v.z_prev_mm = s.z_prev_mm;
        snap.ships.push_back(std::move(v));
    }
}

} // namespace wb
