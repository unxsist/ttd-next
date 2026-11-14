// A big curve's record (docs/core/api.md 8.1): kept in Map::curves and carried by LayTrack.
#pragma once

#include "wb/types.h"

namespace wb {

// A big curve (docs/core/api.md 8.1): a 45 degree turn of a given radius at a corner node, where the
// straight line in (heading `heading`) meets the straight line out (heading `heading + turn`). Its
// tiles hold the staircase of pieces that follows the arc (track.h: curve_walk); trains and the
// screen follow the arc itself.
struct TrackCurve {
    u8 layer = 0;       // Layer: surface or guideway
    u8 heading = 0;     // 0 N, 1 NE ... 7 NW: the way in, towards the corner
    i8 turn = 1;        // +1 a right turn, -1 a left one
    i32 hx = 0, hy = 0; // the corner node (tool::Node, half tiles)
    i32 radius_mm = 0;
};
constexpr bool operator==(const TrackCurve& a, const TrackCurve& b) {
    return a.layer == b.layer && a.heading == b.heading && a.turn == b.turn && a.hx == b.hx && a.hy == b.hy && a.radius_mm == b.radius_mm;
}

} // namespace wb
