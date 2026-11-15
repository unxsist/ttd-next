#include <algorithm>
#include <cstdio>
#include <functional>

#include "wb/command.h"
#include "wb/road.h"

#include "region_internal.h"

namespace wb::region_impl {

void Gen::build_places() {
    Map& m = w->map;
    const Content& ct = *w->content;
    // Buildings by the period they were built in (a town's core is old, its edges newer) and by
    // height class; footprints up to 2 x 2.
    const auto pick = [&](i32 built, int cls, u32 key, int max_fp) -> int {
        int found = -1;
        u32 n = 0;
        for (int want = cls; want >= 1 && found < 0; --want)
            for (std::size_t k = 0; k < ct.objects.size(); ++k) {
                const ObjectType& o = ct.objects[k];
                if (o.population == 0 || !o.built_in(built) || o.fp_w == 0 || o.fp_w > max_fp || o.fp_h > 2 || o.per_people > 0 || o.main_road) continue;
                if (o.height_class != want || o.plot == kPlotIndustry) continue;
                ++n;
                if (h3(static_cast<i64>(key), static_cast<i64>(n), 107) % n == 0) found = static_cast<int>(k); // a keyed pick among them
            }
        return found;
    };
    int houses = 0;
    std::vector<int> fail_count(200, 0);
    for (std::size_t pk = 0; pk < places.size(); ++pk) {
        Place& p = places[pk];
        const CmdResult tr = w->execute(cmd::create_town(p.x, p.y, p.name.c_str()));
        if (!tr.ok()) continue;
        p.town = tr.id;
        // Streets: a grid of irregular blocks round the middle, along the axes.
        const i32 R = p.radius;
        std::vector<i32> cols, rows;
        for (i32 k = -R; k <= R;) {
            cols.push_back(p.x + k);
            k += 7 + static_cast<i32>(h3(p.x + k, p.y, 101) % 5);
        }
        for (i32 k = -R; k <= R;) {
            rows.push_back(p.y + k);
            k += 7 + static_cast<i32>(h3(p.x, p.y + k, 102) % 5);
        }
        if (p.rank >= 2) { // a village is a street or two
            cols = {p.x};
            rows = p.rank == 2 ? std::vector<i32>{p.y} : std::vector<i32>{};
            if (p.rank == 3) rows = {p.y};
        }
        std::vector<u8> street(static_cast<std::size_t>((2 * R + 1) * (2 * R + 1)), 0);
        const auto in = [&](i32 x, i32 y) { return x >= p.x - R && x <= p.x + R && y >= p.y - R && y <= p.y + R && x > 1 && y > 1 && x < N - 2 && y < N - 2; };
        const auto sidx = [&](i32 x, i32 y) { return static_cast<std::size_t>((y - p.y + R) * (2 * R + 1) + (x - p.x + R)); };
        const auto usable = [&](i32 x, i32 y) {
            const Tile& t = static_cast<const Map&>(m).tile(x, y);
            return (mark[ti(x, y)] & kMarkWater) == 0 && t.station == 0 && (t.flags & kTileBlocked) == 0 && t.track == 0;
        };
        // Each street ends where the town's shape (a noisy disc) ends.
        const auto inside_shape = [&](i32 x, i32 y) {
            const i64 d = isqrt64(static_cast<i64>(x - p.x) * (x - p.x) + static_cast<i64>(y - p.y) * (y - p.y));
            return d <= R * (800 + vnoise(x, y, max_of(6, R / 2), 103) * 200 / 1024) / 1000;
        };
        for (const i32 cx : cols)
            for (i32 y = p.y - R; y <= p.y + R; ++y)
                if (in(cx, y) && inside_shape(cx, y) && usable(cx, y)) street[sidx(cx, y)] = 1;
        for (const i32 cy : rows)
            for (i32 x = p.x - R; x <= p.x + R; ++x)
                if (in(x, cy) && inside_shape(x, cy) && usable(x, cy)) street[sidx(x, cy)] = 1;
        // Lay them: arms to every neighbouring road tile, the town's own (owner nobody).
        const int cls = p.rank == 0 ? kRoadStreet : (p.rank == 1 ? kRoadStreet : kRoadLane);
        const int surface = p.rank <= 1 ? (year >= 1925 ? kSurfaceTarmac : kSurfaceSetts) : kSurfaceGravel;
        for (i32 y = p.y - R; y <= p.y + R; ++y)
            for (i32 x = p.x - R; x <= p.x + R; ++x) {
                if (!in(x, y) || street[sidx(x, y)] == 0) continue;
                Tile& t = m.tile(x, y);
                int arms = road_edges(t.road);
                static const i32 dx[4] = {0, 1, 0, -1}, dy[4] = {-1, 0, 1, 0};
                for (int e = 0; e < 4; ++e) {
                    const i32 nx = x + dx[e], ny = y + dy[e];
                    const bool nb = (in(nx, ny) && street[sidx(nx, ny)] != 0);
                    if (nb) arms |= 1 << e;
                    else if (static_cast<const Map&>(m).tile(nx, ny).road != 0 && (static_cast<const Map&>(m).tile(nx, ny).flags & kTileRoadDeck) == 0) {
                        arms |= 1 << e;
                        Tile& o = m.tile(nx, ny);
                        o.road = static_cast<u16>((o.road & ~0xFu) | (road_edges(o.road) | (1 << ((e + 2) & 3))));
                    }
                }
                const int keep_cls = max_of<int>(cls, road_class(t.road));
                t.road = make_road(keep_cls, arms, t.road != 0 ? max_of<int>(surface, road_surface(t.road)) : surface);
                t.owner = 0xFF;
                mark[ti(x, y)] |= kMarkRoad | kMarkTown;
            }
        // Houses on both sides of every road tile in the town, facing it.
        const i32 HR = R + 2;
        int placed = 0;
        const i32 want = p.people;
        i32 people = 0;
        for (i32 ring = 0; ring <= HR && people < want; ++ring) {
            for (i32 y = p.y - ring; y <= p.y + ring && people < want; ++y)
                for (i32 x = p.x - ring; x <= p.x + ring && people < want; ++x) {
                    if (static_cast<i32>(isqrt64(static_cast<i64>(x - p.x) * (x - p.x) + static_cast<i64>(y - p.y) * (y - p.y))) != ring) continue; // round, not square
                    if (x < 2 || y < 2 || x >= N - 2 || y >= N - 2) continue;
                    const Tile& t = static_cast<const Map&>(m).tile(x, y);
                    if (t.road != 0 || (t.flags & kTileBlocked) != 0 || (mark[ti(x, y)] & kMarkWater) != 0) continue;
                    // Which side is the road? Face it.
                    int face = -1;
                    static const i32 dx[4] = {0, 1, 0, -1}, dy[4] = {-1, 0, 1, 0};
                    for (int e = 0; e < 4 && face < 0; ++e)
                        if (static_cast<const Map&>(m).tile(x + dx[e], y + dy[e]).road != 0 && (static_cast<const Map&>(m).tile(x + dx[e], y + dy[e]).flags & kTileRoadDeck) == 0) face = e;
                    if (face < 0) continue;
                    const i32 d = max_of(abs_of(x - p.x), abs_of(y - p.y));
                    const int cls_h = p.rank == 0 ? (d < R / 3 ? 3 : 2) : (p.rank == 1 ? (d < R / 3 ? 2 : 1) : 1);
                    // Its period: the old core from the 1860s, the edges up to the start year.
                    const i32 built = 1860 + (year - 1860) * min_of<i32>(1000, d * 1300 / max_of(1, R)) / 1000;
                    const int max_fp = p.rank == 0 && d < R / 2 ? 4 : 2; // blocks of flats in a city's middle
                    int type = pick(built, cls_h, h3(x, y, 105), max_fp);
                    if (type < 0) type = pick(year, cls_h, h3(x, y, 108), max_fp);
                    if (type < 0) continue;
                    const ObjectType& o = ct.objects[static_cast<std::size_t>(type)];
                    // rot: the front (-Y at rot 0, facing south) towards the road (S 0, E 1, N 2, W 3).
                    const int rot = face;
                    const i32 fw = (rot & 1) != 0 ? o.fp_h : o.fp_w, fh = (rot & 1) != 0 ? o.fp_w : o.fp_h;
                    // The footprint grows away from the road: shift so its road side lies along the road.
                    i32 x0 = x, y0 = y;
                    if (face == 3) x0 = x;       // road west: grow east
                    if (face == 1) x0 = x - fw + 1;
                    if (face == 0) y0 = y;
                    if (face == 2) y0 = y - fh + 1;
                    const i64 cxmm = static_cast<i64>(x0) * kTileMm + fw * kTileMm / 2, cymm = static_cast<i64>(y0) * kTileMm + fh * kTileMm / 2;
                    const CmdResult r = w->execute(cmd::place_object(type, static_cast<i32>(cxmm), static_cast<i32>(cymm), rot, static_cast<i32>(h3(x, y, 106) & 0xFFFF)));
                    if (!r.ok()) ++fail_count[static_cast<int>(r.err)];
                    if (r.ok()) {
                        ++placed;
                        people += o.population;
                        for (i32 j = y0; j < y0 + fh; ++j)
                            for (i32 i = x0; i < x0 + fw; ++i) mark[ti(i, j)] |= kMarkTown;
                    }
                }
        }
        houses += placed;
        if (p.rank <= 1) {
            int st = 0;
            for (const u8 v : street) st += v;
            char b2[160];
            std::snprintf(b2, sizeof b2, "  %s: radius %d, %zu cols %zu rows, %d street tiles, %d buildings, %d people", p.name.c_str(), R, cols.size(), rows.size(), st, placed, people);
            note(b2);
        }
        // The town's plan: its street grid carried on outwards, opening as it grows.
        if (p.rank <= 1) {
            const i32 R2 = R * 3 / 2;
            for (const i32 cx : cols)
                for (i32 y = p.y - R2; y <= p.y + R2; ++y) {
                    if (abs_of(y - p.y) <= R || y < 2 || y >= N - 2 || cx < 2 || cx >= N - 2 || !usable(cx, y) || static_cast<const Map&>(m).tile(cx, y).road != 0) continue;
                    const i32 opens = p.people + (abs_of(y - p.y) - R) * p.people / R;
                    w->execute(cmd::plan_road(p.town, cx, y, kRoadStreet, 5, opens));
                }
            for (const i32 cy : rows)
                for (i32 x = p.x - R2; x <= p.x + R2; ++x) {
                    if (abs_of(x - p.x) <= R || x < 2 || x >= N - 2 || cy < 2 || cy >= N - 2 || !usable(x, cy) || static_cast<const Map&>(m).tile(x, cy).road != 0) continue;
                    const i32 opens = p.people + (abs_of(x - p.x) - R) * p.people / R;
                    w->execute(cmd::plan_road(p.town, x, cy, kRoadStreet, 10, opens));
                }
        }
    }
    char buf[120];
    std::snprintf(buf, sizeof buf, "places: %zu, buildings %d", places.size(), houses);
    note(buf);
    for (int e = 0; e < 200; ++e)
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
