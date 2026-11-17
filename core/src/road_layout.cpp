// Junction kinds and the layout rules of the road model (docs/mechanics/14 section 9, night 5): a road is built from
// a small fixed set of parts, like track. Straight and 45 degree pieces; junctions of three kinds (small, lights,
// roundabout) whose arms run straight on for a tile; no four road tiles in a square.
#include <algorithm>

#include "wb/road.h"

namespace wb {

namespace {

u16 rl_road(const Map& m, i32 x, i32 y) { return m.has_tile(x, y) ? m.tile(x, y).road : static_cast<u16>(0); }

// The class of the road beyond each arm of a junction (the junction tile's own class when the arm leads off the map).
int rl_arm_class(const Map& m, i32 x, i32 y, u32 e) {
    const u16 r = rl_road(m, x + kEdgeDx[e], y + kEdgeDy[e]);
    return road_class(r) != kRoadNone ? road_class(r) : road_class(rl_road(m, x, y));
}

} // namespace

RoadJunctionKind road_junction_kind(const Map& m, i32 x, i32 y) {
    if (!m.has_tile(x, y)) return RoadJunctionKind::None;
    const Tile& t = m.tile(x, y);
    if (!road_ordinary(t.road) || road_arm_count(t.road) < 3 || (t.flags & kTileRoadDeck) != 0) return RoadJunctionKind::None;
    const u8 arms = road_edges(t.road);
    int top = 0, majors = 0;
    for (u32 e = 0; e < 4; ++e) {
        if ((arms & (1u << e)) == 0) continue;
        const int c = rl_arm_class(m, x, y, e);
        top = max_of(top, c);
        if (c >= kRoadMain) ++majors;
    }
    top = max_of<int>(top, road_class(t.road));
    const int n = road_arm_count(t.road);
    if (top <= kRoadStreet) return RoadJunctionKind::Small;
    // A junction where only main roads (or an arterial) meet: a roundabout where its square is free (in the country),
    // else lights; a side road onto a main road gives way.
    const bool big = majors == n || (top >= kRoadArterial && majors >= 2);
    if (top == kRoadMain && !big) return RoadJunctionKind::Small; // side streets give way to the main road (lights at every one were a light every 24 m)
    if (t.track == 0 && big) {
        bool room = true;
        for (u32 e = 0; e < 4 && room; ++e) {
            const i32 ax = x + kEdgeDx[e], ay = y + kEdgeDy[e];
            if (!m.has_tile(ax, ay)) {
                room = false;
                break;
            }
            const u8 back = static_cast<u8>(1u << ((e + 2) & 3u));
            const u16 ar = rl_road(m, ax, ay);
            const Tile& at = m.tile(ax, ay);
            if ((arms & (1u << e)) == 0) { // a T's open side: free land, part of the ring's square
                room = ar == 0 && at.track == 0 && at.station == 0 && at.depot == 0 && (at.flags & kTileBlocked) == 0 && at.ground != static_cast<u8>(Ground::Water);
                continue;
            }
            room = road_ordinary(ar) && road_edges(ar) == (back | (1u << e)) && at.track == 0 && at.station == 0;
        }
        for (i32 k = 0; k < 4 && room; ++k) {
            const i32 cx = x + ((k & 1) != 0 ? 1 : -1), cy = y + ((k & 2) != 0 ? 1 : -1);
            if (!m.has_tile(cx, cy)) {
                room = false;
                break;
            }
            const Tile& c = m.tile(cx, cy);
            room = c.road == 0 && c.track == 0 && c.station == 0 && c.depot == 0 && (c.flags & kTileBlocked) == 0 && c.ground != static_cast<u8>(Ground::Water);
        }
        if (room) return RoadJunctionKind::Roundabout;
    }
    return RoadJunctionKind::Lights;
}

RoadLayout road_layout_on(const Map& m, i32 x, i32 y) {
    return road_layout_at([&](i32 qx, i32 qy) { return rl_road(m, qx, qy); }, x, y);
}

namespace {

// A tile the tidy-up leaves alone: track, a station or depot on it, a bridge deck, or an arm whose node a bridge or a
// slip road goes on from.
bool rl_kept(const Map& m, i32 x, i32 y) {
    const Tile& t = m.tile(x, y);
    if (t.track != 0 || t.station != 0 || t.depot != 0 || (t.flags & kTileRoadDeck) != 0 || !road_ordinary(t.road)) return true;
    for (u32 e = 0; e < 4; ++e)
        if ((road_edges(t.road) & (1u << e)) != 0 && road_node_goes_on(m, 2 * x + kEdgeHx[e], 2 * y + kEdgeHy[e])) return true;
    return false;
}

// Takes the arm out by edge e of (x, y) and the arm back from the neighbour.
void rl_cut(Map& m, i32 x, i32 y, u32 e) {
    Tile& t = m.tile(x, y);
    t.road = make_road(road_class(t.road), road_edges(t.road) & ~(1u << e), road_surface(t.road));
    if (road_edges(t.road) == 0) t.road = 0;
    const i32 nx = x + kEdgeDx[e], ny = y + kEdgeDy[e];
    if (!m.has_tile(nx, ny)) return;
    Tile& n = m.tile(nx, ny);
    if (road_class(n.road) == kRoadNone || road_is_motorway(n.road)) return;
    n.road = make_road(road_class(n.road), road_edges(n.road) & ~(1u << ((e + 2) & 3u)), road_surface(n.road));
    if (road_edges(n.road) == 0) n.road = 0;
}

void rl_remove(Map& m, i32 x, i32 y) {
    for (u32 e = 0; e < 4; ++e)
        if ((road_edges(m.tile(x, y).road) & (1u << e)) != 0) rl_cut(m, x, y, e);
    m.tile(x, y).road = 0;
}

// Does the road still join (ax, ay) to (bx, by) without tile `skip` (or without the link from `cut` by edge `cut_e`)?
// A search along arms of at most kJoinedLimit tiles: a way round longer than that counts as none (the tidy-up then
// leaves the break, never a road cut in two).
constexpr i32 kJoinedLimit = 4000;
// The searches' visited set: a small open-addressed table of tile indices (a search sees at most kJoinedLimit tiles),
// emptied after each search by the list of what it holds. No map-sized array (that was 64 MB a call, a call a town).
struct RlSearch {
    static constexpr u32 kSlots = 16384, kEmpty = 0xFFFFFFFFu;
    std::vector<u32> table = std::vector<u32>(kSlots, kEmpty);
    std::vector<u32> queue;
    std::vector<u32> held;
    void clear() {
        for (const u32 h : held) table[h] = kEmpty;
        held.clear();
    }
    // Adds a tile; false when it was there already.
    bool add(u32 ti) {
        u32 h = (ti * 2654435761u) & (kSlots - 1u);
        while (table[h] != kEmpty) {
            if (table[h] == ti) return false;
            h = (h + 1u) & (kSlots - 1u);
        }
        table[h] = ti;
        held.push_back(h);
        return true;
    }
};
bool rl_joined(const Map& m, RlSearch& s, u32 a, u32 b, u32 skip, u32 cut, u32 cut_e) {
    if (a == b) return true;
    s.clear();
    s.queue.clear();
    s.queue.push_back(a);
    s.add(a);
    if (skip != 0xFFFFFFFFu) s.add(skip);
    for (std::size_t k = 0; k < s.queue.size() && static_cast<i32>(s.queue.size()) < kJoinedLimit; ++k) {
        const u32 ti = s.queue[k];
        const i32 x = m.tile_x(ti), y = m.tile_y(ti);
        const u16 r = m.tile_at(ti).road;
        for (u32 e = 0; e < 4; ++e) {
            if ((road_edges(r) & (1u << e)) == 0) continue;
            if ((ti == cut && e == cut_e)) continue;
            const i32 nx = x + kEdgeDx[e], ny = y + kEdgeDy[e];
            if (!m.has_tile(nx, ny)) continue;
            const u32 ni = m.tile_index(nx, ny);
            if (road_class(m.tile_at(ni).road) == kRoadNone) continue;
            if (ni == cut && ((e + 2) & 3u) == cut_e) continue;
            if (ni == b) return true;
            if (!s.add(ni)) continue;
            s.queue.push_back(ni);
        }
    }
    return false;
}
// The road reached from `a` without tile `skip` (or the link cut/cut_e), when it is at most `limit` tiles and holds
// nothing the tidy-up keeps: its tiles in `out`; else false (a big network, or a kept tile in it).
constexpr i32 kStubTiles = 8;
bool rl_small_side(const Map& m, RlSearch& s, u32 a, u32 skip, u32 cut, u32 cut_e, std::vector<u32>& out) {
    s.clear();
    out.clear();
    out.push_back(a);
    s.add(a);
    if (skip != 0xFFFFFFFFu) s.add(skip);
    for (std::size_t k = 0; k < out.size(); ++k) {
        if (static_cast<i32>(out.size()) > kStubTiles) return false;
        const u32 ti = out[k];
        const i32 x = m.tile_x(ti), y = m.tile_y(ti);
        if (rl_kept(m, x, y)) return false;
        const u16 r = m.tile_at(ti).road;
        for (u32 e = 0; e < 4; ++e) {
            if ((road_edges(r) & (1u << e)) == 0 || (ti == cut && e == cut_e)) continue;
            const i32 nx = x + kEdgeDx[e], ny = y + kEdgeDy[e];
            if (!m.has_tile(nx, ny)) continue;
            const u32 ni = m.tile_index(nx, ny);
            if (road_class(m.tile_at(ni).road) == kRoadNone) continue;
            if (ni == cut && ((e + 2) & 3u) == cut_e) continue;
            if (!s.add(ni)) continue;
            out.push_back(ni);
        }
    }
    return static_cast<i32>(out.size()) <= kStubTiles;
}
// May tile (x, y) go without cutting the road in two (its road neighbours still joined to one another)? A side it
// would cut off that is only a short stub (a lane's last few tiles) goes with it: its tiles in `stubs`.
bool rl_may_remove(const Map& m, RlSearch& s, i32 x, i32 y, std::vector<u32>* stubs = nullptr) {
    const u16 r = m.tile(x, y).road;
    const u32 self = m.tile_index(x, y);
    std::vector<u32> big, side;
    if (stubs != nullptr) stubs->clear();
    for (u32 e = 0; e < 4; ++e) {
        if ((road_edges(r) & (1u << e)) == 0 || !m.has_tile(x + kEdgeDx[e], y + kEdgeDy[e])) continue;
        const u32 ni = m.tile_index(x + kEdgeDx[e], y + kEdgeDy[e]);
        if (road_class(m.tile_at(ni).road) == kRoadNone) continue;
        bool joined = false;
        for (const u32 b : big) joined = joined || rl_joined(m, s, b, ni, self, 0xFFFFFFFFu, 0);
        if (joined) continue;
        if (stubs != nullptr && rl_small_side(m, s, ni, self, 0xFFFFFFFFu, 0, side)) {
            stubs->insert(stubs->end(), side.begin(), side.end());
            continue;
        }
        big.push_back(ni);
        if (big.size() > 1) return false;
    }
    return true;
}
// May the link from (x, y) by edge e go (its two tiles still joined another way)?
bool rl_may_cut(const Map& m, RlSearch& s, i32 x, i32 y, u32 e) {
    const i32 nx = x + kEdgeDx[e], ny = y + kEdgeDy[e];
    if (!m.has_tile(nx, ny)) return true;
    return rl_joined(m, s, m.tile_index(x, y), m.tile_index(nx, ny), 0xFFFFFFFFu, m.tile_index(x, y), e);
}

} // namespace

i32 road_layout_tidy(Map& m, i32 x0, i32 y0, i32 x1, i32 y1) {
    const Map& cm = m;
    RlSearch search;
    std::vector<u32> stub_probe;
    x0 = max_of(x0, 0);
    y0 = max_of(y0, 0);
    x1 = min_of(x1, m.width() - 1);
    y1 = min_of(y1, m.height() - 1);
    i32 changed = 0;
    for (int pass = 0; pass < 8; ++pass) {
        i32 now = 0;
        for (i32 y = y0; y <= y1; ++y)
            for (i32 x = x0; x <= x1; ++x) {
                if (!road_ordinary(cm.tile(x, y).road)) continue;
                const RoadLayout l = road_layout_on(cm, x, y);
                if (l == RoadLayout::Ok) continue;
                if (l == RoadLayout::Square) {
                    // The square's tile of the least road goes (a lane before a street before a main road; fewest arms).
                    bool done = false;
                    for (i32 sy = -1; sy <= 0 && !done; ++sy)
                        for (i32 sx = -1; sx <= 0 && !done; ++sx) {
                            bool all = true;
                            for (i32 k = 0; k < 4 && all; ++k) all = m.has_tile(x + sx + (k & 1), y + sy + (k >> 1)) && road_ordinary(cm.tile(x + sx + (k & 1), y + sy + (k >> 1)).road);
                            if (!all) continue;
                            i32 best = -1, best_score = 1 << 20;
                            for (i32 k = 0; k < 4; ++k) {
                                const i32 qx = x + sx + (k & 1), qy = y + sy + (k >> 1);
                                if (rl_kept(cm, qx, qy) || !rl_may_remove(cm, search, qx, qy, &stub_probe)) continue;
                                const u16 r = cm.tile(qx, qy).road;
                                const i32 score = road_class(r) * 16 + road_arm_count(r) * 2 + (road_arm_count(r) >= 3 ? 8 : 0) + static_cast<i32>(stub_probe.size()) * 4;
                                if (score < best_score) best_score = score, best = k;
                            }
                            if (best < 0) continue;
                            rl_may_remove(cm, search, x + sx + (best & 1), y + sy + (best >> 1), &stub_probe);
                            for (const u32 st : stub_probe)
                                if (road_class(cm.tile_at(st).road) != kRoadNone) rl_remove(m, m.tile_x(st), m.tile_y(st));
                            rl_remove(m, x + sx + (best & 1), y + sy + (best >> 1));
                            done = true;
                        }
                    now += done ? 1 : 0;
                    continue;
                }
                // A junction beside this tile (or this one) whose arm touches a junction or bends at once: that arm goes.
                bool done = false;
                for (i32 j = -1; j < 4 && !done; ++j) {
                    const i32 jx = j < 0 ? x : x + kEdgeDx[j], jy = j < 0 ? y : y + kEdgeDy[j];
                    if (!m.has_tile(jx, jy)) continue;
                    const u16 jr = cm.tile(jx, jy).road;
                    if (!road_ordinary(jr) || road_arm_count(jr) < 3) continue;
                    // Is any arm bad? Then the arm to cut is the side road's: the arm to the least road beyond it (a
                    // bad one first among equals), so the road running through keeps going and the side road ends short.
                    bool any_bad = false;
                    for (u32 e = 0; e < 4; ++e) {
                        if ((road_edges(jr) & (1u << e)) == 0 || !m.has_tile(jx + kEdgeDx[e], jy + kEdgeDy[e])) continue;
                        const u16 nr = cm.tile(jx + kEdgeDx[e], jy + kEdgeDy[e]).road;
                        const u32 back = 1u << ((e + 2) & 3u);
                        if (!road_ordinary(nr) || (road_edges(nr) & back) == 0) continue;
                        any_bad = any_bad || road_arm_count(nr) >= 3 || !(road_edges(nr) == back || road_edges(nr) == (back | (1u << e)));
                    }
                    if (!any_bad || rl_kept(cm, jx, jy)) continue;
                    i32 best = -1, best_score = 1 << 20;
                    for (u32 e = 0; e < 4; ++e) {
                        if ((road_edges(jr) & (1u << e)) == 0) continue;
                        const i32 nx = jx + kEdgeDx[e], ny = jy + kEdgeDy[e];
                        if (!m.has_tile(nx, ny)) continue;
                        const u16 nr = cm.tile(nx, ny).road;
                        const u32 back = 1u << ((e + 2) & 3u);
                        if (!road_ordinary(nr) || (road_edges(nr) & back) == 0 || rl_kept(cm, nx, ny) || !rl_may_cut(cm, search, jx, jy, e)) continue;
                        const bool bad = road_arm_count(nr) >= 3 || !(road_edges(nr) == back || road_edges(nr) == (back | (1u << e)));
                        // the arm opposite: does the road run straight through the junction here?
                        const u16 opp = m.has_tile(jx - kEdgeDx[e], jy - kEdgeDy[e]) ? cm.tile(jx - kEdgeDx[e], jy - kEdgeDy[e]).road : static_cast<u16>(0);
                        const bool through = (road_edges(jr) & back) != 0 && road_ordinary(opp);
                        const i32 score = road_class(nr) * 64 + (through ? 16 : 0) + (bad ? 0 : 8) + road_arm_count(nr);
                        if (score < best_score) best_score = score, best = static_cast<i32>(e);
                    }
                    if (best < 0) continue;
                    rl_cut(m, jx, jy, static_cast<u32>(best));
                    done = true;
                }
                now += done ? 1 : 0;
            }
        changed += now;
        if (now == 0) break;
    }
    // Bits of road the cuts left on their own (at most two tiles, joined to nothing else) go.
    for (i32 y = y0; y <= y1; ++y)
        for (i32 x = x0; x <= x1; ++x) {
            const u16 r = cm.tile(x, y).road;
            if (!road_ordinary(r) || road_arm_count(r) > 1 || rl_kept(cm, x, y)) continue;
            const u32 e = road_first_arm(road_edges(r));
            const i32 nx = x + kEdgeDx[e], ny = y + kEdgeDy[e];
            if (!m.has_tile(nx, ny)) continue;
            const u16 nr = cm.tile(nx, ny).road;
            if (road_ordinary(nr) && road_edges(nr) == (1u << ((e + 2) & 3u)) && !rl_kept(cm, nx, ny)) {
                rl_remove(m, x, y);
                rl_remove(m, nx, ny);
                ++changed;
            }
        }
    // Lone road tiles with no arm left, and stubs of one tile into nothing, go.
    for (i32 y = y0; y <= y1; ++y)
        for (i32 x = x0; x <= x1; ++x) {
            Tile& t = m.tile(x, y);
            if (road_class(t.road) != kRoadNone && !road_is_motorway(t.road) && road_edges(t.road) == 0 && t.track == 0 && t.station == 0 && (t.flags & kTileRoadDeck) == 0) t.road = 0;
        }
    return changed;
}

void road_components(const Map& m, std::vector<i32>& comp) {
    const i32 W = m.width(), H = m.height();
    comp.assign(static_cast<std::size_t>(W) * static_cast<std::size_t>(H), -1);
    const auto find = [&](i32 a) {
        i32 r = a;
        while (comp[static_cast<std::size_t>(r)] != r) r = comp[static_cast<std::size_t>(r)];
        while (comp[static_cast<std::size_t>(a)] != r) {
            const i32 nx = comp[static_cast<std::size_t>(a)];
            comp[static_cast<std::size_t>(a)] = r;
            a = nx;
        }
        return r;
    };
    const auto unite = [&](i32 a, i32 b) {
        a = find(a);
        b = find(b);
        if (a != b) comp[static_cast<std::size_t>(max_of(a, b))] = min_of(a, b);
    };
    for (i32 i = 0; i < W * H; ++i)
        if (m.tile_at(static_cast<u32>(i)).road != 0) comp[static_cast<std::size_t>(i)] = i;
    for (i32 y = 0; y < H; ++y)
        for (i32 x = 0; x < W; ++x) {
            const u16 r = m.tile(x, y).road;
            if (r == 0) continue;
            if ((r & 2) != 0 && x + 1 < W && m.tile(x + 1, y).road != 0) unite(y * W + x, y * W + x + 1);
            if ((r & 4) != 0 && y + 1 < H && m.tile(x, y + 1).road != 0) unite(y * W + x, (y + 1) * W + x);
        }
    const auto node_tiles = [&](i32 hx, i32 hy, std::vector<i32>& out) {
        for (i32 dy = -1; dy <= 1; ++dy)
            for (i32 dx = -1; dx <= 1; ++dx) {
                const i32 tx = (hx + dx) / 2, ty = (hy + dy) / 2;
                if (m.has_tile(tx, ty) && m.tile(tx, ty).road != 0 && abs_of(2 * tx + 1 - hx) <= 1 && abs_of(2 * ty + 1 - hy) <= 1) out.push_back(ty * W + tx);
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
    for (i32 i = 0; i < W * H; ++i)
        if (comp[static_cast<std::size_t>(i)] >= 0) comp[static_cast<std::size_t>(i)] = find(i);
}

i32 road_layout_breaks(const Map& m, i32 x0, i32 y0, i32 x1, i32 y1) {
    i32 n = 0;
    for (i32 y = y0; y <= y1; ++y)
        for (i32 x = x0; x <= x1; ++x)
            if (m.has_tile(x, y) && road_ordinary(m.tile(x, y).road) && road_layout_on(m, x, y) != RoadLayout::Ok) ++n;
    return n;
}

} // namespace wb
