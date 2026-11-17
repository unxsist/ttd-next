// The region's roads between its places (docs/core/region.md): a network by class (main roads
// between the towns, B roads to the villages, lanes to the hamlets), each found over the land by a
// search that prices climbs, rivers, old woods and wet ground, prefers roads already there (so the
// network shares its trunks), and wanders a little where nothing holds it; then laid in the road
// model's eight headings.
#include <algorithm>
#include <cstdio>
#include <functional>

#include "wb/command.h"
#include "wb/road.h"
#include "wb/tool.h"

#include "region_internal.h"

namespace wb::region_impl {

namespace {
struct RgEdge {
    i64 d;
    int a, b;
    int cls;
};
} // namespace

// A way over cells of C tiles from tile a to tile b; the cells' centres from a to b (tiles).
std::vector<std::pair<i32, i32>> Gen::coarse_way(i32 ax, i32 ay, i32 bx, i32 by) const {
    return way_search(ax, ay, bx, by, kRoadMain);
}

std::vector<std::pair<i32, i32>> Gen::way_search(i32 ax, i32 ay, i32 bx, i32 by, int cls) const {
    const i32 C = 4, G = N / C;
    const auto cid = [&](i32 i, i32 j) { return static_cast<std::size_t>(j) * static_cast<std::size_t>(G) + static_cast<std::size_t>(i); };
    const i32 si = clamp_of(ax / C, 0, G - 1), sj = clamp_of(ay / C, 0, G - 1), ei = clamp_of(bx / C, 0, G - 1), ej = clamp_of(by / C, 0, G - 1);
    // The search's window: the ends' box and a margin (a road does not wander far round).
    const i32 span = max_of(abs_of(ei - si), abs_of(ej - sj));
    const i32 pad = max_of<i32>(24, span / 2);
    const i32 wi0 = max_of(0, min_of(si, ei) - pad), wi1 = min_of(G - 1, max_of(si, ei) + pad);
    const i32 wj0 = max_of(0, min_of(sj, ej) - pad), wj1 = min_of(G - 1, max_of(sj, ej) + pad);
    const i32 WW = wi1 - wi0 + 1, WH = wj1 - wj0 + 1;
    const auto lid = [&](i32 i, i32 j) { return static_cast<std::size_t>(j - wj0) * static_cast<std::size_t>(WW) + static_cast<std::size_t>(i - wi0); };
    std::vector<i32> dist(static_cast<std::size_t>(WW) * static_cast<std::size_t>(WH), 1 << 30);
    std::vector<i32> from(dist.size(), -1);
    std::vector<u64> heap;
    const auto push = [&](i32 f, i32 c) {
        heap.push_back((static_cast<u64>(static_cast<u32>(f)) << 32) | static_cast<u32>(c));
        std::push_heap(heap.begin(), heap.end(), std::greater<u64>());
    };
    const i32 wiggle = cls <= kRoadLane ? 50 : cls == kRoadStreet ? 40 : 28; // per cent of a step the land's whims may add
    const auto heur = [&](i32 i, i32 j) { const i32 dx = abs_of(i - ei), dy = abs_of(j - ej); return (min_of(dx, dy) * 14 + abs_of(dx - dy) * 10) * 9 / 10; };
    const i32 s0 = static_cast<i32>(lid(si, sj));
    dist[static_cast<std::size_t>(s0)] = 0;
    push(heur(si, sj), s0);
    static const i32 dx[8] = {1, -1, 0, 0, 1, 1, -1, -1}, dy[8] = {0, 0, 1, -1, 1, -1, 1, -1};
    const i32 e0 = static_cast<i32>(lid(ei, ej));
    while (!heap.empty()) {
        std::pop_heap(heap.begin(), heap.end(), std::greater<u64>());
        const i32 c = static_cast<i32>(heap.back() & 0xFFFFFFFFu);
        heap.pop_back();
        if (c == e0) break;
        const i32 i = c % WW + wi0, j = c / WW + wj0;
        const i32 d = dist[static_cast<std::size_t>(c)];
        for (int k = 0; k < 8; ++k) {
            const i32 ni = i + dx[k], nj = j + dy[k];
            if (ni < wi0 || nj < wj0 || ni > wi1 || nj > wj1) continue;
            const i32 cost = cell_cost[cid(ni, nj)];
            if (cost < 0) continue;
            const i32 climb = abs_of(static_cast<i32>(cell_h[cid(ni, nj)]) - static_cast<i32>(cell_h[cid(i, j)]));
            i32 step = (k < 4 ? 10 : 14) * (100 + static_cast<i32>(h3(ni, nj, 401 + cls) % static_cast<u32>(wiggle + 1))) / 100;
            step = step * cost / 16 + climb * climb * (cls >= kRoadMain ? 10 : 6);
            const std::size_t nc = lid(ni, nj);
            const i32 nd = d + step;
            if (nd < dist[nc]) {
                dist[nc] = nd;
                from[nc] = c;
                push(nd + heur(ni, nj), static_cast<i32>(nc));
            }
        }
    }
    std::vector<std::pair<i32, i32>> out;
    if (from[static_cast<std::size_t>(e0)] < 0 && e0 != s0) return out;
    std::vector<std::pair<i32, i32>> cells;
    for (i32 c = e0; c >= 0; c = from[static_cast<std::size_t>(c)]) cells.emplace_back((c % WW + wi0) * C + C / 2, (c / WW + wj0) * C + C / 2);
    std::reverse(cells.begin(), cells.end());
    cells.front() = {ax, ay};
    cells.back() = {bx, by};
    return cells;
}

// The cells' costs (16 a plain step) and heights, for every search.
void Gen::prepare_ways() {
    const i32 C = 4, G = N / C;
    cell_cost.assign(static_cast<std::size_t>(G) * static_cast<std::size_t>(G), 16);
    cell_h.assign(cell_cost.size(), 0);
    for (i32 j = 0; j < G; ++j)
        for (i32 i = 0; i < G; ++i) {
            const std::size_t c = static_cast<std::size_t>(j) * static_cast<std::size_t>(G) + static_cast<std::size_t>(i);
            i32 water = 0, sea = 0, road = 0, hsum = 0;
            for (i32 y = j * C; y < j * C + C; ++y)
                for (i32 x = i * C; x < i * C + C; ++x) {
                    const u8 mk = mark[ti(x, y)];
                    water += (mk & kMarkWater) != 0 ? 1 : 0;
                    sea += (mk & kMarkSea) != 0 ? 1 : 0;
                    road += w->map.tile(x, y).road != 0 ? 1 : 0;
                    hsum += w->map.corner(x, y);
                }
            cell_h[c] = static_cast<i16>(hsum / (C * C));
            if (sea > 0) {
                cell_cost[c] = -1;
                continue;
            }
            i32 cost = 16;
            if (water > 0) cost += 260 + water * 20;             // a bridge: costly, so roads cross where the river is narrow
            const i32 x = i * C + C / 2, y = j * C + C / 2;
            if (fbm(x, y, sc(900), 3, 353) > 330) cost += 14;      // the old woods (where they will stand)
            const u8 z = zone[ti(x, y)];
            if (z == kZoneMoor) cost += 4;
            if (z == kZoneScarp) cost += 10;
            if (road > 0) cost = cost * 6 / 16;                    // the road that is there
            cell_cost[c] = static_cast<i16>(min_of(cost, 30000));
        }
}

// Marks the road just laid in the cells, so the next search prefers it.
void Gen::cells_take_road(const std::vector<std::pair<i32, i32>>& tiles) {
    const i32 C = 4, G = N / C;
    for (const auto& t : tiles) {
        const std::size_t c = static_cast<std::size_t>(t.second / C) * static_cast<std::size_t>(G) + static_cast<std::size_t>(t.first / C);
        if (c < cell_cost.size() && cell_cost[c] > 0) cell_cost[c] = static_cast<i16>(max_of(4, min_of<i32>(cell_cost[c], 16) * 6 / 16));
    }
}

// A polyline (tiles) turned into a path of tiles in the road model's eight headings: each segment as a
// run along an axis and a run at 45 degrees (alternate steps, which the model draws as a straight
// diagonal), the axis run split either side of the diagonal so the line stays near the segment.
std::vector<std::pair<i32, i32>> Gen::octi_path(const std::vector<std::pair<i32, i32>>& pts) const {
    std::vector<std::pair<i32, i32>> out;
    if (pts.empty()) return out;
    out.push_back(pts.front());
    i32 x = pts.front().first, y = pts.front().second;
    const auto step_to = [&](i32 tx, i32 ty) {
        while (x != tx) {
            x += tx > x ? 1 : -1;
            out.emplace_back(x, y);
        }
        while (y != ty) {
            y += ty > y ? 1 : -1;
            out.emplace_back(x, y);
        }
    };
    for (std::size_t k = 1; k < pts.size(); ++k) {
        const i32 tx = pts[k].first, ty = pts[k].second;
        const i32 ddx = tx - x, ddy = ty - y;
        const i32 nd = min_of(abs_of(ddx), abs_of(ddy));
        const i32 sx = ddx > 0 ? 1 : (ddx < 0 ? -1 : 0), sy = ddy > 0 ? 1 : (ddy < 0 ? -1 : 0);
        const i32 ax = abs_of(ddx) > abs_of(ddy) ? (abs_of(ddx) - nd) * sx : 0, ay = abs_of(ddy) > abs_of(ddx) ? (abs_of(ddy) - nd) * sy : 0;
        const i32 half_x = ax / 2, half_y = ay / 2;
        step_to(x + half_x, y + half_y); // half the axis run
        // The diagonal: x, y, x, y ... (the first step along the axis the segment leans to).
        for (i32 n = 0; n < nd; ++n) {
            x += sx;
            out.emplace_back(x, y);
            y += sy;
            out.emplace_back(x, y);
        }
        step_to(tx, ty); // the rest of the axis run
    }
    return out;
}

// Ramer-Douglas-Peucker on tiles, tolerance in tiles.
std::vector<std::pair<i32, i32>> Gen::simplify(const std::vector<std::pair<i32, i32>>& pts, i32 tol) const {
    if (pts.size() < 3) return pts;
    std::vector<u8> keep(pts.size(), 0);
    keep.front() = keep.back() = 1;
    std::vector<std::pair<std::size_t, std::size_t>> st;
    st.emplace_back(0, pts.size() - 1);
    while (!st.empty()) {
        const auto r = st.back();
        st.pop_back();
        const i64 ax = pts[r.first].first, ay = pts[r.first].second, bx = pts[r.second].first, by = pts[r.second].second;
        const i64 len = max_of<i64>(1, isqrt64((bx - ax) * (bx - ax) + (by - ay) * (by - ay)));
        i64 worst = -1;
        std::size_t at = 0;
        for (std::size_t k = r.first + 1; k < r.second; ++k) {
            const i64 d = abs_of((bx - ax) * (ay - pts[k].second) - (ax - pts[k].first) * (by - ay)) / len;
            if (d > worst) {
                worst = d;
                at = k;
            }
        }
        if (worst > tol) {
            keep[at] = 1;
            st.emplace_back(r.first, at);
            st.emplace_back(at, r.second);
        }
    }
    std::vector<std::pair<i32, i32>> out;
    for (std::size_t k = 0; k < pts.size(); ++k)
        if (keep[k] != 0) out.push_back(pts[k]);
    return out;
}

// Lays a path of tiles (each the next's neighbour) as road, whole or not at all: each dry run as one
// BuildRoad and each water crossing as a low deck straight across (where it is straight and short), every
// piece planned before any is laid. Returns the tiles laid (0: nothing, the path is left to the land).
int Gen::lay_path(const std::vector<std::pair<i32, i32>>& path, int cls, int surface, std::vector<std::pair<i32, i32>>* laid) {
    if (path.size() < 2) return 0;
    const auto wet = [&](std::size_t k) { return (mark[ti(path[k].first, path[k].second)] & kMarkWater) != 0; };
    const auto arms_at = [&](std::size_t k) {
        u8 a = 0;
        for (const std::size_t nb : {k - 1, k + 1}) {
            if (nb >= path.size()) continue;
            const i32 ex = path[nb].first - path[k].first, ey = path[nb].second - path[k].second;
            a = static_cast<u8>(a | (ey < 0 ? 1 : ex > 0 ? 2 : ey > 0 ? 4 : 8));
        }
        return a;
    };
    if (wet(0) || wet(path.size() - 1)) return 0;
    std::vector<std::vector<RoadItem>> pieces;
    std::size_t k = 0;
    while (k < path.size()) {
        std::size_t e = k;
        while (e < path.size() && !wet(e)) ++e;
        if (e > k) {
            std::vector<RoadItem> items;
            for (std::size_t q = k; q < e; ++q) {
                RoadItem it;
                it.x = path[q].first;
                it.y = path[q].second;
                it.arms = arms_at(q);
                items.push_back(it);
            }
            pieces.push_back(std::move(items));
        }
        if (e >= path.size()) break;
        std::size_t f = e;
        while (f < path.size() && wet(f)) ++f;
        const i32 ax = path[e - 1].first, ay = path[e - 1].second, bx = path[f].first, by = path[f].second;
        if ((ax != bx && ay != by) || max_of(abs_of(bx - ax), abs_of(by - ay)) - 1 > kRoadBridgeMaxTiles) return 0;
        std::vector<RoadItem> items;
        const i32 sx = bx > ax ? 1 : (bx < ax ? -1 : 0), sy = by > ay ? 1 : (by < ay ? -1 : 0);
        const u8 arm_in = static_cast<u8>(sy < 0 ? 1 : sx > 0 ? 2 : sy > 0 ? 4 : 8), arm_out = static_cast<u8>(sy < 0 ? 4 : sx > 0 ? 8 : sy > 0 ? 1 : 2);
        for (i32 x = ax, y = ay;; x += sx, y += sy) {
            RoadItem it;
            it.x = x;
            it.y = y;
            const bool first = x == ax && y == ay, last = x == bx && y == by;
            it.arms = static_cast<u8>((last ? 0 : arm_in) | (first ? 0 : arm_out));
            it.deck = !first && !last;
            items.push_back(it);
            if (last) break;
        }
        pieces.push_back(std::move(items));
        k = f;
    }
    for (const auto& items : pieces)
        if (!w->plan(cmd::build_road(items, cls, surface)).ok()) return 0;
    int built = 0;
    for (const auto& items : pieces) {
        if (!w->execute(cmd::build_road(items, cls, surface)).ok()) continue; // (planned a moment ago: it fits)
        built += static_cast<int>(items.size());
        if (laid != nullptr)
            for (const RoadItem& it : items) laid->emplace_back(it.x, it.y);
    }
    return built;
}

// Lays a polyline (tiles) with the road model's own tool (eight headings, big curves at its bends, bridges
// over water); a line the tool refuses is laid in halves, and a single leg it refuses by the routed tool.
int Gen::lay_polyline(const std::vector<std::pair<i32, i32>>& line, int cls, int surface, std::vector<std::pair<i32, i32>>* laid) {
    if (line.size() < 2) return 0;
    std::vector<std::pair<i32, i32>> mm;
    for (const auto& t : line) mm.emplace_back(t.first * kTileMm, t.second * kTileMm + kHalfTileMm); // west edge midpoints: they snap exactly
    tool::RoadDragOptions opt;
    opt.cls = cls;
    opt.surface = surface;
    opt.bridges = true;
    opt.curve_radius_m = road_curves ? 0 : -1;
    Command c = tool::road_polyline(w->map, mm, opt);
    if (!c.ext.empty() && w->plan(c).ok() && w->execute(c).ok()) {
        std::vector<RoadItem> items;
        road_items_of(c, items);
        if (laid != nullptr)
            for (const RoadItem& it : items) laid->emplace_back(it.x, it.y);
        return static_cast<int>(items.size());
    }
    if (line.size() >= 3) {
        const std::size_t mid = line.size() / 2;
        std::vector<std::pair<i32, i32>> a(line.begin(), line.begin() + static_cast<std::ptrdiff_t>(mid) + 1), b(line.begin() + static_cast<std::ptrdiff_t>(mid), line.end());
        const int first = lay_polyline(a, cls, surface, laid); // (in this order on every compiler)
        return first + lay_polyline(b, cls, surface, laid);
    }
    // A single leg the tool refuses: as an L either way (square across a river where the straight leg crossed it aslant).
    for (int way = 0; way < 2; ++way) {
        const std::pair<i32, i32> a = line.front(), b = line.back();
        if (a.first == b.first || a.second == b.second) break;
        const std::pair<i32, i32> mid = way == 0 ? std::pair<i32, i32>{b.first, a.second} : std::pair<i32, i32>{a.first, b.second};
        std::vector<std::pair<i32, i32>> lm;
        for (const auto& t : {a, mid, b}) lm.emplace_back(t.first * kTileMm, t.second * kTileMm + kHalfTileMm);
        Command cl = tool::road_polyline(w->map, lm, opt);
        if (!cl.ext.empty() && w->plan(cl).ok() && w->execute(cl).ok()) {
            std::vector<RoadItem> items;
            road_items_of(cl, items);
            if (laid != nullptr)
                for (const RoadItem& it : items) laid->emplace_back(it.x, it.y);
            return static_cast<int>(items.size());
        }
    }
    // Then the path tile by tile in eight headings with low decks across the water, laid only if all of it fits.
    const int n = lay_path(octi_path(line), cls, surface, laid);
    if (n > 0) return n;
    // Last, the routed road tool between its ends (round what is in the way: dear, so only for the few legs
    // nothing else lays). Never in part: a road with holes in it is no road.
    tool::RoadDragOptions ro;
    ro.route = true;
    ro.bridges = true;
    ro.cls = cls;
    ro.surface = surface;
    ro.curve_radius_m = road_curves ? 0 : -1;
    Command d = tool::drag_road(w->map, line.front().first, line.front().second, line.back().first, line.back().second, ro);
    if (!d.ext.empty() && w->plan(d).ok() && w->execute(d).ok()) {
        std::vector<RoadItem> items;
        road_items_of(d, items);
        if (laid != nullptr)
            for (const RoadItem& it : items) laid->emplace_back(it.x, it.y);
        return static_cast<int>(items.size());
    }
    ++legs_dropped;
    return 0;
}

// A motorway is laid whole or not at all (a hole in one strands every car on it): its route's own corners
// as one polyline, else at other simplifications; a link none of these fits is dropped. `line` is what was laid.
bool Gen::lay_motorway(const std::vector<std::pair<i32, i32>>& cells, std::vector<std::pair<i32, i32>>& line, std::vector<std::pair<i32, i32>>* laid) {
    last_why.clear();
    if (cells.size() < 2) return false;
    tool::RoadDragOptions opt;
    opt.cls = kRoadMotorway;
    opt.surface = road_era_surface(kRoadMotorway, year);
    opt.bridges = true;
    opt.curve_radius_m = road_curves ? 0 : -1;
    const auto to_mm = [](const std::vector<std::pair<i32, i32>>& l) {
        std::vector<std::pair<i32, i32>> mm;
        for (const auto& t : l) mm.emplace_back(t.first * kTileMm, t.second * kTileMm + kHalfTileMm);
        return mm;
    };
    const auto take = [&](const Command& c) {
        std::vector<RoadItem> items;
        road_items_of(c, items);
        if (laid != nullptr)
            for (const RoadItem& it : items) laid->emplace_back(it.x, it.y);
    };
    // The route simplified (Douglas-Peucker) with one more rule: a leg crosses water at most twice, each
    // time no wider than a bridge, so the line does not cut across a river's meanders.
    const auto dry_leg = [&](std::pair<i32, i32> a, std::pair<i32, i32> b) {
        const i32 len = max_of(abs_of(b.first - a.first), abs_of(b.second - a.second));
        int runs = 0, run = 0;
        for (i32 k = 0; k <= len; ++k) {
            const i32 x = a.first + (len > 0 ? (b.first - a.first) * k / len : 0), y = a.second + (len > 0 ? (b.second - a.second) * k / len : 0);
            bool wt = false; // (a tile either side too: the tool's runs stray a tile or two off the leg)
            for (i32 oy = -2; oy <= 2 && !wt; ++oy)
                for (i32 ox = -2; ox <= 2 && !wt; ++ox) wt = in_map(x + ox, y + oy) && (mark[ti(x + ox, y + oy)] & kMarkWater) != 0;
            if (wt && run == 0) ++runs;
            run = wt ? run + 1 : 0;
            if (run > 16 || runs > 2) return false;
        }
        return true;
    };
    const auto simplify_dry = [&](i32 tol, std::vector<u8>& keep) {
        if (keep.size() != cells.size()) keep.assign(cells.size(), 0);
        keep.front() = keep.back() = 1;
        std::vector<std::pair<std::size_t, std::size_t>> todo;
        for (std::size_t q = 0, a = 0; q < cells.size(); ++q)
            if (keep[q] != 0 && q > 0) {
                todo.emplace_back(a, q);
                a = q;
            }
        while (!todo.empty()) {
            const auto [a, b] = todo.back();
            todo.pop_back();
            if (b <= a + 1) continue;
            const i64 dx = cells[b].first - cells[a].first, dy = cells[b].second - cells[a].second;
            const i64 len = max_of<i64>(1, isqrt64(dx * dx + dy * dy));
            std::size_t worst = a + 1;
            i64 wd = -1;
            for (std::size_t q = a + 1; q < b; ++q) {
                const i64 d = abs_of(dx * (cells[q].second - cells[a].second) - dy * (cells[q].first - cells[a].first)) / len;
                if (d > wd) {
                    wd = d;
                    worst = q;
                }
            }
            if (wd <= tol && dry_leg(cells[a], cells[b])) continue;
            keep[worst] = 1;
            todo.emplace_back(a, worst);
            todo.emplace_back(worst, b);
        }
        std::vector<std::pair<i32, i32>> out;
        for (std::size_t q = 0; q < cells.size(); ++q)
            if (keep[q] != 0) out.push_back(cells[q]);
        return out;
    };
    // A motorway bends only on wide curves (400 m at the least: a 45 degree bend takes ~21 tiles of straight
    // each side), so the simplified line is made into long runs in the eight headings: each leg an axis run and
    // a diagonal run, a part shorter than `least` left out (its offset carried into the next leg), the run
    // that keeps the heading first, runs in one heading merged.
    const auto octi = [&](const std::vector<std::pair<i32, i32>>& l, i32 least, bool flip) {
        std::vector<std::pair<i32, i32>> out{l.front()};
        std::pair<i32, i32> cur = l.front();
        int prev = -1; // the last run's heading: 0..7 as (dx, dy) signs below
        const auto heading = [](i32 hx, i32 hy) { return (hx + 1) * 3 + (hy + 1); };
        const auto run = [&](i32 hx, i32 hy, i32 len) {
            if (len <= 0) return;
            cur = {cur.first + hx * len, cur.second + hy * len};
            if (heading(hx, hy) == prev && out.size() >= 2) out.back() = cur;
            else out.push_back(cur);
            prev = heading(hx, hy);
        };
        for (std::size_t q = 1; q < l.size(); ++q) {
            const bool last = q + 1 == l.size();
            const i32 dx = l[q].first - cur.first, dy = l[q].second - cur.second;
            const i32 adx = abs_of(dx), ady = abs_of(dy);
            const i32 sx = dx > 0 ? 1 : (dx < 0 ? -1 : 0), sy = dy > 0 ? 1 : (dy < 0 ? -1 : 0);
            i32 diag = min_of(adx, ady), axis = max_of(adx, ady) - diag;
            const i32 ax_x = adx >= ady ? sx : 0, ax_y = adx >= ady ? 0 : sy;
            if (diag < least && !last) { axis += diag; diag = 0; }        // straight on (the offset goes on to the next leg)
            else if (axis < least && !last) { diag += axis / 2; axis = 0; } // on the diagonal
            if (prev == heading(sx, sy) || (prev != heading(ax_x, ax_y) && (axis < diag) != flip)) {
                run(sx, sy, diag);
                run(ax_x, ax_y, axis);
            } else {
                run(ax_x, ax_y, axis);
                run(sx, sy, diag);
            }
        }
        return out;
    };
    // Each line is laid as the tool draws it; where it meets water along a river, the route's own cell nearest
    // the trouble becomes a corner too, and the line is tried again (a few rounds).
    // (Bridges stand on straights, so water by a bend refuses a line: other simplifications and run lengths
    // put the bends elsewhere.)
    // The route's own corners first (already a motorway's line).
    if (line.size() >= 2) {
        Command c = tool::road_polyline(w->map, to_mm(line), opt);
        if (!c.ext.empty() && w->plan(c).ok() && w->execute(c).ok()) {
            take(c);
            return true;
        }
        const Plan r = w->plan(c);
        if (!r.problems.empty()) last_why = std::string(err_text(r.problems[0].code)) + " at " + std::to_string(r.problems[0].x) + "," + std::to_string(r.problems[0].y);
    }
    // The first four as the route's own legs (the tool makes their runs), then sixteen in long runs.
    for (int variant = 0; variant < 20; ++variant) {
        static const i32 kTol[12] = {16, 10, 24, 6, 24, 16, 40, 10, 32, 56, 20, 12};
        const i32 tol = kTol[variant < 4 ? variant : 4 + (variant - 4) % 8], least = variant < 4 ? 0 : (variant < 12 ? 48 : 64);
        const bool flip = (variant & 1) != 0;
        std::vector<u8> keep;
        std::vector<std::pair<i32, i32>> l = simplify_dry(tol, keep);
        for (int round = 0; round < 6; ++round) {
            Command c = tool::road_polyline(w->map, to_mm(least > 0 ? octi(l, least, flip) : l), opt);
            if (c.ext.empty()) break;
            const Plan r = w->plan(c);
            if (r.ok()) {
                if (!w->execute(c).ok()) break;
                take(c);
                line = least > 0 ? octi(l, least, flip) : l;
                return true;
            }
            if (variant == 0 && round == 0 && last_why.empty()) last_why = std::string(err_text(r.problems[0].code)) + " at " + std::to_string(r.problems[0].x) + "," + std::to_string(r.problems[0].y);
            bool more = false;
            for (const PlanProblem& pp : r.problems) {
                if (pp.code != Err::WaterInTheWay || pp.x < 0) continue;
                std::size_t bq = 0;
                i32 bd = -1;
                for (std::size_t q = 0; q < cells.size(); ++q) {
                    const i32 d = max_of(abs_of(cells[q].first - pp.x), abs_of(cells[q].second - pp.y));
                    if (bd < 0 || d < bd) {
                        bd = d;
                        bq = q;
                    }
                }
                if (keep[bq] == 0) {
                    keep[bq] = 1;
                    more = true;
                }
            }
            if (!more) break;
            l = simplify_dry(tol, keep);
        }
    }
    return false;
}

// ---- Motorways (from 1960): routed first, so every other road meets them at a bridge or an interchange ----
// The cities joined (the nearest pair from 1960, all of them from 1975, each to its biggest town from 2000),
// over 64 m cells that keep well clear of every other place, climb little and cross rivers where narrow;
// long legs (simplified at ~130 m). Laid as arterials until the road model's motorway class lands
// (roads-core), the routes kept in `motorway_lines` to lay again as class 5.
void Gen::plan_motorways() {
    motorway_lines.clear();
    motorway_cells.clear();
    motorway_years.clear();
    motorway_ends.clear();
    std::vector<int> cities, towns;
    for (std::size_t k = 0; k < places.size(); ++k) {
        if (places[k].rank == 0) cities.push_back(static_cast<int>(k));
        if (places[k].rank == 1) towns.push_back(static_cast<int>(k));
    }
    if (cities.size() < 2) return;
    const auto dist = [&](int a, int b) {
        const Place& p = places[static_cast<std::size_t>(a)];
        const Place& q = places[static_cast<std::size_t>(b)];
        return isqrt64(static_cast<i64>(p.x - q.x) * (p.x - q.x) + static_cast<i64>(p.y - q.y) * (p.y - q.y));
    };
    // Every link the region will get, with the year it opens (whatever the start year: a game started
    // earlier gets them as plans that roads-core's yearly step lays): the nearest two cities first (the
    // 1960s), the rest of the cities' neighbourhood graph (1970s-80s), each city to its biggest town (1995-2010).
    std::vector<std::pair<int, int>> links;
    std::vector<i32> link_year;
    {
        i64 best = -1;
        std::pair<int, int> bp{-1, -1};
        for (std::size_t i = 0; i < cities.size(); ++i)
            for (std::size_t j = i + 1; j < cities.size(); ++j)
                if (best < 0 || dist(cities[i], cities[j]) < best) {
                    best = dist(cities[i], cities[j]);
                    bp = {cities[i], cities[j]};
                }
        links.push_back(bp);
        link_year.push_back(1960 + static_cast<i32>(h3(bp.first, bp.second, 241) % 7));
        for (std::size_t i = 0; i < cities.size(); ++i)
            for (std::size_t j = i + 1; j < cities.size(); ++j) {
                if (std::make_pair(cities[i], cities[j]) == bp) continue;
                const i64 d = dist(cities[i], cities[j]);
                bool ok = true;
                for (std::size_t k = 0; k < cities.size() && ok; ++k)
                    if (k != i && k != j) ok = max_of(dist(cities[i], cities[k]), dist(cities[j], cities[k])) >= d;
                if (!ok) continue;
                links.emplace_back(cities[i], cities[j]);
                link_year.push_back(1971 + static_cast<i32>(h3(cities[i], cities[j], 243) % 15));
            }
        for (const int c : cities) {
            int bt = -1;
            for (const int t : towns)
                if (dist(c, t) < N / 3 && (bt < 0 || places[static_cast<std::size_t>(t)].people > places[static_cast<std::size_t>(bt)].people)) bt = t;
            if (bt < 0) continue;
            links.emplace_back(c, bt);
            link_year.push_back(1995 + static_cast<i32>(h3(c, bt, 245) % 16));
        }
    }
    // The search: over 128 m cells (dear where the line runs by water, so a motorway crosses a river square
    // rather than running beside it: its corridor is three tiles wide), in states of (cell, heading, cells since the last bend), so the route is
    // already a motorway's line: runs in the eight headings, bends of 45 degrees only, at least three cells
    // (384 m) of straight between bends (a 400 m curve takes ~170 m each side of a 45 degree bend), the first
    // and last runs long enough for their bend, no bend within two cells of water (a bridge and its ramps
    // stand on a straight), and both ends on dry land.
    const i32 C = 16, G = N / C, C4 = N / 4, R = 3;
    const auto cid = [&](i32 i, i32 j) { return static_cast<std::size_t>(j) * static_cast<std::size_t>(G) + static_cast<std::size_t>(i); };
    std::vector<i32> cost(static_cast<std::size_t>(G) * static_cast<std::size_t>(G), 0), hgt(cost.size(), 0), avoid(cost.size(), 0);
    std::vector<u8> wet(cost.size(), 0), wet_near(cost.size(), 0), taken(cost.size(), 0), beside(cost.size(), 0);
    for (i32 j = 0; j < G; ++j)
        for (i32 i = 0; i < G; ++i) {
            i32 c = 0, h = 0;
            bool sea = false;
            for (i32 k = 0; k < 16; ++k) {
                const std::size_t cc = static_cast<std::size_t>(j * 4 + k / 4) * static_cast<std::size_t>(C4) + static_cast<std::size_t>(i * 4 + k % 4);
                sea = sea || cell_cost[cc] < 0;
                c = max_of<i32>(c, cell_cost[cc]);
                h += cell_h[cc];
            }
            cost[cid(i, j)] = sea ? -1 : c;
            hgt[cid(i, j)] = h / 16;
        }
    const Map& lm = w->map;
    for (i32 y = 0; y < N; ++y)
        for (i32 x = 0; x < N; ++x) {
            if ((mark[ti(x, y)] & kMarkWater) != 0) wet[cid(x / C, y / C)] = 1;
            else if (lm.tile_high(x, y) - lm.tile_low(x, y) > road_balance::kMaxClimbM) cost[cid(x / C, y / C)] = -1; // too steep for a road anywhere in it
        }
    for (i32 j = 0; j < G; ++j)
        for (i32 i = 0; i < G; ++i)
            for (i32 oj = -2; oj <= 2; ++oj)
                for (i32 oi = -2; oi <= 2; ++oi)
                    if (i + oi >= 0 && j + oj >= 0 && i + oi < G && j + oj < G && (wet[cid(i + oi, j + oj)] != 0 || cost[cid(i + oi, j + oj)] < 0)) wet_near[cid(i, j)] = 1;
    // Water by each step's centre line (16 points along it, water within two tiles of the point): a crossing
    // square to a river meets a few, a run beside one meets all of them.
    static const i32 hdx0[8] = {1, 1, 0, -1, -1, -1, 0, 1}, hdy0[8] = {0, 1, 1, 1, 0, -1, -1, -1};
    std::vector<u8> wet_step(cost.size() * 8, 0);
    for (i32 j = 0; j < G; ++j)
        for (i32 i = 0; i < G; ++i) {
            if (wet_near[cid(i, j)] == 0) continue;
            for (int h = 0; h < 8; ++h) {
                u8 n = 0;
                for (i32 k = 0; k < 16; ++k) {
                    const i32 px = i * C + C / 2 + hdx0[h] * k, py = j * C + C / 2 + hdy0[h] * k;
                    bool wt = false;
                    for (i32 oy = -2; oy <= 2 && !wt; ++oy)
                        for (i32 ox = -2; ox <= 2 && !wt; ++ox) wt = in_map(px + ox, py + oy) && (mark[ti(px + ox, py + oy)] & kMarkWater) != 0;
                    n = static_cast<u8>(n + (wt ? 1 : 0));
                }
                wet_step[cid(i, j) * 8 + static_cast<std::size_t>(h)] = n;
            }
        }
    // Clear of every place (and the towns' plans).
    for (const Place& p : places) {
        const i32 r = (p.rank <= 1 ? p.radius * 3 / 2 + 16 : p.radius + 12);
        const i32 pen = p.rank <= 1 ? 3000 : 600;
        for (i32 j = max_of(0, (p.y - r) / C); j <= min_of(G - 1, (p.y + r) / C); ++j)
            for (i32 i = max_of(0, (p.x - r) / C); i <= min_of(G - 1, (p.x + r) / C); ++i)
                if (abs_of(p.x - (i * C + C / 2)) < r && abs_of(p.y - (j * C + C / 2)) < r) avoid[cid(i, j)] = max_of(avoid[cid(i, j)], pen);
    }
    static const i32 hdx[8] = {1, 1, 0, -1, -1, -1, 0, 1}, hdy[8] = {0, 1, 1, 1, 0, -1, -1, -1};
    const std::size_t S = cost.size() * 8 * (R + 1);
    std::vector<i32> dd, from;
    std::vector<u64> heap;
    for (std::size_t li = 0; li < links.size(); ++li) {
        const Place& a = places[static_cast<std::size_t>(links[li].first)];
        const Place& b = places[static_cast<std::size_t>(links[li].second)];
        const i64 d = max_of<i64>(1, dist(links[li].first, links[li].second));
        // From each place's edge, towards the other.
        const i32 ax = static_cast<i32>(a.x + (b.x - a.x) * (a.radius + 12) / d), ay = static_cast<i32>(a.y + (b.y - a.y) * (a.radius + 12) / d);
        const i32 bx = static_cast<i32>(b.x + (a.x - b.x) * (b.radius + 12) / d), by = static_cast<i32>(b.y + (a.y - b.y) * (b.radius + 12) / d);
        i32 si = clamp_of(ax / C, 0, G - 1), sj = clamp_of(ay / C, 0, G - 1), ei = clamp_of(bx / C, 0, G - 1), ej = clamp_of(by / C, 0, G - 1);
        const auto dry_end = [&](i32& ci, i32& cj) { // the nearest dry cell no motorway has
            for (i32 rr = 0; rr <= 3; ++rr)
                for (i32 oj = -rr; oj <= rr; ++oj)
                    for (i32 oi = -rr; oi <= rr; ++oi) {
                        if (max_of(abs_of(oi), abs_of(oj)) != rr) continue;
                        const i32 ni = ci + oi, nj = cj + oj;
                        if (ni < 0 || nj < 0 || ni >= G || nj >= G || cost[cid(ni, nj)] < 0 || wet[cid(ni, nj)] != 0 || taken[cid(ni, nj)] != 0) continue;
                        ci = ni;
                        cj = nj;
                        return true;
                    }
            return false;
        };
        if (!dry_end(si, sj) || !dry_end(ei, ej)) continue;
        dd.assign(S, 1 << 30);
        from.assign(S, -1);
        heap.clear();
        const auto sid = [&](std::size_t c, int h, int r) { return (c * 8 + static_cast<std::size_t>(h)) * (R + 1) + static_cast<std::size_t>(r); };
        const auto push = [&](i32 f, std::size_t st) {
            heap.push_back((static_cast<u64>(static_cast<u32>(f)) << 32) | static_cast<u32>(st));
            std::push_heap(heap.begin(), heap.end(), std::greater<u64>());
        };
        const auto heur = [&](i32 i, i32 j) { const i32 dx = abs_of(i - ei), dy = abs_of(j - ej); return (min_of(dx, dy) * 14 + abs_of(dx - dy) * 10) * 2; };
        for (int h = 0; h < 8; ++h) {
            dd[sid(cid(si, sj), h, 1)] = 0;
            push(heur(si, sj), sid(cid(si, sj), h, 1));
        }
        i64 goal = -1;
        while (!heap.empty()) {
            std::pop_heap(heap.begin(), heap.end(), std::greater<u64>());
            const std::size_t st = static_cast<std::size_t>(heap.back() & 0xFFFFFFFFu);
            const i32 f = static_cast<i32>(heap.back() >> 32);
            heap.pop_back();
            const std::size_t c = st / (8 * (R + 1));
            const int h = static_cast<int>(st / (R + 1) % 8), r = static_cast<int>(st % (R + 1));
            const i32 i = static_cast<i32>(c % static_cast<std::size_t>(G)), j = static_cast<i32>(c / static_cast<std::size_t>(G));
            if (f - heur(i, j) > dd[st]) continue; // (stale)
            if (i == ei && j == ej && r >= 2) {
                goal = static_cast<i64>(st);
                break;
            }
            for (int turn = -1; turn <= 1; ++turn) {
                if (turn != 0 && (r < R || wet_near[c] != 0)) continue;
                const int nh = (h + turn + 8) % 8;
                const i32 ni = i + hdx[nh], nj = j + hdy[nh];
                if (ni < 0 || nj < 0 || ni >= G || nj >= G) continue;
                const std::size_t nc = cid(ni, nj);
                const i32 cc = cost[nc];
                if (cc < 0 || taken[nc] != 0) continue;
                if ((nh & 1) != 0 && taken[cid(i + hdx[nh], j)] != 0 && taken[cid(i, j + hdy[nh])] != 0) continue; // (nor across one between cells)
                const bool ends = (abs_of(ni - si) <= 2 && abs_of(nj - sj) <= 2) || (abs_of(ni - ei) <= 2 && abs_of(nj - ej) <= 2);
                const i32 climb = abs_of(hgt[nc] - hgt[c]);
                const i32 step = (nh % 2 == 0 ? 20 : 33) * min_of(cc, 400) / 16 + climb * climb * 20 + wet_step[c * 8 + static_cast<std::size_t>(nh)] * 150 + (ends ? 0 : avoid[nc]) + (turn != 0 ? 40 : 0) + (ends ? 0 : beside[nc] * 400);
                const int nr = turn == 0 ? min_of(r + 1, R) : 1;
                const std::size_t ns = sid(nc, nh, nr);
                const i32 nd = dd[st] + step;
                if (nd < dd[ns]) {
                    dd[ns] = nd;
                    from[ns] = static_cast<i32>(st);
                    push(nd + heur(ni, nj), ns);
                }
            }
        }
        if (goal < 0) continue;
        // A motorway that has to wander (nearly twice as long as the way, or crossing itself) is not built.
        {
            i32 n = 0;
            for (i64 st = goal; st >= 0; st = from[static_cast<std::size_t>(st)]) ++n;
            const i32 dx = abs_of(ei - si), dy = abs_of(ej - sj);
            if (n > (max_of(dx, dy) * 9) / 5 + 4) continue;
        }
        // The cells, and the corners: where the heading changes.
        std::vector<std::pair<i32, i32>> cells, corners;
        for (i64 st = goal; st >= 0; st = from[static_cast<std::size_t>(st)]) {
            const std::size_t c = static_cast<std::size_t>(st) / (8 * (R + 1));
            cells.emplace_back(static_cast<i32>(c % static_cast<std::size_t>(G)) * C + C / 2, static_cast<i32>(c / static_cast<std::size_t>(G)) * C + C / 2);
        }
        std::reverse(cells.begin(), cells.end());
        for (std::size_t q = 0; q < cells.size(); ++q) {
            if (q == 0 || q + 1 == cells.size()) {
                corners.push_back(cells[q]);
                continue;
            }
            const i32 h0x = cells[q].first - cells[q - 1].first, h0y = cells[q].second - cells[q - 1].second;
            const i32 h1x = cells[q + 1].first - cells[q].first, h1y = cells[q + 1].second - cells[q].second;
            if (h0x != h1x || h0y != h1y) corners.push_back(cells[q]);
        }
        for (const auto& t : cells) { // (motorways do not cross: only at an interchange; nor run side by side)
            const i32 ti0 = t.first / C, tj0 = t.second / C;
            taken[cid(ti0, tj0)] = 1;
            for (i32 oj = -3; oj <= 3; ++oj)
                for (i32 oi = -3; oi <= 3; ++oi)
                    if (ti0 + oi >= 0 && tj0 + oj >= 0 && ti0 + oi < G && tj0 + oj < G) beside[cid(ti0 + oi, tj0 + oj)] = 1;
        }
        motorway_lines.push_back(corners);
        motorway_cells.push_back(std::move(cells));
        motorway_years.push_back(link_year[li]);
        motorway_ends.push_back(links[li]);
    }
    // Laid now, before any other road.
    i64 tiles = 0;
    int diamonds_made = 0;
    // Every motorway first (a road laid for one, its town's arterial or a junction's link, would stand in a
    // later one's way at a bend), then their arterials and junctions.
    std::vector<std::vector<std::pair<i32, i32>>> laid_of(motorway_lines.size());
    for (std::size_t k = 0; k < motorway_lines.size(); ++k) {
        if (motorway_years[k] > year) continue; // a plan for later (roads-core lays it in its year)
        if (!lay_motorway(motorway_cells[k], motorway_lines[k], &laid_of[k])) {
            ++motorways_dropped;
            note("  a motorway dropped: " + last_why);
        }
    }
    for (std::size_t k = 0; k < motorway_lines.size(); ++k) {
        if (laid_of[k].empty()) continue;
        const std::vector<std::pair<i32, i32>>& laid = laid_of[k];
        const auto& line = motorway_lines[k];
        tiles += static_cast<i64>(laid.size());
        // No road runs along a motorway: its cells cost a road eight times as much (it still crosses, on a bridge).
        for (const auto& t : laid) {
            const std::size_t c = static_cast<std::size_t>(t.second / 4) * static_cast<std::size_t>(N / 4) + static_cast<std::size_t>(t.first / 4);
            if (c < cell_cost.size() && cell_cost[c] > 0) cell_cost[c] = static_cast<i16>(min_of<i32>(cell_cost[c] * 8, 30000));
        }
        // Each end joins its town by an arterial, end-on and in line with the motorway's last leg, then into the middle.
        if (laid.empty() || line.size() < 2) continue;
        for (int end = 0; end < 2; ++end) {
            const auto e0 = end == 0 ? line.front() : line.back();
            const auto e1 = end == 0 ? line[1] : line[line.size() - 2];
            const Place& pl = places[static_cast<std::size_t>(end == 0 ? motorway_ends[k].first : motorway_ends[k].second)];
            const i32 sx = e0.first > e1.first ? 1 : (e0.first < e1.first ? -1 : 0), sy = e0.second > e1.second ? 1 : (e0.second < e1.second ? -1 : 0);
            std::vector<std::pair<i32, i32>> art{e0, {e0.first + sx * 6, e0.second + sy * 6}, {pl.x, pl.y}};
            std::vector<std::pair<i32, i32>> laid2;
            lay_polyline(art, kRoadArterial, kSurfaceMarked, &laid2);
        }
        // Junctions on the way: on each straight axis stretch of 45 tiles or more, a link road straight across it (a
        // bridge over the motorway), joined to the nearest town or village, and a diamond.
        std::size_t run0 = 0;
        for (std::size_t q = 1; q <= laid.size(); ++q) {
            const bool same = q < laid.size() && ((laid[q].first == laid[q - 1].first && laid[q].first == laid[run0].first) ||
                                                  (laid[q].second == laid[q - 1].second && laid[q].second == laid[run0].second));
            if (same) continue;
            const std::size_t len = q - run0;
            // Every ~3 km along the stretch (its middle when it is shorter), joined to the nearest town or village
            // within ~3 km (a junction serves the country round it, not only a town).
            std::vector<std::size_t> at;
            if (len >= 45) {
                if (len < 420) at.push_back(run0 + len / 2);
                else
                    for (std::size_t off = 60; off + 60 <= len; off += 380) at.push_back(run0 + off);
            }
            for (const std::size_t ai : at) {
                const auto mid = laid[ai];
                const bool ns = laid[run0].first == laid[q - 1].first; // the stretch runs north-south
                int best = -1;
                i64 bd = 0;
                for (std::size_t pi = 0; pi < places.size(); ++pi) {
                    if (places[pi].rank > 2) continue;
                    const i64 d = isqrt64(static_cast<i64>(places[pi].x - mid.first) * (places[pi].x - mid.first) + static_cast<i64>(places[pi].y - mid.second) * (places[pi].y - mid.second));
                    const i64 dw = places[pi].rank <= 1 ? d * 2 / 3 : d; // (a town a little further off before a village)
                    if (d < 400 && (best < 0 || dw < bd)) {
                        best = static_cast<int>(pi);
                        bd = dw;
                    }
                }
                if (best >= 0) {
                    const Place& pl = places[static_cast<std::size_t>(best)];
                    const i32 side = ns ? (pl.x < mid.first ? -1 : 1) : (pl.y < mid.second ? -1 : 1);
                    // Straight across: 18 tiles each side of the centre line.
                    std::vector<std::pair<i32, i32>> link = ns ? std::vector<std::pair<i32, i32>>{{mid.first - 18, mid.second}, {mid.first + 18, mid.second}}
                                                                 : std::vector<std::pair<i32, i32>>{{mid.first, mid.second - 18}, {mid.first, mid.second + 18}};
                    std::vector<std::pair<i32, i32>> laid3;
                    if (lay_polyline(link, kRoadMain, year >= 1950 ? kSurfaceMarked : kSurfaceTarmac, &laid3) > 0) {
                        const std::pair<i32, i32> near_end = ns ? std::pair<i32, i32>{mid.first + side * 18, mid.second} : std::pair<i32, i32>{mid.first, mid.second + side * 18};
                        std::vector<std::pair<i32, i32>> to_town{near_end, {pl.x, pl.y}};
                        lay_polyline(to_town, kRoadMain, kSurfaceTarmac, &laid3);
                        const i32 hx = ns ? 2 * mid.first + 1 : 2 * mid.first, hy = ns ? 2 * mid.second : 2 * mid.second + 1;
                        for (const int heading : {ns ? 0 : 2, ns ? 4 : 6}) {
                            Command c = cmd::build_interchange(hx, hy, heading);
                            if (w->plan(c).ok() && w->execute(c).ok()) {
                                ++diamonds_made;
                                break;
                            }
                        }
                    }
                }
            }
            run0 = q;
        }
    }
    // The links of later years: roads-core's plans (api.md 24.6). The road authority keeps their land now (no
    // houses there) and lays each in its year in a running game.
    int planned = 0;
    for (std::size_t k = 0; k < motorway_lines.size(); ++k) {
        if (motorway_years[k] <= year || motorway_lines[k].size() < 2) continue;
        std::vector<std::pair<i32, i32>> mm;
        for (const auto& t : motorway_lines[k]) mm.emplace_back(t.first * kTileMm, t.second * kTileMm + kHalfTileMm);
        if (w->execute(cmd::plan_motorway(motorway_years[k], -1, mm)).ok()) ++planned;
    }
    int open_now = 0;
    for (const i32 y : motorway_years) open_now += y <= year ? 1 : 0;
    note("motorway plans for later years: " + std::to_string(planned) + ", interchanges " + std::to_string(diamonds_made));
    note("motorways: " + std::to_string(motorway_lines.size()) + " links planned, " + std::to_string(open_now - motorways_dropped) + " open by the start year (" + std::to_string(motorways_dropped) + " dropped: no whole motorway fitted), " + std::to_string(tiles) + " tiles");
}

// ---- The network ----
// Where a new road joins one that is there (night 5): a straight two-arm tile of an ordinary road within 4 tiles of
// (cx, cy), its neighbours along it straight too and no junction within two tiles along it, and the three tiles out
// to the side facing (tx, ty) free of road (with no road beside the first of them), so the join is a T whose new arm
// runs straight on for three tiles. The nearest such tile.
RgSnap Gen::snap_to_road(i32 cx, i32 cy, i32 tx, i32 ty) const {
    const Map& cm = w->map;
    RgSnap best;
    i64 best_d = -1;
    const auto road_at = [&](i32 x, i32 y) -> u16 { return in_map(x, y) ? cm.tile(x, y).road : static_cast<u16>(0); };
    for (i32 dy = -4; dy <= 4; ++dy)
        for (i32 dx = -4; dx <= 4; ++dx) {
            const i32 x = cx + dx, y = cy + dy;
            if (!in_map(x, y)) continue;
            const Tile& t = cm.tile(x, y);
            if (!road_ordinary(t.road) || t.track != 0 || t.station != 0 || (t.flags & kTileRoadDeck) != 0) continue;
            const u8 a = road_edges(t.road);
            if (a != 5 && a != 10) continue;
            const i32 ax = a == 5 ? 0 : 1, ay = a == 5 ? 1 : 0; // along the road
            bool ok = true;
            for (i32 k = -2; k <= 2 && ok; ++k) {
                if (k == 0) continue;
                const u16 r = road_at(x + k * ax, y + k * ay);
                ok = road_arm_count(r) < 3 && !(k * k == 1 && road_edges(r) != a);
            }
            if (!ok) continue;
            // the side facing the target
            const i32 sx = ay, sy = ax; // perpendicular
            const i64 dot = static_cast<i64>(tx - x) * sx + static_cast<i64>(ty - y) * sy;
            const i32 sgn = dot >= 0 ? 1 : -1;
            for (i32 k = 1; k <= 3 && ok; ++k) {
                const i32 px = x + sgn * sx * k, py = y + sgn * sy * k;
                ok = in_map(px, py) && cm.tile(px, py).road == 0 && (mark[ti(px, py)] & kMarkWater) == 0 && (cm.tile(px, py).flags & kTileBlocked) == 0;
                if (ok && k == 1) ok = road_at(px + ax, py + ay) == 0 && road_at(px - ax, py - ay) == 0;
            }
            if (!ok) continue;
            const i64 d = static_cast<i64>(dx) * dx + static_cast<i64>(dy) * dy;
            if (best_d >= 0 && d >= best_d) continue;
            best_d = d;
            best.ok = true;
            best.x = x;
            best.y = y;
            best.ox = sgn * sx;
            best.oy = sgn * sy;
        }
    return best;
}

// Every place on the one network (night 5): a place left on a road of its own (the stretches joined at a T, or the
// tidy-up) gets the old way, its whole line to the nearest place on the network, as before. Returns how many.
int Gen::rejoin_places() {
    const int n = static_cast<int>(places.size());
    const auto dist = [&](int a, int b) {
        const Place& p = places[static_cast<std::size_t>(a)];
        const Place& q = places[static_cast<std::size_t>(b)];
        return isqrt64(static_cast<i64>(p.x - q.x) * (p.x - q.x) + static_cast<i64>(p.y - q.y) * (p.y - q.y));
    };
    // Every place on the one network (night 5): a place the stretches above left on a road of its own gets the old
    // way, its whole line to the nearest bigger place on the network, as before.
    std::vector<i32> comp;
    const auto comp_near = [&](const Place& p) {
        for (i32 r = 0; r <= 8; ++r)
            for (i32 dy = -r; dy <= r; ++dy)
                for (i32 dx = -r; dx <= r; ++dx)
                    if (in_map(p.x + dx, p.y + dy) && comp[ti(p.x + dx, p.y + dy)] >= 0) return comp[ti(p.x + dx, p.y + dy)];
        return -1;
    };
    int rejoined = 0;
    for (int round = 0; round < 3; ++round) {
        road_components(w->map, comp);
        std::vector<i64> people(static_cast<std::size_t>(n), 0);
        i32 main_c = -1;
        {
            std::vector<std::pair<i32, i64>> tally;
            for (int a = 0; a < n; ++a) {
                const i32 c = comp_near(places[static_cast<std::size_t>(a)]);
                if (c < 0) continue;
                bool found = false;
                for (auto& t2 : tally)
                    if (t2.first == c) t2.second += places[static_cast<std::size_t>(a)].people, found = true;
                if (!found) tally.emplace_back(c, places[static_cast<std::size_t>(a)].people);
            }
            i64 most = -1;
            for (const auto& t2 : tally)
                if (t2.second > most) most = t2.second, main_c = t2.first;
        }
        int fixed = 0;
        for (int a = 0; a < n; ++a) {
            const Place& p = places[static_cast<std::size_t>(a)];
            if (comp_near(p) == main_c) continue;
            // From the place's own road (or its middle) to the nearest tile of the network's road (rings outwards).
            i32 ax = p.x, ay = p.y;
            for (i32 r = 0, found = 0; r <= 8 && found == 0; ++r)
                for (i32 dy = -r; dy <= r && found == 0; ++dy)
                    for (i32 dx = -r; dx <= r && found == 0; ++dx)
                        if (in_map(p.x + dx, p.y + dy) && comp[ti(p.x + dx, p.y + dy)] >= 0) ax = p.x + dx, ay = p.y + dy, found = 1;
            i32 bx = -1, by = -1;
            for (i32 r = 1; r <= 320 && bx < 0; ++r)
                for (i32 k = 0; k < 8 * r && bx < 0; ++k) { // the ring's tiles in a fixed order
                    const i32 side = k / (2 * r), off = k % (2 * r);
                    const i32 qx = side == 0 ? ax - r + off : (side == 1 ? ax + r : (side == 2 ? ax + r - off : ax - r));
                    const i32 qy = side == 0 ? ay - r : (side == 1 ? ay - r + off : (side == 2 ? ay + r : ay + r - off));
                    if (in_map(qx, qy) && comp[ti(qx, qy)] == main_c && road_ordinary(w->map.tile(qx, qy).road)) bx = qx, by = qy;
                }
            if (bx < 0) continue;
            (void)dist;
            const int cls = max_of<int>(kRoadLane, min_of<int>(kRoadMain, p.rank <= 1 ? kRoadMain : (p.rank == 2 ? kRoadStreet : kRoadLane)));
            const std::vector<std::pair<i32, i32>> cells = way_search(ax, ay, bx, by, cls);
            if (cells.empty()) continue;
            std::vector<std::pair<i32, i32>> laid;
            if (lay_polyline(simplify(cells, 3), cls, year >= 1935 ? kSurfaceTarmac : kSurfaceGravel, &laid) > 0) {
                ++fixed;
                road_components(w->map, comp); // (the next place may join this one)
            }
        }
        rejoined += fixed;
        if (fixed == 0) break;
    }
    return rejoined;
}

void Gen::road_network() {
    snapped = 0;
    prepare_ways();
    plan_motorways();
    const int n = static_cast<int>(places.size());
    std::vector<RgEdge> edges;
    const auto dist = [&](int a, int b) {
        const Place& p = places[static_cast<std::size_t>(a)];
        const Place& q = places[static_cast<std::size_t>(b)];
        return isqrt64(static_cast<i64>(p.x - q.x) * (p.x - q.x) + static_cast<i64>(p.y - q.y) * (p.y - q.y));
    };
    // A relative neighbourhood graph over the places up to a rank: a road between two places when no
    // third is nearer to both than they are to each other. It joins every place without crossing itself much.
    const auto rng = [&](int max_rank, int min_rank_one, int cls, i64 longest) {
        for (int a = 0; a < n; ++a)
            for (int b = a + 1; b < n; ++b) {
                const Place& p = places[static_cast<std::size_t>(a)];
                const Place& q = places[static_cast<std::size_t>(b)];
                if (p.rank > max_rank || q.rank > max_rank) continue;
                if (max_of(p.rank, q.rank) < min_rank_one) continue; // (those pairs were joined by a bigger class)
                const i64 d = dist(a, b);
                if (d > longest) continue;
                bool ok = true;
                for (int c = 0; c < n && ok; ++c) {
                    if (c == a || c == b || places[static_cast<std::size_t>(c)].rank > max_rank) continue;
                    ok = max_of(dist(a, c), dist(b, c)) >= d;
                }
                if (ok) edges.push_back(RgEdge{d, a, b, cls});
            }
    };
    rng(1, 0, year >= 1925 ? kRoadArterial : kRoadMain, N);      // the trunk roads between the towns and cities
    rng(2, 2, kRoadStreet, N / 5);                                 // B roads: villages among themselves and to the towns
    rng(3, 3, kRoadLane, N / 9);                                   // lanes to the hamlets
    // Every place joined at least once: to its nearest bigger place.
    for (int a = 0; a < n; ++a) {
        bool has = false;
        for (const RgEdge& e : edges) has = has || e.a == a || e.b == a;
        if (has) continue;
        int best = -1;
        for (int b = 0; b < n; ++b)
            if (b != a && places[static_cast<std::size_t>(b)].rank < places[static_cast<std::size_t>(a)].rank && (best < 0 || dist(a, b) < dist(a, best))) best = b;
        if (best >= 0) edges.push_back(RgEdge{dist(a, best), min_of(a, best), max_of(a, best), places[static_cast<std::size_t>(a)].rank >= 3 ? kRoadLane : kRoadStreet});
    }
    // The big roads first, so the small ones join them; shortest first within a class.
    std::sort(edges.begin(), edges.end(), [](const RgEdge& a, const RgEdge& b) { return a.cls != b.cls ? a.cls > b.cls : (a.d != b.d ? a.d < b.d : (a.a != b.a ? a.a < b.a : a.b < b.b)); });
    int built = 0, failed = 0;
    i64 tiles = 0;
    for (std::size_t k = 0; k < edges.size(); ++k) {
        const RgEdge& e = edges[k];
        const Place& a = places[static_cast<std::size_t>(e.a)];
        const Place& b = places[static_cast<std::size_t>(e.b)];
        const std::vector<std::pair<i32, i32>> cells = way_search(a.x, a.y, b.x, b.y, e.cls);
        if (cells.empty()) {
            ++failed;
            continue;
        }
        // Straightened where the land lets it: each leg becomes a run and a run at 45 degrees joined by a big curve.
        const i32 tol = e.cls >= kRoadArterial ? 8 : e.cls == kRoadMain ? 6 : e.cls == kRoadStreet ? 4 : 3;
        const int surface = e.cls >= kRoadMain ? (year >= 1925 ? kSurfaceTarmac : kSurfaceSetts) : (e.cls == kRoadStreet ? (year >= 1935 ? kSurfaceTarmac : kSurfaceGravel) : (year >= 1960 ? kSurfaceGravel : kSurfaceEarth));
        const int surf = e.cls == kRoadArterial && year >= 1950 ? kSurfaceMarked : surface;
        std::vector<std::pair<i32, i32>> laid;
        // Night 5 (docs/mechanics/14 section 9): where the way runs along a road that is there, it takes that road; only
        // the stretches off it are laid, each joining the road there at a T on a straight piece, its last tiles square to
        // it. (Laid whole, the simplified line ran beside the old road a tile or two off: two roads side by side, drawn
        // as a paved band.)
        int t = 0;
        {
            const Map& cm = w->map;
            const auto on_road = [&](std::size_t ci) {
                if (ci == 0 || ci + 1 == cells.size()) return false; // the places themselves: the line starts and ends there
                for (i32 y = cells[ci].second - 2; y <= cells[ci].second + 1; ++y)
                    for (i32 x = cells[ci].first - 2; x <= cells[ci].first + 1; ++x)
                        if (in_map(x, y) && road_ordinary(cm.tile(x, y).road)) return true;
                return false;
            };
            std::vector<u8> on(cells.size(), 0);
            bool any_on = false;
            for (std::size_t ci = 0; ci < cells.size(); ++ci) any_on = (on[ci] = on_road(ci) ? 1 : 0) != 0 || any_on;
            if (!any_on) {
                t = lay_polyline(simplify(cells, tol), e.cls, surf, &laid);
            } else {
                for (std::size_t i = 0; i < cells.size();) {
                    if (on[i] != 0) {
                        ++i;
                        continue;
                    }
                    std::size_t j = i;
                    while (j + 1 < cells.size() && on[j + 1] == 0) ++j;
                    const bool from_road = i > 0, to_road = j + 1 < cells.size();
                    std::vector<std::pair<i32, i32>> part(cells.begin() + static_cast<std::ptrdiff_t>(i), cells.begin() + static_cast<std::ptrdiff_t>(j) + 1);
                    std::vector<std::pair<i32, i32>> line = simplify(part, tol);
                    RgSnap sa, sb;
                    if (from_road) sa = snap_to_road(cells[i - 1].first, cells[i - 1].second, part.front().first, part.front().second);
                    if (to_road) sb = snap_to_road(cells[j + 1].first, cells[j + 1].second, part.back().first, part.back().second);
                    bool done = false;
                    if ((!from_road || sa.ok) && (!to_road || sb.ok) && !(sa.ok && sb.ok && sa.x == sb.x && sa.y == sb.y)) {
                        std::vector<std::pair<i32, i32>> mm;
                        if (sa.ok) {
                            mm.push_back(sa.node_mm(0));
                            mm.push_back(sa.node_mm(3));
                        }
                        for (const auto& c : line) {
                            const std::pair<i32, i32> q{c.first * kTileMm + kHalfTileMm, c.second * kTileMm + kHalfTileMm};
                            if ((sa.ok && &c == &line.front() && line.size() > 1) || (sb.ok && &c == &line.back() && line.size() > 1)) continue; // (the snaps stand for the ends)
                            mm.push_back(q);
                        }
                        if (sb.ok) {
                            mm.push_back(sb.node_mm(3));
                            mm.push_back(sb.node_mm(0));
                        }
                        tool::RoadDragOptions opt;
                        opt.cls = e.cls;
                        opt.surface = surf;
                        opt.bridges = true;
                        opt.curve_radius_m = road_curves ? 0 : -1;
                        Command c = tool::road_polyline(w->map, mm, opt);
                        if (mm.size() >= 2 && !c.ext.empty() && w->plan(c).ok() && w->execute(c).ok()) {
                            std::vector<RoadItem> items;
                            road_items_of(c, items);
                            for (const RoadItem& it : items) laid.emplace_back(it.x, it.y);
                            t += static_cast<int>(items.size());
                            done = true;
                            ++snapped;
                        }
                    }
                    if (!done) {
                        // As before: from the cells beside the road (the tidy-up takes what then runs beside it).
                        if (from_road) line.insert(line.begin(), cells[i - 1]);
                        if (to_road) line.push_back(cells[j + 1]);
                        t += lay_polyline(line, e.cls, surf, &laid);
                    }
                    i = j + 1;
                }
            }
        }
        cells_take_road(laid);
        tiles += t;
        if (t > 0) ++built;
        else ++failed;
        if ((k & 15) == 0) {
            tick(static_cast<u32>(k * 1000 / max_of<std::size_t>(1, edges.size())));
            if (stop()) return;
        }
    }
    // Interchanges: where a main road (or bigger) crosses a motorway's straight axis stretch, a diamond
    // (roads-core's build_interchange checks the 20 tiles of straight either side and the road on the ground).
    int diamonds = 0;
    {
        const Map& cm = w->map;
        std::vector<std::pair<i32, i32>> done;
        for (i32 y = 4; y < N - 4; ++y)
            for (i32 x = 4; x < N - 4; ++x) {
                const Tile& t = cm.tile(x, y);
                if (road_class(t.road) != kRoadMotorway) continue;
                const u8 arms = road_edges(t.road);
                if (arms != 5 && arms != 10) continue;
                const bool ns = arms == 5;
                // The crossing road in this row (a north-south motorway) or column: ordinary road tiles in line on both sides.
                const auto crossing_at = [&](i32 off) {
                    const i32 ax = ns ? x - off : x, ay = ns ? y : y - off, bx = ns ? x + off : x, by = ns ? y : y + off;
                    if (!in_map(ax, ay) || !in_map(bx, by)) return false;
                    const Tile& a = cm.tile(ax, ay);
                    const Tile& b = cm.tile(bx, by);
                    const u8 want = ns ? 10 : 5;
                    return joinable_road(a) && joinable_road(b) && road_class(a.road) >= kRoadMain && road_class(b.road) >= kRoadMain &&
                           (road_edges(a.road) & want) == want && (road_edges(b.road) & want) == want;
                };
                if (!crossing_at(4) && !crossing_at(6)) continue;
                bool near_done = false;
                for (const auto& d : done) near_done = near_done || max_of(abs_of(d.first - x), abs_of(d.second - y)) < 60;
                if (near_done) continue;
                // The node where the crossing road's row (column) begins on the centre line; try both headings.
                const i32 hx = ns ? 2 * x + 1 : 2 * x, hy = ns ? 2 * y : 2 * y + 1;
                for (const int heading : {ns ? 0 : 2, ns ? 4 : 6}) {
                    Command c = cmd::build_interchange(hx, hy, heading);
                    if (w->plan(c).ok() && w->execute(c).ok()) {
                        ++diamonds;
                        done.emplace_back(x, y);
                        break;
                    }
                }
            }
    }
    if (diamonds > 0) note("motorway interchanges " + std::to_string(diamonds));
    {
        const int rejoined = rejoin_places();
        note("roads between places: " + std::to_string(rejoined) + " places joined again to the network by a road of their own");
        const i32 tidied = road_layout_tidy(w->map, 0, 0, N - 1, N - 1);
        note("roads between places: " + std::to_string(snapped) + " stretches joined to a road there at a T; layout tidy " + std::to_string(tidied) + ", still breaking " +
             std::to_string(road_layout_breaks(w->map, 0, 0, N - 1, N - 1)));
    }
    // Roads in a new region belong to nobody (they are the county's, as a town's are).
    for (u32 t = 0; t < w->map.tile_count(); ++t) {
        const Tile& tc = static_cast<const Map&>(w->map).tile_at(t);
        if (tc.road != 0 && tc.owner != 0xFF) w->map.tile_at(t).owner = 0xFF;
        if (tc.road != 0) mark[t] |= kMarkRoad;
    }
    char buf[200];
    std::snprintf(buf, sizeof buf, "roads between places: %d built (%lld tiles), %d with no way found, %d legs neither road tool would lay", built, static_cast<long long>(tiles), failed, legs_dropped);
    note(buf);
}

} // namespace wb::region_impl
