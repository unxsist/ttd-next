// wb::Sim: the one interface a front end needs. See docs/core/api.md.
//
// Thread model. One thread (the "simulation thread") calls step(). Any thread
// may call submit(), validate(), snapshot(), drain_events() and state_hash().
// step() publishes an immutable snapshot when it returns; readers get it by
// shared pointer and keep it for as long as they like. Nothing a reader holds
// is ever modified.
#pragma once

#include <array>
#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

#include "wb/command.h"
#include "wb/content.h"
#include "wb/map.h"
#include "wb/present/air.h"
#include "wb/present/pose.h"
#include "wb/present/road_pose.h"
#include "wb/present/ship.h"
#include "wb/world.h"

namespace wb {

struct StationView {
    u32 id = 0;
    std::string name;
    u8 owner = 0;
    std::vector<u32> tiles; // tile indices, ascending
    u32 ref_tile = 0;       // the tile distances are paid from
    u32 town = kNoId;       // its town
    std::vector<StationPart> parts; // its road stops and bays, quays, airport (docs/core/api.md 20.1)
};

struct DepotView {
    u32 id = 0;
    std::string name;
    u8 owner = 0;
    i32 x = 0;     // tile
    i32 y = 0;
    u8 entry = 0;  // Edge its track leaves by (a road depot: its door)
    u8 mode = 0;   // Mode: rail, road (docs/core/api.md 20)
    i32 level = 0; // track level
};

struct IndustryView {
    u32 id = 0;
    std::string name;      // "Madderbridge Colliery"
    u16 type = 0;          // index into Content::industries (its name, asset, footprint, what it makes and takes)
    i32 x = 0;             // its south-west tile
    i32 y = 0;
    i32 level = 0;         // the height its yard stands at
    u32 town = kNoId;
};

struct LineView {
    u32 id = 0;
    std::string name;
    u8 owner = 0;
    i32 speed_limit_mm_s = 0;
    std::vector<LineStop> stops;
    std::vector<u16> consist; // vehicle type indices
    u8 mode = 0;              // Mode (docs/core/api.md 20.1)
};

// The slowly changing part of the world. A new copy is made only when the
// map, the track, a station or a line changes; in between, snapshots share it.
// A town's building (docs/core/api.md 17.5): its look is the map object's type; its weathering and
// details follow the year it went up.
struct BuildingView {
    u32 object = kNoId; // its map object (type, position, rotation, variant in MapSnapshot::map.objects)
    u32 town = kNoId;
    i16 built = 0;      // the calendar year it went up
    i16 era = -1;       // the era of that year (index into Content::eras), -1 when the content has none
};

// A building site: a building replaced, or a new one going up, in stages (Site, SiteStage). The
// engine lays the renewal kit (docs/art/asset-contract.md, "Renewal sites") over the footprint and
// animates it between the ticks: a stage runs from stage_from to stage_to (Snapshot::tick between
// them gives its progress), the whole site from started to finishes.
struct SiteView {
    u32 town = kNoId;
    u32 id = 0;              // per town
    u16 type = 0xFFFF;       // what goes up (index into Content::objects), or kSiteNoType: cleared and left
    u8 rot = 0;              // its rotation (its front faces the road)
    i32 x0 = 0, y0 = 0;      // the tiles it covers, inclusive
    i32 x1 = 0, y1 = 0;
    i32 x_mm = 0, y_mm = 0;  // where the new building's centre will stand (as its map object will)
    i32 level = 0;           // the highest corner under it: the new building's floor
    u8 stage = 0;            // SiteStage: scaffold, demolish, cleared, frame
    u32 stage_from = 0;      // ticks
    u32 stage_to = 0;
    u32 started = 0;
    u32 finishes = 0;
    std::vector<u32> old;    // the map objects it replaces (standing until the demolition begins)
    i16 era = -1;            // the era now: which look of the kit (1900 or 1960)
};

struct MapSnapshot {
    u32 land_revision = 0;  // changes when heights, ground, water or objects change
    u32 track_revision = 0; // changes when track, bridges, tunnels or stations change
    u32 meta_revision = 0;  // changes when lines or names change
    Map map;                // heights, tiles (ground, water, track, platforms), objects, backdrop; map.world is its world
    std::vector<StationView> stations;
    std::vector<LineView> lines;
    std::vector<DepotView> depots;
    std::vector<IndustryView> industries;
    std::vector<BuildingView> buildings; // every town's buildings
    std::vector<SiteView> sites;         // every town's building sites
    ContentPtr content;
};

// ---- What changes every tick (slice 1) ------------------------------------------
struct CargoStatus {
    bool active = false;   // collected here: a train that carries it calls
    bool accepted = false; // deliveries here are paid
    u16 accept_points = 0; // of the 100 needed
    u32 waiting = 0;
    u16 rating = 0;        // 0..1000 (show as per cent)
    u32 loaded_last_month = 0;
    u32 delivered_last_month = 0;
    u32 lost_last_month = 0;
    // Destinations (docs/core/api.md 19.3): what waits, by destination and next stop, largest first.
    std::vector<WaitingGroup> groups;
    u32 transferred_last_month = 0; // units that changed here
};

struct StationStatus {
    u32 id = 0;
    std::vector<CargoStatus> cargo; // one per Content::cargo
    std::vector<u8> slots;          // per part (StationView::parts): bit k set when a vehicle stands at place k (docs/core/api.md 20.3)
};

struct TownStatus {
    u32 id = 0;
    std::string name;
    i32 cx = 0; // centre tile
    i32 cy = 0;
    u32 population = 0;
    u32 houses = 0;
    bool visited = false; // a train has called
    TownMonth month;      // passengers and mail offered and carried, this month so far
    TownMonth last_month;
    // Growth (slice 2).
    i32 service = 0;      // per mille: how well it was served last month (what its growth this month follows)
    u32 grown = 0;        // houses it has built itself
    bool no_room = false; // it could not find a plot for its last house
    i16 want_cargo = -1;  // what it would like (flour), or -1 ...
    u32 want_amount = 0;  // ... how much a month ...
    u32 want_received_last_month = 0; // ... and what it got last month
    // Destinations (docs/core/api.md 19.3): its top places by potential, and any other carried to.
    std::vector<DestinationView> destinations;
};

struct IndustryStatus {
    u32 id = 0;
    struct PerCargo {
        u32 produced_last_month = 0;
        u32 transported_last_month = 0; // what stations took of it
        u32 received_last_month = 0;    // what was delivered to it
        u32 stock = 0;                  // processing: delivered, waiting to be used
        i32 level = 0;                  // primary output: its level, units a month before the era curve (0: not an output)
        i32 made_month = 0;             // ... what it makes a month now (the level by the era curve)
        i32 share3 = -1;                // ... per mille of it carried over the last three months (-1: none made)
    };
    std::vector<PerCargo> cargo; // one per Content::cargo
    // Its life (docs/core/api.md 15.7).
    u8 state = 0;          // IndustryState: open, or closing
    i32 closes_month = 0;  // closing: the economy month it goes
    u8 last_change = 0;    // IndustryChange: why its level last moved
    u8 look = 0;           // IndustryLook: running, struggling (asset_struggling), closed (asset_closed, derelict)
    u8 why = 0;            // IndustryWhy: the one thing to say about it (why_industry gives the sentence) ...
    i16 why_cargo = -1;    // ... and the cargo it is about
    std::vector<DestinationView> destinations; // where its freight goes (docs/core/api.md 19.3)
};

struct LineStatus {
    u32 id = 0;
    u32 trains = 0;
    i64 income_month = 0;
    i64 income_last_month = 0;
    i64 cost_month = 0;       // running costs of its trains
    i64 cost_last_month = 0;
    std::vector<u32> carried_month;      // units delivered, per Content::cargo
    std::vector<u32> carried_last_month;
    i64 leg_income_month = 0;      // of its income: legs that ended in a change (docs/core/api.md 19.3)
    i64 leg_income_last_month = 0;
};

struct CompanyView {
    bool active = false;
    bool unlimited = false;
    i64 money = 0;
    std::string name;
    Books month;      // income and expenses by kind: this economy month so far,
    Books last_month; // the month before,
    Books total;      // and since the game began
    u32 undo_records = 0; // how many of its building commands can still be undone (cmd::undo takes the newest)
};

// The state of the world after `tick` ticks.
// The save bytes of a captured game (Sim::capture), compressed: what Sim::save_state gives.
void encode_state(const World& captured, std::vector<u8>& out);

// A list in the snapshot that successive snapshots share while it has not changed (docs/core/api.md
// 25.7): read it as a const std::vector (size, [], range-for, front, back, data, empty). The simulation
// side writes it through edit(), which copies it first if another snapshot still holds it.
template <class T>
class SharedList {
public:
    using value_type = T;
    using const_iterator = typename std::vector<T>::const_iterator;
    std::size_t size() const { return p_ ? p_->size() : 0; }
    bool empty() const { return size() == 0; }
    const T& operator[](std::size_t i) const { return (*p_)[i]; }
    const T& front() const { return p_->front(); }
    const T& back() const { return p_->back(); }
    const T* data() const { return p_ ? p_->data() : nullptr; }
    const_iterator begin() const { return p_ ? p_->cbegin() : empty_list().cbegin(); }
    const_iterator end() const { return p_ ? p_->cend() : empty_list().cend(); }
    const std::vector<T>& list() const { return p_ ? *p_ : empty_list(); }
    operator const std::vector<T>&() const { return list(); } // (code that copies it into a vector keeps working)
    // The simulation's side.
    std::vector<T>& edit() {
        if (!p_) p_ = std::make_shared<std::vector<T>>();
        else if (p_.use_count() > 1) p_ = std::make_shared<std::vector<T>>(*p_);
        return *p_;
    }
    void share(const SharedList& other) { p_ = other.p_; }
    SharedList& operator=(const std::vector<T>& v) {
        p_ = std::make_shared<std::vector<T>>(v);
        return *this;
    }

private:
    static const std::vector<T>& empty_list() {
        static const std::vector<T> none;
        return none;
    }
    std::shared_ptr<std::vector<T>> p_;
};

struct Snapshot {
    u32 tick = 0;
    // Calendar.
    i32 year = 0;
    i32 day_of_year = 0;   // 0..364
    i32 month = 1;         // 1..12
    i32 day = 1;           // 1..31
    u32 year_q16 = 0;      // fraction of the year elapsed, Q16 (0 = 1 January)
    u32 season_q16 = 0;    // 0 = start of spring (1 March), 0x4000 summer, 0x8000 autumn, 0xC000 winter
    u32 ticks_per_year = 0;
    i32 era = -1;          // index into Content::eras of the calendar year's era, or -1 when the content has none
    bool calendar_frozen = false;

