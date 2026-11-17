// Internal interfaces between the simulation's source files. Not installed.
#pragma once

#include "build_rules.h"
#include "wb/balance.h"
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
// Its plans change: give back the track it holds beyond step `keep` (never inside its braking distance).
void train_trim_authority(World& w, u32 index, u32 keep);
u32 train_braking_step(const World& w, u32 index); // the first path step it could still stop on
int train_claim_direction(const World& w, u32 index, PieceRef piece); // which way it holds the piece (0, 1), or -1
void trains_check_crashes(World& w);                // crashes on: trains running on sight that meet another (docs/mechanics/20)
void trains_check_deadlocks(World& w);              // finds rings of trains waiting for each other, and frees them on gentle tiers
// SendBack: can it (exec false), or do it: turn round and head for the nearest earlier stop it can reach.
bool train_send_back(World& w, u32 index, bool exec, u32* station);
u32 train_nearest_depot(const World& w, u32 index);  // the company's depot nearest the train, or kNoId
// TurnTrain (docs/mechanics/03, "Turning round"). May it change ends where it stands (no signal behind it makes its
// track one-way towards it; `against` gets that piece)? And: change ends now (a standing train), heading for its
// current stop if track leads there that way, else the first of its line's stops it can reach.
bool train_may_turn(const World& w, u32 index, PieceRef* against);
bool train_turn_round(World& w, u32 index);
void train_recall(World& w, u32 index, u32 depot);   // off the track and into the depot, stopped

// route.cpp: plans one more leg at the end of the train's path.
bool train_plan_leg(World& w, u32 index, i64* cost_out = nullptr);
// The cheapest way from the piece `start` (not counting it) to a platform of the stop, for
// train `index`. Returns its cost in mm, or -1 when there is none. `refs`, when given,
// receives the pieces after `start` up to and including the first platform piece.
i64 route_cost(World& w, u32 index, PieceRef start, const LineStop& stop, std::vector<PieceRef>* refs);
// The same to the inside of a depot.
i64 route_cost_to_depot(World& w, u32 index, PieceRef start, u32 depot);
// To wherever the train is going now: the depot it is sent to, or its next stop.
i64 route_cost_target(World& w, u32 index, PieceRef start);
PieceRef depot_entry_ref(const Depot& d); // the depot's piece, directed into the depot
bool route_needs_rail(World& w, u32 index, PieceRef start); // night 5: only its rail kind (no wires) stands in the way

// build.cpp: the building commands of slice 1, each with a planner of its own.
bool build_handles(CmdType t);
Plan build_command(World& w, const Command& c, bool exec);
void town_adopt_object(World& w, u32 object_id, i32 reach = balance::kTownReachTiles); // a placed house joins the nearest town within reach
void town_drop_object(World& w, u32 object_id);
void track_clear_after_load(World& w); // night 5: no town building or forest under a big curve's line
// The yards (Tile::yard) of every town tile: after a map is loaded (docs/core/api.md 17.5).
void town_yards_all(World& w);
void town_yards_in(World& w, i32 x0, i32 y0, i32 x1, i32 y1); // the tiles of a rectangle and kYardReach round it
u32 town_nearest(const World& w, i32 x, i32 y);  // the town a tile belongs to, or kNoId

// economy.cpp
void economy_step(World& w);
i64 tile_upkeep(const Tile& t);                         // a year's upkeep of what its owner has on a tile
void upkeep_by_chunk(World& w, i64* upkeep);           // a year's upkeep per company (kMaxCompanies), by chunk, cached                          // once a tick, before the trains
void industries_month(World& w);                      // once an economy month: service, closing, opening (industries.cpp)
void station_update_acceptance(World& w, u32 slot);   // which cargo the buildings in reach want
void stations_update_acceptance(World& w);             // every station's at once
void train_exchange(World& w, u32 index);             // one loading step of a train at a platform
// One loading step (a second) of any vehicle standing at a stop of its line (docs/core/api.md 20.1):
// `id` is its id in the pool of its `mode`, `stop_index` the line stop it stands at.
void carrier_exchange(World& w, Carrier& c, u32 id, u8 mode, u16 stop_index);
i32 carrier_top_speed_mm_s(const World& w, const Carrier& c, u8 mode); // for the rating's speed term
void train_called_at(World& w, u32 index, u32 station_id); // it has come to a stand there
void train_refresh_spec(const World& w, Train& t);    // consist totals, with what it carries
i32 town_want_of(const World& w, const Town& t, u32& amount); // the cargo it wants (or -1) and how much a month

// road_save.cpp: the 'ROAD' block at the end of a save (docs/core/api.md 20.1). Empty when the game has no
// road parts, road lines or road vehicles. The loader gets the save's vehicle type remapping.
constexpr u32 kSaveBlockRoad = 0x44414F52u; // "ROAD"
void road_save_block(const World& w, std::vector<u8>& out);
bool road_load_block(World& w, const u8* data, std::size_t size, const std::vector<u16>& vehicle_map);
constexpr u32 kSaveBlockRoadGeo = 0x4F454752u; // 'RGEO' (docs/core/api.md 24.8): after 'ROAD', before 'WATR'
void road_geo_save_block(const World& w, std::vector<u8>& out);
bool road_geo_load_block(World& w, const u8* data, std::size_t size);
void road_geo_after_old_load(World& w);
void motorway_plans_year(World& w); // lays the motorway plans whose year has come (road.cpp)
void trunk_roads_month(World& w);   // the road authority makes one pair of big towns' road between them arterial (road.cpp)

