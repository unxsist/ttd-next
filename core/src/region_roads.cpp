#include <algorithm>
#include <cstdio>
#include <functional>

#include "wb/command.h"
#include "wb/road.h"

#include "region_internal.h"

namespace wb::region_impl {

// A way between two tiles over 16-tile cells, 8 directions, costing climbs, woods and water;
// returned as tiles every few cells (the ends exact), smoothed so bends are gentle.
std::vector<std::pair<i32, i32>> Gen::coarse_way(i32 ax, i32 ay, i32 bx, i32 by) const {
    const i32 C = 16, G = N / C;
    const auto cell_h = [&](i32 i, i32 j) { return static_cast<i32>(hd[ci(min_of(i * C + C / 2, N), min_of(j * C + C / 2, N))]); };
    const auto cell_cost = [&](i32 i, i32 j) {
        const i32 x = min_of(i * C + C / 2, N - 1), y = min_of(j * C + C / 2, N - 1);
        const u8 mk = mark[ti(x, y)];
        i32 c = 0;
        if ((mk & kMarkSea) != 0) return -1;
        if ((mk & kMarkWater) != 0) c += 60;
        if (static_cast<const Map&>(w->map).tile(x, y).ground == static_cast<u8>(Ground::ForestFloor)) c += 12;
        return c;
    };
    const i32 si = clamp_of(ax / C, 0, G - 1), sj = clamp_of(ay / C, 0, G - 1), ei = clamp_of(bx / C, 0, G - 1), ej = clamp_of(by / C, 0, G - 1);
    const std::size_t n = static_cast<std::size_t>(G) * static_cast<std::size_t>(G);
    std::vector<i32> dist(n, 1 << 30), from(n, -1);
    std::vector<u64> heap;
    const auto push = [&](i32 d, i32 c) {
        heap.push_back((static_cast<u64>(static_cast<u32>(d)) << 32) | static_cast<u32>(c));
        std::push_heap(heap.begin(), heap.end(), std::greater<u64>());
    };
    const i32 s0 = sj * G + si, e0 = ej * G + ei;
    dist[static_cast<std::size_t>(s0)] = 0;
    push(0, s0);
    static const i32 dx[8] = {1, -1, 0, 0, 1, 1, -1, -1}, dy[8] = {0, 0, 1, -1, 1, -1, 1, -1};
    while (!heap.empty()) {
        std::pop_heap(heap.begin(), heap.end(), std::greater<u64>());
        const i32 d = static_cast<i32>(heap.back() >> 32), c = static_cast<i32>(heap.back() & 0xFFFFFFFFu);
        heap.pop_back();
        if (d != dist[static_cast<std::size_t>(c)]) continue;
        if (c == e0) break;
        const i32 i = c % G, j = c / G;
        for (int k = 0; k < 8; ++k) {
            const i32 ni = i + dx[k], nj = j + dy[k];
            if (ni < 0 || nj < 0 || ni >= G || nj >= G) continue;
            const i32 cc = cell_cost(ni, nj);
            if (cc < 0) continue;
            const i32 step = k < 4 ? 10 : 14;
            const i32 climb = abs_of(cell_h(ni, nj) - cell_h(i, j));
            const i32 nd = d + step + cc + climb * climb * 3;
            const std::size_t nc = static_cast<std::size_t>(nj * G + ni);
            if (nd < dist[nc]) {
                dist[nc] = nd;
                from[nc] = c;
                push(nd, static_cast<i32>(nc));
            }
        }
    }
    std::vector<std::pair<i32, i32>> cells;
    if (from[static_cast<std::size_t>(e0)] < 0 && e0 != s0) return {{ax, ay}, {bx, by}};
    for (i32 c = e0; c >= 0; c = from[static_cast<std::size_t>(c)]) cells.emplace_back((c % G) * C + C / 2, (c / G) * C + C / 2);
    std::reverse(cells.begin(), cells.end());
    // Smooth (a running mean of five) and keep every fifth cell: waypoints about 80 tiles apart.
    std::vector<std::pair<i32, i32>> out;
    out.emplace_back(ax, ay);
    for (std::size_t k = 5; k + 3 < cells.size(); k += 5) {
        i64 sx = 0, sy = 0, m = 0;
        for (std::size_t q = k >= 2 ? k - 2 : 0; q <= k + 2 && q < cells.size(); ++q, ++m) {
            sx += cells[q].first;
            sy += cells[q].second;
        }
        out.emplace_back(static_cast<i32>(sx / m), static_cast<i32>(sy / m));
    }
    out.emplace_back(bx, by);
    return out;
}

// A road from tile a to tile b as an evenly interleaved staircase (Bresenham over tiles, each
// tile one arm in and one out), joined to what is there at both ends.
Command Gen::staircase(i32 ax, i32 ay, i32 bx, i32 by, i32 cls, i32 surface) const {
    std::vector<std::pair<i32, i32>> pts;
    const i32 dx = abs_of(bx - ax), dy = abs_of(by - ay), sx = bx > ax ? 1 : -1, sy = by > ay ? 1 : -1;
    i32 x = ax, y = ay;
    i64 err = 0;
    pts.emplace_back(x, y);
    // 4-connected: each step moves along x or along y, whichever keeps closest to the line.
    while (x != bx || y != by) {
        const i64 ex = err + dy; // error after a step along x
        const i64 ey = err - dx; // ... along y
        if (y == by || (x != bx && abs_of(ex) <= abs_of(ey))) {
            x += sx;
            err = ex;
        } else {
            y += sy;
            err = ey;
        }
        pts.emplace_back(x, y);
    }
    std::vector<RoadItem> items;
    for (std::size_t k = 0; k < pts.size(); ++k) {
        RoadItem it;
        it.x = pts[k].first;
        it.y = pts[k].second;
        for (const std::size_t n : {k - 1, k + 1}) {
            if (n >= pts.size()) continue;
            const i32 ddx = pts[n].first - it.x, ddy = pts[n].second - it.y;
            it.arms = static_cast<u8>(it.arms | (ddy < 0 ? 1 : ddx > 0 ? 2 : ddy > 0 ? 4 : 8));
        }
        items.push_back(it);
    }
    return cmd::build_road(items, cls, surface);
}

// ---- Roads between the places, by class, with the game's own routed road tool ----
void Gen::road_network() {
    struct Edge {
        i64 d;
        int a, b;
    };
    std::vector<Edge> edges;
    const int n = static_cast<int>(places.size());
    // Each place to its nearest place of a higher rank, and to its two nearest of the same rank.
    for (int i = 0; i < n; ++i) {
        const Place& p = places[static_cast<std::size_t>(i)];
        int best_up = -1;
        i64 best_up_d = -1;
        std::vector<std::pair<i64, int>> same;
        for (int j = 0; j < n; ++j) {
            if (j == i) continue;
            const Place& q = places[static_cast<std::size_t>(j)];
            const i64 d = isqrt64(static_cast<i64>(p.x - q.x) * (p.x - q.x) + static_cast<i64>(p.y - q.y) * (p.y - q.y));
            if (q.rank < p.rank && (best_up < 0 || d < best_up_d)) {
                best_up = j;
                best_up_d = d;
            }
            if (q.rank == p.rank) same.emplace_back(d, j);
        }
        if (best_up >= 0) edges.push_back(Edge{best_up_d, min_of(i, best_up), max_of(i, best_up)});
        std::sort(same.begin(), same.end());
        const int keep = p.rank == 0 ? 2 : (p.rank == 1 ? 1 : 0); // cities to two cities, towns to the nearest town
        for (int k = 0; k < keep && k < static_cast<int>(same.size()); ++k) edges.push_back(Edge{same[static_cast<std::size_t>(k)].first, min_of(i, same[static_cast<std::size_t>(k)].second), max_of(i, same[static_cast<std::size_t>(k)].second)});
    }
    std::sort(edges.begin(), edges.end(), [](const Edge& a, const Edge& b) { return a.d != b.d ? a.d < b.d : (a.a != b.a ? a.a < b.a : a.b < b.b); });
    edges.erase(std::unique(edges.begin(), edges.end(), [](const Edge& a, const Edge& b) { return a.a == b.a && a.b == b.b; }), edges.end());
    // The big roads first, so the small ones join them.
    std::stable_sort(edges.begin(), edges.end(), [&](const Edge& a, const Edge& b) {
        return max_of(places[static_cast<std::size_t>(a.a)].rank, places[static_cast<std::size_t>(a.b)].rank) < max_of(places[static_cast<std::size_t>(b.a)].rank, places[static_cast<std::size_t>(b.b)].rank);
    });
    int built = 0, failed = 0;
    i64 tiles = 0;
    for (const Edge& e : edges) {
        const Place& a = places[static_cast<std::size_t>(e.a)];
        const Place& b = places[static_cast<std::size_t>(e.b)];
        const int rank = max_of(a.rank, b.rank);
        tool::RoadDragOptions opt;
        opt.route = true;
        opt.bridges = true;
        opt.cls = rank <= 1 ? kRoadMain : (rank == 2 ? kRoadStreet : kRoadLane);
        opt.surface = rank <= 1 ? (year >= 1925 ? kSurfaceTarmac : kSurfaceSetts) : (rank == 2 ? kSurfaceGravel : kSurfaceEarth);
        // Waypoints from a coarse search on 16-tile cells (8 directions): the way costs more up and
        // down hill, through woods and over water, so the road follows valleys and the lie of the
        // land; then the road tool lays it from waypoint to waypoint.
        std::vector<std::pair<i32, i32>> way = coarse_way(a.x, a.y, b.x, b.y);
        i32 px = a.x, py = a.y;
        bool ok = true;
        for (std::size_t k = 1; k < way.size() && ok; ++k) {
            const i32 qx = way[k].first, qy = way[k].second;
            if (k + 1 < way.size() && (mark[ti(qx, qy)] & kMarkWater) != 0) continue; // no waypoint in the water
            // First as an even staircase (a step east, a step north, ...): the engine draws that
            // as a straight slant road. Where it meets water or a building, the routed drag.
            Command c = staircase(px, py, qx, qy, opt.cls, opt.surface);
            CmdResult r = w->plan(c).ok() ? w->execute(c) : CmdResult{};
            if (!r.ok() || c.ext.empty()) {
                c = tool::drag_road(w->map, px, py, qx, qy, opt);
                r = w->execute(c);
            }
            if (r.ok()) {
                tiles += static_cast<i64>(c.ext.size() / 3);
                px = qx;
                py = qy;
            } else if (k + 1 == way.size()) {
                ok = false;
            }
        }
        if (ok) ++built;
        else ++failed;
    }
    // Roads in a new region belong to nobody (they are the county's, as a town's are).
    for (u32 t = 0; t < w->map.tile_count(); ++t) {
        const Tile& tc = static_cast<const Map&>(w->map).tile_at(t);
        if (tc.road != 0 && tc.owner != 0xFF) w->map.tile_at(t).owner = 0xFF;
        if (tc.road != 0) mark[t] |= kMarkRoad;
    }
    char buf[160];
    std::snprintf(buf, sizeof buf, "roads between places: %d built (%lld tiles), %d with no way found", built, static_cast<long long>(tiles), failed);
    note(buf);
}


} // namespace wb::region_impl
