// A road scene for the engine (docs/core/api.md 20): a county map with bus lines in and between
// towns and a lorry line bay to bay, built with the player's own commands, run for a while and
// saved. The engine loads the save to judge road vehicles in motion.
//   wb_road_scene <map.wbmap> <content dir> <out.wbsave> [seconds]
//   wb_road_scene --stress <content dir> [vehicles 3000] [seconds 120] [year 1990] [size 4096] [seed 3] [save.wbsave]
//     the region generator's map with bus lines in and between its towns and that many vehicles on them: the cost
//     of a tick (docs/core/api.md 24; the performance gate)
#include <algorithm>
#include <map>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include <chrono>

#include "wb/api.h"
#include "wb/region.h"
#include "wb/present/road_geom.h"
#include "wb/present/road_pose.h"
#include "wb/tool.h"
#include "wb/road.h"
#include "wb/text.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <time.h>
#endif

using namespace wb;

namespace {

// This thread's CPU time in ms (a tick's cost while the machine is busy with others; wall clock is not).
#ifdef _WIN32
double g_cycles_per_ms = 0;
double thread_ms() {
    ULONG64 c = 0;
    QueryThreadCycleTime(GetCurrentThread(), &c);
    if (g_cycles_per_ms == 0) { // the best of a few short spins (the least interrupted)
        for (int k = 0; k < 8; ++k) {
            const auto t0 = std::chrono::steady_clock::now();
            ULONG64 c0 = 0, c1 = 0;
            QueryThreadCycleTime(GetCurrentThread(), &c0);
            volatile unsigned long long x = 0;
            while (std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() < 20) x = x + 1;
            QueryThreadCycleTime(GetCurrentThread(), &c1);
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            g_cycles_per_ms = std::max(g_cycles_per_ms, static_cast<double>(c1 - c0) / ms);
        }
    }
    return static_cast<double>(c) / g_cycles_per_ms;
}
#else
double thread_ms() {
    timespec ts{};
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts);
    return static_cast<double>(ts.tv_sec) * 1000.0 + static_cast<double>(ts.tv_nsec) / 1e6;
}
#endif

World* g_w = nullptr;

bool ok(const Command& c, const char* what, u32* id = nullptr) {
    const Plan p = g_w->plan(c);
    if (!p.ok()) {
        std::printf("  %s: %s at %d,%d\n", what, err_text(p.problems[0].code), p.problems[0].x, p.problems[0].y);
        return false;
    }
    const CmdResult r = g_w->execute(c);
    if (!r.ok()) {
        std::printf("  %s: %s\n", what, err_text(r.err));
        return false;
    }
    if (id != nullptr) *id = r.id;
    return true;
}

const Town* town_named(const World& w, const char* name) {
    for (u32 i = 0; i < w.towns.slot_count(); ++i)
        if (w.towns.alive_at(i) && w.towns.at(i).name == name) return &w.towns.at(i);
    return nullptr;
}

// A straight road tile for a drive-through stop near (cx, cy), at least `min_d` from it, at most `max_d`.
bool find_stop_tile(const World& w, i32 cx, i32 cy, i32 min_d, i32 max_d, i32& ox, i32& oy, const std::vector<u32>& avoid) {
    i64 best = -1;
    for (i32 y = cy - max_d; y <= cy + max_d; ++y)
        for (i32 x = cx - max_d; x <= cx + max_d; ++x) {
            if (!w.map.has_tile(x, y)) continue;
            const Tile& t = w.map.tile(x, y);
            const u8 e = road_edges(t.road);
            if ((e != 5 && e != 10) || t.track != 0 || t.station != 0 || road_class(t.road) < kRoadStreet) continue;
            const i32 d = std::max(std::abs(x - cx), std::abs(y - cy));
            if (d < min_d || d > max_d) continue;
            bool close_by = false;
            for (const u32 a : avoid) close_by = close_by || std::max(std::abs(w.map.tile_x(a) - x), std::abs(w.map.tile_y(a) - y)) < 6;
            if (close_by) continue;
            const i64 score = static_cast<i64>(std::abs(d - (min_d + max_d) / 2)) * 1000 + y * 7 + x;
            if (best < 0 || score < best) {
                best = score;
                ox = x;
                oy = y;
            }
        }
    return best >= 0;
}

// A free tile beside a road near (cx, cy) for a bay or a depot, opening onto the road.
bool find_off_road(const World& w, i32 cx, i32 cy, i32 r, i32& ox, i32& oy, int& rot) {
    for (i32 d = 0; d <= r; ++d)
        for (i32 y = cy - d; y <= cy + d; ++y)
            for (i32 x = cx - d; x <= cx + d; ++x) {
                if (std::max(std::abs(x - cx), std::abs(y - cy)) != d || !w.map.has_tile(x, y)) continue;
                for (int e = 0; e < 4; ++e) {
                    const Command c = cmd::build_road_depot(x, y, e);
                    if (w.plan(c).ok()) {
                        const Tile& f = w.map.tile(x + kEdgeDx[e], y + kEdgeDy[e]);
                        if (road_edges(f.road) == 5 || road_edges(f.road) == 10 || road_edges(f.road) == 15 || road_edges(f.road) == 7 || road_edges(f.road) == 11 ||
                            road_edges(f.road) == 13 || road_edges(f.road) == 14 || true) {
                            ox = x;
                            oy = y;
                            rot = e;
                            return true;
                        }
                    }
                }
            }
    return false;
}

// The era's road vehicle for a cargo (on sale this year: the most capacity times speed).
int era_vehicle(const char* cargo_id, bool fastest = false) {
    const World& w = *g_w;
    const int cargo = w.content->find_cargo(cargo_id);
    int best = -1;
    i64 score = 0;
    for (std::size_t i = 0; i < w.content->vehicles.size(); ++i) {
        const VehicleType& vt = w.content->vehicles[i];
        if (vt.mode != kModeRoad || vt.cargo != cargo || !vt.on_sale(w.cal.year)) continue;
        const i64 sc = fastest ? static_cast<i64>(vt.max_speed_mm_s) * 1000 + vt.capacity : static_cast<i64>(vt.capacity) * vt.max_speed_mm_s;
        if (best < 0 || sc > score) {
            best = static_cast<int>(i);
            score = sc;
        }
    }
    return best;
}

u32 line_of(const std::vector<u32>& stations, const char* cargo_id, const char* name, bool fastest = false) {
    u32 line = kNoId;
    if (!ok(cmd::create_line(), "line", &line)) return kNoId;
    ok(cmd::set_name(2, line, name), "name");
    for (const u32 s : stations) ok(cmd::line_add_stop(line, s, 0, 0), "stop");
    const int v = era_vehicle(cargo_id, fastest);
    std::printf("  %s: %s\n", name, v >= 0 ? g_w->content->vehicles[static_cast<std::size_t>(v)].id.c_str() : "nothing on sale");
    if (v < 0 || !ok(cmd::line_set_consist(line, {v}), "consist")) return kNoId;
    return line;
}

// A road from an industry's yard edge to the nearest town road, then a bay there.
std::vector<u8> g_net; // the road tiles joined to the first town's stop
bool joined(const World& w, u32 a, u32 b, std::vector<u8>* out);


// Do roads join the two tiles (over arms both ways)?
bool joined(const World& w, u32 a, u32 b, std::vector<u8>* out = nullptr) {
    std::vector<u8> seen(w.map.tile_count(), 0);
    std::vector<u32> todo{a};
    seen[a] = 1;
    while (!todo.empty()) {
        const u32 t = todo.back();
        todo.pop_back();
        if (t == b && out == nullptr) return true;
        const u8 e = road_edges(w.map.tile_at(t).road);
        for (int k = 0; k < 4; ++k) {
            if ((e & (1u << k)) == 0) continue;
            const i32 x = w.map.tile_x(t) + kEdgeDx[k], y = w.map.tile_y(t) + kEdgeDy[k];
            if (!w.map.has_tile(x, y)) continue;
            const u32 n = w.map.tile_index(x, y);
            if (seen[n] != 0 || (road_edges(w.map.tile_at(n).road) & (1u << ((k + 2) & 3))) == 0) continue;
            seen[n] = 1;
            todo.push_back(n);
        }
    }
    if (out != nullptr) *out = seen;
    return false;
}

} // namespace