// road.cpp: road vehicles (docs/core/api.md 20)
void road_vehicle_refresh(const World& w, RoadVehicle& v); // derived fields from its type
i64 road_vehicle_value(const World& w, const RoadVehicle& v); // what it would fetch if sold now
bool road_handles(CmdType t);                                // the commands of docs/core/api.md 20.2
void road_command(World& w, const Command& c, bool exec, Plan& plan); // plans them, and applies when exec and ok
// roadveh.cpp
void road_vehicles_step(World& w);                          // every road vehicle, once a tick, after the trains
void road_vehicles_on_road_change(World& w, bool only_added = false); // only_added: arms were only added (a town's growth)                // roads or stops changed: routes that run over what is gone are planned again
void road_vehicles_close_month(World& w);                   // running costs, the month's books roll over
// build.cpp, for road.cpp
void build_keep_undo(World& w, UndoRecord& rec, const Command& c, i64 money);
void build_clear_loose(World& w, std::vector<u32> tiles, UndoRecord* rec);

// economy.cpp, shared with demand.cpp
i64 cargo_payment(const World& w, const CargoType& ct, i64 n, u32 origin_tile, u32 dest_tile, u32 transit); // spec 07 4.1
void cargo_deliver(World& w, const Station& st, u32 cargo, u32 units, PlaceRef to); // to an industry in reach (`to` first), else the town
bool station_reaches_industry_of(const World& w, const Station& st, const Industry& ind);
bool industry_takes(const IndustryType& it, u32 cargo);
// demand.cpp: destinations and transfers (docs/core/api.md 19)
void demand_set_rule(World& w, u8 rule);
void demand_refresh_tables(World& w); // every place's destinations now (a rule switched on, a map loaded)
// A station receives `n` whole units from a place; under the destinations rule they get
// destinations (and passengers and mail the volume factor). Returns the units that now wait.
u32 demand_receive(World& w, u32 station_slot, u32 cargo, PlaceRef from, u32 n);
void demand_remove_waiting(StationCargo& sc, u32 n); // losses: the newest packets first
void demand_station_update(World& w, u32 station_slot); // at each rating update: re-plan
void demand_exchange(World& w, Carrier& c, u32 id, u8 mode, u16 stop_index); // a vehicle's loading step under destinations (any mode)
void demand_close_month(World& w);
void demand_step(World& w);                              // the places' monthly tables, each at its tick
void demand_save(const World& w, Writer& out);           // the 'DEST' block's payload
bool demand_load(World& w, Reader& r);
void demand_station_groups(const World& w, const StationCargo& sc, std::vector<WaitingGroup>& out);
void demand_flows(const World& w, std::vector<FlowView>& flows, std::vector<std::vector<DestinationView>>* town_dest,
                  std::vector<std::vector<DestinationView>>* industry_dest);
// towns.cpp: towns through the decades (docs/core/api.md 17.5), once a tick
void towns_step(World& w);
void towns_step(World& w, bool spread_months); // false: every town's month on the calendar's tick (map making)
void towns_warm_caches(World& w); // fill the by-chunk caches at load, so no year's end reads the whole map


// ---- Through time (docs/core/api.md 17.2) ----
// A train's age in calendar years, Q16.
inline i64 train_age_q16(const World& w, const Carrier& t) {
    return max_of<i64>(0, (static_cast<i64>(w.cal.year - t.built_year) << 16) + static_cast<i64>(w.cal.year_q16()) - static_cast<i64>(t.built_q16));
}
// The design life and new reliability of a train: its engine's (the first powered vehicle).
inline const VehicleType* train_engine(const World& w, const Carrier& t) {
    for (const u16 v : t.vehicles)
        if (v < w.content->vehicles.size() && w.content->vehicles[v].power_w > 0) return &w.content->vehicles[v];
    return t.vehicles.empty() || t.vehicles[0] >= w.content->vehicles.size() ? nullptr : &w.content->vehicles[t.vehicles[0]];
}
// How far through its design life it is, per mille (1000 at the end, more beyond it).
inline i32 train_life_permille(const World& w, const Carrier& t) {
    const VehicleType* e = train_engine(w, t);
    const i64 life = e != nullptr ? e->life_years : 30;
    return static_cast<i32>(min_of<i64>(4000, train_age_q16(w, t) * 1000 / (life << 16)));
}
// Per mille: the engine's when new, falling to 30 % of it at the end of its life.
inline i32 train_reliability(const World& w, const Carrier& t) {
    const VehicleType* e = train_engine(w, t);
    const i32 fresh = e != nullptr ? e->reliability : 900;
    return fresh * max_of(300, 1000 - 700 * min_of(train_life_permille(w, t), 1000) / 1000) / 1000;
}

// The tier's factors (spec 12 4.2). Without tiers: base prices.
inline i64 scale_permille(i64 v, i32 f) { return (v * f + (v >= 0 ? 500 : -500)) / 1000; }
inline i64 tier_price(const World& w, i64 base) {
    const TierRules* t = w.tier_rules();
    return t != nullptr ? scale_permille(base, t->build_permille) : base;
}
inline i32 tier_rating_start(const World& w) {
    const TierRules* t = w.tier_rules();
    return t != nullptr ? t->rating_start : balance::kRatingStart;
}

inline void world_event(World& w, EventType type, u32 a, u32 b, u32 c = 0, u32 d = 0, i64 value = 0, u8 mode = kModeRail) {
    Event e;
    e.tick = w.tick;
    e.world = w.map.world;
    e.type = type;
    e.a = a;
    e.b = b;
    e.c = c;
    e.d = d;
    e.value = value;
    e.mode = mode;
    if (w.events.size() >= 200000) w.events.clear(); // nobody is draining them
    w.events.push_back(e);
}

} // namespace wb
