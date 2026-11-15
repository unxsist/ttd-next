// Ambient traffic (wb/present/traffic.h). Presentation only.
#include "wb/present/traffic.h"

#include <algorithm>
#include <cmath>

namespace wb::present {

namespace traffic_impl {

// All traffic (carts and motors together) relative to 1990's, per mille, by calendar year.
i64 traffic_of_year(i32 year) {
    static const i32 ys[] = {1850, 1905, 1930, 1960, 1990, 2030, 2050};
    static const i64 vs[] = {150, 250, 450, 750, 1000, 950, 850};
    if (year <= ys[0]) return vs[0];
    for (int k = 0; k < 6; ++k)
        if (year < ys[k + 1]) return vs[k] + (vs[k + 1] - vs[k]) * (year - ys[k]) / (ys[k + 1] - ys[k]);
    return vs[6];
}

// Vehicles an hour at the centre of a town of 10,000 in 1990, by road class.
i64 base_of_class(u8 cls) {
    switch (cls) {
    case kRoadLane: return 20;
    case kRoadStreet: return 70;
    case kRoadMain: return 320;
    case kRoadArterial: return 900;
    case kRoadMotorway: return 2400; // both carriageways (docs/core/api.md 24.6)
    default: return 0;
    }
}

struct Place {
    i32 cx, cy;
    i64 radius;
    double size; // sqrt(population / 10,000), 0.15 to 4
};

std::vector<Place> places_of(const Snapshot& s) {
    std::vector<Place> out;
    for (const TownStatus& t : s.towns) {
        const i64 n = std::max<i64>(t.houses, t.population / 8);
        const i64 r = 4 + 3 * static_cast<i64>(std::sqrt(static_cast<double>(n))) / 2;
        out.push_back(Place{t.cx, t.cy, r, std::clamp(std::sqrt(t.population / 10000.0), 0.15, 4.0)});
    }
    return out;
}

i32 traffic_at(const Snapshot& s, const std::vector<Place>& places, i32 x, i32 y) {
    const Map& m = s.map->map;
    if (!m.has_tile(x, y)) return 0;
    const u16 road = m.tile(x, y).road;
    if (road == 0 || road_edges(road) == 0) return 0; // (a motorway's corridor carries none)
    const Place* home = nullptr;
    i64 best = 64;
    for (const Place& p : places) {
        const i64 d = std::max(std::abs(p.cx - x), std::abs(p.cy - y));
        if (d <= best) {
            best = d;
            home = &p;
        }
    }
    double where = 0.1 / 3.0; // out in the country
    double size = 0.3;
    if (home != nullptr) {
        size = home->size;
        const double f = static_cast<double>(best) / static_cast<double>(std::max<i64>(1, home->radius));
        where = f <= 1.0 ? 1.0 - f * (2.0 / 3.0) : std::max(0.1 / 3.0, (1.0 / 3.0) / (1.0 + 2.0 * (f - 1.0)));
    }
    if (road_class(road) == kRoadMotorway) { // through traffic: busy out in the country too, about a city's size
        where = std::max(where, 0.6);
        size = std::max(size, 1.0);
    }
    const double v = static_cast<double>(base_of_class(road_class(road))) * static_cast<double>(traffic_of_year(s.year)) / 1000.0 * size * where;
    return static_cast<i32>(std::lround(v));
}

} // namespace traffic_impl

i32 motor_share_permille(i32 year) {
    static const i32 ys[] = {1850, 1895, 1920, 1935, 1950};
    static const i32 vs[] = {0, 0, 300, 700, 1000};
    if (year <= ys[0]) return 0;
    for (int k = 0; k < 4; ++k)
        if (year < ys[k + 1]) return vs[k] + (vs[k + 1] - vs[k]) * (year - ys[k]) / (ys[k + 1] - ys[k]);
    return 1000;
}

i32 road_traffic_per_hour(const Snapshot& s, i32 x, i32 y) {
    if (s.map == nullptr) return 0;
    return traffic_impl::traffic_at(s, traffic_impl::places_of(s), x, y);
}

void road_traffic(const Snapshot& s, std::vector<u16>& per_tile) {
    per_tile.clear();
    if (s.map == nullptr) return;
    const Map& m = s.map->map;
    per_tile.assign(m.tile_count(), 0);
    const std::vector<traffic_impl::Place> places = traffic_impl::places_of(s);
    for (i32 y = 0; y < m.height(); ++y)
        for (i32 x = 0; x < m.width(); ++x)
            if (m.tile(x, y).road != 0) per_tile[m.tile_index(x, y)] = static_cast<u16>(std::min(65535, traffic_impl::traffic_at(s, places, x, y)));
}

} // namespace wb::present
