// Road vehicles for the screen (wb/present/road_pose.h). Presentation only: floating point.
#include "wb/present/road_pose.h"

#include <cmath>

#include "wb/present/terrain.h"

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

} // namespace road_pose_impl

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

void road_move_point(const RoadStep& s, i32 map_w, double along, double lane, double& x, double& y, double& hx, double& hy) {
    using namespace road_pose_impl;
    const double ox = static_cast<double>(static_cast<i32>(s.tile % static_cast<u32>(map_w))) * kTile;
    const double oy = static_cast<double>(static_cast<i32>(s.tile / static_cast<u32>(map_w))) * kTile;
    const double len = s.len > 0 ? s.len : 1.0;
    const double f = along / len;
    // Heading in, and keep left: the lane is to the left of the heading.
    const double ix = kInX[s.entry], iy = kInY[s.entry];
    const double lx = -iy, ly = ix;
    const double sx = ox + kMidX[s.entry] + lx * lane;
    const double sy = oy + kMidY[s.entry] + ly * lane;
    if (s.move == kMoveStraight) {
        const double ex = -kInX[s.exit], ey = -kInY[s.exit]; // heading out
        const double tx = ox + kMidX[s.exit] + (-ey) * lane;
        const double ty = oy + kMidY[s.exit] + ex * lane;
        x = sx + (tx - sx) * f;
        y = sy + (ty - sy) * f;
        hx = ix;
        hy = iy;
        return;
    }
    if (s.move == kMoveLeft || s.move == kMoveRight) {
        // A quarter circle about the tile corner between the two edges.
        const double cx = ox + kMidX[s.entry] + kMidX[s.exit] - 4.0;
        const double cy = oy + kMidY[s.entry] + kMidY[s.exit] - 4.0;
        const double ax = sx - cx, ay = sy - cy;
        const double turn = s.move == kMoveLeft ? 1.0 : -1.0; // counter-clockwise for a left turn
        const double t = turn * f * kPi / 2;
        x = cx + ax * std::cos(t) - ay * std::sin(t);
        y = cy + ax * std::sin(t) + ay * std::cos(t);
        hx = ix * std::cos(t) - iy * std::sin(t);
        hy = ix * std::sin(t) + iy * std::cos(t);
        return;
    }
    if (s.move == kMoveDepotOut || s.move == kMoveDepotIn) {
        // From the middle of the depot to its door, or back: on the lane of the way it goes.
        const double cx = ox + 4.0, cy = oy + 4.0;
        const double dx = kMidX[s.entry] + ox - cx, dy = kMidY[s.entry] + oy - cy; // towards the door
        const double n = std::sqrt(dx * dx + dy * dy);
        const double ux = dx / n, uy = dy / n;
        if (s.move == kMoveDepotOut) {
            x = cx + ux * 4.0 * f + (-uy) * lane;
            y = cy + uy * 4.0 * f + ux * lane;
            hx = ux;
            hy = uy;
        } else {
            x = cx + ux * 4.0 * (1 - f) + uy * lane;
            y = cy + uy * 4.0 * (1 - f) - ux * lane;
            hx = -ux;
            hy = -uy;
        }
        return;
    }
    // Turning round (a dead end, a bay): in to the middle, round a half circle, out again.
    const double straight = 4000.0, round = len - 2 * straight;
    if (along < straight) {
        x = sx + ix * along / 1000.0;
        y = sy + iy * along / 1000.0;
        hx = ix;
        hy = iy;
    } else if (along < straight + round) {
        const double cx = ox + kMidX[s.entry] + ix * 4.0, cy = oy + kMidY[s.entry] + iy * 4.0;
        const double t = (along - straight) / round * kPi;
        const double ax = lx * lane, ay = ly * lane;                          // start: the left of the centre
        x = cx + ax * std::cos(t) + ix * lane * std::sin(t);
        y = cy + ay * std::cos(t) + iy * lane * std::sin(t);
        hx = ix * std::cos(t) - lx * std::sin(t);
        hy = iy * std::cos(t) - ly * std::sin(t);
    } else {
        const double back = along - straight - round;
        const double cx = ox + kMidX[s.entry] + ix * 4.0 - lx * lane, cy = oy + kMidY[s.entry] + iy * 4.0 - ly * lane;
        x = cx - ix * back / 1000.0;
        y = cy - iy * back / 1000.0;
        hx = -ix;
        hy = -iy;
    }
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
    const auto at = [&](double back_mm, double& x, double& y, double& z, double& hx, double& hy, u8* move) {
        u32 idx = 0;
        double off = 0;
        locate(v, alpha, back_mm, idx, off);
        road_move_point(v.path[idx], map.width(), off, lane, x, y, hx, hy);
        z = v.path[idx].deck_mm >= 0 ? v.path[idx].deck_mm / 1000.0 : ground_z(map, terrain, x, y); // on a bridge: its road
        if (move != nullptr) *move = v.path[idx].move;
    };
    const double front = vt != nullptr ? vt->guide_front_mm : 1000;
    const double rear = vt != nullptr && vt->guide_rear_mm > 0 ? vt->guide_rear_mm : len - 1000;
    double fx, fy, fz, rx, ry, rz, hx, hy, mx, my, mz;
    u8 fmove = 0;
    at(front, fx, fy, fz, hx, hy, &fmove);
    at(rear, rx, ry, rz, hx, hy, nullptr);
    at(len / 2, mx, my, mz, hx, hy, nullptr);
    Vec3 fwd{fx - rx, fy - ry, fz - rz};
    double n = std::sqrt(fwd.x * fwd.x + fwd.y * fwd.y + fwd.z * fwd.z);
    if (n < 1e-6) fwd = Vec3{hx, hy, 0};
    else fwd = Vec3{fwd.x / n, fwd.y / n, fwd.z / n};
    const Vec3 side = cross3(Vec3{0, 0, 1}, fwd);
    Vec3 up = cross3(fwd, side);
    const double un = std::sqrt(dot3(up, up));
    up = un > 1e-6 ? mul3(up, 1.0 / un) : Vec3{0, 0, 1};
    out.body.pos = Vec3{(fx + rx) / 2, (fy + ry) / 2, (fz + rz) / 2};
    out.body.forward = fwd;
    out.body.up = up;
    // Front wheels: the turn the front axle is in.
    const double wheelbase = (rear - front) / 1000.0;
    const double r = fmove == kMoveLeft ? 4.0 - lane : (fmove == kMoveRight ? -(4.0 + lane) : ((fmove == kMoveTurn || fmove == kMoveBay) ? lane : 0.0));
    out.steer_rad = r != 0.0 ? std::atan(wheelbase / r) : 0.0;
    // How much is still in a depot.
    u32 idx = 0;
    double off = 0;
    locate(v, alpha, 0, idx, off);
    double inside = 0;
    for (u32 k = 0; k <= idx && k < v.path.size(); ++k) {
        const RoadStep& s = v.path[k];
        if (s.move == kMoveDepotOut && k == idx) inside = len / 1000.0 - (off / 1000.0);
        if (s.move == kMoveDepotOut && k < idx) inside = len / 1000.0 - (s.len - 0.0) / 1000.0 - 0.0;
    }
    if (v.path[idx].move == kMoveDepotIn) inside = off / 1000.0;
    out.inside_m = inside < 0 ? 0 : (inside > len / 1000.0 ? len / 1000.0 : inside);
    out.visible = out.inside_m < len / 1000.0 - 0.01;
    // An articulated lorry's trailer: its kingpin on the tractor's path, its body trailing behind.
    if (vt != nullptr && !vt->trailer_asset.empty() && vt->trailer_length_mm > 0) {
        double kx, ky, kz, tx, ty, tz;
        at(vt->trailer_hitch_mm, kx, ky, kz, hx, hy, nullptr);
        at(vt->trailer_hitch_mm + vt->trailer_length_mm - 3000.0, tx, ty, tz, hx, hy, nullptr);
        Vec3 tf{kx - tx, ky - ty, kz - tz};
        double tn = std::sqrt(dot3(tf, tf));
        tf = tn > 1e-6 ? mul3(tf, 1.0 / tn) : fwd;
        const Vec3 ts = cross3(Vec3{0, 0, 1}, tf);
        Vec3 tu = cross3(tf, ts);
        const double tun = std::sqrt(dot3(tu, tu));
        tu = tun > 1e-6 ? mul3(tu, 1.0 / tun) : Vec3{0, 0, 1};
        out.has_trailer = true;
        out.trailer.pos = sub3(Vec3{kx, ky, kz}, mul3(tf, vt->trailer_length_mm / 2000.0 - 1.5));
        out.trailer.forward = tf;
        out.trailer.up = tu;
    }
    (void)mx;
    (void)my;
    (void)mz;
}

} // namespace wb::present
