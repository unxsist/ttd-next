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

} // namespace wb::present
