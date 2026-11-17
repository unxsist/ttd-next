// The region's towns and villages (docs/core/region.md): places that grew, not grids.
//
// A place grew outwards from its old core over the centuries, so the land round its middle is
// read as rings by the year it was built (from the place's own size through history): the old
// core (before about 1840: the high street on the main road, a market place, the church, back
// lanes and crooked side lanes), Victorian terraces (to 1914: tight streets in a grid laid along the
// road they leave), the interwar ribbon and crescents (to 1945: semis along the roads, curving
// crescents off them), the postwar estates (to 1980: loops with cul-de-sacs, flats and towers in
// the cities), and modern closes (short winding dead ends). Streets are grown by walkers from the
// roads, in the road model's eight headings; houses fill the plots beside them, of the period and
// the density their ring gives. Parks, allotments, a green by the river, a quay at the port; and
// beyond today's edge the next ring's streets as the town's plan (plan_road) to grow along.
#include <algorithm>
#include <cstdio>

#include "wb/command.h"
#include "wb/road.h"

#include "region_internal.h"

namespace wb::region_impl {

namespace {

// A place's built-up area through history, per mille of its area around 2000: towns grew in people
// mostly 1850-1970, and in area faster still after 1918 (semis and estates take more land a head).
i32 rg_town_history(i32 year) {
    static const i32 yr[] = {1650, 1800, 1850, 1905, 1935, 1965, 2000, 2050};
    static const i32 pm[] = {40, 80, 170, 320, 510, 790, 1060, 1300};
    if (year <= yr[0]) return pm[0];
    for (int k = 1; k < 8; ++k)
        if (year <= yr[k]) return pm[k - 1] + (pm[k] - pm[k - 1]) * (year - yr[k - 1]) / (yr[k] - yr[k - 1]);
    return pm[7];
}
// The industrial town boomed with its mills and pits (1850-1914: terraces) and grew little after.
i32 rg_mill_town_history(i32 year) {
    static const i32 yr[] = {1650, 1800, 1850, 1905, 1935, 1965, 2000, 2050};
    static const i32 pm[] = {30, 60, 230, 640, 740, 860, 1000, 1150};
    if (year <= yr[0]) return pm[0];
    for (int k = 1; k < 8; ++k)
        if (year <= yr[k]) return pm[k - 1] + (pm[k] - pm[k - 1]) * (year - yr[k - 1]) / (yr[k] - yr[k - 1]);
    return pm[7];
}

enum Style : u8 { kStyleCore = 0, kStyleTerrace = 1, kStyleCrescent = 2, kStyleEstate = 3, kStyleClose = 4 };
Style rg_style_of(i32 built) { return built < 1840 ? kStyleCore : built < 1915 ? kStyleTerrace : built < 1946 ? kStyleCrescent : built < 1980 ? kStyleEstate : kStyleClose; }

// Headings 0 N (+y), 1 NE, 2 E, 3 SE, 4 S, 5 SW, 6 W, 7 NW.
constexpr i32 kHx[8] = {0, 1, 1, 1, 0, -1, -1, -1};
constexpr i32 kHy[8] = {1, 1, 0, -1, -1, -1, 0, 1};
u8 rg_arm(i32 dx, i32 dy) { return static_cast<u8>(dy < 0 ? 1 : dx > 0 ? 2 : dy > 0 ? 4 : 8); } // S 1, E 2, N 4, W 8

struct TownGrid {
    i32 cx = 0, cy = 0, E = 0, W = 0;
    std::vector<u8> st;    // 0 free, 1 road (there or laid), 2 blocked, 3 square / park / kept open
    std::vector<u8> arms;  // arms of the streets laid here
    std::vector<u8> plan;  // 1: a planned street (not built)
    std::vector<i32> opens;
    std::vector<i16> built; // the year the land here was built on
    bool in(i32 x, i32 y) const { return abs_of(x - cx) <= E && abs_of(y - cy) <= E; }
    std::size_t at(i32 x, i32 y) const { return static_cast<std::size_t>((y - cy + E) * W + (x - cx + E)); }
};

} // namespace

void Gen::build_places() {
    Map& m = w->map;
    const Map& cm = m;
    const Content& ct = *w->content;
    // Types by the period they were built in and their height class, footprints up to 3 x 3 (and the
    // flats of the 1960s, 8 x 2); a keyed pick weighted by the registry's weight.
    const auto pick = [&](i32 built, int cls, u32 key, int max_w, int max_h, int plot, bool square = false) -> int {
        for (int want = cls; want >= 1; --want) {
            u32 total = 0;
            for (std::size_t k = 0; k < ct.objects.size(); ++k) {
                const ObjectType& o = ct.objects[k];
                if (o.population == 0 || !o.built_in(built) || o.fp_w == 0 || o.fp_w > max_w || o.fp_h > max_h || o.per_people > 0 || o.main_road || o.keep) continue;
                if (o.height_class != want || o.plot != plot || (square && o.fp_w != o.fp_h) || o.site != kSiteNone) continue;
                total += o.weight;
            }
            if (total == 0) continue;
            u32 r = h3(static_cast<i64>(key), want, 107) % total;
            for (std::size_t k = 0; k < ct.objects.size(); ++k) {
                const ObjectType& o = ct.objects[k];
                if (o.population == 0 || !o.built_in(built) || o.fp_w == 0 || o.fp_w > max_w || o.fp_h > max_h || o.per_people > 0 || o.main_road || o.keep) continue;
                if (o.height_class != want || o.plot != plot || (square && o.fp_w != o.fp_h) || o.site != kSiteNone) continue;
                if (r < o.weight) return static_cast<int>(k);
                r -= o.weight;
            }
        }
        return -1;
    };
    const int church = ct.find_object("church_a"), inn = ct.find_object("inn_a"), school = ct.find_object("school_a"), smithy = ct.find_object("smithy_a");
    int streets_cut = 0, tidied_all = 0;
    int houses = 0, people_all = 0, streets_all = 0, plans_all = 0, station_sites = 0, station_ends = 0, street_trees = 0, lawn_trees = 0;
    std::vector<int> fail_count(256, 0);
    // The biggest first: a village does not take a city's land.
    std::vector<std::size_t> order(places.size());
    for (std::size_t k = 0; k < order.size(); ++k) order[k] = k;
    std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) { return places[a].rank < places[b].rank; });
    for (std::size_t oi = 0; oi < order.size(); ++oi) {
        Place& p = places[order[oi]];
        const CmdResult tr = w->execute(cmd::create_town(p.x, p.y, p.name.c_str()));
        if (!tr.ok()) continue;
        p.town = tr.id;
        const i32 R = p.radius;
        const i32 RP = p.rank <= 1 ? R * 3 / 2 + 6 : R + 4; // the plan's reach beyond today's edge
        TownGrid g;
        g.cx = p.x;
        g.cy = p.y;
        g.E = RP + 2;
        g.W = 2 * g.E + 1;
        const std::size_t GN = static_cast<std::size_t>(g.W) * static_cast<std::size_t>(g.W);
        g.st.assign(GN, 0);
        g.arms.assign(GN, 0);
        g.plan.assign(GN, 0);
        g.opens.assign(GN, 0);
        g.built.assign(GN, 0);
        const auto hist = [&](i32 y) { return p.kind == kPlaceIndustrial ? rg_mill_town_history(y) : rg_town_history(y); };
        const i32 hist_now = hist(year);
        // How far each tile is from a road through the place (towns stretch out along their roads).
        std::vector<i32> road_d(GN, 1 << 20);
        {
            std::vector<std::pair<i32, i32>> q;
            for (i32 y = p.y - g.E; y <= p.y + g.E; ++y)
                for (i32 x = p.x - g.E; x <= p.x + g.E; ++x)
                    if (in_map(x, y) && joinable_road(cm.tile(x, y))) {
                        road_d[g.at(x, y)] = 0;
                        q.emplace_back(x, y);
                    }
            for (std::size_t k = 0; k < q.size(); ++k)
                for (int e = 0; e < 4; ++e) {
                    const i32 nx = q[k].first + kEdgeDx[e], ny = q[k].second + kEdgeDy[e];
                    if (!g.in(nx, ny) || road_d[g.at(nx, ny)] <= road_d[g.at(q[k].first, q[k].second)] + 1) continue;
                    road_d[g.at(nx, ny)] = road_d[g.at(q[k].first, q[k].second)] + 1;
                    q.emplace_back(nx, ny);
                }
        }
        // The year each tile was built on: the year the place's radius (as the square root of its size)
        // reached it, the distance stretched by a slow noise and shortened near the roads out.
        for (i32 y = p.y - g.E; y <= p.y + g.E; ++y)
            for (i32 x = p.x - g.E; x <= p.x + g.E; ++x) {
                const std::size_t a = g.at(x, y);
                if (!in_map(x, y) || x < 2 || y < 2 || x >= N - 2 || y >= N - 2) {
                    g.st[a] = 2;
                    g.built[a] = 9999;
                    continue;
                }
                const Tile& t = cm.tile(x, y);
                const u8 mk = mark[ti(x, y)];
                if (joinable_road(t)) g.st[a] = 1;
                else if (t.road != 0) g.st[a] = 2; // a motorway's corridor, a bridge
                else if ((mk & (kMarkWater | kMarkTown)) != 0 || (t.flags & (kTileBlocked | kTileRoadReserve)) != 0 || t.station != 0 || t.track != 0 || (t.flags & kTileRoadDeck) != 0 ||
                         cm.tile_high(x, y) - cm.tile_low(x, y) > 2)
                    g.st[a] = 2;
                i64 d = isqrt64(static_cast<i64>(x - p.x) * (x - p.x) + static_cast<i64>(y - p.y) * (y - p.y)) * (1024 + vnoise(x, y, max_of<i32>(6, R / 2), 103) * 30 / 100 + vnoise(x, y, max_of<i32>(4, R / 7), 107) * 16 / 100) / 1024; // (a ragged edge at two scales)
                const i32 rd = road_d[a];
                if (p.rank >= 2) d = d * (rd <= 2 ? 38 : rd <= 6 ? 38 + (rd - 2) * 15 : 100) / 100; // a village is a street along its road
                else d = d * (rd <= 3 ? 70 : rd <= 10 ? 70 + (rd - 3) * 4 : 100) / 100;
                i32 yr = 1650;
                const i64 want_pm = d * d * hist_now / max_of<i64>(1, static_cast<i64>(R) * R);
                while (yr < 2100 && hist(yr) < want_pm) yr += 5;
                g.built[a] = static_cast<i16>(yr);
            }
        const auto free_at = [&](i32 x, i32 y) { return g.in(x, y) && g.st[g.at(x, y)] == 0 && g.plan[g.at(x, y)] == 0; };
        const auto join = [&](i32 ax, i32 ay, i32 bx, i32 by) {
            if (!g.in(ax, ay) || !g.in(bx, by)) return;
            g.arms[g.at(ax, ay)] = static_cast<u8>(g.arms[g.at(ax, ay)] | rg_arm(bx - ax, by - ay));
            g.arms[g.at(bx, by)] = static_cast<u8>(g.arms[g.at(bx, by)] | rg_arm(ax - bx, ay - by));
        };
        const auto today = [&](i32 x, i32 y) { return g.built[g.at(x, y)] <= year; };
        const i32 plan_year = p.rank <= 1 ? 2060 : (p.rank == 2 ? year + 40 : year);
        const auto streetable = [&](i32 x, i32 y) { return free_at(x, y) && g.built[g.at(x, y)] <= plan_year; };
        // A street tile here: today's, or the plan's (opening when the place has the people it had when its ring was built).
        const auto set_street = [&](i32 x, i32 y) {
            const std::size_t a = g.at(x, y);
            if (today(x, y)) g.st[a] = 1;
            else {
                g.plan[a] = 1;
                g.opens[a] = static_cast<i32>(static_cast<i64>(p.people) * hist(g.built[a]) / max_of(1, hist_now));
            }
        };
        const auto is_street = [&](i32 x, i32 y) { return g.in(x, y) && (g.st[g.at(x, y)] == 1 || g.plan[g.at(x, y)] != 0); };

        // ---- The middle: the market place on the high street, the church ----
        {
            i32 mx = p.x, my = p.y;
            i64 best = -1;
            for (i32 y = p.y - g.E; y <= p.y + g.E; ++y)
                for (i32 x = p.x - g.E; x <= p.x + g.E; ++x) {
                    if (g.st[g.at(x, y)] != 1) continue;
                    const i64 d = static_cast<i64>(x - p.x) * (x - p.x) + static_cast<i64>(y - p.y) * (y - p.y);
                    if (best < 0 || d < best) {
                        best = d;
                        mx = x;
                        my = y;
                    }
                }
            if (best < 0) {
                g.st[g.at(p.x, p.y)] = 1;
                mx = p.x;
                my = p.y;
            }
            const u8 a0 = road_edges(cm.tile(mx, my).road);
            const bool ns = (a0 & 5) != 0 && (a0 & 10) == 0;
            // A road that ends at the middle goes on through it (the high street).
            if (best >= 0 && (a0 == 1 || a0 == 2 || a0 == 4 || a0 == 8)) {
                const i32 sx = a0 == 1 ? 0 : a0 == 2 ? -1 : a0 == 4 ? 0 : 1, sy = a0 == 1 ? 1 : a0 == 2 ? 0 : a0 == 4 ? -1 : 0;
                i32 x = mx, y = my;
                for (i32 s = 0; s < (p.rank <= 2 ? R * 2 / 3 : R / 2); ++s) {
                    const i32 nx = x + sx, ny = y + sy;
                    if (!streetable(nx, ny)) {
                        if (is_street(nx, ny)) join(x, y, nx, ny);
                        break;
                    }
                    set_street(nx, ny);
                    join(x, y, nx, ny);
                    x = nx;
                    y = ny;
                }
            }
            // The station site: a free strip beside the middle, on the high street's heading (so a station lines up with
            // the town), nearest the middle that free level land allows: a paved forecourt on the town's side and a
            // short street from it; nothing is built on it. A city's is 22 tiles long, a town's 18, a village's 12.
            if (p.rank <= 2 && year >= 1830) {
                const i32 L = p.rank == 0 ? 22 : p.rank == 1 ? 18 : 12, Wd = p.rank <= 1 ? 3 : 2;
                bool done_site = false;
                for (int want_ends = 1; want_ends >= 0 && !done_site; --want_ends) // (with clear approaches; else the strip alone)
                for (i32 off = max_of<i32>(3, R / 6); off <= max_of<i32>(6, R / 2) && !done_site; ++off)
                    for (int side = -1; side <= 1 && !done_site; side += 2)
                        for (i32 sh = 0; sh <= L && !done_site; sh += 2)
                            for (int sgn = -1; sgn <= 1 && !done_site; sgn += 2) {
                                // The strip: along the high street (ns: along y), `off` tiles to one side of it.
                                const i32 ax0 = ns ? mx + side * off : mx - L / 2 + sgn * sh, ay0 = ns ? my - L / 2 + sgn * sh : my + side * off;
                                const i32 sw = ns ? Wd : L, shh = ns ? L : Wd;
                                const i32 x0 = side < 0 && ns ? ax0 - Wd + 1 : ax0, y0 = side < 0 && !ns ? ay0 - Wd + 1 : ay0;
                                bool ok = true;
                                i32 lo_h = 1 << 20, hi_h = -(1 << 20);
                                for (i32 j = y0 - 1; j <= y0 + shh && ok; ++j)
                                    for (i32 i = x0 - 1; i <= x0 + sw && ok; ++i) {
                                        const bool inner = i >= x0 && i < x0 + sw && j >= y0 && j < y0 + shh;
                                        if (!g.in(i, j) || !in_map(i, j)) { ok = false; break; }
                                        if (inner && (!free_at(i, j) || cm.tile_high(i, j) - cm.tile_low(i, j) > 1 || (mark[ti(i, j)] & kMarkWater) != 0)) ok = false;
                                        if (inner) {
                                            lo_h = min_of<i32>(lo_h, cm.tile_low(i, j));
                                            hi_h = max_of<i32>(hi_h, cm.tile_high(i, j));
                                        }
                                    }
                                if (!ok || hi_h - lo_h > 2) continue; // (at one level, or near it)
                                // The approaches: 12 tiles straight on from each end, the track's line, free of
                                // buildings and water (a street may cross: a level crossing); held open below.
                                const i32 ex = ns ? 0 : 1, ey = ns ? 1 : 0;
                                const i32 lx = ns ? x0 + (side > 0 ? 0 : sw - 1) : x0, ly = ns ? y0 : y0 + (side > 0 ? 0 : shh - 1); // the track's row: the far side from the forecourt
                                const i32 tx0 = ns ? (side > 0 ? x0 + sw - 1 : x0) : x0, ty0 = ns ? y0 : (side > 0 ? y0 + shh - 1 : y0);
                                (void)lx;
                                (void)ly;
                                const i32 ln = ns ? shh : sw;
                                for (int end = 0; end < 2 && ok && want_ends != 0; ++end)
                                    for (i32 k = 1; k <= 12 && ok; ++k) {
                                        const i32 qx = end == 0 ? tx0 - ex * k : tx0 + ex * (ln - 1 + k), qy = end == 0 ? ty0 - ey * k : ty0 + ey * (ln - 1 + k);
                                        // (beyond the town's own ground: open land, on the map, dry and unbuilt)
                                        if (!in_map(qx, qy) || (mark[ti(qx, qy)] & kMarkWater) != 0 || (cm.tile(qx, qy).flags & kTileBlocked) != 0 || (g.in(qx, qy) && g.st[g.at(qx, qy)] == 2))
                                            ok = false;
                                    }
                                if (!ok) continue;
                                for (int end = 0; end < 2 && want_ends != 0; ++end)
                                    for (i32 k = 1; k <= 12; ++k) {
                                        const i32 qx = end == 0 ? tx0 - ex * k : tx0 + ex * (ln - 1 + k), qy = end == 0 ? ty0 - ey * k : ty0 + ey * (ln - 1 + k);
                                        if (in_map(qx, qy)) mark[ti(qx, qy)] |= kMarkKeep; // (no farmstead, works or turbine on it)
                                        if (g.in(qx, qy) && g.st[g.at(qx, qy)] == 0) {
                                            g.st[g.at(qx, qy)] = 2; // (held open: no house, no street along it)
                                            m.tile(qx, qy).forest_density = 0;
                                        }
                                    }
                                // The forecourt: the long row nearest the high street.
                                for (i32 j = y0; j < y0 + shh; ++j)
                                    for (i32 i = x0; i < x0 + sw; ++i) {
                                        const bool fore = ns ? (side > 0 ? i == x0 : i == x0 + sw - 1) : (side > 0 ? j == y0 : j == y0 + shh - 1);
                                        g.st[g.at(i, j)] = 2;
                                        mark[ti(i, j)] |= kMarkTown | kMarkKeep;
                                        Tile& t = m.tile(i, j);
                                        t.ground = static_cast<u8>(fore ? Ground::Paving : Ground::Gravel);
                                        t.forest_density = 0;
                                    }
                                // A street from the forecourt's middle toward the high street.
                                i32 fx = ns ? (side > 0 ? x0 - 1 : x0 + sw) : x0 + sw / 2, fy = ns ? y0 + shh / 2 : (side > 0 ? y0 - 1 : y0 + shh);
                                const i32 stx = ns ? -side : 0, sty_ = ns ? 0 : -side;
                                for (i32 k = 0; k < off + 2; ++k) {
                                    if (is_street(fx, fy)) break;
                                    if (!streetable(fx, fy)) break;
                                    set_street(fx, fy);
                                    if (is_street(fx + stx, fy + sty_)) {
                                        join(fx, fy, fx + stx, fy + sty_);
                                        break;
                                    }
                                    if (streetable(fx + stx, fy + sty_)) join(fx, fy, fx + stx, fy + sty_);
                                    fx += stx;
                                    fy += sty_;
                                }
                                ++station_sites;
                                if (want_ends != 0) ++station_ends;
                                done_site = true;
                            }
            }
            if (p.rank == 2) { // the village green: grass beside the street, a few trees round it, sometimes a pond
                const int side = (h3(p.x, p.y, 111) & 1) != 0 ? 1 : -1;
                const i32 gw = 3 + static_cast<i32>(h3(p.x, p.y, 119) % 3), gl = 3 + static_cast<i32>(h3(p.x, p.y, 121) % 4);
                const int oak_t = ct.find_object("tree_oak_a"), lime_t = ct.find_object("tree_lime_a");
                for (i32 a = 1; a <= gw; ++a)
                    for (i32 b = -gl; b <= gl; ++b) {
                        const i32 x = ns ? mx + side * a : mx + b, y = ns ? my + b : my + side * a;
                        if (!free_at(x, y)) continue;
                        g.st[g.at(x, y)] = 3;
                        Tile& t = m.tile(x, y);
                        t.ground = static_cast<u8>(Ground::Park);
                        const u32 r = h3(x, y, 123);
                        const bool rim = a == gw || b == -gl || b == gl;
                        t.forest_type = 0;
                        t.forest_density = 0;
                        if (rim && r % 4 == 0) {
                            t.forest_type = static_cast<u8>((r % 8 == 0 ? lime_t : oak_t) + 1);
                            t.forest_density = 170;
                        }
                    }
            }
            if (p.rank <= 1) {
                const i32 sw = 3, sl = 4 + R / 12;
                const int side = (h3(p.x, p.y, 111) & 1) != 0 ? 1 : -1;
                for (i32 a = 1; a <= sw; ++a)
                    for (i32 b = -sl; b <= sl; ++b) {
                        const i32 x = ns ? mx + side * a : mx + b, y = ns ? my + b : my + side * a;
                        if (!free_at(x, y)) continue;
                        g.st[g.at(x, y)] = 3;
                        Tile& t = m.tile(x, y);
                        t.ground = static_cast<u8>(Ground::Paving);
                        t.forest_type = 0;
                        t.forest_density = 0;
                    }
                // Market stalls in two rows facing an aisle down the square's middle (art-town's pieces).
                const int stall_a = ct.find_object("prop_village_market_stall_a"), stall_b = ct.find_object("prop_village_market_stall_b");
                if (stall_a >= 0 && (year < 1970 || year >= 1995)) {
                    const int want = p.people > 2000 ? 8 : 4;
                    int made = 0;
                    for (i32 b = -sl + 1; b <= sl - 1 && made < want; b += 1)
                        for (int row = 0; row < 2 && made < want; ++row) {
                            const i32 a = row == 0 ? 1 : 3;
                            const i32 x = ns ? mx + side * a : mx + b, y = ns ? my + b : my + side * a;
                            if (!g.in(x, y) || g.st[g.at(x, y)] != 3) continue;
                            // Facing the aisle (a = 2): towards +side from row 0, back from row 1.
                            const int face_dir = row == 0 ? side : -side;
                            const int rot = ns ? (face_dir > 0 ? 1 : 3) : (face_dir > 0 ? 2 : 0);
                            MapObject o;
                            o.type = static_cast<u16>((h3(x, y, 115) & 1) != 0 && stall_b >= 0 ? stall_b : stall_a);
                            o.rot = static_cast<u8>(rot);
                            o.x_mm = x * kTileMm + kHalfTileMm;
                            o.y_mm = y * kTileMm + kHalfTileMm;
                            o.variant = h3(x, y, 117);
                            m.objects.create(o);
                            ++made;
                        }
                }
                w->execute(cmd::plan_block(p.town, ns ? min_of(mx + side, mx + side * sw) : mx - sl, ns ? my - sl : min_of(my + side, my + side * sw), ns ? max_of(mx + side, mx + side * sw) : mx + sl,
                                           ns ? my + sl : max_of(my + side, my + side * sw), kPlotCentre));
            }
            if (p.rank <= 2 && church >= 0) {
                const int side = (h3(p.x, p.y, 111) & 1) != 0 ? -1 : 1;
                for (i32 tries = 0; tries < 12; ++tries) {
                    const i32 off = 2 + tries / 3, along = (tries % 3 - 1) * 4;
                    const i32 x0 = ns ? mx + side * off - (side < 0 ? 1 : 0) : mx + along, y0 = ns ? my + along : my + side * off - (side < 0 ? 2 : 0);
                    const i32 fw = ns ? 2 : 3, fh = ns ? 3 : 2;
                    bool ok = true;
                    for (i32 j = y0; j < y0 + fh && ok; ++j)
                        for (i32 i = x0; i < x0 + fw && ok; ++i) ok = free_at(i, j);
                    if (!ok) continue;
                    const int rot = ns ? (side > 0 ? 3 : 1) : (side > 0 ? 0 : 2);
                    const CmdResult r = w->execute(cmd::place_object(church, (x0 * 2 + fw) * kTileMm / 2, (y0 * 2 + fh) * kTileMm / 2, rot, static_cast<i32>(h3(x0, y0, 113) & 0xFFFF)));
                    if (r.ok()) {
                        for (i32 j = y0 - 1; j <= y0 + fh; ++j)
                            for (i32 i = x0 - 1; i <= x0 + fw; ++i)
                                if (free_at(i, j)) g.st[g.at(i, j)] = 3;
                        break;
                    }
                }
            }
        }

        // The modern centre (from the late 1950s): a city's middle (and a big town's) is rebuilt in waves, block by
        // block, into offices and towers on bigger blocks (see the plots below); this is its radius.
        const i32 cbd_pm = p.rank == 0 ? clamp_of((year - 1956) * 3 + 80, 0, 260) : (p.rank == 1 && p.people >= 7000 ? clamp_of((year - 1962) * 2 + 40, 0, 140) : 0);
        const i32 cbd_r = year >= 1958 ? R * cbd_pm / 1000 : 0;
        const auto in_cbd = [&](i32 x, i32 y) { return cbd_r > 0 && max_of(abs_of(x - p.x), abs_of(y - p.y)) * 9 / 10 < cbd_r && (x - p.x) * (x - p.x) + (y - p.y) * (y - p.y) < cbd_r * cbd_r; };
        // ---- The streets: the land between the roads, split again and again; each split line a street ----
        // Rules by period: the block size wanted (tiles), how often a line turns (kink), bows (crescent), and
        // whether finished blocks get a cul-de-sac.
        struct StyleRule {
            i32 target, min_w, kink_pct, bow_pct, culdesac_pct;
        };
        const StyleRule rules[6] = {
            {70, 5, 55, 0, 0},     // the old core: small crooked blocks
            {80, 4, 12, 0, 0},     // terraces: long thin blocks, streets that bend now and then
            {130, 6, 15, 55, 0},   // the interwar: crescents
            {200, 7, 20, 25, 70},  // the estates: superblocks, cul-de-sacs
            {160, 6, 40, 20, 80},  // the closes: winding, dead ends
            {170, 7, 0, 0, 0},     // the modern centre: big straight blocks for offices and towers
        };
        std::vector<u32> idx;
        std::vector<u8> seen(GN, 0);
        struct Range {
            std::size_t lo, hi;
            u8 frame;
            u32 key;
            int depth;
        };
        std::vector<Range> stack;
        int lines = 0;
        // Twice: a block that would not split (its shape against the lines of its lie) is tried again in the
        // other orientation, so no district is left as one big empty block.
        // (A village or hamlet makes no new lanes: it is a street of houses along its roads, its green and church.)
        for (int pass = 0; pass < (p.rank >= 2 ? 0 : 2); ++pass) {
        if (pass == 1)
            for (std::size_t a = 0; a < GN; ++a)
                if (seen[a] == 1) seen[a] = 0;
        for (i32 sy = p.y - g.E; sy <= p.y + g.E; ++sy)
            for (i32 sx = p.x - g.E; sx <= p.x + g.E; ++sx) {
                if (!streetable(sx, sy) || seen[g.at(sx, sy)] != 0) continue;
                // A block: the land reached without crossing a road, the water or the place's edge.
                idx.clear();
                std::vector<std::pair<i32, i32>> q{{sx, sy}};
                seen[g.at(sx, sy)] = 1;
                i64 straight = 0, slant = 0;
                for (std::size_t k = 0; k < q.size(); ++k) {
                    idx.push_back(static_cast<u32>(g.at(q[k].first, q[k].second)));
                    for (int e = 0; e < 4; ++e) {
                        const i32 nx = q[k].first + kEdgeDx[e], ny = q[k].second + kEdgeDy[e];
                        if (!g.in(nx, ny)) continue;
                        if (streetable(nx, ny) && seen[g.at(nx, ny)] == 0) {
                            seen[g.at(nx, ny)] = 1;
                            q.emplace_back(nx, ny);
                        } else if (is_street(nx, ny)) {
                            const u8 arms = g.arms[g.at(nx, ny)] != 0 ? g.arms[g.at(nx, ny)] : road_edges(cm.tile(nx, ny).road);
                            if (arms == 5 || arms == 10) ++straight;
                            else if (arms == 3 || arms == 6 || arms == 12 || arms == 9) ++slant;
                        }
                    }
                }
                if (idx.size() < 12) continue;
                stack.push_back(Range{0, idx.size(), static_cast<u8>((slant > straight ? 1 : 0) ^ pass), h3(sx, sy, 151 + pass), 0});
                while (!stack.empty()) {
                    Range r = stack.back();
                    stack.pop_back();
                    const std::size_t n = r.hi - r.lo;
                    i64 sxx = 0, syy = 0;
                    for (std::size_t k = r.lo; k < r.hi; ++k) {
                        sxx += static_cast<i32>(idx[k] % static_cast<u32>(g.W)) + p.x - g.E;
                        syy += static_cast<i32>(idx[k] / static_cast<u32>(g.W)) + p.y - g.E;
                    }
                    const i32 mx = static_cast<i32>(sxx / static_cast<i64>(n)), my = static_cast<i32>(syy / static_cast<i64>(n));
                    const i32 bmid = g.in(mx, my) ? g.built[g.at(mx, my)] : year;
                    const int sty = in_cbd(mx, my) ? 5 : (p.rank >= 2 && rg_style_of(bmid) == kStyleTerrace ? kStyleCore : rg_style_of(bmid)); // villages had no terraces
                    // The old core is crooked (its lanes turn, on the axes); a later district now and then lies
                    // across its road rather than along it.
                    // Night 5: districts lie on the axes only. A diagonal district's streets are staircases of 45 degree
                    // pieces, and where they meet the axis streets every junction is a bend at a junction (docs/mechanics/14
                    // section 9); diagonal roads stay the country roads' and the bows' and jogs' own.
                    (void)h3(static_cast<i64>(r.key), 7, 163);
                    r.frame = 0;
                    i32 a0 = 1 << 30, a1 = -(1 << 30), b0 = 1 << 30, b1 = -(1 << 30);
                    for (std::size_t k = r.lo; k < r.hi; ++k) {
                        const i32 lx = static_cast<i32>(idx[k] % static_cast<u32>(g.W)) + p.x - g.E, ly = static_cast<i32>(idx[k] / static_cast<u32>(g.W)) + p.y - g.E;
                        const i32 a = r.frame == 0 ? lx : lx + ly, b = r.frame == 0 ? ly : lx - ly;
                        a0 = min_of(a0, a);
                        a1 = max_of(a1, a);
                        b0 = min_of(b0, b);
                        b1 = max_of(b1, b);
                    }
                    const StyleRule& rl = rules[sty];
                    const i32 ea = a1 - a0 + 1, eb = b1 - b0 + 1;
                    const i32 wa = r.frame == 0 ? ea : ea / 2 + 1, wb = r.frame == 0 ? eb : eb / 2 + 1; // widths in tiles
                    const bool along_a = wa >= wb; // split across the longer side
                    const i32 wide = along_a ? wa : wb, other = along_a ? wb : wa;
                    bool leaf = static_cast<i32>(n) <= (r.frame == 1 ? rl.target / 2 : rl.target) || wide < 2 * rl.min_w + 1 || r.depth > 24; // (no cul-de-sacs on a diagonal: smaller blocks)
                    // Terraces: long strips; once a block is a strip only a cross street now and then.
                    if (sty == kStyleTerrace && !leaf && other <= 2 * rl.min_w && wide < 14 + static_cast<i32>(h3(static_cast<i64>(r.key), 3, 165) % 16)) leaf = true; // rows 14 to 30 tiles, then a cross street
                    if (leaf) {
                        // A cul-de-sac into a big leaf of the estates and closes.
                        if (rl.culdesac_pct > 0 && static_cast<i32>(n) > 90 && static_cast<i32>(h3(static_cast<i64>(r.key), 1, 153) % 100) < rl.culdesac_pct && r.frame == 0) {
                            // From a street on the leaf's edge, inwards across its shorter side, to half way.
                            const bool across_x = ea <= eb; // the short side runs along x
                            const i32 cxl = (a0 + a1) / 2, cyl = (b0 + b1) / 2;
                            for (int end = 0; end < 2; ++end) {
                                const i32 ex = across_x ? (end == 0 ? a0 - 1 : a1 + 1) : cxl, ey = across_x ? cyl : (end == 0 ? b0 - 1 : b1 + 1);
                                if (!is_street(ex, ey)) continue;
                                const i32 sxs = across_x ? (end == 0 ? 1 : -1) : 0, sys = across_x ? 0 : (end == 0 ? 1 : -1);
                                const i32 len = (across_x ? ea : eb) / 2 - 1;
                                const int kink = static_cast<int>(h3(static_cast<i64>(r.key), 2, 155) % 3) - 1;
                                i32 x = ex, y = ey;
                                for (i32 s = 0; s < len; ++s) {
                                    i32 nx = x + sxs, ny = y + sys;
                                    if (sty == kStyleClose && s == len / 2 && kink != 0) { // a bend half way
                                        nx = x + (across_x ? 0 : kink);
                                        ny = y + (across_x ? kink : 0);
                                    }
                                    if (!streetable(nx, ny)) break;
                                    bool beside = false;
                                    for (int e = 0; e < 4 && !beside; ++e) {
                                        const i32 qx = nx + kEdgeDx[e], qy = ny + kEdgeDy[e];
                                        if (qx == x && qy == y) continue;
                                        beside = is_street(qx, qy);
                                    }
                                    if (beside) break;
                                    set_street(nx, ny);
                                    join(x, y, nx, ny);
                                    x = nx;
                                    y = ny;
                                }
                                break;
                            }
                        }
                        continue;
                    }
                    // The split line: a street one tile wide across the block.
                    const u32 kk = h3(static_cast<i64>(r.key), r.depth, 157);
                    i32 cut;
                    const i32 lo_v = along_a ? a0 : b0;
                    const i32 ext = along_a ? ea : eb;
                    if (sty == kStyleTerrace && other <= 2 * rl.min_w + 6) cut = lo_v + ext / 2;         // a cross street half way
                    else if (sty == kStyleTerrace) cut = lo_v + (r.frame == 0 ? rl.min_w : 2 * rl.min_w) + static_cast<i32>(kk % 2); // a strip of terraces off its side
                    else cut = lo_v + ext * (36 + static_cast<i32>(kk % 29)) / 100;
                    const bool kink = r.frame == 0 && static_cast<i32>((kk >> 8) % 100) < rl.kink_pct;
                    const bool bow = r.frame == 0 && !kink && static_cast<i32>((kk >> 15) % 100) < rl.bow_pct;
                    const i32 olo = along_a ? b0 : a0, oext = along_a ? eb : ea;
                    const i32 kat = olo + oext * (30 + static_cast<i32>((kk >> 20) % 40)) / 100;
                    const int ks = ((kk >> 27) & 1) != 0 ? 1 : -1;
                    const i32 bow_d = max_of<i32>(2, min_of<i32>(oext / 5, 5));
                    // The line's place along `a` at each `b` (axis frame): straight, turned at kat, or bowed.
                    const auto line_at = [&](i32 b) -> i32 {
                        if (kink) return b < kat ? cut : cut + ks * min_of<i32>(b - kat, 2); // a jog: straight on again after two tiles
                        if (bow) {
                            const i32 b_lo = olo + oext / 5, b_hi = olo + oext * 4 / 5;
                            const i32 dd = min_of(min_of(b - b_lo, b_hi - b), bow_d);
                            return cut + ks * max_of<i32>(0, dd);
                        }
                        return cut;
                    };
                    // Which side of the street each tile lies on (-1, 0 the street, 1).
                    const auto side_of = [&](u32 li) -> int {
                        const i32 lx = static_cast<i32>(li % static_cast<u32>(g.W)) + p.x - g.E, ly = static_cast<i32>(li / static_cast<u32>(g.W)) + p.y - g.E;
                        if (r.frame == 1) {
                            const i32 v = along_a ? lx + ly : lx - ly;
                            return v < cut ? -1 : (v <= cut + 1 ? 0 : 1);
                        }
                        const i32 a = along_a ? lx : ly, b = along_a ? ly : lx;
                        const i32 l0 = line_at(b), l1 = line_at(b + 1);
                        const i32 lo = min_of(l0, l1), hi = max_of(l0, l1);
                        return a < lo ? -1 : (a <= hi ? 0 : 1);
                    };
                    std::size_t mid = r.lo, end = r.hi;
                    // Three-way partition: [lo, mid) side -1, [mid, end) the street, [end, hi) side 1.
                    std::vector<u32> street_tiles;
                    {
                        std::vector<u32> neg, pos;
                        for (std::size_t k = r.lo; k < r.hi; ++k) {
                            const int s = side_of(idx[k]);
                            if (s < 0) neg.push_back(idx[k]);
                            else if (s > 0) pos.push_back(idx[k]);
                            else street_tiles.push_back(idx[k]);
                        }
                        if (neg.size() < 8 || pos.size() < 8 || street_tiles.size() < 3) {
                            stack.push_back(Range{r.lo, r.hi, r.frame, r.key, 99});
                            continue;
                        }
                        std::size_t k = r.lo;
                        for (const u32 v : neg) idx[k++] = v;
                        mid = k;
                        for (const u32 v : street_tiles) idx[k++] = v;
                        end = k;
                        for (const u32 v : pos) idx[k++] = v;
                    }
                    // Lay it: every street tile joined to its street neighbours, and its ends to the roads they meet.
                    for (const u32 li : street_tiles) {
                        const i32 lx = static_cast<i32>(li % static_cast<u32>(g.W)) + p.x - g.E, ly = static_cast<i32>(li / static_cast<u32>(g.W)) + p.y - g.E;
                        set_street(lx, ly);
                    }
                    for (const u32 li : street_tiles) {
                        const i32 lx = static_cast<i32>(li % static_cast<u32>(g.W)) + p.x - g.E, ly = static_cast<i32>(li / static_cast<u32>(g.W)) + p.y - g.E;
                        for (int e = 0; e < 4; ++e) {
                            const i32 nx = lx + kEdgeDx[e], ny = ly + kEdgeDy[e];
                            if (!g.in(nx, ny)) continue;
                            const u32 nl = static_cast<u32>(g.at(nx, ny));
                            const bool mine = std::find(street_tiles.begin(), street_tiles.end(), nl) != street_tiles.end();
                            // Within the line; or out of the block into a road (at the line's ends).
                            if (mine || (is_street(nx, ny) && seen[nl] != 1)) join(lx, ly, nx, ny);
                        }
                    }
                    ++lines;
                    for (const u32 li : street_tiles) seen[li] = 2; // (a street now: not the block's)
                    const u32 ka = h3(static_cast<i64>(r.key), r.depth, 159), kb = h3(static_cast<i64>(r.key), r.depth, 161);
                    stack.push_back(Range{end, r.hi, r.frame, kb, r.depth + 1});
                    stack.push_back(Range{r.lo, mid, r.frame, ka, r.depth + 1});
                }
            }
        }
        // Streets that reach no road go back to being land (gardens, a yard).
        {
            std::vector<u8> reach(GN, 0);
            std::vector<std::pair<i32, i32>> q;
            for (i32 y = p.y - g.E; y <= p.y + g.E; ++y)
                for (i32 x = p.x - g.E; x <= p.x + g.E; ++x)
                    if (in_map(x, y) && joinable_road(cm.tile(x, y))) {
                        reach[g.at(x, y)] = 1;
                        q.emplace_back(x, y);
                    }
            for (std::size_t k = 0; k < q.size(); ++k) {
                const i32 x = q[k].first, y = q[k].second;
                for (int e = 0; e < 4; ++e) {
                    if ((g.arms[g.at(x, y)] & (1u << e)) == 0 && !(in_map(x, y) && (road_edges(cm.tile(x, y).road) & (1u << e)) != 0)) continue;
                    const i32 nx = x + kEdgeDx[e], ny = y + kEdgeDy[e];
                    if (!g.in(nx, ny) || reach[g.at(nx, ny)] != 0 || !is_street(nx, ny)) continue;
                    reach[g.at(nx, ny)] = 1;
                    q.emplace_back(nx, ny);
                }
            }
            for (std::size_t a = 0; a < GN; ++a)
                if ((g.st[a] == 1 || g.plan[a] != 0) && reach[a] == 0) {
                    g.st[a] = 0;
                    g.plan[a] = 0;
                    g.arms[a] = 0;
                }
        }
        (void)lines;
        // ---- Parks and greens: a park off the old core in towns and cities; the river's bank as a green;
        // allotments at the edge; the port's quay ----
        if (p.rank <= 1) {
            const i32 pw = max_of<i32>(5, R / 6), ph = max_of<i32>(4, R / 8);
            for (int tries = 0; tries < 24; ++tries) {
                const u32 r = h3(p.x, p.y, 131 + tries);
                const i32 d = R * (30 + static_cast<i32>(r % 25)) / 100;
                const int dir = static_cast<int>((r >> 8) % 8);
                const i32 x0 = p.x + kHx[dir] * d - pw / 2, y0 = p.y + kHy[dir] * d - ph / 2;
                bool ok = true;
                for (i32 j = y0; j < y0 + ph && ok; ++j)
                    for (i32 i = x0; i < x0 + pw && ok; ++i) ok = free_at(i, j);
                if (!ok) continue;
                for (i32 j = y0; j < y0 + ph; ++j)
                    for (i32 i = x0; i < x0 + pw; ++i) {
                        g.st[g.at(i, j)] = 3;
                        Tile& t = m.tile(i, j);
                        t.ground = static_cast<u8>(Ground::Park);
                        const u32 trh = h3(i, j, 133);
                        // Paths: a cross through the middle (gravel), and the trees keep off them.
                        if (i == x0 + pw / 2 || j == y0 + ph / 2) {
                            t.ground = static_cast<u8>(Ground::Gravel);
                            continue;
                        }
                        if ((i == x0 || j == y0 || i == x0 + pw - 1 || j == y0 + ph - 1) && trh % 2 == 0) { // trees round its edge
                            t.forest_type = static_cast<u8>(ct.find_object(trh % 4 == 0 ? "tree_lime_a" : "tree_beech_a") + 1);
                            t.forest_density = 150;
                        }
                    }
                // A playground in one quarter of it, in the years they were built (art-town's, 1955-1999).
                const int play = ct.find_object("prop_town_playground_1965_a");
                if (play >= 0 && year >= 1955 && year <= 1999 && pw >= 5 && ph >= 4) {
                    const i32 qx = x0 + 1 + static_cast<i32>(r % 2) * (pw / 2), qy = y0 + 1 + static_cast<i32>((r >> 1) % 2) * (ph / 2);
                    m.tile(qx, qy).forest_density = 0;
                    w->execute(cmd::place_object(play, qx * kTileMm + kHalfTileMm, qy * kTileMm + kHalfTileMm, static_cast<i32>((r >> 3) & 3), static_cast<i32>(r & 0xFFFF)));
                }
                w->execute(cmd::plan_block(p.town, x0, y0, x0 + pw - 1, y0 + ph - 1, kPlotPark));
                break;
            }
        }
        for (i32 y = p.y - R; y <= p.y + R; ++y)
            for (i32 x = p.x - R; x <= p.x + R; ++x) {
                if (!free_at(x, y)) continue;
                bool bank = false;
                for (int e = 0; e < 4 && !bank; ++e) bank = in_map(x + kEdgeDx[e], y + kEdgeDy[e]) && (mark[ti(x + kEdgeDx[e], y + kEdgeDy[e])] & kMarkWater) != 0;
                if (!bank) continue;
                const bool port = p.kind == kPlacePort && (mark[ti(x, y)] & kMarkWater) == 0 && max_of(abs_of(x - p.x), abs_of(y - p.y)) < R * 2 / 3;
                g.st[g.at(x, y)] = 3;
                m.tile(x, y).ground = static_cast<u8>(port ? Ground::Paving : Ground::Park); // the quay's stones, or the green by the river
            }
        // ---- Lay the streets and the plan ----
        int st_tiles = 0, plan_tiles = 0;
        std::vector<u8> had_road(GN, 0); // the roads here before the streets (the roads between places: the streets' way out)
        for (i32 y = p.y - g.E; y <= p.y + g.E; ++y)
            for (i32 x = p.x - g.E; x <= p.x + g.E; ++x)
                if (in_map(x, y) && cm.tile(x, y).road != 0) had_road[g.at(x, y)] = 1;
        const int scls = p.rank <= 1 ? kRoadStreet : kRoadLane;
        const int ssurf = year >= 1925 ? kSurfaceTarmac : (p.rank <= 1 ? kSurfaceSetts : kSurfaceGravel);
        for (i32 y = p.y - g.E; y <= p.y + g.E; ++y)
            for (i32 x = p.x - g.E; x <= p.x + g.E; ++x) {
                const std::size_t a = g.at(x, y);
                if (g.arms[a] == 0) continue;
                if (g.plan[a] != 0) {
                    if (cm.tile(x, y).road == 0 && g.opens[a] > 0) {
                        w->execute(cmd::plan_road(p.town, x, y, kRoadStreet, g.arms[a], max_of(g.opens[a], p.people + 1)));
                        ++plan_tiles;
                    }
                    continue;
                }
                Tile& t = m.tile(x, y);
                // Arms to a planned (not built) neighbour wait for it.
                u8 arms = g.arms[a];
                for (int e = 0; e < 4; ++e) {
                    if ((arms & (1u << e)) == 0) continue;
                    const i32 nx = x + kEdgeDx[e], ny = y + kEdgeDy[e];
                    if (g.in(nx, ny) && g.plan[g.at(nx, ny)] != 0) arms = static_cast<u8>(arms & ~(1u << e));
                }
                if (arms == 0 && t.road == 0) continue;
                const int keep_cls = max_of<int>(scls, road_class(t.road));
                t.road = make_road(keep_cls, road_edges(t.road) | arms, t.road != 0 ? max_of<int>(ssurf, road_surface(t.road)) : ssurf);
                t.owner = 0xFF;
                t.forest_type = 0;
                t.forest_density = 0;
                mark[ti(x, y)] |= kMarkRoad | kMarkTown;
                ++st_tiles;
            }
        // Every road tile here: arms to a road neighbour that has an arm back are kept, and arms to a node where a road
        // bridge or a slip road starts or ends (records, with no road tile behind them: roads-core); ones into nothing go.
        for (i32 y = p.y - g.E; y <= p.y + g.E; ++y)
            for (i32 x = p.x - g.E; x <= p.x + g.E; ++x) {
                if (!in_map(x, y)) continue;
                Tile& t = m.tile(x, y);
                if (t.road == 0 || (t.flags & kTileRoadDeck) != 0) continue;
                u8 arms = road_edges(t.road);
                for (int e = 0; e < 4; ++e) {
                    if ((arms & (1u << e)) == 0) continue;
                    const i32 nx = x + kEdgeDx[e], ny = y + kEdgeDy[e];
                    if (!in_map(nx, ny)) continue;
                    const Tile& o = cm.tile(nx, ny);
                    const bool back = (o.road != 0 && (road_edges(o.road) & (1u << ((e + 2) & 3))) != 0) || road_node_goes_on(cm, 2 * x + kEdgeHx[e], 2 * y + kEdgeHy[e]);
                    if (!back) arms = static_cast<u8>(arms & ~(1u << e));
                }
                if (arms != road_edges(t.road)) t.road = make_road(road_class(t.road), arms, road_surface(t.road));
            }
        // The layout rules' backstop (night 5): what the walkers and the roads between places still left breaking them
        // (two roads side by side, a bend at a junction) is tidied; a tile that lost its road is land for a house again.
        tidied_all += road_layout_tidy(m, p.x - g.E, p.y - g.E, p.x + g.E, p.y + g.E);
        {
            // Streets the tidy-up cut off from the roads out of the place go back to being land.
            std::vector<u8> reach(GN, 0);
            std::vector<std::pair<i32, i32>> q;
            for (i32 y = p.y - g.E; y <= p.y + g.E; ++y)
                for (i32 x = p.x - g.E; x <= p.x + g.E; ++x) {
                    if (!in_map(x, y) || cm.tile(x, y).road == 0) continue;
                    const bool rim = x == p.x - g.E || x == p.x + g.E || y == p.y - g.E || y == p.y + g.E;
                    if (had_road[g.at(x, y)] != 0 || rim || road_is_motorway(cm.tile(x, y).road)) {
                        reach[g.at(x, y)] = 1;
                        q.emplace_back(x, y);
                    }
                }
            for (std::size_t k = 0; k < q.size(); ++k) {
                const i32 x = q[k].first, y = q[k].second;
                for (u32 e = 0; e < 4; ++e) {
                    if ((road_edges(cm.tile(x, y).road) & (1u << e)) == 0) continue;
                    const i32 nx = x + kEdgeDx[e], ny = y + kEdgeDy[e];
                    if (!g.in(nx, ny) || !in_map(nx, ny) || reach[g.at(nx, ny)] != 0 || cm.tile(nx, ny).road == 0) continue;
                    reach[g.at(nx, ny)] = 1;
                    q.emplace_back(nx, ny);
                }
            }
            for (i32 y = p.y - g.E; y <= p.y + g.E; ++y)
                for (i32 x = p.x - g.E; x <= p.x + g.E; ++x) {
                    if (!in_map(x, y) || reach[g.at(x, y)] != 0) continue;
                    Tile& t = m.tile(x, y);
                    if (t.road == 0 || road_is_motorway(t.road) || t.track != 0 || t.station != 0 || (t.flags & kTileRoadDeck) != 0) continue;
                    t.road = 0;
                    ++streets_cut;
                }
        }
        for (i32 y = p.y - g.E; y <= p.y + g.E; ++y)
            for (i32 x = p.x - g.E; x <= p.x + g.E; ++x) {
                if (!in_map(x, y) || cm.tile(x, y).road != 0) continue;
                const std::size_t a = g.at(x, y);
                if (g.st[a] == 1 && g.plan[a] == 0) {
                    g.st[a] = 0;
                    g.arms[a] = 0;
                    mark[ti(x, y)] = static_cast<u8>(mark[ti(x, y)] & ~kMarkRoad);
                }
            }
        streets_all += st_tiles;
        plans_all += plan_tiles;
        // ---- Buildings with a site (art-civic's landmarks: api.md 17.5 `site`): the market square, corners and
        // the water first, before the houses take the plots; greens and the edge after ----
        i32 people_site = 0;
        // A building of `type` with its front to edge `face` of tile (x, y)'s neighbour side, slid to fit; true when it stands.
        const auto place_facing = [&](int type, i32 x, i32 y, int face, bool on_park) -> bool {
            const ObjectType& o = ct.objects[static_cast<std::size_t>(type)];
            const int rot = face;
            const i32 fw = (rot & 1) != 0 ? o.fp_h : o.fp_w, fh = (rot & 1) != 0 ? o.fp_w : o.fp_h;
            const i32 base_x = face == 1 ? x - fw + 1 : x, base_y = face == 2 ? y - fh + 1 : y;
            const i32 span = (face == 0 || face == 2) ? fw : fh;
            for (i32 k = 0; k < span; ++k) {
                const i32 tx = (face == 0 || face == 2) ? x - k : base_x, ty = (face == 0 || face == 2) ? base_y : y - k;
                bool ok = true;
                for (i32 j = ty; j < ty + fh && ok; ++j)
                    for (i32 i = tx; i < tx + fw && ok; ++i)
                        ok = g.in(i, j) && in_map(i, j) && (free_at(i, j) || (on_park && g.st[g.at(i, j)] == 3 && cm.tile(i, j).ground == static_cast<u8>(Ground::Park))) &&
                             (cm.tile(i, j).flags & kTileBlocked) == 0;
                if (!ok) continue;
                const CmdResult r = w->execute(cmd::place_object(type, (tx * 2 + fw) * kTileMm / 2, (ty * 2 + fh) * kTileMm / 2, rot, static_cast<i32>(h3(tx, ty, 191) & 0xFFFF)));
                if (!r.ok()) continue;
                for (i32 j = ty; j < ty + fh; ++j)
                    for (i32 i = tx; i < tx + fw; ++i) {
                        mark[ti(i, j)] |= kMarkTown;
                        g.st[g.at(i, j)] = 2;
                        m.tile(i, j).forest_density = 0;
                    }
                people_site += o.population;
                return true;
            }
            return false;
        };
        std::vector<std::pair<int, int>> sited; // (type, how many still to place)
        for (std::size_t k = 0; k < ct.objects.size(); ++k) {
            const ObjectType& o = ct.objects[k];
            // (Its years, class or not; a survivor (keep) stands on after its last year.)
            const bool works = o.site == kSiteNone && o.plot == kPlotIndustry && o.per_people > 0 && o.height_class > 0; // a town's works: at the edge
            // (What stands at the edge, a retail park, a business park, the works, stands on once built: its last year
            // is the last it was built in, and a 2030 town still has its 1990s business park.)
            const bool in_years = (o.year_from == 0 || year >= o.year_from) && (o.year_to == 0 || year <= o.year_to || o.keep || o.site == kSiteEdge || works);
            if ((o.site == kSiteNone && !works) || o.fp_w == 0 || !in_years) continue;
            const int n_s = o.per_people > 0 ? min_of(3, p.people / static_cast<int>(o.per_people)) : (p.rank <= 1 ? 1 : 0);
            if (n_s > 0) sited.emplace_back(static_cast<int>(k), n_s);
        }
        const auto place_sited = [&](u8 site_kind) {
            for (auto& sp : sited) {
                const ObjectType& o = ct.objects[static_cast<std::size_t>(sp.first)];
                if (o.site != site_kind) continue;
                for (i32 dd = 1; dd <= g.E && sp.second > 0; ++dd) // rings out from the middle
                    for (i32 y = p.y - dd; y <= p.y + dd && sp.second > 0; ++y)
                        for (i32 x = p.x - dd; x <= p.x + dd && sp.second > 0; ++x) {
                            if (max_of(abs_of(x - p.x), abs_of(y - p.y)) != dd || !g.in(x, y) || !free_at(x, y) || !today(x, y)) continue;
                            if (h3(x, y, 193 + sp.first) % 3 != 0) continue; // not always the first spot
                            int face = -1;
                            for (int e = 0; e < 4 && face < 0; ++e) {
                                const i32 nx = x + kEdgeDx[e], ny = y + kEdgeDy[e];
                                if (!in_map(nx, ny)) continue;
                                const Tile& nt = cm.tile(nx, ny);
                                if (site_kind == kSiteSquare && nt.ground == static_cast<u8>(Ground::Paving) && g.in(nx, ny) && g.st[g.at(nx, ny)] == 3) face = e;
                                if (site_kind == kSiteWater && (nt.ground == static_cast<u8>(Ground::Water) || (nt.ground == static_cast<u8>(Ground::Paving) && p.kind == kPlacePort))) face = e;
                            }
                            if (site_kind == kSiteCorner) {
                                int rsides = 0, f0 = -1;
                                for (int e = 0; e < 4; ++e)
                                    if (joinable_road(cm.tile(x + kEdgeDx[e], y + kEdgeDy[e]))) {
                                        ++rsides;
                                        if (f0 < 0) f0 = e;
                                    }
                                if (rsides >= 2) face = f0;
                            }
                            if (face < 0) continue;
                            if (place_facing(sp.first, x, y, face, false)) --sp.second;
                        }
            }
        };
        place_sited(kSiteSquare);
        place_sited(kSiteCorner);
        place_sited(kSiteWater);
        // ---- The modern centre's offices and towers, before the houses take its plots: from the middle out, at
        // every free tile beside a street, one facing it (slid along to fit), its class by the distance (the
        // tallest in the middle: the skyline), its period the block's renewal year ----
        i32 cbd_tall = 0, cbd_all = 0;
        if (cbd_r > 0)
            for (i32 dd = 1; dd <= cbd_r; ++dd)
                for (i32 y = p.y - dd; y <= p.y + dd; ++y)
                    for (i32 x = p.x - dd; x <= p.x + dd; ++x) {
                        if (max_of(abs_of(x - p.x), abs_of(y - p.y)) != dd || !in_cbd(x, y) || !g.in(x, y) || !free_at(x, y) || !today(x, y)) continue;
                        if (h3(x / 4, y / 4, 173) % 100 >= 78) continue; // (a block here and there kept as it was)
                        int face = -1;
                        for (int e = 0; e < 4 && face < 0; ++e)
                            if (in_map(x + kEdgeDx[e], y + kEdgeDy[e]) && joinable_road(cm.tile(x + kEdgeDx[e], y + kEdgeDy[e]))) face = e;
                        if (face < 0) continue;
                        const i32 d0 = static_cast<i32>(isqrt64(static_cast<i64>(x - p.x) * (x - p.x) + static_cast<i64>(y - p.y) * (y - p.y)));
                        const i32 dpm = d0 * 1000 / max_of(1, cbd_r);
                        // Renewal years lean recent: most of a centre was rebuilt in the last few decades.
                        const u32 rr = h3(x / 5, y / 5, 171) % 1000;
                        const i32 ry = clamp_of(year - static_cast<i32>(static_cast<i64>(year - 1958) * rr * rr / 1000 * rr / 1000000), 1958, year);
                        // A skyline, not a block of towers: in the middle the tallest now and then among towers and
                        // offices, then mid-rise offices and flats, then four storeys and less toward the old streets.
                        const u32 hk = h3(x / 3, y / 3, 179) % 100;
                        const int cls = p.rank == 0 ? (dpm < 520 ? (hk < 55 ? 6 : hk < 85 ? 5 : 4) : dpm < 800 ? (hk < 40 ? 5 : hk < 85 ? 4 : 3) : (hk < 60 ? 4 : 3))
                                                    : (dpm < 480 ? (hk < 55 ? 5 : 4) : (hk < 60 ? 4 : 3));
                        // Towers in the middle (an office now and then), offices more often further out.
                        const int kind = (h3(x / 3, y / 3, 175) % 10) < (dpm < 550 ? 2 : 5) ? kPlotCentre : kPlotHousing;
                        int type = pick(ry, cls, h3(x / 3, y / 3, 177), 4, 4, kind);
                        if (type < 0 || ct.objects[static_cast<std::size_t>(type)].height_class < min_of(cls, 4)) type = pick(ry, cls, h3(x / 3, y / 3, 177), 4, 4, kind == kPlotCentre ? kPlotHousing : kPlotCentre);
                        if (type < 0 || ct.objects[static_cast<std::size_t>(type)].height_class < min_of(cls, 3)) continue;
                        if (!place_facing(type, x, y, face, false)) continue;
                        ++cbd_all;
                        if (ct.objects[static_cast<std::size_t>(type)].height_class >= 5) ++cbd_tall;
                    }
        if (cbd_all > 0) note("  " + p.name + ": a modern centre of " + std::to_string(cbd_all) + " offices and towers (" + std::to_string(cbd_tall) + " tall)");

        // ---- Houses on the plots beside the streets, nearest the middle first, until the place has its people ----
        struct Plot {
            i64 d;
            i32 x, y;
        };
        std::vector<Plot> plots;
        for (i32 y = p.y - g.E; y <= p.y + g.E; ++y)
            for (i32 x = p.x - g.E; x <= p.x + g.E; ++x) {
                if (!g.in(x, y) || !free_at(x, y)) continue;
                // Beyond today's edge only the ribbon: houses strung along the roads out, with gaps.
                if (!today(x, y) && !(road_d[g.at(x, y)] == 1 && g.built[g.at(x, y)] <= year + 30 && h3(x / 3, y / 3, 149) % 100 < 60)) continue;
                // The youngest ring (built in the last fifteen years) is still filling: lots left open in runs, so a town
                // frays into its fields instead of stopping at a line.
                if (p.rank <= 1 && today(x, y) && g.built[g.at(x, y)] > year - 15 && h3(x / 4, y / 4, 151) % 100 < 45) continue;
                bool by_road = false;
                for (int e = 0; e < 4 && !by_road; ++e) {
                    const i32 nx = x + kEdgeDx[e], ny = y + kEdgeDy[e];
                    by_road = in_map(nx, ny) && joinable_road(cm.tile(nx, ny));
                }
                if (!by_road) continue;
                plots.push_back(Plot{static_cast<i64>(x - p.x) * (x - p.x) + static_cast<i64>(y - p.y) * (y - p.y), x, y});
            }
        std::sort(plots.begin(), plots.end(), [](const Plot& a, const Plot& b) { return a.d != b.d ? a.d < b.d : (a.y != b.y ? a.y < b.y : a.x < b.x); });
        i32 people = 0;
        int placed = 0;
        int extras = 0; // the inn, the school, the smithy, once each
        int pubs = 0, schools = 0;
        const int shed = ct.find_object("shed_cart_a");
        const int allot_in = ct.find_object("prop_town_allotment_a"), play_in = ct.find_object("prop_town_playground_1965_a"); // (art-town's dressing)
        // Amenities of the period (a cinema, a civic hall, a car park, garages: `per` in the registry), up to two each.
        std::vector<int> amen, amen_left;
        for (std::size_t k = 0; k < ct.objects.size(); ++k) {
            const ObjectType& o = ct.objects[k];
            // (A survivor (keep) built before the start year stands on after its last year; works and the like go to the edge, below.)
            const bool in_years_am = o.height_class > 0 && (o.year_from == 0 || year >= o.year_from) && (o.year_to == 0 || year <= o.year_to || o.keep);
            if (o.per_people == 0 || !in_years_am || o.fp_w == 0 || p.rank > 1 || o.site != kSiteNone || o.plot == kPlotIndustry) continue;
            const int n_am = min_of(2, p.people / max_of(1, static_cast<int>(o.per_people)));
            if (n_am <= 0) continue;
            amen.push_back(static_cast<int>(k));
            amen_left.push_back(n_am);
        }
        const int villa = ct.find_object("house_villa_a"), villa_big = ct.find_object("house_1880_villa_a"); // (a 2 x 1, art-civic's 2 x 2)
        for (const Plot& pl : plots) {
            const i32 x = pl.x, y = pl.y;
            if ((cm.tile(x, y).flags & kTileBlocked) != 0) continue;
            int face = -1;
            for (int e = 0; e < 4 && face < 0; ++e) {
                const Tile& nt = cm.tile(x + kEdgeDx[e], y + kEdgeDy[e]);
                if (joinable_road(nt)) face = e;
            }
            if (face < 0) continue;
            // Beside a diagonal street (road on two neighbouring sides, a staircase of chords): a square house
            // turned 45 degrees to face it, so the row runs along the street instead of stepping.
            {
                bool rs[4];
                for (int e = 0; e < 4; ++e) rs[e] = joinable_road(cm.tile(x + kEdgeDx[e], y + kEdgeDy[e]));
                int corner = -1; // the first edge of the pair: (S,E) 0, (E,N) 1, (N,W) 2, (W,S) 3
                const auto chord = [&](int e) {
                    const u8 a = road_edges(cm.tile(x + kEdgeDx[e], y + kEdgeDy[e]).road);
                    return a == 3 || a == 6 || a == 12 || a == 9;
                };
                for (int e = 0; e < 4 && corner < 0; ++e)
                    if (rs[e] && rs[(e + 1) & 3] && !rs[(e + 2) & 3] && !rs[(e + 3) & 3] && chord(e) && chord((e + 1) & 3)) corner = e; // a staircase, not a crossroads' corner
                if (corner >= 0) {
                    const i32 bd = g.built[g.at(x, y)];
                    const i32 bdy = max_of<i32>(1855, min_of<i32>(bd, year));
                    const int ch = p.rank == 0 ? 2 : (p.rank == 1 ? 2 : 1);
                    int type = pick(bdy, ch, h3(x, y, 147), 1, 1, kPlotHousing, true);
                    i32 fx0 = x, fy0 = y, fs = 1;
                    if (type < 0) { // no square cottage of the period: a 2 x 2 (semis and later), on the far side of the plot
                        type = pick(bdy, ch, h3(x, y, 148), 2, 2, kPlotHousing, true);
                        fs = 2;
                        // The square that holds the plot and stays off the street: away from both road edges.
                        fx0 = (corner == 0 || corner == 1) ? x - 1 : x; // road to the east: grow west
                        fy0 = (corner == 1 || corner == 2) ? y - 1 : y; // road to the north: grow south
                    }
                    if (type >= 0) {
                        bool ok = true;
                        for (i32 j = fy0; j < fy0 + fs && ok; ++j)
                            for (i32 i = fx0; i < fx0 + fs && ok; ++i) ok = g.in(i, j) && free_at(i, j);
                        if (ok) {
                            const i32 cxmm = fx0 * kTileMm + fs * kTileMm / 2, cymm = fy0 * kTileMm + fs * kTileMm / 2;
                            const CmdResult r = w->execute(cmd::place_object(type, cxmm, cymm, corner, static_cast<i32>(h3(x, y, 149) & 0xFFFF), 32));
                            if (r.ok()) {
                                ++placed;
                                people += ct.objects[static_cast<std::size_t>(type)].population;
                                for (i32 j = fy0; j < fy0 + fs; ++j)
                                    for (i32 i = fx0; i < fx0 + fs; ++i) {
                                        mark[ti(i, j)] |= kMarkTown;
                                        if (g.in(i, j)) g.st[g.at(i, j)] = 2;
                                    }
                                continue;
                            }
                        }
                    }
                }
            }
            const i32 d = static_cast<i32>(isqrt64(pl.d));
            // The modern centre: from the late 1950s a city's middle (and a big town's) is rebuilt in waves, block by
            // block, into offices and towers; a block's renewal year falls anywhere from 1958 to the start year, so a
            // centre of 2030 mixes the 1960s' slabs, the 1990s' glass and the 2030s' timber; the tallest stand
            // nearest the middle (the skyline). The market square and the landmarks round it stay.
            const bool renewed = in_cbd(x, y) && h3(x / 4, y / 4, 173) % 100 < 88;
            const i32 b = renewed ? max_of<i32>(g.built[g.at(x, y)], 1958 + static_cast<i32>(h3(x / 5, y / 5, 171) % static_cast<u32>(max_of(1, year - 1957)))) : g.built[g.at(x, y)];
            const Style sty = rg_style_of(b);
            int cls_h = 1, max_w = 2, max_h = 2;
            int plot_kind = kPlotHousing;
            if (renewed) {
                const i32 dd = d * 1000 / max_of(1, cbd_r);
                cls_h = p.rank == 0 ? (dd < 380 ? 6 : dd < 700 ? 5 : 4) : (dd < 450 ? 5 : 4);
                max_w = 4;
                max_h = 4;
                plot_kind = (h3(x / 3, y / 3, 175) % 5) < 2 ? kPlotCentre : kPlotHousing; // offices, else towers and flats
            } else if (p.rank == 0) {
                cls_h = d < R / 5 ? 4 : d < R / 3 ? 3 : 2;
                if (sty == kStyleEstate && (h3(x / 6, y / 6, 141) % 4) == 0) cls_h = 4 + static_cast<int>(h3(x / 9, y / 9, 142) % 2); // the estates' flats and towers
                max_w = cls_h >= 3 ? 4 : 3;
                max_h = cls_h >= 3 ? 3 : 2;
                if (d < R / 5) plot_kind = (h3(x / 3, y / 3, 143) % 3) == 0 ? kPlotCentre : kPlotHousing;
            } else if (p.rank == 1) {
                cls_h = d < R / 4 ? 3 : 2;
                if (d < R / 4) plot_kind = (h3(x / 3, y / 3, 143) % 2) == 0 ? kPlotCentre : kPlotHousing;
                max_w = 3;
            } else {
                cls_h = 1;
                max_w = 2;
            }
            if (sty == kStyleTerrace) { max_w = min_of(max_w, 2); }
            // Its period: the ring's year, but not before the oldest house types; a terrace row shares one key
            // (and a row's length varies: a new key every 5 to 12 tiles).
            const i32 built = max_of<i32>(1855, min_of<i32>(b, year));
            const i32 run_len = 5 + static_cast<i32>(h3((face & 1) != 0 ? x : y, 0, 144) % 8);
            const u32 row_key = (face & 1) != 0 ? h3(x, y / run_len, 145) : h3(x / run_len, y, 145);
            int type = -1;
            // The street it faces: a main road in town carries shops (and a pub at its corners).
            const Tile& front = cm.tile(x + kEdgeDx[face], y + kEdgeDy[face]);
            const bool main_front = road_class(front.road) >= kRoadMain;
            int road_sides = 0;
            for (int e = 0; e < 4; ++e) road_sides += joinable_road(cm.tile(x + kEdgeDx[e], y + kEdgeDy[e])) ? 1 : 0;
            if (main_front && p.rank <= 1 && d < R * 2 / 3 && h3(row_key, 1, 151) % 100 < 70) plot_kind = kPlotCentre;
            if (road_sides >= 2 && inn >= 0 && pubs < max_of(1, p.people / 900) && h3(x, y, 153) % 3 == 0 && sty <= kStyleCrescent) {
                type = inn;
                ++pubs;
            }
            // The villa quarter: one side of a market town or city was the better side (big houses in gardens).
            const i32 ang = static_cast<i32>(h3(p.x, p.y, 155) % 4);
            const bool better = p.rank <= 1 && ((ang == 0 && x > p.x + R / 4) || (ang == 1 && x < p.x - R / 4) || (ang == 2 && y > p.y + R / 4) || (ang == 3 && y < p.y - R / 4));
            if (type < 0 && better && villa >= 0 && (sty == kStyleTerrace || sty == kStyleCore) && year >= 1850 && h3(x, y, 157) % 100 < 65 && ct.objects[static_cast<std::size_t>(villa)].built_in(built))
                type = villa_big >= 0 && h3(x, y, 159) % 100 < 50 ? villa_big : villa;
            if (type < 0 && d < R / 2 && !renewed) // (the renewed centre is offices and towers; the amenities stand round it)
                for (std::size_t k = 0; k < amen.size() && type < 0; ++k) {
                    const ObjectType& o = ct.objects[static_cast<std::size_t>(amen[k])];
                    if (amen_left[k] > 0 && (!o.main_road || main_front) && h3(x, y, 161 + static_cast<i64>(k)) % 5 == 0) type = amen[k];
                }
            // A board school in every two thousand people (from 1870), away from the middle.
            if (type < 0 && !renewed && school >= 0 && year >= 1870 && schools < max_of(1, p.people / 2500) && d > R / 3 && d < R * 3 / 4 && h3(x, y, 159) % 40 == 0) {
                type = school;
                ++schools;
            }
            if (p.rank <= 2 && extras < 3 && sty == kStyleCore && d < R / 2 && !renewed) {
                const int want = extras == 0 ? inn : extras == 1 ? school : smithy;
                if (want >= 0 && (h3(x, y, 147) % 3) == 0) {
                    type = want;
                    ++extras;
                }
            }
            if (type < 0) type = pick(built, cls_h, row_key, max_w, max_h, plot_kind);
            if (type < 0 && plot_kind != kPlotHousing) type = pick(built, cls_h, row_key, max_w, max_h, kPlotHousing);
            if (type < 0) type = pick(year, cls_h, row_key, max_w, max_h, kPlotHousing);
            if (type < 0) continue;
            const ObjectType& o = ct.objects[static_cast<std::size_t>(type)];
            const int rot = face;
            const i32 fw = (rot & 1) != 0 ? o.fp_h : o.fp_w, fh = (rot & 1) != 0 ? o.fp_w : o.fp_h;
            // The footprint grows away from the road; along it, centred on the plot when it can, else slid
            // along the street as far as it fits (a staircase street leaves room on one side only).
            i32 x0 = x, y0 = y;
            const auto fits = [&](i32 fw_, i32 fh_, i32& ox, i32& oy) {
                const i32 base_x = face == 1 ? x - fw_ + 1 : x, base_y = face == 2 ? y - fh_ + 1 : y;
                const i32 span = (face == 0 || face == 2) ? fw_ : fh_;
                for (i32 k = 0; k < span; ++k) {
                    const i32 off = ((span - 1) / 2 + ((k & 1) != 0 ? (k + 1) / 2 : -(k / 2)) + span) % span; // centred first, then either way
                    const i32 tx = (face == 0 || face == 2) ? x - off : base_x, ty = (face == 0 || face == 2) ? base_y : y - off;
                    bool ok_ = true;
                    for (i32 j = ty; j < ty + fh_ && ok_; ++j)
                        for (i32 i = tx; i < tx + fw_ && ok_; ++i) ok_ = g.in(i, j) && free_at(i, j);
                    if (ok_) {
                        ox = tx;
                        oy = ty;
                        return true;
                    }
                }
                return false;
            };
            if (!fits(fw, fh, x0, y0)) {
                // A smaller one: down a class, up to 2 x 2.
                type = pick(built, max_of(1, cls_h - 1), row_key + 1, 2, 2, kPlotHousing);
                if (type < 0) type = pick(year, 1, row_key + 2, 2, 2, kPlotHousing);
                if (type < 0) continue;
                const ObjectType& o2 = ct.objects[static_cast<std::size_t>(type)];
                const i32 fw2 = (rot & 1) != 0 ? o2.fp_h : o2.fp_w, fh2 = (rot & 1) != 0 ? o2.fp_w : o2.fp_h;
                if (!fits(fw2, fh2, x0, y0)) continue;
            }
            const ObjectType& ot = ct.objects[static_cast<std::size_t>(type)];
            const i32 fw3 = (rot & 1) != 0 ? ot.fp_h : ot.fp_w, fh3 = (rot & 1) != 0 ? ot.fp_w : ot.fp_h;
            const i64 cxmm = static_cast<i64>(x0) * kTileMm + fw3 * kTileMm / 2, cymm = static_cast<i64>(y0) * kTileMm + fh3 * kTileMm / 2;
            const CmdResult r = w->execute(cmd::place_object(type, static_cast<i32>(cxmm), static_cast<i32>(cymm), rot, static_cast<i32>(row_key & 0xFFFF)));
            if (!r.ok()) {
                ++fail_count[static_cast<std::size_t>(static_cast<int>(r.err) & 255)];
                continue;
            }
            ++placed;
            people += ot.population;
            for (std::size_t k = 0; k < amen.size(); ++k)
                if (amen[k] == type) --amen_left[k];
            for (i32 j = y0; j < y0 + fh3; ++j)
                for (i32 i = x0; i < x0 + fw3; ++i) {
                    mark[ti(i, j)] |= kMarkTown;
                    if (g.in(i, j)) g.st[g.at(i, j)] = 2;
                }
        }
        // ---- Street pieces (art-town's: free objects, placed when the content has them): bunting across the
        // high street, kiosks at corners, bicycles on the high street and the square, planters on the square ----
        {
            const int bunting = ct.find_object("prop_town_bunting_a"), kiosk = ct.find_object("prop_town_kiosk_1935_a"), bikes = ct.find_object("prop_town_bikes_a"),
                      planter = ct.find_object("prop_town_planter_1965_a"), evcharge = ct.find_object("prop_town_evcharge_a"),
                      bikeshare = ct.find_object("prop_town_bikeshare_a"), planter30 = ct.find_object("prop_town_planter_2030_a");
            const auto put_free = [&](int type, i32 x_mm, i32 y_mm, int rot, u32 key) {
                if (type < 0) return;
                MapObject o;
                o.type = static_cast<u16>(type);
                o.rot = static_cast<u8>(rot & 3);
                o.x_mm = x_mm;
                o.y_mm = y_mm;
                o.variant = key;
                m.objects.create(o);
            };
            int n_bunting = 0, n_kiosk = 0, n_bikes = 0, n_planter = 0, n_ev = 0, n_share = 0;
            const int max_ev = max_of(1, p.people / 1500), max_share = max_of(1, p.people / 2500);
            const int max_kiosk = min_of(6, max_of(1, p.people / 1000)), max_bikes = max_of(1, p.people * 2 / 1000), max_planter = 6;
            const i32 core_r = max_of<i32>(6, R / 3);
            for (i32 y = p.y - core_r; y <= p.y + core_r; ++y)
                for (i32 x = p.x - core_r; x <= p.x + core_r; ++x) {
                    if (!in_map(x, y)) continue;
                    const Tile& t = cm.tile(x, y);
                    const u32 key = h3(x, y, 211);
                    const u8 arms = road_edges(t.road);
                    if (joinable_road(t)) {
                        const bool high = road_class(t.road) >= kRoadMain && (arms == 5 || arms == 10);
                        // Bunting over the high street in market towns of 2,000 and more, a line every 3 to 5 tiles.
                        if (high && bunting >= 0 && p.rank <= 1 && p.people > 2000 && year >= 1890 && year <= 2049 && key % 4 == 0)
                            put_free(bunting, x * kTileMm + kHalfTileMm, y * kTileMm + kHalfTileMm, arms == 10 ? 0 : 1, key);
                        if (high && bunting >= 0 && key % 4 == 0) ++n_bunting;
                        // A kiosk at a corner of a junction (1930-1989).
                        const int narms = (arms & 1) + ((arms >> 1) & 1) + ((arms >> 2) & 1) + ((arms >> 3) & 1);
                        if (narms >= 3 && kiosk >= 0 && year >= 1930 && year <= 1989 && n_kiosk < max_kiosk && key % 3 == 0) {
                            const i32 sx = (key >> 4) % 2 == 0 ? 1 : -1, sy = (key >> 5) % 2 == 0 ? 1 : -1;
                            put_free(kiosk, x * kTileMm + kHalfTileMm + sx * 3400, y * kTileMm + kHalfTileMm + sy * 3400, sy > 0 ? 0 : 2, key);
                            ++n_kiosk;
                        }
                        // Chargers for electric cars on the high street's kerb (from 2020).
                        if (high && evcharge >= 0 && year >= 2020 && n_ev < max_ev && key % 9 == 4) {
                            const i32 side = (key >> 6) % 2 == 0 ? 1 : -1;
                            put_free(evcharge, x * kTileMm + kHalfTileMm + (arms == 5 ? side * 3800 : 0), y * kTileMm + kHalfTileMm + (arms == 10 ? side * 3800 : 0), arms == 10 ? (side > 0 ? 0 : 2) : (side > 0 ? 3 : 1), key);
                            ++n_ev;
                        }
                        // A bike-share dock on the high street (from 2015).
                        if (high && bikeshare >= 0 && year >= 2015 && n_share < max_share && key % 9 == 7) {
                            const i32 side = (key >> 6) % 2 == 0 ? 1 : -1;
                            put_free(bikeshare, x * kTileMm + kHalfTileMm + (arms == 5 ? side * 3800 : 0), y * kTileMm + kHalfTileMm + (arms == 10 ? side * 3800 : 0), arms == 10 ? (side > 0 ? 0 : 2) : (side > 0 ? 3 : 1), key);
                            ++n_share;
                        }
                        // Bicycles against the kerb of the high street.
                        if (high && bikes >= 0 && year >= 1890 && n_bikes < max_bikes && key % 9 == 1) {
                            const i32 side = (key >> 6) % 2 == 0 ? 1 : -1;
                            put_free(bikes, x * kTileMm + kHalfTileMm + (arms == 5 ? side * 3800 : 0), y * kTileMm + kHalfTileMm + (arms == 10 ? side * 3800 : 0), arms == 10 ? (side > 0 ? 0 : 2) : (side > 0 ? 3 : 1), key);
                            ++n_bikes;
                        }
                    } else if (t.ground == static_cast<u8>(Ground::Paving) && g.in(x, y) && g.st[g.at(x, y)] == 3) { // the square
                        const int pl_type = year >= 2025 && planter30 >= 0 ? planter30 : planter;
                        if (pl_type >= 0 && year >= 1955 && (year <= 1999 || pl_type == planter30) && n_planter < max_planter && key % 7 == 0) {
                            put_free(pl_type, x * kTileMm + kHalfTileMm, y * kTileMm + kHalfTileMm, 0, key);
                            ++n_planter;
                        } else if (bikes >= 0 && year >= 1890 && n_bikes < max_bikes && key % 11 == 0) {
                            put_free(bikes, x * kTileMm + kHalfTileMm, y * kTileMm + kHalfTileMm, static_cast<int>(key >> 8) & 3, key);
                            ++n_bikes;
                        }
                    }
                }
            (void)n_bunting;
        }
        // ---- The edge frays: allotments, a playing field, a big house in its grounds, a works by the main road ----
        {
            // A free rectangle w x h (tiles) between d0 and d1 from the middle, within two tiles of a road.
            const auto find_area = [&](i32 aw, i32 ah, i32 d0, i32 d1, u32 salt, i32& ox, i32& oy) {
                for (int tries = 0; tries < 60; ++tries) {
                    const u32 r = h3(p.x, p.y, static_cast<i64>(salt) * 64 + tries);
                    const i32 d = d0 + static_cast<i32>(r % static_cast<u32>(max_of(1, d1 - d0)));
                    const int dir = static_cast<int>((r >> 10) % 16);
                    static const i32 c16[16] = {1024, 946, 724, 392, 0, -392, -724, -946, -1024, -946, -724, -392, 0, 392, 724, 946};
                    const i32 cx0 = p.x + d * c16[dir] / 1024 - aw / 2, cy0 = p.y + d * c16[(dir + 12) & 15] / 1024 - ah / 2;
                    bool ok = true, road = false;
                    for (i32 j = cy0 - 1; j <= cy0 + ah && ok; ++j)
                        for (i32 i = cx0 - 1; i <= cx0 + aw && ok; ++i) {
                            const bool inner = i >= cx0 && j >= cy0 && i < cx0 + aw && j < cy0 + ah;
                            if (!g.in(i, j) || !in_map(i, j)) { ok = false; break; }
                            if (inner && (!free_at(i, j) || (cm.tile(i, j).flags & kTileBlocked) != 0 || (mark[ti(i, j)] & (kMarkWater | kMarkRoad)) != 0)) ok = false;
                            if (!inner && joinable_road(cm.tile(i, j))) road = true;
                        }
                    if (ok && road) {
                        ox = cx0;
                        oy = cy0;
                        return true;
                    }
                }
                return false;
            };
            const int allot_plot = ct.find_object("prop_town_allotment_a");
            const auto lay_area = [&](i32 ax, i32 ay, i32 aw, i32 ah, Ground gr, int edge_tree, int inner_tree, int density) {
                for (i32 j = ay; j < ay + ah; ++j)
                    for (i32 i = ax; i < ax + aw; ++i) {
                        g.st[g.at(i, j)] = 3;
                        mark[ti(i, j)] |= kMarkTown;
                        Tile& t = m.tile(i, j);
                        t.ground = static_cast<u8>(gr);
                        t.ground_var = static_cast<u8>((h3(i / 2, j / 2, 181) & 15) << 4);
                        const bool rim = i == ax || j == ay || i == ax + aw - 1 || j == ay + ah - 1;
                        const u32 trk = h3(i, j, 183);
                        if (gr == Ground::Allotment && allot_plot >= 0 && !rim && trk % 9 == 0 && cm.tile_high(i, j) == cm.tile_low(i, j)) { // a plot's shed, frames and beds (art-town)
                            w->execute(cmd::place_object(allot_plot, i * kTileMm + kHalfTileMm, j * kTileMm + kHalfTileMm, static_cast<i32>((trk >> 8) & 3), static_cast<i32>(trk & 0xFFFF)));
                            continue;
                        }
                        if (rim && edge_tree >= 0 && trk % 3 != 0) {
                            t.forest_type = static_cast<u8>(edge_tree + 1);
                            t.forest_density = 160;
                        } else if (!rim && inner_tree >= 0 && static_cast<int>(trk % 100) < density) {
                            t.forest_type = static_cast<u8>(inner_tree + 1);
                            t.forest_density = 110;
                        }
                    }
            };
            const int lime = ct.find_object("tree_lime_a"), oak = ct.find_object("tree_oak_a"), poplar = ct.find_object("tree_poplar_a");
            const int works = ct.find_object("factory_1935_a");
            i32 ax = 0, ay = 0;
            if (p.rank <= 2) {
                const int n_allot = p.rank <= 1 ? 1 : (h3(p.x, p.y, 193) % 2 == 0 ? 1 : 0); // night 5: one block, not two or three (they filled the snow towns' edges)
                for (int k = 0; k < n_allot; ++k)
                    if (find_area(6 + k % 3, 9, R - 4, R + 10, 191 + static_cast<u32>(k), ax, ay)) lay_area(ax, ay, 6 + k % 3, 9, Ground::Allotment, -1, -1, 0);
            }
            if (p.rank <= 1 && year >= 1880 && find_area(12, 9, R - 2, R + 12, 193, ax, ay)) lay_area(ax, ay, 12, 9, Ground::Park, poplar, -1, 0); // the playing field
            if (p.rank <= 1 && find_area(10, 10, R + 2, R + 18, 195, ax, ay)) { // the big house in its park
                lay_area(ax, ay, 10, 10, Ground::Park, lime, oak, 12);
                const int house = villa_big >= 0 ? villa_big : villa;
                if (house >= 0) {
                    const i32 hx = ax + 4, hy = ay + 4, deep = house == villa_big ? 2 : 1;
                    for (i32 oy = 0; oy < deep; ++oy)
                        for (i32 ox = 0; ox < 2; ++ox) m.tile(hx + ox, hy + oy).forest_density = 0;
                    w->execute(cmd::place_object(house, (hx * 2 + 2) * kTileMm / 2, (hy * 2 + deep) * kTileMm / 2, static_cast<i32>(h3(hx, hy, 197) % 4), static_cast<i32>(h3(hx, hy, 199) & 0xFFFF)));
                }
            }
            if (p.rank <= 1 && works >= 0 && year >= 1928 && year <= 1990 && find_area(6, 4, R - 2, R + 8, 201, ax, ay)) {
                const CmdResult r = w->execute(cmd::place_object(works, (ax * 2 + 6) * kTileMm / 2, (ay * 2 + 4) * kTileMm / 2, 0, static_cast<i32>(h3(ax, ay, 203) & 0xFFFF)));
                if (r.ok())
                    for (i32 j = ay; j < ay + 4; ++j)
                        for (i32 i = ax; i < ax + 6; ++i) {
                            g.st[g.at(i, j)] = 2;
                            mark[ti(i, j)] |= kMarkTown;
                        }
            }
        }
        // Greens (a bandstand, a bowling green in a park) and the edge (a cemetery, a football ground, a brewery).
        struct EdgeRoad {
            u32 key;
            i32 x, y;
        };
        std::vector<EdgeRoad> edge_roads;
        for (auto& sp : sited) {
            const ObjectType& o = ct.objects[static_cast<std::size_t>(sp.first)];
            const bool to_edge = o.site == kSiteEdge || (o.site == kSiteNone && o.plot == kPlotIndustry);
            if (sp.second <= 0 || (o.site != kSiteGreen && !to_edge)) continue;
            for (int tries = 0; tries < 80 && sp.second > 0; ++tries) {
                const u32 r = h3(p.x, p.y, 251 + sp.first * 97 + tries);
                if (o.site == kSiteGreen) { // a park tile with the whole footprint in the park
                    const i32 x = p.x - R + static_cast<i32>(r % static_cast<u32>(2 * R + 1)), y = p.y - R + static_cast<i32>((r >> 12) % static_cast<u32>(2 * R + 1));
                    if (!g.in(x, y) || g.st[g.at(x, y)] != 3 || cm.tile(x, y).ground != static_cast<u8>(Ground::Park)) continue;
                    if (place_facing(sp.first, x, y, static_cast<int>((r >> 24) & 3), true)) --sp.second;
                } else { // the edge: a clear site beside a road leaving the town (a main road first), else within reach of one
                    const i32 aw = o.fp_w, ah = o.fp_h;
                    if (tries == 0 && edge_roads.empty())
                        for (i32 y = p.y - g.E; y <= p.y + g.E; ++y)
                            for (i32 x = p.x - g.E; x <= p.x + g.E; ++x) {
                                if (!in_map(x, y) || !joinable_road(cm.tile(x, y))) continue;
                                const i32 dd = max_of(abs_of(x - p.x), abs_of(y - p.y));
                                if (dd < R * 4 / 5 || dd > R + R / 2 + 10) continue;
                                const int cls = road_class(cm.tile(x, y).road);
                                edge_roads.push_back({static_cast<u32>((cls >= kRoadMain ? 0u : 1u) << 28 | (h3(x, y, 307) & 0x0FFFFFFFu)), x, y});
                            }
                    if (tries == 0) std::sort(edge_roads.begin(), edge_roads.end(), [](const EdgeRoad& a, const EdgeRoad& b) { return a.key != b.key ? a.key < b.key : (a.y != b.y ? a.y < b.y : a.x < b.x); });
                    for (int t2 = 0; t2 < 40 && sp.second > 0; ++t2) {
                        const u32 r2 = h3(p.x, p.y, 301 + sp.first * 53 + tries * 40 + t2);
                        i32 x0, y0;
                        const std::size_t ei = static_cast<std::size_t>(tries) * 40 + static_cast<std::size_t>(t2);
                        if (ei < edge_roads.size()) { // beside this road tile, on one of its four sides
                            const EdgeRoad& er = edge_roads[ei];
                            const int sd = static_cast<int>(r2 & 3);
                            x0 = sd == 0 ? er.x + 1 : sd == 1 ? er.x - aw : er.x - aw / 2;
                            y0 = sd == 2 ? er.y + 1 : sd == 3 ? er.y - ah : er.y - ah / 2;
                        } else {
                            const i32 dist = R * 4 / 5 + static_cast<i32>(r2 % static_cast<u32>(max_of<i32>(1, min_of<i32>(g.E - R * 4 / 5 - max_of<i32>(aw, ah), R / 2 + 10))));
                            static const i32 c16[16] = {1024, 946, 724, 392, 0, -392, -724, -946, -1024, -946, -724, -392, 0, 392, 724, 946};
                            const int dir = static_cast<int>((r2 >> 8) % 16);
                            x0 = p.x + dist * c16[dir] / 1024 - aw / 2;
                            y0 = p.y + dist * c16[(dir + 12) & 15] / 1024 - ah / 2;
                        }
                        bool ok = true, road = false;
                        for (i32 j = y0 - 1; j <= y0 + ah && ok; ++j)
                            for (i32 i = x0 - 1; i <= x0 + aw && ok; ++i) {
                                const bool inner = i >= x0 && j >= y0 && i < x0 + aw && j < y0 + ah;
                                if (!g.in(i, j) || !in_map(i, j)) { ok = false; break; }
                                if (inner && (!free_at(i, j) || (cm.tile(i, j).flags & (kTileBlocked | kTileRoadReserve)) != 0 || (mark[ti(i, j)] & (kMarkWater | kMarkRoad)) != 0)) ok = false;
                                if (!inner && joinable_road(cm.tile(i, j))) road = true;
                            }
                        if (!ok || !road) continue;
                        const CmdResult rr = w->execute(cmd::place_object(sp.first, (x0 * 2 + aw) * kTileMm / 2, (y0 * 2 + ah) * kTileMm / 2, 0, static_cast<i32>(r2 & 0xFFFF)));
                        if (!rr.ok()) continue;
                        for (i32 j = y0; j < y0 + ah; ++j)
                            for (i32 i = x0; i < x0 + aw; ++i) {
                                g.st[g.at(i, j)] = 2;
                                mark[ti(i, j)] |= kMarkTown;
                            }
                        --sp.second;
                        break;
                    }
                }
            }
        }
        // The insides of the blocks: back gardens next to the houses; a big open inside is allotments (to 1945)
        // or a green with a playing field (the estates); the town's, never a farmer's.
        {
            std::vector<u8> done(GN, 0);
            for (i32 sy = p.y - g.E; sy <= p.y + g.E; ++sy)
                for (i32 sx = p.x - g.E; sx <= p.x + g.E; ++sx) {
                    const std::size_t a0 = g.at(sx, sy);
                    if (!in_map(sx, sy) || g.st[a0] != 0 || g.plan[a0] != 0 || done[a0] != 0 || !today(sx, sy)) continue;
                    if ((cm.tile(sx, sy).flags & kTileBlocked) != 0) continue;
                    std::vector<std::pair<i32, i32>> q{{sx, sy}};
                    done[a0] = 1;
                    bool edge = false; // it runs out of the built place
                    for (std::size_t k = 0; k < q.size(); ++k)
                        for (int e = 0; e < 4; ++e) {
                            const i32 nx = q[k].first + kEdgeDx[e], ny = q[k].second + kEdgeDy[e];
                            if (!g.in(nx, ny)) { edge = true; continue; }
                            const std::size_t na = g.at(nx, ny);
                            if (done[na] != 0 || g.st[na] != 0 || g.plan[na] != 0 || !in_map(nx, ny) || (cm.tile(nx, ny).flags & kTileBlocked) != 0) continue;
                            if (!today(nx, ny)) { edge = true; continue; }
                            done[na] = 1;
                            q.emplace_back(nx, ny);
                        }
                    if (edge && q.size() > 60) continue; // open country beyond the houses
                    const Style sty = rg_style_of(g.built[a0]);
                    const bool big = q.size() > 40;
                    const i32 t0x = q.front().first, t0y = q.front().second;
                    bool played = false;
                    for (const auto& t : q) {
                        Tile& tl = m.tile(t.first, t.second);
                        bool by_house = false;
                        for (int e = 0; e < 4 && !by_house; ++e) {
                            const i32 nx = t.first + kEdgeDx[e], ny = t.second + kEdgeDy[e];
                            by_house = in_map(nx, ny) && (cm.tile(nx, ny).flags & kTileBlocked) != 0;
                        }
                        Ground gr = Ground::Garden;
                        if (big && !by_house) gr = sty <= kStyleCrescent && q.size() > 90 && h3(t0x, t0y, 181) % 3 == 0 ? Ground::Allotment : (sty <= kStyleCrescent ? Ground::Garden : Ground::Park); // night 5: allotments in few of the big insides (they filled every gap)
                        // The old town's blocks are full: behind the rows, hard yards with privies, sheds and
                        // workshops along the back lanes (not lawn).
                        if (sty <= kStyleTerrace && (by_house || !big)) {
                            gr = Ground::Gravel;
                            const u32 r = h3(t.first, t.second, 173);
                            if (r % 100 < 10 && shed >= 0) {
                                const int st_type = r % 7 == 0 && smithy >= 0 ? smithy : shed;
                                w->execute(cmd::place_object(st_type, t.first * kTileMm + kHalfTileMm, t.second * kTileMm + kHalfTileMm, static_cast<i32>((r >> 8) & 3), static_cast<i32>(r & 0xFFFF)));
                            }
                        }
                        if (gr == Ground::Allotment && allot_in >= 0 && h3(t.first, t.second, 179) % 9 == 0 && cm.tile_high(t.first, t.second) == cm.tile_low(t.first, t.second)) // a plot's shed, frames and beds
                            w->execute(cmd::place_object(allot_in, t.first * kTileMm + kHalfTileMm, t.second * kTileMm + kHalfTileMm, static_cast<i32>(h3(t.first, t.second, 185) & 3), static_cast<i32>(h3(t.first, t.second, 187) & 0xFFFF)));
                        else if (gr == Ground::Park && !played && play_in >= 0 && year >= 1955 && year <= 1999 && sty >= kStyleEstate && h3(t.first, t.second, 189) % 8 == 0 && cm.tile_high(t.first, t.second) == cm.tile_low(t.first, t.second)) { // the estate's playground
                            w->execute(cmd::place_object(play_in, t.first * kTileMm + kHalfTileMm, t.second * kTileMm + kHalfTileMm, static_cast<i32>(h3(t.first, t.second, 185) & 3), static_cast<i32>(h3(t.first, t.second, 187) & 0xFFFF)));
                            played = true;
                        } else if (gr == Ground::Park && h3(t.first, t.second, 175) % 6 == 0) { // a green with trees, not a bare lawn
                            tl.forest_type = static_cast<u8>(ct.find_object(h3(t.first, t.second, 177) % 2 == 0 ? "tree_lime_a" : "tree_oak_a") + 1);
                            tl.forest_density = 120;
                        }
                        tl.ground = static_cast<u8>(gr);
                        tl.ground_var = static_cast<u8>((h3(t.first / 3, t.second / 3, 171) & 15) << 4);
                        g.st[g.at(t.first, t.second)] = 3;
                        mark[ti(t.first, t.second)] |= kMarkTown;
                    }
                }
        }
        // The place's land: what it built on and what it keeps open (squares, parks, gardens behind).
        for (i32 y = p.y - R - 2; y <= p.y + R + 2; ++y)
            for (i32 x = p.x - R - 2; x <= p.x + R + 2; ++x) {
                if (!g.in(x, y) || !in_map(x, y)) continue;
                const std::size_t a = g.at(x, y);
                if (g.st[a] == 3) mark[ti(x, y)] |= kMarkTown;
                // Gardens: open tiles between houses within the built area are the town's (not fields).
                if (g.st[a] == 0 && today(x, y) && g.built[a] <= year) {
                    int near_house = 0;
                    for (int e = 0; e < 4; ++e) {
                        const i32 nx = x + kEdgeDx[e], ny = y + kEdgeDy[e];
                        near_house += in_map(nx, ny) && (cm.tile(nx, ny).flags & kTileBlocked) != 0 ? 1 : 0;
                    }
                    if (near_house >= 2) {
                        mark[ti(x, y)] |= kMarkTown;
                        Tile& t = m.tile(x, y);
                        t.ground = static_cast<u8>(Ground::Garden);
                    }
                }
            }
        // ---- A green town (colour: "a town should read about one third green from 1920 on"). Street trees at the
        // kerb (free objects): limes and beeches in the better streets from 1890, on the main roads in town from 1950
        // and in the modern centre's streets from 1990; birches, cherries and limes on the suburban streets from 1920
        // and on every street built since 1990. Trees on the lawns beside the estates' blocks and in the courtyards
        // of the modern centre; trees round the edge of the squares and greens and a few in their middle ----
        if (p.rank <= 2 && year >= 1890) {
            const int lime_o = ct.find_object("tree_lime_a"), beech_o = ct.find_object("tree_beech_a"), birch_o = ct.find_object("tree_birch_a"),
                      cherry_o = ct.find_object("tree_apple_a"), oak_o = ct.find_object("tree_oak_a");
            const auto ot = [](int t, int f) { return t >= 0 ? t : f; };
            const i32 ang2 = static_cast<i32>(h3(p.x, p.y, 155) % 4);
            const auto better_at = [&](i32 x, i32 y) {
                return p.rank <= 1 && ((ang2 == 0 && x > p.x + R / 4) || (ang2 == 1 && x < p.x - R / 4) || (ang2 == 2 && y > p.y + R / 4) || (ang2 == 3 && y < p.y - R / 4));
            };
            const auto tile_tree = [&](i32 x, i32 y, int type, u8 dens) {
                Tile& t = m.tile(x, y);
                if (t.forest_density != 0 || type < 0) return false;
                t.forest_type = static_cast<u8>(type + 1);
                t.forest_density = dens;
                return true;
            };
            int n_street = 0, n_lawn = 0, n_square = 0;
            for (i32 y = p.y - R - 4; y <= p.y + R + 4; ++y)
                for (i32 x = p.x - R - 4; x <= p.x + R + 4; ++x) {
                    if (!in_map(x, y) || x < 1 || y < 1 || x >= N - 1 || y >= N - 1) continue;
                    const Tile& t = cm.tile(x, y);
                    const u32 key = h3(x, y, 241);
                    const i32 bt = g.in(x, y) ? g.built[g.at(x, y)] : year;
                    if (joinable_road(t) && (mark[ti(x, y)] & kMarkTown) != 0) {
                        const u8 arms = road_edges(t.road);
                        if (arms != 5 && arms != 10) continue; // straight stretches only (not the junctions)
                        const bool main_rd = road_class(t.road) >= kRoadMain && year >= 1950;
                        const bool better_st = better_at(x, y) && year >= 1890;
                        const bool suburb = bt >= 1915 && bt <= year && year >= 1920;
                        const bool newer = bt >= 1990 && year >= 1990;
                        const bool centre = in_cbd(x, y) && year >= 1990;
                        if (!(main_rd || better_st || suburb || newer || centre)) continue;
                        // (every tile: about 8 m apart, a little uneven)
                        for (int side = -1; side <= 1; side += 2) {
                            const u32 k2 = h3(x, y, 243 + side);
                            if (k2 % 100 >= (main_rd || centre ? 85u : 72u)) continue;
                            // Not where a junction's arm leaves on that side.
                            const i32 sx = arms == 5 ? x + side : x, sy = arms == 10 ? y + side : y;
                            if (in_map(sx, sy) && joinable_road(cm.tile(sx, sy))) continue;
                            const u32 kk = k2 % 10;
                            const int type = (main_rd || better_st || centre) ? (kk < 7 ? ot(lime_o, oak_o) : ot(beech_o, oak_o)) : (kk < 3 ? ot(birch_o, oak_o) : kk < 6 ? ot(cherry_o, oak_o) : ot(lime_o, oak_o));
                            if (type < 0) continue;
                            // A marked main road or arterial is drawn 3.7 m to its kerb (roads-engine): its trees stand
                            // 1.5 m into the next tile, where that is open; other streets' trees on the footway at 3.7 m.
                            const bool wide = road_class(t.road) >= kRoadMain && road_surface(t.road) == kSurfaceMarked;
                            if (wide && (!in_map(sx, sy) || (cm.tile(sx, sy).flags & kTileBlocked) != 0 || cm.tile(sx, sy).road != 0 || cm.tile(sx, sy).track != 0 ||
                                         (mark[ti(sx, sy)] & kMarkWater) != 0))
                                continue;
                            const i32 kerb = wide ? kHalfTileMm + 1500 : 3700;
                            MapObject o;
                            o.type = static_cast<u16>(type);
                            o.rot = static_cast<u8>(k2 & 3);
                            o.x_mm = x * kTileMm + kHalfTileMm + (arms == 5 ? side * kerb : static_cast<i32>((k2 >> 8) % 1600) - 800);
                            o.y_mm = y * kTileMm + kHalfTileMm + (arms == 10 ? side * kerb : static_cast<i32>((k2 >> 8) % 1600) - 800);
                            o.variant = k2;
                            m.objects.create(o);
                            ++n_street;
                        }
                        continue;
                    }
                    if ((t.flags & kTileBlocked) != 0 || t.road != 0 || t.track != 0 || (mark[ti(x, y)] & (kMarkWater | kMarkKeep)) != 0 || (mark[ti(x, y)] & kMarkTown) == 0) continue;
                    const u8 gr = t.ground;
                    const bool open_town = gr == static_cast<u8>(Ground::Garden) || gr == static_cast<u8>(Ground::Park) || gr == static_cast<u8>(Ground::Grass);
                    // Squares and greens: round the edge, a few in the middle.
                    if ((gr == static_cast<u8>(Ground::Paving) || gr == static_cast<u8>(Ground::Park)) && g.in(x, y) && g.st[g.at(x, y)] == 3) {
                        bool edge = false;
                        for (int e = 0; e < 4 && !edge; ++e) edge = cm.tile(x + kEdgeDx[e], y + kEdgeDy[e]).ground != gr;
                        if (key % 100 < (edge ? 60u : (gr == static_cast<u8>(Ground::Park) ? 18u : 6u)) && tile_tree(x, y, (key >> 8) % 3 == 0 ? ot(beech_o, oak_o) : ot(lime_o, oak_o), static_cast<u8>(100 + (key >> 16) % 60))) ++n_square;
                        continue;
                    }
                    // Lawns beside the estates' blocks and the centre's courtyards: several trees round each block.
                    if (open_town && ((bt >= 1946 && bt <= 1985 && bt <= year) || in_cbd(x, y))) {
                        bool by_block = false;
                        for (i32 oy = -1; oy <= 1 && !by_block; ++oy)
                            for (i32 ox = -1; ox <= 1 && !by_block; ++ox) by_block = (cm.tile(x + ox, y + oy).flags & kTileBlocked) != 0;
                        if (by_block && key % 100 < 55) {
                            const u32 kk = (key >> 8) % 10;
                            if (tile_tree(x, y, kk < 3 ? ot(cherry_o, oak_o) : kk < 6 ? ot(birch_o, oak_o) : ot(lime_o, oak_o), static_cast<u8>(90 + (key >> 16) % 70))) ++n_lawn;
                        }
                    }
                }
            street_trees += n_street;
            lawn_trees += n_lawn + n_square;
        }
        houses += placed;
        people_all += people + people_site;
        if (p.rank <= 1) {
            char b2[200];
            std::snprintf(b2, sizeof b2, "  %s (%s): radius %d, %d street tiles, %d planned, %d buildings, %d of %d people", p.name.c_str(),
                          p.kind == kPlacePort ? "port" : p.kind == kPlaceIndustrial ? "industrial" : p.kind == kPlaceRiver ? "river" : "inland", R, st_tiles, plan_tiles, placed, people, p.people);
            note(b2);
        }
        if ((oi & 7) == 0) {
            tick(static_cast<u32>(oi * 1000 / max_of<std::size_t>(1, order.size())));
            if (stop()) return;
        }
    }
    char buf[256];
    std::snprintf(buf, sizeof buf, "places: %zu, buildings %d, people %d, street tiles %d, planned %d, station sites %d (%d with clear approaches); layout: %d tidied, %d street tiles cut off", places.size(), houses, people_all, streets_all, plans_all, station_sites, station_ends, tidied_all, streets_cut);
    note(buf);
    std::snprintf(buf, sizeof buf, "green towns: %d street trees, %d trees on lawns, squares and greens", street_trees, lawn_trees);
    note(buf);
    for (int e = 0; e < 256; ++e)
        if (fail_count[static_cast<std::size_t>(e)] > 0) {
            std::snprintf(buf, sizeof buf, "  a building refused %d times: %s", fail_count[static_cast<std::size_t>(e)], err_text(static_cast<Err>(e)));
            note(buf);
        }
}

