// Vehicle poses. Presentation only: floating point is allowed here and
// nothing in this file is ever read by the simulation.
#include "wb/present/pose.h"

#include <cmath>

namespace wb::present {

namespace pose_impl {

// The train's path as a smooth curve, with the simulation's own step lengths
// for finding a position by distance.
struct PathCurve {
    RouteCurve rc;
    std::vector<double> start_mm; // cumulative PathStep::len, one entry per step plus the total
    double head_mm = 0;           // position of the head at the requested moment

    void build(const Map& map, const TrainView& v, double alpha) {
        rc.build(map, v.path.data(), v.path.size());
        start_mm.assign(v.path.size() + 1, 0.0);
        for (std::size_t i = 0; i < v.path.size(); ++i) start_mm[i + 1] = start_mm[i] + v.path[i].len;
        const double a = clamp_of(alpha, 0.0, 1.0);
        const std::size_t hi = min_of<std::size_t>(v.head_idx, v.path.empty() ? 0 : v.path.size() - 1);
        head_mm = start_mm[hi] + v.head_off + v.frac_q / 65536.0 - (1.0 - a) * (v.last_move_q / 65536.0);
    }

    // The point `behind_mm` behind the head.
    void at(const TrainView& v, double behind_mm, RailSample& out) const {
        const std::size_t n = v.path.size();
        if (n == 0) {
            out = RailSample();
            return;
        }
        const double e = head_mm - behind_mm;
        std::size_t i = min_of<std::size_t>(v.head_idx, n - 1);
        while (i > 0 && start_mm[i] > e) --i;
        while (i + 1 < n && start_mm[i + 1] < e) ++i;
        const double len = v.path[i].len > 0 ? v.path[i].len : 1.0;
        const double off = e - start_mm[i]; // may run past either end of the known path
        double s = 0.0;
        if (off <= 0.0) s = rc.logical_start(i) + off / 1000.0;
        else if (off >= len) s = rc.logical_start(i) + rc.base_len(i) + (off - len) / 1000.0;
        else s = rc.logical_start(i) + rc.logical_from_smooth(i, off / len * rc.smooth_len(i));
        rc.eval(s, out);
        out.pos.z += kRailTopM;
    }
};

// trains (night 5): the tightest a vehicle body is bent (metres of radius); a kink's fillet is at least 6.8 m.
constexpr double kMinBendRadiusM = 8.0;

Xform frame(Vec3 pos, Vec3 forward, double bank) {
    Xform x;
    x.pos = pos;
    x.forward = unit3(forward);
    Vec3 right = cross3(x.forward, Vec3{0, 0, 1});
    if (dot3(right, right) < 1e-12) right = Vec3{1, 0, 0};
    right = unit3(right);
    const Vec3 up = cross3(right, x.forward);
    // Positive bank leans to the left: up tips towards the left side.
    x.up = unit3(add3(mul3(up, std::cos(bank)), mul3(right, -std::sin(bank))));
    return x;
}

} // namespace pose_impl

double bend_heading(const VehiclePose& vp, double half_len_m, double ahead_m) {
    constexpr int kHalf = VehiclePose::kBendSamples / 2;
    if (half_len_m <= 0.0) return 0.0;
    const double f = ahead_m / (half_len_m / kHalf) + kHalf;
    const int i = clamp_of(static_cast<int>(std::floor(f)), 0, VehiclePose::kBendSamples - 2);
    const double t = f - i;
    return vp.bend[i] + (vp.bend[i + 1] - vp.bend[i]) * t;
}

Xform bent_frame(const VehiclePose& vp, double half_len_m, double ahead_m) {
    const Vec3 f = vp.mid.forward;
    Vec3 left = cross3(vp.mid.up, f);
    left = dot3(left, left) < 1e-12 ? Vec3{0, 1, 0} : unit3(left);
    constexpr int kSteps = 8;
    const double h = ahead_m / kSteps;
    double px = 0.0;
    double py = 0.0;
    for (int k = 0; k < kSteps; ++k) {
        const double th = bend_heading(vp, half_len_m, (k + 0.5) * h);
        px += std::cos(th) * h;
        py += std::sin(th) * h;
    }
    const double th = bend_heading(vp, half_len_m, ahead_m);
    Xform x;
    x.pos = add3(vp.mid.pos, add3(mul3(f, px), mul3(left, py)));
    x.forward = unit3(add3(mul3(f, std::cos(th)), mul3(left, std::sin(th))));
    x.up = vp.mid.up;
    return x;
}

void pose_point(const Map& map, const TrainView& view, double alpha, double behind_m, RailSample& out) {
    pose_impl::PathCurve pc;
    pc.build(map, view, alpha);
    pc.at(view, behind_m * 1000.0, out);
}

void pose_train(const Map& map, const Content& content, const TrainView& view, double alpha, TrainPose& out) {
    using namespace pose_impl;
    out.id = view.id;
    out.vehicles.clear();
    const double a = clamp_of(alpha, 0.0, 1.0);
    out.rolled_m = (static_cast<double>(view.odometer_mm) + view.frac_q / 65536.0 - (1.0 - a) * (view.last_move_q / 65536.0)) / 1000.0;
    out.speed_m_s = view.speed_q / 65536.0 * kTicksPerSecond / 1000.0;
    if (view.path.empty()) return;
    PathCurve pc;
    pc.build(map, view, alpha);
    double front_mm = 0.0; // distance from the head of the train to the front of this vehicle
    RailSample p1;
    RailSample p2;
    RailSample p;
    for (std::size_t vi = 0; vi < view.vehicles.size(); ++vi) {
        const u16 type_index = view.vehicles[vi];
        if (type_index >= content.vehicles.size()) continue;
        const VehicleType& vt = content.vehicles[type_index];
        VehiclePose vp;
        vp.type = type_index;
        vp.reversed = vi < view.vehicle_flags.size() && (view.vehicle_flags[vi] & 1) != 0;
        vp.load = vi < view.load.size() ? view.load[vi] : 0;
        vp.visible = view.emerged_mm < 0 || front_mm + vt.length_mm <= view.emerged_mm;
        // A vehicle that faces backwards has its own front towards the rear of the train:
        // measure its guides, bogies and axles from that end.
        const double turn = vp.reversed ? -1.0 : 1.0;
        const auto along = [&](double from_front_mm) { return vp.reversed ? front_mm + vt.length_mm - from_front_mm : front_mm + from_front_mm; };
        pc.at(view, along(vt.guide_front_mm), p1);
        pc.at(view, along(vt.guide_rear_mm), p2);
        const Vec3 axis = unit3(sub3(p1.pos, p2.pos));
        const double mid_behind_front_guide = (vt.length_mm * 0.5 - vt.guide_front_mm) / 1000.0;
        vp.body = frame(sub3(p1.pos, mul3(axis, mid_behind_front_guide)), axis, turn * 0.5 * (p1.bank + p2.bank));
        // The track under it, for a body bent along it: its point and direction at mid length, and its heading at
        // nine points from front to rear against mid's (VehiclePose::bend).
        {
            RailSample m;
            pc.at(view, along(vt.length_mm * 0.5), m);
            const Vec3 fwd = mul3(m.tangent, turn);
            vp.mid = frame(m.pos, fwd, turn * m.bank);
            const double h0 = std::atan2(fwd.y, fwd.x);
            for (int k = 0; k < VehiclePose::kBendSamples; ++k) {
                if (k == VehiclePose::kBendSamples / 2) continue;
                const double ahead_mm = (k - VehiclePose::kBendSamples / 2) * (vt.length_mm * 0.5) / (VehiclePose::kBendSamples / 2);
                pc.at(view, along(vt.length_mm * 0.5 - ahead_mm), p);
                const Vec3 f = mul3(p.tangent, turn);
                double d = std::atan2(f.y, f.x) - h0;
                while (d > kPiD) d -= 2.0 * kPiD;
                while (d < -kPiD) d += 2.0 * kPiD;
                vp.bend[k] = d;
            }
            // No tighter than kMinBendRadiusM: on a corner sharper than any car can take (a 90 degree kink, the heading
            // jumping between two samples) a body bent all the way folds over itself; there it leaves the rails a little.
            constexpr int kHalf = VehiclePose::kBendSamples / 2;
            const double most = (vt.length_mm * 0.5 / 1000.0 / kHalf) / kMinBendRadiusM;
            for (int k = kHalf + 1; k < VehiclePose::kBendSamples; ++k) vp.bend[k] = vp.bend[k - 1] + clamp_of(vp.bend[k] - vp.bend[k - 1], -most, most);
            for (int k = kHalf - 1; k >= 0; --k) vp.bend[k] = vp.bend[k + 1] + clamp_of(vp.bend[k] - vp.bend[k + 1], -most, most);
        }
        for (const BogieDef& b : vt.bogies) {
            pc.at(view, along(b.pivot_mm), p);
            vp.bogies.push_back(frame(p.pos, mul3(p.tangent, turn), turn * p.bank));
        }
        for (const AxleDef& ax : vt.axles) { // on the track under it (a rigid wheelbase is short)
            pc.at(view, along(ax.pos_mm), p);
            vp.axles.push_back(frame(p.pos, mul3(p.tangent, turn), turn * p.bank));
        }
        out.vehicles.push_back(std::move(vp));
        front_mm += vt.length_mm;
    }
}

} // namespace wb::present
