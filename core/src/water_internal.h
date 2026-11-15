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
bool ship_on_tile(const World& w, i32 x, i32 y);           // a ship stands on or moves over this tile

} // namespace wb