    std::shared_ptr<const MapSnapshot> map;
    std::vector<present::TrainView> trains; // every train that is on the map, and those waiting in depots
    std::vector<present::RoadVehicleView> road_vehicles; // every road vehicle, on the road or in a depot (docs/core/api.md 20.3)
    CompanyView companies[kMaxCompanies];
    // Economy time: months of 3,000 ticks, twelve to the year.
    u32 economy_month = 0;  // months completed since the game began
    u32 month_tick = 0;     // ticks into the current month (0..2999)
    std::vector<StationStatus> stations; // same order as map->stations
    SharedList<TownStatus> towns;          // (shared lists: refreshed every second of game time, and with the map's picture)
    SharedList<LineStatus> lines;        // same order as map->lines
    SharedList<IndustryStatus> industries; // same order as map->industries
    // Destinations and transfers (docs/core/api.md 19).
    u8 demand_rule = 0;                  // kDemandAnywhere or kDemandDestinations
    u8 crashes = 0;                      // the train crash rule (World::crashes): 1 on (docs/mechanics/20-train-crashes.md)
    SharedList<FlowView> flows;          // the demand overlay
    // Signals showing clear at this tick: the directed pieces (PieceRef) whose signal a train's
    // reserved path runs past and whose head has not yet passed. Every other signal on the map
    // (Tile::signals) shows stop.
    std::vector<PieceRef> clear_signals;
    // Aircraft and airports (docs/core/api.md 21).
    std::vector<present::AircraftView> aircraft;
    std::vector<present::AirportView> airports;
    // Water (docs/core/api.md 22.5): every ship (those in shipyards too, not visible), every lock.
    std::vector<present::ShipView> ships;
    std::vector<present::LockView> locks;