// Which motorway network (1, 2, ...) each tile's road reaches by road (arms, bridges, links; either way), 0 none.
std::vector<u16> motorway_reach(const World& w) {
    const Map& m = w.map;
    std::vector<u16> seen(m.tile_count(), 0);
    u16 comp = 0;
    for (u32 start = 0; start < m.tile_count(); ++start) {
        if (seen[start] != 0 || !road_is_motorway(m.tile_at(start).road) || road_edges(m.tile_at(start).road) == 0) continue;
        ++comp;
        std::vector<u32> todo{start};
        seen[start] = comp;
        const auto push = [&](i32 x, i32 y) {
            if (!m.has_tile(x, y)) return;
            const u32 n = m.tile_index(x, y);
            if (seen[n] == 0 && m.tile_at(n).road != 0 && !road_is_corridor(m.tile_at(n).road)) seen[n] = comp, todo.push_back(n);
        };
        for (int round = 0; round < 8; ++round) {
            for (const RoadLink& l : m.road_links) { // a link joins the roads at its two ends
                const i32 ax = (2 * l.ax - kHeadingHx[l.heading]) / 4, ay = (2 * l.ay - kHeadingHy[l.heading]) / 4;
                const i32 bx = (2 * l.bx + kHeadingHx[l.heading]) / 4, by = (2 * l.by + kHeadingHy[l.heading]) / 4;
                if (!m.has_tile(ax, ay) || !m.has_tile(bx, by)) continue;
                if (seen[m.tile_index(ax, ay)] == comp) push(bx, by);
                if (seen[m.tile_index(bx, by)] == comp) push(ax, ay);
            }
            while (!todo.empty()) {
                const u32 t = todo.back();
                todo.pop_back();
                const i32 x = m.tile_x(t), y = m.tile_y(t);
                const u16 r = m.tile_at(t).road;
                for (int e = 0; e < 4; ++e)
                    if ((r & (1u << e)) != 0) {
                        push(x + kEdgeDx[e], y + kEdgeDy[e]);
                        const i32 hx = 2 * x + kEdgeHx[e], hy = 2 * y + kEdgeHy[e];
                        for (u32 h = 0; h < 8; ++h) {
                            bool fb = false;
                            const i32 bi = road_bridge_from(m, hx, hy, h, &fb);
                            if (bi >= 0) {
                                const RoadBridge& br = m.road_bridges[static_cast<std::size_t>(bi)];
                                i32 ex = 0, ey = 0;
                                road_bridge_node(br, fb ? 0 : br.pieces, ex, ey);
                                push((2 * ex + kHeadingHx[h]) / 4, (2 * ey + kHeadingHy[h]) / 4);
                            }
                        }
                    }
            }
        }
    }
    return seen;
}
// The motorway network a town's roads reach (within 6 tiles of its centre), 0 none.
u16 town_reach(const World& w, const std::vector<u16>& reach, const Town& t) {
    for (i32 dy = -6; dy <= 6; ++dy)
        for (i32 dx = -6; dx <= 6; ++dx)
            if (w.map.has_tile(t.cx + dx, t.cy + dy) && reach[w.map.tile_index(t.cx + dx, t.cy + dy)] != 0) return reach[w.map.tile_index(t.cx + dx, t.cy + dy)];
    return 0;
}

