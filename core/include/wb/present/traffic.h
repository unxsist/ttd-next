// Ambient traffic (docs/core/api.md 17.7): how busy each road is, for the engine's carts, cars,
// buses and pods. Presentation only: nothing here is read by the simulation, and the vehicles the
// engine draws are not simulated.
#pragma once

#include <vector>

#include "wb/api.h"

namespace wb::present {

// Vehicles an hour on a road tile, both ways together: what the engine's ambient traffic should
// keep up there. 0 where there is no road. It follows
//   - the year: carts and a few motors in 1850, the motor age rising to its height about 1990,
//     and a little less from 2030 when the pods and the trains take some of it;
//   - the road's class: a lane carries little, a street more, a main road and an arterial most;
//   - the town the road belongs to (the nearest within 64 tiles): the bigger, the busier;
//   - how central it lies in that town: busiest at the centre, a third at its edge, country roads
//     a tenth of that.
i32 road_traffic_per_hour(const Snapshot& s, i32 x, i32 y);

// The same for every tile of the map, row by row (index y * width + x).
void road_traffic(const Snapshot& s, std::vector<u16>& per_tile);

// How much of the road traffic is motor vehicles in a calendar year, per mille (the rest: carts,
// horses, bicycles). The era's vehicle mix is the engine's (docs/art/eras.md 2 to 5).
i32 motor_share_permille(i32 year);

} // namespace wb::present
