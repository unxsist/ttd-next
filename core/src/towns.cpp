// Towns through the decades (docs/core/api.md 17.5; the era bible, docs/art/eras.md 6):
// a town follows the county's trend and grows past it with service; it builds the current
// era's buildings, as tall as its stations allow; it replaces old buildings in stages the
// player can watch; it opens the roads of its plan as it reaches them, lays new streets where
// it has none, and paves its roads era by era from the centre out. No zoning, no councils.
//
// Everything here runs on calendar time (the pace), not on economy months: a 1905 start played
// to 2050 gives the same towns on every pace, only sooner.
#include <algorithm>
#ifdef WB_TOWNS_VERIFY
#include <cstdio>
#include <cstdlib>
#endif
#include <map>
#include <vector>

#include "sim_internal.h"
#include "wb/balance.h"
#include "wb/road.h"

// A probe for tools/perf/tick/tickprof.cpp (built with -DWB_TOWNS_PROBE): when a town's picture or its
// growth list is made afresh, and why. Nothing in other builds.
#ifdef WB_TOWNS_PROBE
namespace wb::towns_impl {
void (*g_towns_probe)(int what, int reason) = nullptr; // what: 0/1 a picture begun/done, 2/3 a growth list, 4/5 no room (new roads)
}
#define WB_TOWNS_PROBE_AT(what, reason)                                  \
    do {                                                                \
        if (towns_impl::g_towns_probe != nullptr) towns_impl::g_towns_probe(what, reason); \
    } while (0)
#else
#define WB_TOWNS_PROBE_AT(what, reason) \
    do {                                \
    } while (0)
#endif

