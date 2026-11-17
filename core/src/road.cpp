// Roads the player builds, road stops and depots, and road vehicles (docs/core/api.md 20,
// docs/mechanics/14-road-vehicles.md section 7). Keep left.
#include <algorithm>
#include <queue>
#include <functional>
#include <map>
#include <vector>

#include "sim_internal.h"
#include "wb/road.h"

namespace wb {

std::size_t road_route_ext(const Command& c);

void road_items_of(const Command& c, std::vector<RoadItem>& out) {
    out.clear();
    const std::size_t curves = c.type == CmdType::BuildRoad ? static_cast<std::size_t>(max_of(c.a[2], 0)) * 5 + static_cast<std::size_t>(max_of(c.a[3], 0)) * 8 + road_route_ext(c) : 0;
    const std::size_t end = c.ext.size() >= curves ? c.ext.size() - curves : 0;
    for (std::size_t i = 0; i + 2 < end; i += 3) {
        RoadItem it;
        it.x = c.ext[i];
        it.y = c.ext[i + 1];
        it.arms = static_cast<u8>(c.ext[i + 2] & 0xF);
        it.deck = (c.ext[i + 2] & 0x10) != 0;
        out.push_back(it);
    }
}

namespace cmd {
Command build_road(const std::vector<RoadItem>& items, i32 cls, i32 surface) {
    Command c = make(CmdType::BuildRoad, cls, surface);
    for (const RoadItem& it : items) {
        c.ext.push_back(it.x);
        c.ext.push_back(it.y);
        c.ext.push_back(it.arms | (it.deck ? 0x10 : 0));
    }
    return c;
}
Command build_road(const std::vector<RoadItem>& items, i32 cls, i32 surface, const std::vector<TrackCurve>& curves) {
    Command c = build_road(items, cls, surface);
    c.a[2] = static_cast<i32>(curves.size());
    for (const TrackCurve& cv : curves) {
        c.ext.push_back(cv.hx);
        c.ext.push_back(cv.hy);
        c.ext.push_back(cv.heading);
        c.ext.push_back(cv.turn);
        c.ext.push_back(cv.radius_mm);
    }
    return c;
}
Command build_road(const std::vector<RoadItem>& items, i32 cls, i32 surface, const std::vector<TrackCurve>& curves, const std::vector<RoadBridge>& bridges) {
    Command c = build_road(items, cls, surface, curves);
    c.a[3] = static_cast<i32>(bridges.size());
    for (const RoadBridge& b : bridges) {
        c.ext.push_back(b.hx);
        c.ext.push_back(b.hy);
        c.ext.push_back(b.heading);
        c.ext.push_back(b.pieces);
        c.ext.push_back(b.a_mm);
        c.ext.push_back(b.b_mm);
        c.ext.push_back(b.top_mm);
        c.ext.push_back(b.kind == 0xFF ? -1 : b.kind);
    }
    return c;
}
Command remove_road(const std::vector<RoadItem>& items) {
    Command c = build_road(items, 0, 0);
    c.type = CmdType::RemoveRoad;
    return c;
}
} // namespace cmd

// The route a BuildRoad carries last in its ext (a4 its pieces: hx, hy, then a heading a piece), for the plan's profile.
std::size_t road_route_ext(const Command& c) { return c.type == CmdType::BuildRoad && c.a[4] > 0 ? static_cast<std::size_t>(c.a[4]) + 2 : 0; }
bool road_route_of(const Command& c, tool::RoadRoute& out) {
    out = tool::RoadRoute();
    const std::size_t n = road_route_ext(c);
    if (n == 0 || c.ext.size() < n) return false;
    const std::size_t at = c.ext.size() - n;
    out.hx = c.ext[at];
    out.hy = c.ext[at + 1];
    for (std::size_t i = at + 2; i < c.ext.size(); ++i) out.heads.push_back(static_cast<u8>(c.ext[i] & 7));
    return true;
}
void road_bridges_of(const Command& c, std::vector<RoadBridge>& out) {
    out.clear();
    if (c.type != CmdType::BuildRoad || c.a[3] <= 0) return;
    const std::size_t n = static_cast<std::size_t>(c.a[3]);
    const std::size_t tail = road_route_ext(c);
    if (c.ext.size() < n * 8 + tail) return;
    for (std::size_t i = c.ext.size() - tail - n * 8; i + 7 < c.ext.size() - tail; i += 8) {
        RoadBridge b;
        b.hx = c.ext[i];
        b.hy = c.ext[i + 1];
        b.heading = static_cast<u8>(c.ext[i + 2] & 7);
        b.pieces = static_cast<u16>(clamp_of(c.ext[i + 3], 0, 0xFFFF));
        b.a_mm = c.ext[i + 4];
        b.b_mm = c.ext[i + 5];
        b.top_mm = c.ext[i + 6];
        b.kind = static_cast<u8>(c.ext[i + 7] < 0 ? 0xFF : c.ext[i + 7]);
        out.push_back(b);
    }
}

void road_curves_of(const Command& c, std::vector<TrackCurve>& out) {
    out.clear();
    if (c.type != CmdType::BuildRoad || c.a[2] <= 0) return;
    const std::size_t n = static_cast<std::size_t>(c.a[2]);
    const std::size_t after = static_cast<std::size_t>(max_of(c.a[3], 0)) * 8 + road_route_ext(c);
    if (c.ext.size() < n * 5 + after) return;
    for (std::size_t i = c.ext.size() - after - n * 5; i + 4 < c.ext.size() - after; i += 5) {
        TrackCurve cv;
        cv.layer = static_cast<u8>(kRoadCurveLayer);
        cv.hx = c.ext[i];
        cv.hy = c.ext[i + 1];
        cv.heading = static_cast<u8>(c.ext[i + 2] & 7);
        cv.turn = static_cast<i8>(c.ext[i + 3] > 0 ? 1 : -1);
        cv.radius_mm = c.ext[i + 4];
        out.push_back(cv);
    }
}

// May a road be laid across the track on this tile (a level crossing, docs/core/api.md 17.4 and 20)?
// One straight piece of plain or wired track at right angles to a straight road, on a level formation
// no more than a metre from the ground; not on points, diagonals, high-speed track, guideways,
// platforms, depots or bridges.
bool road_crossing_ok(const Map& m, i32 x, i32 y, u16 road) {
    const Tile& t = m.tile(x, y);
    if (t.track == 0) return true;
    if (!road_track_compatible(road, t.track)) return false;
    if (t.station != 0 || t.depot != 0 || t.bridge != kAxisNone || t.guide != 0) return false;
    if (rail_of(t, kLayerSurface) >= kRailHighSpeed) return false;
    if (t.formation != kFormNone && form_kind(t.formation) != kFormFlat) return false;
    const i32 level = t.formation != kFormNone ? t.formation_level : m.tile_low(x, y);
    return level >= m.tile_low(x, y) - 1 && level <= m.tile_high(x, y) + 1;
}

namespace tool {
namespace {
// The tiles from a to b along the axes, with one corner.
void road_route(i32 ax, i32 ay, i32 bx, i32 by, bool bend_late, std::vector<RoadItem>& out) {
    out.clear();
    i32 x = ax;
    i32 y = ay;
    RoadItem first;
    first.x = x;
    first.y = y;
    out.push_back(first);
    const auto walk = [&](bool along_x) {
        const i32 to = along_x ? bx : by;
        i32& v = along_x ? x : y;
        while (v != to) {
            const i32 step = to > v ? 1 : -1;
            const u8 e_out = static_cast<u8>(along_x ? (step > 0 ? kEdgeE : kEdgeW) : (step > 0 ? kEdgeN : kEdgeS));
            out.back().arms = static_cast<u8>(out.back().arms | (1u << e_out));
            v += step;
            RoadItem it;
            it.x = x;
            it.y = y;
            it.arms = static_cast<u8>(1u << opposite_edge(static_cast<Edge>(e_out)));
            out.push_back(it);
        }
    };
    walk(!bend_late);
    walk(bend_late);
}
} // namespace

// Tiles a road cannot lie on but a bridge can cross: water, or a dip.
bool wants_deck(const Map& m, i32 x, i32 y) {
    const Tile& t = m.tile(x, y);
    return t.road == 0 && t.track == 0 && t.station == 0 && t.depot == 0 && (t.flags & kTileBlocked) == 0 && t.ground == static_cast<u8>(Ground::Water);
}

// The level a straight road meets edge e of tile (x, y) at, when both corners of that edge agree; else -1000.
i32 bank_level(const Map& m, i32 x, i32 y, int e) {
    i32 level = 0;
    return m.edge_level(x, y, static_cast<Edge>(e), level) ? level : -1000;
}

// May a road run through tile t, coming in by `in` (4: it starts here) and leaving by `out` (4: it ends here)?
bool road_may_pass(const Map& m, i32 x, i32 y, int in, int out) {
    if (!m.has_tile(x, y)) return false;
    const Tile& t = m.tile(x, y);
    u16 want = t.road;
    if (in < 4) want = static_cast<u16>(want | (1u << in));
    if (out < 4) want = static_cast<u16>(want | (1u << out));
    if (want == t.road && t.road != 0) return true; // a road that is there (a town's bridge too)
    if (t.ground == static_cast<u8>(Ground::Water) || t.depot != 0) return false;
    if ((t.flags & kTileBlocked) != 0 && (t.flags & kTilePylon) == 0) return false;
    if (want != t.road && road_class(t.road) == 0) want = static_cast<u16>(want | make_road(kRoadStreet, 0, 0));
    if (t.station != 0) return false;
    if ((t.flags & kTilePylon) != 0 && !road_takes_pylon(want)) return false;
    u16 across = want; // entering a tile with track: it must go straight on across it
    if (t.track != 0 && (in == 4) != (out == 4)) across = static_cast<u16>(across | (1u << ((in == 4 ? out : in) + 2) % 4));
    if (!road_crossing_ok(m, x, y, across)) return false;
    if (t.track == 0 && t.formation != kFormNone) return false;
    return m.tile_high(x, y) - m.tile_low(x, y) <= road_balance::kMaxClimbM;
}

bool find_road_way(const Map& m, i32 ax, i32 ay, i32 bx, i32 by, std::vector<RoadItem>& out, bool bridges) {
    // States: tile and the edge it was entered by (4: the start). A* on tiles, a bend costs half a tile,
    // a tile with a road already a third of one.
    const auto key = [&](i32 x, i32 y, int e) { return (static_cast<u64>(m.tile_index(x, y)) << 3) | static_cast<u64>(e); };
    struct N {
        i64 g = 0;
        u64 parent = ~0ull;
        bool closed = false;
    };
    std::map<u64, N> nodes;
    using Item = std::pair<i64, u64>;
    std::vector<Item> heap;
    const auto h = [&](i32 x, i32 y) { return static_cast<i64>(abs_of(x - bx) + abs_of(y - by)) * 6; };
    const u64 start = key(ax, ay, 4);
    nodes[start] = N();
    heap.emplace_back(h(ax, ay), start);
    u64 found = ~0ull;
    u32 looked = 0;
    while (!heap.empty() && looked < 200000) {
        std::pop_heap(heap.begin(), heap.end(), std::greater<Item>());
        const u64 k = heap.back().second;
        heap.pop_back();
        N& n = nodes[k];
        if (n.closed) continue;
        n.closed = true;
        ++looked;
        const u32 ti = static_cast<u32>(k >> 3);
        const int in = static_cast<int>(k & 7u);
        const i32 x = m.tile_x(ti), y = m.tile_y(ti);
        if (x == bx && y == by) {
            if (road_may_pass(m, x, y, in, 4)) {
                found = k;
                break;
            }
            continue;
        }
        for (int e = 0; e < 4; ++e) {
            if (e == in) continue;
            if (!road_may_pass(m, x, y, in, e)) continue;
            i32 nx = x + kEdgeDx[e], ny = y + kEdgeDy[e];
            if (!m.has_tile(nx, ny)) continue;
            const int back = (e + 2) & 3;
            i64 extra = 0;
            if (!road_may_pass(m, nx, ny, back, 4)) {
                // A bridge: over water to a bank at the level of this one.
                if (!bridges || !wants_deck(m, nx, ny)) continue;
                const i32 level = bank_level(m, x, y, e);
                i32 span = 0;
                while (span < kRoadBridgeMaxTiles && m.has_tile(nx, ny) && wants_deck(m, nx, ny)) {
                    nx += kEdgeDx[e];
                    ny += kEdgeDy[e];
                    ++span;
                }
                if (span >= kRoadBridgeMaxTiles || !m.has_tile(nx, ny) || level <= -1000 || bank_level(m, nx, ny, back) != level || !road_may_pass(m, nx, ny, back, 4)) continue;
                extra = static_cast<i64>(span) * 30; // a bridge costs: go round when it is cheap to
            }
            const bool has = (road_edges(m.tile(nx, ny).road) & (1u << back)) != 0;
            const i64 g = n.g + extra + (has ? 2 : 6) + (in < 4 && e != ((in + 2) & 3) ? 3 : 0);
            const u64 nk = key(nx, ny, back);
            auto it = nodes.find(nk);
            if (it != nodes.end() && (it->second.closed || it->second.g <= g)) continue;
            N fresh;
            fresh.g = g;
            fresh.parent = k;
            nodes[nk] = fresh;
            heap.emplace_back(g + h(nx, ny), nk);
            std::push_heap(heap.begin(), heap.end(), std::greater<Item>());
        }
    }
    if (found == ~0ull) return false;
    std::vector<u32> hops;
    for (u64 k = found; k != ~0ull; k = nodes[k].parent) hops.push_back(static_cast<u32>(k >> 3));
    std::reverse(hops.begin(), hops.end());
    std::vector<u32> tiles; // with the bridged tiles between hops
    for (std::size_t i = 0; i < hops.size(); ++i) {
        if (i > 0) {
            const i32 x0 = m.tile_x(hops[i - 1]), y0 = m.tile_y(hops[i - 1]);
            const i32 sx = m.tile_x(hops[i]) > x0 ? 1 : (m.tile_x(hops[i]) < x0 ? -1 : 0);
            const i32 sy = m.tile_y(hops[i]) > y0 ? 1 : (m.tile_y(hops[i]) < y0 ? -1 : 0);
            for (i32 x = x0 + sx, y = y0 + sy; x != m.tile_x(hops[i]) || y != m.tile_y(hops[i]); x += sx, y += sy) tiles.push_back(m.tile_index(x, y));
        }
        tiles.push_back(hops[i]);
    }
    out.clear();
    for (std::size_t i = 0; i < tiles.size(); ++i) {
        RoadItem it;
        it.x = m.tile_x(tiles[i]);
        it.y = m.tile_y(tiles[i]);
        for (int d = -1; d <= 1; d += 2) {
            const std::size_t j = i + static_cast<std::size_t>(d);
            if (j >= tiles.size()) continue;
            const i32 dx = m.tile_x(tiles[j]) - it.x, dy = m.tile_y(tiles[j]) - it.y;
            for (u8 e = 0; e < 4; ++e)
                if (kEdgeDx[e] == dx && kEdgeDy[e] == dy) it.arms = static_cast<u8>(it.arms | (1u << e));
        }
        out.push_back(it);
    }
    return true;
}

// Marks the decks: every run of tiles along a straight that wants a bridge, between two banks at one level.
void mark_bridges(const Map& m, std::vector<RoadItem>& items) {
    for (std::size_t i = 1; i + 1 < items.size(); ++i) {
        if (!wants_deck(m, items[i].x, items[i].y)) continue;
        // The run, and the banks either side.
        std::size_t j = i;
        while (j + 1 < items.size() && wants_deck(m, items[j + 1].x, items[j + 1].y)) ++j;
        if (j + 1 >= items.size()) break;
        const RoadItem& a = items[i - 1];
        const RoadItem& b = items[j + 1];
        const i32 dx = items[i].x - a.x, dy = items[i].y - a.y;
        bool straight = true;
        for (std::size_t k = i; k <= j + 1; ++k) straight = straight && items[k].x - items[k - 1].x == dx && items[k].y - items[k - 1].y == dy;
        int e = 0;
        while (e < 3 && !(kEdgeDx[e] == dx && kEdgeDy[e] == dy)) ++e;
        const i32 la = bank_level(m, a.x, a.y, e);
        const i32 lb = bank_level(m, b.x, b.y, (e + 2) & 3);
        if (straight && j - i + 1 <= static_cast<std::size_t>(kRoadBridgeMaxTiles) && la == lb && la > -1000)
            for (std::size_t k = i; k <= j; ++k) items[k].deck = true;
        i = j;
    }
}

Command drag_road(const Map& map, i32 ax, i32 ay, i32 bx, i32 by, const RoadDragOptions& opt) {
    std::vector<RoadItem> items;
    if (map.has_tile(ax, ay) && map.has_tile(bx, by) && (ax != bx || ay != by)) {
        if (!opt.route || !find_road_way(map, ax, ay, bx, by, items, opt.bridges)) road_route(ax, ay, bx, by, opt.bend_late, items);
        if (opt.bridges) mark_bridges(map, items);
    }
    return cmd::build_road(items, opt.cls, opt.surface);
}

// ---- The road in eight directions: node drags, polylines, curves (docs/core/api.md 24.4) ------------
namespace {
constexpr bool node_leaves(i32 hx, int h) { return (h & 1) != 0 || ((h == 0 || h == 4) ? (hx & 1) != 0 : (hx & 1) == 0); }
bool route_legal(i32 hx, i32 hy, const std::vector<u8>& heads) {
    if (((hx ^ hy) & 1) == 0) return false; // not a node
    for (const u8 h : heads) {
        if (!node_leaves(hx, h)) return false;
        hx += kHeadingHx[h];
        hy += kHeadingHy[h];
    }
    return true;
}
// Can a road be laid on this tile, as far as a tool can tell from the map (the plan says the rest)?
bool tile_takes_road(const Map& m, i32 x, i32 y) {
    if (!m.has_tile(x, y)) return false;
    const Tile& t = m.tile(x, y);
    if (t.road != 0) return t.station == 0 || true;
    if (t.depot != 0 || t.station != 0) return false;
    if ((t.flags & kTileBlocked) != 0 && (t.flags & kTilePylon) == 0) return false;
    return true;
}
} // namespace

bool road_dogleg(Node from, Node to, bool diagonal_first, RoadRoute& out) {
    out = RoadRoute();
    out.hx = from.hx;
    out.hy = from.hy;
    if (((from.hx ^ from.hy) & 1) == 0 || ((to.hx ^ to.hy) & 1) == 0) return false;
    const i32 dx = to.hx - from.hx, dy = to.hy - from.hy;
    if (dx == 0 && dy == 0) return true;
    bool found = false;
    i64 best = 0;
    for (int axis = 0; axis < 8; axis += 2)
        for (int s = -1; s <= 1; s += 2) {
            const int diag = (axis + s + 8) & 7;
            const i32 ax = kHeadingHx[axis], ay = kHeadingHy[axis], gx = kHeadingHx[diag], gy = kHeadingHy[diag];
            const i32 det = ax * gy - ay * gx;
            if (det == 0) continue;
            const i32 na_num = dx * gy - dy * gx, nd_num = ax * dy - ay * dx;
            if (na_num % det != 0 || nd_num % det != 0) continue;
            const i32 na = na_num / det, nd = nd_num / det;
            if (na < 0 || nd < 0) continue;
            for (int order = 0; order < 2; ++order) {
                std::vector<u8> heads;
                const bool diag_first = order == 1;
                for (int k = 0; k < (diag_first ? nd : na); ++k) heads.push_back(static_cast<u8>(diag_first ? diag : axis));
                for (int k = 0; k < (diag_first ? na : nd); ++k) heads.push_back(static_cast<u8>(diag_first ? axis : diag));
                if (!route_legal(from.hx, from.hy, heads)) continue;
                const i64 score = static_cast<i64>(na) * 8000 + static_cast<i64>(nd) * 5657 + (diag_first != diagonal_first ? 1 : 0);
                if (!found || score < best) {
                    found = true;
                    best = score;
                    out.heads = heads;
                }
            }
        }
    return found;
}

void road_route_items(const RoadRoute& route, std::vector<RoadItem>& out) {
    out.clear();
    i32 hx = route.hx, hy = route.hy;
    for (const u8 h : route.heads) {
        const i32 nx = hx + kHeadingHx[h], ny = hy + kHeadingHy[h];
        const i32 tx = (hx + nx) / 4, ty = (hy + ny) / 4;
        u8 arms = 0;
        for (int e = 0; e < 4; ++e)
            if ((kEdgeHx[e] == hx - 2 * tx && kEdgeHy[e] == hy - 2 * ty) || (kEdgeHx[e] == nx - 2 * tx && kEdgeHy[e] == ny - 2 * ty)) arms = static_cast<u8>(arms | (1u << e));
        bool merged = false;
        for (RoadItem& it : out)
            if (it.x == tx && it.y == ty) {
                it.arms = static_cast<u8>(it.arms | arms);
                merged = true;
            }
        if (!merged) out.push_back(RoadItem{tx, ty, arms, false});
        hx = nx;
        hy = ny;
    }
}

namespace {
bool route_bridges_fit(const Map& m, const RoadRoute& route, i32 cls, std::size_t from, std::size_t to, std::size_t margin);
} // namespace

std::vector<TrackCurve> fit_road_curves(RoadRoute& route, i32 cls, i32 radius_m, const Map* bridges_on) {
    std::vector<TrackCurve> curves;
    if (radius_m < 0 || route.heads.size() < 2) return curves;
    // The bends: piece index i where heads[i] is 45 degrees round from heads[i - 1].
    std::vector<std::size_t> bends;
    for (std::size_t i = 1; i < route.heads.size(); ++i) {
        const u32 d = (route.heads[i] - route.heads[i - 1]) & 7u;
        if (d == 1 || d == 7) bends.push_back(i);
        else if (d != 0) bends.push_back(i | (static_cast<std::size_t>(1) << 62)); // a sharper corner: a limit for its neighbours, no curve
    }
    const auto at = [](std::size_t b) { return b & ~(static_cast<std::size_t>(1) << 62); };
    // From the last bend back, so the indices before each one stay valid as staircases replace pieces.
    for (std::size_t bi = bends.size(); bi-- > 0;) {
        if ((bends[bi] >> 62) != 0) continue;
        const std::size_t i = at(bends[bi]);
        const u8 hin = route.heads[i - 1], hout = route.heads[i];
        const std::size_t prev = bi > 0 ? at(bends[bi - 1]) : 0;
        const std::size_t next = bi + 1 < bends.size() ? at(bends[bi + 1]) : route.heads.size();
        // Steps this bend may use each side: all of a leg at the route's end, half of one shared with another bend.
        const i64 before = bi > 0 ? static_cast<i64>(i - prev) / 2 : static_cast<i64>(i - prev);
        const i64 after = bi + 1 < bends.size() ? static_cast<i64>(next - i) / 2 : static_cast<i64>(next - i);
        const i64 step_in = (hin & 1) != 0 ? kDiagonalMm : kStraightMm, step_out = (hout & 1) != 0 ? kDiagonalMm : kStraightMm;
        const i64 room = min_of(before * step_in, after * step_out); // the tangent may be this long
        i64 r = radius_m > 0 ? static_cast<i64>(radius_m) * 1000 : room * 1000000 / kTan22Ppm;
        r = min_of<i64>(r, kRoadCurveMaxRadiusMm) / 1000 * 1000;
        i32 hx = route.hx, hy = route.hy;
        for (std::size_t k = 0; k < i; ++k) {
            hx += kHeadingHx[route.heads[k]];
            hy += kHeadingHy[route.heads[k]];
        }
        // The curve of radius r, as the route's new heads; false when it does not fit the room.
        TrackCurve c;
        std::vector<u8> heads;
        std::size_t a0 = 0, b0 = 0, len = 0;
        const auto fit = [&](i64 rr) {
            if (rr < road_curve_least_radius_mm(cls) || rr * kTan22Ppm / 1000000 > room) return false;
            c = TrackCurve{};
            c.layer = static_cast<u8>(kRoadCurveLayer);
            c.heading = hin;
            c.turn = static_cast<i8>(((hout - hin) & 7u) == 1 ? 1 : -1);
            c.hx = hx;
            c.hy = hy;
            c.radius_mm = static_cast<i32>(rr);
            std::vector<std::pair<i32, i32>> nodes;
            if (!road_curve_nodes(c, nodes)) return false;
            // Its ends must be nodes of the route: A on the line in, B on the line out, within the room.
            const i64 ka = abs_of(static_cast<i64>(nodes.front().first - c.hx)) + abs_of(static_cast<i64>(nodes.front().second - c.hy));
            const i64 kb = abs_of(static_cast<i64>(nodes.back().first - c.hx)) + abs_of(static_cast<i64>(nodes.back().second - c.hy));
            const i64 sa = ka / (abs_of(kHeadingHx[hin]) + abs_of(kHeadingHy[hin])), sb = kb / (abs_of(kHeadingHx[hout]) + abs_of(kHeadingHy[hout]));
            if (sa > before || sb > after || static_cast<i64>(i) < sa) return false;
            std::vector<u8> stair;
            for (std::size_t k = 0; k + 1 < nodes.size(); ++k) {
                const i32 ddx = nodes[k + 1].first - nodes[k].first, ddy = nodes[k + 1].second - nodes[k].second;
                for (u8 h = 0; h < 8; ++h)
                    if (kHeadingHx[h] == ddx && kHeadingHy[h] == ddy) stair.push_back(h);
            }
            a0 = i - static_cast<std::size_t>(sa);
            b0 = i + static_cast<std::size_t>(sb);
            len = stair.size();
            heads = route.heads;
            heads.erase(heads.begin() + static_cast<std::ptrdiff_t>(a0), heads.begin() + static_cast<std::ptrdiff_t>(b0));
            heads.insert(heads.begin() + static_cast<std::ptrdiff_t>(a0), stair.begin(), stair.end());
            return true;
        };
        if (!fit(r)) continue;
        // A bridge is straight: a curve over water (or what the road must bridge) is drawn tighter until the
        // crossing and its ramps are on a straight beside it. Kept as it was when no radius lets it.
        if (bridges_on != nullptr) {
            const auto bridged = [&]() {
                RoadRoute t;
                t.hx = route.hx;
                t.hy = route.hy;
                t.heads = heads;
                return route_bridges_fit(*bridges_on, t, cls, a0, a0 + len, 64);
            };
            if (!bridged()) {
                const TrackCurve c0 = c;
                const std::vector<u8> h0 = heads;
                const std::size_t a00 = a0, len0 = len;
                bool ok = false;
                for (i64 rr = r * 4 / 5 / 1000 * 1000; rr >= road_curve_least_radius_mm(cls) && !ok; rr = rr * 4 / 5 / 1000 * 1000)
                    ok = fit(rr) && bridged();
                if (!ok) c = c0, heads = h0, a0 = a00, len = len0;
            }
        }
        route.heads = heads;
        curves.push_back(c);
    }
    std::reverse(curves.begin(), curves.end());
    return curves;
}

namespace {
// The best route the drag can make: exact when it can, else to the nearest node that can be reached.
bool drag_route(Node from, Node to, bool diagonal_first, RoadRoute& out, Node& reached) {
    if (road_dogleg(from, to, diagonal_first, out)) {
        reached = to;
        return true;
    }
    bool found = false;
    i64 best = 0;
    for (i32 r = 1; r <= 3 && !found; ++r)
        for (i32 dy = -r; dy <= r; ++dy)
            for (i32 dx = -r; dx <= r; ++dx) {
                const Node n{to.hx + dx, to.hy + dy};
                RoadRoute rr;
                if (!road_dogleg(from, n, diagonal_first, rr)) continue;
                const i64 d = static_cast<i64>(dx) * dx + static_cast<i64>(dy) * dy;
                if (!found || d < best) {
                    found = true;
                    best = d;
                    out = rr;
                    reached = n;
                }
            }
    return found;
}
// Ends the route short of tiles at its end that cannot take a road (at most the last three).
bool trim_end(const Map& m, RoadRoute& route) {
    bool trimmed = false;
    for (int k = 0; k < 3 && !route.heads.empty(); ++k) {
        i32 hx = route.hx, hy = route.hy;
        for (std::size_t j = 0; j + 1 < route.heads.size(); ++j) {
            hx += kHeadingHx[route.heads[j]];
            hy += kHeadingHy[route.heads[j]];
        }
        const u8 h = route.heads.back();
        const i32 tx = (2 * hx + kHeadingHx[h]) / 4, ty = (2 * hy + kHeadingHy[h]) / 4;
        if (tile_takes_road(m, tx, ty)) break;
        route.heads.pop_back();
        trimmed = true;
    }
    return trimmed;
}
} // namespace

namespace {
// The first piece of a route that crosses track other than square on the level (its index), or -1.
i32 bad_crossing(const Map& m, const RoadRoute& route) {
    i32 hx = route.hx, hy = route.hy;
    for (std::size_t i = 0; i < route.heads.size(); ++i) {
        const u8 h = route.heads[i];
        const i32 nx = hx + kHeadingHx[h], ny = hy + kHeadingHy[h];
        const i32 tx = (hx + nx) / 4, ty = (hy + ny) / 4;
        if (m.has_tile(tx, ty) && m.tile(tx, ty).track != 0) {
            u8 arms = 0;
            for (int e = 0; e < 4; ++e)
                if ((kEdgeHx[e] == hx - 2 * tx && kEdgeHy[e] == hy - 2 * ty) || (kEdgeHx[e] == nx - 2 * tx && kEdgeHy[e] == ny - 2 * ty)) arms = static_cast<u8>(arms | (1u << e));
            if (!road_crossing_ok(m, tx, ty, static_cast<u16>(m.tile(tx, ty).road | make_road(kRoadStreet, arms, 0)))) return static_cast<i32>(i);
        }
        hx = nx;
        hy = ny;
    }
    return -1;
}
Node route_node(const RoadRoute& route, std::size_t i) {
    Node n{route.hx, route.hy};
    for (std::size_t k = 0; k < i && k < route.heads.size(); ++k) {
        n.hx += kHeadingHx[route.heads[k]];
        n.hy += kHeadingHy[route.heads[k]];
    }
    return n;
}
// A dogleg, or when there is none exactly, one step in any heading first and then a dogleg (three legs at most).
bool flexible_dogleg(Node from, Node to, bool diagonal_first, RoadRoute& out) {
    if (road_dogleg(from, to, diagonal_first, out)) return true;
    bool found = false;
    i64 best = 0;
    for (u8 h = 0; h < 8; ++h)
        for (int first = 0; first < 2; ++first) {
            // the extra step at the start, or at the end
            RoadRoute r;
            const Node mid = first == 0 ? Node{from.hx + kHeadingHx[h], from.hy + kHeadingHy[h]} : Node{to.hx - kHeadingHx[h], to.hy - kHeadingHy[h]};
            if (!road_dogleg(first == 0 ? mid : from, first == 0 ? to : mid, diagonal_first, r)) continue;
            RoadRoute full;
            full.hx = from.hx;
            full.hy = from.hy;
            if (first == 0) full.heads.push_back(h);
            full.heads.insert(full.heads.end(), r.heads.begin(), r.heads.end());
            if (first == 1) full.heads.push_back(h);
            if (!route_legal(full.hx, full.hy, full.heads)) continue;
            i64 len = 0;
            for (const u8 k : full.heads) len += (k & 1) != 0 ? kDiagonalMm : kStraightMm;
            if (!found || len < best) {
                found = true;
                best = len;
                out = full;
            }
        }
    return found;
}

// Where a run crosses straight track at an angle, the route bends to cross it square on the level (a short S
// through a crossing tile next to where the line meets the track), as near the drawn line as it can
// (docs/mechanics/14 8.2). Returns false when some crossing has no square fix (the plan then says so there).
bool square_crossings(const Map& m, RoadRoute& route, bool diagonal_first) {
    for (int round = 0; round < 8; ++round) {
        const i32 bad = bad_crossing(m, route);
        if (bad < 0) return true;
        const Node a = route_node(route, static_cast<std::size_t>(bad));
        const u8 h = route.heads[static_cast<std::size_t>(bad)];
        const i32 tx = (2 * a.hx + kHeadingHx[h]) / 4, ty = (2 * a.hy + kHeadingHy[h]) / 4;
        const u8 track = m.tile(tx, ty).track;
        if (track != piece_bit(kPieceNS) && track != piece_bit(kPieceEW)) return false; // diagonal track, points: a bridge (later)
        const bool ns_track = track == piece_bit(kPieceNS);
        const Node end = route_node(route, route.heads.size());
        // Candidate crossing tiles: along the track, near this one.
        bool found = false;
        RoadRoute best;
        i64 best_len = 0;
        for (i32 d = -3; d <= 3; ++d) {
            const i32 cx = ns_track ? tx : tx + d, cy = ns_track ? ty + d : ty;
            if (!m.has_tile(cx, cy) || m.tile(cx, cy).track != track) continue;
            // Cross it square: in by the edge facing the start, out by the opposite one.
            const bool forward = ns_track ? (end.hx >= route.hx) : (end.hy >= route.hy);
            const int in_e = ns_track ? (forward ? kEdgeW : kEdgeE) : (forward ? kEdgeS : kEdgeN);
            const int out_e = (in_e + 2) & 3;
            if (!road_crossing_ok(m, cx, cy, static_cast<u16>(m.tile(cx, cy).road | make_road(kRoadStreet, (1 << in_e) | (1 << out_e), 0)))) continue;
            const Node ni{2 * cx + kEdgeHx[in_e], 2 * cy + kEdgeHy[in_e]};
            const Node no{2 * cx + kEdgeHx[out_e], 2 * cy + kEdgeHy[out_e]};
            RoadRoute r1, r2;
            if (!flexible_dogleg(Node{route.hx, route.hy}, ni, diagonal_first, r1) || !flexible_dogleg(no, end, !diagonal_first, r2)) continue;
            RoadRoute r = r1;
            u8 hc = 0;
            for (u8 k = 0; k < 8; ++k)
                if (kHeadingHx[k] == no.hx - ni.hx && kHeadingHy[k] == no.hy - ni.hy) hc = k;
            r.heads.push_back(hc);
            r.heads.insert(r.heads.end(), r2.heads.begin(), r2.heads.end());
            i64 len = 0;
            for (const u8 k : r.heads) len += (k & 1) != 0 ? kDiagonalMm : kStraightMm;
            len += static_cast<i64>(abs_of(d)) * 100; // nearest the line
            if (!found || len < best_len) {
                found = true;
                best = r;
                best_len = len;
            }
        }
        if (!found) return false;
        route = best;
    }
    return bad_crossing(m, route) < 0;
}
// The ground's height at a node (mm): the higher corner of its edge.
i32 node_ground_mm(const Map& m, i32 hx, i32 hy) {
    const i32 cx0 = (hx & 1) != 0 ? (hx - 1) / 2 : hx / 2, cy0 = (hx & 1) != 0 ? hy / 2 : (hy - 1) / 2;
    const i32 cx1 = (hx & 1) != 0 ? cx0 + 1 : cx0, cy1 = (hx & 1) != 0 ? cy0 : cy0 + 1;
    if (!m.has_corner(cx0, cy0) || !m.has_corner(cx1, cy1)) return 0;
    return max_of(m.corner(cx0, cy0), m.corner(cx1, cy1)) * 1000;
}
// What a road of class `cls` needs under a deck to pass a tile (mm over the ground's top, or over the water), or -1:
// it may lie on the ground there.
i32 deck_need(const Map& m, i32 x, i32 y, u8 arms, i32 cls) {
    if (!m.has_tile(x, y)) return -1;
    const Tile& t = m.tile(x, y);
    if (t.ground == static_cast<u8>(Ground::Water) && t.road == 0) return t.water_level * 1000 + kRoadClearWaterMm - m.tile_high(x, y) * 1000;
    if (cls >= kRoadMotorway) {
        if (t.track != 0 || t.formation != kFormNone) return kRoadClearTrackMm;
        if (t.road != 0 && !road_is_motorway(t.road)) return kRoadClearRoadMm;
        return -1;
    }
    if (road_is_motorway(t.road)) return kRoadClearRoadMm;
    if (t.track != 0 && !road_crossing_ok(m, x, y, static_cast<u16>(t.road | make_road(kRoadStreet, arms, 0)))) return kRoadClearTrackMm;
    return -1;
}
// The deck height each piece of a route needs (mm, -1 none), and the route's nodes.
std::vector<i32> route_needs(const Map& m, const RoadRoute& route, i32 cls, std::vector<Node>& nodes) {
    const std::size_t n = route.heads.size();
    nodes.assign(n + 1, Node{});
    nodes[0] = Node{route.hx, route.hy};
    for (std::size_t i = 0; i < n; ++i) nodes[i + 1] = Node{nodes[i].hx + kHeadingHx[route.heads[i]], nodes[i].hy + kHeadingHy[route.heads[i]]};
    std::vector<i32> need(n, -1);
    for (std::size_t i = 0; i < n; ++i) {
        const u8 h = route.heads[i];
        const i32 tx = (2 * nodes[i].hx + kHeadingHx[h]) / 4, ty = (2 * nodes[i].hy + kHeadingHy[h]) / 4;
        u8 arms = 0;
        for (int e = 0; e < 4; ++e)
            if ((kEdgeHx[e] == nodes[i].hx - 2 * tx && kEdgeHy[e] == nodes[i].hy - 2 * ty) || (kEdgeHx[e] == nodes[i + 1].hx - 2 * tx && kEdgeHy[e] == nodes[i + 1].hy - 2 * ty))
                arms = static_cast<u8>(arms | (1u << e));
        const i32 d = deck_need(m, tx, ty, arms, cls);
        if (d >= 0) need[i] = (m.has_tile(tx, ty) ? m.tile_high(tx, ty) * 1000 : 0) + d;
    }
    return need;
}
// Bridges where the route must leave the ground (water, a railway it cannot cross square, a motorway's corridor;
// for a motorway: every road and railway), with ramps at a metre a tile to the height it needs. `skip` marks the
// route's pieces that are on them.
std::vector<RoadBridge> route_bridges(const Map& m, const RoadRoute& route, i32 cls, std::vector<u8>& skip) {
    std::vector<RoadBridge> out;
    const std::size_t n = route.heads.size();
    skip.assign(n, 0);
    std::vector<Node> nodes;
    const std::vector<i32> need = route_needs(m, route, cls, nodes);
    std::size_t i = 0;
    while (i < n) {
        if (need[i] < 0) {
            ++i;
            continue;
        }
        std::size_t j = i;
        i32 top = need[i];
        while (j + 1 < n && need[j + 1] >= 0) top = max_of(top, need[++j]);
        const u8 h = route.heads[i];
        const i32 step = (h & 1) != 0 ? kDiagonalMm : kStraightMm;
        const i32 rise = step * kRoadRampMmPerTile / kTileMm; // per piece
        // Ramps out to where the ground meets the climb.
        std::size_t a = i, b = j + 1;
        while (a > 0 && route.heads[a - 1] == h && node_ground_mm(m, nodes[a].hx, nodes[a].hy) + static_cast<i32>(i - a) * rise < top) --a;
        while (b < n && route.heads[b] == h && node_ground_mm(m, nodes[b].hx, nodes[b].hy) + static_cast<i32>(b - j - 1) * rise < top) ++b;
        bool straight = true;
        for (std::size_t k = a; k < b; ++k) straight = straight && route.heads[k] == h;
        if (!straight || a == 0 || b == n) { // no room for its ramps on a straight: the plan says what is in the way
            i = j + 1;
            continue;
        }
        RoadBridge br;
        br.hx = nodes[a].hx;
        br.hy = nodes[a].hy;
        br.heading = h;
        br.pieces = static_cast<u16>(b - a);
        br.a_mm = node_ground_mm(m, nodes[a].hx, nodes[a].hy);
        br.b_mm = node_ground_mm(m, nodes[b].hx, nodes[b].hy);
        br.top_mm = top;
        br.kind = 0xFF;
        if (!out.empty()) { // joined to the one before when their ramps meet
            RoadBridge& p = out.back();
            i32 px = 0, py = 0;
            road_bridge_node(p, p.pieces, px, py);
            const std::size_t pend = static_cast<std::size_t>(std::find_if(nodes.begin(), nodes.end(), [&](const Node& q) { return q.hx == px && q.hy == py; }) - nodes.begin());
            if (pend >= a && p.heading == h) {
                const std::size_t pa = pend - p.pieces;
                p.pieces = static_cast<u16>(b - pa);
                p.top_mm = max_of(p.top_mm, top);
                p.b_mm = br.b_mm;
                for (std::size_t k = pa; k < b; ++k) skip[k] = 1;
                i = b;
                continue;
            }
        }
        for (std::size_t k = a; k < b; ++k) skip[k] = 1;
        out.push_back(br);
        i = b;
    }
    return out;
}
// Whether every piece of the route's stretch [from, to), and half the margin beside it, that must leave the ground
// gets its bridge (looked at with `margin` pieces each side, for the ramps).
bool route_bridges_fit(const Map& m, const RoadRoute& route, i32 cls, std::size_t from, std::size_t to, std::size_t margin) {
    const std::size_t a = from > margin ? from - margin : 0, b = min_of(route.heads.size(), to + margin);
    RoadRoute sub;
    sub.hx = route.hx;
    sub.hy = route.hy;
    for (std::size_t k = 0; k < a; ++k) {
        sub.hx += kHeadingHx[route.heads[k]];
        sub.hy += kHeadingHy[route.heads[k]];
    }
    sub.heads.assign(route.heads.begin() + static_cast<std::ptrdiff_t>(a), route.heads.begin() + static_cast<std::ptrdiff_t>(b));
    std::vector<u8> skip;
    route_bridges(m, sub, cls, skip);
    std::vector<Node> nodes;
    const std::vector<i32> need = route_needs(m, sub, cls, nodes);
    const std::size_t look_from = from - a > margin / 2 ? from - a - margin / 2 : 0; // a crossing beside the stretch whose ramps reach into it
    for (std::size_t k = look_from; k < to - a + margin / 2 && k < need.size(); ++k)
        if (need[k] >= 0 && skip[k] == 0) return false;
    return true;
}
// A route that ends (or starts) at the edge of a road tile beyond it joins that road: the tile gains the arm to it.
void join_ends(const Map& m, const RoadRoute& route, i32 cls, std::vector<RoadItem>& items) {
    if (route.heads.empty()) return;
    Node end{route.hx, route.hy};
    for (const u8 h : route.heads) {
        end.hx += kHeadingHx[h];
        end.hy += kHeadingHy[h];
    }
    const auto join = [&](Node n, u8 h_away) { // the tile beyond node n, travelling h_away from the route
        const i32 tx = (2 * n.hx + kHeadingHx[h_away]) / 4, ty = (2 * n.hy + kHeadingHy[h_away]) / 4;
        if (!m.has_tile(tx, ty)) return;
        const u16 road = m.tile(tx, ty).road;
        if (road_class(road) == kRoadNone || road_is_corridor(road) || (road_is_motorway(road) && cls != kRoadMotorway)) return;
        for (u8 e = 0; e < 4; ++e) {
            if (kEdgeHx[e] != n.hx - 2 * tx || kEdgeHy[e] != n.hy - 2 * ty || (road & (1u << e)) != 0) continue;
            for (RoadItem& it : items)
                if (it.x == tx && it.y == ty) {
                    it.arms = static_cast<u8>(it.arms | (1u << e));
                    return;
                }
            items.push_back(RoadItem{tx, ty, static_cast<u8>(1u << e), false});
        }
    };
    join(end, route.heads.back());
    join(Node{route.hx, route.hy}, static_cast<u8>((route.heads.front() + 4u) & 7u));
}

// The route itself rides last in the command, for the plan's parts and side profile.
void with_route(Command& c, const RoadRoute& route) {
    if (route.heads.empty()) return;
    c.a[4] = static_cast<i32>(route.heads.size());
    c.ext.push_back(route.hx);
    c.ext.push_back(route.hy);
    for (const u8 h : route.heads) c.ext.push_back(h);
}
void route_items_skipping(const RoadRoute& route, const std::vector<u8>& skip, std::vector<RoadItem>& out) {
    out.clear();
    RoadRoute part;
    part.hx = route.hx;
    part.hy = route.hy;
    i32 hx = route.hx, hy = route.hy;
    std::vector<RoadItem> its;
    for (std::size_t i = 0; i <= route.heads.size(); ++i) {
        const bool end = i == route.heads.size() || skip[i] != 0;
        if (end) {
            road_route_items(part, its);
            for (const RoadItem& it : its) {
                bool merged = false;
                for (RoadItem& o : out)
                    if (o.x == it.x && o.y == it.y) {
                        o.arms = static_cast<u8>(o.arms | it.arms);
                        merged = true;
                    }
                if (!merged) out.push_back(it);
            }
            part.heads.clear();
        } else {
            part.heads.push_back(route.heads[i]);
        }
        if (i < route.heads.size()) {
            hx += kHeadingHx[route.heads[i]];
            hy += kHeadingHy[route.heads[i]];
        }
        if (end) {
            part.hx = hx;
            part.hy = hy;
        }
    }
}
} // namespace

Command drag_road(const Map& map, Node from, Node to, const RoadDragOptions& opt, Node* reached) {
    RoadRoute route;
    Node end = from;
    std::vector<RoadItem> items;
    std::vector<TrackCurve> curves;
    std::vector<RoadBridge> bridges;
    if (drag_route(from, to, opt.bend_late, route, end)) {
        if (trim_end(map, route)) {
            end = Node{route.hx, route.hy};
            for (const u8 h : route.heads) {
                end.hx += kHeadingHx[h];
                end.hy += kHeadingHy[h];
            }
        }
        square_crossings(map, route, opt.bend_late);
        RoadRoute fitted = route;
        curves = fit_road_curves(fitted, opt.cls, opt.curve_radius_m, opt.bridges ? &map : nullptr);
        if (bad_crossing(map, fitted) >= 0 && bad_crossing(map, route) < 0) curves.clear(); // a curve would cross the track askew: keep the kinks
        else route = fitted;
        std::vector<u8> skip(route.heads.size(), 0);
        if (opt.bridges) bridges = route_bridges(map, route, opt.cls, skip);
        route_items_skipping(route, skip, items);
        join_ends(map, route, opt.cls, items);
    }
    if (reached != nullptr) *reached = end;
    Command c = cmd::build_road(items, opt.cls, opt.surface, curves, bridges);
    with_route(c, route);
    return c;
}

Command road_upgrade_along(const Map& map, Node from, Node to, i32 cls) {
    RoadRoute route;
    Node end = from;
    std::vector<RoadItem> items, there;
    if (drag_route(from, to, false, route, end)) road_route_items(route, items);
    for (RoadItem& it : items) {
        if (!map.has_tile(it.x, it.y)) continue;
        const u16 road = map.tile(it.x, it.y).road;
        if (road_class(road) == kRoadNone || road_is_corridor(road) || (road_edges(road) & it.arms) != it.arms || road_class(road) >= cls) continue;
        it.arms = road_edges(road); // the whole tile, its junction too
        there.push_back(it);
    }
    return cmd::build_road(there, cls, -1);
}

Command road_polyline(const Map& map, const std::vector<std::pair<i32, i32>>& pts, const RoadDragOptions& opt, Node* reached) {
    RoadRoute route;
    Node at{0, 0};
    std::vector<RoadItem> items;
    std::vector<TrackCurve> curves;
    std::vector<RoadBridge> bridges;
    if (pts.size() >= 2) {
        at = nearest_node(pts[0].first, pts[0].second);
        // The start: a first point given on a node is kept (a slip road starts at its link's node); one between nodes
        // (a tile's centre) starts at the node near it from which the first leg runs exactly (a north-south run leaves
        // only the middle of a south or north edge).
        const Node second = nearest_node(pts[1].first, pts[1].second);
        const auto runs = [&](Node from) {
            RoadRoute leg;
            return ((from.hx ^ from.hy) & 1) != 0 && (road_dogleg(from, second, false, leg) || road_dogleg(from, second, true, leg));
        };
        const bool on_node = pts[0].first % kHalfTileMm == 0 && pts[0].second % kHalfTileMm == 0 && ((at.hx ^ at.hy) & 1) != 0;
        if (!on_node && !runs(at)) {
            i64 best = -1;
            const Node first = at;
            for (i32 dy = -2; dy <= 2; ++dy)
                for (i32 dx = -2; dx <= 2; ++dx) {
                    const Node cand{first.hx + dx, first.hy + dy};
                    if (!runs(cand)) continue;
                    const i64 off = static_cast<i64>(cand.hx * kHalfTileMm - pts[0].first) * (cand.hx * kHalfTileMm - pts[0].first) +
                                    static_cast<i64>(cand.hy * kHalfTileMm - pts[0].second) * (cand.hy * kHalfTileMm - pts[0].second);
                    if (best < 0 || off < best) best = off, at = cand;
                }
        }
        route.hx = at.hx;
        route.hy = at.hy;
        for (std::size_t i = 1; i < pts.size(); ++i) {
            Node want = nearest_node(pts[i].first, pts[i].second);
            // The leg's first run continues the heading the route arrives with, where it can.
            const bool diag_first = !route.heads.empty() && (route.heads.back() & 1) != 0;
            // A corner between two legs: the node near the point from which both the leg in and the leg out run
            // exactly, turning at most 45 degrees at it (a straight north-south run leaves only from the middle of a
            // south or north edge, an east-west one from an east or west edge).
            if (i + 1 < pts.size()) {
                const Node next = nearest_node(pts[i + 1].first, pts[i + 1].second);
                i64 best = -1;
                for (i32 dy = -2; dy <= 2; ++dy)
                    for (i32 dx = -2; dx <= 2; ++dx) {
                        const Node cand{want.hx + dx, want.hy + dy};
                        if (((cand.hx ^ cand.hy) & 1) == 0) continue;
                        RoadRoute in, out;
                        if (!road_dogleg(at, cand, diag_first, in) || in.heads.empty()) continue;
                        if (!road_dogleg(cand, next, (in.heads.back() & 1) != 0, out) || out.heads.empty()) continue;
                        const u32 d = (out.heads.front() - in.heads.back()) & 7u;
                        if (d >= 2 && d <= 6) continue; // sharper than 45 degrees
                        const i64 off = static_cast<i64>(cand.hx * kHalfTileMm - pts[i].first) * (cand.hx * kHalfTileMm - pts[i].first) +
                                        static_cast<i64>(cand.hy * kHalfTileMm - pts[i].second) * (cand.hy * kHalfTileMm - pts[i].second);
                        if (best < 0 || off < best) best = off, want = cand;
                    }
            }
            RoadRoute leg;
            Node got = at;
            if (!drag_route(at, want, diag_first, leg, got)) continue;
            route.heads.insert(route.heads.end(), leg.heads.begin(), leg.heads.end());
            at = got;
        }
        curves = fit_road_curves(route, opt.cls, opt.curve_radius_m, opt.bridges ? &map : nullptr);
        std::vector<u8> skip(route.heads.size(), 0);
        if (opt.bridges) bridges = route_bridges(map, route, opt.cls, skip);
        route_items_skipping(route, skip, items);
        join_ends(map, route, opt.cls, items);
    }
    if (reached != nullptr) *reached = at;
    Command c = cmd::build_road(items, opt.cls, opt.surface, curves, bridges);
    with_route(c, route);
    return c;
}

namespace {
// The edge of tile (x, y) a bay or depot should open by: towards a road beside it; straight roads
// first (a junction or a bend beside gets a fourth arm or a third), then the edge nearest the pointer.
int facing_road(const Map& map, i32 x, i32 y, i32 x_mm, i32 y_mm) {
    int best = -1;
    i64 score = 0;
    for (int e = 0; e < 4; ++e) {
        const i32 nx = x + kEdgeDx[e], ny = y + kEdgeDy[e];
        if (!map.has_tile(nx, ny)) continue;
        const Tile& n = map.tile(nx, ny);
        if (n.road == 0 || n.track != 0 || n.station != 0 || (n.flags & kTileRoadDeck) != 0) continue;
        const u8 a = road_edges(n.road);
        const bool across = a == ((1u << ((e + 1) & 3)) | (1u << ((e + 3) & 3))); // a straight running past the tile
        i64 sc = across ? 0 : 1000000;
        if (x_mm >= 0 && y_mm >= 0) {
            const i64 ex = static_cast<i64>(x) * kTileMm + kHalfTileMm + kEdgeDx[e] * kHalfTileMm;
            const i64 ey = static_cast<i64>(y) * kTileMm + kHalfTileMm + kEdgeDy[e] * kHalfTileMm;
            sc += abs_of(ex - x_mm) + abs_of(ey - y_mm);
        }
        if (best < 0 || sc < score) {
            best = e;
            score = sc;
        }
    }
    return best;
}
} // namespace

Command road_stop(const Map& map, i32 x, i32 y, bool lorry, i32 x_mm, i32 y_mm, i32 station) {
    if (!map.has_tile(x, y)) return cmd::build_road_stop(x, y, lorry ? kPartLorryStop : kPartBusStop, 0, station);
    if (map.tile(x, y).road != 0) return cmd::build_road_stop(x, y, lorry ? kPartLorryStop : kPartBusStop, 0, station);
    const int e = facing_road(map, x, y, x_mm, y_mm);
    return cmd::build_road_stop(x, y, lorry ? kPartLorryBay : kPartBusBay, e < 0 ? 0 : e, station);
}

Command road_depot(const Map& map, i32 x, i32 y, i32 x_mm, i32 y_mm) {
    const int e = map.has_tile(x, y) ? facing_road(map, x, y, x_mm, y_mm) : 0;
    return cmd::build_road_depot(x, y, e < 0 ? 0 : e);
}

Command drag_road_remove(const Map& map, i32 ax, i32 ay, i32 bx, i32 by, const RoadDragOptions& opt) {
    std::vector<RoadItem> items;
    if (map.has_tile(ax, ay) && map.has_tile(bx, by) && (ax != bx || ay != by)) road_route(ax, ay, bx, by, opt.bend_late, items);
    std::vector<RoadItem> there;
    for (RoadItem& it : items) {
        it.arms = static_cast<u8>(it.arms & road_edges(map.tile(it.x, it.y).road));
        if (it.arms != 0) there.push_back(it);
    }
    // A bridge touched goes whole.
    for (std::size_t i = 0; i < there.size(); ++i) {
        if ((map.tile(there[i].x, there[i].y).flags & kTileRoadDeck) == 0) continue;
        there[i].arms = road_edges(map.tile(there[i].x, there[i].y).road);
        for (u8 e = 0; e < 4; ++e) {
            if ((there[i].arms & (1u << e)) == 0) continue;
            const i32 nx = there[i].x + kEdgeDx[e], ny = there[i].y + kEdgeDy[e];
            if (!map.has_tile(nx, ny) || (map.tile(nx, ny).flags & kTileRoadDeck) == 0) continue;
            bool listed = false;
            for (const RoadItem& o : there) listed = listed || (o.x == nx && o.y == ny);
            if (listed) continue;
            RoadItem more;
            more.x = nx;
            more.y = ny;
            more.arms = road_edges(map.tile(nx, ny).road);
            there.push_back(more);
        }
    }
    return cmd::remove_road(there);
}
} // namespace tool

namespace road_impl {

using namespace road_balance;

constexpr i32 kNoPlace = -1;
constexpr u32 kTicksPerSecond30 = 30;
constexpr i32 kTurnPenaltyStreet = 30000; // turning round in the street (a three-point turn): avoided where a block goes round
constexpr i32 kJunctionCost = 8000;
constexpr i32 kStopPassedCost = 24000;
constexpr i32 kPlaceTakenCost = 120000;
constexpr u32 kSearchLimit = 400000;      // states looked at in one route search at most
constexpr u32 kRetryTicks = 150;
constexpr u32 kDwellMin = 150;            // at least 5 s at a stop ...
constexpr u32 kDwellMax = 600;            // ... at most 20 s

void problem(Plan& p, Err code, i32 x, i32 y, i32 item = -1, i32 n1 = 0, i32 n2 = 0) {
    PlanProblem pr;
    pr.code = code;
    pr.x = x;
    pr.y = y;
    pr.item = item;
    pr.n1 = n1;
    pr.n2 = n2;
    p.problems.push_back(pr);
    if (item >= 0 && static_cast<std::size_t>(item) < p.items.size()) p.items[static_cast<std::size_t>(item)].bad = true;
}

int arm_count(u8 arms) { return ((arms >> 0) & 1) + ((arms >> 1) & 1) + ((arms >> 2) & 1) + ((arms >> 3) & 1); }

// The road part of a station on this tile, or nullptr.
const StationPart* part_at(const World& w, u32 ti, u32* station_id = nullptr) {
    const Tile& t = w.map.tile_at(ti);
    if (t.station == 0) return nullptr;
    const u32 slot = t.station - 1u;
    if (!w.stations.alive_at(slot)) return nullptr;
    const Station& st = w.stations.at(slot);
    const i32 x = w.map.tile_x(ti);
    const i32 y = w.map.tile_y(ti);
    for (const StationPart& p : st.parts)
        if (p.contains(x, y)) {
            if (station_id != nullptr) *station_id = w.stations.id_at(slot);
            return &p;
        }
    return nullptr;
}

// The road depot on this tile, or nullptr.
const Depot* road_depot_at(const World& w, u32 ti, u32* id = nullptr) {
    const Tile& t = w.map.tile_at(ti);
    if (t.depot == 0 || !w.depots.alive_at(t.depot - 1u)) return nullptr;
    const Depot& d = w.depots.at(t.depot - 1u);
    if (d.mode != kModeRoad) return nullptr;
    if (id != nullptr) *id = w.depots.id_at(t.depot - 1u);
    return &d;
}

bool neighbour(const Map& m, u32 ti, u8 e, u32& out) {
    const i32 x = m.tile_x(ti) + kEdgeDx[e];
    const i32 y = m.tile_y(ti) + kEdgeDy[e];
    if (!m.has_tile(x, y)) return false;
    out = m.tile_index(x, y);
    return true;
}

// Is the crossing on this tile closed: does a train hold or have reserved any of its track?
bool crossing_closed(const World& w, u32 ti) {
    const Tile& t = w.map.tile_at(ti);
    if (t.track == 0) return false;
    for (int p = 0; p < kPieceCount; ++p)
        if ((t.track & (1u << p)) != 0 && w.res.blocker(make_ref(ti, kLayerSurface, static_cast<Piece>(p), 0)) != kNoId) return true;
    return false;
}

i64 value_of(const World& w, const RoadVehicle& v) {
    if (!v.ever_left) return v.price_paid;
    return v.price_paid * max_of<i64>(100, 1000 - 900 * min_of(train_life_permille(w, v), 1000) / 1000) / 1000;
}

const VehicleType* type_of(const World& w, const RoadVehicle& v) {
    return v.vehicles.empty() || v.vehicles[0] >= w.content->vehicles.size() ? nullptr : &w.content->vehicles[v.vehicles[0]];
}

// ---- Stations ---------------------------------------------------------------------

// The distance in tiles (Chebyshev) from a tile to a station's platforms and parts.
i32 station_distance(const World& w, const Station& st, i32 x, i32 y) {
    i32 best = 1 << 30;
    for (const u32 ti : st.tiles) best = min_of(best, max_of(abs_of(w.map.tile_x(ti) - x), abs_of(w.map.tile_y(ti) - y)));
    for (const StationPart& p : st.parts) {
        const i32 dx = x < p.x0 ? p.x0 - x : (x >= p.x0 + p.w ? x - (p.x0 + p.w - 1) : 0);
        const i32 dy = y < p.y0 ? p.y0 - y : (y >= p.y0 + p.h ? y - (p.y0 + p.h - 1) : 0);
        best = min_of(best, max_of(dx, dy));
    }
    return best;
}

// Which station a new part at (x, y) joins: kNoId for a new one. False when the named one cannot be joined.
bool choose_station(const World& w, u8 company, i32 x, i32 y, i32 arg, u32& out) {
    out = kNoId;
    if (arg == -2) return true;
    if (arg >= 0) {
        const Station* st = w.stations.get(static_cast<u32>(arg));
        if (st == nullptr || st->owner != company || station_distance(w, *st, x, y) > kStationJoinFarTiles) return false;
        out = static_cast<u32>(arg);
        return true;
    }
    i32 best = kStationJoinTiles + 1;
    for (u32 i = 0; i < w.stations.slot_count(); ++i) {
        if (!w.stations.alive_at(i) || w.stations.at(i).owner != company) continue;
        const i32 d = station_distance(w, w.stations.at(i), x, y);
        if (d < best) {
            best = d;
            out = w.stations.id_at(i);
        }
    }
    return true;
}

std::string numbered(const std::string& base, u32 n) {
    std::string digits;
    do {
        digits.insert(digits.begin(), static_cast<char>('0' + n % 10));
        n /= 10;
    } while (n != 0);
    return base + digits;
}

u32 new_station(World& w, u8 company, u32 ti) {
    Station st;
    st.owner = company;
    st.ref_tile = ti;
    st.town = town_nearest(w, w.map.tile_x(ti), w.map.tile_y(ti));
    for (StationCargo& sc : st.cargo) sc.rating = tier_rating_start(w);
    u32 same_town = 0;
    for (u32 i = 0; i < w.stations.slot_count(); ++i)
        if (w.stations.alive_at(i) && w.stations.at(i).town == st.town && st.town != kNoId) ++same_town;
    const Town* town = w.towns.get(st.town);
    const u32 id = w.stations.create(st);
    Station* made = w.stations.get(id);
    if (town != nullptr) made->name = same_town == 0 ? town->name : numbered(town->name + " ", same_town + 1);
    else made->name = numbered("Station ", pool_index(id) + 1);
    return id;
}

// ---- Building ---------------------------------------------------------------------

i64 scaled(const World& w, i64 v) { return tier_price(w, v); }

void finish(const World& w, const Command& c, Plan& plan) {
    if (c.company >= kMaxCompanies) { // the road authority: no money asked
        plan.available = static_cast<i64>(1) << 60;
        return;
    }
    const Company& co = w.companies[c.company];
    plan.available = co.unlimited ? (static_cast<i64>(1) << 60) : co.money;
    if (!co.unlimited && plan.cost > co.money)
        problem(plan, Err::NotEnoughMoney, -1, -1, -1, static_cast<i32>(min_of<i64>(plan.cost, 0x7FFFFFFF)), static_cast<i32>(clamp_of<i64>(co.money, 0, 0x7FFFFFFF)));
}

void book(World& w, u8 company, i64 cost, i64 Books::*column) {
    if (company >= kMaxCompanies) return; // the road authority
    Company& co = w.companies[company];
    if (co.unlimited) return;
    co.money -= cost;
    co.month.*column += cost;
    co.total.*column += cost;
}

// May a road tile hold these arms (with what is on it)? Err::Ok when it may.
Err road_fits(const World& w, i32 x, i32 y, u16 road, i32& n1, i32& n2) {
    const Map& m = w.map;
    const Tile& t = m.tile(x, y);
    n1 = n2 = 0;
    if ((t.flags & kTileRoadDeck) != 0 && road_edges(road) != road_edges(t.road)) return Err::RoadJunction; // nothing joins a bridge but at its ends
    if (t.ground == static_cast<u8>(Ground::Water)) return Err::WaterInTheWay;
    if ((t.flags & kTilePylon) != 0) {
        if (!road_takes_pylon(road)) return Err::ObjectInTheWay;
    } else if ((t.flags & kTileBlocked) != 0) {
        return Err::ObjectInTheWay;
    }
    if (t.depot != 0) return Err::ObjectInTheWay;
    if (t.station != 0) {
        const StationPart* p = part_at(w, m.tile_index(x, y));
        if (p == nullptr || !part_is_drive_through(p->kind)) return Err::StationInTheWay;
        if (road_edges(road) != road_edges(t.road)) return Err::RoadJunction;
    }
    if (!road_crossing_ok(m, x, y, road)) return Err::TrackInTheWay; // only straight across plain track: a level crossing
    if (t.track == 0 && t.formation != kFormNone) return Err::TrackInTheWay;
    const i32 climb = m.tile_high(x, y) - m.tile_low(x, y);
    if (climb > kMaxClimbM) {
        n1 = kMaxClimbM;
        n2 = climb;
        return Err::TooSteep;
    }
    return Err::Ok;
}

struct TileChange {
    u32 index = 0;
    Tile after;
};

// Hedges, walls, gates and props lying within `margin` mm of a tile built on go too (an edge object sits
// on a tile's boundary, often counted to the neighbour), so nothing runs across a road or a yard.
void clear_margin(World& w, const std::vector<u32>& tiles, i32 margin, UndoRecord& rec, i32 crown_mm = -1) {
    if (tiles.empty()) return;
    Map& m = w.map;
    std::vector<u32> sorted = tiles;
    std::sort(sorted.begin(), sorted.end());
    for (u32 i = 0; i < m.objects.slot_count(); ++i) {
        if (!m.objects.alive_at(i)) continue;
        const MapObject& o = m.objects.at(i);
        const ObjectType& type = w.content->objects[o.type];
        if ((type.flags & (kObjBlocks | kObjOnWater)) != 0) continue;
        bool close_by = false;
        for (i32 dy = -1; dy <= 1 && !close_by; ++dy)
            for (i32 dx = -1; dx <= 1 && !close_by; ++dx) {
                const i32 tx = (o.x_mm + dx * margin) / kTileMm, ty = (o.y_mm + dy * margin) / kTileMm;
                close_by = m.has_tile(tx, ty) && std::binary_search(sorted.begin(), sorted.end(), m.tile_index(tx, ty));
            }
        if (!close_by && crown_mm >= 0 && type.radius_dm > 0) { // a tree or bush whose crown would reach over the building
            for (const u32 ti : sorted) {
                const i64 x0 = static_cast<i64>(m.tile_x(ti)) * kTileMm, y0 = static_cast<i64>(m.tile_y(ti)) * kTileMm;
                const i64 ddx = o.x_mm < x0 ? x0 - o.x_mm : (o.x_mm > x0 + kTileMm ? o.x_mm - x0 - kTileMm : 0);
                const i64 ddy = o.y_mm < y0 ? y0 - o.y_mm : (o.y_mm > y0 + kTileMm ? o.y_mm - y0 - kTileMm : 0);
                const i64 reach = static_cast<i64>(type.radius_dm) * 100 + crown_mm;
                if (ddx * ddx + ddy * ddy <= reach * reach) {
                    close_by = true;
                    break;
                }
            }
        }
        if (!close_by) continue;
        UndoObject gone;
        gone.id = m.objects.id_at(i);
        gone.object = o;
        rec.objects.push_back(gone);
        m.objects.destroy(m.objects.id_at(i));
    }
}

void apply_changes(World& w, const std::vector<TileChange>& ch, const Command& c, i64 cost, bool clear, u32 made_station, u32 made_depot) {
    UndoRecord rec;
    std::vector<u32> cleared;
    std::vector<u32> yards;
    for (const TileChange& tc : ch) {
        UndoTile ut;
        ut.index = tc.index;
        ut.before = w.map.tile_at(tc.index);
        Tile after = tc.after;
        if (clear && ut.before.road == 0) {
            cleared.push_back(tc.index);
            // No crop under a road or a yard: grass under a road (its verges), gravel in a bay's or depot's yard.
            const u8 g = after.ground;
            if (g >= static_cast<u8>(Ground::FieldCereal) && g <= static_cast<u8>(Ground::FieldPloughed))
                after.ground = static_cast<u8>(after.road != 0 ? Ground::Grass : Ground::Gravel);
            if (after.road == 0) yards.push_back(tc.index);
        }
        w.map.tile_at(tc.index) = after;
        ut.after = after;
        rec.tiles.push_back(ut);
    }
    if (clear) {
        build_clear_loose(w, cleared, &rec);
        clear_margin(w, cleared, 1000, rec);          // a road: what lies on its tiles' edges
        clear_margin(w, yards, kTileMm, rec, 3000);   // a bay or a depot: a tile round its yard, and any crown within 3 m of it
    }
    for (UndoTile& ut : rec.tiles) ut.after = w.map.tile_at(ut.index);
    rec.station = made_station;
    rec.depot = made_depot;
    book(w, c.company, cost, &Books::construction);
    if (c.company < kMaxCompanies) build_keep_undo(w, rec, c, cost);
    ++w.land_revision;
    ++w.track_revision;
    world_event(w, EventType::LandChanged, 0, 0);
    road_vehicles_on_road_change(w);
}

// The tiles within kCorridorMm of the centre line of a motorway's pieces (the items' pairs of arms), sorted.
void motorway_corridor_of(const Map& m, const std::vector<RoadItem>& items, std::vector<u32>& out) {
    out.clear();
    const i64 r = kCorridorMm;
    for (const RoadItem& it : items) {
        for (int p = 0; p < kPieceCount; ++p) {
            if ((it.arms & (1u << kPieceEndA[p])) == 0 || (it.arms & (1u << kPieceEndB[p])) == 0) continue;
            const i64 ax = static_cast<i64>(it.x) * kTileMm + kEdgeHx[kPieceEndA[p]] * kHalfTileMm, ay = static_cast<i64>(it.y) * kTileMm + kEdgeHy[kPieceEndA[p]] * kHalfTileMm;
            const i64 bx = static_cast<i64>(it.x) * kTileMm + kEdgeHx[kPieceEndB[p]] * kHalfTileMm, by = static_cast<i64>(it.y) * kTileMm + kEdgeHy[kPieceEndB[p]] * kHalfTileMm;
            const i64 dx = bx - ax, dy = by - ay, l2 = dx * dx + dy * dy;
            for (i32 y = it.y - 3; y <= it.y + 3; ++y)
                for (i32 x = it.x - 3; x <= it.x + 3; ++x) {
                    if (!m.has_tile(x, y)) continue;
                    const i64 cx = static_cast<i64>(x) * kTileMm + kHalfTileMm, cy = static_cast<i64>(y) * kTileMm + kHalfTileMm;
                    const i64 t = ((cx - ax) * dx + (cy - ay) * dy);
                    if (t < 0 || t > l2) continue; // beside the piece, not beyond its ends (a road going on from a motorway's end is not in its way)
                    const i64 px = ax + dx * t / l2, py = ay + dy * t / l2;
                    if ((cx - px) * (cx - px) + (cy - py) * (cy - py) <= r * r) out.push_back(m.tile_index(x, y));
                }
        }
    }
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
}

// The plan's named parts in route order and its side profile, one point a node (docs/core/api.md 25, as the track
// drag's): Ground runs, a Crossing per level crossing, a Bridge per bridge. Only for commands that carry their route.
void road_plan_parts(const World& w, const Command& c, std::size_t n_items, const std::vector<RoadBridge>& bridges, const std::vector<i32>& bridge_first, Plan& plan) {
    const Map& m = w.map;
    tool::RoadRoute rr;
    if (!road_route_of(c, rr) || rr.heads.empty()) return;
    std::vector<std::pair<u32, i32>> at_tile; // tile -> plan item, for the ground items
    for (std::size_t i = 0; i < n_items && i < plan.items.size(); ++i)
        if (m.has_tile(plan.items[i].x, plan.items[i].y)) at_tile.push_back({m.tile_index(plan.items[i].x, plan.items[i].y), static_cast<i32>(i)});
    std::sort(at_tile.begin(), at_tile.end());
    std::vector<u8> bad(plan.items.size(), 0);
    for (const PlanProblem& pr : plan.problems)
        if (pr.item >= 0 && static_cast<std::size_t>(pr.item) < bad.size()) bad[static_cast<std::size_t>(pr.item)] = 1;
    // which bridge each piece is on, and its plan item
    i32 hx = rr.hx, hy = rr.hy, dist = 0;
    i32 on_bridge = -1, bridge_piece = 0, prev_item = -1;
    const auto push_point = [&](i32 x, i32 y, u8 layer, i32 road_mm, bool is_bad) {
        ProfilePoint pt;
        pt.dist_mm = dist;
        const i32 cx0 = (x & 1) != 0 ? (x - 1) / 2 : x / 2, cy0 = (x & 1) != 0 ? y / 2 : (y - 1) / 2;
        const i32 cx1 = (x & 1) != 0 ? cx0 + 1 : cx0, cy1 = (x & 1) != 0 ? cy0 : cy0 + 1;
        if (m.has_corner(cx0, cy0) && m.has_corner(cx1, cy1)) pt.ground_mm = (m.corner(cx0, cy0) + m.corner(cx1, cy1)) * 500;
        pt.track_mm = road_mm == INT32_MIN ? pt.ground_mm : road_mm;
        pt.layer = layer;
        pt.bad = is_bad;
        plan.profile.push_back(pt);
    };
    push_point(hx, hy, kLayerSurface, INT32_MIN, false);
    for (std::size_t i = 0; i < rr.heads.size(); ++i) {
        const u8 h = rr.heads[i];
        const i32 nx = hx + kHeadingHx[h], ny = hy + kHeadingHy[h];
        const i32 tx = (hx + nx) / 4, ty = (hy + ny) / 4;
        const i32 len = (h & 1) != 0 ? kDiagonalMm : kStraightMm;
        if (on_bridge < 0)
            for (std::size_t j = 0; j < bridges.size(); ++j)
                if (bridges[j].hx == hx && bridges[j].hy == hy && bridges[j].heading == h) {
                    on_bridge = static_cast<i32>(j);
                    bridge_piece = 0;
                }
        PartKind kind = PartKind::Ground;
        i32 item = -1;
        if (on_bridge >= 0) {
            kind = PartKind::Bridge;
            item = bridge_first[static_cast<std::size_t>(on_bridge)] < 0 ? -1 : bridge_first[static_cast<std::size_t>(on_bridge)] + bridge_piece;
            if (item >= static_cast<i32>(plan.items.size())) item = -1;
        } else if (m.has_tile(tx, ty)) {
            const auto it = std::lower_bound(at_tile.begin(), at_tile.end(), std::pair<u32, i32>{m.tile_index(tx, ty), -1});
            if (it != at_tile.end() && it->first == m.tile_index(tx, ty)) item = it->second;
            if (m.tile(tx, ty).track != 0) kind = PartKind::Crossing;
        }
        const bool is_bad = item >= 0 && static_cast<std::size_t>(item) < bad.size() && bad[static_cast<std::size_t>(item)] != 0;
        PlanPart* last = plan.parts.empty() ? nullptr : &plan.parts.back();
        const bool same = last != nullptr && last->kind == kind && kind != PartKind::Crossing &&
                          (kind != PartKind::Bridge || (bridge_piece != 0));
        if (!same) {
            PlanPart p;
            p.kind = kind;
            p.first_item = p.last_item = item;
            if (kind == PartKind::Bridge) {
                const RoadBridge& b = bridges[static_cast<std::size_t>(on_bridge)];
                p.bridge_kind = b.kind == 0xFF ? 0 : b.kind;
                p.why = Err::WaterInTheWay;
                i32 lowest = b.top_mm;
                for (i32 q = 0; q < b.pieces; ++q) {
                    i32 ax = 0, ay = 0;
                    road_bridge_node(b, q, ax, ay);
                    const i32 qx = (2 * ax + kHeadingHx[b.heading]) / 4, qy = (2 * ay + kHeadingHy[b.heading]) / 4;
                    if (!m.has_tile(qx, qy)) continue;
                    const Tile& t = m.tile(qx, qy);
                    lowest = min_of(lowest, m.tile_low(qx, qy) * 1000);
                    if (t.track != 0) p.why = Err::TrackInTheWay;
                    else if (t.road != 0 && p.why != Err::TrackInTheWay) p.why = Err::RoadInTheWay;
                }
                p.extent_m = (b.top_mm - lowest) / 1000;
            }
            plan.parts.push_back(p);
            last = &plan.parts.back();
        }
        if (!same) prev_item = -1;
        if (item >= 0 && item != prev_item) {
            if (last->first_item < 0) last->first_item = item;
            last->first_item = min_of(last->first_item, item);
            last->last_item = max_of(last->last_item, item);
            ++last->tiles;
            last->cost += plan.items[static_cast<std::size_t>(item)].cost;
        }
        prev_item = item;
        last->length_m += len / 1000;
        last->bad = last->bad || is_bad;
        dist += len;
        i32 road_mm = INT32_MIN;
        u8 layer = kLayerSurface;
        if (on_bridge >= 0) {
            const RoadBridge& b = bridges[static_cast<std::size_t>(on_bridge)];
            ++bridge_piece;
            road_mm = road_bridge_z_mm(b, bridge_piece * len);
            layer = kLayerBridge;
            if (bridge_piece >= b.pieces) on_bridge = -1;
        }
        push_point(nx, ny, layer, road_mm, is_bad);
        hx = nx;
        hy = ny;
    }
}

// Set while an interchange lays its slip roads: its one fixed layout is the rule there (docs/mechanics/14 section 9).
thread_local bool g_road_layout_exempt = false;

void plan_build_road(World& w, const Command& c, bool exec, Plan& plan) {
    const Map& m = w.map;
    std::vector<RoadItem> items;
    road_items_of(c, items);
    const i32 cls = c.a[0];
    if (cls < kRoadLane || cls > kRoadMotorway || c.a[1] > kSurfaceMarked) {
        problem(plan, Err::BadArgument, -1, -1);
        return;
    }
    const bool motorway = cls == kRoadMotorway;
    if (w.cal.year < road_class_year(cls)) {
        problem(plan, Err::NotOnSale, items.empty() ? -1 : items[0].x, items.empty() ? -1 : items[0].y, -1, road_class_year(cls));
        return;
    }
    const u8 surface = c.a[1] < 0 ? road_era_surface(cls, w.cal.year) : static_cast<u8>(motorway ? min_of(c.a[1], 3) : c.a[1]);
    std::vector<TileChange> ch;
    // Each run of decks: its level is the banks' (the items just before and after, a straight line on).
    std::vector<i32> deck_levels(items.size(), -1000);
    for (std::size_t i = 0; i < items.size(); ++i) {
        if (!items[i].deck) continue;
        std::size_t j = i;
        while (j + 1 < items.size() && items[j + 1].deck) ++j;
        if (i > 0 && j + 1 < items.size() && m.has_tile(items[i - 1].x, items[i - 1].y) && m.has_tile(items[j + 1].x, items[j + 1].y)) {
            const i32 dx = items[i].x - items[i - 1].x, dy = items[i].y - items[i - 1].y;
            bool straight = abs_of(dx) + abs_of(dy) == 1;
            for (std::size_t k = i; k <= j + 1 && straight; ++k) straight = items[k].x - items[k - 1].x == dx && items[k].y - items[k - 1].y == dy;
            int e = 0;
            while (e < 3 && !(kEdgeDx[e] == dx && kEdgeDy[e] == dy)) ++e;
            i32 la = 0, lb = 0;
            if (straight && j - i + 1 <= static_cast<std::size_t>(kRoadBridgeMaxTiles) && m.edge_level(items[i - 1].x, items[i - 1].y, static_cast<Edge>(e), la) &&
                m.edge_level(items[j + 1].x, items[j + 1].y, static_cast<Edge>((e + 2) & 3), lb) && la == lb)
                for (std::size_t k = i; k <= j; ++k) deck_levels[k] = la;
        }
        i = j;
    }
    for (const RoadItem& it : items) {
        PlanItem pi;
        pi.what = PlanWhat::Road;
        pi.x = it.x;
        pi.y = it.y;
        const i32 at = static_cast<i32>(plan.items.size());
        if (!m.has_tile(it.x, it.y)) {
            plan.items.push_back(pi);
            problem(plan, Err::OutOfMap, it.x, it.y, at);
            continue;
        }
        const Tile& t = m.tile(it.x, it.y);
        if (it.deck) { // a bridge deck (docs/core/api.md 20.5)
            pi.layer = kLayerBridge;
            const i32 level = deck_levels[static_cast<std::size_t>(at)];
            pi.level = static_cast<i8>(level);
            pi.piece = it.arms;
            plan.items.push_back(pi);
            if (level <= -1000) {
                problem(plan, Err::BridgeNeedsStraight, it.x, it.y, at); // banks at one level either side of a straight run
                continue;
            }
            if (it.arms != 5 && it.arms != 10) {
                problem(plan, Err::NotStraight, it.x, it.y, at);
                continue;
            }
            if (t.road != 0 || t.track != 0 || t.station != 0 || t.depot != 0 || t.bridge != kAxisNone || (t.flags & kTileBlocked) != 0) {
                problem(plan, t.road != 0 ? Err::AlreadyBuilt : Err::ObjectInTheWay, it.x, it.y, at);
                continue;
            }
            // (A road deck needs a metre over the water, not a railway's two: fit it as one a metre higher.)
            const rules::Fit fit = rules::fit_deck(m, *w.content, it.x, it.y, level + 1, -1);
            if (fit.err != Err::Ok) {
                problem(plan, fit.err, it.x, it.y, at, fit.n1, fit.n2);
                continue;
            }
            const i64 cost = 2 * kPriceArm[cls] + fit.price;
            plan.items[static_cast<std::size_t>(at)].cost = static_cast<i32>(scaled(w, cost));
            plan.items[static_cast<std::size_t>(at)].bridge_kind = static_cast<u8>(fit.kind);
            plan.cost_bridge += plan.items[static_cast<std::size_t>(at)].cost;
            TileChange tc;
            tc.index = m.tile_index(it.x, it.y);
            tc.after = t;
            tc.after.road = make_road(cls, it.arms, surface);
            tc.after.flags = static_cast<u8>(t.flags | kTileRoadDeck);
            tc.after.bridge_level = static_cast<i8>(level);
            tc.after.bridge_kind = static_cast<u8>(fit.kind);
            tc.after.owner = c.company;
            ch.push_back(tc);
            continue;
        }
        if (road_is_motorway(t.road) && !motorway) { // a motorway or its corridor: only a bridge crosses it
            plan.items.push_back(pi);
            problem(plan, Err::MotorwayInTheWay, it.x, it.y, at);
            continue;
        }
        if (motorway) { // a tile of a motorway's centre line (docs/core/api.md 24.6)
            const u8 had = road_is_corridor(t.road) ? static_cast<u8>(0) : road_edges(t.road);
            const u8 arms = static_cast<u8>(had | it.arms);
            pi.piece = it.arms;
            pi.level = static_cast<i8>(m.tile_low(it.x, it.y));
            const bool same = road_is_motorway(t.road) && had == it.arms;
            pi.cost = same && road_surface(t.road) >= surface ? 0 : static_cast<i32>(scaled(w, kPriceMotorwayTile * (surface + 1)));
            if (pi.cost == 0) pi.action = PlanAction::Keep;
            plan.items.push_back(pi);
            plan.cost_track += pi.cost;
            if (road_arm_count(arms) != 2 || (had != 0 && had != it.arms)) { // no junctions on the level: an ordinary road joins at an interchange
                problem(plan, Err::MotorwayJunction, it.x, it.y, at);
                continue;
            }
            i32 n1 = 0, n2 = 0;
            const Err e = road_fits(w, it.x, it.y, make_road(kRoadMotorway, arms, surface), n1, n2);
            if (e != Err::Ok) {
                problem(plan, e, it.x, it.y, at, n1, n2);
                continue;
            }
            if (pi.cost == 0) continue;
            TileChange tc;
            tc.index = m.tile_index(it.x, it.y);
            tc.after = t;
            tc.after.road = make_road(kRoadMotorway, arms, max_of<u8>(road_is_motorway(t.road) ? road_surface(t.road) : 0, surface));
            tc.after.owner = c.company;
            tc.after.forest_type = 0;
            tc.after.forest_density = 0;
            ch.push_back(tc);
            continue;
        }
        const u8 has = road_edges(t.road);
        const u8 adds = static_cast<u8>(it.arms & ~has);
        pi.piece = adds != 0 ? adds : it.arms;
        pi.level = static_cast<i8>(m.tile_low(it.x, it.y));
        if (adds == 0) {
            // A better road over one that is there: its class raised (lanes and streets to a main road), for the difference.
            if (cls > road_class(t.road) && (t.flags & kTileRoadDeck) == 0) {
                const i64 diff = arm_count(has) * (kPriceArm[cls] - kPriceArm[road_class(t.road)]);
                pi.cost = static_cast<i32>(scaled(w, diff));
                pi.piece = has;
                plan.items.push_back(pi);
                plan.cost_track += pi.cost;
                TileChange tc;
                tc.index = m.tile_index(it.x, it.y);
                tc.after = t;
                tc.after.road = make_road(cls, has, max_of<u8>(road_surface(t.road), surface));
                ch.push_back(tc);
                continue;
            }
            pi.action = PlanAction::Keep;
            plan.items.push_back(pi);
            continue;
        }
        const u8 old_cls = road_class(t.road);
        const u16 road = make_road(max_of<i32>(old_cls, cls), has | adds, t.road != 0 ? max_of<u8>(road_surface(t.road), surface) : surface);
        i64 cost = arm_count(adds) * kPriceArm[cls];
        if (t.track != 0 && t.road == 0) cost += kPriceCrossing;
        pi.cost = static_cast<i32>(scaled(w, cost));
        plan.items.push_back(pi);
        plan.cost_track += pi.cost;
        i32 n1 = 0, n2 = 0;
        const Err e = road_fits(w, it.x, it.y, road, n1, n2);
        if (e != Err::Ok) {
            problem(plan, e, it.x, it.y, at, n1, n2);
            continue;
        }
        // An arm must lead somewhere it may: onto the map, and not into a building.
        for (u8 k = 0; k < 4; ++k) {
            if ((adds & (1u << k)) == 0) continue;
            const i32 nx = it.x + kEdgeDx[k];
            const i32 ny = it.y + kEdgeDy[k];
            if (!m.has_tile(nx, ny)) problem(plan, Err::OutOfMap, it.x, it.y, at);
        }
        TileChange tc;
        tc.index = m.tile_index(it.x, it.y);
        tc.after = t;
        tc.after.road = road;
        if (t.road == 0 && t.track == 0) tc.after.owner = c.company;
        tc.after.forest_type = 0;
        tc.after.forest_density = 0;
        ch.push_back(tc);
    }
    // The layout rules (docs/mechanics/14 section 9): no paved squares, junctions apart, a junction's arms straight on
    // for a tile. A player's road only (the map maker and the road authority tidy their own); a break that was there
    // before stays allowed, so old maps can still be built on beside it.
    if (!motorway && c.company < kMaxCompanies && !w.defer_yards && !g_road_layout_exempt && !ch.empty()) {
        std::vector<std::pair<u32, u16>> after;
        after.reserve(ch.size());
        for (const TileChange& tc : ch) after.emplace_back(tc.index, tc.after.road);
        std::sort(after.begin(), after.end());
        const auto road_after = [&](i32 qx, i32 qy) -> u16 {
            if (!m.has_tile(qx, qy)) return 0;
            const u32 qi = m.tile_index(qx, qy);
            const auto it = std::lower_bound(after.begin(), after.end(), std::make_pair(qi, static_cast<u16>(0)));
            return it != after.end() && it->first == qi ? it->second : m.tile_at(qi).road;
        };
        const auto road_before = [&](i32 qx, i32 qy) -> u16 { return m.has_tile(qx, qy) ? m.tile(qx, qy).road : static_cast<u16>(0); };
        for (const TileChange& tc : ch) {
            const i32 x = m.tile_x(tc.index), y = m.tile_y(tc.index);
            const RoadLayout l = road_layout_at(road_after, x, y);
            if (l == RoadLayout::Ok || road_layout_at(road_before, x, y) != RoadLayout::Ok) continue;
            i32 at = -1;
            for (std::size_t k = 0; k < plan.items.size(); ++k)
                if (plan.items[k].x == x && plan.items[k].y == y) at = static_cast<i32>(k);
            problem(plan, l == RoadLayout::Square ? Err::RoadSquare : (l == RoadLayout::JunctionsTouch ? Err::RoadJunctionsTouch : Err::RoadJunctionBend), x, y, at);
        }
    }
    // A motorway's corridor: the tiles within kCorridorMm of its centre line (docs/core/api.md 24.6).
    if (motorway) {
        std::vector<u32> path_tiles;
        for (const RoadItem& it : items)
            if (m.has_tile(it.x, it.y)) path_tiles.push_back(m.tile_index(it.x, it.y));
        std::sort(path_tiles.begin(), path_tiles.end());
        std::vector<u32> corridor;
        motorway_corridor_of(m, items, corridor);
        for (const u32 ti : corridor) {
            if (std::binary_search(path_tiles.begin(), path_tiles.end(), ti)) continue;
            const Tile& t = m.tile_at(ti);
            if (road_is_motorway(t.road)) continue; // already a motorway's
            if (t.ground == static_cast<u8>(Ground::Water) && t.road == 0) continue; // water beside it stays water (a river along it, a bank between bridges)
            const i32 x = m.tile_x(ti), y = m.tile_y(ti);
            Err e = Err::Ok;
            if (t.road != 0) e = Err::RoadInTheWay;
            else if (t.track != 0 || t.formation != kFormNone) e = Err::TrackInTheWay;
            else if (t.station != 0 || t.depot != 0 || (t.flags & (kTileBlocked | kTileRoadDeck)) != 0) e = Err::ObjectInTheWay;
            else if (t.ground == static_cast<u8>(Ground::Water)) e = Err::WaterInTheWay;
            if (e != Err::Ok) {
                problem(plan, e, x, y, -1);
                continue;
            }
            TileChange tc;
            tc.index = ti;
            tc.after = t;
            tc.after.road = make_road(kRoadMotorway, 0, surface);
            tc.after.owner = c.company;
            tc.after.forest_type = 0;
            tc.after.forest_density = 0;
            ch.push_back(tc);
        }
    }
    // Big curves laid with it (docs/core/api.md 24.2): each at least the class's least radius.
    std::vector<TrackCurve> curves;
    road_curves_of(c, curves);
    for (const TrackCurve& cv : curves) {
        std::vector<std::pair<i32, i32>> nodes;
        if (cv.radius_mm < road_curve_least_radius_mm(cls) || !road_curve_nodes(cv, nodes)) problem(plan, Err::CurveTooTight, cv.hx / 2, cv.hy / 2, -1, road_curve_least_radius_mm(cls) / 1000);
    }
    plan.curves = curves;
    // Bridges laid with it (docs/core/api.md 24.5): each piece's clearance over what lies under it, its look and price.
    std::vector<RoadBridge> bridges;
    road_bridges_of(c, bridges);
    std::vector<i32> bridge_first(bridges.size(), -1); // each bridge's first plan item (-1: refused before it had any)
    for (std::size_t bj = 0; bj < bridges.size(); ++bj) {
        RoadBridge& b = bridges[bj];
        b.road = make_road(cls, 0, surface);
        b.owner = c.company;
        i32 ex = 0, ey = 0;
        road_bridge_node(b, b.pieces, ex, ey);
        if (b.pieces < 2 || b.pieces > kRoadBridgeMaxPieces || ((b.hx ^ b.hy) & 1) == 0 || !m.has_tile(b.hx / 2, b.hy / 2) || !m.has_tile(ex / 2, ey / 2) ||
            road_bridge_from(m, b.hx, b.hy, b.heading) >= 0) {
            problem(plan, Err::BadArgument, b.hx / 2, b.hy / 2);
            continue;
        }
        const i32 step = (b.heading & 1) != 0 ? kDiagonalMm : kStraightMm;
        bridge_first[bj] = static_cast<i32>(plan.items.size());
        i32 kind = -1;
        i64 kind_price = 0;
        i32 tallest = 0;
        for (i32 k = 0; k < b.pieces; ++k) {
            i32 x0 = 0, y0 = 0;
            road_bridge_node(b, k, x0, y0);
            const i32 tx = (2 * x0 + kHeadingHx[b.heading]) / 4, ty = (2 * y0 + kHeadingHy[b.heading]) / 4;
            PlanItem pi;
            pi.what = PlanWhat::Road;
            pi.layer = kLayerBridge;
            pi.x = tx;
            pi.y = ty;
            const i32 at = static_cast<i32>(plan.items.size());
            if (!m.has_tile(tx, ty)) {
                plan.items.push_back(pi);
                problem(plan, Err::OutOfMap, tx, ty, at);
                continue;
            }
            const Tile& t = m.tile(tx, ty);
            const i32 z = road_bridge_z_mm(b, k * step + step / 2);
            pi.level = static_cast<i8>(z / 1000);
            const i32 top = m.tile_high(tx, ty) * 1000, low = m.tile_low(tx, ty) * 1000;
            Err e = Err::Ok;
            i32 n1 = 0, n2 = 0;
            const i32 clear = t.track != 0 || t.formation != kFormNone ? kRoadClearTrackMm : (t.road != 0 ? kRoadClearRoadMm : 0);
            if ((t.flags & (kTileBlocked | kTilePylon)) != 0 || t.station != 0 || t.depot != 0) e = Err::ObjectInTheWay;
            else if (t.ground == static_cast<u8>(Ground::Water) && z < t.water_level * 1000 + kRoadClearWaterMm) e = Err::NoClearance, n1 = z / 1000 - t.water_level, n2 = kRoadClearWaterMm / 1000;
            else if (clear > 0 && z - top < clear) e = Err::NoClearance, n1 = (z - top) / 1000, n2 = clear / 1000;
            else if (z < low) e = Err::GroundTooHigh, n1 = (low - z) / 1000;
            const i32 pier = max_of(1, (z - low) / 1000);
            tallest = max_of(tallest, pier);
            i64 price = 0;
            for (std::size_t q = 0; q < w.content->bridges.size(); ++q) {
                const BridgeKind& bk = w.content->bridges[q];
                if (pier > bk.max_height) continue;
                i64 pr = bk.price_tile + static_cast<i64>(bk.price_level) * pier;
                if (t.ground == static_cast<u8>(Ground::Water)) pr = pr * balance::kWaterFactorPercent / 100;
                if (price == 0 || pr < price) price = pr;
            }
            if (price == 0 && e == Err::Ok) e = Err::BridgeTooHigh, n1 = pier;
            pi.cost = static_cast<i32>(scaled(w, (price + 2 * kPriceArm[cls]) * step / kStraightMm));
            plan.items.push_back(pi);
            plan.cost_bridge += pi.cost;
            if (e != Err::Ok) problem(plan, e, tx, ty, at, n1, n2);
        }
        // its look: the cheapest kind that stands its tallest pier
        for (std::size_t q = 0; q < w.content->bridges.size(); ++q) {
            const BridgeKind& bk = w.content->bridges[q];
            if (tallest > bk.max_height) continue;
            const i64 pr = bk.price_tile + static_cast<i64>(bk.price_level) * tallest;
            if (kind < 0 || pr < kind_price) kind = static_cast<i32>(q), kind_price = pr;
        }
        if (b.kind == 0xFF) b.kind = static_cast<u8>(max_of(kind, 0));
    }
    plan.cost = plan.cost_track + plan.cost_bridge;
    road_plan_parts(w, c, items.size(), bridges, bridge_first, plan);
    finish(w, c, plan);
    if (exec && plan.ok() && (!ch.empty() || !bridges.empty())) {
        for (const TrackCurve& cv : curves) { // (they apply as the tiles change: apply_changes rebuilds them)
            // In place where one is there already: a vehicle's step names its curve by index (night 5: an erase moved
            // every later curve down one, and vehicles were drawn on another curve far away, in a field).
            std::vector<TrackCurve>& v = w.map.road_curves;
            bool replaced = false;
            for (TrackCurve& o : v)
                if (o.hx == cv.hx && o.hy == cv.hy) {
                    if (!replaced) o = cv;
                    else o.radius_mm = 0; // (a second record at the corner: kept as a hole, its index unmoved)
                    replaced = true;
                }
            if (!replaced) v.push_back(cv);
        }
        for (const RoadBridge& b : bridges) w.map.road_bridges.push_back(b);
        if (!bridges.empty()) w.map.rebuild_road_bridges();
        apply_changes(w, ch, c, plan.cost, true, kNoId, kNoId);
    }
}

bool vehicle_on_tile(const World& w, u32 ti) {
    for (u32 i = 0; i < w.road_vehicles.slot_count(); ++i) {
        if (!w.road_vehicles.alive_at(i)) continue;
        const RoadVehicle& v = w.road_vehicles.at(i);
        if (v.state == RoadState::InDepot) continue;
        i64 left = v.length_mm;
        for (u32 k = v.head_idx + 1; k-- > 0 && left > 0;) {
            if (v.path[k].tile == ti) return true;
            left -= k == v.head_idx ? v.head_off : v.path[k].len;
        }
    }
    return false;
}

void plan_remove_road(World& w, const Command& c, bool exec, Plan& plan) {
    const Map& m = w.map;
    std::vector<RoadItem> items;
    road_items_of(c, items);
    std::vector<RoadItem> motorway_gone; // motorway centre-line tiles losing arms
    std::vector<TileChange> ch;
    for (const RoadItem& it : items) {
        PlanItem pi;
        pi.what = PlanWhat::Road;
        pi.action = PlanAction::Remove;
        pi.x = it.x;
        pi.y = it.y;
        pi.piece = it.arms;
        const i32 at = static_cast<i32>(plan.items.size());
        if (!m.has_tile(it.x, it.y)) {
            plan.items.push_back(pi);
            problem(plan, Err::OutOfMap, it.x, it.y, at);
            continue;
        }
        const Tile& t = m.tile(it.x, it.y);
        const u8 takes = static_cast<u8>(it.arms & road_edges(t.road));
        pi.piece = takes;
        const i32 cls = road_class(t.road);
        pi.cost = -static_cast<i32>(scaled(w, arm_count(takes) * kPriceArm[cls] * kSalvagePercent / 100));
        plan.items.push_back(pi);
        plan.cost_track += pi.cost;
        if (takes == 0) {
            problem(plan, Err::NothingThere, it.x, it.y, at);
            continue;
        }
        if (t.owner != c.company) {
            problem(plan, Err::RoadNotOwned, it.x, it.y, at);
            continue;
        }
        if (t.station != 0) {
            problem(plan, Err::StationInTheWay, it.x, it.y, at);
            continue;
        }
        bool cuts_off = false; // an arm into a bay or a depot
        for (u8 k = 0; k < 4; ++k) {
            u32 nb = 0;
            if ((takes & (1u << k)) == 0 || !neighbour(m, m.tile_index(it.x, it.y), k, nb)) continue;
            const StationPart* p = part_at(w, nb);
            cuts_off = cuts_off || (p != nullptr && part_is_bay(p->kind) && p->rot == opposite_edge(static_cast<Edge>(k)));
            const Depot* d = road_depot_at(w, nb);
            cuts_off = cuts_off || (d != nullptr && d->entry == opposite_edge(static_cast<Edge>(k)));
        }
        if (cuts_off) {
            problem(plan, Err::NoRoadAccess, it.x, it.y, at);
            continue;
        }
        if (vehicle_on_tile(w, m.tile_index(it.x, it.y))) {
            problem(plan, Err::VehicleInTheWay, it.x, it.y, at);
            continue;
        }
        TileChange tc;
        tc.index = m.tile_index(it.x, it.y);
        tc.after = t;
        const u8 left = static_cast<u8>(road_edges(t.road) & ~takes);
        if ((t.flags & kTileRoadDeck) != 0) { // a bridge goes whole: every deck of it in this command, both arms
            bool whole = left == 0;
            for (u8 k = 0; k < 4 && whole; ++k) {
                if ((takes & (1u << k)) == 0) continue;
                const i32 nx = it.x + kEdgeDx[k], ny = it.y + kEdgeDy[k];
                if (!m.has_tile(nx, ny) || (m.tile(nx, ny).flags & kTileRoadDeck) == 0) continue;
                bool listed = false;
                for (const RoadItem& o : items) listed = listed || (o.x == nx && o.y == ny);
                whole = listed;
            }
            if (!whole) {
                problem(plan, Err::NotStraight, it.x, it.y, at); // take the whole bridge
                continue;
            }
            tc.after.flags = static_cast<u8>(t.flags & ~kTileRoadDeck);
            tc.after.bridge_level = 0;
            tc.after.bridge_kind = 0;
        }
        tc.after.road = left == 0 ? static_cast<u16>(0) : make_road(cls, left, road_surface(t.road));
        if (left == 0 && t.track == 0) tc.after.owner = 0xFF;
        ch.push_back(tc);
        if (road_is_motorway(t.road)) motorway_gone.push_back(RoadItem{it.x, it.y, takes, false});
    }
    // A motorway's corridor goes where no motorway is near any more (docs/core/api.md 24.6).
    if (!motorway_gone.empty()) {
        std::vector<u32> was;
        motorway_corridor_of(m, motorway_gone, was);
        // The motorway left round it (its centre-line tiles after this command).
        std::vector<RoadItem> left_items;
        std::vector<u32> round_tiles;
        for (const u32 ti : was)
            for (i32 dy = -3; dy <= 3; ++dy)
                for (i32 dx = -3; dx <= 3; ++dx)
                    if (m.has_tile(m.tile_x(ti) + dx, m.tile_y(ti) + dy)) round_tiles.push_back(m.tile_index(m.tile_x(ti) + dx, m.tile_y(ti) + dy));
        std::sort(round_tiles.begin(), round_tiles.end());
        round_tiles.erase(std::unique(round_tiles.begin(), round_tiles.end()), round_tiles.end());
        std::vector<std::pair<u32, u16>> after; // what this command leaves on the tiles it changes
        for (const TileChange& tc : ch) after.push_back({tc.index, tc.after.road});
        std::sort(after.begin(), after.end());
        for (const u32 k : round_tiles) {
            u16 road = m.tile_at(k).road;
            const auto it = std::lower_bound(after.begin(), after.end(), std::pair<u32, u16>{k, 0});
            if (it != after.end() && it->first == k) road = it->second;
            if (road_is_motorway(road) && road_edges(road) != 0) left_items.push_back(RoadItem{m.tile_x(k), m.tile_y(k), road_edges(road), false});
        }
        std::vector<u32> still;
        motorway_corridor_of(m, left_items, still);
        for (const u32 ti : was) {
            const Tile& t = m.tile_at(ti);
            if (!road_is_corridor(t.road) || std::binary_search(still.begin(), still.end(), ti)) continue;
            TileChange tc;
            tc.index = ti;
            tc.after = t;
            tc.after.road = 0;
            tc.after.owner = 0xFF;
            ch.push_back(tc);
        }
        // and a centre-line tile with no arms left that is still beside the motorway stays its corridor
        for (TileChange& tc : ch)
            if (tc.after.road == 0 && road_is_motorway(m.tile_at(tc.index).road) && road_edges(m.tile_at(tc.index).road) != 0 && std::binary_search(still.begin(), still.end(), tc.index))
                tc.after.road = make_road(kRoadMotorway, 0, road_surface(m.tile_at(tc.index).road));
    }
    plan.cost = plan.cost_track;
    finish(w, c, plan);
    if (exec && plan.ok() && !ch.empty()) apply_changes(w, ch, c, plan.cost, false, kNoId, kNoId);
}

// A bay or a depot: a free tile beside a road, opening onto it by edge `rot`.
bool off_road_fits(const World& w, Plan& plan, i32 x, i32 y, u8 rot, i32 item, u16& front_road) {
    const Map& m = w.map;
    if (!m.has_tile(x, y) || rot > 3) {
        problem(plan, Err::OutOfMap, x, y, item);
        return false;
    }
    const Tile& t = m.tile(x, y);
    Err e = Err::Ok;
    if (t.ground == static_cast<u8>(Ground::Water)) e = Err::WaterInTheWay;
    else if ((t.flags & kTileBlocked) != 0) e = Err::ObjectInTheWay;
    else if (t.road != 0) e = Err::RoadInTheWay;
    else if (t.track != 0 || t.formation != kFormNone || t.bridge != kAxisNone) e = Err::TrackInTheWay;
    else if (t.station != 0) e = Err::StationInTheWay;
    else if (t.depot != 0) e = Err::ObjectInTheWay;
    else if (m.tile_high(x, y) - m.tile_low(x, y) > balance::kFoundationMax) e = Err::NeedsFlatLand;
    if (e != Err::Ok) {
        problem(plan, e, x, y, item);
        return false;
    }
    const i32 fx = x + kEdgeDx[rot];
    const i32 fy = y + kEdgeDy[rot];
    if (!m.has_tile(fx, fy) || m.tile(fx, fy).road == 0) {
        problem(plan, Err::NoRoadAccess, x, y, item);
        return false;
    }
    const Tile& f = m.tile(fx, fy);
    front_road = static_cast<u16>(f.road | (1u << opposite_edge(static_cast<Edge>(rot))));
    if (front_road != f.road) {
        i32 n1 = 0, n2 = 0;
        const Err fe = road_fits(w, fx, fy, front_road, n1, n2);
        if (fe != Err::Ok) {
            problem(plan, fe == Err::RoadJunction ? Err::RoadJunction : Err::NoRoadAccess, fx, fy, item, n1, n2);
            return false;
        }
    }
    return true;
}

void plan_build_stop(World& w, const Command& c, bool exec, Plan& plan) {
    const Map& m = w.map;
    const i32 x = c.a[0];
    const i32 y = c.a[1];
    const i32 kind = c.a[2];
    PlanItem pi;
    pi.what = PlanWhat::RoadStop;
    pi.x = x;
    pi.y = y;
    pi.piece = static_cast<u8>(kind);
    plan.items.push_back(pi);
    if (kind < kPartBusStop || kind > kPartLorryBay) {
        problem(plan, Err::BadArgument, x, y, 0);
        return;
    }
    if (!m.has_tile(x, y)) {
        problem(plan, Err::OutOfMap, x, y, 0);
        return;
    }
    const Tile& t = m.tile(x, y);
    u8 rot = 0;
    u16 front_road = 0;
    i64 cost = 0;
    if (part_is_drive_through(static_cast<u8>(kind))) {
        const u8 e = road_edges(t.road);
        if (t.road == 0) problem(plan, Err::NotARoad, x, y, 0);
        else if (e != 5 && e != 10) problem(plan, Err::RoadJunction, x, y, 0);
        else if (t.track != 0) problem(plan, Err::TrackInTheWay, x, y, 0);
        else if (t.station != 0) problem(plan, Err::StationInTheWay, x, y, 0);
        else if ((t.flags & kTileBlocked) != 0 && (t.flags & kTilePylon) == 0) problem(plan, Err::ObjectInTheWay, x, y, 0);
        rot = e == 10 ? 1 : 0;
        cost = kPriceDriveThrough;
    } else {
        rot = static_cast<u8>(c.a[3] & 3);
        if (!off_road_fits(w, plan, x, y, rot, 0, front_road)) return;
        cost = kPriceBay + (front_road != m.tile(x + kEdgeDx[rot], y + kEdgeDy[rot]).road ? kPriceArm[kRoadStreet] : 0);
    }
    plan.items[0].level = static_cast<i8>(rot);
    plan.items[0].cost = static_cast<i32>(scaled(w, cost));
    plan.cost_track = plan.items[0].cost;
    plan.cost = plan.cost_track;
    u32 join = kNoId;
    if (!choose_station(w, c.company, x, y, c.a[4], join)) problem(plan, Err::NoSuchEntity, x, y, 0);
    plan.id = join;
    // What it would reach: houses and people within its reach, like a platform's plan.
    for (u32 ti = 0; ti < w.towns.slot_count(); ++ti) {
        if (!w.towns.alive_at(ti)) continue;
        for (const House& h : w.towns.at(ti).houses) {
            if (max_of(abs_of(m.tile_x(h.tile) - x), abs_of(m.tile_y(h.tile) - y)) > part_reach_tiles(static_cast<u8>(kind))) continue;
            const MapObject* o = m.objects.get(h.object);
            if (o == nullptr) continue;
            const ObjectType& type = w.content->objects[o->type];
            ++plan.info[0];
            plan.info[1] += h.population;
            plan.info[2] += type.accept_passengers;
            plan.info[3] += type.accept_mail;
        }
    }
    finish(w, c, plan);
    if (!exec || !plan.ok()) return;
    const u32 ti = m.tile_index(x, y);
    const bool fresh = join == kNoId;
    const u32 id = fresh ? new_station(w, c.company, ti) : join;
    Station* st = w.stations.get(id);
    StationPart part;
    part.kind = static_cast<u8>(kind);
    part.x0 = static_cast<i16>(x);
    part.y0 = static_cast<i16>(y);
    part.rot = rot;
    part.built_year = static_cast<i16>(w.cal.year);
    st->parts.push_back(part);
    if (st->tiles.empty() && st->parts.size() == 1) st->ref_tile = ti;
    std::vector<TileChange> ch;
    TileChange tc;
    tc.index = ti;
    tc.after = t;
    tc.after.station = static_cast<u16>(pool_index(id) + 1);
    if (!part_is_drive_through(static_cast<u8>(kind))) tc.after.owner = c.company;
    ch.push_back(tc);
    if (front_road != 0) {
        const u32 fi = m.tile_index(x + kEdgeDx[rot], y + kEdgeDy[rot]);
        TileChange f;
        f.index = fi;
        f.after = m.tile_at(fi);
        if (f.after.road != front_road) {
            f.after.road = front_road;
            ch.push_back(f);
        }
    }
    apply_changes(w, ch, c, plan.cost, !part_is_drive_through(static_cast<u8>(kind)), fresh ? id : kNoId, kNoId);
    station_update_acceptance(w, pool_index(id));
    ++w.meta_revision;
    plan.id = id;
}

void plan_remove_stop(World& w, const Command& c, bool exec, Plan& plan) {
    const Map& m = w.map;
    const i32 x = c.a[0];
    const i32 y = c.a[1];
    PlanItem pi;
    pi.what = PlanWhat::RoadStop;
    pi.action = PlanAction::Remove;
    pi.x = x;
    pi.y = y;
    plan.items.push_back(pi);
    if (!m.has_tile(x, y)) {
        problem(plan, Err::OutOfMap, x, y, 0);
        return;
    }
    const u32 ti = m.tile_index(x, y);
    u32 sid = kNoId;
    const StationPart* p = part_at(w, ti, &sid);
    if (p == nullptr || !part_is_road(p->kind)) {
        problem(plan, Err::NothingThere, x, y, 0);
        return;
    }
    Station* st = w.stations.get(sid);
    if (st->owner != c.company) {
        problem(plan, Err::NotOwner, x, y, 0);
        return;
    }
    plan.items[0].piece = p->kind;
    const i64 price = part_is_bay(p->kind) ? kPriceBay : kPriceDriveThrough;
    plan.items[0].cost = -static_cast<i32>(scaled(w, price * kSalvagePercent / 100));
    plan.cost_track = plan.items[0].cost;
    plan.cost = plan.cost_track;
    if (vehicle_on_tile(w, ti)) problem(plan, Err::VehicleInTheWay, x, y, 0);
    if (st->tiles.empty() && st->parts.size() == 1)
        for (u32 i = 0; i < w.lines.slot_count(); ++i) {
            if (!w.lines.alive_at(i)) continue;
            for (const LineStop& s : w.lines.at(i).stops)
                if (s.station == sid) {
                    problem(plan, Err::LineCallsHere, x, y, 0);
                    i = w.lines.slot_count();
                    break;
                }
        }
    finish(w, c, plan);
    if (!exec || !plan.ok()) return;
    for (std::size_t k = 0; k < st->parts.size(); ++k)
        if (st->parts[k].contains(x, y)) {
            st->parts.erase(st->parts.begin() + static_cast<std::ptrdiff_t>(k));
            break;
        }
    Tile& t = w.map.tile_at(ti);
    t.station = 0;
    if (t.road == 0 && t.track == 0) t.owner = 0xFF;
    book(w, c.company, plan.cost, &Books::construction);
    if (st->tiles.empty() && st->parts.empty()) w.stations.destroy(sid);
    else station_update_acceptance(w, w.map.tile_at(ti).station == 0 ? pool_index(sid) : pool_index(sid));
    ++w.land_revision;
    ++w.track_revision;
    ++w.meta_revision;
    world_event(w, EventType::LandChanged, 0, 0);
    road_vehicles_on_road_change(w);
}

void plan_build_depot(World& w, const Command& c, bool exec, Plan& plan) {
    const Map& m = w.map;
    const i32 x = c.a[0];
    const i32 y = c.a[1];
    const u8 rot = static_cast<u8>(c.a[2] & 3);
    PlanItem pi;
    pi.what = PlanWhat::RoadStop;
    pi.x = x;
    pi.y = y;
    pi.piece = 0;
    pi.level = static_cast<i8>(rot);
    plan.items.push_back(pi);
    u16 front_road = 0;
    if (!off_road_fits(w, plan, x, y, rot, 0, front_road)) return;
    const u32 fi = m.tile_index(x + kEdgeDx[rot], y + kEdgeDy[rot]);
    const i64 cost = kPriceRoadDepot + (front_road != m.tile_at(fi).road ? kPriceArm[kRoadStreet] : 0);
    plan.items[0].cost = static_cast<i32>(scaled(w, cost));
    plan.cost_track = plan.items[0].cost;
    plan.cost = plan.cost_track;
    finish(w, c, plan);
    if (!exec || !plan.ok()) return;
    Depot d;
    d.owner = c.company;
    d.tile = m.tile_index(x, y);
    d.entry = rot;
    d.mode = kModeRoad;
    const u32 id = w.depots.create(d);
    w.depots.get(id)->name = numbered("Road depot ", pool_index(id) + 1);
    std::vector<TileChange> ch;
    TileChange tc;
    tc.index = d.tile;
    tc.after = m.tile_at(d.tile);
    tc.after.depot = static_cast<u16>(pool_index(id) + 1);
    tc.after.owner = c.company;
    ch.push_back(tc);
    if (front_road != m.tile_at(fi).road) {
        TileChange f;
        f.index = fi;
        f.after = m.tile_at(fi);
        f.after.road = front_road;
        ch.push_back(f);
    }
    apply_changes(w, ch, c, plan.cost, true, kNoId, id);
    ++w.meta_revision;
    plan.id = id;
}

// ---- Vehicles: buying, selling, lines ---------------------------------------------------

// The stop index of a line whose station has no road part for this vehicle's cargo, or -1.
i32 stop_without_part(const World& w, const Line& line, const VehicleType& vt) {
    for (std::size_t k = 0; k < line.stops.size(); ++k) {
        const Station* st = w.stations.get(line.stops[k].station);
        bool ok = false;
        if (st != nullptr)
            for (const StationPart& p : st->parts) ok = ok || (part_is_road(p.kind) && part_takes(*w.content, p.kind, vt.cargo));
        if (!ok) return static_cast<i32>(k);
    }
    return -1;
}

void plan_buy(World& w, const Command& c, bool exec, Plan& plan) {
    const u32 line_id = static_cast<u32>(c.a[0]);
    const u32 depot_id = static_cast<u32>(c.a[1]);
    const Line* line = w.lines.get(line_id);
    const Depot* depot = w.depots.get(depot_id);
    if (line == nullptr || depot == nullptr) {
        problem(plan, Err::NoSuchEntity, -1, -1);
        return;
    }
    const i32 dx = w.map.tile_x(depot->tile);
    const i32 dy = w.map.tile_y(depot->tile);
    if (line->owner != c.company || depot->owner != c.company) {
        problem(plan, Err::NotOwner, dx, dy);
        return;
    }
    if (line->consist.empty()) {
        problem(plan, Err::NoConsist, dx, dy);
        return;
    }
    if (line->mode != kModeRoad || depot->mode != kModeRoad) {
        problem(plan, Err::ModeMismatch, dx, dy);
        return;
    }
    const VehicleType& vt = w.content->vehicles[line->consist[0]];
    plan.cost_vehicles = tier_price(w, vt.price);
    plan.cost = plan.cost_vehicles;
    if (vt.cargo >= 0 && vt.cargo == w.content->passengers) plan.info[0] = vt.capacity;
    if (vt.cargo >= 0 && vt.cargo == w.content->mail) plan.info[1] = vt.capacity;
    plan.info[2] = vt.length_mm;
    if (line->stops.size() < 2) problem(plan, Err::LineIncomplete, dx, dy);
    if (!vt.on_sale(w.cal.year)) problem(plan, Err::NotOnSale, dx, dy, -1, w.cal.year < vt.year_from ? vt.year_from : 0);
    const i32 bad = stop_without_part(w, *line, vt);
    if (bad >= 0) problem(plan, Err::NoStopForCargo, dx, dy, -1, bad);
    finish(w, c, plan);
    if (!exec || !plan.ok()) return;
    RoadVehicle v;
    v.owner = c.company;
    v.line = line_id;
    v.vehicles = line->consist;
    v.state = RoadState::InDepot;
    v.depot = depot_id;
    v.price_paid = plan.cost;
    v.built_tick = w.tick;
    v.built_year = w.cal.year;
    v.built_q16 = w.cal.year_q16();
    road_vehicle_refresh(w, v);
    const u32 id = w.road_vehicles.create(std::move(v));
    for (const LineStop& stop : line->stops) { // the timetable is posted: people start to gather
        Station* st = w.stations.get(stop.station);
        if (st == nullptr || vt.cargo < 0 || vt.cargo >= kMaxCargo) continue;
        StationCargo& sc = st->cargo[vt.cargo];
        if (!sc.active) sc.served_tick = w.tick;
        sc.active = true;
    }
    book(w, c.company, plan.cost, &Books::vehicles);
    world_event(w, EventType::RoadVehicleBought, id, depot_id, 0, 0, plan.cost, kModeRoad);
    ++w.meta_revision;
    plan.id = id;
}

void forget_route(RoadVehicle& v) {
    if (!v.path.empty() && v.head_idx + 1 < v.path.size()) v.path.resize(v.head_idx + 1);
    v.goal_idx = kNoId;
    v.retry_in = 0;
}

void plan_vehicle(World& w, const Command& c, bool exec, Plan& plan) {
    const u32 id = static_cast<u32>(c.a[0]);
    RoadVehicle* v = w.road_vehicles.get(id);
    if (v == nullptr) {
        problem(plan, Err::NoSuchEntity, -1, -1);
        return;
    }
    if (v->owner != c.company) {
        problem(plan, Err::NotOwner, -1, -1);
        return;
    }
    switch (c.type) {
    case CmdType::SellRoadVehicle: {
        if (v->state != RoadState::InDepot) {
            problem(plan, Err::TrainNotReady, -1, -1);
            return;
        }
        plan.cost_vehicles = -value_of(w, *v);
        plan.cost = plan.cost_vehicles;
        finish(w, c, plan);
        if (!exec || !plan.ok()) return;
        book(w, c.company, plan.cost, &Books::vehicles);
        world_event(w, EventType::RoadVehicleSold, id, v->depot, 0, 0, -plan.cost, kModeRoad);
        w.road_vehicles.destroy(id);
        ++w.meta_revision;
        return;
    }
    case CmdType::RoadVehicleSetLine: {
        const u32 line_id = static_cast<u32>(c.a[1]);
        if (c.a[1] != -1) {
            const Line* line = w.lines.get(line_id);
            if (line == nullptr) {
                problem(plan, Err::NoSuchEntity, -1, -1);
                return;
            }
            if (line->owner != c.company) {
                problem(plan, Err::NotOwner, -1, -1);
                return;
            }
            if (line->mode != kModeRoad || line->consist.empty() || line->consist[0] != v->vehicles[0]) {
                // the same vehicle type, or at least one that serves its stops
                const VehicleType* vt = type_of(w, *v);
                if (line->mode != kModeRoad || vt == nullptr) {
                    problem(plan, Err::ModeMismatch, -1, -1);
                    return;
                }
            }
        }
        if (!exec) return;
        v->line = c.a[1] == -1 ? kNoId : line_id;
        v->next_stop = 0;
        v->depot_target = kNoId;
        v->hold = false;
        forget_route(*v);
        ++w.meta_revision;
        return;
    }
    case CmdType::RoadVehicleToDepot: {
        u32 target = static_cast<u32>(c.a[1]);
        if (c.a[1] == -1) {
            target = kNoId;
            i64 best = 0;
            const u32 at = v->path.empty() ? (v->depot != kNoId && w.depots.get(v->depot) ? w.depots.get(v->depot)->tile : 0) : v->path[v->head_idx].tile;
            for (u32 i = 0; i < w.depots.slot_count(); ++i) {
                if (!w.depots.alive_at(i)) continue;
                const Depot& d = w.depots.at(i);
                if (d.mode != kModeRoad || d.owner != c.company) continue;
                const i64 dx = w.map.tile_x(d.tile) - w.map.tile_x(at);
                const i64 dy = w.map.tile_y(d.tile) - w.map.tile_y(at);
                const i64 dd = dx * dx + dy * dy;
                if (target == kNoId || dd < best) {
                    best = dd;
                    target = w.depots.id_at(i);
                }
            }
        }
        const Depot* d = w.depots.get(target);
        if (d == nullptr || d->mode != kModeRoad || d->owner != c.company) {
            problem(plan, d == nullptr ? Err::NotConnected : Err::ModeMismatch, -1, -1);
            return;
        }
        plan.id = target;
        if (!exec) return;
        v->depot_target = target;
        if (v->state == RoadState::InDepot && v->depot == target) v->hold = true;
        else forget_route(*v);
        return;
    }
    default: break;
    }
}

// A road bridge goes whole (docs/core/api.md 24.5).
void plan_remove_bridge(World& w, const Command& c, bool exec, Plan& plan) {
    const Map& m = w.map;
    i32 bi = -1;
    for (u32 h = 0; h < 8 && bi < 0; ++h) bi = road_bridge_from(m, c.a[0], c.a[1], h);
    if (bi < 0) {
        problem(plan, Err::NothingThere, c.a[0] / 2, c.a[1] / 2);
        return;
    }
    const RoadBridge& b = m.road_bridges[static_cast<std::size_t>(bi)];
    if (b.owner != c.company) {
        problem(plan, Err::RoadNotOwned, c.a[0] / 2, c.a[1] / 2);
        return;
    }
    for (u32 i = 0; i < w.road_vehicles.slot_count(); ++i) {
        if (!w.road_vehicles.alive_at(i)) continue;
        const RoadVehicle& v = w.road_vehicles.at(i);
        if (v.state == RoadState::InDepot) continue;
        for (const RoadStep& s : v.path)
            if (s.bridge == static_cast<u16>(bi + 1)) {
                problem(plan, Err::VehicleInTheWay, c.a[0] / 2, c.a[1] / 2);
                return;
            }
    }
    const i32 step = (b.heading & 1) != 0 ? kDiagonalMm : kStraightMm;
    plan.cost = -scaled(w, static_cast<i64>(b.pieces) * (2 * kPriceArm[road_class(b.road)] + 300) * step / kStraightMm * kSalvagePercent / 100);
    finish(w, c, plan);
    if (!exec || !plan.ok()) return;
    w.map.road_bridges[static_cast<std::size_t>(bi)].pieces = 0;
    w.map.rebuild_road_bridges();
    book(w, c.company, plan.cost, &Books::construction);
    ++w.land_revision;
    world_event(w, EventType::LandChanged, 0, 0);
    road_vehicles_on_road_change(w);
}
} // namespace road_impl

void road_vehicle_refresh(const World& w, RoadVehicle& v) {
    v.length_mm = 0;
    for (const u16 t : v.vehicles)
        if (t < w.content->vehicles.size()) v.length_mm += w.content->vehicles[t].length_mm;
}

i64 road_vehicle_value(const World& w, const RoadVehicle& v) { return road_impl::value_of(w, v); }

bool road_handles(CmdType t) { return static_cast<int>(t) >= static_cast<int>(CmdType::BuildRoad) && static_cast<int>(t) <= static_cast<int>(CmdType::BuildInterchange); }

namespace road_impl {
// A big road curve record (map making). It applies once its staircase is road (Map::rebuild_road_curves).
void plan_set_curve(World& w, const Command& c, bool exec, Plan& plan) {
    TrackCurve cv;
    cv.layer = static_cast<u8>(kRoadCurveLayer);
    cv.hx = c.a[0];
    cv.hy = c.a[1];
    if (c.a[2] < 0 || c.a[2] > 7 || (c.a[3] != 1 && c.a[3] != -1) || c.a[4] < 0 || c.a[4] > kRoadCurveMaxRadiusMm || (c.a[4] > 0 && c.a[4] < road_curve_least_radius_mm(kRoadLane)) ||
        !w.map.has_tile(cv.hx / 2, cv.hy / 2)) {
        problem(plan, Err::BadArgument, cv.hx / 2, cv.hy / 2);
        return;
    }
    cv.heading = static_cast<u8>(c.a[2]);
    cv.turn = static_cast<i8>(c.a[3]);
    cv.radius_mm = c.a[4];
    if (!exec) return;
    std::vector<TrackCurve>& v = w.map.road_curves;
    bool replaced = false;
    for (TrackCurve& o : v) // in place, a removed one kept as a hole of radius 0 (indices never move: vehicles' steps name them)
        if (o.hx == cv.hx && o.hy == cv.hy) {
            if (!replaced) o = cv;
            else o.radius_mm = 0;
            replaced = true;
        }
    if (!replaced && cv.radius_mm > 0) v.push_back(cv);
    w.map.rebuild_road_curves();
    ++w.land_revision;
    road_vehicles_on_road_change(w);
}
// ---- The road authority's motorways (docs/core/api.md 24.6) -------------------------------------------
// The command the authority lays a plan with: the polyline as a motorway, its curves and bridges.
Command motorway_plan_command(const World& w, const MotorwayPlan& p) {
    tool::RoadDragOptions opt;
    opt.cls = kRoadMotorway;
    opt.surface = p.gen >= 0 ? p.gen : -1;
    opt.curve_radius_m = 0;
    Command c = tool::road_polyline(w.map, p.points, opt);
    c.company = 0xFF; // the authority: a town's road, nobody pays
    return c;
}

// Lays a plan whose year has come; false when something stands in its way (it tries again next year).
void plan_interchange(World& w, const Command& c, bool exec, Plan& plan);

// Runs a command of the road authority's (company 0xFF): planned, then done when it plans. True when done.
bool authority_does(World& w, Command c, void (*fn)(World&, const Command&, bool, Plan&)) {
    c.company = 0xFF;
    Plan plan;
    fn(w, c, false, plan);
    if (!plan.ok()) return false;
    Plan done;
    fn(w, c, true, done);
    return true;
}

// Where a newly laid motorway runs straight along an axis for 45 tiles or more with a town within 2.5 km of the
// stretch's middle, the authority gives the town a way on (docs/core/api.md 24.6): a road across the motorway there
// (16 tiles each side; it bridges by itself), joined to the town's nearest street, and a diamond.
void auto_interchanges(World& w, const tool::RoadRoute& rr) {
    constexpr i32 kStretch = 45, kReach = 312, kAcross = 16;
    std::vector<u32> served;
    std::size_t i = 0;
    while (i < rr.heads.size()) {
        std::size_t j = i;
        while (j < rr.heads.size() && rr.heads[j] == rr.heads[i]) ++j;
        const u8 h = rr.heads[i];
        if ((h & 1) == 0 && j - i >= static_cast<std::size_t>(kStretch)) {
            const std::size_t mid = i + (j - i) / 2;
            tool::Node n{rr.hx, rr.hy};
            for (std::size_t k = 0; k < mid; ++k) {
                n.hx += kHeadingHx[rr.heads[k]];
                n.hy += kHeadingHy[rr.heads[k]];
            }
            const i32 cx = (2 * n.hx + kHeadingHx[h]) / 4, cy = (2 * n.hy + kHeadingHy[h]) / 4; // the crossing line's tile
            u32 town = kNoId;
            i32 best = 0;
            for (u32 t = 0; t < w.towns.slot_count(); ++t) {
                if (!w.towns.alive_at(t)) continue;
                const Town& tw = w.towns.at(t);
                const i32 d = max_of(abs_of(tw.cx - cx), abs_of(tw.cy - cy));
                if (d > kReach || std::find(served.begin(), served.end(), w.towns.id_at(t)) != served.end()) continue;
                if (town == kNoId || d < best) town = w.towns.id_at(t), best = d;
            }
            if (town != kNoId) {
                const Town& tw = *w.towns.get(town);
                const i32 lx = -kHeadingHy[h] / 2, ly = kHeadingHx[h] / 2; // a tile to the left
                // across: from the edge kAcross tiles to one side to the edge kAcross tiles to the other, through the line's tile
                const tool::Node a{2 * (cx - lx * kAcross) + 1 - lx, 2 * (cy - ly * kAcross) + 1 - ly};
                const tool::Node b{2 * (cx + lx * kAcross) + 1 + lx, 2 * (cy + ly * kAcross) + 1 + ly};
                tool::RoadDragOptions ro;
                ro.cls = kRoadMain;
                bool ok = authority_does(w, tool::drag_road(w.map, a, b, ro), plan_build_road);
                if (ok) { // joined to the town's nearest street, from the end nearer the town
                    const tool::Node from = abs_of(a.hx / 2 - tw.cx) + abs_of(a.hy / 2 - tw.cy) <= abs_of(b.hx / 2 - tw.cx) + abs_of(b.hy / 2 - tw.cy) ? a : b;
                    i32 tx = -1, ty = -1, td = 0;
                    for (i32 y = tw.cy - 24; y <= tw.cy + 24; ++y)
                        for (i32 x = tw.cx - 24; x <= tw.cx + 24; ++x) {
                            if (!w.map.has_tile(x, y)) continue;
                            const u16 r = w.map.tile(x, y).road;
                            if (road_class(r) < kRoadStreet || road_class(r) > kRoadArterial) continue;
                            const i32 d = abs_of(x - from.hx / 2) + abs_of(y - from.hy / 2);
                            if (tx < 0 || d < td) tx = x, ty = y, td = d;
                        }
                    if (tx >= 0 && td > 1) {
                        // Night 5: by the routed tool from the crossing road's end tile, which takes the roads that are
                        // there where they lead the way (a straight polyline ran beside them, two roads side by side).
                        const bool at_a = from.hx == a.hx && from.hy == a.hy;
                        const i32 fx = at_a ? cx - lx * kAcross : cx + lx * kAcross, fy = at_a ? cy - ly * kAcross : cy + ly * kAcross;
                        tool::RoadDragOptions rj = ro;
                        rj.route = true;
                        rj.curve_radius_m = -1;
                        ok = authority_does(w, tool::drag_road(w.map, fx, fy, tx, ty, rj), plan_build_road);
                        if (!ok) {
                            // to the edge of that street's tile facing the way it comes (as before)
                            const i32 ex = from.hx / 2 < tx ? 2 * tx : (from.hx / 2 > tx ? 2 * tx + 2 : 2 * tx + 1);
                            const i32 ey = ex == 2 * tx + 1 ? (from.hy / 2 < ty ? 2 * ty : 2 * ty + 2) : 2 * ty + 1;
                            ok = authority_does(w, tool::road_polyline(w.map, {{from.hx * kHalfTileMm, from.hy * kHalfTileMm}, {ex * kHalfTileMm, ey * kHalfTileMm}}, ro), plan_build_road);
                        }
                    }
                }
                if (ok && authority_does(w, cmd::build_interchange(n.hx, n.hy, h), plan_interchange)) served.push_back(town);
            }
        }
        i = j;
    }
}

bool lay_motorway_plan(World& w, MotorwayPlan& p) {
    const Command c = motorway_plan_command(w, p);
    Plan plan;
    plan_build_road(w, c, false, plan);
    if (!plan.ok()) {
        ++p.tries;
        return false;
    }
    Plan done;
    plan_build_road(w, c, true, done);
    p.state = 1;
    // its land is no longer kept: it is the motorway's now
    std::vector<RoadItem> items;
    road_items_of(c, items);
    std::vector<u32> keep;
    motorway_corridor_of(w.map, items, keep);
    for (const RoadItem& it : items)
        if (w.map.has_tile(it.x, it.y)) keep.push_back(w.map.tile_index(it.x, it.y));
    for (const u32 ti : keep) {
        Tile& t = w.map.tile_at(ti);
        t.flags = static_cast<u8>(t.flags & ~kTileRoadReserve);
    }
    if (p.interchanges.empty()) {
        tool::RoadRoute rr;
        if (road_route_of(c, rr)) auto_interchanges(w, rr);
    }
    return true;
}

// The interchanges of a laid plan whose crossing roads are there (the others are tried again each year).
void build_plan_interchanges(World& w, MotorwayPlan& p) {
    for (std::size_t i = 0; i < p.interchanges.size() && i < 32; ++i) {
        if ((p.built & (1u << i)) != 0) continue;
        const i32 hx = p.interchanges[i].first, hy = p.interchanges[i].second;
        for (const i32 h : {2, 0}) { // the motorway's axis there (whichever plans)
            Command c = cmd::build_interchange(hx, hy, h);
            c.company = 0xFF;
            Plan plan;
            plan_interchange(w, c, false, plan);
            if (!plan.ok()) continue;
            Plan done;
            plan_interchange(w, c, true, done);
            p.built |= 1u << i;
            break;
        }
    }
}

void plan_motorway_cmd(World& w, const Command& c, bool exec, Plan& plan) {
    const std::size_t ni = static_cast<std::size_t>(max_of(c.a[2], 0));
    if (c.a[0] < road_class_year(kRoadMotorway) || c.a[1] > 3 || c.ext.size() < 4 + ni * 2 || (c.ext.size() - ni * 2) % 2 != 0) {
        problem(plan, Err::BadArgument, -1, -1);
        return;
    }
    MotorwayPlan p;
    p.opens = c.a[0];
    p.gen = static_cast<i8>(c.a[1]);
    const std::size_t np = (c.ext.size() - ni * 2) / 2;
    for (std::size_t i = 0; i < np; ++i) p.points.push_back({c.ext[2 * i], c.ext[2 * i + 1]});
    for (std::size_t i = 0; i < ni; ++i) p.interchanges.push_back({c.ext[2 * np + 2 * i], c.ext[2 * np + 2 * i + 1]});
    if (!exec) return;
    // Keep its land: towns build no houses where it will run.
    {
        const Command lay = motorway_plan_command(w, p);
        std::vector<RoadItem> items;
        road_items_of(lay, items);
        std::vector<u32> keep;
        motorway_corridor_of(w.map, items, keep);
        for (const RoadItem& it : items)
            if (w.map.has_tile(it.x, it.y)) keep.push_back(w.map.tile_index(it.x, it.y));
        for (const u32 ti : keep) {
            Tile& t = w.map.tile_at(ti);
            if ((t.flags & kTileRoadReserve) == 0) t.flags = static_cast<u8>(t.flags | kTileRoadReserve);
        }
    }
    w.motorway_plans.push_back(p);
    if (p.opens <= w.cal.year && lay_motorway_plan(w, w.motorway_plans.back())) build_plan_interchanges(w, w.motorway_plans.back());
}
// ---- Interchanges (docs/core/api.md 24.6) ----------------------------------------------------------
// A diamond: the crossing road meets four slip roads at grade beside the corridor (T junctions where it is first on
// the ground); each slip road leaves or joins the motorway's outer lane by a link that eases 17 m sideways over 80 m.
constexpr i32 kSlipOffsetTiles = 3;  // the slip roads' line beside the motorway's centre line
constexpr i32 kLinkFar = 20;         // a link's motorway end, pieces from the crossing ...
constexpr i32 kLinkNear = 10;        // ... and its slip-road end
void plan_interchange(World& w, const Command& c, bool exec, Plan& plan) {
    const Map& m = w.map;
    const i32 hx = c.a[0], hy = c.a[1], h = c.a[2];
    const i32 slip_cls = c.a[3] < kRoadLane || c.a[3] > kRoadArterial ? static_cast<i32>(kRoadMain) : c.a[3];
    if ((h & 1) != 0 || h < 0 || h > 7 || ((hx ^ hy) & 1) == 0 || !m.has_tile(hx / 2, hy / 2)) {
        problem(plan, Err::BadArgument, hx / 2, hy / 2);
        return;
    }
    const i32 ux = kHeadingHx[h], uy = kHeadingHy[h];        // a piece along the motorway, half tiles
    const i32 lx = -uy, ly = ux;                              // a piece to its left
    // The motorway runs straight here: kLinkFar pieces each way, on the ground or a bridge of its own.
    i32 gen = 0;
    for (i32 k = -kLinkFar - 1; k <= kLinkFar; ++k) {
        const i32 ax = hx + k * ux, ay = hy + k * uy;
        PieceRef pr = 0;
        bool ok = road_piece_between(m, ax, ay, ax + ux, ay + uy, pr) && road_is_motorway(m.tile_at(ref_tile(pr)).road);
        if (ok) gen = road_surface(m.tile_at(ref_tile(pr)).road);
        if (!ok) { // on a bridge of its own (over the crossing road)?
            bool fb = false;
            for (i32 q = k; q >= k - 40 && !ok; --q) {
                const i32 bi = road_bridge_from(m, hx + q * ux, hy + q * uy, static_cast<u32>(h), &fb);
                ok = bi >= 0 && road_is_motorway(m.road_bridges[static_cast<std::size_t>(bi)].road);
            }
        }
        if (!ok) {
            problem(plan, Err::MotorwayJunction, (2 * ax + ux) / 4, (2 * ay + uy) / 4); // no straight motorway here
            return;
        }
    }
    // The crossing road's tile line starts at node N and runs to either side: its first tile on the ground with the road
    // straight across the line, beyond the slip roads' line, on each side.
    const i32 cx = (2 * hx + ux) / 4, cy = (2 * hy + uy) / 4; // the crossing line's tile on the motorway
    i32 t_side[2] = {-1, -1};
    for (int side = 0; side < 2; ++side) {
        const i32 sg = side == 0 ? 1 : -1;
        for (i32 d = kSlipOffsetTiles; d <= 16 && t_side[side] < 0; ++d) {
            const i32 tx = cx + sg * d * lx / 2, ty = cy + sg * d * ly / 2;
            if (!m.has_tile(tx, ty)) break;
            const Tile& t = m.tile(tx, ty);
            const u8 across = (ux != 0) ? static_cast<u8>((1u << kEdgeN) | (1u << kEdgeS)) : static_cast<u8>((1u << kEdgeE) | (1u << kEdgeW));
            if (road_class(t.road) >= kRoadLane && road_class(t.road) <= kRoadArterial && (road_edges(t.road) & across) == across && (t.flags & kTileRoadDeck) == 0 && t.track == 0)
                t_side[side] = d;
        }
        if (t_side[side] < 0) {
            problem(plan, Err::NotARoad, cx + sg * kSlipOffsetTiles * lx / 2, cy + sg * kSlipOffsetTiles * ly / 2); // no road across the motorway here
            return;
        }
    }
    // The four slip roads (road_polyline, in the heading they are travelled) and their links.
    struct Slip {
        std::vector<std::pair<i32, i32>> pts;
        RoadLink link;
    };
    std::vector<Slip> slips;
    const auto node_mm = [](i32 nx, i32 ny) { return std::pair<i32, i32>{nx * kHalfTileMm, ny * kHalfTileMm}; };
    for (int side = 0; side < 2; ++side) {
        const i32 sg = side == 0 ? 1 : -1;     // the left of the motorway's heading carries its traffic; the right the other way's
        const i32 dir = sg;                    // the way that side's traffic runs along u
        const u8 travel = static_cast<u8>(sg > 0 ? h : (h + 4) & 7);
        const i32 d = t_side[side];
        // the crossing road's tile on this side, and its edges towards and away from the motorway's travel
        const i32 tx = cx + sg * d * lx / 2, ty = cy + sg * d * ly / 2;
        const i32 back_x = 2 * tx + 1 - dir * ux / 2, back_y = 2 * ty + 1 - dir * uy / 2; // the edge the off-slip comes in by
        const i32 fore_x = 2 * tx + 1 + dir * ux / 2, fore_y = 2 * ty + 1 + dir * uy / 2; // the edge the on-slip leaves by
        // Off: the link from the centre line kLinkFar before the crossing to the slip line kLinkNear before it.
        Slip off;
        off.link.ax = hx - dir * kLinkFar * ux;
        off.link.ay = hy - dir * kLinkFar * uy;
        off.link.bx = hx - dir * kLinkNear * ux + sg * kSlipOffsetTiles * lx;
        off.link.by = hy - dir * kLinkNear * uy + sg * kSlipOffsetTiles * ly;
        if (dir < 0) { // the other carriageway's nodes are measured from the far side of the crossing line
            off.link.ax += ux;
            off.link.ay += uy;
            off.link.bx += ux;
            off.link.by += uy;
        }
        off.link.heading = travel;
        off.link.lane_a_mm = motorway_lane_offset_mm(gen, 0);
        off.link.lane_b_mm = kRoadLaneMm;
        // the slip road: along its line, then a diagonal out to the crossing road (d - 3 tiles further out)
        const i32 delta = d - kSlipOffsetTiles;
        // (night 5: its last two tiles run straight into the crossing road, so the slip meets it square: docs/mechanics/14 section 9)
        if (delta == 0) off.pts = {node_mm(off.link.bx, off.link.by), node_mm(back_x, back_y)};
        else
            off.pts = {node_mm(off.link.bx, off.link.by), node_mm(back_x - dir * (delta + 2) * ux - sg * delta * lx, back_y - dir * (delta + 2) * uy - sg * delta * ly),
                       node_mm(back_x - dir * 2 * ux, back_y - dir * 2 * uy), node_mm(back_x, back_y)};
        slips.push_back(off);
        Slip on;
        on.link.ax = hx + dir * kLinkNear * ux + sg * kSlipOffsetTiles * lx;
        on.link.ay = hy + dir * kLinkNear * uy + sg * kSlipOffsetTiles * ly;
        on.link.bx = hx + dir * kLinkFar * ux;
        on.link.by = hy + dir * kLinkFar * uy;
        if (dir < 0) {
            on.link.ax += ux;
            on.link.ay += uy;
            on.link.bx += ux;
            on.link.by += uy;
        }
        on.link.heading = travel;
        on.link.lane_a_mm = kRoadLaneMm;
        on.link.lane_b_mm = motorway_lane_offset_mm(gen, 0);
        if (delta == 0) on.pts = {node_mm(fore_x, fore_y), node_mm(on.link.ax, on.link.ay)};
        else
            on.pts = {node_mm(fore_x, fore_y), node_mm(fore_x + dir * 2 * ux, fore_y + dir * 2 * uy),
                      node_mm(fore_x + dir * (delta + 2) * ux - sg * delta * lx, fore_y + dir * (delta + 2) * uy - sg * delta * ly), node_mm(on.link.ax, on.link.ay)};
        slips.push_back(on);
    }
    std::vector<Command> builds;
    for (std::size_t i = 0; i < slips.size(); ++i) {
        tool::RoadDragOptions opt;
        opt.cls = slip_cls;
        opt.curve_radius_m = -1; // kinks: the slips are short
        opt.bend_late = (i % 2) == 1; // an on-slip ends in line with the motorway: its diagonal first
        Command b = tool::road_polyline(m, slips[i].pts, opt);
        b.company = c.company;
        Plan bp;
        g_road_layout_exempt = true; // (the interchange is the one fixed layout where slips meet the crossing road)
        plan_build_road(w, b, false, bp);
        g_road_layout_exempt = false;
        for (const PlanProblem& pr : bp.problems) plan.problems.push_back(pr);
        plan.cost += bp.cost;
        plan.cost_track += bp.cost_track;
        for (const PlanItem& it : bp.items) plan.items.push_back(it);
        builds.push_back(b);
        slips[i].link.road = make_road(slip_cls, 0, road_era_surface(slip_cls, w.cal.year));
        slips[i].link.interchange = 1;
        slips[i].link.len_mm = road_link_len_mm(slips[i].link);
        if (road_link_from(m, slips[i].link.ax, slips[i].link.ay, slips[i].link.heading) >= 0) problem(plan, Err::AlreadyBuilt, slips[i].link.ax / 2, slips[i].link.ay / 2);
    }
    finish(w, c, plan);
    if (!exec || !plan.ok()) return;
    g_road_layout_exempt = true;
    for (const Command& b : builds) {
        Plan bp;
        plan_build_road(w, b, true, bp);
    }
    g_road_layout_exempt = false;
    for (const Slip& sl : slips) w.map.road_links.push_back(sl.link);
    w.map.rebuild_road_links();
    road_vehicles_on_road_change(w);
}
} // namespace road_impl

void road_command(World& w, const Command& c, bool exec, Plan& plan) {
    using namespace road_impl;
    switch (c.type) {
    case CmdType::BuildRoad: plan_build_road(w, c, exec, plan); break;
    case CmdType::RemoveRoad: plan_remove_road(w, c, exec, plan); break;
    case CmdType::BuildRoadStop: plan_build_stop(w, c, exec, plan); break;
    case CmdType::RemoveRoadStop: plan_remove_stop(w, c, exec, plan); break;
    case CmdType::BuildRoadDepot: plan_build_depot(w, c, exec, plan); break;
    case CmdType::BuyRoadVehicle: plan_buy(w, c, exec, plan); break;
    case CmdType::SellRoadVehicle:
    case CmdType::RoadVehicleSetLine:
    case CmdType::RoadVehicleToDepot: plan_vehicle(w, c, exec, plan); break;
    case CmdType::SetRoadCurve: plan_set_curve(w, c, exec, plan); break;
    case CmdType::RemoveRoadBridge: plan_remove_bridge(w, c, exec, plan); break;
    case CmdType::PlanMotorway: plan_motorway_cmd(w, c, exec, plan); break;
    case CmdType::BuildInterchange: plan_interchange(w, c, exec, plan); break;
    default: problem(plan, Err::UnknownCommand, -1, -1); break;
    }
}

// Trunk roads (docs/core/api.md 24.6): once a month the road authority takes one pair of big towns (both at
// least kTrunkPeople, which falls with the decades), finds the way the roads already run between them, and makes
// its country stretches (lanes and main roads; never a town's streets, a level crossing or a bridge) arterial.
// The pair is the calendar's: the month counts through them, so every pair comes round again and nothing is saved.
namespace road_impl {
u32 trunk_people(i32 year) { return year < 1950 ? 6000u : (year < 1980 ? 3500u : 2000u); }

// The way along roads from near (ax, ay) to near (bx, by), within their box and kTrunkMargin round it, preferring
// the faster roads (Dijkstra on tiles with an estimate). False when there is none there.
bool trunk_way(const Map& m, i32 ax, i32 ay, i32 bx, i32 by, std::vector<u32>& out) {
    constexpr i32 kMargin = 64;
    const i32 x0 = max_of(0, min_of(ax, bx) - kMargin), y0 = max_of(0, min_of(ay, by) - kMargin);
    const i32 x1 = min_of(m.width() - 1, max_of(ax, bx) + kMargin), y1 = min_of(m.height() - 1, max_of(ay, by) + kMargin);
    const i32 bw = x1 - x0 + 1, bh = y1 - y0 + 1;
    const auto usable = [&](i32 x, i32 y) {
        const u16 r = m.tile(x, y).road;
        return road_class(r) != kRoadNone && !road_is_motorway(r) && road_edges(r) != 0;
    };
    // the ends: the road tiles nearest the towns' centres
    const auto nearest = [&](i32 cx, i32 cy, i32& rx, i32& ry) {
        i32 best = -1;
        for (i32 y = cy - 8; y <= cy + 8; ++y)
            for (i32 x = cx - 8; x <= cx + 8; ++x) {
                if (x < x0 || x > x1 || y < y0 || y > y1 || !usable(x, y)) continue;
                const i32 d = abs_of(x - cx) + abs_of(y - cy);
                if (best < 0 || d < best) best = d, rx = x, ry = y;
            }
        return best >= 0;
    };
    i32 sx = 0, sy = 0, gx = 0, gy = 0;
    if (!nearest(ax, ay, sx, sy) || !nearest(bx, by, gx, gy)) return false;
    const auto at = [&](i32 x, i32 y) { return static_cast<std::size_t>(y - y0) * static_cast<std::size_t>(bw) + static_cast<std::size_t>(x - x0); };
    std::vector<u32> cost(static_cast<std::size_t>(bw) * static_cast<std::size_t>(bh), 0xFFFFFFFFu);
    std::vector<u8> from(cost.size(), 0xFF); // the edge it was entered by
    using Item = std::pair<u32, u32>;        // (cost + estimate, box index)
    std::priority_queue<Item, std::vector<Item>, std::greater<Item>> open;
    const auto est = [&](i32 x, i32 y) { return static_cast<u32>(6 * (abs_of(x - gx) + abs_of(y - gy))); };
    cost[at(sx, sy)] = 0;
    open.push({est(sx, sy), static_cast<u32>(at(sx, sy))});
    u32 looked = 0;
    bool found = false;
    while (!open.empty() && looked < 400000) {
        const auto [f, bi] = open.top();
        open.pop();
        const i32 x = x0 + static_cast<i32>(bi % static_cast<u32>(bw)), y = y0 + static_cast<i32>(bi / static_cast<u32>(bw));
        if (f != cost[bi] + est(x, y)) continue; // a stale entry
        ++looked;
        if (x == gx && y == gy) {
            found = true;
            break;
        }
        const u16 r = m.tile(x, y).road;
        for (int e = 0; e < 4; ++e) {
            if ((road_edges(r) & (1u << e)) == 0) continue;
            const i32 nx = x + kEdgeDx[e], ny = y + kEdgeDy[e];
            if (nx < x0 || nx > x1 || ny < y0 || ny > y1 || !usable(nx, ny)) continue;
            const u16 nr = m.tile(nx, ny).road;
            if ((road_edges(nr) & (1u << ((e + 2) & 3))) == 0) continue;
            const i32 cls = road_class(nr);
            const u32 c = cost[bi] + (cls >= kRoadArterial ? 6u : (cls == kRoadMain ? 8u : 12u));
            const std::size_t ni = at(nx, ny);
            if (c >= cost[ni]) continue;
            cost[ni] = c;
            from[ni] = static_cast<u8>(e);
            open.push({c + est(nx, ny), static_cast<u32>(ni)});
        }
    }
    if (!found) return false;
    out.clear();
    i32 x = gx, y = gy;
    for (;;) {
        out.push_back(m.tile_index(x, y));
        const u8 e = from[at(x, y)];
        if (e == 0xFF) break;
        x -= kEdgeDx[e];
        y -= kEdgeDy[e];
    }
    std::reverse(out.begin(), out.end());
    return true;
}
} // namespace road_impl

void trunk_roads_month(World& w) {
    using namespace road_impl;
    const i32 year = w.cal.year;
    if (year < road_class_year(kRoadArterial) || w.content == nullptr) return;
    const Map& m = w.map;
    const u32 need = trunk_people(year);
    std::vector<const Town*> big;
    for (u32 s = 0; s < w.towns.slot_count(); ++s)
        if (w.towns.alive_at(s) && w.towns.at(s).population >= need) big.push_back(&w.towns.at(s));
    std::vector<std::pair<std::size_t, std::size_t>> pairs; // 1 km to 12 km apart
    for (std::size_t i = 0; i < big.size(); ++i)
        for (std::size_t j = i + 1; j < big.size(); ++j) {
            const i32 d = max_of(abs_of(big[i]->cx - big[j]->cx), abs_of(big[i]->cy - big[j]->cy));
            if (d >= 125 && d <= 1500) pairs.push_back({i, j});
        }
    if (pairs.empty()) return;
    i32 month = 1, day = 1;
    calendar_month_day(w.cal.day_of_year(), month, day);
    const auto& pr = pairs[static_cast<std::size_t>(year * 12 + month) % pairs.size()];
    std::vector<u32> way;
    if (!trunk_way(m, big[pr.first]->cx, big[pr.first]->cy, big[pr.second]->cx, big[pr.second]->cy, way)) return;
    // Its country stretches, each made arterial on its own (one refused leaves the others).
    std::vector<RoadItem> run;
    const auto lay = [&]() {
        if (run.size() >= 2) authority_does(w, cmd::build_road(run, kRoadArterial, -1), plan_build_road);
        run.clear();
    };
    for (const u32 ti : way) {
        const Tile& t = m.tile_at(ti);
        const i32 cls = road_class(t.road);
        if ((cls == kRoadLane || cls == kRoadMain) && t.track == 0 && (t.flags & kTileRoadDeck) == 0 && t.station == 0 && t.depot == 0)
            run.push_back(RoadItem{m.tile_x(ti), m.tile_y(ti), road_edges(t.road), false});
        else lay();
    }
    lay();
}

void motorway_plans_year(World& w) {
    for (MotorwayPlan& p : w.motorway_plans) {
        if (p.state == 0 && p.opens <= w.cal.year) road_impl::lay_motorway_plan(w, p);
        if (p.state == 1) road_impl::build_plan_interchanges(w, p);
    }
}

} // namespace wb