int stress(int argc, char** argv) {
    const std::string content_dir = argc > 2 ? argv[2] : "content";
    const int want = argc > 3 ? std::atoi(argv[3]) : 3000;
    const int seconds = argc > 4 ? std::atoi(argv[4]) : 120;
    RegionParams rp;
    rp.year = argc > 5 ? std::atoi(argv[5]) : 1990;
    rp.size = argc > 6 ? std::atoi(argv[6]) : 4096;
    rp.seed = argc > 7 ? static_cast<u64>(std::atoll(argv[7])) : 3;
    std::string err;
    ContentPtr content = load_content_dir(content_dir.c_str(), &err);
    if (content == nullptr) {
        std::printf("content: %s\n", err.c_str());
        return 1;
    }
    static World world;
    g_w = &world;
    const auto t0 = std::chrono::steady_clock::now();
    if (!generate_region(rp, content, world, nullptr, &err)) {
        std::printf("region: %s\n", err.c_str());
        return 1;
    }
    World& w = world;
    std::printf("region %d in %d made in %.1f s: %u towns, %zu road bridges, %zu road curves, %zu motorway plans\n", rp.size, rp.year,
                std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(), w.towns.live_count(), w.map.road_bridges.size(), w.map.road_curves.size(),
                w.motorway_plans.size());
    w.companies[0].active = true;
    w.companies[0].unlimited = true;
    // Towns by size; in each, two stops and a depot; a town line, and a line to the next town within 6 km.
    std::vector<const Town*> towns;
    for (u32 i = 0; i < w.towns.slot_count(); ++i)
        if (w.towns.alive_at(i)) towns.push_back(&w.towns.at(i));
    std::sort(towns.begin(), towns.end(), [](const Town* a, const Town* b) { return a->population != b->population ? a->population > b->population : a->cx < b->cx; });
    struct Served {
        i32 x, y;
        u32 a, b, depot;
    };
    std::vector<Served> served;
    std::vector<u32> avoid;
    std::vector<std::pair<u32, u32>> lines; // line, depot
    for (const Town* t : towns) {
        if (served.size() >= 120) break;
        i32 ax = 0, ay = 0, bx = 0, by = 0, dx = 0, dy = 0;
        int drot = 0;
        if (!find_stop_tile(w, t->cx, t->cy, 1, 6, ax, ay, avoid)) continue;
        avoid.push_back(w.map.tile_index(ax, ay));
        if (!find_stop_tile(w, t->cx, t->cy, 4, 14, bx, by, avoid)) continue;
        avoid.push_back(w.map.tile_index(bx, by));
        Served s{t->cx, t->cy, kNoId, kNoId, kNoId};
        if (!ok(cmd::build_road_stop(ax, ay, kPartBusStop, 0, -2), "stop", &s.a) || !ok(cmd::build_road_stop(bx, by, kPartBusStop, 0, -2), "stop", &s.b)) continue;
        if (!find_off_road(w, t->cx, t->cy, 12, dx, dy, drot) || !ok(cmd::build_road_depot(dx, dy, drot), "depot", &s.depot)) continue;
        const u32 l = line_of({s.a, s.b}, "passengers", t->name.c_str());
        if (l != kNoId) lines.push_back({l, s.depot});
        served.push_back(s);
    }
    for (std::size_t i = 0; i < served.size(); ++i) {
        std::size_t best = served.size();
        i32 bd = 0;
        for (std::size_t j = 0; j < served.size(); ++j) {
            if (j == i) continue;
            const i32 d = std::abs(served[i].x - served[j].x) + std::abs(served[i].y - served[j].y);
            if (d < 750 && (best == served.size() || d < bd)) best = j, bd = d;
        }
        if (best == served.size()) continue;
        const u32 l = line_of({served[i].a, served[best].a}, "passengers", "between towns");
        if (l != kNoId) lines.push_back({l, served[i].depot});
    }
    // Lines between the biggest towns, far apart (the motorways' traffic).
    for (std::size_t i = 0; i < served.size() && i < 5; ++i)
        for (std::size_t j = i + 1; j < served.size() && j < 5; ++j) {
            const u32 l = line_of({served[i].a, served[j].a}, "passengers", "between cities");
            if (l != kNoId) lines.push_back({l, served[i].depot});
        }
    // Lines between served towns the same motorway network reaches, the farthest pair of each (its traffic).
    {
        const std::vector<u16> reach = motorway_reach(w);
        std::vector<u16> comp(served.size(), 0);
        for (std::size_t i = 0; i < served.size(); ++i)
            for (const Town* t : towns)
                if (t->cx == served[i].x && t->cy == served[i].y) comp[i] = town_reach(w, reach, *t);
        // the pairs of towns within 2 km of a motorway's tiles, far apart, at most 12, the farthest first
        std::vector<u8> by_mw(served.size(), 0);
        for (std::size_t i = 0; i < served.size(); ++i)
            for (i32 dy = -250; dy <= 250 && by_mw[i] == 0; dy += 5)
                for (i32 dx = -250; dx <= 250 && by_mw[i] == 0; dx += 5)
                    if (w.map.has_tile(served[i].x + dx, served[i].y + dy) && road_is_motorway(w.map.tile(served[i].x + dx, served[i].y + dy).road)) by_mw[i] = 1;
        std::vector<std::pair<i32, std::pair<std::size_t, std::size_t>>> pairs;
        for (std::size_t i = 0; i < served.size(); ++i)
            for (std::size_t j = i + 1; j < served.size(); ++j) {
                if (comp[i] == 0 || comp[i] != comp[j] || by_mw[i] == 0 || by_mw[j] == 0) continue;
                const i32 d = std::abs(served[i].x - served[j].x) + std::abs(served[i].y - served[j].y);
                if (d >= 400) pairs.push_back({-d, {i, j}});
            }
        std::sort(pairs.begin(), pairs.end());
        for (std::size_t k = 0; k < pairs.size() && k < 12; ++k) {
            const std::size_t i = pairs[k].second.first, j = pairs[k].second.second;
            const u32 l = line_of({served[i].a, served[j].a}, "passengers", "on the motorway", true);
            if (l != kNoId) {
                lines.push_back({l, served[i].depot});
                std::printf("  a motorway line (network %u) between towns at %d,%d and %d,%d\n", comp[i], served[i].x, served[i].y, served[j].x, served[j].y);
            }
        }
    }
    // More doors: a depot of its own for each line, near its town (vehicles come out one at a time a door).
    for (std::size_t i = 0; i < lines.size(); ++i) {
        const Served& s = served[i % served.size()];
        i32 dx = 0, dy = 0;
        int drot = 0;
        u32 d = kNoId;
        if (find_off_road(w, s.x + static_cast<i32>(i % 7) - 3, s.y + static_cast<i32>(i % 5) - 2, 16, dx, dy, drot) && ok(cmd::build_road_depot(dx, dy, drot), "depot", &d))
            lines[i].second = d;
    }
    if (lines.empty()) {
        std::printf("no lines\n");
        return 1;
    }
    for (int k = 0; k < want; ++k) {
        const auto& ld = lines[static_cast<std::size_t>(k) % lines.size()];
        const CmdResult r = w.execute(cmd::buy_road_vehicle(ld.first, ld.second));
        (void)r;
    }
    std::printf("%zu towns served, %zu lines, %u road vehicles bought\n", served.size(), lines.size(), w.road_vehicles.live_count());
    // Run: the cost of each tick.
    std::vector<double> ms;
    const int ticks = seconds * static_cast<int>(kTicksPerSecond);
    u64 s0 = 0, st0 = 0, f0 = 0, n0 = 0, c0 = 0;
    const auto arterials = [&]() {
        u32 n = 0;
        for (u32 ti = 0; ti < w.map.tile_count(); ++ti) n += road_class(w.map.tile_at(ti).road) == kRoadArterial ? 1u : 0u;
        return n;
    };
    const u32 arterial0 = arterials();
    const u64 writes0 = w.map.write_version();
    struct TickNote {
        double ms;
        int t;
        u64 searches, states, nets, guide;
    };
    std::vector<TickNote> notes;
    for (int t = 0; t < ticks; ++t) {
        const u64 ns0 = w.road_cache.searches, nst0 = w.road_cache.states, nn0 = w.road_cache.nets_built, ng0 = w.road_cache.guide_gen;
        const auto a = std::chrono::steady_clock::now();
        const double cpu0 = thread_ms();
        w.step();
        notes.push_back({thread_ms() - cpu0, t, w.road_cache.searches - ns0, w.road_cache.states - nst0,
                         w.road_cache.nets_built - nn0, w.road_cache.guide_gen - ng0});
        w.events.clear();
        ms.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count());
        if (ms.back() > 50 || (t + 1) % (30 * 30) == 0) {
            u32 on = 0, queued = 0, noroute = 0;
            for (u32 i = 0; i < w.road_vehicles.slot_count(); ++i)
                if (w.road_vehicles.alive_at(i)) {
                    const RoadVehicle& v = w.road_vehicles.at(i);
                    on += v.state != RoadState::InDepot ? 1u : 0u;
                    queued += v.state == RoadState::Queued ? 1u : 0u;
                    noroute += v.reason == WaitReason::NoRoute ? 1u : 0u;
                }
            std::printf("  t %d: %.1f ms; %u on the road, %u queued, %u no route; searches %llu (states %llu, failed %llu), networks made %llu, road changes %llu since\n", t,
                        ms.back(), on, queued, noroute, static_cast<unsigned long long>(w.road_cache.searches - s0), static_cast<unsigned long long>(w.road_cache.states - st0),
                        static_cast<unsigned long long>(w.road_cache.failed - f0), static_cast<unsigned long long>(w.road_cache.nets_built - n0),
                        static_cast<unsigned long long>(w.road_cache.road_changes - c0));
            n0 = w.road_cache.nets_built;
            c0 = w.road_cache.road_changes;
            s0 = w.road_cache.searches;
            st0 = w.road_cache.states;
            f0 = w.road_cache.failed;
        }
    }
    u32 on_road = 0;
    std::size_t steps = 0;
    for (u32 i = 0; i < w.road_vehicles.slot_count(); ++i)
        if (w.road_vehicles.alive_at(i)) {
            on_road += w.road_vehicles.at(i).state != RoadState::InDepot ? 1u : 0u;
            steps += w.road_vehicles.at(i).path.size();
        }
    {
        u32 mw_tiles = 0, on_mw = 0, mw_ever = 0;
        for (u32 ti = 0; ti < w.map.tile_count(); ++ti) mw_tiles += road_is_motorway(w.map.tile_at(ti).road) && road_edges(w.map.tile_at(ti).road) != 0 ? 1u : 0u;
        for (u32 i = 0; i < w.road_vehicles.slot_count(); ++i)
            if (w.road_vehicles.alive_at(i)) {
                const RoadVehicle& v = w.road_vehicles.at(i);
                if (v.path.empty() || v.state == RoadState::InDepot) continue;
                on_mw += road_step_motorway(w.map, v.path[v.head_idx]) >= 0 ? 1u : 0u;
                bool any = false;
                for (const RoadStep& st : v.path) any = any || road_step_motorway(w.map, st) >= 0;
                for (const u64 p : v.later) any = any || road_is_motorway(w.map.tile_at(static_cast<u32>(p & 0xFFFFFFFFu)).road);
                mw_ever += any ? 1u : 0u;
            }
        u32 ends_joined = 0, ends_open = 0;
        for (i32 y = 0; y < w.map.height(); ++y)
            for (i32 x = 0; x < w.map.width(); ++x) {
                const u16 r = w.map.tile(x, y).road;
                if (!road_is_motorway(r) || road_edges(r) == 0) continue;
                for (int e = 0; e < 4; ++e) {
                    if ((r & (1u << e)) == 0) continue;
                    const i32 nx = x + kEdgeDx[e], ny = y + kEdgeDy[e];
                    if (!w.map.has_tile(nx, ny)) continue;
                    const u16 n = w.map.tile(nx, ny).road;
                    if (road_is_motorway(n) && road_edges(n) != 0) continue;
                    if (road_class(n) != 0 && !road_is_corridor(n) && (n & (1u << ((e + 2) & 3))) != 0) ++ends_joined;
                    else if (!road_bridge_end_at(w.map, 2 * x + kEdgeHx[e], 2 * y + kEdgeHy[e])) {
                        ++ends_open;
                        if (ends_open <= 6) std::printf("  an open motorway end at tile %d,%d edge %d (beyond: road %04x)\n", x, y, e, n);
                    }
                }
            }
        std::printf("motorway ends: %u joined to a road, %u open (or on a bridge)\n", ends_joined, ends_open);
        const std::vector<u16> reach = motorway_reach(w);
        u32 reached = 0;
        for (const Town* t : towns) {
            const u16 c = town_reach(w, reach, *t);
            reached += c != 0 ? 1u : 0u;
            if (c != 0) std::printf("  motorway network %u reaches %s (%u people)\n", c, t->name.c_str(), t->population);
        }
        std::printf("motorway network: %u of %zu towns\n", reached, towns.size());
        std::printf("motorways: %u tiles of centre line, %zu links, %zu plans; %u vehicles on one now, %u with one on their way\n", mw_tiles, w.map.road_links.size(),
                    w.motorway_plans.size(), on_mw, mw_ever);
    }
    { // where the queues are: the chunks with the most queued vehicles, with what their fronts stand on
        std::vector<std::pair<u32, u32>> at; // (chunk, slot)
        for (u32 i = 0; i < w.road_vehicles.slot_count(); ++i)
            if (w.road_vehicles.alive_at(i) && w.road_vehicles.at(i).state == RoadState::Queued && !w.road_vehicles.at(i).path.empty()) {
                const RoadVehicle& v = w.road_vehicles.at(i);
                const u32 ti = v.path[v.head_idx].tile;
                at.push_back({static_cast<u32>((w.map.tile_y(ti) >> 4) * 4096 + (w.map.tile_x(ti) >> 4)), i});
            }
        std::sort(at.begin(), at.end());
        std::vector<std::pair<u32, u32>> counts; // (count, chunk)
        for (std::size_t i = 0; i < at.size();) {
            std::size_t j = i;
            while (j < at.size() && at[j].first == at[i].first) ++j;
            counts.push_back({static_cast<u32>(j - i), at[i].first});
            i = j;
        }
        std::sort(counts.rbegin(), counts.rend());
        u32 still[4] = {0, 0, 0, 0}; // not moved: under 30 s, 30 s to 2 min, 2 to 5 min, longer
        for (const auto& a : at) {
            const u32 st = w.road_vehicles.at(a.second).still;
            ++still[st < 900 ? 0 : st < 3600 ? 1 : st < 9000 ? 2 : 3];
        }
        std::printf("queued: %zu in %zu places of 16 tiles; still under 30 s %u, to 2 min %u, to 5 min %u, longer %u; the most:\n", at.size(), counts.size(), still[0], still[1],
                    still[2], still[3]);
        for (std::size_t k = 0; k < counts.size() && k < 8; ++k) {
            const u32 c = counts[k].second;
            std::printf("  %u at tiles %u..%u, %u..%u:", counts[k].first, (c % 4096) * 16, (c % 4096) * 16 + 15, (c / 4096) * 16, (c / 4096) * 16 + 15);
            int shown = 0;
            for (const auto& a : at) {
                if (a.first != c || shown >= 4) continue;
                const RoadVehicle& v = w.road_vehicles.at(a.second);
                const RoadStep& h = v.path[v.head_idx];
                const u16 r = w.map.tile_at(h.tile).road;
                std::printf(" [%d,%d move %d in %d out %d class %d arms %x%s]", w.map.tile_x(h.tile), w.map.tile_y(h.tile), h.move, h.entry, h.exit, road_class(r), r & 15,
                            h.bridge != 0 ? (h.move == kMoveLink ? " link" : " bridge") : "");
                ++shown;
            }
            std::printf("\n");
        }
    }
    {
        double sum = 0;
        u32 over = 0;
        for (std::size_t k = notes.size() / 2; k < notes.size(); ++k) {
            sum += notes[k].ms;
            over += notes[k].ms > 5.0 ? 1u : 0u;
        }
        std::printf("second half, this thread's CPU time: mean %.3f ms, ticks over 5 ms %u of %zu\n", sum / static_cast<double>(max_of<std::size_t>(1, notes.size() - notes.size() / 2)),
                    over, notes.size() - notes.size() / 2);
    }
    std::sort(notes.begin(), notes.end(), [](const TickNote& x, const TickNote& y) { return x.ms != y.ms ? x.ms > y.ms : x.t < y.t; });
    std::printf("the slowest ticks (this thread's CPU time):");
    for (std::size_t k = 0; k < notes.size() && k < 10; ++k)
        std::printf(" [t %d %.1f ms: %llu searches, %llu states, nets %llu, guide %llu]", notes[k].t, notes[k].ms, static_cast<unsigned long long>(notes[k].searches),
                    static_cast<unsigned long long>(notes[k].states), static_cast<unsigned long long>(notes[k].nets), static_cast<unsigned long long>(notes[k].guide));
    std::printf("\n");
    std::printf("arterial road tiles: %u at the start, %u at the end\n", arterial0, arterials());
    std::printf("map chunk writes: %.1f a tick\n", static_cast<double>(w.map.write_version() - writes0) / max_of(ticks, 1));
    std::printf("searches in all: %llu (states %llu, failed %llu), networks made %llu\n", static_cast<unsigned long long>(w.road_cache.searches),
                static_cast<unsigned long long>(w.road_cache.states), static_cast<unsigned long long>(w.road_cache.failed), static_cast<unsigned long long>(w.road_cache.nets_built));
    std::vector<double> late(ms.begin() + static_cast<std::ptrdiff_t>(ms.size() / 2), ms.end()); // the second half: most are out
    std::sort(late.begin(), late.end());
    double sum = 0;
    for (const double x : late) sum += x;
    if (argc > 8) { // the running game saved, for tools/perf/tick/tickprof.sh
        std::vector<u8> bytes;
        w.save_snapshot(bytes);
        if (std::FILE* sf = std::fopen(argv[8], "wb")) {
            std::fwrite(bytes.data(), 1, bytes.size(), sf);
            std::fclose(sf);
            std::printf("saved %s (%zu bytes)\n", argv[8], bytes.size());
        }
    }
    std::printf("ticks %d: %u on the road at the end, %zu path steps held (%.1f MB); second half: mean %.3f ms, p50 %.3f, p99 %.3f, max %.3f\n", ticks, on_road, steps,
                static_cast<double>(steps * sizeof(RoadStep)) / 1e6, sum / static_cast<double>(late.size()), late[late.size() / 2], late[late.size() * 99 / 100], late.back());
    return 0;
}

