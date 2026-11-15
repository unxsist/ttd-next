// Internal interfaces of the water code (core/src/water.cpp, ships.cpp). Not installed.
#pragma once

#include <vector>

#include "wb/world.h"

namespace wb {

bool water_handles(CmdType t);                             // canal, lock, quay, shipyard and ship commands
Plan water_command(World& w, const Command& c, bool exec); // plans and, with exec, applies
// After tiles changed: locks whose tiles are gone are dropped, rows of lock tiles without a record get one.
void water_sync_locks(World& w, const std::vector<u32>& changed);
// The optional save block 'WATR': locks (and ships). Empty when there is nothing to keep.
constexpr u32 kSaveBlockWater = 0x57415452u; // 'WATR'
void water_save_block(const World& w, std::vector<u8>& out);
bool water_load_block(World& w, const u8* data, std::size_t n);
struct Snapshot;
void water_publish(const World& w, Snapshot& snap);   // the ships' and locks' views (api.cpp)
void ships_step(World& w);                           // once a tick: the locks at work, then every ship
void ships_close_month(World& w);                    // running costs, the months roll over
Plan ship_command(World& w, const Command& c, bool exec); // quays, shipyards, buying and running ships
void water_sync_parts(World& w);                     // quay parts whose tiles have gone leave their stations
bool ship_on_tile(const World& w, i32 x, i32 y);           // a ship stands on or moves over this tile

} // namespace wb
