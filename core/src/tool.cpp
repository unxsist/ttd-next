// Building tools (wb/tool.h). They read the map and return commands; they change nothing.
#include "wb/tool.h"

namespace wb::tool {

Node nearest_node(i32 x_mm, i32 y_mm) {
    // Nodes lie on a diagonal lattice: of the four edge midpoints of the tile under the point,
    // take the nearest.
    const i32 tx = x_mm >= 0 ? x_mm / kTileMm : -((-x_mm + kTileMm - 1) / kTileMm);
    const i32 ty = y_mm >= 0 ? y_mm / kTileMm : -((-y_mm + kTileMm - 1) / kTileMm);
    const i32 lx = x_mm - tx * kTileMm;
    const i32 ly = y_mm - ty * kTileMm;
    Node best;
    i64 best_d = -1;
    for (int e = 0; e < 4; ++e) {
        const i64 dx = lx - kEdgeHx[e] * kHalfTileMm;
        const i64 dy = ly - kEdgeHy[e] * kHalfTileMm;
        const i64 d = dx * dx + dy * dy;
        if (best_d < 0 || d < best_d) {
            best_d = d;
            best.hx = tx * 2 + kEdgeHx[e];
            best.hy = ty * 2 + kEdgeHy[e];
        }
    }
    return best;
}

Command drag_track(const Map& map, const Content& content, Node from, Node to, const DragOptions& options, Node* reached) {
    (void)map;
    (void)content;
    (void)to;
    (void)options;
    if (reached != nullptr) *reached = from;
    return cmd::lay_track({}); // filled in next
}

Command drag_remove(const Map& map, Node from, Node to, const DragOptions& options) {
    (void)map;
    (void)from;
    (void)to;
    (void)options;
    return cmd::lift_track({}); // filled in next
}

Command platform(const Map& map, i32 x, i32 y, Axis axis, i32 length, u32 station, u8 company) {
    i32 level = map.has_tile(x, y) ? map.tile_high(x, y) : 0;
    if (map.has_tile(x, y) && map.tile(x, y).formation != kFormNone) level = map.tile(x, y).formation_level;
    Command c = cmd::build_platform(x, y, axis, length, level, station);
    c.company = company;
    return c;
}

Command depot(const Map& map, i32 x, i32 y, Edge entry, u8 company) {
    const i32 level = map.has_tile(x, y) ? map.tile_high(x, y) : 0;
    Command c = cmd::build_depot(x, y, entry, level);
    c.company = company;
    return c;
}

} // namespace wb::tool