// A small scene of every road shape (a town grid with a T and a crossroads, a diagonal with a big curve, a
// dead end, a motorway with a diamond) and buses on it; writes the road geometry's lines and the buses' body
// positions and fronts as CSV (kind,x,y,...) for a picture (tools/look/roads/trace.py).
int trace(int argc, char** argv) {
    const std::string content_dir = argc > 2 ? argv[2] : "content";
    const std::string out = argc > 3 ? argv[3] : "trace.csv";
    std::string err;
    ContentPtr content = load_content_dir(content_dir.c_str(), &err);
    if (content == nullptr) {
        std::printf("content: %s\n", err.c_str());
        return 1;
    }
    Sim sim(content);
    World& w = sim.world();
    g_w = &w;
    w.init(content, 200, 96, 4, 3);
    w.tier = static_cast<u8>(content->find_tier("medium"));
    w.companies[0].active = true;
    w.companies[0].unlimited = true;
    ok(cmd::set_calendar_date(1990, 100), "date");
    tool::RoadDragOptions st;
    // A town grid: streets every 6 tiles, x 10..40, y 10..40.
    for (i32 y = 10; y <= 40; y += 6) ok(tool::drag_road(w.map, tool::Node{20, 2 * y + 1}, tool::Node{82, 2 * y + 1}, st), "grid row");
    for (i32 x = 10; x <= 40; x += 6) ok(tool::drag_road(w.map, tool::Node{2 * x + 1, 20}, tool::Node{2 * x + 1, 82}, st), "grid column");
    // A main road from the grid's east side north-east on a diagonal, a big curve, east to a dead end.
    tool::RoadDragOptions mr;
    mr.cls = kRoadMain;
    ok(tool::drag_road(w.map, tool::Node{82, 2 * 22 + 1}, tool::Node{182, 2 * 22 + 1 + 40}, mr), "main road");
    // A motorway along row 70 with a crossing road at column 100 and a diamond.
    tool::RoadDragOptions mo;
    mo.cls = kRoadMotorway;
    ok(tool::drag_road(w.map, tool::Node{20, 141}, tool::Node{380, 141}, mo), "motorway");
    ok(tool::drag_road(w.map, tool::Node{201, 2 * 40}, tool::Node{201, 2 * 95}, st), "crossing road");
    ok(tool::drag_road(w.map, tool::Node{200, 2 * 40 + 1}, tool::Node{82, 2 * 40 + 1}, st), "to the grid"); // (joins the grid's north-east corner)
    ok(cmd::build_interchange(200, 141, 2), "interchange");
    tool::RoadDragOptions art;
    art.cls = kRoadArterial;
    ok(tool::drag_road(w.map, tool::Node{380, 141}, tool::Node{398, 141}, art), "arterial on from the motorway's end");
    u32 s5 = kNoId;
    ok(cmd::build_road_stop(196, 70, kPartBusStop, 0, -2), "stop", &s5);
    // Stops and buses: round the grid, out along the main road, and onto the motorway.
    u32 s1 = kNoId, s2 = kNoId, s3 = kNoId, s4 = kNoId, dep = kNoId;
    ok(cmd::build_road_stop(13, 16, kPartBusStop, 0, -2), "stop", &s1);
    ok(cmd::build_road_stop(34, 37, kPartBusStop, 0, -2), "stop", &s2);
    ok(cmd::build_road_stop(22, 26, kPartBusStop, 0, -2), "stop", &s3);
    ok(cmd::build_road_stop(100, 90, kPartBusStop, 0, -2), "stop", &s4);
    ok(cmd::build_road_depot(14, 17, kEdgeS), "depot", &dep);
    const int bus = era_vehicle("passengers");
    for (const auto& pair : {std::pair<u32, u32>{s1, s2}, std::pair<u32, u32>{s1, s3}, std::pair<u32, u32>{s2, s4}, std::pair<u32, u32>{s4, s5}}) {
        u32 l = kNoId;
        if (!ok(cmd::create_line(), "line", &l)) continue;
        ok(cmd::line_add_stop(l, pair.first, 0, 0), "stop");
        ok(cmd::line_add_stop(l, pair.second, 0, 0), "stop");
        ok(cmd::line_set_consist(l, {bus}), "consist");
        for (int k = 0; k < 3; ++k) ok(cmd::buy_road_vehicle(l, dep), "bus");
    }
    std::FILE* f = std::fopen(out.c_str(), "w");
    if (f == nullptr) return 1;
    present::RoadGeometry g;
    present::build_road_geometry(w.map, nullptr, 0, 0, w.map.width(), w.map.height(), g);
    for (std::size_t i = 0; i < g.lines.size(); ++i)
        for (const present::RoadSample& smp : g.lines[i].samples)
            std::fprintf(f, "line,%zu,%.3f,%.3f,%d\n", i, smp.pos.x, smp.pos.y, g.lines[i].cls);
    sim.publish();
    for (int t = 0; t < 30 * 600; ++t) {
        sim.step(1);
        if (t % 3 != 0) continue;
        std::shared_ptr<const Snapshot> snap = sim.snapshot();
        for (const present::RoadVehicleView& v : snap->road_vehicles) {
            present::RoadVehiclePose pose;
            present::pose_road_vehicle(snap->map->map, *snap->map->content, v, 1.0, pose);
            if (!pose.visible) continue;
            std::fprintf(f, "car,%u,%.3f,%.3f,%.3f,%.3f,%d\n", v.id, pose.body.pos.x, pose.body.pos.y, pose.body.forward.x, pose.body.forward.y, pose.reversing ? 1 : 0);
        }
    }
    std::fclose(f);
    std::printf("trace written: %s\n", out.c_str());
    return 0;
}

