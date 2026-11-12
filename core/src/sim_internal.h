// Internal interfaces between the simulation's source files. Not installed.
#pragma once

#include "wb/world.h"

namespace wb {

// command.cpp: validates, and applies when `exec` is set. Validation never changes state.
CmdResult command_apply(World& w, const Command& c, bool exec);

// train.cpp
void train_step(World& w, u32 index);
void train_on_placed(World& w, u32 index);          // decides the first state of a newly placed train
void train_reset_route(World& w, u32 index);        // forget the planned legs, keep what is reserved
void train_update_stops(Train& t);                  // recompute where each leg's stop lies on the path
void trains_on_track_change(World& w);              // revalidate every planned path
void train_release_all(World& w, u32 index);

// route.cpp: plans one more leg at the end of the train's path.
bool train_plan_leg(World& w, u32 index);

inline void world_event(World& w, EventType type, u32 a, u32 b) {
    Event e;
    e.tick = w.tick;
    e.type = type;
    e.a = a;
    e.b = b;
    if (w.events.size() >= 200000) w.events.clear(); // nobody is draining them
    w.events.push_back(e);
}

} // namespace wb