    double season() const { return season_q16 / 65536.0; }
    double year_fraction() const { return year_q16 / 65536.0; }
};

class Sim {
public:
    explicit Sim(ContentPtr content);

    // ---- Setting up (simulation thread, or before any thread is started) ----
    bool load_map(std::string_view map_text, std::string* err);
    bool load_state(const u8* data, std::size_t size, std::string* err);
    void new_world(i32 width, i32 height, i32 base_level, u64 seed);

    // ---- Running (simulation thread) ----
    // Advances the simulation by `ticks` ticks (30 ticks are one second of game
    // time at normal speed), applying submitted commands on the way, and
    // publishes a snapshot.
    void step(int ticks = 1);

    // ---- From any thread ----
    void submit(const Command& c);              // applies at the start of the next tick (or on c.tick if later)
    // Both work on a copy of the world taken when the world lock was free (docs/core/api.md 25.5): they
    // never wait for a tick. The copy is refreshed when the track, land or names changed, or half a
    // second of game time has passed, so money and trains' reservations may be that old. submit()
    // checks the command again on the real world when it runs.
    CmdResult validate(const Command& c) const; // cost or the reason for failure
    Plan plan(const Command& c) const;          // the full plan: items to draw, price by kind, every problem
    std::shared_ptr<const Snapshot> snapshot() const;
    void drain_events(std::vector<Event>& out); // appends everything that happened since the last call
    u64 state_hash() const;
    void save_state(std::vector<u8>& out) const;
    // A copy of the running game taken in a moment, under the lock for a few milliseconds: the map's
    // tile and object chunks are shared with the running game, not copied. Encode it on any thread
    // (encode_state, or its hash()) while the game runs on: an autosave of a 32 km map then stalls
    // nobody (docs/core/api.md 21.5). The copy is the state after the last completed tick.
    std::shared_ptr<const World> capture() const;
    u32 tick() const;

