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
    if (top == kRoadMain && (n < 4 || majors < 2)) return RoadJunctionKind::Small;
    // A crossroads of two main roads or of an arterial: a roundabout where its square is free (in the country), else lights.
    if (n == 4 && t.track == 0 && (majors == 4 || top >= kRoadArterial)) {
        bool room = true;
        for (u32 e = 0; e < 4 && room; ++e) {
            const i32 ax = x + kEdgeDx[e], ay = y + kEdgeDy[e];
            const u8 back = static_cast<u8>(1u << ((e + 2) & 3u));
            const u16 ar = rl_road(m, ax, ay);
            room = road_ordinary(ar) && road_edges(ar) == (back | (1u << e)) && m.tile(ax, ay).track == 0 && m.tile(ax, ay).station == 0;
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

} // namespace

i32 road_layout_tidy(Map& m, i32 x0, i32 y0, i32 x1, i32 y1) {
    const Map& cm = m;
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
                                if (rl_kept(cm, qx, qy)) continue;
                                const u16 r = cm.tile(qx, qy).road;
                                const i32 score = road_class(r) * 16 + road_arm_count(r) * 2 + (road_arm_count(r) >= 3 ? 8 : 0);
                                if (score < best_score) best_score = score, best = k;
                            }
                            if (best < 0) continue;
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
                        if (!road_ordinary(nr) || (road_edges(nr) & back) == 0 || rl_kept(cm, nx, ny)) continue;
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

i32 road_layout_breaks(const Map& m, i32 x0, i32 y0, i32 x1, i32 y1) {
    i32 n = 0;
    for (i32 y = y0; y <= y1; ++y)
        for (i32 x = x0; x <= x1; ++x)
            if (m.has_tile(x, y) && road_ordinary(m.tile(x, y).road) && road_layout_on(m, x, y) != RoadLayout::Ok) ++n;
    return n;
}

} // namespace wb
