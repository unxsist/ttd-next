// Aircraft poses and airport drawing lists (docs/core/api.md 21). Floating point, presentation only.
#include <cmath>

#include "wb/present/air.h"

namespace wb::present {

namespace air_present_impl {

constexpr double kAirPi = 3.14159265358979323846;
constexpr double kAirTileM = 8.0;

double angle_rad(double binary) { return binary * 2.0 * kAirPi / 65536.0; }

// Layout coordinates in metres (rotation 0, from the footprint's south-west corner) to the map.
void to_map(const AirportLayout& l, const AirportView& v, double lx, double ly, double& x, double& y) {
    const double W = l.w * kAirTileM, H = l.h * kAirTileM;
    double mx = lx, my = ly;
    switch (v.rot & 3) {
    case 0: break;
    case 1: mx = H - ly; my = lx; break;
    case 2: mx = W - lx; my = H - ly; break;
    default: mx = ly; my = W - lx; break;
    }
    x = v.x0 * kAirTileM + mx;
    y = v.y0 * kAirTileM + my;
}

// The connections of a taxiway tile (layout coordinates): S 1, E 2, N 4, W 8.
int taxi_mask(const AirportLayout& l, int x, int y) {
    static const int dx[4] = {0, 1, 0, -1};
    static const int dy[4] = {-1, 0, 1, 0};
    int m = 0;
    for (int k = 0; k < 4; ++k) {
        const int nx = x + dx[k], ny = y + dy[k];
        if (nx < 0 || ny < 0 || nx >= l.w || ny >= l.h) continue;
        const u8 t = l.at(nx, ny);
        const u8 here = l.at(x, y);
        const bool joins = t == kAirTaxi || t == kAirHold || (here == kAirHold && t == kAirRunway);
        if (joins) m |= 1 << k;
    }
    return m;
}

int rot_mask(int m, int k) { // a quarter turn counter-clockwise k times: S -> E -> N -> W -> S
    for (int i = 0; i < (k & 3); ++i) m = ((m << 1) | (m >> 3)) & 15;
    return m;
}

} // namespace air_present_impl

void pose_aircraft(const AircraftView& v, double alpha, AircraftPose& out) {
    using namespace air_present_impl;
    const double a = alpha < 0 ? 0 : (alpha > 1 ? 1 : alpha);
    const auto lerp = [&](i64 p, i64 c) { return (static_cast<double>(p) + static_cast<double>(c - p) * a) / 256000.0; };
    const double x = lerp(v.prev_px, v.px);
    const double y = lerp(v.prev_py, v.py);
    const double z = lerp(v.prev_pz, v.pz);
    const i32 dh = static_cast<i16>(static_cast<u16>(v.heading - v.prev_heading));
    const double h = angle_rad(static_cast<double>(v.prev_heading) + dh * a);
    const double speed = v.speed_q * static_cast<double>(kTicksPerSecond) / 65536.0 / 1000.0; // m/s
    const double climb = v.climb_q * static_cast<double>(kTicksPerSecond) / 65536.0 / 1000.0;
    const bool ground = v.on_ground;
    double pitch = 0;
    double bank = 0;
    if (!ground && std::fabs(speed) > 1.0) {
        pitch = std::atan2(climb, std::fabs(speed)) + 2.5 * kAirPi / 180.0; // the wing's angle of attack shows as a slight nose-up
        const double omega = angle_rad(v.turn) * kTicksPerSecond;         // rad/s
        bank = std::atan(std::fabs(speed) * omega / 9.81);
        const double lim = 30.0 * kAirPi / 180.0;
        bank = bank > lim ? lim : (bank < -lim ? -lim : bank);
    }
    if (v.phase == static_cast<u8>(AirPhase::TakeoffRoll) && speed > 0) pitch = 0; // the roll; rotation shows as the climb begins
    const double sh = std::sin(h), ch = std::cos(h), sp = std::sin(pitch), cp = std::cos(pitch);
    const Vec3 fwd{cp * sh, cp * ch, sp};
    const Vec3 right{ch, -sh, 0.0};
    // Up without bank: cross(right, forward); then rolled about forward (right wing down for a right turn).
    const Vec3 up0{right.y * fwd.z - right.z * fwd.y, right.z * fwd.x - right.x * fwd.z, right.x * fwd.y - right.y * fwd.x};
    const Vec3 r2{fwd.y * up0.z - fwd.z * up0.y, fwd.z * up0.x - fwd.x * up0.z, fwd.x * up0.y - fwd.y * up0.x};
    const double cb = std::cos(bank), sb = std::sin(bank);
    out.body.pos = Vec3{x, y, z};
    out.body.forward = fwd;
    out.body.up = Vec3{up0.x * cb + r2.x * sb, up0.y * cb + r2.y * sb, up0.z * cb + r2.z * sb};
    out.speed_m_s = speed;
    out.rolled_m = static_cast<double>(v.rolled_mm) / 1000.0;
    out.gear = v.gear_down ? 1.0 : 0.0;
    out.on_ground = ground;
    out.pitch_deg = pitch * 180.0 / kAirPi;
    out.bank_deg = bank * 180.0 / kAirPi;
}

void airport_draw(const Content& content, const AirportView& v, AirportDraw& out) {
    using namespace air_present_impl;
    out = AirportDraw();
    if (v.layout >= content.airports.size()) return;
    const AirportLayout& l = content.airports[v.layout];
    const double z = v.level;
    const double base_yaw = (v.rot & 3) * 90.0;
    const char* surf = l.surface == kAirSurfaceGrass ? "grass" : (l.surface == kAirSurfacePaved ? "paved" : "jet");
    const auto put = [&](std::vector<AirportPiece>& list, const std::string& asset, AirPieceKind kind, double lx, double ly, double yaw) {
        AirportPiece p;
        p.asset = asset;
        p.kind = kind;
        double x, y;
        to_map(l, v, lx, ly, x, y);
        p.pos = Vec3{x, y, z};
        p.yaw_deg = std::fmod(yaw + 720.0, 360.0);
        list.push_back(std::move(p));
    };
    // The runway: one piece a row, the full width. Pieces are made for the south end of a runway
    // running along Y (the overrun towards -Y); the north end's are turned round.
    const double rcx = (l.rw_x0 + l.rw_w * 0.5) * kAirTileM;
    const int L = l.rw_len;
    for (int i = 0; i < L; ++i) {
        const int d = i < L - 1 - i ? i : L - 1 - i;
        const bool north = i > L - 1 - i;
        const char* role = d < 2 ? "end" : d < 4 ? "threshold" : d < 7 ? "tdz" : d < 9 ? "aim" : d < 12 ? "tdz" : ((d - 12) % 2 == 0 ? "mid" : "gap");
        put(out.pieces, std::string("airport_rwy_") + surf + "_" + role, AirPieceKind::Runway, rcx, (l.rw_y0 + i + 0.5) * kAirTileM, base_yaw + (north ? 180.0 : 0.0));
    }
    // Taxiways, apron, stands.
    for (int y = 0; y < l.h; ++y) {
        for (int x = 0; x < l.w; ++x) {
            const u8 t = l.at(x, y);
            const double cx = (x + 0.5) * kAirTileM, cy = (y + 0.5) * kAirTileM;
            if (t == kAirTaxi || t == kAirHold) {
                const int m = taxi_mask(l, x, y);
                // At yaw 0: a straight runs north-south, a corner joins S and E, a tee joins E, S and W.
                const char* asset = "airport_taxi_straight";
                int k = 0;
                const int n = (m & 1) + ((m >> 1) & 1) + ((m >> 2) & 1) + ((m >> 3) & 1);
                if (t == kAirHold) {
                    asset = "airport_taxi_hold";
                    k = (m & 10) != 0 ? 1 : 0; // across to the runway
                } else if (n == 4) {
                    asset = "airport_taxi_cross";
                } else if (n == 3) {
                    asset = "airport_taxi_tee";
                    for (k = 0; k < 4 && rot_mask(11, k) != m; ++k) {}
                } else if (n == 2 && m != 5 && m != 10) {
                    asset = "airport_taxi_corner";
                    for (k = 0; k < 4 && rot_mask(3, k) != m; ++k) {}
                } else {
                    k = (m & 10) != 0 && (m & 5) == 0 ? 1 : 0;
                }
                put(out.pieces, asset, t == kAirHold ? AirPieceKind::Hold : AirPieceKind::Taxiway, cx, cy, base_yaw + (k & 3) * 90.0);
            } else if (t == kAirApron) {
                put(out.pieces, "airport_apron", AirPieceKind::Apron, cx, cy, base_yaw);
            } else if (t == kAirStand) {
                // The stand's front (-Y) faces where a parked aircraft's nose points: layout east.
                put(out.pieces, "airport_apron_stand", AirPieceKind::Stand, cx, cy, base_yaw + 90.0);
            }
        }
    }
    for (const AirportObject& o : l.objects)
        put(out.objects, o.asset, AirPieceKind::Grass, (o.x + o.w * 0.5) * kAirTileM, (o.y + o.h * 0.5) * kAirTileM, base_yaw + o.rot * 90.0);
    if (v.lights) {
        const double hw = l.rw_w * kAirTileM * 0.5 + 0.5;
        for (double s = 4.0; s < L * kAirTileM; s += 60.0)
            for (const double side : {-hw, hw}) put(out.edge_lights, "airport_light_edge", AirPieceKind::Grass, rcx + side, l.rw_y0 * kAirTileM + s, base_yaw);
        for (int k = 1; k <= 5; ++k) {
            put(out.approach_lights, "airport_light_approach", AirPieceKind::Grass, rcx, l.rw_y0 * kAirTileM - 30.0 * k, base_yaw);
            put(out.approach_lights, "airport_light_approach", AirPieceKind::Grass, rcx, (l.rw_y0 + L) * kAirTileM + 30.0 * k, base_yaw + 180.0);
        }
    }
}

} // namespace wb::present