// A road along tile points on a generated region, planned (not built): its bridges, curves and problems.
//   wb_road_scene --probe <content> <seed> <size> <year> <class>[:bx0,by0,bx1,by1] x0 y0 x1 y1 ...
int probe(int argc, char** argv) {
    if (argc < 11) return 1;
    std::string err;
    ContentPtr content = load_content_dir(argv[2], &err);
    if (content == nullptr) return 1;
    RegionParams rp;
    rp.seed = static_cast<u64>(std::atoll(argv[3]));
    rp.size = std::atoi(argv[4]);
    rp.year = std::atoi(argv[5]);
    static World world;
    if (!generate_region(rp, content, world, nullptr, &err)) return 1;
    world.companies[0].active = true;
    world.companies[0].unlimited = true;
    std::vector<std::pair<i32, i32>> pts;
    for (int i = 7; i + 1 < argc; i += 2) pts.push_back({std::atoi(argv[i]) * 8000 + 4000, std::atoi(argv[i + 1]) * 8000 + 4000}); // tile centres
    tool::RoadDragOptions opt;
    opt.cls = std::atoi(argv[6]);
    const Command c = tool::road_polyline(world.map, pts, opt);
    std::vector<RoadBridge> bridges;
    road_bridges_of(c, bridges);
    std::vector<TrackCurve> curves;
    road_curves_of(c, curves);
    { // how much of the route the region has already laid as a motorway (its own plans)
        tool::RoadRoute rr;
        std::vector<RoadItem> items;
        if (road_route_of(c, rr)) tool::road_route_items(rr, items);
        std::size_t laid = 0;
        for (const RoadItem& it : items)
            if (world.map.has_tile(it.x, it.y) && road_is_motorway(world.map.tile(it.x, it.y).road)) ++laid;
        std::printf("%zu of the route's %zu tiles are a motorway already\n", laid, items.size());
    }
    const Plan p = world.plan(c);
    std::printf("%zu bridges, %zu curves, %zu problems\n", bridges.size(), curves.size(), p.problems.size());
    for (const RoadBridge& b : bridges) std::printf("  bridge from %d,%d heading %d, %d pieces, top %.1f m\n", b.hx / 2, b.hy / 2, b.heading, b.pieces, b.top_mm / 1000.0);
    for (const auto& pr : p.problems) std::printf("  problem %s at %d,%d (%d, %d)\n", err_text(pr.code), pr.x, pr.y, pr.n1, pr.n2);
    // class:x0,y0,x1,y1 (e.g. 5:3160,790,3185,810): also the route's pieces in that tile box, with their tiles' ground
    if (const char* box = std::strchr(argv[6], ':'); box != nullptr) {
        ++box;
        int bx0 = 0, by0 = 0, bx1 = 0, by1 = 0;
        tool::RoadRoute rr;
        if (std::sscanf(box, "%d,%d,%d,%d", &bx0, &by0, &bx1, &by1) == 4 && road_route_of(c, rr)) {
            i32 hx = rr.hx, hy = rr.hy;
            for (std::size_t i = 0; i < rr.heads.size(); ++i) {
                const u8 h = rr.heads[i];
                const i32 tx = (2 * hx + kHeadingHx[h]) / 4, ty = (2 * hy + kHeadingHy[h]) / 4;
                if (tx >= bx0 && tx <= bx1 && ty >= by0 && ty <= by1 && world.map.has_tile(tx, ty)) {
                    const Tile& t = world.map.tile(tx, ty);
                    std::printf("  piece %zu node %d,%d heading %d tile %d,%d ground %d water %d low %d high %d road %04x\n", i, hx, hy, h, tx, ty, t.ground, t.water_level,
                                world.map.tile_low(tx, ty), world.map.tile_high(tx, ty), t.road);
                }
                hx += kHeadingHx[h];
                hy += kHeadingHy[h];
            }
        }
    }
    // the tiles along the first leg: ground, water, road
    if (pts.size() >= 2) {
        const i32 x0 = pts[0].first / 8000, y0 = pts[0].second / 8000, x1 = pts[1].first / 8000, y1 = pts[1].second / 8000;
        const i32 n = std::max(std::abs(x1 - x0), std::abs(y1 - y0));
        for (i32 k = 0; k <= n; ++k) {
            const i32 x = x0 + (x1 - x0) * k / std::max(n, 1), y = y0 + (y1 - y0) * k / std::max(n, 1);
            if (!world.map.has_tile(x, y)) continue;
            const Tile& t = world.map.tile(x, y);
            if (t.ground == static_cast<u8>(Ground::Water) || t.road != 0 || t.track != 0)
                std::printf("  %d,%d: ground %d water %d road %04x track %d low %d high %d\n", x, y, t.ground, t.water_level, t.road, t.track, world.map.tile_low(x, y),
                            world.map.tile_high(x, y));
        }
    }
    return 0;
}

// wb_road_scene --links <content> <seed> <size> <year>: each slip link of the region, and whether a vehicle can
// drive onto it (the piece into its start runs in its heading) and off it (the tile beyond its end has the arm).
int links(int argc, char** argv) {
    if (argc < 6) return 1;
    std::string err;
    ContentPtr content = load_content_dir(argv[2], &err);
    if (content == nullptr) return 1;
    RegionParams rp;
    rp.seed = static_cast<u64>(std::atoll(argv[3]));
    rp.size = std::atoi(argv[4]);
    rp.year = std::atoi(argv[5]);
    static World world;
    if (!generate_region(rp, content, world, nullptr, &err)) return 1;
    const Map& m = world.map;
    for (std::size_t i = 0; i < m.road_links.size(); ++i) {
        const RoadLink& l = m.road_links[i];
        const u32 h = l.heading;
        // the tile before A (the link leaves it by the edge at A), and the tile beyond B
        const i32 ax = (2 * l.ax - kHeadingHx[h]) / 4, ay = (2 * l.ay - kHeadingHy[h]) / 4;
        const i32 bx = (2 * l.bx + kHeadingHx[h]) / 4, by = (2 * l.by + kHeadingHy[h]) / 4;
        int out_edge = -1, in_edge = -1;
        for (int e = 0; e < 4; ++e) {
            if (kEdgeHx[e] == l.ax - 2 * ax && kEdgeHy[e] == l.ay - 2 * ay) out_edge = e;
            if (kEdgeHx[e] == l.bx - 2 * bx && kEdgeHy[e] == l.by - 2 * by) in_edge = e;
        }
        const u16 ra = m.has_tile(ax, ay) ? m.tile(ax, ay).road : 0, rb = m.has_tile(bx, by) ? m.tile(bx, by).road : 0;
        bool onto = false;
        if (out_edge >= 0 && (ra & (1u << out_edge)) != 0)
            for (u8 e = 0; e < 4; ++e) {
                u32 dir = 0;
                if (e == out_edge || (ra & (1u << e)) == 0) continue;
                const int pc = road_piece_of(e, static_cast<u8>(out_edge), &dir);
                if (pc >= 0 && kPieceHeading[pc][dir] == h) onto = true;
            }
        const bool off = in_edge >= 0 && (rb & (1u << in_edge)) != 0;
        std::printf("link %zu: %d,%d -> %d,%d heading %u, %.0f m; from tile %d,%d (class %d%s, arms %x, edge %d) %s; to tile %d,%d (class %d%s, arms %x, edge %d) %s\n", i, l.ax, l.ay, l.bx,
                    l.by, h, l.len_mm / 1000.0, ax, ay, road_class(ra), road_is_motorway(ra) ? " motorway" : "", ra & 15, out_edge, onto ? "ONTO ok" : "NO WAY ONTO", bx, by,
                    road_class(rb), road_is_motorway(rb) ? " motorway" : "", rb & 15, in_edge, off ? "OFF ok" : "NO WAY OFF");
        if (!onto || !off) { // the tiles round its loose end
            const i32 lx = onto ? bx : ax, ly = onto ? by : ay;
            for (i32 y = ly - 4; y <= ly + 4; ++y) {
                std::printf("   ");
                for (i32 x = lx - 4; x <= lx + 4; ++x) {
                    if (!m.has_tile(x, y)) continue;
                    const Tile& t = m.tile(x, y);
                    std::printf(" %d:%x%s%s%s", road_class(t.road), t.road & 15, road_is_motorway(t.road) ? "M" : "", (t.flags & kTileRoadDeck) != 0 ? "d" : "", t.owner == 0xFF ? "a" : "");
                }
                std::printf("   (y %d)\n", y);
            }
        }
    }
    return 0;
}

