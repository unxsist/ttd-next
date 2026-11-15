// Aircraft: the flight, the runway, holding, stands (docs/mechanics/18-aircraft-and-airports.md 4.4).
//
// Integer state only. Positions are 1/256 mm (Q8), speeds Q16 mm per tick, headings binary
// angles. Ground movement follows a path of points exactly; in the air an aircraft steers
// towards a target point at its turn rate.
#include <algorithm>
#include <functional>

#include "air_internal.h"
#include "sim_internal.h"
#include "wb/hash.h"

namespace wb {

namespace air_impl {

constexpr i32 kTaxiMmS = 18000;     // taxi speed (65 km/h: brisk, so ground time stays a fraction of a flight)
constexpr i32 kTaxiTurnMmS = 6000;  // through a sharp turn
constexpr i32 kPushMmS = 4000;      // pushback
constexpr i32 kGroundBrakeMmS2 = 2500;
constexpr i32 kAirAccMmS2 = 1500;
constexpr i32 kGroundTurn = 270;    // binary angle a tick on the ground (45 degrees a second)
constexpr i32 kPivotAngle = 6000;   // a heading error beyond this stops it to turn on the spot (33 degrees)
constexpr i64 kHoldBaseMm = 120000; // the lowest holding level and the start of the approach
constexpr i64 kHoldStepMm = 60000;
constexpr i64 kLeadMm = 300000;     // level flight on the centre line before the glide
constexpr i64 kReleaseAglMm = 100000;
constexpr i64 kStraightOutMm = 150000;
constexpr u32 kStandMinTicks = 15 * kTicksPerSecond;
constexpr u32 kStandMaxTicks = 90 * kTicksPerSecond;
constexpr i64 kLookAheadMm = 500000; // pursuit along the approach
constexpr u32 kDepartTicks = 70 * kTicksPerSecond; // a departure is off the runway well before the next landing needs it
constexpr i64 kRunwayAtMm = 1200000;               // an arrival takes the runway this far before the threshold
constexpr u32 kLandingGapTicks = 45 * kTicksPerSecond; // sequenced arrivals at least this far apart

inline i64 q8(i64 mm) { return mm * 256; }
inline i64 mm_of(i64 v) { return v >> 8; }
inline i32 dq_from_mm_s2(i32 mm_s2) { return speed_q_from_mm_s(mm_s2) / kTicksPerSecond; } // speed_q change a tick

const AirportLayout* layout_of(const World& w, const AirportState& ap) {
    return ap.layout < w.content->airports.size() ? &w.content->airports[ap.layout] : nullptr;
}

} // namespace air_impl

using namespace air_impl;

// ---- Geometry ----------------------------------------------------------------------------

void airport_point_mm(const AirportLayout& l, const AirportState& ap, i64 lx_mm, i64 ly_mm, i64& x_mm, i64& y_mm) {
    const i64 W = static_cast<i64>(l.w) * kTileMm;
    const i64 H = static_cast<i64>(l.h) * kTileMm;
    i64 mx = lx_mm, my = ly_mm;
    switch (ap.rot & 3) {
    case 0: break;
    case 1: mx = H - ly_mm; my = lx_mm; break;
    case 2: mx = W - lx_mm; my = H - ly_mm; break;
    default: mx = ly_mm; my = W - lx_mm; break;
    }
    x_mm = static_cast<i64>(ap.x0) * kTileMm + mx;
    y_mm = static_cast<i64>(ap.y0) * kTileMm + my;
}

void airport_tile_centre_mm(const AirportLayout& l, const AirportState& ap, i32 lx, i32 ly, i64& x_mm, i64& y_mm) {
    airport_point_mm(l, ap, static_cast<i64>(lx) * kTileMm + kHalfTileMm, static_cast<i64>(ly) * kTileMm + kHalfTileMm, x_mm, y_mm);
}

Angle airport_north(const AirportState& ap) { return static_cast<Angle>((65536 - (ap.rot & 3) * 16384) & 0xFFFF); }

RunwayGeo runway_geo(const AirportLayout& l, const AirportState& ap, u8 end) {
    RunwayGeo g;
    const i64 cx = static_cast<i64>(l.rw_x0) * kTileMm + static_cast<i64>(l.rw_w) * kHalfTileMm;
    const i64 y0 = static_cast<i64>(l.rw_y0) * kTileMm;
    const i64 y1 = static_cast<i64>(l.rw_y0 + l.rw_len) * kTileMm;
    i64 sx, sy, nx, ny;
    airport_point_mm(l, ap, cx, y0, sx, sy);
    airport_point_mm(l, ap, cx, y1, nx, ny);
    g.len_mm = static_cast<i64>(l.rw_len) * kTileMm;
    g.level_mm = static_cast<i64>(ap.level) * kLevelMm;
    if (end == 0) {
        g.heading = airport_north(ap);
        g.tx = sx; g.ty = sy; g.ex = nx; g.ey = ny;
    } else {
        g.heading = static_cast<Angle>(airport_north(ap) + 32768);
        g.tx = nx; g.ty = ny; g.ex = sx; g.ey = sy;
    }
    return g;
}

// Along and across a runway direction from its threshold, mm (along + in the direction of travel,
// across + to the right).
void runway_frame(const RunwayGeo& g, i64 x_mm, i64 y_mm, i64& along, i64& across) {
    const i64 dx = x_mm - g.tx;
    const i64 dy = y_mm - g.ty;
    const i64 s = isin_q14(g.heading);
    const i64 c = icos_q14(g.heading);
    along = (dx * s + dy * c) / 16384;
    across = (dx * c - dy * s) / 16384;
}

void runway_point(const RunwayGeo& g, i64 along, i64 across, i64& x_mm, i64& y_mm) {
    const i64 s = isin_q14(g.heading);
    const i64 c = icos_q14(g.heading);
    x_mm = g.tx + (along * s + across * c) / 16384;
    y_mm = g.ty + (along * c - across * s) / 16384;
}

// The holding circle of an aircraft type at an airport's runway end: the circle is tangent to
// the extended centre line at the entry point P and flown counter-clockwise (left turns), so it
// passes P heading straight down the approach.
HoldGeo hold_geo(const RunwayGeo& g, const VehicleType& vt) {
    HoldGeo h;
    const i64 glide = kHoldBaseMm * 1000 / max_of<i64>(vt.air.sink_permille, 20);
    h.p_along = -(glide + kLeadMm);
    runway_point(g, h.p_along, 0, h.px, h.py);
    // Radius: speed / turn rate, with a quarter more room. turn_rate is a binary angle a tick.
    // Radius: speed over turn rate (a binary angle a tick), with a quarter more room:
    // v / (2 pi rate / 65536) * 1.25.
    const i64 v_tick = static_cast<i64>(vt.air.approach_mm_s) / kTicksPerSecond; // mm a tick
    h.r = v_tick * 65536 * 125 / (628 * max_of<i64>(vt.air.turn_rate, 1));
    runway_point(g, h.p_along, -h.r, h.cx, h.cy); // the centre lies to the left of the approach
    return h;
}

// ---- The taxi network of a layout -----------------------------------------------------------

namespace air_impl {

bool taxiable(u8 t) { return t == kAirTaxi || t == kAirHold || t == kAirApron; }

// The cheapest way over taxiway, hold and apron tiles (stands only as the start or the goal),
// 4-neighbours: a taxiway tile costs 10, an apron tile 14, a turn 30, so aircraft keep to the
// taxiways and do not zigzag across the apron. Returns layout tiles from `from` to `to`.
bool taxi_route(const AirportLayout& l, u32 from, u32 to, std::vector<u32>& out) {
    out.clear();
    const u32 n = static_cast<u32>(l.w) * static_cast<u32>(l.h);
    if (from >= n || to >= n) return false;
    static const i32 dx[4] = {0, 1, 0, -1};
    static const i32 dy[4] = {1, 0, -1, 0};
    std::vector<i32> cost(static_cast<std::size_t>(n) * 4, 0x7FFFFFFF);
    std::vector<u32> parent(static_cast<std::size_t>(n) * 4, 0xFFFFFFFFu);
    std::vector<u64> heap; // (cost << 32) | state, a min-heap
    const auto push = [&](i32 c, u32 st) {
        heap.push_back((static_cast<u64>(static_cast<u32>(c)) << 32) | st);
        std::push_heap(heap.begin(), heap.end(), std::greater<u64>());
    };
    for (u32 d = 0; d < 4; ++d) {
        cost[from * 4 + d] = 0;
        parent[from * 4 + d] = from * 4 + d;
        push(0, from * 4 + d);
    }
    u32 goal = 0xFFFFFFFFu;
    while (!heap.empty()) {
        std::pop_heap(heap.begin(), heap.end(), std::greater<u64>());
        const u64 top = heap.back();
        heap.pop_back();
        const i32 c = static_cast<i32>(top >> 32);
        const u32 st = static_cast<u32>(top & 0xFFFFFFFFu);
        if (c != cost[st]) continue;
        const u32 cur = st / 4;
        const u32 dir = st % 4;
        if (cur == to) {
            goal = st;
            break;
        }
        const i32 x = static_cast<i32>(cur % l.w);
        const i32 y = static_cast<i32>(cur / l.w);
        for (u32 k = 0; k < 4; ++k) {
            const i32 nx = x + dx[k];
            const i32 ny = y + dy[k];
            if (nx < 0 || ny < 0 || nx >= l.w || ny >= l.h) continue;
            const u32 ni = static_cast<u32>(ny * l.w + nx);
            const u8 t = l.at(nx, ny);
            if (!taxiable(t) && ni != to) continue;
            const i32 nc = c + (t == kAirApron || t == kAirStand ? 14 : 10) + (k != dir && cur != from ? 30 : 0);
            const u32 ns = ni * 4 + k;
            if (nc < cost[ns]) {
                cost[ns] = nc;
                parent[ns] = st;
                push(nc, ns);
            }
        }
    }
    if (goal == 0xFFFFFFFFu) return false;
    for (u32 st = goal;; st = parent[st]) {
        out.push_back(st / 4);
        if (parent[st] == st) break;
    }
    std::reverse(out.begin(), out.end());
    return true;
}

// Appends the tile centres of a route, keeping only the corners.
void append_route(const AirportLayout& l, const AirportState& ap, const std::vector<u32>& tiles, std::vector<i32>& path) {
    for (std::size_t i = 0; i < tiles.size(); ++i) {
        if (i > 0 && i + 1 < tiles.size()) {
            const i32 ax = static_cast<i32>(tiles[i - 1] % l.w), ay = static_cast<i32>(tiles[i - 1] / l.w);
            const i32 bx = static_cast<i32>(tiles[i] % l.w), by = static_cast<i32>(tiles[i] / l.w);
            const i32 cx = static_cast<i32>(tiles[i + 1] % l.w), cy = static_cast<i32>(tiles[i + 1] / l.w);
            if (bx - ax == cx - bx && by - ay == cy - by) continue; // straight on
        }
        i64 x, y;
        airport_tile_centre_mm(l, ap, static_cast<i32>(tiles[i] % l.w), static_cast<i32>(tiles[i] / l.w), x, y);
        path.push_back(static_cast<i32>(x));
        path.push_back(static_cast<i32>(y));
    }
}

void push_point(std::vector<i32>& path, i64 x, i64 y) {
    path.push_back(static_cast<i32>(x));
    path.push_back(static_cast<i32>(y));
}

} // namespace air_impl

// The hold point an aircraft takes off from for runway end `end`: the one furthest back.
u32 departure_hold(const AirportLayout& l, u8 end) {
    return end == 0 ? l.holds.front() : l.holds.back();
}

AirportState* airport_of_station(World& w, u32 station) {
    for (u32 i = 0; i < w.airports.slot_count(); ++i)
        if (w.airports.alive_at(i) && w.airports.at(i).station == station) return &w.airports.at(i);
    return nullptr;
}
const AirportState* airport_of_station(const World& w, u32 station) {
    for (u32 i = 0; i < w.airports.slot_count(); ++i)
        if (w.airports.alive_at(i) && w.airports.at(i).station == station) return &w.airports.at(i);
    return nullptr;
}

bool aircraft_fits(const World& w, const VehicleType& vt, const AirportState& ap) {
    const AirportLayout* l = layout_of(w, ap);
    if (l == nullptr || !vt.is_aircraft()) return false;
    if (l->surface == kAirSurfaceGrass && vt.air.runway_surface != 0) return false;
    return l->rw_len >= vt.air.runway_tiles;
}

// ---- Wind ------------------------------------------------------------------------------------

Angle wind_heading(const World& w, u32 month) {
    // The way aircraft head to have it on the nose: from a keyed hash, a season's prevailing
    // wind and a month's veer.
    const u64 base = Hasher64::mix(w.seed ^ 0x57494E44ull ^ (static_cast<u64>(month / 3) * 0x9E3779B97F4A7C15ull));
    const u64 veer = Hasher64::mix(w.seed ^ 0x47555354ull ^ (static_cast<u64>(month) * 0xC2B2AE3D27D4EB4Full));
    const i32 gust = static_cast<i32>(veer & 0x1FFFu) - 0x1000; // +-22 degrees month to month
    return static_cast<Angle>((base & 0xFFFFu) + static_cast<u32>(gust));
}

u8 wind_end_for(const World& w, const AirportState& ap) {
    const Angle wind = wind_heading(w, w.economy_month());
    const Angle n = airport_north(ap);
    return abs_of(angle_diff(wind, n)) <= 16384 ? 0 : 1;
}

// ---- Movement -----------------------------------------------------------------------------

namespace air_impl {

void set_speed_towards(Aircraft& a, i32 target_mm_s, i32 acc_mm_s2) {
    const i32 target = speed_q_from_mm_s(target_mm_s);
    const i32 dq = max_of(dq_from_mm_s2(acc_mm_s2), 1);
    if (a.speed_q < target) a.speed_q = min_of(target, a.speed_q + dq);
    else if (a.speed_q > target) a.speed_q = max_of(target, a.speed_q - dq);
}

void turn_towards(Aircraft& a, Angle want, i32 rate) {
    const i32 d = clamp_of(angle_diff(want, a.heading), -rate, rate);
    a.heading = static_cast<Angle>(a.heading + d);
    a.turn = d;
}

void fly(Aircraft& a) {
    const i64 s = isin_q14(a.heading);
    const i64 c = icos_q14(a.heading);
    a.px += (static_cast<i64>(a.speed_q) * s) >> 22; // Q16 mm * Q14 -> Q8 mm
    a.py += (static_cast<i64>(a.speed_q) * c) >> 22;
    a.pz += static_cast<i64>(a.climb_q) >> 8;
}

// Vertical speed towards a target altitude, at most `max_q` (Q16 mm a tick) either way.
void climb_towards(Aircraft& a, i64 target_q8, i32 up_max_q, i32 down_max_q) {
    const i64 diff = target_q8 - a.pz; // Q8 mm
    const i64 want = diff << 8;        // as Q16 a tick, closing it in one tick
    a.climb_q = static_cast<i32>(clamp_of<i64>(want, -down_max_q, up_max_q));
}

i32 grad_q(const Aircraft& a, i32 permille) { return static_cast<i32>(static_cast<i64>(abs_of(a.speed_q)) * permille / 1000); }

// Remaining path length from the aircraft to the end, mm.
i64 path_left_mm(const Aircraft& a) {
    i64 left = 0;
    i64 x = mm_of(a.px), y = mm_of(a.py);
    for (u32 k = a.path_at; 2 * k + 1 < a.path.size(); ++k) {
        const i64 nx = a.path[2 * k], ny = a.path[2 * k + 1];
        left += isqrt64((nx - x) * (nx - x) + (ny - y) * (ny - y));
        x = nx;
        y = ny;
    }
    return left;
}

// One tick along the ground path at the current speed. Returns true at the end of the path.
bool follow_path(Aircraft& a) {
    const u32 n = static_cast<u32>(a.path.size() / 2);
    if (a.path_at >= n) return true;
    // Face the way it moves; turn on the spot when the next leg turns hard.
    const i64 tx = q8(a.path[2 * a.path_at]), ty = q8(a.path[2 * a.path_at + 1]);
    if (tx != a.px || ty != a.py) {
        Angle want = iatan2(tx - a.px, ty - a.py);
        if (a.reverse) want = static_cast<Angle>(want + 32768);
        const i32 err = abs_of(angle_diff(want, a.heading));
        turn_towards(a, want, kGroundTurn);
        if (err > kPivotAngle) return false; // pivoting: no way on
    }
    i64 step = abs_of(static_cast<i64>(a.speed_q)) >> 8; // Q8 mm this tick
    a.rolled_mm += step >> 8;
    while (step > 0 && a.path_at < n) {
        const i64 px = q8(a.path[2 * a.path_at]), py = q8(a.path[2 * a.path_at + 1]);
        const i64 dx = px - a.px, dy = py - a.py;
        const i64 d = isqrt64(dx * dx + dy * dy);
        if (d <= step) {
            a.px = px;
            a.py = py;
            step -= d;
            ++a.path_at;
            if (a.path_at < n) {
                // A hard turn at this point: stop here and pivot first.
                const i64 qx = q8(a.path[2 * a.path_at]), qy = q8(a.path[2 * a.path_at + 1]);
                Angle want = iatan2(qx - a.px, qy - a.py);
                if (a.reverse) want = static_cast<Angle>(want + 32768);
                if (abs_of(angle_diff(want, a.heading)) > kPivotAngle) break;
            }
        } else {
            a.px += dx * step / d;
            a.py += dy * step / d;
            step = 0;
        }
    }
    return a.path_at >= n;
}

// Taxi speed with braking for the end of the path and for the next hard turn.
i32 taxi_target_mm_s(const Aircraft& a, i32 cruise_mm_s) {
    const i64 left = path_left_mm(a);
    const i64 v_end = isqrt64(2 * kGroundBrakeMmS2 * left);
    i64 v = min_of<i64>(cruise_mm_s, max_of<i64>(v_end, 300));
    // Slow for the next corner.
    const u32 n = static_cast<u32>(a.path.size() / 2);
    if (a.path_at + 1 < n) {
        const i64 ax = mm_of(a.px), ay = mm_of(a.py);
        const i64 bx = a.path[2 * a.path_at], by = a.path[2 * a.path_at + 1];
        const i64 cx = a.path[2 * a.path_at + 2], cy = a.path[2 * a.path_at + 3];
        const i32 bend = abs_of(angle_diff(iatan2(cx - bx, cy - by), iatan2(bx - ax, by - ay)));
        if (bend > 4000) {
            const i64 d = isqrt64((bx - ax) * (bx - ax) + (by - ay) * (by - ay));
            v = min_of<i64>(v, isqrt64(static_cast<i64>(kTaxiTurnMmS) * kTaxiTurnMmS + 2 * kGroundBrakeMmS2 * d));
        }
    }
    return static_cast<i32>(v);
}

void release_runway(World& w, Aircraft& a, u32 station) {
    AirportState* ap = airport_of_station(w, station);
    if (a.has_runway && ap != nullptr) ap->runway = kNoId;
    a.has_runway = false;
    if (a.cleared && ap != nullptr && ap->arrival != kNoId) {
        const Aircraft* seq = w.aircraft.get(ap->arrival);
        if (seq == &a) ap->arrival = kNoId; // an arrival leaves the sequence with the runway
    }
}

i32 free_stand(const AirportState& ap) {
    for (std::size_t s = 0; s < ap.stands.size(); ++s)
        if (ap.stands[s] == kNoId) return static_cast<i32>(s);
    return -1;
}

void stand_pose(const AirportLayout& l, const AirportState& ap, i32 stand, i64& x, i64& y, Angle& heading) {
    const u32 ti = l.stands[static_cast<std::size_t>(stand)];
    airport_tile_centre_mm(l, ap, static_cast<i32>(ti % l.w), static_cast<i32>(ti / l.w), x, y);
    heading = static_cast<Angle>(airport_north(ap) + 16384); // nose to the terminal (layout east)
}

} // namespace air_impl

// The type of an aircraft, or null.
const VehicleType* aircraft_type(const World& w, const Aircraft& a) {
    return a.type < w.content->vehicles.size() ? &w.content->vehicles[a.type] : nullptr;
}

// Where an air line's stop leads: the station and its airport, when it has one.
static const AirportState* stop_airport(const World& w, const Line& line, u16 stop, u32* station) {
    if (stop >= line.stops.size()) return nullptr;
    *station = line.stops[stop].station;
    return airport_of_station(w, *station);
}

// ---- Phases ---------------------------------------------------------------------------------

namespace air_impl {

// Sets out from the stand: pushback, then taxi to the hold point for the runway end the wind gives.
bool begin_departure(World& w, Aircraft& a, u32 self_id) {
    (void)self_id;
    const Line* line = w.lines.get(a.line);
    if (line == nullptr || line->stops.size() < 2) return false;
    const u16 next = static_cast<u16>((a.next_stop + 1) % line->stops.size());
    u32 dest = kNoId;
    const AirportState* to = stop_airport(w, *line, next, &dest);
    const VehicleType* vt = aircraft_type(w, a);
    AirportState* here = airport_of_station(w, a.airport);
    if (to == nullptr || vt == nullptr || here == nullptr || dest == a.airport || !aircraft_fits(w, *vt, *to)) return false;
    const AirportLayout* l = layout_of(w, *here);
    if (l == nullptr || a.stand < 0) return false;
    a.runway_end = here->wind_end;
    std::vector<u32> tiles;
    // The hold point it takes off from: the one with the shortest taxi among those that leave enough
    // runway ahead for its roll with a margin (an intersection departure), else the far end's.
    {
        const RunwayGeo rg = runway_geo(*l, *here, a.runway_end);
        const i64 need = static_cast<i64>(vt->air.runway_tiles) * kTileMm * 80 / 100;
        const u32 from = l->stands[static_cast<std::size_t>(a.stand)];
        std::size_t best_len = ~std::size_t{0};
        std::vector<u32> route;
        for (const u32 h : l->holds) {
            i64 hx, hy, along, across;
            airport_tile_centre_mm(*l, *here, static_cast<i32>(h % l->w), static_cast<i32>(h / l->w), hx, hy);
            runway_frame(rg, hx, hy, along, across);
            if (rg.len_mm - along < need && h != departure_hold(*l, a.runway_end)) continue;
            if (!taxi_route(*l, from, h, route)) continue;
            if (route.size() < best_len) {
                best_len = route.size();
                tiles = route;
            }
        }
    }
    if (tiles.empty() && !taxi_route(*l, l->stands[static_cast<std::size_t>(a.stand)], departure_hold(*l, a.runway_end), tiles)) return false;
    a.path.clear();
    a.path_at = 0;
    // Pushback: tail first along the first straight, then forward.
    std::vector<i32> pts;
    append_route(*l, *here, tiles, pts);
    a.path = pts;
    a.path_at = 1;
    a.reverse = true;
    a.dest = dest;
    a.next_stop = next;
    here->stands[static_cast<std::size_t>(a.stand)] = kNoId;
    a.stand = -1;
    a.phase = AirPhase::TaxiOut;
    a.ever_left = true;
    world_event(w, EventType::AircraftPushback, self_id, a.airport, 0, 0, 0, kModeAir);
    return true;
}

// A stand is free: from the hangar door (or a runway exit) along the taxiways to it.
bool route_to_stand(const World& w, Aircraft& a, const AirportState& ap, u32 from_tile, i32 stand) {
    const AirportLayout* l = layout_of(w, ap);
    if (l == nullptr) return false;
    std::vector<u32> tiles;
    if (!taxi_route(*l, from_tile, l->stands[static_cast<std::size_t>(stand)], tiles)) return false;
    append_route(*l, ap, tiles, a.path);
    return true;
}

void arrive_at_stand(World& w, Aircraft& a, u32 id) {
    const AirportState* ap = airport_of_station(w, a.airport);
    const AirportLayout* l = ap != nullptr ? layout_of(w, *ap) : nullptr;
    if (l != nullptr && a.stand >= 0) {
        i64 x, y;
        Angle h;
        stand_pose(*l, *ap, a.stand, x, y, h);
        a.px = q8(x);
        a.py = q8(y);
        a.heading = h;
    }
    a.speed_q = 0;
    a.phase = AirPhase::AtStand;
    a.reverse = false;
    a.path.clear();
    a.path_at = 0;
    a.stood = 0;
    a.wait = kTicksPerSecond;
    a.last_station = a.airport;
    world_event(w, EventType::AircraftAtStand, id, a.airport, static_cast<u32>(a.stand), 0, 0, kModeAir);
    aircraft_called_at(w, a, id);
}

} // namespace air_impl

void aircraft_step(World& w, u32 slot) {
    Aircraft& a = w.aircraft.at(slot);
    const u32 id = w.aircraft.id_at(slot);
    const VehicleType* vt = aircraft_type(w, a);
    a.prev_px = a.px;
    a.prev_py = a.py;
    a.prev_pz = a.pz;
    a.prev_heading = a.heading;
    a.turn = 0;
    a.climb_q = 0;
    if (vt == nullptr) return;
    const AirSpec& sp = vt->air;
    const i32 cruise_mm_s = vt->max_speed_mm_s;
    switch (a.phase) {
    case AirPhase::InHangar: {
        a.speed_q = 0;
        if (a.to_hangar) break;
        AirportState* ap = airport_of_station(w, a.airport);
        const Line* line = w.lines.get(a.line);
        if (ap == nullptr || line == nullptr || line->stops.size() < 2) break;
        const i32 s = free_stand(*ap);
        const AirportLayout* l = layout_of(w, *ap);
        if (s < 0 || l == nullptr) break;
        a.path.clear();
        a.path_at = 0;
        if (!route_to_stand(w, a, *ap, static_cast<u32>(l->hangar_y * l->w + l->hangar_x), s)) break;
        ap->stands[static_cast<std::size_t>(s)] = id;
        a.stand = static_cast<i16>(s);
        a.phase = AirPhase::TaxiIn;
        a.ever_left = true;
        break;
    }
    case AirPhase::AtStand: {
        a.speed_q = 0;
        ++a.stood;
        if (a.wait > 0) --a.wait;
        if (a.wait == 0) {
            aircraft_exchange(w, a, id);
            a.wait = kTicksPerSecond;
            const bool done = (!a.loaded_last_step && a.stood >= kStandMinTicks) || a.stood >= kStandMaxTicks;
            if (done && !a.to_hangar) begin_departure(w, a, id);
        }
        break;
    }
    case AirPhase::TaxiOut:
    case AirPhase::TaxiIn: {
        const i32 v = a.reverse ? kPushMmS : taxi_target_mm_s(a, kTaxiMmS);
        set_speed_towards(a, a.reverse ? -v : v, kGroundBrakeMmS2);
        const bool end = follow_path(a);
        if (a.reverse && a.path_at >= 2) { // the pushback leg is done
            a.reverse = false;
            a.speed_q = 0;
        }
        if (a.has_runway && a.path_at > a.release_at) release_runway(w, a, a.airport);
        if (end) {
            a.speed_q = 0;
            if (a.phase == AirPhase::TaxiOut) {
                a.phase = AirPhase::HoldShort;
                a.asked_tick = w.tick;
            } else {
                arrive_at_stand(w, a, id);
            }
        }
        break;
    }
    case AirPhase::HoldShort:
        a.speed_q = 0; // the runway arbiter moves it on (air_grant_runways)
        break;
    case AirPhase::TakeoffRoll: {
        const AirportState* ap = airport_of_station(w, a.airport);
        if (ap == nullptr) break;
        if (a.path_at < 1) { // lining up
            set_speed_towards(a, taxi_target_mm_s(a, kTaxiTurnMmS), kGroundBrakeMmS2);
            follow_path(a);
            break;
        }
        const i64 vrot = static_cast<i64>(sp.approach_mm_s) * 125 / 100;
        const i64 need = static_cast<i64>(sp.runway_tiles) * kTileMm;
        const i32 acc = static_cast<i32>(clamp_of<i64>(vrot * vrot / max_of<i64>(1, 2 * need * 70 / 100), 500, 8000));
        set_speed_towards(a, static_cast<i32>(vrot + 1000), acc);
        follow_path(a);
        if (mm_s_from_speed_q(a.speed_q) >= vrot) {
            a.phase = AirPhase::Climb;
            a.airport = kNoId;
            world_event(w, EventType::AircraftTookOff, id, a.last_station, a.runway_end, 0, 0, kModeAir);
            a.path.clear();
            a.path_at = 0;
        }
        break;
    }
    case AirPhase::Climb:
    case AirPhase::Cruise:
    case AirPhase::Descent:
    case AirPhase::Holding: {
        AirportState* to = airport_of_station(w, a.dest);
        const AirportState* from = airport_of_station(w, a.last_station);
        const AirportLayout* tl = to != nullptr ? layout_of(w, *to) : nullptr;
        if (to == nullptr || tl == nullptr) { // the destination is gone: circle where it is
            turn_towards(a, static_cast<Angle>(a.heading - 18), sp.turn_rate);
            fly(a);
            break;
        }
        const u8 end = a.phase == AirPhase::Holding ? a.runway_end : to->wind_end;
        const RunwayGeo rg = runway_geo(*tl, *to, end);
        const HoldGeo hg = hold_geo(rg, *vt);
        const i64 x = mm_of(a.px), y = mm_of(a.py);
        const i64 dcx = x - hg.cx, dcy = y - hg.cy;
        const i64 dist_c = isqrt64(dcx * dcx + dcy * dcy);
        const i64 level_to = rg.level_mm;
        const i64 level_from = from != nullptr ? static_cast<i64>(from->level) * kLevelMm : level_to;
        const i64 cruise_z = max_of(level_from, level_to) + static_cast<i64>(sp.cruise_level_m) * kLevelMm;
        const i64 hold_z = level_to + kHoldBaseMm + (a.cleared ? 0 : static_cast<i64>(a.hold_slot) * kHoldStepMm);
        // Steering: straight out after take-off, then for the circle: its centre from afar, a point
        // a twelfth of a turn ahead on it from close by.
        Angle want = a.heading;
        const i64 agl = mm_of(a.pz) - level_from;
        if (a.phase == AirPhase::Climb && agl < kStraightOutMm) {
            want = a.heading;
        } else if (dist_c > 3 * hg.r) {
            // From afar: on the approach side, for a point on the extended centre line a kilometre
            // before the entry point (a straight-in approach, when it is cleared); from anywhere else,
            // for the start of the gate on the circle (a third of a turn before the entry point).
            i64 along, across;
            runway_frame(rg, x, y, along, across);
            if (along < hg.p_along - 1000000) {
                i64 qx, qy;
                runway_point(rg, hg.p_along - 1000000, 0, qx, qy);
                want = iatan2(qx - x, qy - y);
            } else {
                const Angle tg = static_cast<Angle>(rg.heading + 16384 + 21845);
                want = iatan2(hg.cx + hg.r * isin_q14(tg) / 16384 - x, hg.cy + hg.r * icos_q14(tg) / 16384 - y);
            }
        } else {
            const Angle th = iatan2(dcx, dcy);
            const Angle tt = static_cast<Angle>(th - 3641); // 20 degrees ahead
            const i64 tx = hg.cx + hg.r * isin_q14(tt) / 16384;
            const i64 ty = hg.cy + hg.r * icos_q14(tt) / 16384;
            want = iatan2(tx - x, ty - y);
        }
        turn_towards(a, want, sp.turn_rate);
        // Height and speed.
        const i64 to_go = max_of<i64>(0, dist_c - hg.r);
        const i64 above = mm_of(a.pz) - hold_z;
        const i64 descent_run = above > 0 ? above * 1000 / max_of(sp.sink_permille, 10) : 0;
        if ((a.phase == AirPhase::Climb || a.phase == AirPhase::Cruise) && agl >= kStraightOutMm && to_go <= descent_run + hg.r) {
            a.phase = AirPhase::Descent;
            a.asked_tick = w.tick;
        }
        if (a.phase == AirPhase::Climb) {
            climb_towards(a, q8(cruise_z), grad_q(a, sp.climb_permille), 0);
            set_speed_towards(a, cruise_mm_s, kAirAccMmS2);
            if (mm_of(a.pz) >= cruise_z - 1000) a.phase = AirPhase::Cruise;
            if (a.has_runway && agl >= kReleaseAglMm) release_runway(w, a, a.last_station);
            if (a.gear_down && agl >= kStraightOutMm) a.gear_down = false;
        } else if (a.phase == AirPhase::Cruise) {
            climb_towards(a, q8(cruise_z), grad_q(a, sp.climb_permille), grad_q(a, sp.sink_permille));
            set_speed_towards(a, cruise_mm_s, kAirAccMmS2);
        } else {
            climb_towards(a, q8(hold_z), grad_q(a, sp.climb_permille), grad_q(a, sp.sink_permille) * 3 / 2);
            const bool close_in = to_go < 4000000;
            set_speed_towards(a, close_in || a.phase == AirPhase::Holding ? sp.approach_mm_s : cruise_mm_s, kAirAccMmS2);
            if (a.phase == AirPhase::Descent && dist_c <= hg.r * 3 / 2) {
                // Join the circle: take the next free level of the stack.
                a.phase = AirPhase::Holding;
                a.runway_end = end;
                a.asked_tick = w.tick;
                u32 used = 0;
                for (u32 i = 0; i < w.aircraft.slot_count(); ++i) {
                    if (!w.aircraft.alive_at(i) || i == slot) continue;
                    const Aircraft& o = w.aircraft.at(i);
                    if (o.phase == AirPhase::Holding && o.dest == a.dest && o.hold_slot < 32) used |= 1u << o.hold_slot;
                }
                a.hold_slot = 0;
                while (a.hold_slot < 31 && (used & (1u << a.hold_slot)) != 0) ++a.hold_slot;
                world_event(w, EventType::AircraftHolding, id, a.dest, 0, 0, 0, kModeAir);
            }
        }
        fly(a);
        // Turn onto the approach near the entry point (after this tick's move): low enough, heading
        // within 45 degrees of the runway, close to the centre line, not past the entry point by
        // more than a fifth of the circle. The approach's pursuit lines it up.
        if (a.phase == AirPhase::Holding && a.cleared && mm_of(a.pz) <= level_to + kHoldBaseMm + 20000 && abs_of(angle_diff(a.heading, rg.heading)) < 16384) {
            i64 along, across;
            runway_frame(rg, mm_of(a.px), mm_of(a.py), along, across);
            // Anywhere on the near side of the circle, heading roughly down the approach: the
            // approach's pursuit turns it onto the centre line from there.
            if (abs_of(across) < hg.r * 2 && along < hg.p_along + hg.r / 2 && along > hg.p_along - hg.r * 2) {
                a.phase = AirPhase::Approach; // it takes the runway near the threshold (kRunwayAtMm)
                a.gear_down = true;
            }
        }
        break;
    }
    case AirPhase::Approach: {
        AirportState* to = airport_of_station(w, a.dest);
        const AirportLayout* tl = to != nullptr ? layout_of(w, *to) : nullptr;
        if (to == nullptr || tl == nullptr) {
            a.phase = AirPhase::Holding;
            break;
        }
        const RunwayGeo rg = runway_geo(*tl, *to, a.runway_end);
        i64 along, across;
        runway_frame(rg, mm_of(a.px), mm_of(a.py), along, across);
        // Near the threshold it takes the runway; if something still holds it, it goes round.
        if (!a.has_runway && along >= -kRunwayAtMm) {
            if (to->runway == kNoId) {
                to->runway = id;
                a.has_runway = true;
            } else {
                release_runway(w, a, a.dest);
                if (a.stand >= 0 && static_cast<std::size_t>(a.stand) < to->stands.size()) to->stands[static_cast<std::size_t>(a.stand)] = kNoId;
                a.stand = -1;
                a.cleared = false;
                a.phase = AirPhase::Holding;
                a.asked_tick = w.tick;
                a.gear_down = false;
                world_event(w, EventType::AircraftHolding, id, a.dest, 1, 0, 0, kModeAir);
                break;
            }
        }
        i64 tx, ty;
        runway_point(rg, along + kLookAheadMm, 0, tx, ty);
        turn_towards(a, iatan2(tx - mm_of(a.px), ty - mm_of(a.py)), sp.turn_rate);
        const i64 aim = rg.len_mm / 6;
        const i64 glide_h = min_of<i64>(kHoldBaseMm, max_of<i64>(0, (aim - along) * sp.sink_permille / 1000));
        i64 target = rg.level_mm + glide_h;
        const i64 height = mm_of(a.pz) - rg.level_mm;
        i32 down = grad_q(a, sp.sink_permille) * 3 / 2;
        if (height < 8000) { // the flare: the sink eases to half the glide's in the last 8 m
            down = max_of(static_cast<i32>(static_cast<i64>(down) * max_of<i64>(height, 0) / 8000), grad_q(a, sp.sink_permille) / 2);
            target = rg.level_mm - 1000;
        }
        climb_towards(a, q8(target), grad_q(a, sp.sink_permille), down);
        set_speed_towards(a, height < 15000 ? sp.approach_mm_s * 9 / 10 : sp.approach_mm_s, kAirAccMmS2);
        fly(a);
        // Too high or off the centre line over the threshold: go around and hold.
        if (along >= 0 && along < aim && (height > 40000 || abs_of(across) > 40000)) {
            release_runway(w, a, a.dest);
            if (AirportState* ap = airport_of_station(w, a.dest))
                if (a.stand >= 0 && static_cast<std::size_t>(a.stand) < ap->stands.size()) ap->stands[static_cast<std::size_t>(a.stand)] = kNoId;
            a.stand = -1;
            a.cleared = false;
            a.phase = AirPhase::Holding;
            a.asked_tick = w.tick;
            a.gear_down = false;
            world_event(w, EventType::AircraftHolding, id, a.dest, 1, 0, 0, kModeAir);
            break;
        }
        if (mm_of(a.pz) <= rg.level_mm || along > aim + 400000) {
            // Touch down: roll out along the centre line to the first exit it can make.
            a.pz = q8(rg.level_mm);
            a.climb_q = 0;
            a.phase = AirPhase::Landing;
            a.airport = a.dest;
            runway_frame(rg, mm_of(a.px), mm_of(a.py), along, across);
            const i64 v = mm_s_from_speed_q(a.speed_q);
            const i64 need = static_cast<i64>(sp.runway_tiles) * kTileMm;
            const i64 dec = clamp_of<i64>((v * v - static_cast<i64>(kTaxiMmS) * kTaxiMmS) / max_of<i64>(1, 2 * need * 55 / 100), 500, 6000);
            const i64 stop_at = along + (v * v - static_cast<i64>(kTaxiMmS) * kTaxiMmS) / (2 * dec);
            // Exits: the hold points, by their distance along the runway in this direction.
            u32 best = kNoId;
            i64 best_s = 0;
            u32 last = kNoId;
            i64 last_s = -(static_cast<i64>(1) << 60);
            for (const u32 h : tl->holds) {
                i64 hx, hy, hs, hc;
                airport_tile_centre_mm(*tl, *to, static_cast<i32>(h % tl->w), static_cast<i32>(h / tl->w), hx, hy);
                runway_frame(rg, hx, hy, hs, hc);
                if (hs >= stop_at && (best == kNoId || hs < best_s)) {
                    best = h;
                    best_s = hs;
                }
                if (hs > last_s) {
                    last = h;
                    last_s = hs;
                }
            }
            if (best == kNoId) {
                best = last;
                best_s = last_s;
            }
            a.path.clear();
            a.path_at = 0;
            i64 rx, ry;
            runway_point(rg, along, 0, rx, ry);
            push_point(a.path, rx, ry);
            runway_point(rg, best_s, 0, rx, ry);
            push_point(a.path, rx, ry);
            a.release_at = 2; // once past the exit tile's centre it is off the runway
            const i32 s = a.stand;
            std::vector<u32> tiles;
            if (s >= 0 && taxi_route(*tl, best, tl->stands[static_cast<std::size_t>(s)], tiles)) append_route(*tl, *to, tiles, a.path);
            a.path_at = 1;
            a.wait = static_cast<u32>(dec); // the roll-out's braking, mm/s2
            world_event(w, EventType::AircraftLanded, id, a.dest, a.runway_end, 0, 0, kModeAir);
            aircraft_landing_fee(w, a, id);
        }
        break;
    }
    case AirPhase::Landing: {
        const i32 dec = static_cast<i32>(max_of<u32>(a.wait, 500));
        // On the runway: brake to taxi speed, then taxi to the exit and on.
        if (a.path_at <= 1) set_speed_towards(a, max_of(kTaxiMmS, taxi_target_mm_s(a, kTaxiMmS)), dec);
        else set_speed_towards(a, taxi_target_mm_s(a, kTaxiMmS), kGroundBrakeMmS2);
        const bool end = follow_path(a);
        if (a.path_at >= 2 && a.has_runway && a.path_at > a.release_at) {
            release_runway(w, a, a.airport);
            a.phase = AirPhase::TaxiIn;
            a.cleared = false;
            a.wait = 0;
        }
        if (end) {
            release_runway(w, a, a.airport);
            a.cleared = false;
            a.wait = 0;
            arrive_at_stand(w, a, id);
        }
        break;
    }
    default: break;
    }
}

// About how long until a sequenced arrival is over the threshold: round the rest of its circle to
// the entry point, then down the approach, at its approach speed.
u32 arrival_ticks(const World& w, const Aircraft& a) {
    const AirportState* to = airport_of_station(w, a.dest);
    const VehicleType* vt = aircraft_type(w, a);
    if (to == nullptr || vt == nullptr || to->layout >= w.content->airports.size()) return 0;
    const RunwayGeo rg = runway_geo(w.content->airports[to->layout], *to, a.runway_end);
    const HoldGeo hg = hold_geo(rg, *vt);
    i64 along, across;
    runway_frame(rg, a.px >> 8, a.py >> 8, along, across);
    i64 dist = 0;
    if (a.phase == AirPhase::Holding) {
        const Angle th = iatan2((a.px >> 8) - hg.cx, (a.py >> 8) - hg.cy);
        const i64 d = static_cast<u16>(static_cast<u16>(th - static_cast<Angle>(rg.heading + 16384))); // to go, counter-clockwise
        dist = d * hg.r * 628 / 100 / 65536 + (-hg.p_along);
    } else {
        dist = max_of<i64>(0, -along);
    }
    const i64 v = max_of<i64>(1, abs_of(static_cast<i64>(mm_s_from_speed_q(a.speed_q))));
    return static_cast<u32>(min_of<i64>(dist * kTicksPerSecond / v, 1000000));
}

// An aircraft holding is cleared only in the last three quarters of its circle before the entry point,
// so that it holds the runway for as short a time as it can.
bool in_gate(const World& w, const Aircraft& a) {
    const AirportState* to = airport_of_station(w, a.dest);
    const VehicleType* vt = aircraft_type(w, a);
    if (to == nullptr || vt == nullptr || to->layout >= w.content->airports.size()) return false;
    const RunwayGeo rg = runway_geo(w.content->airports[to->layout], *to, a.runway_end);
    const HoldGeo hg = hold_geo(rg, *vt);
    const Angle th = iatan2((a.px >> 8) - hg.cx, (a.py >> 8) - hg.cy);
    const i32 d = angle_diff(th, static_cast<Angle>(rg.heading + 16384));
    return d > 0 && d <= 49152;
}

// May an aircraft on its descent go straight onto the approach? It must be on the approach side
// before the entry point, within a narrow cone of the centre line, heading roughly down it, and low
// enough to make the glide.
bool straight_in(const World& w, const Aircraft& a) {
    const AirportState* to = airport_of_station(w, a.dest);
    const VehicleType* vt = aircraft_type(w, a);
    if (to == nullptr || vt == nullptr || to->layout >= w.content->airports.size()) return false;
    const RunwayGeo rg = runway_geo(w.content->airports[to->layout], *to, to->wind_end);
    const HoldGeo hg = hold_geo(rg, *vt);
    i64 along, across;
    runway_frame(rg, a.px >> 8, a.py >> 8, along, across);
    if (along > hg.p_along) return false;
    if (abs_of(across) > -along) return false;                       // within 45 degrees of the centre line
    if (abs_of(angle_diff(a.heading, rg.heading)) > 16384) return false; // heading within 90 degrees of it
    const i64 height = (a.pz >> 8) - rg.level_mm;
    return height <= kHoldBaseMm + (hg.p_along - along) * vt->air.sink_permille / 1000;
}

// The runway goes to whoever asked first: an aircraft holding over the airport (when a stand is
// free for it) or one waiting at the hold point. Arrivals win a tie.
void air_grant_runways(World& w) {
    struct Best {
        u64 key = ~0ull;
        u32 slot = kNoId;
    };
    const u32 na = w.airports.slot_count();
    std::vector<Best> arr(na), dep(na);
    std::vector<u32> soonest(na, 0xFFFFFFFFu), latest(na, 0); // the sequenced arrivals' times to the threshold
    const auto airport_slot = [&](u32 station) {
        for (u32 k = 0; k < na; ++k)
            if (w.airports.alive_at(k) && w.airports.at(k).station == station) return k;
        return kNoId;
    };
    for (u32 i = 0; i < w.aircraft.slot_count(); ++i) {
        if (!w.aircraft.alive_at(i)) continue;
        const Aircraft& a = w.aircraft.at(i);
        if (!a.cleared || (a.phase != AirPhase::Holding && a.phase != AirPhase::Approach)) continue;
        const u32 k = airport_slot(a.dest);
        if (k == kNoId) continue;
        const u32 t = arrival_ticks(w, a);
        soonest[k] = min_of(soonest[k], t);
        latest[k] = max_of(latest[k], t);
    }
    for (u32 i = 0; i < w.aircraft.slot_count(); ++i) {
        if (!w.aircraft.alive_at(i)) continue;
        const Aircraft& a = w.aircraft.at(i);
        const u64 key = (static_cast<u64>(a.asked_tick) << 32) | i;
        if (a.phase == AirPhase::HoldShort) {
            const u32 k = airport_slot(a.airport);
            if (k != kNoId && key < dep[k].key) dep[k] = Best{key, i};
        } else if (!a.cleared && (a.phase == AirPhase::Holding || (a.phase == AirPhase::Descent && straight_in(w, a)))) {
            const u32 k = airport_slot(a.dest);
            if (k == kNoId) continue;
            const AirportState& ap = w.airports.at(k);
            if (free_stand(ap) < 0) continue;
            // Sequenced behind the arrivals already cleared, a landing's length apart.
            if (latest[k] > 0 && arrival_ticks(w, a) < latest[k] + kLandingGapTicks) continue;
            if (key < arr[k].key) arr[k] = Best{key, i};
        }
    }
    for (u32 k = 0; k < na; ++k) {
        AirportState& ap = w.airports.at(k);
        if (arr[k].slot != kNoId) {
            Aircraft& a = w.aircraft.at(arr[k].slot);
            const u32 id = w.aircraft.id_at(arr[k].slot);
            const i32 s = free_stand(ap);
            ap.stands[static_cast<std::size_t>(s)] = id;
            ap.arrival = id;
            a.stand = static_cast<i16>(s);
            a.cleared = true;
            if (a.phase == AirPhase::Descent) { // straight in (it takes the runway near the threshold)
                a.runway_end = ap.wind_end;
                a.phase = AirPhase::Approach;
                a.gear_down = true;
            }
            soonest[k] = min_of(soonest[k], arrival_ticks(w, a));
        }
        // A departure, when the runway is free and it will be off it before the next landing.
        if (dep[k].slot != kNoId && ap.runway == kNoId && soonest[k] >= kDepartTicks) {
            Aircraft& a = w.aircraft.at(dep[k].slot);
            ap.runway = w.aircraft.id_at(dep[k].slot);
            a.has_runway = true;
            // Line up: from the hold point onto the centre line, then the roll to the far end.
            const AirportLayout* l = layout_of(w, ap);
            const RunwayGeo rg = runway_geo(*l, ap, a.runway_end);
            i64 along, across, x, y;
            runway_frame(rg, mm_of(a.px), mm_of(a.py), along, across);
            a.path.clear();
            a.path_at = 0;
            runway_point(rg, max_of<i64>(along, kHalfTileMm), 0, x, y);
            push_point(a.path, x, y);
            runway_point(rg, rg.len_mm + 2000000, 0, x, y); // on past the end: it is airborne by then
            push_point(a.path, x, y);
            a.phase = AirPhase::TakeoffRoll;
            a.last_station = a.airport;
        }
    }
}

void air_step(World& w) {
    if (w.aircraft.live_count() == 0) return;
    // The wind turns at the start of an economy month; each airport uses the runway end into it.
    if (w.tick % static_cast<u32>(balance::kMonthTicks) == 0)
        for (u32 k = 0; k < w.airports.slot_count(); ++k)
            if (w.airports.alive_at(k)) w.airports.at(k).wind_end = wind_end_for(w, w.airports.at(k));
    air_grant_runways(w);
    for (u32 i = 0; i < w.aircraft.slot_count(); ++i)
        if (w.aircraft.alive_at(i)) aircraft_step(w, i);
}

} // namespace wb