void Gen::weirs() {
    const int weir = w->content->find_object("weir_a");
    if (weir < 0) return;
    int n = 0;
    for (const River& r : rivers)
        for (std::size_t k = 1; k < r.px.size(); ++k) {
            if (r.level[k] >= r.level[k - 1]) continue;
            const i32 tx = r.px[k - 1] / 4, ty = r.py[k - 1] / 4;
            const i32 dx = r.px[k] - r.px[k - 1], dy = r.py[k] - r.py[k - 1];
            const bool along_x = abs_of(dx) >= abs_of(dy);
            for (i32 s = -r.width[k]; s <= r.width[k]; ++s) {
                const i32 x = along_x ? tx : tx + s, y = along_x ? ty + s : ty;
                if (x < 0 || y < 0 || x >= N || y >= N) continue;
                const Tile& t = static_cast<const Map&>(w->map).tile(x, y);
                if (t.ground != static_cast<u8>(Ground::Water) || t.water_level != r.level[k - 1]) continue;
                MapObject o;
                o.type = static_cast<u16>(weir);
                o.rot = static_cast<u8>(along_x ? 1 : 0);
                o.x_mm = x * kTileMm + kHalfTileMm;
                o.y_mm = y * kTileMm + kHalfTileMm;
                w->map.objects.create(o);
                ++n;
            }
        }
    char buf[80];
    std::snprintf(buf, sizeof buf, "rivers %zu, weir pieces %d", rivers.size(), n);
    note(buf);
}

} // namespace wb::region_impl
