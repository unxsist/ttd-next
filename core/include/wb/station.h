// Stations made of parts (docs/core/api.md 20.1, Core 1). PROVISIONAL copy in Core 5's branch
// so aircraft build before Core 1's version lands; Core 1's file replaces it at the merge.
#pragma once

#include "wb/types.h"

namespace wb {

enum StationPartKind : u8 {
    kPartRail = 0,       // views only: platforms stay Station::tiles
    kPartBusStop = 1,
    kPartLorryStop = 2,
    kPartBusBay = 3,
    kPartLorryBay = 4,
    kPartQuay = 5,
    kPartAirport = 6,
};

struct StationPart {
    u8 kind = 0;
    i16 x0 = 0, y0 = 0;
    u16 w = 1, h = 1; // (u16: an airport is up to 284 tiles long)
    u8 rot = 0;
    i16 built_year = 0;
    u32 extra = 0;
};

inline i32 part_reach_tiles(u8 kind) {
    switch (kind) {
    case kPartAirport: return 16;
    default: return 8;
    }
}

} // namespace wb