    // Direct access for tools and tests. Simulation thread only.
    World& world() { return world_; }
    const World& world() const { return world_; }
    void publish(); // call after changing world() directly

private:
    void publish_locked();
    std::shared_ptr<const World> plan_world() const; // the copy plan() and validate() read

    ContentPtr content_;
    World world_;
    mutable std::mutex world_mutex_; // held while world_ is stepped or read
    mutable std::mutex plan_mutex_;  // guards plan_world_; held while a plan is made on it
    mutable std::shared_ptr<const World> plan_world_;
    mutable std::atomic<bool> plan_dirty_{true}; // the world was loaded or changed directly: copy it afresh
    mutable std::mutex out_mutex_;   // guards the fields below
    std::shared_ptr<const Snapshot> snapshot_;
    std::shared_ptr<const MapSnapshot> map_snapshot_;
    u32 map_snap_tick_ = 0;   // the tick the map's picture was taken
    std::shared_ptr<const Snapshot> last_published_; // (simulation thread) what the slow lists are shared from
    std::array<std::shared_ptr<Snapshot>, 4> recent_{}; // the last few published, for their buffers once nobody else holds them
    std::size_t recent_next_ = 0;
    std::vector<std::vector<PathStep>> path_pool_;  // trains' path windows' buffers
    std::vector<std::vector<RoadStep>> road_pool_;  // road vehicles' path windows' buffers
    std::vector<std::vector<CargoStatus>> cargo_pool_; // stations' cargo lists' buffers
    struct SignalsAhead { // per train slot: the signals its reserved stretch runs past, and what that stretch was
        u32 train = kNoId, head = 0, end = 0, size = 0, track_rev = 0;
        PieceRef first = 0, last = 0;
        std::vector<PieceRef> refs;
    };
    std::vector<SignalsAhead> sig_cache_;
    u32 lists_commands_ = 0;  // World::commands_done when they were last made
    u32 commands_done_ = 0;   // World::commands_done then
    std::vector<Event> events_;
    std::vector<Command> inbox_;
    // The demand overlay and the places' destinations (docs/core/api.md 19.3), gathered once a
    // second of game time and shared by the snapshots between (simulation thread only).
    std::vector<FlowView> flows_cache_;
    std::vector<std::vector<DestinationView>> town_dest_cache_, industry_dest_cache_;
    std::vector<std::vector<WaitingGroup>> groups_cache_; // per station slot and cargo
    std::vector<u32> groups_ids_;                          // the station each slot held when gathered
    u32 flows_tick_ = 0xFFFFFFFFu;
};

} // namespace wb
