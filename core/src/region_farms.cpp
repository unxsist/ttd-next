// The region's countryside (docs/core/region.md): the coast's covers, farmsteads on their lanes,
// fields split from the land between the roads along its lie, hedges, hedgerows and walls on
// their boundaries (Tile::hedge, api.md 23.3), woods that share those boundaries, heath, marsh and
// water meadows, orchards by the villages; and the era: before 1950 small fields and many hedges,
// after it a farm's arable fields thrown together, rape from 1970, maize from 1975, conifer
// plantations on the moor and heath from 1930.
#include <algorithm>
#include <cstdio>

#include "wb/command.h"
#include "wb/road.h"

#include "region_internal.h"

namespace wb::region_impl {

namespace {

enum FarmKind : u8 { kFarmMixed = 0, kFarmArable = 1, kFarmDairy = 2, kFarmHill = 3, kFarmGarden = 4 };

struct Leaf {
    i32 x0 = 1 << 30, y0 = 1 << 30, x1 = -1, y1 = -1; // bounds
    i64 sx = 0, sy = 0;                                // sums of tile positions (the centroid)
    u32 area = 0;
    u8 lie = 0;     // the rows' direction (kVarRowsMask's meaning)
    u32 farm = 0xFFFFFFFFu;
    u32 root = 0;   // after merging: the field it is part of
    u8 use = 0;     // Ground
    u8 forest = 0;  // tree type + 1 when a wood
    u8 density = 0;
    u8 tone = 0;
    i32 cx() const { return area > 0 ? static_cast<i32>(sx / area) : 0; }
    i32 cy() const { return area > 0 ? static_cast<i32>(sy / area) : 0; }
};

u32 rg_find(std::vector<u32>& parent, u32 a) {
    while (parent[a] != a) {
        parent[a] = parent[parent[a]];
        a = parent[a];
    }
    return a;
}

} // namespace

void Gen::farms_and_fields() {
    Map& m = w->map;
    const Content& ct = *w->content;
    const std::size_t NT = static_cast<std::size_t>(N) * static_cast<std::size_t>(N);
    const int oak = ct.find_object("tree_oak_a"), beech = ct.find_object("tree_beech_a"), spruce = ct.find_object("tree_spruce_a"), birch = ct.find_object("tree_birch_a");
    const int pine = ct.find_object("tree_pine_a"), willow = ct.find_object("tree_willow_a"), poplar = ct.find_object("tree_poplar_a"), lime = ct.find_object("tree_lime_a");
    const auto tree = [](int t, int fallback) { return static_cast<u8>((t >= 0 ? t : fallback) + 1); };
    const Map& cm = m;

    // ---- The coast's covers: beaches of varying width, dunes behind the wide ones, shingle and rock under the
    // cliffs and headlands, salt marsh and marsh round the estuary ----
    i64 coast_tiles = 0;
    for (i32 y = 0; y < N; ++y)
        for (i32 x = 0; x < N; ++x) {
            const std::size_t t = ti(x, y);
            if (seam[t] != 0) continue;
            const i32 d = shore_d[t];
            if (d > 40) continue;
            if ((mark[t] & (kMarkWater | kMarkRoad | kMarkTown)) != 0 || cm.tile(x, y).station != 0 || (cm.tile(x, y).flags & kTileBlocked) != 0) continue;
            const i32 dist_mouth = mouth_x >= 0 ? max_of(abs_of(x - mouth_x), abs_of(y - mouth_y)) : 1 << 20;
            const bool estuary = dist_mouth < sc(260);
            const bool cl = cliff_at(x, y);
            const i64 bw = 1 + max_of<i64>(0, vnoise(x, y, sc(90), 305) + 300) * 5 / 1324; // the beach's width: 1 to 6 tiles
            Ground g = Ground::Grass;
            if (estuary && d <= 6 + static_cast<i32>(vnoise(x, y, 40, 306) * 14 / 1024 + 14)) g = d <= 2 ? Ground::SaltMarsh : (d <= 14 ? Ground::SaltMarsh : Ground::Marsh);
            else if (cl && d <= 8) g = d <= 1 ? Ground::Shingle : (cm.tile_high(x, y) - cm.tile_low(x, y) >= 3 ? Ground::Rock : Ground::Grass); // the cliff and its foot
            else if (!cl && d <= bw) g = Ground::Sand;
            else if (!cl && bw >= 4 && d <= bw + 3) g = (h3(x, y / 3, 302) % 3 == 0) ? Ground::Scrub : Ground::Sand; // dunes: marram and buckthorn
            if (g == Ground::Grass) continue;
            Tile& tl = m.tile(x, y);
            tl.ground = static_cast<u8>(g);
            tl.ground_var = static_cast<u8>((h3(x / 4, y / 4, 303) & 15) << 4);
            mark[t] |= kMarkKeep;
            ++coast_tiles;
        }
    tick(60);

    // ---- Farmsteads: one for every few dozen hectares, on a lane of their own ----
    const auto zone_at = [&](i32 x, i32 y) { return zone[ti(clamp_of(x, 0, N - 1), clamp_of(y, 0, N - 1))]; };
    const auto open_tile = [&](i32 x, i32 y) {
        if (!in_map(x, y)) return false;
        const u8 mk = mark[ti(x, y)];
        if ((mk & (kMarkWater | kMarkTown | kMarkRoad | kMarkKeep | kMarkFarm)) != 0) return false;
        const Tile& t = cm.tile(x, y);
        return (t.flags & kTileBlocked) == 0 && t.station == 0 && t.road == 0 && t.track == 0;
    };
    const auto farm_free = [&](i32 x, i32 y) { return open_tile(x, y) && (cm.tile(x, y).flags & kTileRoadReserve) == 0; }; // (no farmyard on a motorway's kept land)
    const auto near_place = [&](i32 x, i32 y) {
        i32 best = 1 << 30;
        for (const Place& p : places) best = min_of(best, max_of(abs_of(p.x - x), abs_of(p.y - y)) - p.radius);
        return best;
    };
    const int farmhouse = ct.find_object("farmhouse_a"), barn = ct.find_object("barn_a"), cartshed = ct.find_object("shed_cart_a"), haystack = ct.find_object("haystack_a");
    {
        const i32 step = 84; // about 670 m apart on the 32 km map
        int made = 0, lanes = 0;
        for (i32 gy = step / 2; gy < N - step / 2; gy += step) {
            for (i32 gx = step / 2; gx < N - step / 2; gx += step) {
                const u32 r = h3(gx, gy, 311);
                const i32 x = gx + static_cast<i32>(r % static_cast<u32>(step)) - step / 2, y = gy + static_cast<i32>((r >> 12) % static_cast<u32>(step)) - step / 2;
                if (!in_map(x, y) || x < 4 || y < 4 || x >= N - 4 || y >= N - 4) continue;
                const u8 z = zone_at(x, y);
                if (z == kZoneSea) continue;
                // Fewer farms on the downs and the moor (bigger holdings), none on the heath.
                if ((z == kZoneDowns || z == kZoneMoor) && (r >> 24) % 3 == 0) continue;
                if (z == kZoneHeath && (r >> 24) % 3 != 0) continue;
                if (z == kZoneScarp) continue;
                if (near_place(x, y) < 6) continue;
                // A flat, dry spot with room for the yard (3 x 3).
                bool ok = true;
                for (i32 j = y - 2; j <= y + 2 && ok; ++j)
                    for (i32 i = x - 2; i <= x + 2 && ok; ++i) ok = farm_free(i, j);
                if (!ok || flatness(x, y, 3) > 2) continue;
                // Its lane: straight to the nearest road along one of the four ways (a farm track runs
                // straight), else round the obstacles, breadth first over open land (at most about 1.2 km).
                const i32 R = 150;
                std::vector<std::pair<i32, i32>> path; // from the road's tile back to the farm
                {
                    i32 best_len = R + 1, best_e = -1;
                    const auto passable = [&](i32 i, i32 j) { return open_tile(i, j) && abs_of(cm.tile_high(i, j) - cm.tile_low(i, j)) <= 2; };
                    for (int e = 0; e < 4; ++e)
                        for (i32 d = 1; d <= min_of(R, best_len - 1); ++d) {
                            const i32 i = x + kEdgeDx[e] * d, j = y + kEdgeDy[e] * d;
                            if (!in_map(i, j)) break;
                            const Tile& nt = cm.tile(i, j);
                            if (joinable_road(nt)) {
                                best_len = d;
                                best_e = e;
                                break;
                            }
                            if (!passable(i, j)) break;
                        }
                    if (best_e >= 0 && best_len <= 50) // (a farm track runs straight, but not for a kilometre)
                        for (i32 d = best_len; d >= 0; --d) path.emplace_back(x + kEdgeDx[best_e] * d, y + kEdgeDy[best_e] * d);
                }
                if (path.empty()) {
                const i32 W = 2 * 40 + 1; // round obstacles only nearby: a farm far from any road has a track of its own, not a public lane
                const i32 R2 = 40;
                std::vector<i32> from(static_cast<std::size_t>(W) * static_cast<std::size_t>(W), -2);
                const auto li = [&](i32 i, i32 j) { return static_cast<std::size_t>((j - y + R2) * W + (i - x + R2)); };
                std::vector<std::pair<i32, i32>> q;
                q.emplace_back(x, y);
                from[li(x, y)] = -1;
                i32 hit_x = -1, hit_y = -1;
                for (std::size_t qi = 0; qi < q.size() && hit_x < 0; ++qi) {
                    const i32 cx = q[qi].first, cy = q[qi].second;
                    static const i32 ddx[4] = {1, 0, -1, 0}, ddy[4] = {0, 1, 0, -1};
                    const int first = static_cast<int>(h3(x, y, 313) % 4u); // no favourite direction
                    for (int e0 = 0; e0 < 4 && hit_x < 0; ++e0) {
                        const int e = (e0 + first) & 3;
                        const i32 nx = cx + ddx[e], ny = cy + ddy[e];
                        if (abs_of(nx - x) > R2 || abs_of(ny - y) > R2 || !in_map(nx, ny) || from[li(nx, ny)] != -2) continue;
                        const Tile& nt = cm.tile(nx, ny);
                        if (joinable_road(nt)) {
                            from[li(nx, ny)] = static_cast<i32>(li(cx, cy));
                            hit_x = nx;
                            hit_y = ny;
                            break;
                        }
                        if (!open_tile(nx, ny) || abs_of(cm.tile_high(nx, ny) - cm.tile_low(nx, ny)) > 2) continue;
                        from[li(nx, ny)] = static_cast<i32>(li(cx, cy));
                        q.emplace_back(nx, ny);
                    }
                }
                for (std::size_t k = li(hit_x, hit_y); hit_x >= 0;) { // (none found: the farm is reached by its own field track)
                    const i32 px = static_cast<i32>(k % static_cast<std::size_t>(W)) + x - R2, py = static_cast<i32>(k / static_cast<std::size_t>(W)) + y - R2;
                    path.emplace_back(px, py);
                    if (from[k] < 0) break;
                    k = static_cast<std::size_t>(from[k]);
                }
                }
                std::vector<RoadItem> items;
                for (std::size_t k = 0; k < path.size(); ++k) {
                    RoadItem it;
                    it.x = path[k].first;
                    it.y = path[k].second;
                    for (const std::size_t nb : {k - 1, k + 1}) {
                        if (nb >= path.size()) continue;
                        const i32 ex = path[nb].first - it.x, ey = path[nb].second - it.y;
                        it.arms = static_cast<u8>(it.arms | (ey < 0 ? 1 : ex > 0 ? 2 : ey > 0 ? 4 : 8));
                    }
                    items.push_back(it);
                }
                // Night 5 (docs/mechanics/14 section 9): a lane that would break the layout rules where it meets the road
                // (a paved square, a bend at a junction) is not laid: the farm keeps its own field track.
                bool fits = true;
                {
                    const auto after = [&](i32 qx, i32 qy) -> u16 {
                        if (!in_map(qx, qy)) return 0;
                        u16 r = cm.tile(qx, qy).road;
                        for (const RoadItem& it : items)
                            if (it.x == qx && it.y == qy) r = make_road(max_of<int>(kRoadLane, road_class(r)), road_edges(r) | it.arms, road_surface(r));
                        return r; // (its first item is the road it joins, which gets the arm to the lane)
                    };
                    for (const RoadItem& it : items)
                        if (fits) fits = road_layout_at(after, it.x, it.y) == RoadLayout::Ok;
                }
                if (fits && items.size() >= 2 && w->execute(cmd::build_road(items, kRoadLane, year >= 1950 ? kSurfaceGravel : kSurfaceEarth)).ok()) {
                    ++lanes;
                    for (const auto& p : path) {
                        mark[ti(p.first, p.second)] |= kMarkRoad;
                        m.tile(p.first, p.second).owner = 0xFF;
                    }
                }
                // The farmstead: the house facing the lane's first tile, a barn and a cart shed round a gravel yard.
                Farm f;
                f.x = x;
                f.y = y;
                const u32 k2 = h3(x, y, 315);
                switch (z) {
                // Before 1960 farming was mixed and half grass; after it the arable spreads (and its fields grow).
                case kZoneDowns: f.kind = k2 % 100 < (year < 1960 ? 45u : 75u) ? kFarmArable : kFarmMixed; break;
                case kZoneMoor: f.kind = kFarmHill; break;
                case kZonePlain: f.kind = k2 % 100 < (year < 1960 ? 30u : 50u) ? kFarmArable : (k2 % 100 < 88 ? kFarmMixed : kFarmGarden); break;
                case kZoneHeath: f.kind = k2 % 100 < 50 ? kFarmMixed : kFarmDairy; break;
                default: f.kind = k2 % 100 < 45 ? kFarmDairy : (k2 % 100 < (year < 1960 ? 92u : 78u) ? kFarmMixed : kFarmArable); break;
                }
                f.stage = static_cast<u8>((k2 >> 8) & 3);
                const std::pair<i32, i32> lane0 = path.size() >= 2 ? path[path.size() - 2] : std::pair<i32, i32>{x, y - 1};
                const i32 lx = lane0.first - x, ly = lane0.second - y;
                const int face = ly < 0 ? 0 : lx > 0 ? 1 : ly > 0 ? 2 : 3;
                for (i32 j = y - 1; j <= y + 1; ++j)
                    for (i32 i = x - 1; i <= x + 1; ++i) {
                        if (!open_tile(i, j)) continue;
                        Tile& t = m.tile(i, j);
                        t.ground = static_cast<u8>(Ground::Gravel);
                        mark[ti(i, j)] |= kMarkFarm;
                    }
                const auto put = [&](int type, i32 tx, i32 ty, int rot, i32 fw, i32 fh) {
                    if (type < 0) return;
                    const i32 cxmm = tx * kTileMm + fw * kTileMm / 2, cymm = ty * kTileMm + fh * kTileMm / 2;
                    w->execute(cmd::place_object(type, cxmm, cymm, rot, static_cast<i32>(h3(tx, ty, 317) & 0xFFFF)));
                };
                // The house on the lane side, the barn opposite, the shed beside.
                static const i32 fx[4] = {0, 1, 0, -1}, fy[4] = {-1, 0, 1, 0};
                put(farmhouse, x + fx[face], y + fy[face], face, 1, 1);
                const int side = (face + 1) & 3;
                if ((face & 1) == 0) put(barn, x + fx[side], y - (fy[face] < 0 ? 0 : 1), face, 1, 2);
                else put(barn, x - (fx[face] < 0 ? 0 : 1), y + fy[side], face, 2, 1);
                put(cartshed, x - fx[side], y - fy[side], side, 1, 1);
                if (haystack >= 0 && year < 1960 && (k2 >> 16) % 2 == 0) {
                    MapObject o;
                    o.type = static_cast<u16>(haystack);
                    o.x_mm = (x - fx[face] * 2) * kTileMm + kHalfTileMm;
                    o.y_mm = (y - fy[face] * 2) * kTileMm + kHalfTileMm;
                    o.variant = h3(x, y, 319);
                    m.objects.create(o);
                }
                for (i32 j = y - 2; j <= y + 2; ++j)
                    for (i32 i = x - 2; i <= x + 2; ++i)
                        if (in_map(i, j) && (cm.tile(i, j).flags & kTileBlocked) != 0) mark[ti(i, j)] |= kMarkFarm;
                farms.push_back(f);
                ++made;
            }
            tick(60 + static_cast<u32>(gy * 200 / N));
            if (stop()) return;
        }
        char b[120];
        std::snprintf(b, sizeof b, "farmsteads %d (%d lanes), coast covers %lld tiles", made, lanes, static_cast<long long>(coast_tiles));
        note(b);
    }

    // ---- Fields: the open land between the roads, split again and again along its lie ----
    std::vector<u32> leaf_of(NT, 0xFFFFFFFFu);
    std::vector<u8> open(NT, 0);
    for (i32 y = 0; y < N; ++y)
        for (i32 x = 0; x < N; ++x) open[ti(x, y)] = open_tile(x, y) ? 1 : 0;
    // Bisected tiles (a boundary runs across them corner to corner): the tile and the field on its far side.
    std::vector<std::pair<u32, u32>> diag;
    std::vector<Leaf> leaves;
    std::vector<u32> idx;
    // Sixteen directions, 11.25 degrees apart, as cos and sin x 1024 (whole numbers: the same on every machine).
    static const i32 kDirC[16] = {1024, 1004, 946, 851, 724, 569, 392, 200, 0, -200, -392, -569, -724, -851, -946, -1004};
    static const i32 kDirS[16] = {0, 200, 392, 569, 724, 851, 946, 1004, 1024, 1004, 946, 851, 724, 569, 392, 200};
    struct Range {
        std::size_t lo, hi;
        u8 lie; // the block's lie, 0..15
        u32 key;
        int depth;
    };
    std::vector<Range> stack;
    i64 blocks = 0;
    for (i32 sy = 0; sy < N; ++sy) {
        for (i32 sx = 0; sx < N; ++sx) {
            if (open[ti(sx, sy)] != 1) continue;
            // A block: the open land reached from here without crossing a road, water or a place.
            const std::size_t lo = idx.size();
            idx.push_back(static_cast<u32>(ti(sx, sy))); // (the block's tiles are its own search queue)
            open[ti(sx, sy)] = 2;
            i64 ns = 0, ew = 0, ne = 0, nw = 0, sxx = 0, syy = 0;
            for (std::size_t qi = lo; qi < idx.size(); ++qi) {
                const i32 x = static_cast<i32>(idx[qi] & nmask), y = static_cast<i32>(idx[qi] >> nshift);
                sxx += x;
                syy += y;
                static const i32 ddx[4] = {1, 0, -1, 0}, ddy[4] = {0, 1, 0, -1};
                for (int e = 0; e < 4; ++e) {
                    const i32 nx = x + ddx[e], ny = y + ddy[e];
                    if (!in_map(nx, ny)) continue;
                    const std::size_t nt = ti(nx, ny);
                    if (open[nt] == 1) {
                        open[nt] = 2;
                        idx.push_back(static_cast<u32>(nt));
                    } else if ((mark[nt] & kMarkRoad) != 0) { // the roads round it give it its lie
                        const u8 arms = road_edges(cm.tile(nx, ny).road);
                        if (arms == 5) ++ns;
                        else if (arms == 10) ++ew;
                        else if (arms == 3 || arms == 12) ++ne;
                        else if (arms == 6 || arms == 9) ++nw;
                    }
                }
            }
            ++blocks;
            const u32 key = h3(sx, sy, 331);
            const i32 bcx = static_cast<i32>(sxx / static_cast<i64>(idx.size() - lo)), bcy = static_cast<i32>(syy / static_cast<i64>(idx.size() - lo));
            int lie = 0;
            if (ns + ew + ne + nw >= 12) {
                const i64 best = max_of(max_of(ns, ew), max_of(ne, nw));
                lie = best == ew ? 0 : best == ne ? 4 : best == ns ? 8 : 12;
            } else { // along the contour
                const i32 gx = cm.corner(min_of(bcx + 6, N), bcy) - cm.corner(max_of(bcx - 6, 0), bcy), gy = cm.corner(bcx, min_of(bcy + 6, N)) - cm.corner(bcx, max_of(bcy - 6, 0));
                i64 bd = -1;
                for (int k = 0; k < 16; ++k) {
                    const i64 d = abs_of(static_cast<i64>(-gy) * kDirC[k] + static_cast<i64>(gx) * kDirS[k]);
                    if (d > bd) {
                        bd = d;
                        lie = k;
                    }
                }
                if (gx == 0 && gy == 0) lie = static_cast<int>(key % 16);
            }
            // The old enclosures of the clay and the moor wander off their road's line; the chalk keeps to it.
            const u8 bz = zone_at(bcx, bcy);
            const int jitter = bz == kZoneVale || bz == kZoneMoor || bz == kZoneHeath ? 2 : 1;
            lie = (lie + static_cast<int>((key >> 8) % static_cast<u32>(2 * jitter + 1)) - jitter + 16) & 15;
            stack.push_back(Range{lo, idx.size(), static_cast<u8>(lie), key, 0});
            while (!stack.empty()) {
                const Range r = stack.back();
                stack.pop_back();
                const std::size_t n = r.hi - r.lo;
                const i64 uc = kDirC[r.lie], us = kDirS[r.lie];
                // Extents along the lie (a) and across it (b), in doubled tile centres x 1024.
                i64 a0 = 1LL << 60, a1 = -(1LL << 60), b0 = 1LL << 60, b1 = -(1LL << 60);
                i64 x0 = 1 << 30, x1 = -(1 << 30), y0 = 1 << 30, y1 = -(1 << 30);
                for (std::size_t k = r.lo; k < r.hi; ++k) {
                    const i64 x = idx[k] & nmask, y = idx[k] >> nshift;
                    const i64 a = (2 * x + 1) * uc + (2 * y + 1) * us, b = -(2 * x + 1) * us + (2 * y + 1) * uc;
                    a0 = min_of(a0, a);
                    a1 = max_of(a1, a);
                    b0 = min_of(b0, b);
                    b1 = max_of(b1, b);
                    x0 = min_of(x0, x);
                    x1 = max_of(x1, x);
                    y0 = min_of(y0, y);
                    y1 = max_of(y1, y);
                }
                const i32 mx = static_cast<i32>((x0 + x1) / 2), my = static_cast<i32>((y0 + y1) / 2);
                const u8 z = zone_at(mx, my);
                // The field size wanted here (tiles; 156 tiles are a hectare).
                i64 want;
                switch (z) {
                case kZoneDowns: want = 1500; break;
                case kZonePlain: want = 1200; break;
                case kZoneMoor: want = 900; break;
                case kZoneHeath: want = 1400; break;
                case kZoneScarp: want = 700; break;
                default: want = 620; break;
                }
                const i32 vd = near_place(mx, my);
                if (vd < 40) want = want * 45 / 100; // closes and paddocks by the villages
                else if (vd < 110) want = want * 75 / 100;
                want = want * (70 + static_cast<i64>(h3(static_cast<i64>(r.key), r.depth, 333) % 70)) / 100;
                const i32 ea = static_cast<i32>((a1 - a0) / 2048 + 1), eb = static_cast<i32>((b1 - b0) / 2048 + 1); // tiles
                const bool long_thin = max_of(ea, eb) > 5 * min_of(ea, eb) && max_of(ea, eb) > 40;
                if ((static_cast<i64>(n) <= want && !long_thin) || max_of(ea, eb) < 10 || n < 40 || r.depth % 1000 > 40) {
                    Leaf lf;
                    // Rows along the field's long side, to the nearest of the four row directions.
                    const int long_dir = ea >= eb ? r.lie : (r.lie + 8) & 15;
                    const int q4 = ((long_dir + 2) / 4) & 3; // 0 E-W, 1 NE, 2 N-S, 3 NW
                    lf.lie = static_cast<u8>(q4 == 0 ? 0 : q4 == 2 ? 1 : q4 == 1 ? 2 : 3);
                    const u32 id = static_cast<u32>(leaves.size());
                    for (std::size_t k = r.lo; k < r.hi; ++k) {
                        const i32 x = static_cast<i32>(idx[k] & nmask), y = static_cast<i32>(idx[k] >> nshift);
                        leaf_of[idx[k]] = id;
                        lf.x0 = min_of(lf.x0, x);
                        lf.y0 = min_of(lf.y0, y);
                        lf.x1 = max_of(lf.x1, x);
                        lf.y1 = max_of(lf.y1, y);
                        lf.sx += x;
                        lf.sy += y;
                        ++lf.area;
                    }
                    leaves.push_back(lf);
                    continue;
                }
                // The line: across the longer extent, its normal turned a little off the lie (more on the clay),
                // a third to two thirds of the way along; an old boundary often turns part way.
                const bool along_a = ea >= eb;
                const u32 kk = h3(static_cast<i64>(r.key), r.depth, 341);
                const int crook = (z == kZoneVale || z == kZoneMoor || z == kZoneHeath) ? ((kk >> 4) % 3 != 0 ? 1 : 0) : ((kk >> 4) % 4 == 0 ? 1 : 0);
                const int nd = ((along_a ? r.lie : r.lie + 8) + static_cast<int>((kk >> 8) % static_cast<u32>(2 * crook + 1)) - crook + 32) & 15;
                const i64 n1c = kDirC[nd], n1s = kDirS[nd];
                // The tiles' spread along the line's normal, and along the line (for where it turns).
                const u32 kink_pct = z == kZoneVale || z == kZoneHeath ? 32u : z == kZoneMoor || z == kZoneScarp ? 25u : z == kZoneDowns ? 10u : 6u;
                const bool kink = (kk >> 12) % 100 < kink_pct && n > 300;
                i64 p0 = 1LL << 60, p1 = -(1LL << 60), qmin = 1LL << 60, qmax = -(1LL << 60);
                for (std::size_t k = r.lo; k < r.hi; ++k) {
                    const i64 x2 = 2 * static_cast<i64>(idx[k] & nmask) + 1, y2 = 2 * static_cast<i64>(idx[k] >> nshift) + 1;
                    const i64 pp = x2 * n1c + y2 * n1s, qq = -x2 * n1s + y2 * n1c;
                    p0 = min_of(p0, pp);
                    p1 = max_of(p1, pp);
                    qmin = min_of(qmin, qq);
                    qmax = max_of(qmax, qq);
                }
                const i64 cut = p0 + (p1 - p0) * (34 + static_cast<i64>(h3(static_cast<i64>(r.key), r.depth, 335) % 33)) / 100;
                const i64 qk = kink ? qmin + (qmax - qmin) * (35 + static_cast<i64>((kk >> 20) % 30)) / 100 : 0;
                const int turn = 2 + static_cast<int>((kk >> 24) % 3); // 22.5 to 45 degrees
                const int nd2 = (nd + (((kk >> 27) & 1) != 0 ? turn : -turn) + 16) & 15;
                const i64 n2c = kDirC[nd2], n2s = kDirS[nd2];
                // The second line meets the first at the turn: cut2 = n2 . P_k, P_k = (cut n1 + qk t1) / 1024^2.
                const i64 cut2 = kink ? (cut * ((n2c * n1c + n2s * n1s) / 1024) + qk * ((-n2c * n1s + n2s * n1c) / 1024)) / 1024 : 0;
                const bool kink_high = ((kk >> 28) & 1) != 0;
                const auto side = [&](u32 t) {
                    const i64 x = t & nmask, y = t >> nshift;
                    if (kink) {
                        const i64 qq = -(2 * x + 1) * n1s + (2 * y + 1) * n1c;
                        if (kink_high ? qq >= qk : qq < qk) return (2 * x + 1) * n2c + (2 * y + 1) * n2s < cut2;
                    }
                    return (2 * x + 1) * n1c + (2 * y + 1) * n1s < cut;
                };
                std::size_t mid = r.lo;
                for (std::size_t k = r.lo; k < r.hi; ++k)
                    if (side(idx[k])) {
                        std::swap(idx[k], idx[mid]);
                        ++mid;
                    }
                if (mid - r.lo < 20 || r.hi - mid < 20) { // no useful split here: once more square to it, then a leaf
                    stack.push_back(Range{r.lo, r.hi, static_cast<u8>((r.lie + 4) & 15), r.key + 1, r.depth >= 1000 ? 99 : r.depth + 1000}); // (1000: tried square)
                    continue;
                }
                const u32 ka = h3(static_cast<i64>(r.key), r.depth, 337), kb = h3(static_cast<i64>(r.key), r.depth, 339);
                stack.push_back(Range{mid, r.hi, r.lie, kb, r.depth % 1000 + 1});
                stack.push_back(Range{r.lo, mid, r.lie, ka, r.depth % 1000 + 1});
            }
            idx.resize(lo); // (the block's tiles are no longer needed)
        }
        if ((sy & 127) == 0) {
            tick(260 + static_cast<u32>(sy * 300 / N));
            if (stop()) return;
        }
    }
    std::vector<u32>().swap(idx);
    std::vector<u8>().swap(open);
    std::vector<u8> diag_dir(NT, 0); // the far half: 1 N and E, 3 S and W (a north-west to south-east diagonal); 2 S and E, 4 N and W
    // Corners cut: where a field's boundary steps round a tile (two neighbouring edges of the tile border
    // the same other field, the other two its own), the boundary runs across the tile's diagonal instead,
    // so a boundary at any angle is a chain of straight and diagonal pieces, not a staircase.
    for (i32 y = 0; y < N; ++y)
        for (i32 x = 0; x < N; ++x) {
            const std::size_t t = ti(x, y);
            const u32 me = leaf_of[t];
            if (me == 0xFFFFFFFFu) continue;
            const auto leaf_at = [&](i32 i, i32 j) { return in_map(i, j) ? leaf_of[ti(i, j)] : 0xFFFFFFFFu; };
            const u32 ln = leaf_at(x, y + 1), le = leaf_at(x + 1, y), ls = leaf_at(x, y - 1), lw = leaf_at(x - 1, y);
            const auto other = [&](u32 l) { return l != me && l != 0xFFFFFFFFu; };
            u8 farside = 0;
            u32 o = 0xFFFFFFFFu;
            if (other(ln) && ln == le && !other(ls) && !other(lw) && ls == me && lw == me) { farside = 1; o = ln; }
            else if (other(ls) && ls == lw && !other(ln) && !other(le) && ln == me && le == me) { farside = 3; o = ls; }
            else if (other(ls) && ls == le && !other(ln) && !other(lw) && ln == me && lw == me) { farside = 2; o = ls; }
            else if (other(ln) && ln == lw && !other(ls) && !other(le) && ls == me && le == me) { farside = 4; o = ln; }
            if (farside == 0) continue;
            diag_dir[t] = farside;
            diag.emplace_back(static_cast<u32>(t), o);
        }
    tick(580);

    // ---- Farms: every field belongs to the nearest farmstead (a grid of buckets) ----
    {
        const i32 B = static_cast<i32>(128);
        const i32 GB = (N + B - 1) / B;
        std::vector<std::vector<u32>> bucket(static_cast<std::size_t>(GB) * static_cast<std::size_t>(GB));
        for (std::size_t f = 0; f < farms.size(); ++f) bucket[static_cast<std::size_t>(farms[f].y / B * GB + farms[f].x / B)].push_back(static_cast<u32>(f));
        for (Leaf& lf : leaves) {
            const i32 cx = lf.cx(), cy = lf.cy();
            i64 best = -1;
            for (i32 j = cy / B - 2; j <= cy / B + 2; ++j)
                for (i32 i = cx / B - 2; i <= cx / B + 2; ++i) {
                    if (i < 0 || j < 0 || i >= GB || j >= GB) continue;
                    for (const u32 f : bucket[static_cast<std::size_t>(j * GB + i)]) {
                        const i64 d = static_cast<i64>(farms[f].x - cx) * (farms[f].x - cx) + static_cast<i64>(farms[f].y - cy) * (farms[f].y - cy);
                        if (best < 0 || d < best) {
                            best = d;
                            lf.farm = f;
                        }
                    }
                }
        }
    }

    // ---- What each field is ----
    const bool rape = year >= 1970, maize = year >= 1975, plantations = year >= 1930;
    i64 wood_tiles = 0, field_tiles = 0, heath_tiles = 0;
    for (std::size_t li = 0; li < leaves.size(); ++li) {
        Leaf& lf = leaves[li];
        const i32 cx = lf.cx(), cy = lf.cy();
        const u8 z = zone_at(cx, cy);
        const u32 r = h3(cx, cy, 351);
        const u32 pct = r % 100;
        const i32 hgt = cm.corner(cx, cy);
        const i32 steep = flatness(cx, cy, 4);
        const bool wet = wet_near(cx, cy, 4) && hgt <= 12;
        const i32 vd = near_place(cx, cy);
        const u8 fk = lf.farm != 0xFFFFFFFFu ? farms[lf.farm].kind : static_cast<u8>(kFarmMixed);
        // Old woodland lies in regions (a slow field), on steep ground and on the scarp.
        const i64 forest_field = fbm(cx, cy, sc(900), 3, 353);
        const i64 wood_want = (z == kZoneScarp ? 560 : 0) + (steep >= 8 ? 380 : steep >= 6 ? 140 : 0) + (forest_field > 300 ? 300 : forest_field > 240 ? 120 : 0) +
                              (z == kZoneVale ? 45 : z == kZoneMoor ? 25 : z == kZoneHeath ? 90 : 15);
        // One farmer, one seed merchant: a farm's fields share a tone family (its base, a step or two either
        // way); the next farm has another.
        {
            const i32 base = lf.farm != 0xFFFFFFFFu ? static_cast<i32>(h3(farms[lf.farm].x, farms[lf.farm].y, 355) % 16) : static_cast<i32>((r >> 12) & 15);
            lf.tone = static_cast<u8>(clamp_of<i32>(base + static_cast<i32>((r >> 12) % 5) - 2, 0, 15));
        }
        if (static_cast<i64>((r >> 8) % 1000) < wood_want && !(wet && pct < 60)) {
            lf.use = static_cast<u8>(Ground::ForestFloor);
            const u32 t2 = (r >> 16) % 10;
            if (z == kZoneScarp || z == kZoneDowns) lf.forest = tree(t2 < 7 ? beech : (t2 < 9 ? oak : lime), oak);
            else if (z == kZoneMoor) lf.forest = tree(hgt > 44 ? (t2 < 6 ? birch : oak) : (t2 < 7 ? oak : birch), oak);
            else if (z == kZoneHeath) lf.forest = tree(t2 < 5 ? pine : birch, birch);
            else lf.forest = tree(t2 < 6 ? oak : (t2 < 8 ? beech : (t2 < 9 ? lime : birch)), oak);
            lf.density = static_cast<u8>(150 + (r >> 20) % 100);
        } else if (plantations && (z == kZoneMoor || z == kZoneHeath) && lf.area > 500 && static_cast<i32>((r >> 20) % 100) < (year >= 1960 ? 30 : 14)) {
            lf.use = static_cast<u8>(Ground::ForestFloor); // a plantation: conifers in a block
            lf.forest = tree((r >> 9) % 3 == 0 ? pine : spruce, spruce);
            lf.density = 245;
        } else if (z == kZoneHeath) {
            lf.use = static_cast<u8>(pct < (year >= 1960 ? 45u : 65u) ? Ground::Heath : (pct < 80 ? Ground::Scrub : Ground::Pasture));
        } else if (z == kZoneMoor && hgt >= 36) {
            lf.use = static_cast<u8>(pct < 55 ? Ground::Heath : (pct < 65 ? Ground::Scrub : Ground::Pasture));
        } else if (wet) {
            lf.use = static_cast<u8>(pct < 40 ? Ground::Meadow : (pct < 60 ? Ground::Marsh : Ground::Pasture)); // water meadows
        } else if (z == kZoneScarp || steep >= 6) {
            lf.use = static_cast<u8>(pct < 55 ? Ground::Pasture : (pct < 80 ? Ground::Meadow : Ground::Scrub)); // the downland turf
        } else if (z == kZonePlain && hgt <= 5 && pct < 25) {
            lf.use = static_cast<u8>(Ground::Marsh); // the grazing marsh's wettest
        } else if (z == kZoneVale && vd < 90 && vd > 0 && pct < (year < 1950 ? 22u : 10u)) {
            lf.use = static_cast<u8>(Ground::Orchard);
        } else if (vd < 24 && vd > -2 && pct < 10) {
            lf.use = static_cast<u8>(Ground::Allotment);
        } else {
            const u32 c = (r >> 7) % 100;
            Ground g = Ground::Pasture;
            // The mix as the land looks in late spring (the game's season): mostly green, bare earth only where
            // something is sown late; rape (5-10 % of arable from 1970) the one acid-yellow accent.
            const bool late = year >= 1960;
            switch (fk) {
            case kFarmDairy:
                g = c < 64 ? Ground::Pasture : c < 82 ? Ground::Meadow : c < 90 ? Ground::FieldCereal : c < 96 ? (maize ? Ground::FieldMaize : Ground::FieldCereal) : Ground::FieldRoots;
                break;
            case kFarmArable:
                g = c < 62 ? Ground::FieldCereal : c < 70 ? (rape ? Ground::FieldRapeseed : Ground::FieldCereal) : c < 74 ? Ground::FieldRoots : c < 78 ? Ground::FieldPotato
                  : c < 84 ? Ground::FieldPloughed : c < 86 ? Ground::FieldFlax : c < 90 ? (maize ? Ground::FieldMaize : Ground::FieldCereal) : Ground::Meadow; // (a grass ley)
                break;
            case kFarmHill: g = c < 75 ? Ground::Pasture : c < 92 ? Ground::Meadow : Ground::Scrub; break;
            case kFarmGarden:
                g = c < 25 ? Ground::FieldPotato : c < 37 ? (year >= 1900 ? Ground::FieldBulbs : Ground::FieldRoots) : c < 49 ? Ground::FieldRoots : c < 74 ? Ground::FieldCereal
                  : c < 82 ? Ground::FieldPloughed : Ground::Pasture;
                break;
            default: // mixed: half grass before 1960, more corn after
                if (!late)
                    g = c < 34 ? Ground::Pasture : c < 48 ? Ground::Meadow : c < 84 ? Ground::FieldCereal : c < 89 ? Ground::FieldRoots : c < 92 ? Ground::FieldPotato
                      : c < 96 ? Ground::FieldPloughed : c < 98 ? Ground::FieldFlax : Ground::FieldCereal;
                else
                    g = c < 26 ? Ground::Pasture : c < 36 ? Ground::Meadow : c < 76 ? Ground::FieldCereal : c < 83 ? (rape ? Ground::FieldRapeseed : Ground::FieldCereal)
                      : c < 87 ? Ground::FieldRoots : c < 90 ? Ground::FieldPotato : c < 94 ? Ground::FieldPloughed : c < 98 ? (maize ? Ground::FieldMaize : Ground::FieldCereal)
                      : Ground::FieldFlax;
                break;
            }
            lf.use = static_cast<u8>(g);
        }
    }
    tick(640);

    // ---- The era: after 1950 a farm's arable fields are thrown together (their hedges grubbed out) ----
    std::vector<u32> parent(leaves.size());
    for (std::size_t k = 0; k < leaves.size(); ++k) parent[k] = static_cast<u32>(k);
    {
        const i32 merge_pm = year < 1950 ? 0 : year < 1975 ? 300 + (year - 1950) * 10 : 600; // per mille of boundaries between two arable fields of one farm
        if (merge_pm > 0) {
            std::vector<std::pair<u32, u32>> pairs;
            for (i32 y = 0; y < N; ++y)
                for (i32 x = 0; x < N; ++x) {
                    const u32 a = leaf_of[ti(x, y)];
                    if (a == 0xFFFFFFFFu) continue;
                    if (x + 1 < N) {
                        const u32 b = leaf_of[ti(x + 1, y)];
                        if (b != 0xFFFFFFFFu && b != a) pairs.emplace_back(min_of(a, b), max_of(a, b));
                    }
                    if (y + 1 < N) {
                        const u32 b = leaf_of[ti(x, y + 1)];
                        if (b != 0xFFFFFFFFu && b != a) pairs.emplace_back(min_of(a, b), max_of(a, b));
                    }
                }
            std::sort(pairs.begin(), pairs.end());
            pairs.erase(std::unique(pairs.begin(), pairs.end()), pairs.end());
            for (const auto& pr : pairs) {
                const Leaf& a = leaves[pr.first];
                const Leaf& b = leaves[pr.second];
                if (a.farm != b.farm || a.farm == 0xFFFFFFFFu || !ground_is_field(a.use) || !ground_is_field(b.use)) continue;
                const u8 fk = farms[a.farm].kind;
                if (fk != kFarmArable && fk != kFarmMixed && fk != kFarmGarden) continue;
                if (static_cast<i32>(h3(pr.first, pr.second, 357) % 1000) >= merge_pm) continue;
                const u32 ra = rg_find(parent, pr.first), rb = rg_find(parent, pr.second);
                if (ra == rb) continue;
                if (leaves[ra].area + leaves[rb].area > 6000u) continue; // no prairie: at most about 40 ha
                parent[rb] = ra;
                leaves[ra].area += leaves[rb].area;
            }
        }
    }
    for (std::size_t k = 0; k < leaves.size(); ++k) leaves[k].root = rg_find(parent, static_cast<u32>(k));

    // ---- Write the fields, the woods, the covers ----
    // The old woods: where the slow forest field is high the wood takes the land whatever the fields
    // did, with an outline of its own (the field on a coarse grid, ragged by a quick noise).
    const i32 FG = N / 4 + 1;
    std::vector<i16> ff(static_cast<std::size_t>(FG) * static_cast<std::size_t>(FG));
    for (i32 j = 0; j < FG; ++j)
        for (i32 i = 0; i < FG; ++i) ff[static_cast<std::size_t>(j * FG + i)] = static_cast<i16>(fbm(i * 4, j * 4, sc(900), 3, 353));
    const auto old_wood = [&](i32 x, i32 y) {
        const i32 i = min_of(x / 4, FG - 2), j = min_of(y / 4, FG - 2), fx = x - i * 4, fy = y - j * 4;
        const auto f = [&](i32 a, i32 b) { return static_cast<i64>(ff[static_cast<std::size_t>(b * FG + a)]); };
        const i64 v = ((f(i, j) * (4 - fx) + f(i + 1, j) * fx) * (4 - fy) + (f(i, j + 1) * (4 - fx) + f(i + 1, j + 1) * fx) * fy) / 16;
        if (v + 190 <= 345) return false; // (the quick noise is at most 73 + 114: decided without it)
        if (v - 190 > 345) return true;
        return v + vnoise(x, y, 7, 369) / 14 + vnoise(x, y, 23, 370) / 9 > 345;
    };
    for (i32 y = 0; y < N; ++y)
        for (i32 x = 0; x < N; ++x) {
            const u32 l = leaf_of[ti(x, y)];
            if (l == 0xFFFFFFFFu) continue;
            const Leaf& lf = leaves[leaves[l].root];
            Tile& t = m.tile(x, y);
            t.ground = lf.use;
            const bool open_cover = lf.use == static_cast<u8>(Ground::Marsh) || lf.use == static_cast<u8>(Ground::Allotment);
            if (lf.use != static_cast<u8>(Ground::ForestFloor) && !open_cover && old_wood(x, y)) {
                const u8 z = zone_at(x, y);
                const u32 r = h3(x / 24, y / 24, 372) % 10;
                t.ground = static_cast<u8>(Ground::ForestFloor);
                t.forest_type = z == kZoneHeath ? tree(r < 5 ? pine : birch, birch) : z == kZoneMoor ? tree(r < 6 ? oak : birch, oak) : z == kZoneDowns || z == kZoneScarp ? tree(r < 7 ? beech : oak, oak) : tree(r < 6 ? oak : (r < 8 ? beech : lime), oak);
                t.forest_density = static_cast<u8>(clamp_of<i64>(200 + vnoise(x, y, 11, 361) / 16, 120, 255));
                mark[ti(x, y)] |= kMarkWood;
                ++wood_tiles;
            } else if (lf.use == static_cast<u8>(Ground::ForestFloor)) {
                // Thinner at the wood's edge, varied inside.
                const i32 d = static_cast<i32>(vnoise(x, y, 11, 361));
                t.forest_type = leaves[l].forest;
                t.forest_density = static_cast<u8>(clamp_of<i32>(leaves[l].density + d / 12, 110, 255));
                mark[ti(x, y)] |= kMarkWood;
                ++wood_tiles;
            } else if (ground_is_field(lf.use)) {
                const u8 stage = lf.farm != 0xFFFFFFFFu ? farms[lf.farm].stage : 0;
                t.ground_var = static_cast<u8>(lf.lie | (stage << 2) | (lf.tone << 4));
                mark[ti(x, y)] |= kMarkField;
                ++field_tiles;
            } else {
                t.ground_var = static_cast<u8>(lf.tone << 4);
                if (lf.use == static_cast<u8>(Ground::Heath)) ++heath_tiles;
                if (lf.use == static_cast<u8>(Ground::Orchard)) { // fruit trees in rows: the apple
                    const int apple = ct.find_object("tree_apple_a");
                    if (apple >= 0) {
                        t.forest_type = static_cast<u8>(apple + 1);
                        t.forest_density = 120;
                    }
                }
            }
        }
    // Ragged wood edges: scrub and thin trees where a wood meets the open, now in, now out (decided on the
    // ground as it was, then applied).
    {
        const u8 FF = static_cast<u8>(Ground::ForestFloor);
        struct Edit {
            u32 t;
            u8 ground, type, density;
        };
        std::vector<Edit> edits;
        for (i32 y = 1; y < N - 1; ++y)
            for (i32 x = 1; x < N - 1; ++x) {
                const u32 l = leaf_of[ti(x, y)];
                if (l == 0xFFFFFFFFu) continue;
                const bool wood = cm.tile(x, y).ground == FF;
                int from = -1;
                for (int e = 0; e < 4 && from < 0; ++e) {
                    const i32 nx = x + kEdgeDx[e], ny = y + kEdgeDy[e];
                    if (leaf_of[ti(nx, ny)] == 0xFFFFFFFFu) continue;
                    if ((cm.tile(nx, ny).ground == FF) != wood) from = e;
                }
                if (from < 0) continue;
                const i64 v = vnoise(x, y, 4, 367) + vnoise(x, y, 13, 368) / 2;
                const Tile& t = cm.tile(x, y);
                if (wood && v > 250) edits.push_back(Edit{static_cast<u32>(ti(x, y)), static_cast<u8>(Ground::Scrub), t.forest_type, static_cast<u8>(v > 600 ? 0 : 95)});
                else if (!wood && v > 420 && t.ground != static_cast<u8>(Ground::Heath))
                    edits.push_back(Edit{static_cast<u32>(ti(x, y)), static_cast<u8>(Ground::Scrub), cm.tile(x + kEdgeDx[from], y + kEdgeDy[from]).forest_type, 100});
            }
        for (const Edit& e : edits) {
            Tile& t = m.tile_at(e.t);
            t.ground = e.ground;
            t.forest_type = e.type;
            t.forest_density = e.density;
        }
    }
    tick(720);

    // ---- Boundaries: hedges, hedgerows, walls ----
    // The kind for a boundary between two fields in a zone (or a field and a road).
    const auto boundary_kind = [&](u8 z, u32 key, bool roadside) -> u8 {
        const u32 p = key % 100;
        u8 k = kHedgeNone;
        switch (z) {
        case kZoneMoor: k = p < 85 ? kHedgeWall : kHedgeNone; break;
        case kZoneDowns: k = p < (year < 1950 ? 55u : 40u) ? kHedgeTrimmed : (p < 62 ? kHedgeRow : kHedgeNone); break;
        case kZoneScarp: k = p < 50 ? kHedgeRow : (p < 75 ? kHedgeTrimmed : kHedgeNone); break;
        case kZonePlain: k = p < 30 ? kHedgeTrimmed : (p < 38 ? kHedgeRow : kHedgeNone); break; // the marsh's fields are ditched
        case kZoneHeath: k = p < 25 ? kHedgeRow : kHedgeNone; break;
        default: k = p < 58 ? kHedgeRow : (p < 92 ? kHedgeTrimmed : kHedgeNone); break; // the clay vale: hedgerows with oaks in them
        }
        if (roadside && k == kHedgeNone && z != kZonePlain && z != kZoneHeath) k = z == kZoneMoor ? kHedgeWall : kHedgeTrimmed;
        if (k != kHedgeNone && static_cast<i32>((key >> 8) % 100) >= hedge_share) k = kHedgeNone;
        return k;
    };
    const auto open_boundary = [&](u8 g) { return g == static_cast<u8>(Ground::Heath) || g == static_cast<u8>(Ground::Marsh) || g == static_cast<u8>(Ground::SaltMarsh); };
    i64 hedge_pieces = 0;
    const auto field_root = [&](i32 x, i32 y) -> u32 {
        if (!in_map(x, y)) return 0xFFFFFFFFu;
        const u32 l = leaf_of[ti(x, y)];
        return l == 0xFFFFFFFFu ? l : leaves[l].root;
    };
    // Is the boundary between (x, y) and its neighbour across edge e drawn by a diagonal instead?
    const auto by_diagonal = [&](i32 x, i32 y, int e) {
        // A bisected tile's far half: 1 N and E, 3 S and W, 2 S and E, 4 N and W.
        const auto far_half = [&](i32 tx, i32 ty, int edge) {
            if (!in_map(tx, ty)) return false;
            const u8 d = diag_dir[ti(tx, ty)];
            return (d == 1 && (edge == kEdgeN || edge == kEdgeE)) || (d == 3 && (edge == kEdgeS || edge == kEdgeW)) || (d == 2 && (edge == kEdgeS || edge == kEdgeE)) ||
                   (d == 4 && (edge == kEdgeN || edge == kEdgeW));
        };
        static const i32 ddx[4] = {0, 1, 0, -1}, ddy[4] = {-1, 0, 1, 0};
        return far_half(x, y, e) || far_half(x + ddx[e], y + ddy[e], (e + 2) & 3);
    };
    for (i32 y = 0; y < N; ++y)
        for (i32 x = 0; x < N; ++x) {
            const u32 here = field_root(x, y);
            if (here == 0xFFFFFFFFu) continue;
            const Leaf& lh = leaves[here];
            for (int side = 0; side < 2; ++side) { // the tile's south (0) and west (1) edges
                const i32 ox = side == 0 ? x : x - 1, oy = side == 0 ? y - 1 : y;
                if (!in_map(ox, oy)) continue;
                const u32 other = field_root(ox, oy);
                if (other == here) continue;
                const int edge = side == 0 ? kEdgeS : kEdgeW;
                u8 kind = kHedgeNone;
                if (cm.tile(x, y).ground == static_cast<u8>(Ground::ForestFloor) && cm.tile(ox, oy).ground == static_cast<u8>(Ground::ForestFloor)) continue;
                if (other != 0xFFFFFFFFu) {
                    if (by_diagonal(x, y, edge)) continue;
                    const Leaf& lo = leaves[other];
                    if (open_boundary(lh.use) && open_boundary(lo.use)) continue;
                    if (lh.use == static_cast<u8>(Ground::ForestFloor) && lo.use == static_cast<u8>(Ground::ForestFloor)) continue;
                    kind = boundary_kind(zone_at(x, y), h3(min_of(here, other), max_of(here, other), 363), false);
                } else {
                    const u8 omk = mark[ti(ox, oy)];
                    if ((omk & kMarkRoad) == 0 || open_boundary(lh.use) || lh.use == static_cast<u8>(Ground::ForestFloor)) continue;
                    kind = boundary_kind(zone_at(x, y), h3(x / 6, y / 6, 365), true);
                }
                if (kind == kHedgeNone) continue;
                Tile& t = m.tile(x, y);
                t.hedge = side == 0 ? with_hedge_south(t.hedge, kind) : with_hedge_west(t.hedge, kind);
                ++hedge_pieces;
            }
            // The tile's own neighbours to the north and east that are not fields (a road) are theirs to hold.
            for (int side = 0; side < 2; ++side) {
                const i32 ox = side == 0 ? x : x + 1, oy = side == 0 ? y + 1 : y;
                if (!in_map(ox, oy) || leaf_of[ti(ox, oy)] != 0xFFFFFFFFu || (mark[ti(ox, oy)] & kMarkRoad) == 0) continue;
                if (open_boundary(lh.use) || lh.use == static_cast<u8>(Ground::ForestFloor)) continue;
                const u8 kind = boundary_kind(zone_at(x, y), h3(x / 6, y / 6, 365), true);
                if (kind == kHedgeNone) continue;
                Tile& t = m.tile(ox, oy);
                t.hedge = side == 0 ? with_hedge_south(t.hedge, kind) : with_hedge_west(t.hedge, kind);
                ++hedge_pieces;
            }
        }
    for (const auto& d : diag) {
        const u32 a = field_root(static_cast<i32>(d.first & nmask), static_cast<i32>(d.first >> nshift));
        const u32 b = d.second < leaves.size() ? leaves[d.second].root : 0xFFFFFFFFu;
        if (a == 0xFFFFFFFFu || b == 0xFFFFFFFFu || a == b) continue;
        if (open_boundary(leaves[a].use) && open_boundary(leaves[b].use)) continue;
        if (leaves[a].use == static_cast<u8>(Ground::ForestFloor) && leaves[b].use == static_cast<u8>(Ground::ForestFloor)) continue;
        const i32 x = static_cast<i32>(d.first & nmask), y = static_cast<i32>(d.first >> nshift);
        if (cm.tile(x, y).ground == static_cast<u8>(Ground::ForestFloor)) continue;
        const u8 kind = boundary_kind(zone_at(x, y), h3(min_of(a, b), max_of(a, b), 363), false);
        if (kind == kHedgeNone) continue;
        Tile& t = m.tile(x, y);
        t.hedge = with_hedge_diagonal(t.hedge, kind, diag_dir[d.first] == 1 || diag_dir[d.first] == 3);
        ++hedge_pieces;
    }
    tick(860);

    // ---- Hedgerow standards: an oak (an ash, a field maple) every few tiles along a hedgerow, standing in the
    // tile beside it (tile forest, sparse): from height they break the fields as real hedgerow trees do. A trimmed
    // hedge (the downs, the plain) keeps one now and then; a pasture an old oak or two in the open ----
    i64 standards = 0;
    for (i32 y = 1; y < N - 1; ++y)
        for (i32 x = 1; x < N - 1; ++x) {
            Tile& t = m.tile(x, y);
            if (t.forest_density != 0 || t.ground == static_cast<u8>(Ground::ForestFloor) || t.ground == static_cast<u8>(Ground::Water)) continue;
            int edge = -1;
            bool trimmed = false;
            if (hedge_south(t) == kHedgeRow) edge = kEdgeS;
            else if (hedge_west(t) == kHedgeRow) edge = kEdgeW;
            else if (hedge_diagonal(t) == kHedgeRow) edge = 4;
            else if (hedge_south(t) == kHedgeTrimmed) { edge = kEdgeS; trimmed = true; }
            else if (hedge_west(t) == kHedgeTrimmed) { edge = kEdgeW; trimmed = true; }
            const u32 r = h3(x, y, 381);
            if (edge < 0 || !hedge_tree_at(x, y, edge) || (trimmed && (r >> 12) % 4 != 0)) {
                // Lone trees in the grass: an old oak left standing in a pasture or meadow, now and then.
                if (edge < 0 && (t.ground == static_cast<u8>(Ground::Pasture) || t.ground == static_cast<u8>(Ground::Meadow)) && (r >> 8) % 700 == 0) {
                    t.forest_type = tree(oak, oak);
                    t.forest_density = static_cast<u8>(40 + r % 20);
                    ++standards;
                }
                continue;
            }
            t.forest_type = tree(r % 10 < 7 ? oak : (r % 10 < 9 ? lime : beech), oak);
            t.forest_density = static_cast<u8>(55 + r % 30);
            ++standards;
        }
    note("hedgerow standards " + std::to_string(standards));

    // ---- The rivers' banks: willows and alders in lines, reeds, wet grass ----
    i64 bank_trees = 0;
    for (i32 y = 1; y < N - 1; ++y)
        for (i32 x = 1; x < N - 1; ++x) {
            const std::size_t t = ti(x, y);
            if ((mark[t] & (kMarkWater | kMarkRoad | kMarkTown | kMarkFarm | kMarkKeep)) != 0) continue;
            if (cm.tile(x, y).station != 0 || (cm.tile(x, y).flags & kTileBlocked) != 0) continue;
            bool bank = false;
            for (int e = 0; e < 4 && !bank; ++e) {
                const i32 nx = x + kEdgeDx[e], ny = y + kEdgeDy[e];
                bank = (mark[ti(nx, ny)] & (kMarkWater | kMarkSea)) == kMarkWater;
            }
            if (!bank) continue;
            Tile& tl = m.tile(x, y);
            const u32 r = h3(x / 2, y / 2, 371);
            if (r % 100 < 45 && tl.ground != static_cast<u8>(Ground::ForestFloor)) {
                tl.forest_type = tree(r % 3 == 0 ? poplar : willow, oak);
                tl.forest_density = static_cast<u8>(130 + (r >> 8) % 80);
                ++bank_trees;
            } else if (r % 100 < 70 && ground_is_field(tl.ground)) {
                tl.ground = static_cast<u8>(Ground::Meadow);
            }
        }
    {
        char b[400];
        std::snprintf(b, sizeof b, "fields: %zu blocks %lld, parcels %zu, woods %lld tiles (%lld %%), fields %lld tiles (%lld %%), heath %lld, hedge pieces %lld, bank trees %lld",
                      farms.size(), static_cast<long long>(blocks), leaves.size(), static_cast<long long>(wood_tiles), static_cast<long long>(wood_tiles * 100 / static_cast<i64>(NT)),
                      static_cast<long long>(field_tiles), static_cast<long long>(field_tiles * 100 / static_cast<i64>(NT)), static_cast<long long>(heath_tiles),
                      static_cast<long long>(hedge_pieces), static_cast<long long>(bank_trees));
        note(b);
    }
    ++w->land_revision;
    tick(1000);
}

} // namespace wb::region_impl
