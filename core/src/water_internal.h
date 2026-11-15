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
constexpr u32 kSaveBlockWater = 0x52544157u; // 'WATR' (as 'ROAD' and 'DEST' are: after the road block, before the destinations, which read the ships' loads)
void water_save_block(const World& w, std::vector<u8>& out);
bool water_load_block(World& w, const u8* data, std::size_t n, const std::vector<u16>& vehicle_map);
struct Snapshot;
void water_publish(const World& w, Snapshot& snap);   // the ships' and locks' views (api.cpp)
void ships_step(World& w);                           // once a tick: the locks at work, then every ship
void ships_close_month(World& w);                    // running costs, the months roll over
Plan ship_command(World& w, const Command& c, bool exec); // quays, shipyards, buying and running ships
void water_sync_parts(World& w);                     // quay parts whose tiles have gone leave their stations
void ship_step(World& w, u32 index);
void ship_exchange(World& w, u32 index);              // a second's loading and unloading at its quay
void ship_called_at(World& w, u32 index, u32 station_id);
namespace water_impl {
Err tile_taken(const Tile& t);                 // track, a road, a station or depot, a building: what water may not be built over
i32 corner_at(const Map& m, i32 x, i32 y, int k); // corner k (0 SW, 1 SE, 2 NE, 3 NW) of tile (x, y)
} // namespace water_impl
// Field boundaries (hedges, walls, fences, gates: edge objects, 8 m long) whose length crosses one of
// the tiles, or comes within `margin` tiles of it, go too (into the undo record). Built-on tiles keep no
// boundary half across them.
void clear_edges_across(World& w, const std::vector<u32>& tiles, i32 margin, UndoRecord& rec);
i64 ship_value_of(const World& w, const Ship& s);          // what a ship would fetch if sold now
bool ship_on_tile(const World& w, i32 x, i32 y);           // a ship stands on or moves over this tile

} // namespace wb