namespace wb {

namespace towns_impl {

using namespace balance;

// ---- The trend -------------------------------------------------------------------
// A market town of the county without the player (Madderbridge): 1,200 in 1905, 3,000 in 1935,
// 8,000 in 1965, 18,000 in 1995, 45,000 in 2050. Every town follows it from its own size.
i64 trend_curve(i64 year_q16) {
    static const i64 ys[6] = {1850, 1905, 1935, 1965, 1995, 2050};
    static const i64 ps[6] = {500, 1200, 3000, 8000, 18000, 45000};
    if (year_q16 <= (ys[0] << 16)) return ps[0];
    for (int k = 0; k < 5; ++k)
        if (year_q16 < (ys[k + 1] << 16)) return ps[k] + (ps[k + 1] - ps[k]) * (year_q16 - (ys[k] << 16)) / ((ys[k + 1] - ys[k]) << 16);
    return ps[5] + ps[5] * (year_q16 - (ys[5] << 16)) / (100 << 16); // then a per cent a year
}

i64 now_q16(const World& w) { return (static_cast<i64>(w.cal.year) << 16) + static_cast<i64>(w.cal.year_q16()); }

u32 trend_population(const World& w, const Town& t) {
    if (t.trend_base == 0) return 0;
    return static_cast<u32>(min_of<i64>(static_cast<i64>(t.trend_base) * trend_curve(now_q16(w)) / max_of<i64>(1, trend_curve(t.trend_q16)), 4000000));
}

u32 ticks_per_day(const World& w) { return max_of<u32>(1, w.cal.den / kDaysPerYear); }
i32 cal_month_index(const World& w) { return w.cal.year * 12 + static_cast<i32>(static_cast<u64>(w.cal.num) * 12 / max_of<u32>(1, w.cal.den)); }

bool town_road_at(const Tile& t) { return t.road != 0 || t.ground == static_cast<u8>(Ground::RoadCobble) || t.ground == static_cast<u8>(Ground::LaneDirt); }

// Land a town may build on: nothing on it, not water, no track, no road.
bool town_free_tile(const Tile& t) {
    return (t.flags & (kTileBlocked | kTileRoadReserve)) == 0 && t.track == 0 && t.formation == kFormNone && t.bridge == kAxisNone && t.station == 0 && t.depot == 0 &&
           t.ground != static_cast<u8>(Ground::Water) && !town_road_at(t) && t.owner == 0xFF;
}
// ... and not under a big curve's line either (night 5): the arc and its trains cross tiles that hold no
// piece of its staircase (Map::curve_cover_tiles).
bool town_free_tile(const Map& m, i32 x, i32 y) { return town_free_tile(m.tile(x, y)) && !m.under_curve(m.tile_index(x, y)); }

u8 type_class(const ObjectType& ot) { return ot.height_class != 0 ? ot.height_class : static_cast<u8>(1); }

// The tiles a building covers.
bool building_rect(const Map& m, const ObjectType& ot, const MapObject& o, i32& x0, i32& y0, i32& x1, i32& y1) {
    const i32 fw = (o.rot & 1) != 0 ? ot.fp_h : ot.fp_w;
    const i32 fh = (o.rot & 1) != 0 ? ot.fp_w : ot.fp_h;
    if (fw <= 0 || fh <= 0) return false;
    x0 = (o.x_mm - fw * kHalfTileMm) / kTileMm;
    y0 = (o.y_mm - fh * kHalfTileMm) / kTileMm;
    x1 = x0 + fw - 1;
    y1 = y0 + fh - 1;
    return m.has_tile(x0, y0) && m.has_tile(x1, y1);
}

// ---- The roads, era by era ----------------------------------------------------------
// What a road should be by now (the era bible 6.1, rule 5): lanes in town setted by 1880, main
// roads tarred from 1920 and every town road by 1950, markings on main roads and arterials from
// 1950. Country roads follow ten years behind. Renewal only raises a surface, never lowers it.
u8 era_surface(const World& w, u8 cls, bool town) {
    if (cls >= kRoadMotorway) return road_era_surface(cls, w.cal.year); // a motorway's generation (docs/core/api.md 24.6)
    const Content& c = *w.content;
    const i32 cob = c.available_from("road_cobbles");
    const i32 tar = c.available_from("road_tarmac");
    const i32 mark = c.available_from("road_markings");
    const i32 setts = (cob != 0 ? cob : 1850) + 30;
    const i32 tarmac = tar != 0 ? tar : 1920;
    const i32 marked = mark != 0 ? mark : 1950;
    const i32 lag = town ? 0 : 10;
    const i32 y = w.cal.year - lag;
    u8 s = cls >= kRoadMain ? kSurfaceGravel : kSurfaceEarth;
    if (town && y >= setts) s = kSurfaceSetts;
    if (!town && y >= setts && cls >= kRoadStreet) s = kSurfaceGravel;
    if (y >= tarmac && cls >= kRoadMain) s = kSurfaceTarmac;
    if (y >= marked && (town || cls >= kRoadStreet)) s = max_of<u8>(s, kSurfaceTarmac);
    if (y >= marked && cls >= kRoadMain) s = kSurfaceMarked;
    if (cls >= kRoadArterial) s = kSurfaceMarked;
    return s;
}

// ---- The town's land, for one step ----------------------------------------------------
enum : u8 {
    kSpotPlanned = 0x40, // a flag on a plot kind: the plan's block says so (no station quarter over it)
    kSpotStreet = 0xFD,  // kept open beyond the end of a street: it may go on (no building)
    kSpotNoBuild = 0xFE, // nothing at all: a park, the ring road's line
    kSpotSite = 0xFF,    // a building site
};

struct StopPoint {
    i32 x, y;
    bool good;          // passengers rated above 60 %
    bool active;        // passengers collected at all
    bool guide = false; // a guideway's station: the maglev draws its own station quarter round it
};

// A guideway station's quarter (docs/core/api.md 17.5): the station quarter within this many tiles
// of it, the tallest class within kGuideSkylineTiles (transit-oriented growth round the maglev).
constexpr i32 kGuideQuarterTiles = 12;
constexpr i32 kGuideSkylineTiles = 16;
// No tall building (class 4 and up) within this many tiles (about 400 m) of another of its own
// model, where another model of its class fits; and never within kTallNearTiles (200 m) (town_step).
constexpr i32 kTallApartTiles = 50;
constexpr i32 kTallNearTiles = 25;
// The year the newest layer takes over: from then an outdated building is renewed at 25 years
// (the 1990s and 2000s give way to the 2035-2050 models), before then at 50.
constexpr i32 kNewestLayerYear = 2035;
constexpr i32 renew_age(i32 year) { return year >= kNewestLayerYear ? 25 : 50; }

struct HouseInfo {
    u32 object = kNoId;
    i32 x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    u16 people = 0;
    u8 cls = 1;
    bool alive = true;      // false once it is demolished (its slot in Land::info stays)
    bool keep = false;      // a survivor, the conservation core, or already a site
    bool outdated = false;  // its type is no longer built
    i32 age = 0;
};

struct Anchor {
    i32 key; // smaller first
    i32 x, y;
    int e;   // the edge its road is on
};

struct Land {
    i32 x0 = 0, y0 = 0, x1 = 0, y1 = 0, w = 0;
    i32 r = 0;                 // the town's radius
    std::vector<u32> house;    // per tile: index into info + 1, or 0
    std::vector<u8> spot;      // per tile: PlotKind (| kSpotPlanned), or kSpotStreet / kSpotNoBuild / kSpotSite
    std::vector<u8> base_spot; // the same without the building sites
    std::vector<HouseInfo> info; // the town's buildings (in no particular order; nothing depends on it)
    std::vector<StopPoint> stops;
    bool has_roads = false;
    mutable std::vector<Anchor> grow; // the plots on open land by a road (cached with the land)
    mutable bool grow_ready = false;
    mutable std::vector<Anchor> renewal[3]; // densify, renew, decline: cached while what decides them holds
    mutable u64 renewal_sig[3] = {~0ull, ~0ull, ~0ull};
    bool in(i32 x, i32 y) const { return x >= x0 && x <= x1 && y >= y0 && y <= y1; }
    std::size_t at(i32 x, i32 y) const { return static_cast<std::size_t>((y - y0) * w + (x - x0)); }
};

// How far out it builds: as for a town of cottages its size (taller buildings make it denser, not smaller).
// A town out of room for months reaches further out (Town::spread).
i32 town_radius_of(const Town& t) {
    return 4 + 3 * static_cast<i32>(isqrt64(max_of<i64>(static_cast<i64>(t.houses.size()), t.population / 8))) / 2 + t.spread;
}

// Out of room: its growth steps lately found no plot. It builds a class taller (the era bible 6.2's
// "anywhere in a town above 10,000", reached early when the land runs out).
bool under_pressure(const Town& t) { return t.pressure >= 4; }

// The tallest class a tile may build (the era bible 6.2): towers round a well-served station.
u8 max_class_at(const Town& t, const Land& l, i32 x, i32 y) {
    i32 good = 1 << 20;
    i32 any = 1 << 20;
    for (const StopPoint& s : l.stops) {
        const i32 d = max_of(abs_of(s.x - x), abs_of(s.y - y));
        if (s.good) good = min_of(good, d);
        if (s.active) any = min_of(any, d);
    }
    i32 guide = 1 << 20;
    for (const StopPoint& s : l.stops)
        if (s.guide && s.active) guide = min_of(guide, max_of(abs_of(s.x - x), abs_of(s.y - y)));
    // Round a guideway station the maglev draws its own skyline, at the edge of town too.
    if (guide <= kGuideSkylineTiles && t.population >= 5000) return t.population > 10000 ? 6 : 5;
    u8 c = 2;
    if (good <= 10) c = t.population > 30000 ? 6 : 5; // (a city's high-rise by its station)
    else if (good <= 12) c = 5;
    else if (any <= 25) c = 4;
    else if (t.population > 10000) c = 3;
    if (under_pressure(t)) c = max_of<u8>(c, t.population > 10000 ? 4 : 3);
    // A small town does not build towers, however good its station.
    if (t.population < 2000) c = min_of<u8>(c, 3);
    else if (t.population < 5000) c = min_of<u8>(c, 4);
    // The edge of town is houses with gardens.
    const i32 d = max_of(abs_of(x - t.cx), abs_of(y - t.cy));
    if (d > l.r * 3 / 4 && l.r > 6 && !under_pressure(t)) c = min_of<u8>(c, 2);
    return c;
}

// One of the town's buildings into its picture: where it stands and whether it could be replaced.
void land_add_house(const World& w, const Town& t, Land& l, const House& h) {
    const Map& m = w.map;
    HouseInfo hi;
    hi.object = h.object;
    hi.people = h.population;
    hi.keep = true;
    const MapObject* o = m.objects.get(h.object);
    if (o != nullptr) {
        const ObjectType& ot = w.content->objects[o->type];
        if (!building_rect(m, ot, *o, hi.x0, hi.y0, hi.x1, hi.y1)) {
            hi.x0 = hi.x1 = m.tile_x(h.tile);
            hi.y0 = hi.y1 = m.tile_y(h.tile);
        }
        hi.cls = type_class(ot);
        hi.keep = ot.keep || (ot.flags & kObjBlocks) == 0 || max_of(abs_of(m.tile_x(h.tile) - t.cx), abs_of(m.tile_y(h.tile) - t.cy)) <= 3;
        // About one building in six is liked and kept, whatever its age: every era leaves streets behind.
        hi.keep = hi.keep || hash3(static_cast<u32>(w.seed), h.object, 0x11CEu) % 6 == 0;
        hi.outdated = !ot.built_in(w.cal.year);
        hi.age = h.built != 0 ? w.cal.year - h.built : 0;
    }
    l.info.push_back(hi);
    if (o == nullptr || l.w == 0) return;
    for (i32 y = max_of(hi.y0, l.y0); y <= min_of(hi.y1, l.y1); ++y)
        for (i32 x = max_of(hi.x0, l.x0); x <= min_of(hi.x1, l.x1); ++x) l.house[l.at(x, y)] = static_cast<u32>(l.info.size());
}

Land town_land(const World& w, const Town& t, u32 town_id) {
    const Map& m = w.map;
    Land l;
    l.r = town_radius_of(t);
    // As far out as the roads of its plan it has opened.
    for (const PlanRoad& p : t.plan_roads)
        if (p.opened) l.r = max_of<i32>(l.r, max_of(abs_of(p.x - t.cx), abs_of(p.y - t.cy)) + 1);
    const i32 reach = l.r + 8;
    l.x0 = max_of(1, t.cx - reach);
    l.y0 = max_of(1, t.cy - reach);
    l.x1 = min_of(m.width() - 2, t.cx + reach);
    l.y1 = min_of(m.height() - 2, t.cy + reach);
    if (l.x1 < l.x0 || l.y1 < l.y0) {
        l.x1 = l.x0 - 1;
        l.y1 = l.y0 - 1;
        return l;
    }
    l.w = l.x1 - l.x0 + 1;
    const std::size_t n = static_cast<std::size_t>(l.w) * static_cast<std::size_t>(l.y1 - l.y0 + 1);
    l.house.assign(n, 0);
    l.spot.assign(n, kPlotHousing);
    // What kind of place each tile is: the plan's blocks, else by the centre (and by the stations:
    // spot_of, as their ratings change).
    const i32 centre = max_of(2, l.r / 4);
    for (i32 y = max_of(l.y0, t.cy - centre); y <= min_of(l.y1, t.cy + centre); ++y)
        for (i32 x = max_of(l.x0, t.cx - centre); x <= min_of(l.x1, t.cx + centre); ++x) l.spot[l.at(x, y)] = kPlotCentre;
    for (const PlanArea& b : t.plan_blocks)
        for (i32 y = max_of<i32>(b.y0, l.y0); y <= min_of<i32>(b.y1, l.y1); ++y)
            for (i32 x = max_of<i32>(b.x0, l.x0); x <= min_of<i32>(b.x1, l.x1); ++x)
                l.spot[l.at(x, y)] = b.kind == kPlotPark ? static_cast<u8>(kSpotNoBuild) : static_cast<u8>(b.kind | static_cast<u8>(kSpotPlanned)); // an industry block: for industry plots only
    for (const PlanArea& b : t.plan_reserves) {
        if (b.kind == kReserveGrowth) continue;
        for (i32 y = max_of<i32>(b.y0, l.y0); y <= min_of<i32>(b.y1, l.y1); ++y)
            for (i32 x = max_of<i32>(b.x0, l.x0); x <= min_of<i32>(b.x1, l.x1); ++x)
                l.spot[l.at(x, y)] = b.kind == kReserveRingRoad ? static_cast<u8>(kSpotNoBuild) : static_cast<u8>(static_cast<u8>(kPlotStationQuarter) | static_cast<u8>(kSpotPlanned));
    }
    // Its buildings: where they stand and whether they could be replaced.
    l.info.reserve(t.houses.size());
    for (const House& h : t.houses) land_add_house(w, t, l, h);
    // The two tiles beyond the end of each street stay open, so that it can go on.
    for (i32 y = l.y0; y <= l.y1; ++y)
        for (i32 x = l.x0; x <= l.x1; ++x) {
            const u16 road = m.tile(x, y).road;
            const u8 e = road_edges(road);
            if (road == 0 || (e != 1 && e != 2 && e != 4 && e != 8)) continue;
            const int on = opposite_edge(static_cast<Edge>(e == 1 ? 0 : (e == 2 ? 1 : (e == 4 ? 2 : 3))));
            for (int k = 1; k <= 2; ++k) {
                const i32 nx = x + k * kEdgeDx[on];
                const i32 ny = y + k * kEdgeDy[on];
                if (l.in(nx, ny) && l.spot[l.at(nx, ny)] < kSpotStreet) l.spot[l.at(nx, ny)] = kSpotStreet;
            }
        }
    l.base_spot = l.spot;
    for (const Site& s : t.sites) {
        for (i32 y = max_of<i32>(s.y0, l.y0); y <= min_of<i32>(s.y1, l.y1); ++y)
            for (i32 x = max_of<i32>(s.x0, l.x0); x <= min_of<i32>(s.x1, l.x1); ++x) l.spot[l.at(x, y)] = kSpotSite;
        for (const u32 old : s.old)
            for (HouseInfo& hi : l.info)
                if (hi.object == old) hi.keep = true;
    }
    for (i32 y = max_of(l.y0, t.cy - l.r); y <= min_of(l.y1, t.cy + l.r) && !l.has_roads; ++y)
        for (i32 x = max_of(l.x0, t.cx - l.r); x <= min_of(l.x1, t.cx + l.r) && !l.has_roads; ++x) l.has_roads = town_road_at(m.tile(x, y));
    (void)town_id;
    return l;
}

void town_assumed_stops(const World& w, const Town& t, i32 reach, std::vector<StopPoint>& out);

// The stations a town's tiles may be near, as they are now (ratings change all the time).
void town_stops(const World& w, const Town& t, i32 reach, std::vector<StopPoint>& out) {
    out.clear();
    const Map& m = w.map;
    const i16 pax = w.content->passengers;
    for (u32 i = 0; i < w.stations.slot_count(); ++i) {
        if (!w.stations.alive_at(i)) continue;
        const Station& st = w.stations.at(i);
        const i32 sx = m.tile_x(st.ref_tile);
        const i32 sy = m.tile_y(st.ref_tile);
        if (max_of(abs_of(sx - t.cx), abs_of(sy - t.cy)) > reach + 25) continue;
        StopPoint p{sx, sy, false, false};
        if (pax >= 0 && pax < kMaxCargo) {
            p.active = st.cargo[pax].active;
            p.good = st.cargo[pax].active && st.cargo[pax].rating >= 600;
        }
        out.push_back(p);
        // Its platforms up on a guideway (a station of its own, or joined to a ground station): the
        // maglev's quarter is drawn round them.
        for (const u32 ti : st.tiles)
            if (platform_layer(m.tile_at(ti)) == kLayerGuide) {
                StopPoint g = p;
                g.x = m.tile_x(ti);
                g.y = m.tile_y(ti);
                g.guide = true;
                out.push_back(g);
                break;
            }
    }
    town_assumed_stops(w, t, reach, out);
}

// What kind of place a tile is: its plot kind, the station quarter within 6 tiles of a good
// station (unless the plan says otherwise), or kSpotStreet / kSpotNoBuild / kSpotSite.
u8 spot_of(const Land& l, i32 x, i32 y) {
    const u8 s = l.spot[l.at(x, y)];
    if (s >= kSpotStreet) return s;
    if ((s & kSpotPlanned) != 0) return static_cast<u8>(s & static_cast<u8>(~static_cast<u32>(kSpotPlanned)));
    for (const StopPoint& p : l.stops) {
        const i32 d = max_of(abs_of(p.x - x), abs_of(p.y - y));
        if ((p.good && d <= 6) || (p.guide && p.active && d <= kGuideQuarterTiles)) return kPlotStationQuarter;
    }
    return s;
}

// The towns' pictures of their land, kept between steps while nothing they show has changed.
struct TownLandCache {
    struct Entry {
        u32 town = kNoId;
        u32 land_rev = 0, track_rev = 0;
        i32 year = 0, r = 0;
        std::size_t houses = 0, sites = 0, blocks = 0, reserves = 0;
        Land land;
    };
    std::vector<Entry> entries;
    u32 seen = ~0u;          // the land revision the entries were last brought up to date with
    std::vector<StopPoint> assumed; // advance_towns: each place's station ground, as a station served well
    std::vector<u64> loose;  // (tile << 32) | object id of every loose object, sorted
    u32 loose_slots = ~0u;   // the object slots when it was made
    i32 loose_width = 0;
};

i32 land_radius(const Town& t) {
    i32 r = town_radius_of(t);
    for (const PlanRoad& p : t.plan_roads)
        if (p.opened) r = max_of<i32>(r, max_of(abs_of(p.x - t.cx), abs_of(p.y - t.cy)) + 1);
    return r;
}

// While advance_towns runs, the station grounds count as stations served well (docs/core/api.md 17.6).
void town_assumed_stops(const World& w, const Town& t, i32 reach, std::vector<StopPoint>& out) {
    if (w.towns_cache.p == nullptr) return;
    for (const StopPoint& p : static_cast<const TownLandCache*>(w.towns_cache.p.get())->assumed)
        if (max_of(abs_of(p.x - t.cx), abs_of(p.y - t.cy)) <= reach + 25) out.push_back(p);
}

TownLandCache& towns_cache_of(World& w) {
    if (w.towns_cache.p == nullptr) w.towns_cache.p = std::make_shared<TownLandCache>();
    return *static_cast<TownLandCache*>(w.towns_cache.p.get());
}

enum class Step : u8 { Grow, Densify, Renew, Decline };
std::vector<Anchor> anchors_for(const World& w, const Town& t, const Land& l, Step step);

#ifdef WB_TOWNS_VERIFY
u64 g_verified = 0;
u64 g_looks = 0;
// Checks a kept picture against a fresh one (a build with -DWB_TOWNS_VERIFY): they must agree on
// everything a step reads. The order of Land::info may differ; nothing depends on it.
void verify_land(const World& w, const Town& t, u32 tid, const Land& kept) {
    const Land fresh = town_land(w, t, tid);
    bool ok = fresh.x0 == kept.x0 && fresh.y0 == kept.y0 && fresh.x1 == kept.x1 && fresh.y1 == kept.y1 && fresh.r == kept.r && fresh.spot == kept.spot &&
              fresh.base_spot == kept.base_spot && fresh.has_roads == kept.has_roads;
    for (std::size_t i = 0; ok && i < fresh.house.size(); ++i) {
        const u32 a = fresh.house[i] == 0 ? kNoId : fresh.info[fresh.house[i] - 1].object;
        const u32 b = kept.house[i] == 0 ? kNoId : kept.info[kept.house[i] - 1].object;
        ok = a == b;
    }
    std::size_t alive = 0;
    for (const HouseInfo& k : kept.info) {
        if (!k.alive) continue;
        ++alive;
        bool found = false;
        for (const HouseInfo& f : fresh.info)
            if (f.object == k.object)
                found = f.x0 == k.x0 && f.y0 == k.y0 && f.x1 == k.x1 && f.y1 == k.y1 && f.people == k.people && f.cls == k.cls && f.keep == k.keep &&
                        f.outdated == k.outdated && f.age == k.age;
        ok = ok && found;
    }
    ok = ok && alive == fresh.info.size();
    if (ok && kept.grow_ready) {
        std::vector<Anchor> g = anchors_for(w, t, fresh, Step::Grow);
        ok = g.size() == kept.grow.size();
        for (std::size_t i = 0; ok && i < g.size(); ++i) ok = g[i].key == kept.grow[i].key && g[i].x == kept.grow[i].x && g[i].y == kept.grow[i].y && g[i].e == kept.grow[i].e;
    }
    if (!ok) {
        std::fprintf(stderr, "towns: the kept picture of %s differs from a fresh one (tick %u)\n", t.name.c_str(), w.tick);
        std::abort();
    }
}
#endif

const Land& town_land_cached(World& w, const Town& t, u32 tid) {
    TownLandCache& c = towns_cache_of(w);
    if (c.seen != w.land_revision) { // the land changed by something else (a command): every picture goes
        for (TownLandCache::Entry& x : c.entries) x.land_rev = ~0u;
        c.seen = w.land_revision;
    }
    TownLandCache::Entry* e = nullptr;
    for (TownLandCache::Entry& x : c.entries)
        if (x.town == tid) e = &x;
    if (e == nullptr) {
        c.entries.emplace_back();
        e = &c.entries.back();
        e->town = tid;
        e->land_rev = ~0u;
    }
    const i32 r = land_radius(t);
    if (e->land_rev != w.land_revision || e->track_rev != w.track_revision || e->year != w.cal.year || e->r != r || e->houses != t.houses.size() ||
        e->sites != t.sites.size() || e->blocks != t.plan_blocks.size() || e->reserves != t.plan_reserves.size()) {
        WB_TOWNS_PROBE_AT(0, e->land_rev != w.land_revision ? 0 : e->track_rev != w.track_revision ? 1 : e->year != w.cal.year ? 2 : e->r != r ? 3 : e->houses != t.houses.size() ? 4 : e->sites != t.sites.size() ? 5 : 6);
        e->land = town_land(w, t, tid);
        WB_TOWNS_PROBE_AT(1, 0);
        e->land_rev = w.land_revision;
        e->track_rev = w.track_revision;
        e->year = w.cal.year;
        e->r = r;
        e->houses = t.houses.size();
        e->sites = t.sites.size();
        e->blocks = t.plan_blocks.size();
        e->reserves = t.plan_reserves.size();
    }
#ifdef WB_TOWNS_VERIFY
    else {
        verify_land(w, t, tid, e->land);
        ++g_verified;
    }
    ++g_looks;
#endif
    town_stops(w, t, e->land.r + 8, e->land.stops);
    return e->land;
}

// The town's picture when it is up to date now (to be patched along with a change), else nullptr.
TownLandCache::Entry* current_entry(World& w, u32 tid) {
    TownLandCache& c = towns_cache_of(w);
    if (c.seen != w.land_revision) return nullptr;
    for (TownLandCache::Entry& e : c.entries)
        if (e.town == tid && e.land_rev == w.land_revision && e.track_rev == w.track_revision && e.year == w.cal.year) return &e;
    return nullptr;
}

bool anchor_in(const Anchor& a, i32 x0, i32 y0, i32 x1, i32 y1) { return a.x >= x0 && a.x <= x1 && a.y >= y0 && a.y <= y1; }

// The towns changed the land: the revision moves on (the engine's snapshot follows it). Pictures
// over the rectangle (and two tiles round it: street ends, road fronts) go stale, and the picture
// of town `stale`; the picture of town `kept` stays, its caller has patched it. An empty
// rectangle (x1 < x0) touches no tiles. `closed`: the tiles were only closed off (a new building
// site), which other towns' pictures take in by dropping their plots there.
void towns_changed(World& w, i32 x0, i32 y0, i32 x1, i32 y1, u32 stale, u32 kept, bool closed = false) {
    TownLandCache& c = towns_cache_of(w);
    const u32 before = w.land_revision;
    ++w.land_revision;
    if (c.seen != before) return; // out of step already: every picture goes at the next look
    for (TownLandCache::Entry& e : c.entries) {
        if (e.land_rev != before) continue;
        const Land& l = e.land;
        const bool hit = x1 >= x0 && !(x1 + 2 < l.x0 || x0 - 2 > l.x1 || y1 + 2 < l.y0 || y0 - 2 > l.y1);
        if (e.town == stale && e.town != kept) continue; // stale
        if (hit && e.town != kept) {
            if (!closed) continue; // stale
            const auto gone = [&](const Anchor& a) { return anchor_in(a, x0, y0, x1, y1); };
            e.land.grow.erase(std::remove_if(e.land.grow.begin(), e.land.grow.end(), gone), e.land.grow.end());
        }
        e.land_rev = w.land_revision;
    }
    c.seen = w.land_revision;
}

// Patches: what start_site and the sites' stages change in the town's own picture.
void patch_site_started(Land& l, i32 x0, i32 y0, i32 x1, i32 y1, const std::vector<u32>& olds) {
    for (i32 y = max_of(y0, l.y0); y <= min_of(y1, l.y1); ++y)
        for (i32 x = max_of(x0, l.x0); x <= min_of(x1, l.x1); ++x) l.spot[l.at(x, y)] = kSpotSite;
    for (const u32 h : olds) l.info[h].keep = true;
    // (and on the old buildings' own tiles: from 2035 a renewal may be smaller than what it replaces)
    const auto gone = [&](const Anchor& a) {
        if (anchor_in(a, x0, y0, x1, y1)) return true;
        for (const u32 h : olds)
            if (anchor_in(a, l.info[h].x0, l.info[h].y0, l.info[h].x1, l.info[h].y1)) return true;
        return false;
    };
    l.grow.erase(std::remove_if(l.grow.begin(), l.grow.end(), gone), l.grow.end());
    for (std::vector<Anchor>& list : l.renewal) list.erase(std::remove_if(list.begin(), list.end(), gone), list.end());
}

void patch_demolished(Land& l, const std::vector<u32>& objects) {
    for (std::size_t i = 0; i < l.info.size(); ++i) {
        HouseInfo& hi = l.info[i];
        if (!hi.alive || std::find(objects.begin(), objects.end(), hi.object) == objects.end()) continue;
        hi.alive = false;
        for (i32 y = max_of(hi.y0, l.y0); y <= min_of(hi.y1, l.y1); ++y)
            for (i32 x = max_of(hi.x0, l.x0); x <= min_of(hi.x1, l.x1); ++x)
                if (l.house[l.at(x, y)] == i + 1) l.house[l.at(x, y)] = 0;
    }
    if (!l.has_roads) l.grow_ready = false; // its growth goes by its buildings
}

void patch_completed(const World& w, const Town& t, Land& l, const Site& s, u32 object) {
    for (i32 y = max_of<i32>(s.y0, l.y0); y <= min_of<i32>(s.y1, l.y1); ++y)
        for (i32 x = max_of<i32>(s.x0, l.x0); x <= min_of<i32>(s.x1, l.x1); ++x) l.spot[l.at(x, y)] = l.base_spot[l.at(x, y)];
    for (const House& h : t.houses)
        if (h.object == object) land_add_house(w, t, l, h);
    if (!l.has_roads) l.grow_ready = false;
}

// ---- Fitting a building -----------------------------------------------------------------
struct Fit {
    i32 x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    std::vector<u32> olds;    // indices into Land::info
    std::vector<u32> objects; // their map objects
    i32 old_people = 0;
    bool all_outdated = true;
};

// A building of type `ot` with its front on the road beyond edge `e` of tile (ax, ay), shifted
// `o` tiles along the front (or turned a quarter, its end to the road). Tiles must be free land, or buildings it may replace (whole).
bool try_fit(const World& w, const Land& l, const ObjectType& ot, i32 ax, i32 ay, int e, int o, bool renew, Fit& f, bool turned = false) {
    const Map& m = w.map;
    const i32 W = turned ? ot.fp_h : ot.fp_w; // turned: its long side runs back from the street (an estate's block)
    const i32 D = turned ? ot.fp_w : ot.fp_h;
    if (o >= W) return false;
    switch (e) {
    case kEdgeS: f.x0 = ax - o; f.x1 = f.x0 + W - 1; f.y0 = ay; f.y1 = ay + D - 1; break;
    case kEdgeN: f.x0 = ax - o; f.x1 = f.x0 + W - 1; f.y1 = ay; f.y0 = ay - D + 1; break;
    case kEdgeE: f.y0 = ay - o; f.y1 = f.y0 + W - 1; f.x1 = ax; f.x0 = ax - D + 1; break;
    default: f.y0 = ay - o; f.y1 = f.y0 + W - 1; f.x0 = ax; f.x1 = ax + D - 1; break;
    }
    if (!l.in(f.x0, f.y0) || !l.in(f.x1, f.y1)) return false;
    f.olds.clear();
    f.objects.clear();
    f.old_people = 0;
    f.all_outdated = true;
    i32 lo = kMaxHeight;
    i32 hi = 0;
    for (i32 y = f.y0; y <= f.y1 + 1; ++y)
        for (i32 x = f.x0; x <= f.x1 + 1; ++x) {
            lo = min_of(lo, m.corner(x, y));
            hi = max_of(hi, m.corner(x, y));
        }
    if (hi - lo > kFoundationMax) return false;
    for (i32 y = f.y0; y <= f.y1; ++y)
        for (i32 x = f.x0; x <= f.x1; ++x) {
            const std::size_t i = l.at(x, y);
            const u8 spot = l.spot[i];
            if (spot >= kSpotStreet) return false;
            if (((spot & 0x3Fu) == kPlotIndustry) != (ot.plot == kPlotIndustry)) return false; // works on industry land, nothing else there
            if (l.house[i] != 0) {
                if (!renew) return false;
                const u32 h = l.house[i] - 1;
                if (std::find(f.olds.begin(), f.olds.end(), h) != f.olds.end()) continue;
                const HouseInfo& hi2 = l.info[h];
                if (hi2.keep || hi2.age < 25) return false;
                // Whole buildings only; from 2035 a smaller one of the newest layer may take a larger
                // one's place (the rest of its ground becomes yard).
                const bool beyond = hi2.x0 < f.x0 || hi2.x1 > f.x1 || hi2.y0 < f.y0 || hi2.y1 > f.y1;
                if (beyond && w.cal.year < kNewestLayerYear) return false;
                if (beyond) // ... and only where its ground beyond the new one is clear of the street and track
                    for (i32 y2 = hi2.y0; y2 <= hi2.y1; ++y2)
                        for (i32 x2 = hi2.x0; x2 <= hi2.x1; ++x2)
                            if (!l.in(x2, y2) || town_road_at(m.tile(x2, y2)) || m.tile(x2, y2).track != 0 || m.tile(x2, y2).station != 0 || m.under_curve(m.tile_index(x2, y2))) return false;
                const Tile& tile = m.tile(x, y);
                if (tile.track != 0 || tile.station != 0 || tile.depot != 0 || town_road_at(tile) || m.under_curve(m.tile_index(x, y))) return false;
                f.olds.push_back(h);
                f.objects.push_back(hi2.object);
                f.old_people += hi2.people;
                f.all_outdated = f.all_outdated && hi2.outdated && hi2.age >= renew_age(w.cal.year);
            } else if (!town_free_tile(m, x, y)) {
                return false;
            }
            if (m.tile(x, y).guide != 0 && (m.tile(x, y).guide_level * kLevelMm - kGuideBeamMm) / kLevelMm - m.tile_high(x, y) < ot.height_m + balance::kGuideOverBuildingM) {
                return false; // under an elevated guideway: only what fits beneath it
            }
        }
    return true;
}

// The modern blocks (class 3 and up, from 1950); of them the estates' blocks (1950 to 1989) and the
// towers (class 5 and up) are set pieces with lawn between them, never rows.
bool modern_block(const ObjectType& ot) { return ot.height_class >= 3 && ot.year_from >= 1950; }
bool set_piece(const ObjectType& ot) { return modern_block(ot) && (ot.year_from < 1990 || ot.height_class >= 5); }
// The post-war estates' long blocks (slabs, maisonettes): renewed by clearance from the 1990s on.
bool estate_block(const ObjectType& ot) { return modern_block(ot) && ot.year_from < 1990 && ot.fp_w != ot.fp_h && ot.fp_w * ot.fp_h >= 8 && ot.per_people == 0; }

bool suits_spot(const ObjectType& ot, u8 spot) {
    if (spot >= kSpotStreet || spot == kPlotPark) return false;
    if (spot == kPlotIndustry || ot.plot == kPlotIndustry) return spot == kPlotIndustry && ot.plot == kPlotIndustry; // the plan's industry blocks: works only
    switch (ot.plot) {
    case kPlotHousing: return true;
    case kPlotCentre: return spot == kPlotCentre || spot == kPlotStationQuarter;
    case kPlotStationQuarter: return spot == kPlotStationQuarter;
    default: return false;
    }
}

// ---- Sites ---------------------------------------------------------------------------
i32 rect_area(const Site& s) { return (s.x1 - s.x0 + 1) * (s.y1 - s.y0 + 1); }

u32 stage_days(const World& w, const Site& s, u8 stage) {
    const i32 area = rect_area(s);
    const i32 height = s.type != kSiteNoType ? w.content->objects[s.type].height_m : 0;
    switch (stage) {
    case kSiteScaffold: return static_cast<u32>(10 + 2 * area);
    case kSiteDemolish: return static_cast<u32>(7 + 2 * area);
    case kSiteCleared: return static_cast<u32>(s.old.empty() ? 5 + area : 14);
    default: return static_cast<u32>(20 + 4 * area + height); // a cottage a month, a tower a season
    }
}

void enter_stage(World& w, Site& s, u8 stage) {
    s.stage = stage;
    s.stage_from = w.tick;
    s.stage_to = w.tick + stage_days(w, s, stage) * ticks_per_day(w);
}

// The loose things (trees, props, hedges) standing on a rectangle of tiles. An index of them by
// tile, made once and again when the map has more object slots than when it was made (towns only
// add buildings, which are not loose).
std::vector<u32> loose_objects_in(World& w, i32 x0, i32 y0, i32 x1, i32 y1) {
    if (w.towns_cache.p == nullptr) w.towns_cache.p = std::make_shared<TownLandCache>();
    TownLandCache& c = *static_cast<TownLandCache*>(w.towns_cache.p.get());
    const Map& m = w.map;
    const auto add = [&](u32 i) {
        if (!m.objects.alive_at(i)) return;
        const MapObject& o = m.objects.at(i);
        if ((w.content->objects[o.type].flags & (kObjBlocks | kObjOnWater)) != 0) return;
        const i32 x = min_of(o.x_mm / kTileMm, m.width() - 1);
        const i32 y = min_of(o.y_mm / kTileMm, m.height() - 1);
        const u64 v = (static_cast<u64>(m.tile_index(x, y)) << 32) | m.objects.id_at(i);
        c.loose.insert(std::lower_bound(c.loose.begin(), c.loose.end(), v), v);
    };
    if (c.loose_slots == ~0u || c.loose_width != m.width() || c.loose_slots > m.objects.slot_count()) {
        c.loose.clear();
        for (u32 i = 0; i < m.objects.slot_count(); ++i) {
            if (!m.objects.alive_at(i)) continue;
            const MapObject& o = m.objects.at(i);
            if ((w.content->objects[o.type].flags & (kObjBlocks | kObjOnWater)) != 0) continue;
            const i32 x = min_of(o.x_mm / kTileMm, m.width() - 1);
            const i32 y = min_of(o.y_mm / kTileMm, m.height() - 1);
            c.loose.push_back((static_cast<u64>(m.tile_index(x, y)) << 32) | m.objects.id_at(i));
        }
        std::sort(c.loose.begin(), c.loose.end());
    } else {
        for (u32 i = c.loose_slots; i < m.objects.slot_count(); ++i) add(i); // only the new slots
    }
    c.loose_slots = m.objects.slot_count();
    c.loose_width = m.width();
    std::vector<u32> out;
    for (i32 y = y0; y <= y1; ++y) {
        const u64 from = static_cast<u64>(m.tile_index(x0, y)) << 32;
        const u64 to = (static_cast<u64>(m.tile_index(x1, y)) << 32) | 0xFFFFFFFFull;
        for (auto it = std::lower_bound(c.loose.begin(), c.loose.end(), from); it != c.loose.end() && *it <= to; ++it) {
            const u32 id = static_cast<u32>(*it & 0xFFFFFFFFull);
            const MapObject* o = m.objects.get(id);
            if (o == nullptr || (w.content->objects[o->type].flags & (kObjBlocks | kObjOnWater)) != 0) continue;
            const i32 x = o->x_mm / kTileMm;
            const i32 yy = o->y_mm / kTileMm;
            if (x >= x0 && x <= x1 && yy >= y0 && yy <= y1) out.push_back(id);
        }
    }
    // In the order of their slots (as a scan of the objects would find them).
    std::sort(out.begin(), out.end(), [](u32 a, u32 b) { return pool_index(a) < pool_index(b); });
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}

void start_site(World& w, u32 slot, const Fit& f, u16 type, u8 rot) {
    Map& m = w.map;
    Town& t = w.towns.at(slot);
    const u32 tid = w.towns.id_at(slot);
    TownLandCache::Entry* kept = current_entry(w, tid);
    Site s;
    s.id = t.next_site++;
    s.type = type;
    s.rot = rot;
    s.x0 = static_cast<i16>(f.x0);
    s.y0 = static_cast<i16>(f.y0);
    s.x1 = static_cast<i16>(f.x1);
    s.y1 = static_cast<i16>(f.y1);
    s.old = f.objects;
    s.people = type != kSiteNoType ? w.content->objects[type].population : 0;
    enter_stage(w, s, s.old.empty() ? kSiteCleared : kSiteScaffold);
    s.started = w.tick;
    // The ground is cleared of trees and loose things, and closed off.
    for (i32 y = f.y0; y <= f.y1; ++y)
        for (i32 x = f.x0; x <= f.x1; ++x) {
            Tile& tile = m.tile(x, y);
            tile.forest_type = 0;
            tile.forest_density = 0;
            tile.flags = static_cast<u8>(tile.flags | kTileBlocked);
        }
    for (const u32 id : loose_objects_in(w, f.x0, f.y0, f.x1, f.y1)) m.objects.destroy(id);
    world_event(w, EventType::SiteStarted, w.towns.id_at(slot), s.id, type, static_cast<u32>(s.old.size()));
    t.sites.push_back(std::move(s));
    if (kept != nullptr) {
        patch_site_started(kept->land, f.x0, f.y0, f.x1, f.y1, f.olds);
        kept->sites = t.sites.size();
    }
    towns_changed(w, f.x0, f.y0, f.x1, f.y1, kept == nullptr ? tid : kNoId, kept != nullptr ? tid : kNoId, true);
}

// ---- Yards: the open ground between a town's buildings (docs/core/api.md 17.5) ----------------
// Every free tile within kYardReach of a town building takes a yard from the nearest one (ties:
// the one further south, then west; not the object id, which a map file renumbers): what kind of
// building it is, its era, and which side of it the tile lies.
constexpr i32 kYardReach = 4;
constexpr i32 kCourtOver = 2;

u8 yard_for(const Map& m, const ObjectType& ot, const MapObject& o, i32 bx0, i32 by0, i32 bx1, i32 by1, i32 x, i32 y) {
    const i32 dx = x < bx0 ? x - bx0 : (x > bx1 ? x - bx1 : 0);
    const i32 dy = y < by0 ? y - by0 : (y > by1 ? y - by1 : 0);
    static constexpr i32 kFrontX[4] = {0, 1, 0, -1}; // rotation 0: the front faces south, then counter-clockwise
    static constexpr i32 kFrontY[4] = {-1, 0, 1, 0};
    const i32 facing = dx * kFrontX[o.rot & 3] + dy * kFrontY[o.rot & 3];
    // Straight in front of it or behind it (within its own width): a forecourt or a yard is the
    // building's own rectangle out to the street, never a square of its own in the open.
    const bool in_line = (kFrontX[o.rot & 3] != 0 ? dy : dx) == 0;
    bool by_road = false;
    for (int e = 0; e < 4; ++e)
        if (m.has_tile(x + kEdgeDx[e], y + kEdgeDy[e]) && m.tile(x + kEdgeDx[e], y + kEdgeDy[e]).road != 0) by_road = true;
    const i32 era = ot.year_from != 0 ? ot.year_from : 1850;
    (void)in_line;
    if (ot.plot == kPlotCentre || ot.plot == kPlotStationQuarter) return kYardLawn; // (its paved forecourt: yards_in)
    if (ot.keep || ot.height_class == 0) return kYardLawn;                         // the churchyard, the school's green
    if (era >= 2030) return kYardLawn;                                             // the Quiet: planted lawn (and a paved forecourt)
    (void)by_road;
    if (ot.height_class >= 3 && era >= 1950) return kYardLawn; // the estates: green (their parking court: yards_in)
    if (ot.plot == kPlotIndustry) return kYardLawn;
    return facing < 0 ? kYardGarden : kYardLawn;                                   // houses: back gardens, a front lawn
}

// Whether a building has a parking court (an estate's block, 1950 to 2029, or a works).
bool has_court(const ObjectType& ot) {
    const i32 era = ot.year_from != 0 ? ot.year_from : 1850;
    if (ot.fp_w == 0 || ot.keep || ot.height_class == 0) return false;
    if (ot.plot == kPlotIndustry) return true;
    return ot.plot != kPlotCentre && ot.plot != kPlotStationQuarter && ot.height_class >= 3 && era >= 1950 && era < 2030;
}

void yards_in(World& w, i32 rx0, i32 ry0, i32 rx1, i32 ry1, bool clear_hedges) {
    Map& m = w.map;
    const Map& cm = w.map; // reads go through the const map: a non-const tile() counts as a write (its chunk's version moves, a shared chunk is copied)
    const Content& c = *w.content;
    rx0 = max_of(0, rx0);
    ry0 = max_of(0, ry0);
    rx1 = min_of(m.width() - 1, rx1);
    ry1 = min_of(m.height() - 1, ry1);
    if (rx1 < rx0 || ry1 < ry0) return;
    // The owners and forecourts are worked out a little beyond the tiles asked for, so that a
    // building's parking court (decided from its own ground and the streets round it) is the same
    // whichever part of the map is asked for.
    constexpr i32 kAround = 2 * kYardReach + 2;
    const i32 x0 = max_of(0, rx0 - kAround);
    const i32 y0 = max_of(0, ry0 - kAround);
    const i32 x1 = min_of(m.width() - 1, rx1 + kAround);
    const i32 y1 = min_of(m.height() - 1, ry1 + kAround);
    const i32 ww = x1 - x0 + 1;
    struct Owner {
        i32 d = 1 << 30;
        u32 object = kNoId;
        i32 bx0 = 0, by0 = 0, bx1 = 0, by1 = 0;
    };
    std::vector<Owner> own(static_cast<std::size_t>(ww) * static_cast<std::size_t>(y1 - y0 + 1));
    // The towns' buildings whose yard reach touches the area, in the towns' order: one pass over all of
    // them (the passes below read only these; a map's thousands of others are far away).
    struct Near {
        u32 object;
        const MapObject* o;
        i32 bx0, by0, bx1, by1;
    };
    std::vector<Near> nearby;
    for (u32 ts = 0; ts < w.towns.slot_count(); ++ts) {
        if (!w.towns.alive_at(ts)) continue;
        for (const House& h : w.towns.at(ts).houses) {
            const MapObject* o = m.objects.get(h.object);
            if (o == nullptr) continue;
            const ObjectType& ot = c.objects[o->type];
            if (ot.fp_w == 0) continue;
            const i32 fw = (o->rot & 1) != 0 ? ot.fp_h : ot.fp_w;
            const i32 fh = (o->rot & 1) != 0 ? ot.fp_w : ot.fp_h;
            const i32 bx0 = (o->x_mm - fw * kHalfTileMm) / kTileMm;
            const i32 by0 = (o->y_mm - fh * kHalfTileMm) / kTileMm;
            const i32 bx1 = bx0 + fw - 1;
            const i32 by1 = by0 + fh - 1;
            if (bx1 + kYardReach < x0 || bx0 - kYardReach > x1 || by1 + kYardReach < y0 || by0 - kYardReach > y1) continue;
            nearby.push_back(Near{h.object, o, bx0, by0, bx1, by1});
        }
    }
    for (const Near& nb : nearby) {
        {
            const u32 object = nb.object;
            const i32 bx0 = nb.bx0, by0 = nb.by0, bx1 = nb.bx1, by1 = nb.by1;
            for (i32 y = max_of(y0, by0 - kYardReach); y <= min_of(y1, by1 + kYardReach); ++y)
                for (i32 x = max_of(x0, bx0 - kYardReach); x <= min_of(x1, bx1 + kYardReach); ++x) {
                    const i32 d = max_of(x < bx0 ? bx0 - x : x - bx1, y < by0 ? by0 - y : y - by1);
                    Owner& ow = own[static_cast<std::size_t>((y - y0) * ww + (x - x0))];
                    if (d < ow.d || (d == ow.d && (by0 < ow.by0 || (by0 == ow.by0 && bx0 < ow.bx0)))) ow = Owner{d, object, bx0, by0, bx1, by1};
                }
        }
    }
    // Forecourts: a centre, station-quarter, Quiet or works building's ground straight out from its
    // front to the street, column by column within its width, paved where the column reaches the
    // street within kYardReach (a rectangle bounded by the building and the street, never a square
    // of its own in the open). It is the building's whatever is nearer.
    std::vector<u8> fore(own.size(), 0);
    for (const Near& nb : nearby) {
        {
            const MapObject* o = nb.o;
            const ObjectType& ot = c.objects[o->type];
            const i32 era = ot.year_from != 0 ? ot.year_from : 1850;
            if (ot.fp_w == 0 || !(ot.plot == kPlotCentre || ot.plot == kPlotStationQuarter || ot.plot == kPlotIndustry || (era >= 2030 && ot.height_class >= 2))) continue;
            const i32 fw = (o->rot & 1) != 0 ? ot.fp_h : ot.fp_w;
            const i32 fh = (o->rot & 1) != 0 ? ot.fp_w : ot.fp_h;
            const i32 bx0 = (o->x_mm - fw * kHalfTileMm) / kTileMm;
            const i32 by0 = (o->y_mm - fh * kHalfTileMm) / kTileMm;
            const i32 bx1 = bx0 + fw - 1;
            const i32 by1 = by0 + fh - 1;
            if (bx1 + kYardReach < x0 || bx0 - kYardReach > x1 || by1 + kYardReach < y0 || by0 - kYardReach > y1) continue;
            static constexpr i32 kFx[4] = {0, 1, 0, -1};
            static constexpr i32 kFy[4] = {-1, 0, 1, 0};
            const i32 fx = kFx[o->rot & 3];
            const i32 fy = kFy[o->rot & 3];
            const i32 n = fx != 0 ? fh : fw; // columns across its front
            // A centre or works building's yard behind it: a rectangle as wide as it is, as deep as
            // its shallowest column of free ground (at most 2).
            if (ot.plot == kPlotCentre || ot.plot == kPlotStationQuarter || ot.plot == kPlotIndustry) {
                i32 deep = 2;
                for (i32 k = 0; k < n && deep > 0; ++k) {
                    const i32 bxk = fx > 0 ? bx0 - 1 : (fx < 0 ? bx1 + 1 : bx0 + k);
                    const i32 byk = fy > 0 ? by0 - 1 : (fy < 0 ? by1 + 1 : by0 + k);
                    const i32 sx = fx != 0 ? bxk : bxk;
                    const i32 sy = fx != 0 ? by0 + k : byk;
                    i32 d = 0;
                    while (d < deep) {
                        const i32 cx = sx - fx * d;
                        const i32 cy = sy - fy * d;
                        if (!m.has_tile(cx, cy)) break;
                        const Tile& t = cm.tile(cx, cy);
                        if (t.road != 0 || (t.flags & kTileBlocked) != 0 || t.ground == static_cast<u8>(Ground::Water)) break;
                        ++d;
                    }
                    deep = min_of(deep, d);
                }
                for (i32 k = 0; k < n; ++k)
                    for (i32 d = 0; d < deep; ++d) {
                        const i32 cx = (fx > 0 ? bx0 - 1 : (fx < 0 ? bx1 + 1 : bx0 + k)) - fx * d;
                        const i32 cy = (fx != 0 ? by0 + k : (fy > 0 ? by0 - 1 : by1 + 1)) - fy * d;
                        if (cx < x0 || cx > x1 || cy < y0 || cy > y1) continue;
                        fore[static_cast<std::size_t>((cy - y0) * ww + (cx - x0))] = 1;
                    }
            }
            for (i32 k = 0; k < n; ++k) {
                // From the tile in front of the facade outward.
                i32 x = fx > 0 ? bx1 + 1 : (fx < 0 ? bx0 - 1 : bx0 + k);
                i32 y = fy > 0 ? by1 + 1 : (fy < 0 ? by0 - 1 : by0 + k);
                if (fx != 0) y = by0 + k;
                i32 depth = 0;
                bool street = false;
                for (; depth < kYardReach; ++depth) {
                    const i32 cx = x + fx * depth;
                    const i32 cy = y + fy * depth;
                    if (!m.has_tile(cx, cy)) break;
                    const Tile& t = cm.tile(cx, cy);
                    if (t.road != 0) {
                        street = true;
                        break;
                    }
                    if ((t.flags & kTileBlocked) != 0 || t.ground == static_cast<u8>(Ground::Water)) break;
                }
                if (!street) continue;
                for (i32 d = 0; d < depth; ++d) {
                    const i32 cx = x + fx * d;
                    const i32 cy = y + fy * d;
                    if (cx < x0 || cx > x1 || cy < y0 || cy > y1) continue;
                    fore[static_cast<std::size_t>((cy - y0) * ww + (cx - x0))] = 1;
                }
            }
        }
    }
    // Parking courts: each estate block or works has at most one, a single rectangle of 6 to 20
    // tiles behind it or beside it (reaching at most kCourtOver tiles past its corners), on its own ground, reached from a
    // street along one of its sides, and a tile clear of any other such building's ground (so two
    // courts never run together).
    const auto idx = [&](i32 x, i32 y) { return static_cast<std::size_t>((y - y0) * ww + (x - x0)); };
    std::vector<u32> courted; // the objects that may have a court (only those near can own ground here, or have one here)
    for (const Near& nb : nearby)
        if (has_court(c.objects[nb.o->type])) courted.push_back(nb.object);
    std::sort(courted.begin(), courted.end());
    std::vector<u8> court(own.size(), 0);
    for (const u32 id : courted) {
        const MapObject* o = m.objects.get(id);
        const ObjectType& ot = c.objects[o->type];
        const i32 fw = (o->rot & 1) != 0 ? ot.fp_h : ot.fp_w;
        const i32 fh = (o->rot & 1) != 0 ? ot.fp_w : ot.fp_h;
        const i32 bx0 = (o->x_mm - fw * kHalfTileMm) / kTileMm;
        const i32 by0 = (o->y_mm - fh * kHalfTileMm) / kTileMm;
        const i32 bx1 = bx0 + fw - 1;
        const i32 by1 = by0 + fh - 1;
        if (bx1 + kYardReach < rx0 || bx0 - kYardReach > rx1 || by1 + kYardReach < ry0 || by0 - kYardReach > ry1) continue;
        static constexpr i32 kFx[4] = {0, 1, 0, -1}; // its front, by rotation
        static constexpr i32 kFy[4] = {-1, 0, 1, 0};
        const int front = static_cast<int>(o->rot & 3);
        i32 best_area = 0;
        i32 bxa = 0, bya = 0, bxb = -1, byb = -1;
        for (const int turn : {2, 1, 3}) { // behind it, then beside it
            const int sd = (front + turn) & 3;
            const i32 ox = kFx[sd];
            const i32 oy = kFy[sd];
            const i32 span = ox != 0 ? fh : fw; // along that side
            for (i32 len = span + 2 * kCourtOver; len >= 2; --len)
                for (i32 off = -kCourtOver; off + len <= span + kCourtOver; ++off)
                    for (i32 depth = 1; depth <= kYardReach; ++depth) {
                        const i32 area = len * depth;
                        if (area < 6 || area > 20 || area < best_area || (area == best_area && best_area > 0)) continue;
                        i32 ax, ay, bx, by;
                        if (ox != 0) {
                            ax = ox > 0 ? bx1 + 1 : bx0 - depth;
                            bx = ax + depth - 1;
                            ay = by0 + off;
                            by = ay + len - 1;
                        } else {
                            ay = oy > 0 ? by1 + 1 : by0 - depth;
                            by = ay + depth - 1;
                            ax = bx0 + off;
                            bx = ax + len - 1;
                        }
                        if (ax - 1 < x0 || ay - 1 < y0 || bx + 1 > x1 || by + 1 > y1) continue;
                        bool ok = true;
                        for (i32 y = ay; y <= by && ok; ++y)
                            for (i32 x = ax; x <= bx && ok; ++x) {
                                const Tile& t = cm.tile(x, y);
                                const Owner& ow = own[idx(x, y)];
                                ok = t.road == 0 && (t.flags & kTileBlocked) == 0 && t.ground != static_cast<u8>(Ground::Water) && ow.object == id && ow.d >= 1 && fore[idx(x, y)] == 0;
                            }
                        bool street = false;
                        for (i32 y = ay - 1; y <= by + 1 && ok; ++y)
                            for (i32 x = ax - 1; x <= bx + 1 && ok; ++x) {
                                if ((x >= ax && x <= bx && y >= ay && y <= by) || ((x < ax || x > bx) && (y < ay || y > by))) continue; // (its four sides, not the corners)
                                if (cm.tile(x, y).road != 0) street = true;
                                const u32 other = own[idx(x, y)].object;
                                if (other != kNoId && other != id && std::binary_search(courted.begin(), courted.end(), other)) ok = false;
                            }
                        if (!ok || !street) continue;
                        best_area = area;
                        bxa = ax;
                        bya = ay;
                        bxb = bx;
                        byb = by;
                    }
        }
        for (i32 y = bya; y <= byb; ++y)
            for (i32 x = bxa; x <= bxb; ++x) court[idx(x, y)] = 1;
    }
    for (i32 y = ry0; y <= ry1; ++y)
        for (i32 x = rx0; x <= rx1; ++x) {
            const Owner& ow = own[static_cast<std::size_t>((y - y0) * ww + (x - x0))];
            const Tile& t = cm.tile(x, y);
            u8 yard = kYardNone;
            // (A pure function of the towns' buildings, roads and water, so that a map loaded again
            // gives the same: track, a station, a site or trees over a yard hide it on screen.)
            const bool open = t.road == 0 && t.ground != static_cast<u8>(Ground::Water);
            if (open && fore[static_cast<std::size_t>((y - y0) * ww + (x - x0))] != 0) yard = kYardPaving;
            else if (open && court[idx(x, y)] != 0) yard = kYardParking;
            else if (open && ow.object != kNoId && ow.d >= 1) {
                const MapObject* o = m.objects.get(ow.object);
                yard = yard_for(m, c.objects[o->type], *o, ow.bx0, ow.by0, ow.bx1, ow.by1, x, y);
            }
            if (t.yard != yard) m.tile(x, y).yard = yard; // (a chunk is copied only when it changes)
        }
    if (!clear_hedges) return;
    // The old field boundaries inside a yard go with it: hedges, field walls and gates with lawn,
    // paving or a parking court on both sides (a garden keeps its walls; a town's edge its hedge).
    const int stone = c.find_object("prop_village_wall_stone_8m");
    const int gate = c.find_object("prop_village_gate");
    const auto inside = [&](i32 x, i32 y) {
        if (!m.has_tile(x, y)) return false;
        const u8 yd = cm.tile(x, y).yard;
        return yd == kYardLawn || yd == kYardPaving || yd == kYardParking;
    };
    for (const u32 id : loose_objects_in(w, max_of(0, rx0 - 1), max_of(0, ry0 - 1), min_of(m.width() - 1, rx1 + 1), min_of(m.height() - 1, ry1 + 1))) {
        const MapObject* o = m.objects.get(id);
        if (o == nullptr) continue;
        const ObjectType& ot = c.objects[o->type];
        if ((ot.flags & kObjEdge) == 0 || !(ot.category == ObjCategory::Nature || o->type == stone || o->type == gate)) continue;
        const i32 hx = min_of(o->x_mm / kTileMm, m.width() - 1);
        const i32 hy = min_of(o->y_mm / kTileMm, m.height() - 1);
        bool both = inside(hx, hy);
        if (o->x_mm % kTileMm == 0) both = both && inside(hx - 1, hy); // on a tile edge: the tiles either side
        if (o->y_mm % kTileMm == 0) both = both && inside(hx, hy - 1);
        if (both) m.objects.destroy(id);
    }
}

void remove_building(World& w, u32 object_id) {
    if (w.map.objects.get(object_id) == nullptr) return;
    town_drop_object(w, object_id);
    w.map.objects.destroy(object_id);
}

// A site's stage is over: the next one, or the new building.
bool advance_site(World& w, u32 slot, std::size_t index, u32* built = nullptr) {
    Map& m = w.map;
    Town& t = w.towns.at(slot);
    Site& s = t.sites[index];
    switch (s.stage) {
    case kSiteScaffold:
        for (const u32 o : s.old) remove_building(w, o);
        enter_stage(w, s, kSiteDemolish);
        return false;
    case kSiteDemolish:
        enter_stage(w, s, kSiteCleared);
        return false;
    case kSiteCleared:
        if (s.type != kSiteNoType) {
            enter_stage(w, s, kSiteFrame);
            return false;
        }
        break; // cleared and left
    default: {
        const ObjectType& ot = w.content->objects[s.type];
        MapObject o;
        o.type = s.type;
        o.rot = s.rot;
        o.x_mm = (s.x0 + s.x1 + 1) * kHalfTileMm;
        o.y_mm = (s.y0 + s.y1 + 1) * kHalfTileMm;
        o.variant = hash3(static_cast<u32>(w.seed), w.towns.id_at(slot), s.id);
        const u32 id = m.objects.create(o);
        if (built != nullptr) *built = id;
        House h;
        h.object = id;
        h.tile = m.tile_index(s.x0, s.y0);
        h.population = ot.population;
        h.built = static_cast<i16>(w.cal.year);
        std::size_t pos = t.houses.size();
        while (pos > 0 && t.houses[pos - 1].object > id) --pos;
        t.houses.insert(t.houses.begin() + static_cast<std::ptrdiff_t>(pos), h);
        t.population += ot.population;
        ++t.grown;
        t.no_room = false;
        world_event(w, EventType::HouseBuilt, w.towns.id_at(slot), id);
        return true;
    }
    }
    for (i32 y = s.y0; y <= s.y1; ++y)
        for (i32 x = s.x0; x <= s.x1; ++x) m.tile(x, y).flags = static_cast<u8>(m.tile(x, y).flags & ~kTileBlocked);
    return true;
}

// ---- Steps ----------------------------------------------------------------------------



// Tiles on a road (or, in a town without roads, beside its buildings), of the kind the step wants.
// The edge of tile (x, y) its front would face: a road beside it (or, in a town without roads,
// one of its buildings, for growth), or -1.
int front_edge(const Map& m, const Land& l, i32 x, i32 y, bool grow) {
    for (const int e : {static_cast<int>(kEdgeS), static_cast<int>(kEdgeE), static_cast<int>(kEdgeN), static_cast<int>(kEdgeW)}) {
        const i32 nx = x + kEdgeDx[e];
        const i32 ny = y + kEdgeDy[e];
        if (!m.has_tile(nx, ny)) continue;
        const bool by = l.has_roads ? town_road_at(m.tile(nx, ny)) : (grow && l.in(nx, ny) && l.house[l.at(nx, ny)] != 0);
        if (by) return e;
    }
    return -1;
}

bool anchor_before(const Anchor& a, const Anchor& b) { return a.key != b.key ? a.key < b.key : (a.y != b.y ? a.y < b.y : a.x < b.x); }

// Tiles on a road (or, in a town without roads, beside its buildings), of the kind the step wants,
// best first.
std::vector<Anchor> anchors_for(const World& w, const Town& t, const Land& l, Step step) {
    const Map& m = w.map;
    const i32 r = l.r + 2;
    if (step == Step::Grow) { // open land: the same until the land changes
        if (!l.grow_ready) {
            WB_TOWNS_PROBE_AT(2, 0);
            l.grow.clear();
            const i32 ax = max_of(l.x0, t.cx - r), bx = min_of(l.x1, t.cx + r);
            const i32 ay = max_of(l.y0, t.cy - r), by = min_of(l.y1, t.cy + r);
            // Which tiles round the area are a town's road, read once each (front_edge read each four times).
            const i32 rw = bx - ax + 3;
            std::vector<u8> road_at;
            if (l.has_roads && bx >= ax && by >= ay) {
                road_at.assign(static_cast<std::size_t>(rw) * static_cast<std::size_t>(by - ay + 3), 0);
                for (i32 y = ay - 1; y <= by + 1; ++y)
                    for (i32 x = ax - 1; x <= bx + 1; ++x)
                        if (m.has_tile(x, y) && town_road_at(m.tile(x, y))) road_at[static_cast<std::size_t>((y - ay + 1) * rw + (x - ax + 1))] = 1;
            }
            const auto front = [&](i32 x, i32 y) { // front_edge(m, l, x, y, true), from road_at
                if (!l.has_roads) return front_edge(m, l, x, y, true);
                for (const int e : {static_cast<int>(kEdgeS), static_cast<int>(kEdgeE), static_cast<int>(kEdgeN), static_cast<int>(kEdgeW)}) {
                    const i32 nx = x + kEdgeDx[e];
                    const i32 ny = y + kEdgeDy[e];
                    if (!m.has_tile(nx, ny)) continue;
                    if (road_at[static_cast<std::size_t>((ny - ay + 1) * rw + (nx - ax + 1))] != 0) return e;
                }
                return -1;
            };
            for (i32 y = ay; y <= by; ++y)
                for (i32 x = ax; x <= bx; ++x) {
                    const std::size_t i = l.at(x, y);
                    if (l.spot[i] >= kSpotStreet || l.house[i] != 0 || !town_free_tile(m, x, y)) continue;
                    const int e = front(x, y);
                    // The plan's station quarter first, whenever its time comes (its tall buildings).
                    const bool quarter = l.spot[i] == static_cast<u8>(static_cast<u8>(kPlotStationQuarter) | static_cast<u8>(kSpotPlanned));
                    const i32 d = max_of(abs_of(x - t.cx), abs_of(y - t.cy));
                    const bool works = (l.spot[i] & 0x3Fu) == kPlotIndustry; // the plan's industry land: only works go there, so last
                    if (e >= 0) l.grow.push_back(Anchor{quarter ? d - 1000 : (works ? d + 100000 : d), x, y, e});
                }
            // anchor_before's order: by key, then y, then x. The anchors were made row by row (y, then x), so
            // a stable placing by key alone gives that order (a full sort of a city's anchors took milliseconds).
            {
                const i32 span = r + 4; // keys: d - 1000 (the station quarter), d, d + 100000 (works); d is at most r + 2
                const auto bucket = [&](i32 key) { return key < 0 ? key + 1000 : (key < 100000 ? span + key : 2 * span + key - 100000); };
                std::vector<u32> start(static_cast<std::size_t>(3 * span + 1), 0);
                bool fits = true;
                for (const Anchor& a : l.grow) {
                    const i32 b = bucket(a.key);
                    if (b < 0 || b >= 3 * span) {
                        fits = false;
                        break;
                    }
                    ++start[static_cast<std::size_t>(b) + 1];
                }
                if (fits) {
                    for (std::size_t k = 1; k < start.size(); ++k) start[k] += start[k - 1];
                    std::vector<Anchor> sorted(l.grow.size());
                    for (const Anchor& a : l.grow) sorted[start[static_cast<std::size_t>(bucket(a.key))]++] = a;
                    l.grow = std::move(sorted);
                } else {
                    std::sort(l.grow.begin(), l.grow.end(), anchor_before);
                }
            }
            l.grow_ready = true;
            WB_TOWNS_PROBE_AT(3, 0);
        }
        return l.grow;
    }
    // Its buildings: only their own tiles need looking at. What decides them besides the land:
    // the town's size bracket, whether it is under pressure, and the stations near it.
    u64 sig = static_cast<u64>(t.population < 2000 ? 0 : (t.population < 5000 ? 1 : (t.population <= 10000 ? 2 : (t.population <= 50000 ? 3 : 4))));
    sig = sig * 2 + (under_pressure(t) ? 1u : 0u);
    sig = sig * 2 + (w.cal.year >= 1990 ? 1u : 0u); // (from 1990 the estates come down)
    sig = sig * 2 + (w.cal.year >= kNewestLayerYear ? 1u : 0u); // (from 2035 the newest layer renews sooner)
    for (const StopPoint& p : l.stops) sig = sig * 1000003u + static_cast<u64>(hash3(static_cast<u32>(p.x), static_cast<u32>(p.y), (p.guide ? 4u : 0u) + (p.good ? 2u : 0u) + (p.active ? 1u : 0u)));
    const int slot = step == Step::Densify ? 0 : (step == Step::Renew ? 1 : 2);
    if (l.renewal_sig[slot] == sig) return l.renewal[slot];
    std::vector<Anchor>& out = l.renewal[slot];
    out.clear();
    l.renewal_sig[slot] = sig;
    for (const HouseInfo& hi : l.info) {
        if (!hi.alive || hi.keep || hi.age < 25) continue;
        for (i32 y = max_of(hi.y0, max_of(l.y0, t.cy - r)); y <= min_of(hi.y1, min_of(l.y1, t.cy + r)); ++y)
            for (i32 x = max_of(hi.x0, max_of(l.x0, t.cx - r)); x <= min_of(hi.x1, min_of(l.x1, t.cx + r)); ++x) {
                const std::size_t i = l.at(x, y);
                if (l.spot[i] >= kSpotStreet || l.house[i] == 0) continue;
                const i32 d = max_of(abs_of(x - t.cx), abs_of(y - t.cy));
                const u8 maxc = max_class_at(t, l, x, y);
                i32 key = 0;
                if (step == Step::Densify) {
                    if (maxc < hi.cls + (under_pressure(t) ? 1 : 2)) continue;
                    key = -100 * (maxc - hi.cls) + d;
                } else if (step == Step::Renew) {
                    // An outdated building of 50 (25 from 2035); or, from 1990, a post-war estate block of 35.
                    const MapObject* ob = m.objects.get(hi.object);
                    const bool estate = ob != nullptr && estate_block(w.content->objects[ob->type]) && w.cal.year >= 1990 && hi.age >= 35;
                    if (!estate && (!hi.outdated || hi.age < renew_age(w.cal.year))) continue;
                    key = -hi.age * 4 + d;
                } else {
                    if (hi.cls > maxc) key = -1000 * (hi.cls - maxc) - d;
                    else if (hi.outdated && hi.age >= 30) key = -d;
                    else continue;
                }
                const int e = front_edge(m, l, x, y, false);
                if (e >= 0) out.push_back(Anchor{key, x, y, e});
            }
    }
    std::sort(out.begin(), out.end(), anchor_before);
    return out;
}

// One step: find a place and start a site there. Returns false when it found none.
bool town_step(World& w, u32 slot, Step step) {
    Town& t = w.towns.at(slot);
    const u32 tid = w.towns.id_at(slot);
    const Land& l = town_land_cached(w, t, tid);
    if (l.w == 0) return false;
    std::vector<Anchor> anchors = anchors_for(w, t, l, step);
    // Growth goes on from where it last built (the gaps nearer in were tried and are too small
    // for anything built now); in January it looks from the centre again.
    if (step == Step::Grow && t.grow_from > 0) {
        std::size_t q = 0; // the station quarter's plots stay in front
        while (q < anchors.size() && anchors[q].key < 0) ++q;
        std::size_t k = q;
        while (k < anchors.size() && anchors[k].key < t.grow_from) ++k;
        if (k < anchors.size()) anchors.erase(anchors.begin() + static_cast<std::ptrdiff_t>(q), anchors.begin() + static_cast<std::ptrdiff_t>(k));
    }
    if (anchors.empty()) return false;
    const u32 key = hash3(static_cast<u32>(w.seed), w.tick, pool_index(tid) * 4u + static_cast<u32>(step));
    const Content& c = *w.content;
    // What is built now, by class.
    std::vector<u16> by_class[7];
    for (std::size_t i = 0; i < c.objects.size(); ++i) {
        const ObjectType& ot = c.objects[i];
        if (ot.height_class == 0 || ot.height_class > 6 || !ot.built_in(w.cal.year) || ot.category != ObjCategory::Building || ot.fp_w == 0) continue;
        by_class[ot.height_class].push_back(static_cast<u16>(i));
    }
    const u32 pick = min_of<u32>(static_cast<u32>(kGrowPlots), static_cast<u32>(anchors.size()));
    const u32 first = key % pick;
    // From one of the best few, on down the list until something fits (the nearest gaps may be
    // too small for anything built now).
    const u32 tries = min_of<u32>(256, static_cast<u32>(anchors.size()));
    bool counted = false;
    std::map<u32, u32> limited; // the types with a per-town limit: how many it has
    // Variety and room for the tall buildings: an estate's block or a tower keeps a tile of lawn
    // from any other of them (no rows); no building of class 3 and up touches one of its own model;
    // and no model is more than four in ten of the tall buildings round it (25 by 25 tiles).
    const auto type_at = [&](u32 h) -> i32 {
        const MapObject* ob = w.map.objects.get(l.info[h].object);
        return ob != nullptr ? static_cast<i32>(ob->type) : -1;
    };
    struct Tall3 {
        i32 x0, y0;
        u32 type;
    };
    std::vector<Tall3> tall3;
    bool tall3_ready = false;
    const auto varied = [&](const ObjectType& ot, u16 ti, const Fit& f, const Anchor& at) {
        for (i32 y = f.y0 - 1; y <= f.y1 + 1; ++y)
            for (i32 x = f.x0 - 1; x <= f.x1 + 1; ++x) {
                if (!l.in(x, y) || (x >= f.x0 && x <= f.x1 && y >= f.y0 && y <= f.y1)) continue;
                const std::size_t i = l.at(x, y);
                if (l.spot[i] == kSpotSite) { // a building going up: what it will be
                    if (set_piece(ot)) return false;
                    for (const Site& st : t.sites)
                        if (x >= st.x0 && x <= st.x1 && y >= st.y0 && y <= st.y1 && st.type == ti) return false;
                }
                if (l.house[i] == 0) continue;
                const u32 h = l.house[i] - 1;
                if (std::find(f.olds.begin(), f.olds.end(), h) != f.olds.end()) continue;
                const i32 tp = type_at(h);
                if (tp < 0) continue;
                if (tp == static_cast<i32>(ti)) return false;
                if (set_piece(ot) && set_piece(c.objects[static_cast<std::size_t>(tp)])) return false;
            }
        u32 same = 0;
        u32 all = 0;
        if (!tall3_ready) { // the town's buildings of class 3 and up, once a step (it read every building for every plot tried)
            tall3_ready = true;
            for (const HouseInfo& hi : l.info) {
                if (!hi.alive || hi.cls < 3) continue;
                const MapObject* ob = w.map.objects.get(hi.object);
                if (ob != nullptr) tall3.push_back(Tall3{hi.x0, hi.y0, ob->type});
            }
        }
        for (const Tall3& tb : tall3) {
            if (abs_of(tb.x0 - at.x) > 12 || abs_of(tb.y0 - at.y) > 12) continue;
            ++all;
            same += tb.type == ti ? 1u : 0u;
        }
        return same < 4 || same * 10 <= all * 4;
    };
    // The tall buildings standing and going up (class 4 and up): no model within kTallApartTiles
    // (about 400 m) of another of its own, where another model fits.
    struct Tall {
        u16 type;
        i32 x, y;
    };
    std::vector<Tall> talls;
    bool talls_ready = false;
    const auto near_same = [&](u16 ti, const Anchor& at, i32 apart) {
        if (!talls_ready) {
            talls_ready = true;
            for (const HouseInfo& hi : l.info) {
                if (!hi.alive || hi.cls < 4) continue;
                if (const MapObject* ob = w.map.objects.get(hi.object); ob != nullptr) talls.push_back(Tall{ob->type, (hi.x0 + hi.x1) / 2, (hi.y0 + hi.y1) / 2});
            }
            for (const Site& st : t.sites)
                if (st.type != kSiteNoType && c.objects[st.type].height_class >= 4) talls.push_back(Tall{st.type, (st.x0 + st.x1) / 2, (st.y0 + st.y1) / 2});
        }
        for (const Tall& tl : talls)
            if (tl.type == ti && max_of(abs_of(tl.x - at.x), abs_of(tl.y - at.y)) <= apart) return true;
        return false;
    };
    for (u32 n = 0; n < tries; ++n) {
        const Anchor& a = anchors[(first + n) % anchors.size()];
        const u8 spot = spot_of(l, a.x, a.y);
        const u8 maxc = max_class_at(t, l, a.x, a.y);
        u8 cls_hi = maxc;
        u8 cls_lo = 1;
        i32 old_cls = 0;
        if (step != Step::Grow) {
            if (l.house[l.at(a.x, a.y)] == 0) continue; // (gone since the list was made)
            old_cls = l.info[l.house[l.at(a.x, a.y)] - 1].cls;
        }
        if (step == Step::Grow) {
            // Mostly the tallest it may build, now and then a step or two lower: a mixed street.
            const u32 roll = hash3(key, n, 7) % 10;
            cls_hi = static_cast<u8>(max_of<i32>(1, maxc - (roll < 5 ? 0 : (roll < 8 ? 1 : 2))));
        } else if (step == Step::Densify) {
            cls_lo = static_cast<u8>(old_cls + 1);
        } else if (step == Step::Renew) {
            cls_lo = static_cast<u8>(max_of<i32>(1, min_of<i32>(old_cls, maxc)));
        } else {
            cls_hi = static_cast<u8>(min_of<i32>(maxc, max_of<i32>(1, old_cls - 1)));
        }
        // The plan's station quarter is held for the tall buildings (yards and sidings until then).
        if (spot == kPlotStationQuarter && (l.spot[l.at(a.x, a.y)] & kSpotPlanned) != 0) cls_lo = max_of<u8>(cls_lo, 4);
        // What faces the street here: a main road or an arterial (for a garage, a car park)?
        bool main_road = spot == kPlotStationQuarter;
        if (const i32 rx = a.x + kEdgeDx[a.e], ry = a.y + kEdgeDy[a.e]; w.map.has_tile(rx, ry)) main_road = main_road || road_class(w.map.tile(rx, ry).road) >= kRoadMain;
        // Tall models are kept apart always. Where the plan's station quarter holds a plot for the tall
        // classes and none fits without repeating a model nearby, a class 3 block goes there instead.
        bool held = false; // a tall model was passed over for one of its own nearby
        for (int pass = 0; pass < 2; ++pass)
        for (i32 cls = pass == 0 ? cls_hi : min_of<i32>(cls_lo - 1, 3); cls >= (pass == 0 ? cls_lo : 3); --cls)
        for (int apart = 0; apart < (cls >= 4 ? 2 : 1); ++apart) { // 400 m apart; else, in this class, 200 m
            if (pass == 1 && (step != Step::Grow || cls_lo <= 3 || !held)) break;
            std::vector<u16> types;
            for (const u16 i : by_class[cls]) {
                const ObjectType& cand = c.objects[i];
                if (!suits_spot(cand, spot) || (cand.main_road && !main_road)) continue;
                if (cls >= 4 && near_same(i, a, apart == 0 ? kTallApartTiles : kTallNearTiles)) {
                    held = held || apart == 1;
                    continue;
                }
                if (cls >= 4 && apart == 1 && !near_same(i, a, kTallApartTiles)) continue; // (tried the first time)
                if (cand.per_people != 0) { // at most one for every so many people
                    if (!counted) { // (counted once a step: the types with a limit, standing or going up)
                        counted = true;
                        for (const House& h : t.houses)
                            if (const MapObject* o = w.map.objects.get(h.object); o != nullptr && c.objects[o->type].per_people != 0) ++limited[o->type];
                        for (const Site& st : t.sites)
                            if (st.type != kSiteNoType && c.objects[st.type].per_people != 0) ++limited[st.type];
                    }
                    const auto it = limited.find(i);
                    if ((it == limited.end() ? 0u : it->second) >= t.population / cand.per_people) continue;
                }
                types.push_back(i);
            }
            if (types.empty()) continue;
            const u32 tk = hash3(key, n, static_cast<u32>(cls));
            for (std::size_t k = 0; k < types.size(); ++k) {
                const u16 ti = types[(tk + k) % types.size()];
                const ObjectType& ot = c.objects[ti];
                const bool may_turn = modern_block(ot) && ot.fp_w != ot.fp_h;
                for (int o = 0; o < 2 * ot.fp_w; ++o) {
                    // Along the street, or (an estate's oblong block) turned, its end to the street:
                    // the estates are staggered and turned, not rows.
                    const bool turned = may_turn && ((o + static_cast<int>(tk >> 3)) & 1) != 0;
                    if (!may_turn && o >= ot.fp_w) break;
                    const int width = turned ? ot.fp_h : ot.fp_w;
                    const int off = static_cast<int>((tk / 7 + static_cast<u32>(o / (may_turn ? 2 : 1))) % static_cast<u32>(width));
                    Fit f;
                    if (!try_fit(w, l, ot, a.x, a.y, a.e, off, step != Step::Grow, f, turned)) continue;
                    if (cls >= 4) { // measured from where it would stand, not only from the plot's road edge
                        const Anchor mid{0, (f.x0 + f.x1) / 2, (f.y0 + f.y1) / 2, a.e};
                        if (near_same(ti, mid, apart == 0 ? kTallApartTiles : kTallNearTiles)) continue;
                    }
                    if (ot.height_class >= 3 && !varied(ot, ti, f, a)) continue;
                    const i32 people = ot.population;
                    if (step == Step::Densify && people < f.old_people + max_of(4, f.old_people / 4) && ot.per_people == 0) continue; // (an amenity: its limit decides)
                    if (ot.per_people != 0 && f.old_people > 4 * ot.fp_w * ot.fp_h) continue; // an amenity takes only thinly built land
                    if (step == Step::Renew && (!f.all_outdated || (people * 4 < f.old_people * 3 && ot.per_people == 0))) continue; // (an amenity may take fewer people's place)
                    if (step == Step::Decline && people >= f.old_people) continue;
                    if (step != Step::Grow && f.olds.empty()) continue;
                    if (step == Step::Grow && a.key >= 0) w.towns.at(slot).grow_from = static_cast<u16>(max_of<i32>(0, a.key - 2));
                    start_site(w, slot, f, ti, static_cast<u8>((a.e + (turned ? 1 : 0)) & 3));
                    return true;
                }
            }
        }
        // A post-war estate block of 35 years from 1990 on: cleared (now and then) when nothing
        // replaces it whole; the land is built again by the era's growth.
        if (step == Step::Renew && l.house[l.at(a.x, a.y)] != 0) {
            const u32 h = l.house[l.at(a.x, a.y)] - 1;
            const HouseInfo& hi = l.info[h];
            const MapObject* ob = w.map.objects.get(hi.object);
            if (ob != nullptr && estate_block(c.objects[ob->type]) && w.cal.year >= 1990 && hi.age >= 35 && hash3(static_cast<u32>(w.seed), hi.object, static_cast<u32>(w.cal.year)) % 16 == 0) {
                Fit f;
                f.x0 = hi.x0;
                f.y0 = hi.y0;
                f.x1 = hi.x1;
                f.y1 = hi.y1;
                f.olds.push_back(h);
                f.objects.push_back(hi.object);
                start_site(w, slot, f, kSiteNoType, 0);
                return true;
            }
        }
        if (step == Step::Decline) {
            // Nothing smaller fits: the building is cleared and the land left.
            const u32 h = l.house[l.at(a.x, a.y)] - 1;
            const HouseInfo& hi = l.info[h];
            Fit f;
            f.x0 = hi.x0;
            f.y0 = hi.y0;
            f.x1 = hi.x1;
            f.y1 = hi.y1;
            f.olds.push_back(h);
            f.objects.push_back(hi.object);
            start_site(w, slot, f, kSiteNoType, 0);
            return true;
        }
    }
    return false;
}

// A new street: a road tile beside one of the town's roads, onto open land, near the centre.
bool extend_street(World& w, u32 slot) {
    const Map& m = w.map; // the search reads; the street is written through w.map
    Town& t = w.towns.at(slot);
    const u32 tid = w.towns.id_at(slot);
    const Land& l = town_land_cached(w, t, tid);
    if (l.w == 0 || !l.has_roads) return false;
    struct Cand {
        i32 key, x, y;
        int e;
        bool join; // the street meets another's dead end beyond this tile, head on: the one tile joins them
    };
    std::vector<Cand> cands;
    const i32 r = l.r + 2;
    const i32 xa = max_of(l.x0 + 1, t.cx - r), xb = min_of(l.x1 - 1, t.cx + r);
    const i32 ya = max_of(l.y0 + 1, t.cy - r), yb = min_of(l.y1 - 1, t.cy + r);
    const auto scan = [&](i32 x, i32 y) {
        {
            const Tile& from = m.tile(x, y);
            if (from.road == 0 || from.track != 0 || from.station != 0 || (from.flags & kTileRoadDeck) != 0) return; // a stop's road and a bridge stay straight
            if (road_class(from.road) == kRoadMotorway) return; // a motorway has no side streets (docs/core/api.md 24.6)
            for (int e = 0; e < 4; ++e) {
                if ((from.flags & kTilePylon) != 0 && !road_takes_pylon(static_cast<u16>(from.road | (1u << e)))) continue; // a guideway pylon on its verge
                const i32 nx = x + kEdgeDx[e];
                const i32 ny = y + kEdgeDy[e];
                const i32 bx = nx + kEdgeDx[e];
                const i32 by = ny + kEdgeDy[e];
                if (!l.in(bx, by) || !l.in(nx, ny)) continue;
                const u8 spot = l.spot[l.at(nx, ny)];
                if (spot == kSpotNoBuild || spot == kSpotSite || (spot < kSpotStreet && (spot & 0x3Fu) == kPlotIndustry) || l.house[l.at(nx, ny)] != 0 || !town_free_tile(m, nx, ny)) continue;
                if (m.tile_high(nx, ny) - m.tile_low(nx, ny) > 1) continue;
                const bool straight = (road_edges(from.road) & (1u << opposite_edge(static_cast<Edge>(e)))) != 0;
                // A street that meets another's dead end head on, one tile apart, joins it (the working notes: two dead
                // ends back to back across one empty tile, the street broken in two, 32 times on a 2030 region): the rule
                // below kept every street a tile short of other road, so neither could ever take the tile between.
                const Tile& beyond = m.tile(bx, by);
                const bool join = straight && road_arm_count(from.road) == 1 && beyond.road != 0 && road_arm_count(beyond.road) == 1 &&
                                  road_first_arm(beyond.road & 0xFu) == e && road_class(beyond.road) != kRoadMotorway && beyond.track == 0 &&
                                  beyond.station == 0 && (beyond.flags & kTileRoadDeck) == 0;
                if (join) {
                    const i32 d = max_of(abs_of(nx - t.cx), abs_of(ny - t.cy));
                    cands.push_back(Cand{d * 2 - 1000000, nx, ny, e, true});
                    continue;
                }
                if (town_road_at(m.tile(bx, by))) continue;
                // Not alongside another street: a street going on keeps a tile clear on each side,
                // a new side street three (room for a building each side, back to back).
                const int s1 = (e + 1) & 3;
                const int s2 = (e + 3) & 3;
                bool crowded = false;
                for (int k = 1; k <= (straight ? 1 : 3) && !crowded; ++k)
                    for (const int sd : {s1, s2}) {
                        const i32 sx = nx + k * kEdgeDx[sd];
                        const i32 sy = ny + k * kEdgeDy[sd];
                        crowded = crowded || (m.has_tile(sx, sy) && town_road_at(m.tile(sx, sy)));
                    }
                if (crowded) continue;
                // And it must have land to build on: open three tiles deep on one side at least.
                bool plots = false;
                for (const int sd : {s1, s2}) {
                    bool open = true;
                    for (int k = 1; k <= 3 && open; ++k) {
                        const i32 sx = nx + k * kEdgeDx[sd];
                        const i32 sy = ny + k * kEdgeDy[sd];
                        open = l.in(sx, sy) && l.spot[l.at(sx, sy)] < kSpotStreet && (l.spot[l.at(sx, sy)] & 0x3Fu) != kPlotIndustry && l.house[l.at(sx, sy)] == 0 &&
                               town_free_tile(m, sx, sy);
                    }
                    plots = plots || open;
                }
                if (!plots) continue;
                const i32 d = max_of(abs_of(nx - t.cx), abs_of(ny - t.cy));
                cands.push_back(Cand{d * 2 + (straight ? 0 : 1), nx, ny, e, false});
            }
        }
    };
    // Ring by ring from the centre (a street tile at ring D gives places at D - 1 .. D + 1): once six
    // places nearer than ring D - 1 are found, nothing further out can be among the best six, so the
    // rest of the town is not read (the choice is the same as reading all of it).
    for (i32 ring = 0; ring <= r; ++ring) {
        for (i32 y = t.cy - ring; y <= t.cy + ring; ++y) {
            if (y < ya || y > yb) continue;
            const bool edge_row = y == t.cy - ring || y == t.cy + ring;
            for (i32 x = t.cx - ring; x <= t.cx + ring; x += edge_row || ring == 0 ? 1 : 2 * ring) {
                if (x < xa || x > xb) continue;
                scan(x, y);
            }
        }
        if (ring >= 1) {
            u32 done = 0;
            for (const Cand& c : cands) done += c.key <= 2 * (ring - 1) + 1 ? 1u : 0u;
            if (done >= 6) break;
        }
    }
    // Night 5 (docs/mechanics/14 section 9): a street that would make a paved square, two touching junctions or a bend
    // at a junction is not grown.
    cands.erase(std::remove_if(cands.begin(), cands.end(),
                               [&](const Cand& c) {
                                   const int bk = opposite_edge(static_cast<Edge>(c.e));
                                   const i32 fx = c.x + kEdgeDx[bk], fy = c.y + kEdgeDy[bk], bx = c.x + kEdgeDx[c.e], by = c.y + kEdgeDy[c.e];
                                   const auto after = [&](i32 qx, i32 qy) -> u16 {
                                       if (!m.has_tile(qx, qy)) return 0;
                                       const u16 r = m.tile(qx, qy).road;
                                       if (qx == c.x && qy == c.y) return make_road(kRoadStreet, (1 << bk) | (c.join ? 1 << c.e : 0), kSurfaceTarmac);
                                       if (qx == fx && qy == fy) return static_cast<u16>(r | (1u << c.e));
                                       if (c.join && qx == bx && qy == by) return static_cast<u16>(r | (1u << bk));
                                       return r;
                                   };
                                   return road_layout_at(after, c.x, c.y) != RoadLayout::Ok || road_layout_at(after, fx, fy) != RoadLayout::Ok ||
                                          (c.join && road_layout_at(after, bx, by) != RoadLayout::Ok);
                               }),
                cands.end());
    if (cands.empty()) return false;
    std::sort(cands.begin(), cands.end(), [](const Cand& a, const Cand& b) { return a.key != b.key ? a.key < b.key : (a.y != b.y ? a.y < b.y : (a.x != b.x ? a.x < b.x : a.e < b.e)); });
    // A join goes first (the nearest); otherwise one of the best six.
    const Cand& p = cands[0].join ? cands[0] : cands[hash3(static_cast<u32>(w.seed), w.tick, pool_index(tid) + 99u) % min_of<u32>(6, static_cast<u32>(cands.size()))];
    const int back = opposite_edge(static_cast<Edge>(p.e));
    Tile& nt = w.map.tile(p.x, p.y);
    nt.forest_type = 0;
    nt.forest_density = 0;
    nt.road = make_road(kRoadStreet, (1 << back) | (p.join ? 1 << p.e : 0), era_surface(w, kRoadStreet, true));
    Tile& ft = w.map.tile(p.x + kEdgeDx[back], p.y + kEdgeDy[back]);
    ft.road = static_cast<u16>(ft.road | (1u << p.e));
    if (p.join) {
        Tile& bt = w.map.tile(p.x + kEdgeDx[p.e], p.y + kEdgeDy[p.e]);
        bt.road = static_cast<u16>(bt.road | (1u << back));
    }
    world_event(w, EventType::RoadOpened, tid, w.map.tile_index(p.x, p.y));
    road_vehicles_on_road_change(w, true); // big road curves that apply now, vehicles' plans (docs/core/api.md 24)
    yards_in(w, p.x - kYardReach - 1, p.y - kYardReach - 1, p.x + kYardReach + 1, p.y + kYardReach + 1, true);
    towns_changed(w, min_of(p.x - 1, p.x + kEdgeDx[back]), min_of(p.y - 1, p.y + kEdgeDy[back]), max_of(p.x + 1, p.x + kEdgeDx[back]), max_of(p.y + 1, p.y + kEdgeDy[back]),
                  kNoId, kNoId);
    return true;
}

// The roads of its plan whose time has come (Town::plan_roads, in its order): when it reaches
// their population, or sooner when it has no room left. Returns whether it opened any.
bool open_plan_roads(World& w, u32 slot, bool need_room) {
    const Map& m = w.map; // reads; the roads opened are written through w.map
    Town& t = w.towns.at(slot);
    const u32 tid = w.towns.id_at(slot);
    u32 budget = need_room ? 4 : 8 + static_cast<u32>(t.plan_roads.size()) / 50;
    bool changed = false;
    std::vector<u32> clear; // buildings in the way (indices into Town::houses)
    const Land& l = town_land_cached(w, t, tid);
    for (PlanRoad& p : t.plan_roads) {
        if (budget == 0) break;
        if (p.opened || (p.opens_at > t.population && !need_room) || !m.has_tile(p.x, p.y)) continue;
        const Tile& tile = m.tile(p.x, p.y);
        if (tile.station != 0 || tile.depot != 0 || tile.ground == static_cast<u8>(Ground::Water) || road_class(tile.road) == kRoadMotorway) continue;
        if ((tile.flags & kTileBlocked) != 0) {
            // A building in the way goes first (the era bible 6.1, rule 4), unless it is a survivor.
            if (l.in(p.x, p.y) && l.house[l.at(p.x, p.y)] != 0 && !l.info[l.house[l.at(p.x, p.y)] - 1].keep) clear.push_back(l.house[l.at(p.x, p.y)] - 1);
            continue;
        }
        if (tile.track == 0 && (tile.formation != kFormNone || tile.bridge != kAxisNone || m.under_curve(m.tile_index(p.x, p.y)))) continue; // (nor across a big curve's line)
        // It joins the roads beside it that its plan joins it to (a crossing stays straight).
        u8 edges = road_edges(tile.road);
        for (int e = 0; e < 4; ++e) {
            if ((road_edges(p.road) & (1u << e)) == 0) continue;
            const i32 nx = p.x + kEdgeDx[e];
            const i32 ny = p.y + kEdgeDy[e];
            if (!m.has_tile(nx, ny) || m.tile(nx, ny).road == 0 || road_class(m.tile(nx, ny).road) == kRoadMotorway) continue;
            const Tile& nb = m.tile(nx, ny);
            const u16 joined = static_cast<u16>(nb.road | (1u << opposite_edge(static_cast<Edge>(e))));
            if ((nb.station != 0 || (nb.flags & kTileRoadDeck) != 0) && joined != nb.road) continue; // a stop's road and a bridge stay straight (docs/core/api.md 20)
            if (road_track_compatible(joined, nb.track) && ((nb.flags & kTilePylon) == 0 || road_takes_pylon(joined))) edges = static_cast<u8>(edges | (1u << e));
        }
        const u8 cls = road_class(p.road);
        const u16 road = make_road(cls, edges, max_of<u8>(road_surface(p.road), era_surface(w, cls, true)));
        if (!road_track_compatible(road, tile.track)) continue;
        { // night 5: the layout rules (docs/mechanics/14 section 9); a planned street that would break them is given up
            const auto after = [&](i32 qx, i32 qy) -> u16 {
                if (!m.has_tile(qx, qy)) return 0;
                if (qx == p.x && qy == p.y) return road;
                const u16 r = m.tile(qx, qy).road;
                for (int e = 0; e < 4; ++e)
                    if ((edges & (1u << e)) != 0 && qx == p.x + kEdgeDx[e] && qy == p.y + kEdgeDy[e]) return static_cast<u16>(r | (1u << opposite_edge(static_cast<Edge>(e))));
                return r;
            };
            bool fits = road_layout_at(after, p.x, p.y) == RoadLayout::Ok;
            for (int e = 0; e < 4 && fits; ++e)
                if ((edges & (1u << e)) != 0) fits = road_layout_at(after, p.x + kEdgeDx[e], p.y + kEdgeDy[e]) == RoadLayout::Ok;
            if (!fits) {
                p.opened = true;
                continue;
            }
        }
        for (int e = 0; e < 4; ++e) {
            if ((edges & (1u << e)) == 0) continue;
            Tile& nb = w.map.tile(p.x + kEdgeDx[e], p.y + kEdgeDy[e]);
            nb.road = static_cast<u16>(nb.road | (1u << opposite_edge(static_cast<Edge>(e))));
        }
        Tile& open = w.map.tile(p.x, p.y);
        open.forest_type = 0;
        open.forest_density = 0;
        open.road = road;
        p.opened = true;
        --budget;
        changed = true;
        world_event(w, EventType::RoadOpened, tid, m.tile_index(p.x, p.y));
        road_vehicles_on_road_change(w, true); // big road curves that apply now, vehicles' plans (docs/core/api.md 24)
        towns_changed(w, p.x - 1, p.y - 1, p.x + 1, p.y + 1, kNoId, kNoId); // the road and its neighbours' edges
        yards_in(w, p.x - kYardReach, p.y - kYardReach, p.x + kYardReach, p.y + kYardReach, true);
    }
    if (!clear.empty()) {
        // In the order of their map objects (the picture's own order is no order).
        std::sort(clear.begin(), clear.end(), [&](u32 a, u32 b) { return l.info[a].object < l.info[b].object; });
        clear.erase(std::unique(clear.begin(), clear.end()), clear.end());
        std::vector<Fit> fits;
        for (const u32 h : clear) {
            const HouseInfo& hi = l.info[h];
            Fit f;
            f.x0 = hi.x0;
            f.y0 = hi.y0;
            f.x1 = hi.x1;
            f.y1 = hi.y1;
            f.olds.push_back(h);
            f.objects.push_back(hi.object);
            fits.push_back(f);
        }
        for (const Fit& f : fits) start_site(w, slot, f, kSiteNoType, 0);
    }
    return changed;
}

const u8* road_lowest(World& w, i32 cx, i32 cy);

// Roads renew before buildings: from the centre out, a few streets a month.
void pave_roads(World& w, u32 slot) {
    const Map& m = w.map;
    u8 want_of[8];
    for (u8 c = 0; c < 8; ++c) want_of[c] = era_surface(w, c, true);
    const Town& t = w.towns.at(slot);
    const i32 r = town_radius_of(t) + 8;
    struct Due {
        i32 d;
        u32 tile;
        u8 surface;
    };
    std::vector<Due> due;
    u32 roads = 0;
    const i32 x0 = max_of(0, t.cx - r), x1 = min_of(m.width() - 1, t.cx + r), y0 = max_of(0, t.cy - r), y1 = min_of(m.height() - 1, t.cy + r);
    if (x0 > x1 || y0 > y1) return;
    // By tile chunk: a chunk wholly inside with nothing due is counted from road_lowest's cache, not read
    // (a big town's square is some 170,000 tiles; the month took 4 ms on the 32 km region).
    for (i32 cy = y0 / kMapChunk; cy <= y1 / kMapChunk; ++cy)
        for (i32 cx = x0 / kMapChunk; cx <= x1 / kMapChunk; ++cx) {
            const i32 tx0 = cx * kMapChunk, ty0 = cy * kMapChunk;
            const i32 tx1 = min_of(m.width(), tx0 + kMapChunk) - 1, ty1 = min_of(m.height(), ty0 + kMapChunk) - 1;
            if (tx0 >= x0 && tx1 <= x1 && ty0 >= y0 && ty1 <= y1) {
                const u8* lowest = road_lowest(w, cx, cy);
                bool any = false;
                for (int k = 0; k < 8 && !any; ++k) any = lowest[k] != 0xFF && lowest[k] < want_of[k];
                if (!any) {
                    roads += w.road_surface_cache.roads[static_cast<std::size_t>(cy) * static_cast<std::size_t>(m.chunks_x()) + static_cast<std::size_t>(cx)];
                    continue;
                }
            }
            for (i32 y = max_of(y0, ty0); y <= min_of(y1, ty1); ++y)
                for (i32 x = max_of(x0, tx0); x <= min_of(x1, tx1); ++x) {
                    const Tile& tile = m.tile(x, y);
                    if (tile.road == 0) continue;
                    ++roads;
                    const u8 want = want_of[road_class(tile.road)];
                    if (road_surface(tile.road) < want) due.push_back(Due{max_of(abs_of(x - t.cx), abs_of(y - t.cy)), m.tile_index(x, y), want});
                }
        }
    if (due.empty()) return;
    std::sort(due.begin(), due.end(), [](const Due& a, const Due& b) { return a.d != b.d ? a.d < b.d : a.tile < b.tile; });
    const std::size_t n = min_of<std::size_t>(due.size(), 6 + roads / 30);
    for (std::size_t i = 0; i < n; ++i) {
        Tile& tile = w.map.tile_at(due[i].tile);
        tile.road = make_road(road_class(tile.road), road_edges(tile.road), due[i].surface);
    }
    towns_changed(w, 0, 0, -1, -1, kNoId, kNoId); // surfaces: no picture shows them
}

// The lowest road surface of each class in tile chunk ci, kept until the chunk is written.
const u8* road_lowest(World& w, i32 cx, i32 cy) {
    const Map& m = w.map;
    World::RoadSurfaceCache& rc = w.road_surface_cache;
    const std::size_t nchunks = static_cast<std::size_t>(m.chunks_x()) * static_cast<std::size_t>(m.chunks_y());
    if (rc.version.size() != nchunks) {
        rc.version.assign(nchunks, 0);
        rc.lowest.assign(nchunks * 8, 0xFF);
        rc.roads.assign(nchunks, 0);
    }
    const std::size_t ci = static_cast<std::size_t>(cy) * static_cast<std::size_t>(m.chunks_x()) + static_cast<std::size_t>(cx);
    u8* lowest = &rc.lowest[ci * 8];
    if (rc.version[ci] != m.chunk_version(cx, cy) + 1) {
        for (int k = 0; k < 8; ++k) lowest[k] = 0xFF;
        u32 roads = 0;
        const i32 x1 = min_of(m.width(), (cx + 1) * kMapChunk), y1 = min_of(m.height(), (cy + 1) * kMapChunk);
        for (i32 y = cy * kMapChunk; y < y1; ++y)
            for (i32 x = cx * kMapChunk; x < x1; ++x) {
                const u16 road = m.tile(x, y).road;
                if (road == 0) continue;
                ++roads;
                lowest[road_class(road)] = min_of(lowest[road_class(road)], road_surface(road));
            }
        rc.roads[ci] = roads;
        rc.version[ci] = m.chunk_version(cx, cy) + 1;
    }
    return lowest;
}

// Once a year: the roads out in the country, all at once (nobody watches them change).
void pave_country(World& w) {
    const Map& m = w.map; // read through a const map: only the tiles paved are written (and their chunks copied)
    u8 want[8];
    for (u8 c = 0; c < 8; ++c) want[c] = era_surface(w, c, false);
    bool changed = false;
    // By tile chunk (road_lowest): a year's end reads only chunks that may need paving (docs/core/api.md 21.5).
    for (i32 cy = 0; cy < m.chunks_y(); ++cy)
        for (i32 cx = 0; cx < m.chunks_x(); ++cx) {
            const u8* lowest = road_lowest(w, cx, cy);
            const i32 x1 = min_of(m.width(), (cx + 1) * kMapChunk), y1 = min_of(m.height(), (cy + 1) * kMapChunk);
            bool due = false;
            for (int k = 0; k < 8 && !due; ++k) due = lowest[k] != 0xFF && lowest[k] < want[k];
            if (!due) continue;
            for (i32 y = cy * kMapChunk; y < y1; ++y)
                for (i32 x = cx * kMapChunk; x < x1; ++x) {
                    const u16 road = m.tile(x, y).road;
                    if (road == 0 || road_surface(road) >= want[road_class(road)]) continue;
                    w.map.tile(x, y).road = make_road(road_class(road), road_edges(road), want[road_class(road)]);
                    changed = true;
                }
        }
    if (changed) towns_changed(w, 0, 0, -1, -1, kNoId, kNoId);
}

// The first time the calendar reaches a town: where it starts from, and the years of the
// buildings the map gave it (a year its type was built in, before now).
void town_begin(World& w, u32 slot) {
    Town& t = w.towns.at(slot);
    t.trend_base = max_of<u32>(t.population, 20);
    t.trend_q16 = static_cast<i32>(now_q16(w));
    t.fortune = 1000;
    for (House& h : t.houses) {
        if (h.built != 0) continue;
        const MapObject* o = w.map.objects.get(h.object);
        if (o == nullptr) continue;
        const ObjectType& ot = w.content->objects[o->type];
        const i32 year = w.cal.year;
        i32 hi = ot.year_to != 0 ? min_of<i32>(ot.year_to, year) : year;
        i32 lo = ot.year_from != 0 ? static_cast<i32>(ot.year_from) : year - 120;
        lo = max_of(lo, year - 150);
        if (lo > hi) lo = hi - 20;
        h.built = static_cast<i16>(lo + static_cast<i32>(hash3(static_cast<u32>(w.seed), h.object, 0xB17u) % static_cast<u32>(hi - lo + 1)));
    }
}

// The first tick of a calendar month: where the town is heading, and what it will do this month.
void town_month(World& w, u32 slot) {
    Town& t = w.towns.at(slot);
    const i32 natural = w.tier_rules() != nullptr ? w.tier_rules()->natural_service : kNaturalService;
    // Fortune follows service over a couple of years: up to three times the trend.
    const i32 want = clamp_of(1000 + 3 * (t.service - natural), 1000, 3000);
    const i32 gap = want - t.fortune;
    t.fortune += gap / 24 + (gap > 0 ? 1 : (gap < 0 ? -1 : 0));
    t.target = static_cast<u32>(static_cast<i64>(trend_population(w, t)) * t.fortune / 1000);
    open_plan_roads(w, slot, false);
    pave_roads(w, slot);
    if (under_pressure(t) && t.cal_month % 3 == 0) t.spread = static_cast<u16>(min_of(t.spread + 1, 30));
    t.streets_left = static_cast<u16>(2 + t.houses.size() / 200); // new streets follow the building, not ahead of it
    t.pressure = static_cast<u16>(t.pressure - (t.pressure + 7) / 8);
    if (t.cal_month % 12 == 0) t.grow_from = 0;
    u32 pending = 0;
    for (const Site& s : t.sites) pending += s.people;
    const i64 have = static_cast<i64>(t.population) + pending;
    const u32 houses = static_cast<u32>(t.houses.size());
    u32 grow = 0;
    if (have < t.target) grow = static_cast<u32>(min_of<i64>((t.target - have) / 12 + 1, 3 + houses / 30));
    // Renewal: about one building in a hundred a year, two and a half with the best service.
    // From 2035 twice that: the newest layer takes over from the 1990s and 2000s.
    t.budget = min_of(t.budget + static_cast<i32>(static_cast<i64>(houses) * t.fortune * (w.cal.year >= kNewestLayerYear ? 2 : 1) / 1200), 4000);
    t.renew_left = static_cast<u16>(min_of<u32>(static_cast<u32>(t.budget / 1000), 1 + houses / 50));
    t.budget -= 1000 * t.renew_left;
    t.decline_left = static_cast<u16>(have > static_cast<i64>(t.target) * 5 / 4 + 20 ? 1 + houses / 200 : 0);
    const u32 steps = min_of<u32>(grow + t.renew_left + t.decline_left, 60000);
    const u32 month = max_of<u32>(1, w.cal.den / 12);
    t.steps_left = static_cast<u16>(steps);
    t.step_every = static_cast<u16>(min_of<u32>(65535, steps > 0 ? max_of<u32>(1, month / (steps + 1)) : 0));
    t.step_wait = static_cast<u16>(t.step_every / 2);
}

void town_take_step(World& w, u32 slot) {
    Town& t = w.towns.at(slot);
    if (t.decline_left > 0) {
        --t.decline_left;
        town_step(w, slot, Step::Decline);
        return;
    }
    if (t.renew_left > 0) {
        --t.renew_left;
        town_step(w, slot, Step::Renew);
        return;
    }
    u32 pending = 0;
    for (const Site& s : t.sites) pending += s.people;
    if (static_cast<i64>(t.population) + pending >= t.target) return;
    // Densify where a station allows it (half the time; always when out of room), else grow onto
    // open land; else the other.
    const bool dense_first = under_pressure(t) || (t.population >= 2000 && (hash3(static_cast<u32>(w.seed), w.tick, w.towns.id_at(slot)) & 1u) != 0);
    if (dense_first && town_step(w, slot, Step::Densify)) return;
    if (town_step(w, slot, Step::Grow)) return;
    w.towns.at(slot).pressure = static_cast<u16>(min_of<u32>(w.towns.at(slot).pressure + 1u, 1000u));
    if (!dense_first && town_step(w, slot, Step::Densify)) return;
    // No room: the next roads of its plan, or a new street; a house by it next time.
    WB_TOWNS_PROBE_AT(4, 0);
    bool more = open_plan_roads(w, slot, true);
    if (!more && t.streets_left > 0 && extend_street(w, slot)) {
        more = true;
        --t.streets_left;
    }
    WB_TOWNS_PROBE_AT(5, 0);
    t.no_room = !more;
    if (t.no_room) t.pressure = static_cast<u16>(min_of<u32>(t.pressure + 8u, 1000u)); // no room at all: real pressure
    if (t.no_room) t.steps_left = static_cast<u16>(t.renew_left + t.decline_left); // no more tries this month
}

} // namespace towns_impl

void town_yards_all(World& w) { towns_impl::yards_in(w, 0, 0, w.map.width() - 1, w.map.height() - 1, false); }
u32 town_yards_settle(World& w) {
    const u32 before = w.map.objects.live_count();
    towns_impl::yards_in(w, 0, 0, w.map.width() - 1, w.map.height() - 1, true);
    return before - w.map.objects.live_count();
}
void town_yards_in(World& w, i32 x0, i32 y0, i32 x1, i32 y1) {
    towns_impl::yards_in(w, x0 - towns_impl::kYardReach, y0 - towns_impl::kYardReach, x1 + towns_impl::kYardReach, y1 + towns_impl::kYardReach, false);
}

void towns_warm_caches(World& w) {
    for (i32 cy = 0; cy < w.map.chunks_y(); ++cy)
        for (i32 cx = 0; cx < w.map.chunks_x(); ++cx) towns_impl::road_lowest(w, cx, cy);
}

constexpr u32 kTownMonthSpread = 32;

void towns_step(World& w) { towns_step(w, true); }

void towns_step(World& w, bool spread_months) {
    using namespace towns_impl;
    if (w.content == nullptr) return;
    const i32 month = cal_month_index(w);
    // The year's work (paving, the motorway plans) comes with the first town whose January begins: with the
    // months spread, only in the tick where no town is in the new month yet.
    bool paved = false;
    if (month % 12 == 0)
        for (u32 s = 0; s < w.towns.slot_count() && !paved; ++s) paved = w.towns.alive_at(s) && w.towns.at(s).cal_month == month;
    for (u32 s = 0; s < w.towns.slot_count(); ++s) {
        if (!w.towns.alive_at(s)) continue;
        Town& t = w.towns.at(s);
        // A town's month begins in one of the 32 ticks after the calendar's, by its slot: the towns' months
        // (their roads paved, their plans opened) are spread over a second instead of one tick (152 towns
        // in one tick took 6 ms on the 32 km region). A town's first month begins at once.
        if (t.cal_month != month && (t.cal_month < 0 || !spread_months || w.tick % kTownMonthSpread == s % kTownMonthSpread)) {
            if (t.cal_month < 0) town_begin(w, s);
            t.cal_month = month;
            if (w.cal.frozen) continue;
            if (month % 12 == 0 && !paved) {
                pave_country(w);
                motorway_plans_year(w); // the road authority's motorways whose year has come (docs/core/api.md 24.6)
            }
            if (!paved) trunk_roads_month(w); // and a trunk road between two big towns made arterial
            paved = true;
            town_month(w, s);
        }
        // Sites move on.
        for (std::size_t i = 0; i < t.sites.size();) {
            if (w.tick < t.sites[i].stage_to) {
                ++i;
                continue;
            }
            const u32 tid = w.towns.id_at(s);
            const Site was = t.sites[i];
            TownLandCache::Entry* kept = current_entry(w, tid);
            u32 built = kNoId;
            const bool done = advance_site(w, s, i, &built);
            Town& tt = w.towns.at(s);
            if (done) tt.sites.erase(tt.sites.begin() + static_cast<std::ptrdiff_t>(i));
            else ++i;
            // The yards round it: the new building's (and the field hedges inside go), or the gap it leaves.
            yards_in(w, was.x0 - kYardReach, was.y0 - kYardReach, was.x1 + kYardReach, was.y1 + kYardReach, true);
            // What changed in the towns' pictures of their land.
            if (was.stage == kSiteScaffold) { // the old buildings came down (their tiles stay closed)
                if (kept != nullptr) {
                    patch_demolished(kept->land, was.old);
                    kept->houses = tt.houses.size();
                }
                towns_changed(w, 0, 0, -1, -1, kNoId, kept != nullptr ? tid : kNoId);
            } else if (was.stage == kSiteFrame) { // the new building stands
                if (kept != nullptr) {
                    patch_completed(w, tt, kept->land, was, built);
                    kept->houses = tt.houses.size();
                    kept->sites = tt.sites.size();
                }
                towns_changed(w, 0, 0, -1, -1, kNoId, kept != nullptr ? tid : kNoId);
            } else if (done) { // cleared and left: the land opens again
                towns_changed(w, was.x0, was.y0, was.x1, was.y1, tid, kNoId);
            } else {
                towns_changed(w, 0, 0, -1, -1, kNoId, kNoId);
            }
        }
        Town& t2 = w.towns.at(s);
        if (t2.steps_left == 0) continue;
        if (t2.step_wait > 0) {
            --t2.step_wait;
            continue;
        }
        t2.step_wait = t2.step_every;
        --t2.steps_left;
        town_take_step(w, s);
    }
}

u32 town_trend_population(const World& w, const Town& t) { return towns_impl::trend_population(w, t); }

u32 site_finishes(const World& w, const Site& s) {
    using namespace towns_impl;
    u32 end = s.stage_to;
    const u32 day = ticks_per_day(w);
    for (u8 st = static_cast<u8>(s.stage + 1); st <= kSiteFrame; ++st) {
        if (st == kSiteFrame && s.type == kSiteNoType) break; // cleared and left
        end += stage_days(w, s, st) * day;
    }
    return end;
}

void advance_towns(World& w, i32 to_year, i32 service_per_mille) {
    using namespace towns_impl;
    if (w.content == nullptr || w.cal.year >= to_year) return;
    const u32 tick0 = w.tick;
    const u32 den0 = w.cal.den;
    const bool frozen0 = w.cal.frozen;
    // A fast calendar: two ticks a day. Every rule of 17.5 runs on calendar days and months.
    constexpr u32 kFastYear = 2 * kDaysPerYear;
    w.cal.num = static_cast<u32>(static_cast<u64>(w.cal.num) * kFastYear / max_of<u32>(1, den0));
    w.cal.den = kFastYear;
    w.cal.frozen = false;
    const i32 natural = w.tier_rules() != nullptr ? w.tier_rules()->natural_service : kNaturalService;
    const i32 service = service_per_mille < 0 ? natural : service_per_mille;
    // Each place's station ground (the middle of its plan's station quarter) is a station served
    // well, so the towers rise round it as the era bible's 6.2 has them; the player's first
    // station there finds them about it.
    w.towns_cache.p.reset();
    TownLandCache& cache = towns_cache_of(w);
    for (u32 s = 0; s < w.towns.slot_count(); ++s) {
        if (!w.towns.alive_at(s)) continue;
        for (const PlanArea& a : w.towns.at(s).plan_reserves)
            if (a.kind == kReserveStationQuarter) cache.assumed.push_back(StopPoint{(a.x0 + a.x1) / 2, (a.y0 + a.y1) / 2, true, true});
    }
    while (w.cal.year < to_year) {
        for (u32 s = 0; s < w.towns.slot_count(); ++s)
            if (w.towns.alive_at(s)) w.towns.at(s).service = service;
        towns_step(w, false); // (a map made: every town's month at once, as the maps were made)
        if (++w.cal.num >= w.cal.den) {
            w.cal.num = 0;
            ++w.cal.year;
        }
        ++w.tick;
        if (w.events.size() > 10000) w.events.clear();
    }
    // What is still going up is finished; nothing is left half done.
    for (u32 s = 0; s < w.towns.slot_count(); ++s) {
        if (!w.towns.alive_at(s)) continue;
        while (!w.towns.at(s).sites.empty()) {
            const Site was = w.towns.at(s).sites[0];
            if (advance_site(w, s, 0)) w.towns.at(s).sites.erase(w.towns.at(s).sites.begin());
            yards_in(w, was.x0 - kYardReach, was.y0 - kYardReach, was.x1 + kYardReach, was.y1 + kYardReach, true);
        }
        Town& t = w.towns.at(s);
        t.steps_left = 0;
        t.renew_left = 0;
        t.decline_left = 0;
        t.cal_month = -1; // the new game begins its towns' months afresh ...
        t.trend_base = 0; // ... and its trend from here
    }
    town_yards_settle(w); // the yards as the towns now stand, and the field boundaries inside them gone
    w.events.clear();
    w.tick = tick0;
    w.cal.num = 0;
    w.cal.den = den0;
    w.cal.frozen = frozen0;
    ++w.land_revision;
    w.towns_cache.p.reset(); // the pictures were of the fast calendar's run
}

} // namespace wb