// --dump <content dir> <save.wbsave | map.wbmap> x0 y0 x1 y1 [picture.ppm]: the roads of an area as text (3 x 3 characters a tile:
// arms as | and -, the middle the class 1-5, a junction's kind S/L/R, '#' a layout break), and the map's break count.
int dump(int argc, char** argv) {
    if (argc < 8) {
        std::printf("usage: wb_road_scene --dump <content dir> <save.wbsave|map.wbmap> x0 y0 x1 y1\n");
        return 1;
    }
    std::string err, bytes;
    ContentPtr content = load_content_dir(argv[2], &err);
    if (content == nullptr || !read_file(argv[3], bytes)) {
        std::printf("cannot load: %s\n", err.c_str());
        return 1;
    }
    Sim sim(content);
    const std::string path = argv[3];
    const bool is_map = path.size() > 6 && path.substr(path.size() - 6) == ".wbmap";
    if (!(is_map ? sim.load_map(bytes, &err) : sim.load_state(reinterpret_cast<const u8*>(bytes.data()), bytes.size(), &err))) {
        std::printf("load: %s\n", err.c_str());
        return 1;
    }
    const Map& m = sim.world().map;
    std::printf("map name '%s', world seed %llu, year %d\n", m.name.c_str(), static_cast<unsigned long long>(sim.world().seed), sim.world().cal.year);
    const i32 x0 = std::atoi(argv[4]), y0 = std::atoi(argv[5]), x1 = std::atoi(argv[6]), y1 = std::atoi(argv[7]);
    i32 sq = 0, touch = 0, appr = 0, kinds[4] = {0, 0, 0, 0};
    for (i32 y = 0; y < m.height(); ++y)
        for (i32 x = 0; x < m.width(); ++x) {
            const u16 r = m.tile(x, y).road;
            if (!road_ordinary(r)) continue;
            const RoadLayout l = road_layout_on(m, x, y);
            sq += l == RoadLayout::Square;
            touch += l == RoadLayout::JunctionsTouch;
            appr += l == RoadLayout::JunctionApproach;
            ++kinds[static_cast<int>(road_junction_kind(m, x, y))];
        }
    {
        i32 seen = 0;
        std::printf("some square breaks:");
        for (i32 y = 0; y < m.height(); ++y)
            for (i32 x = 0; x < m.width(); ++x)
                if (road_ordinary(m.tile(x, y).road) && road_layout_on(m, x, y) == RoadLayout::Square && (seen++ % 397) == 0)
                    std::printf(" %d,%d:c%d%s", x, y, road_class(m.tile(x, y).road), m.tile(x, y).owner == 0xFF ? "" : "o");
        std::printf("\n");
    }
    {
        // Which towns the roads join (tiles joined by arms, bridges and slip links: one network or several).
        const i32 W = m.width(), H = m.height();
        std::vector<i32> par(static_cast<std::size_t>(W) * static_cast<std::size_t>(H), -1);
        const auto find = [&](i32 a) {
            while (par[static_cast<std::size_t>(a)] >= 0 && par[static_cast<std::size_t>(a)] != a) {
                const i32 p2 = par[static_cast<std::size_t>(par[static_cast<std::size_t>(a)])];
                if (p2 >= 0) par[static_cast<std::size_t>(a)] = p2;
                a = par[static_cast<std::size_t>(a)];
            }
            return a;
        };
        const auto unite = [&](i32 a, i32 b) {
            a = find(a);
            b = find(b);
            if (a != b) par[static_cast<std::size_t>(std::max(a, b))] = std::min(a, b);
        };
        for (i32 i = 0; i < W * H; ++i)
            if (m.tile_at(static_cast<u32>(i)).road != 0) par[static_cast<std::size_t>(i)] = i;
        for (i32 y = 0; y < H; ++y)
            for (i32 x = 0; x < W; ++x) {
                const u16 r = m.tile(x, y).road;
                if ((r & 2) != 0 && x + 1 < W && m.tile(x + 1, y).road != 0) unite(y * W + x, y * W + x + 1);
                if ((r & 4) != 0 && y + 1 < H && m.tile(x, y + 1).road != 0) unite(y * W + x, (y + 1) * W + x);
            }
        const auto node_tiles = [&](i32 hx, i32 hy, std::vector<i32>& out) {
            for (i32 dy = -1; dy <= 1; ++dy)
                for (i32 dx = -1; dx <= 1; ++dx) {
                    const i32 tx = (hx + dx) / 2, ty = (hy + dy) / 2;
                    if (m.has_tile(tx, ty) && m.tile(tx, ty).road != 0 && std::abs(2 * tx + 1 - hx) <= 1 && std::abs(2 * ty + 1 - hy) <= 1) out.push_back(ty * W + tx);
                }
        };
        const auto join_nodes = [&](i32 ax, i32 ay, i32 bx, i32 by) {
            std::vector<i32> a, b;
            node_tiles(ax, ay, a);
            node_tiles(bx, by, b);
            for (const i32 p : a)
                for (const i32 q : b) unite(p, q);
        };
        for (const RoadBridge& b : m.road_bridges) {
            i32 ex = 0, ey = 0;
            road_bridge_node(b, b.pieces, ex, ey);
            join_nodes(b.hx, b.hy, ex, ey);
        }
        for (const RoadLink& l : m.road_links) join_nodes(l.ax, l.ay, l.bx, l.by);
        const World& w = sim.world();
        std::vector<std::pair<i32, std::string>> towns; // (component, name and people)
        std::map<i32, i64> people_in;
        for (u32 k = 0; k < w.towns.slot_count(); ++k) {
            if (!w.towns.alive_at(k)) continue;
            const Town& t = w.towns.at(k);
            i32 comp = -1;
            for (i32 r = 0; r <= 8 && comp < 0; ++r)
                for (i32 dy = -r; dy <= r && comp < 0; ++dy)
                    for (i32 dx = -r; dx <= r && comp < 0; ++dx)
                        if (m.has_tile(t.cx + dx, t.cy + dy) && road_ordinary(m.tile(t.cx + dx, t.cy + dy).road)) comp = find((t.cy + dy) * W + t.cx + dx);
            towns.emplace_back(comp, t.name + " (" + std::to_string(t.population) + ")");
            people_in[comp] += t.population;
        }
        i32 main_comp = -2;
        i64 most = -1;
        for (const auto& kv : people_in)
            if (kv.second > most) most = kv.second, main_comp = kv.first;
        i32 joined = 0;
        std::string off;
        for (const auto& tn : towns) {
            if (tn.first == main_comp) ++joined;
            else if (off.size() < 900) off += " " + tn.second + (tn.first < 0 ? "[no road]" : "");
        }
        std::printf("towns on the main road network: %d of %zu; not:%s\n", joined, towns.size(), off.c_str());
    }
    std::printf("map %d x %d: road tiles breaking the rules: square %d, junctions touching %d, bend at a junction %d; junctions small %d, lights %d, roundabouts %d\n",
                m.width(), m.height(), sq, touch, appr, kinds[1], kinds[2], kinds[3]);
    if (argc >= 9) { // a picture of the area: 8 pixels a tile, north at the top (PPM)
        const i32 P = 8, W = (x1 - x0 + 1) * P, H = (y1 - y0 + 1) * P;
        std::vector<u8> img(static_cast<std::size_t>(W) * static_cast<std::size_t>(H) * 3, 0);
        const auto put = [&](i32 px, i32 py, u8 r, u8 g, u8 b) {
            if (px < 0 || py < 0 || px >= W || py >= H) return;
            u8* q = &img[(static_cast<std::size_t>(py) * static_cast<std::size_t>(W) + static_cast<std::size_t>(px)) * 3];
            q[0] = r, q[1] = g, q[2] = b;
        };
        for (i32 y = y0; y <= y1; ++y)
            for (i32 x = x0; x <= x1; ++x) {
                if (!m.has_tile(x, y)) continue;
                const Tile& t = m.tile(x, y);
                const i32 bx = (x - x0) * P, by = (y1 - y) * P;
                u8 r = 96, g = 128, b = 72; // land
                if (t.ground == static_cast<u8>(Ground::Water)) r = 60, g = 90, b = 140;
                if ((t.flags & kTileBlocked) != 0) r = 150, g = 130, b = 120; // a building
                if (t.track != 0) r = 120, g = 90, b = 60;
                for (i32 j = 0; j < P; ++j)
                    for (i32 i = 0; i < P; ++i) put(bx + i, by + j, r, g, b);
                const u16 rd = t.road;
                if (road_class(rd) == kRoadNone) continue;
                const bool mw = road_is_motorway(rd);
                const u8 c = mw ? 70 : static_cast<u8>(40 + 10 * road_class(rd));
                if (mw && road_edges(rd) == 0) { // corridor
                    for (i32 j = 0; j < P; ++j)
                        for (i32 i = 0; i < P; ++i) put(bx + i, by + j, 110, 120, 100);
                    continue;
                }
                const bool bad = road_ordinary(rd) && road_layout_on(m, x, y) != RoadLayout::Ok;
                const RoadJunctionKind k = road_junction_kind(m, x, y);
                u8 cr = c, cg = c, cb = c;
                if (k == RoadJunctionKind::Lights) cr = 220, cg = 180, cb = 40;
                if (k == RoadJunctionKind::Roundabout) cr = 60, cg = 170, cb = 220;
                if (bad) cr = 230, cg = 40, cb = 40;
                const i32 w2 = road_class(rd) >= kRoadMain ? 2 : 1; // half width in pixels from the middle
                for (i32 j = P / 2 - w2; j < P / 2 + w2; ++j)
                    for (i32 i = P / 2 - w2; i < P / 2 + w2; ++i) put(bx + i, by + j, cr, cg, cb);
                for (u32 e = 0; e < 4; ++e) {
                    if ((road_edges(rd) & (1u << e)) == 0) continue;
                    for (i32 s = 0; s < P / 2 + 1; ++s)
                        for (i32 o = -w2; o < w2; ++o) {
                            const i32 px = e == 1 ? bx + P / 2 + s : (e == 3 ? bx + P / 2 - s : bx + P / 2 + o);
                            const i32 py = e == 0 ? by + P / 2 + s : (e == 2 ? by + P / 2 - s : by + P / 2 + o);
                            put(px, py, cr, cg, cb);
                        }
                }
            }
        FILE* f = std::fopen(argv[8], "wb");
        if (f != nullptr) {
            std::fprintf(f, "P6\n%d %d\n255\n", W, H);
            std::fwrite(img.data(), 1, img.size(), f);
            std::fclose(f);
            std::printf("picture %s: %d x %d\n", argv[8], W, H);
        }
        return 0;
    }
    for (i32 y = y1; y >= y0; --y) { // north (y+) at the top
        std::string row[3];
        for (i32 x = x0; x <= x1; ++x) {
            const u16 r = m.has_tile(x, y) ? m.tile(x, y).road : 0;
            const u8 e = road_edges(r);
            const bool any = road_class(r) != kRoadNone;
            char mid = any ? static_cast<char>('0' + road_class(r)) : '.';
            const RoadJunctionKind k = road_junction_kind(m, x, y);
            if (k == RoadJunctionKind::Small) mid = 'S';
            if (k == RoadJunctionKind::Lights) mid = 'L';
            if (k == RoadJunctionKind::Roundabout) mid = 'R';
            if (any && m.has_tile(x, y) && (m.tile(x, y).flags & kTileBlocked) != 0) mid = 'B';
            const bool bad = road_ordinary(r) && road_layout_on(m, x, y) != RoadLayout::Ok;
            const char c = bad ? '#' : ' ';
            row[0] += std::string(1, c) + ((e & 4) ? "|" : " ") + std::string(1, c);
            row[1] += std::string((e & 8) ? "-" : " ") + mid + ((e & 2) ? "-" : " ");
            row[2] += std::string(1, c) + ((e & 1) ? "|" : " ") + std::string(1, c);
        }
        std::printf("%5d %s\n      %s\n      %s\n", y, row[0].c_str(), row[1].c_str(), row[2].c_str());
    }
    std::printf("      x from %d (3 characters a tile)\n", x0);
    return 0;
}

