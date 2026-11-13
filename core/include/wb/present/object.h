// Where a map object stands and which way it faces, for whoever draws it.
#pragma once

#include "wb/content.h"
#include "wb/map.h"

namespace wb::present {

// Yaw in degrees, counter-clockwise seen from above, to apply to an asset whose
// front faces -y (south) at rest: quarter turns, the free-standing object's fine
// turn (MapObject::fine, 64ths of a quarter turn), and the extra quarter turn
// of an edge object whose asset runs along its Y axis (docs/core/api.md, section 3).
inline double object_yaw_deg(const MapObject& o, const ObjectType& type) {
    double yaw = (o.rot & 3) * 90.0 + o.fine * (90.0 / 64.0);
    if ((type.flags & kObjEdge) != 0 && (type.flags & kObjEdgeAssetY) != 0) yaw += 90.0;
    return yaw;
}

// The height (metres) of a road bridge's road: the land at the two ends of its footprint,
// where the lane meets it. A road bridge (bridge_road_stone_a) is a footprint object standing
// on water tiles; its asset's origin is the middle of the road at road level, so the terrain
// under its middle (the river bed) is the wrong height to put it at. At rotation 0 or 2 the
// road runs north-south and the ends are the corner rows south and north of the footprint.
inline double road_bridge_level_m(const Map& map, const MapObject& o, const ObjectType& type) {
    const bool turned = (o.rot & 1) != 0;
    const i32 fw = turned ? type.fp_h : type.fp_w;
    const i32 fh = turned ? type.fp_w : type.fp_h;
    const i32 x0 = o.x_mm / kTileMm - fw / 2; // footprint, south-west tile
    const i32 y0 = o.y_mm / kTileMm - fh / 2;
    i32 level = 0;
    if (!turned) {
        for (i32 x = x0; x <= x0 + fw; ++x) level = max_of(level, max_of(map.corner(x, y0), map.corner(x, y0 + fh)));
    } else {
        for (i32 y = y0; y <= y0 + fh; ++y) level = max_of(level, max_of(map.corner(x0, y), map.corner(x0 + fw, y)));
    }
    return level;
}

} // namespace wb::present
