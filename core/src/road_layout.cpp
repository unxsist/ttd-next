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
    if (top == kRoadMain) return n == 4 && majors >= 2 ? RoadJunctionKind::Lights : RoadJunctionKind::Small;
    // An arterial: a roundabout where its square is free, else lights.
    if (n == 4 && t.track == 0) {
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

i32 road_layout_breaks(const Map& m, i32 x0, i32 y0, i32 x1, i32 y1) {
    i32 n = 0;
    for (i32 y = y0; y <= y1; ++y)
        for (i32 x = x0; x <= x1; ++x)
            if (m.has_tile(x, y) && road_ordinary(m.tile(x, y).road) && road_layout_on(m, x, y) != RoadLayout::Ok) ++n;
    return n;
}

} // namespace wb