int main(int argc, char** argv) {
    if (argc > 1 && std::string(argv[1]) == "--dump") return dump(argc, argv);
    if (argc > 1 && std::string(argv[1]) == "--links") return links(argc, argv);
    if (argc > 1 && std::string(argv[1]) == "--probe") return probe(argc, argv);
    if (argc > 1 && std::string(argv[1]) == "--stress") return stress(argc, argv);
    if (argc > 1 && std::string(argv[1]) == "--trace") return trace(argc, argv);
    if (argc < 4) {
        std::printf("usage: wb_road_scene <map.wbmap> <content dir> <out.wbsave> [seconds]\n");
        return 1;
    }
    std::string err, text;
    ContentPtr content = load_content_dir(argv[2], &err);
    if (content == nullptr) {
        std::printf("content: %s\n", err.c_str());
        return 1;
    }
    Sim sim(content);
    if (!read_file(argv[1], text) || !sim.load_map(text, &err)) {
        std::printf("map: %s\n", err.c_str());
        return 1;
    }
    const int seconds = argc > 4 ? std::atoi(argv[4]) : 240;
    World& w = sim.world();
    g_w = &w;
    w.companies[0].money = 2000000;
    std::vector<u32> used;
    // 1. A bus line across Madderbridge: two drive-through stops 10 to 22 tiles from the centre on either side.
    const Town* big = town_named(w, "Madderbridge");
    const Town* other = town_named(w, "Elmby");
    if (big == nullptr) big = &w.towns.at(0);
    i32 ax = 0, ay = 0, bx = 0, by = 0;
    u32 sa = kNoId, sb = kNoId, sc = kNoId, depot = kNoId;
    if (find_stop_tile(w, big->cx - 12, big->cy, 0, 8, ax, ay, used) && ok(cmd::build_road_stop(ax, ay, kPartBusStop, 0, -2), "west stop", &sa)) used.push_back(w.map.tile_index(ax, ay));
    if (find_stop_tile(w, big->cx + 12, big->cy, 0, 8, bx, by, used) && ok(cmd::build_road_stop(bx, by, kPartBusStop, 0, -2), "east stop", &sb)) used.push_back(w.map.tile_index(bx, by));
    i32 dx = 0, dy = 0;
    int drot = 0;
    if (find_off_road(w, big->cx, big->cy, 12, dx, dy, drot)) ok(cmd::build_road_depot(dx, dy, drot), "depot", &depot);
    std::printf("Madderbridge stops at %d,%d and %d,%d, depot at %d,%d\n", ax, ay, bx, by, dx, dy);
    const u32 town_line = sa != kNoId && sb != kNoId ? line_of({sa, sb}, "passengers", "Madderbridge cross-town") : kNoId;
    for (int k = 0; k < 3 && town_line != kNoId; ++k) ok(cmd::buy_road_vehicle(town_line, depot), "bus");
    // 2. A bus to Elmby, if a road leads there.
    if (other != nullptr) {
        i32 ex = 0, ey = 0;
        if (find_stop_tile(w, other->cx, other->cy, 0, 10, ex, ey, used) && ok(cmd::build_road_stop(ex, ey, kPartBusStop, 0, -2), "Elmby stop", &sc)) {
            used.push_back(w.map.tile_index(ex, ey));
            const u32 l2 = line_of({sb, sc}, "passengers", "Madderbridge - Elmby");
            for (int k = 0; k < 2 && l2 != kNoId; ++k) ok(cmd::buy_road_vehicle(l2, depot), "bus to Elmby");
            std::printf("Elmby stop at %d,%d\n", ex, ey);
        }
    }
    if (sa != kNoId) joined(w, w.map.tile_index(ax, ay), 0xFFFFFFFFu, &g_net);
    // 3. Lorries: the nearest pair of a producer and its taker with roads near both.
    struct Pair {
        const char* from;
        const char* to;
        const char* lorry;
    };
    const Pair pairs[] = {{"iron_mine", "steel_mill", "iron_ore"}, {"colliery", "power_station", "coal"}, {"farm", "flour_mill", "grain"},
                          {"forest", "sawmill", "wood"}};
    for (const Pair& pr : pairs) {
        const Industry* a = nullptr;
        const Industry* b = nullptr;
        for (u32 i = 0; i < w.industries.slot_count(); ++i) {
            if (!w.industries.alive_at(i)) continue;
            const std::string& id = content->industries[w.industries.at(i).type].id;
            if (id == pr.from && a == nullptr) a = &w.industries.at(i);
            if (id == pr.to && b == nullptr) b = &w.industries.at(i);
        }
        if (a == nullptr || b == nullptr) continue;
        // Bays beside each yard, joined to the road network with the road tool.
        u32 st[2] = {kNoId, kNoId};
        const Industry* ends[2] = {a, b};
        bool good = true;
        for (int k = 0; k < 2 && good; ++k) {
            const IndustryType& it = content->industries[ends[k]->type];
            const i32 cx = ends[k]->x + it.fp_w / 2;
            const i32 cy = ends[k]->y - 2; // south of the yard
            // A road from the bay's front to the network (the nearest network tile a road can reach), then the bay facing it.
            const i32 fx = cx, fy = cy - 1;
            std::vector<std::pair<i64, u32>> cands;
            for (i32 yy = cy - 60; yy <= cy + 60; ++yy)
                for (i32 xx = cx - 60; xx <= cx + 60; ++xx)
                    if (w.map.has_tile(xx, yy) && w.map.tile(xx, yy).road != 0 && w.map.tile(xx, yy).track == 0 && (g_net.empty() || g_net[w.map.tile_index(xx, yy)] != 0))
                        cands.emplace_back(std::abs(xx - fx) + std::abs(yy - fy), w.map.tile_index(xx, yy));
            std::sort(cands.begin(), cands.end());
            tool::RoadDragOptions routed;
            routed.route = true;
            good = false;
            for (std::size_t c = 0; c < cands.size() && c < 40 && !good; c += 4) {
                const Command road = tool::drag_road(w.map, fx, fy, w.map.tile_x(cands[c].second), w.map.tile_y(cands[c].second), routed);
                good = w.plan(road).ok() && ok(road, "lorry road");
            }
            if (!good) {
                const Plan p0 = cands.empty() ? Plan() : w.plan(tool::drag_road(w.map, fx, fy, w.map.tile_x(cands[0].second), w.map.tile_y(cands[0].second), routed));
                std::printf("  %s: no road to the network from %d,%d (%zu candidates; nearest: %s at %d,%d)\n", k == 0 ? pr.from : pr.to, fx, fy, cands.size(),
                            p0.problems.empty() ? "-" : err_text(p0.problems[0].code), p0.problems.empty() ? 0 : p0.problems[0].x, p0.problems.empty() ? 0 : p0.problems[0].y);
            }
            good = good && ok(cmd::build_road_stop(cx, cy, kPartLorryBay, kEdgeS, -2), "lorry bay", &st[k]);
        }
        if (!good) continue;
        {
            const Station* s0 = w.stations.get(st[0]);
            const Station* s1 = w.stations.get(st[1]);
            const u32 f0 = w.map.tile_index(s0->parts[0].x0, s0->parts[0].y0 - 1);
            const u32 f1 = w.map.tile_index(s1->parts[0].x0, s1->parts[0].y0 - 1);
            if (!joined(w, f0, f1)) {
                std::printf("  %s and %s: no road joins them; laying one\n", pr.from, pr.to);
                const i32 x0 = w.map.tile_x(f0), y0 = w.map.tile_y(f0), x1 = w.map.tile_x(f1), y1 = w.map.tile_y(f1);
                tool::RoadDragOptions late;
                late.bend_late = true;
                late.cls = kRoadMain;
                tool::RoadDragOptions early;
                early.cls = kRoadMain;
                early.route = true;
                if (!ok(tool::drag_road(w.map, x0, y0, x1, y1, early), "country road") && !ok(tool::drag_road(w.map, x0, y0, x1, y1, late), "country road (late bend)")) continue;
            }
        }
        const u32 l = line_of({st[0], st[1]}, pr.lorry, "Lorries");
        // Their own depot by the first bay.
        const Station* first = w.stations.get(st[0]);
        u32 ldepot = kNoId;
        i32 lx = 0, ly = 0;
        int lrot = 0;
        if (first != nullptr && find_off_road(w, first->parts[0].x0, first->parts[0].y0, 8, lx, ly, lrot)) ok(cmd::build_road_depot(lx, ly, lrot), "lorry depot", &ldepot);
        u32 bought[3] = {kNoId, kNoId, kNoId};
        for (int k = 0; k < 3 && l != kNoId; ++k) ok(cmd::buy_road_vehicle(l, ldepot), "lorry", &bought[k]);
        sim.step(60);
        const RoadVehicle* probe = w.road_vehicles.get(bought[0]);
        const bool route = probe != nullptr && probe->reason != WaitReason::NoRoute;
        std::printf("lorries %s to %s, depot at %d,%d: %s\n", pr.from, pr.to, lx, ly, route ? "they have a route" : "no road joins them");
        if (route) break;
        for (const u32 b2 : bought) ok(cmd::road_vehicle_to_depot(b2, ldepot), "back"), ok(cmd::sell_road_vehicle(b2), "sell");
    }
    // No industry pair a road reaches: lorries between the two towns' bays (goods for the shops).
    bool lorries = false;
    for (u32 i = 0; i < w.road_vehicles.slot_count(); ++i) lorries = lorries || (w.road_vehicles.alive_at(i) && w.road_vehicles.at(i).line != kNoId && w.lines.get(w.road_vehicles.at(i).line)->name == "Lorries");
    if (!lorries && sb != kNoId && sc != kNoId) {
        u32 bays[2] = {kNoId, kNoId};
        const Station* ends[2] = {w.stations.get(sb), w.stations.get(sc)};
        for (int k = 0; k < 2; ++k) {
            i32 lx = 0, ly = 0;
            int lrot = 0;
            if (ends[k] != nullptr && find_off_road(w, ends[k]->parts[0].x0, ends[k]->parts[0].y0, 6, lx, ly, lrot))
                ok(cmd::build_road_stop(lx, ly, kPartLorryBay, lrot, static_cast<i32>(k == 0 ? sb : sc)), "goods bay", &bays[k]);
        }
        if (bays[0] != kNoId && bays[1] != kNoId) {
            const u32 l = line_of({bays[0], bays[1]}, "goods", "Lorries");
            for (int k = 0; k < 3 && l != kNoId; ++k) ok(cmd::buy_road_vehicle(l, depot), "goods lorry");
            std::printf("goods lorries between Madderbridge and Elmby\n");
        }
    }
    sim.publish();
    for (int s = 0; s < seconds; ++s) sim.step(30);
    u32 moving = 0, at_stop = 0, in_depot = 0, lost = 0;
    for (u32 i = 0; i < w.road_vehicles.slot_count(); ++i) {
        if (!w.road_vehicles.alive_at(i)) continue;
        const RoadVehicle& v = w.road_vehicles.at(i);
        std::printf("  vehicle %u: line %u state %d reason %d next stop %u odometer %lld m income %lld\n", i, pool_index(v.line), static_cast<int>(v.state), static_cast<int>(v.reason), v.next_stop,
                    static_cast<long long>(v.odometer_mm / 1000), static_cast<long long>(v.income_total));
        if (v.state == RoadState::InDepot) ++in_depot;
        else if (v.at_stop) ++at_stop;
        else if (v.state == RoadState::NoRoute) ++lost;
        else ++moving;
    }
    std::printf("after %d s: %u road vehicles moving, %u at stops, %u in depots, %u without a route; money %lld\n", seconds, moving, at_stop, in_depot, lost,
                static_cast<long long>(w.companies[0].money));
    std::vector<u8> bytes;
    sim.save_state(bytes);
    if (!write_file(argv[3], bytes.data(), bytes.size())) {
        std::printf("cannot write %s\n", argv[3]);
        return 1;
    }
    std::printf("saved %s (%zu bytes)\n", argv[3], bytes.size());
    return 0;
}
