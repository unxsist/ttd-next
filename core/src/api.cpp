#include "wb/api.h"

#include "air_internal.h"

#include <utility>

#include "sim_internal.h"
#include "water_internal.h"
#include "wb/mapfile.h"
#include "wb/road.h"

namespace wb {

namespace api_impl {
// A measuring tool's hook (tools/perf/tick): called at the start of each part of publish_locked
// (0 start, 1 stations and statuses, 2 stations, 3 slow lists, 4 trains, 5 road vehicles, 6 air and water,
// 7 end). Null in the game.
void (*publish_probe)(int) = nullptr;
constexpr u32 kHistorySteps = 5; // path steps copied behind the tail and ahead of the head
constexpr std::size_t kMaxPendingEvents = 100000;
} // namespace api_impl

Sim::Sim(ContentPtr content) : content_(std::move(content)) {
    world_.init(content_, 1, 1, 0, 0);
    publish();
}

bool Sim::load_map(std::string_view map_text, std::string* err) {
    std::lock_guard<std::mutex> lock(world_mutex_);
    World loaded;
    if (!map_load_text(loaded, content_, map_text, err)) return false;
    loaded.log = world_.log;
    world_ = std::move(loaded);
    map_snapshot_.reset();
    flows_tick_ = 0xFFFFFFFFu;
    plan_dirty_ = true;
    publish_locked();
    return true;
}

bool Sim::load_state(const u8* data, std::size_t size, std::string* err) {
    std::lock_guard<std::mutex> lock(world_mutex_);
    if (!world_.load_snapshot(data, size, content_, err)) return false;
    map_snapshot_.reset();
    flows_tick_ = 0xFFFFFFFFu;
    plan_dirty_ = true;
    publish_locked();
    return true;
}

void Sim::new_world(i32 width, i32 height, i32 base_level, u64 seed) {
    std::lock_guard<std::mutex> lock(world_mutex_);
    world_.init(content_, width, height, base_level, seed);
    map_snapshot_.reset();
    flows_tick_ = 0xFFFFFFFFu;
    plan_dirty_ = true;
    publish_locked();
}

void Sim::step(int ticks) {
    std::lock_guard<std::mutex> lock(world_mutex_);
    {
        std::lock_guard<std::mutex> out_lock(out_mutex_);
        for (const Command& c : inbox_) world_.submit(c);
        inbox_.clear();
    }
    for (int i = 0; i < ticks; ++i) world_.step();
    publish_locked();
}

void Sim::submit(const Command& c) {
    std::lock_guard<std::mutex> lock(out_mutex_);
    inbox_.push_back(c);
}

// The world plans read: a copy, refreshed only when the world lock is free at the moment (a tick
// that runs long holds the ghost up no longer), and only when it is out of date. Called with
// plan_mutex_ held: planners take turns on the copy (a plan reads it through the command code).
std::shared_ptr<const World> Sim::plan_world() const {
    constexpr u32 kStaleTicks = 15; // half a second of game time: money and reservations move on
    std::unique_lock<std::mutex> lock(world_mutex_, std::try_to_lock);
    if (!lock.owns_lock() && plan_world_ == nullptr) lock.lock(); // the first time: wait once
    if (lock.owns_lock()) {
        const World* w = plan_world_.get();
        const bool stale = w == nullptr || plan_dirty_.exchange(false) || w->track_revision != world_.track_revision || w->land_revision != world_.land_revision ||
                           w->meta_revision != world_.meta_revision || world_.tick - w->tick >= kStaleTicks || world_.tick < w->tick;
        if (stale) {
            auto copy = std::make_shared<World>(world_);
            copy->log = nullptr;
            copy->events.clear();
            plan_world_ = std::move(copy);
        }
    }
    return plan_world_;
}

CmdResult Sim::validate(const Command& c) const {
    std::lock_guard<std::mutex> turn(plan_mutex_);
    return plan_world()->validate(c);
}

Plan Sim::plan(const Command& c) const {
    std::lock_guard<std::mutex> turn(plan_mutex_);
    return plan_world()->plan(c);
}

std::shared_ptr<const Snapshot> Sim::snapshot() const {
    std::lock_guard<std::mutex> lock(out_mutex_);
    return snapshot_;
}

void Sim::drain_events(std::vector<Event>& out) {
    std::lock_guard<std::mutex> lock(out_mutex_);
    out.insert(out.end(), events_.begin(), events_.end());
    events_.clear();
}

// Both work on a capture: the world lock is held only while it is copied (its map chunks shared),
// so the simulation thread is not held up for the seconds a 32 km map takes to encode.
u64 Sim::state_hash() const { return capture()->hash(); }

void Sim::save_state(std::vector<u8>& out) const { encode_state(*capture(), out); }

std::shared_ptr<const World> Sim::capture() const {
    std::lock_guard<std::mutex> lock(world_mutex_);
    auto copy = std::make_shared<World>(world_);
    copy->log = nullptr;
    copy->events.clear();
    return copy;
}

void encode_state(const World& captured, std::vector<u8>& out) { captured.save_snapshot(out); }

u32 Sim::tick() const {
    std::lock_guard<std::mutex> lock(out_mutex_);
    return snapshot_ != nullptr ? snapshot_->tick : 0;
}

// Aircraft and airports for the screen (docs/core/api.md 21).
void publish_air(const World& w, Snapshot& snap) {
    snap.airports.reserve(w.airports.live_count());
    for (u32 k = 0; k < w.airports.slot_count(); ++k) {
        if (!w.airports.alive_at(k)) continue;
        const AirportState& ap = w.airports.at(k);
        present::AirportView v;
        v.station = ap.station;
        v.layout = ap.layout;
        v.x0 = ap.x0;
        v.y0 = ap.y0;
        if (ap.layout < w.content->airports.size()) airport_extent(w.content->airports[ap.layout], ap.rot, v.w, v.h);
        v.rot = ap.rot;
        v.level = ap.level;
        v.built_year = ap.built_year;
        v.lights = w.cal.year >= 1950;
        v.wind_end = ap.wind_end;
        v.wind_heading_deg = static_cast<double>(static_cast<u16>(wind_heading(w, w.economy_month()))) * 360.0 / 65536.0;
        v.runway_busy = ap.runway != kNoId;
        v.stands = static_cast<u16>(ap.stands.size());
        for (const u32 s : ap.stands) v.stands_taken = static_cast<u16>(v.stands_taken + (s != kNoId ? 1 : 0));
        snap.airports.push_back(v);
    }
    snap.aircraft.reserve(w.aircraft.live_count());
    for (u32 i = 0; i < w.aircraft.slot_count(); ++i) {
        if (!w.aircraft.alive_at(i)) continue;
        const Aircraft& a = w.aircraft.at(i);
        present::AircraftView v;
        v.id = w.aircraft.id_at(i);
        v.type = a.type;
        v.owner = a.owner;
        v.line = a.line;
        v.phase = static_cast<u8>(a.phase);
        v.station = a.airport;
        v.next_station = a.dest;
        v.stand = a.stand;
        v.runway_end = a.runway_end;
        v.gear_down = a.gear_down;
        v.on_ground = a.airport != kNoId;
        v.px = a.px;
        v.py = a.py;
        v.pz = a.pz;
        v.prev_px = a.prev_px;
        v.prev_py = a.prev_py;
        v.prev_pz = a.prev_pz;
        v.heading = a.heading;
        v.prev_heading = a.prev_heading;
        v.speed_q = a.speed_q;
        v.climb_q = a.climb_q;
        v.turn = a.turn;
        v.rolled_mm = a.rolled_mm;
        const VehicleType* vt = aircraft_type(w, a);
        for (const CargoLoad& l : a.cargo) {
            if (vt != nullptr && l.cargo == vt->cargo) v.load_passengers += l.amount;
            else v.load_mail += l.amount;
        }
        v.income_month = a.month.income;
        v.income_last_month = a.last_month.income;
        v.income_total = a.income_total;
        v.cost_month = a.month.cost;
        v.cost_last_month = a.last_month.cost;
        v.value = aircraft_value(w, a);
        v.age_years = w.cal.year - a.built_year;
        v.to_hangar = a.to_hangar;
        snap.aircraft.push_back(v);
    }
}

void Sim::publish() {
    std::lock_guard<std::mutex> lock(world_mutex_);
    flows_tick_ = 0xFFFFFFFFu; // the world was changed directly: gather the demand afresh
    plan_dirty_ = true;
    publish_locked();
}

void Sim::publish_locked() {
    using namespace api_impl;
    if (api_impl::publish_probe != nullptr) api_impl::publish_probe(0);
    std::shared_ptr<const MapSnapshot> map_snap = map_snapshot_;
    // The map's picture: at once when track, names or a command changed it; when only the towns' own
    // building moved the land (every few ticks in a busy region), at most every kLandRefreshTicks (a
    // full map picture costs milliseconds on a 32 km map: the buildings' list, the map's chunk table).
    constexpr u32 kLandRefreshTicks = 30; // a second of game time
    const bool land_due = map_snap != nullptr && map_snap->land_revision != world_.land_revision &&
                          (commands_done_ != world_.commands_done || world_.tick < map_snap_tick_ || world_.tick - map_snap_tick_ >= kLandRefreshTicks);
    const bool stale = map_snap == nullptr || land_due || map_snap->track_revision != world_.track_revision || map_snap->meta_revision != world_.meta_revision;
    if (stale) {
        auto fresh = std::make_shared<MapSnapshot>();
        fresh->land_revision = world_.land_revision;
        fresh->track_revision = world_.track_revision;
        fresh->meta_revision = world_.meta_revision;
        fresh->map = world_.map;
        fresh->content = world_.content;
        for (u32 i = 0; i < world_.stations.slot_count(); ++i) {
            if (!world_.stations.alive_at(i)) continue;
            const Station& s = world_.stations.at(i);
            StationView v;
            v.id = world_.stations.id_at(i);
            v.name = s.name;
            v.owner = s.owner;
            v.tiles = s.tiles;
            v.ref_tile = s.ref_tile;
            v.town = s.town;
            v.parts = s.parts;
            fresh->stations.push_back(std::move(v));
        }
        for (u32 i = 0; i < world_.industries.slot_count(); ++i) {
            if (!world_.industries.alive_at(i)) continue;
            const Industry& d = world_.industries.at(i);
            IndustryView v;
            v.id = world_.industries.id_at(i);
            v.name = d.name;
            v.type = d.type;
            v.x = d.x;
            v.y = d.y;
            v.level = d.level;
            v.town = d.town;
            fresh->industries.push_back(std::move(v));
        }
        for (u32 i = 0; i < world_.towns.slot_count(); ++i) {
            if (!world_.towns.alive_at(i)) continue;
            const Town& t = world_.towns.at(i);
            const u32 town = world_.towns.id_at(i);
            for (const House& h : t.houses) {
                BuildingView v;
                v.object = h.object;
                v.town = town;
                v.built = h.built;
                v.era = static_cast<i16>(world_.content != nullptr ? world_.content->era_at(h.built) : -1);
                fresh->buildings.push_back(v);
            }
            for (const Site& s : t.sites) {
                SiteView v;
                v.town = town;
                v.id = s.id;
                v.type = s.type;
                v.rot = s.rot;
                v.x0 = s.x0;
                v.y0 = s.y0;
                v.x1 = s.x1;
                v.y1 = s.y1;
                v.x_mm = (s.x0 + s.x1 + 1) * kHalfTileMm;
                v.y_mm = (s.y0 + s.y1 + 1) * kHalfTileMm;
                for (i32 y = s.y0; y <= s.y1 + 1; ++y)
                    for (i32 x = s.x0; x <= s.x1 + 1; ++x) v.level = max_of(v.level, world_.map.corner(x, y));
                v.stage = s.stage;
                v.stage_from = s.stage_from;
                v.stage_to = s.stage_to;
                v.started = s.started;
                v.finishes = site_finishes(world_, s);
                v.old = s.old;
                v.era = static_cast<i16>(world_.era());
                fresh->sites.push_back(std::move(v));
            }
        }
        for (u32 i = 0; i < world_.depots.slot_count(); ++i) {
            if (!world_.depots.alive_at(i)) continue;
            const Depot& d = world_.depots.at(i);
            DepotView v;
            v.id = world_.depots.id_at(i);
            v.name = d.name;
            v.owner = d.owner;
            v.x = world_.map.tile_x(d.tile);
            v.y = world_.map.tile_y(d.tile);
            v.entry = d.entry;
            v.mode = d.mode;
            v.level = world_.map.tile_at(d.tile).formation_level;
            fresh->depots.push_back(std::move(v));
        }
        for (u32 i = 0; i < world_.lines.slot_count(); ++i) {
            if (!world_.lines.alive_at(i)) continue;
            const Line& l = world_.lines.at(i);
            LineView v;
            v.id = world_.lines.id_at(i);
            v.name = l.name;
            v.owner = l.owner;
            v.speed_limit_mm_s = l.speed_limit_mm_s;
            v.stops = l.stops;
            v.consist = l.consist;
            v.mode = l.mode;
            fresh->lines.push_back(std::move(v));
        }
        map_snap = std::move(fresh);
        map_snap_tick_ = world_.tick;
        commands_done_ = world_.commands_done;
    }

    if (api_impl::publish_probe != nullptr) api_impl::publish_probe(1);
    auto snap = std::make_shared<Snapshot>();
    // Buffers from a snapshot nobody holds any more (the screen has let go of it): the vehicles' path
    // windows and the lists of trains and road vehicles are filled into them, so a busy region does not
    // allocate and free thousands of small vectors every tick (docs/core/api.md 25.7).
    std::vector<present::TrainView> trains_buf;
    std::vector<present::RoadVehicleView> roads_buf;
    for (std::shared_ptr<Snapshot>& old : recent_) {
        if (old == nullptr || old.use_count() != 1) continue;
        for (present::TrainView& tv : old->trains) path_pool_.push_back(std::move(tv.path));
        for (present::RoadVehicleView& rv : old->road_vehicles) road_pool_.push_back(std::move(rv.path));
        for (StationStatus& ss : old->stations) cargo_pool_.push_back(std::move(ss.cargo));
        trains_buf = std::move(old->trains);
        roads_buf = std::move(old->road_vehicles);
        old.reset();
        break;
    }
    trains_buf.clear();
    roads_buf.clear();
    snap->trains = std::move(trains_buf);
    snap->road_vehicles = std::move(roads_buf);
    snap->tick = world_.tick;
    snap->year = world_.cal.year;
    snap->day_of_year = world_.cal.day_of_year();
    calendar_month_day(snap->day_of_year, snap->month, snap->day);
    snap->year_q16 = world_.cal.year_q16();
    snap->season_q16 = world_.cal.season_q16();
    snap->ticks_per_year = world_.cal.den;
    snap->era = world_.era();
    snap->calendar_frozen = world_.cal.frozen;
    snap->map = map_snap;
    for (int i = 0; i < kMaxCompanies; ++i) {
        const Company& c = world_.companies[i];
        snap->companies[i].active = c.active;
        snap->companies[i].unlimited = c.unlimited;
        snap->companies[i].money = c.money;
        snap->companies[i].name = c.name;
        snap->companies[i].month = c.month;
        snap->companies[i].last_month = c.last_month;
        snap->companies[i].total = c.total;
        for (const UndoRecord& u : world_.undo) snap->companies[i].undo_records += u.company == i ? 1u : 0u;
    }
    snap->economy_month = world_.economy_month();
    snap->month_tick = world_.tick % 3000u;
    const std::size_t cargo_kinds = min_of<std::size_t>(world_.content != nullptr ? world_.content->cargo.size() : 0, kMaxCargo);
    // Demand for the screen (docs/core/api.md 19.3) is gathered once a second of game time.
    const bool demand_due = flows_tick_ == 0xFFFFFFFFu || world_.tick < flows_tick_ || world_.tick - flows_tick_ >= static_cast<u32>(kTicksPerSecond) ||
                            (world_.demand_rule == kDemandAnywhere) != flows_cache_.empty();
    if (demand_due) {
        groups_cache_.assign(static_cast<std::size_t>(world_.stations.slot_count()) * kMaxCargo, {});
        groups_ids_.assign(world_.stations.slot_count(), kNoId);
    }
    if (api_impl::publish_probe != nullptr) api_impl::publish_probe(2);
    for (u32 i = 0; i < world_.stations.slot_count(); ++i) {
        if (!world_.stations.alive_at(i)) continue;
        const Station& st = world_.stations.at(i);
        StationStatus v;
        v.id = world_.stations.id_at(i);
        if (!cargo_pool_.empty()) { // a buffer from a snapshot nobody holds any more
            v.cargo = std::move(cargo_pool_.back());
            cargo_pool_.pop_back();
            v.cargo.clear();
        }
        v.cargo.resize(cargo_kinds);
        for (std::size_t c = 0; c < cargo_kinds; ++c) {
            const StationCargo& sc = st.cargo[c];
            CargoStatus& out = v.cargo[c];
            out.active = sc.active;
            out.accepted = sc.accepted;
            out.accept_points = sc.accept_points;
            out.waiting = sc.waiting;
            out.rating = static_cast<u16>(clamp_of(sc.rating, 0, 1000));
            out.loaded_last_month = sc.loaded_last;
            out.delivered_last_month = sc.delivered_last;
            out.lost_last_month = sc.lost_last;
            out.transferred_last_month = sc.transferred_last;
            const std::size_t gi = static_cast<std::size_t>(i) * kMaxCargo + c;
            if (demand_due) {
                groups_ids_[i] = v.id;
                if (!sc.packets.empty()) demand_station_groups(world_, sc, groups_cache_[gi]);
            }
            if (i < groups_ids_.size() && groups_ids_[i] == v.id && gi < groups_cache_.size()) out.groups = groups_cache_[gi];
        }
        v.slots.assign(st.parts.size(), 0);
        snap->stations.push_back(std::move(v));
    }
    if (api_impl::publish_probe != nullptr) api_impl::publish_probe(3);
    // The lists that change slowly (industries, towns, lines, the demand overlay) are made again once a
    // second of game time, when the map's picture is new, or after a command; between, each snapshot
    // shares the last one's (docs/core/api.md 25.7: SharedList).
    const bool lists_due = last_published_ == nullptr || stale || demand_due || lists_commands_ != world_.commands_done;
    if (lists_due) lists_commands_ = world_.commands_done;
    if (!lists_due) {
        snap->industries.share(last_published_->industries);
        snap->towns.share(last_published_->towns);
        snap->lines.share(last_published_->lines);
        snap->flows.share(last_published_->flows);
    }
    std::vector<IndustryStatus>* industries_out = lists_due ? &snap->industries.edit() : nullptr;
    for (u32 i = 0; lists_due && i < world_.industries.slot_count(); ++i) {
        if (!world_.industries.alive_at(i)) continue;
        const Industry& d = world_.industries.at(i);
        IndustryStatus v;
        v.id = world_.industries.id_at(i);
        v.cargo.resize(cargo_kinds);
        for (std::size_t c = 0; c < cargo_kinds; ++c) {
            v.cargo[c].produced_last_month = d.cargo[c].produced_last;
            v.cargo[c].transported_last_month = d.cargo[c].transported_last;
            v.cargo[c].received_last_month = d.cargo[c].received_last;
            v.cargo[c].stock = d.cargo[c].stock;
        }
        const IndustryType& itype = world_.content->industries[d.type];
        if (itype.kind == IndustryKind::Primary)
            for (const CargoAmount& out : itype.produce) {
                if (out.cargo < 0 || static_cast<std::size_t>(out.cargo) >= cargo_kinds) continue;
                IndustryStatus::PerCargo& pc = v.cargo[static_cast<std::size_t>(out.cargo)];
                pc.level = industry_level_of(d, itype, out.cargo);
                pc.made_month = static_cast<i32>(static_cast<i64>(pc.level) * industry_era_permille(itype, world_.cal.year) / 1000);
                pc.share3 = industry_share3(d.cargo[out.cargo]);
            }
        v.state = d.state;
        v.closes_month = d.closes_month;
        v.last_change = d.last_change;
        i32 why_cargo = -1;
        v.why = industry_why(world_, d, why_cargo);
        v.why_cargo = static_cast<i16>(why_cargo);
        // Its look: closed (derelict); struggling while under notice, failing or losing its service; else running.
        if (d.state == kIndustryClosed) v.look = kLookClosed;
        else if (d.state == kIndustryClosing || d.failing_months >= 6 || v.why == kWhyIndFallingDropped || v.why == kWhyIndFallingUnserved || v.why == kWhyIndIdleWorks) v.look = kLookStruggling;
        else v.look = kLookRunning;
        industries_out->push_back(std::move(v));
    }
    snap->demand_rule = world_.demand_rule;
    snap->crashes = world_.crashes;
    if (demand_due) {
        flows_cache_.clear();
        town_dest_cache_.clear();
        industry_dest_cache_.clear();
        demand_flows(world_, flows_cache_, &town_dest_cache_, &industry_dest_cache_);
        flows_tick_ = world_.tick;
    }
    if (lists_due) snap->flows = flows_cache_;
    const std::vector<std::vector<DestinationView>>& town_dest = town_dest_cache_;
    for (std::size_t k = 0; industries_out != nullptr && k < industry_dest_cache_.size() && k < industries_out->size(); ++k) (*industries_out)[k].destinations = industry_dest_cache_[k];
    std::vector<TownStatus>* towns_out = lists_due ? &snap->towns.edit() : nullptr;
    for (u32 i = 0; lists_due && i < world_.towns.slot_count(); ++i) {
        if (!world_.towns.alive_at(i)) continue;
        const Town& town = world_.towns.at(i);
        TownStatus v;
        v.id = world_.towns.id_at(i);
        v.name = town.name;
        v.cx = town.cx;
        v.cy = town.cy;
        v.population = town.population;
        v.houses = static_cast<u32>(town.houses.size());
        v.visited = town.visited;
        v.month = town.month;
        v.last_month = town.last_month;
        v.service = town.service;
        v.grown = town.grown;
        v.no_room = town.no_room;
        v.want_cargo = static_cast<i16>(town_want_of(world_, town, v.want_amount));
        if (v.want_cargo >= 0) v.want_received_last_month = town.received_last[v.want_cargo];
        if (towns_out->size() < town_dest.size()) v.destinations = town_dest[towns_out->size()];
        towns_out->push_back(std::move(v));
    }
    std::vector<LineStatus>* lines_out = lists_due ? &snap->lines.edit() : nullptr;
    for (u32 i = 0; lists_due && i < world_.lines.slot_count(); ++i) {
        if (!world_.lines.alive_at(i)) continue;
        const Line& l = world_.lines.at(i);
        LineStatus v;
        v.id = world_.lines.id_at(i);
        v.income_month = l.month.income;
        v.income_last_month = l.last_month.income;
        v.cost_month = l.month.cost;
        v.cost_last_month = l.last_month.cost;
        v.carried_month.assign(l.carried_month, l.carried_month + cargo_kinds);
        v.carried_last_month.assign(l.carried_last, l.carried_last + cargo_kinds);
        v.leg_income_month = l.leg_income_month;
        v.leg_income_last_month = l.leg_income_last;
        for (u32 k = 0; k < world_.trains.slot_count(); ++k)
            if (world_.trains.alive_at(k) && world_.trains.at(k).line == v.id && world_.trains.at(k).state != TrainState::Limbo) ++v.trains;
        lines_out->push_back(std::move(v));
    }
    water_publish(world_, *snap);
    if (api_impl::publish_probe != nullptr) api_impl::publish_probe(4);
    snap->trains.reserve(world_.trains.live_count());
    for (u32 i = 0; i < world_.trains.slot_count(); ++i) {
        if (!world_.trains.alive_at(i)) continue;
        const Train& t = world_.trains.at(i);
        const bool in_depot = t.state == TrainState::InDepot;
        if (t.state == TrainState::Limbo || (t.path.empty() && !in_depot)) continue;
        present::TrainView v;
        v.id = world_.trains.id_at(i);
        v.state = static_cast<u8>(t.state);
        v.owner = t.owner;
        v.line = t.line;
        v.station = t.last_station;
        v.vehicles = t.vehicles;
        v.reason = static_cast<u8>(t.reason);
        v.depot_target = t.depot_target;
        v.value = train_value(world_, t);
        v.fix = t.fix;
        v.age_years = static_cast<i32>(train_age_q16(world_, t) >> 16);
        if (const VehicleType* e = train_engine(world_, t)) v.life_years = e->life_years;
        v.reliability = train_reliability(world_, t);
        v.wreck_left = t.state == TrainState::Crashed ? t.turn_left : 0;
        v.blocked_by = t.blocked_by;
        v.depot = (in_depot || t.emerging) ? t.depot : kNoId;
        v.vehicle_flags = t.vflags;
        v.vehicle_flags.resize(t.vehicles.size(), 0);
        v.load.assign(t.vehicles.size(), 0);
        for (const CargoLoad& l : t.cargo)
            if (l.vehicle < v.load.size()) v.load[l.vehicle] += l.amount;
        v.income_month = t.month.income;
        v.income_last_month = t.last_month.income;
        v.income_total = t.income_total;
        v.cost_month = t.month.cost;
        v.cost_last_month = t.last_month.cost;
        v.odometer_mm = t.odometer_mm;
        v.length_mm = t.spec.length_mm;
        if (const Line* line = world_.lines.get(t.line); line != nullptr && !line->stops.empty()) {
            const std::size_t stop = (t.leg_count > 0 && t.legs[0].stop != kLegDepot ? t.legs[0].stop : t.next_stop) % line->stops.size();
            if (!world_.depots.valid(t.depot_target)) v.next_station = line->stops[stop].station;
        }
        if (in_depot) { // not on the track yet: it has no place, only a state
            snap->trains.push_back(std::move(v));
            continue;
        }
        if (t.emerging) {
            i64 out = t.head_off;
            for (u32 k = 0; k < t.head_idx; ++k) out += t.path[k].len;
            v.emerged_mm = static_cast<i32>(min_of<i64>(out, 0x7FFFFFFF));
        }
        // Only the stretch of path the train is on, with a little context for the curves.
        const u32 first = t.tail_idx > kHistorySteps ? t.tail_idx - kHistorySteps : 0;
        const u32 held = min_of<u32>(t.res_idx, t.head_idx + 2000); // the track it holds ahead
        const u32 last = min_of<u32>(static_cast<u32>(t.path.size()), max_of(t.head_idx + kHistorySteps, held) + 1);
        v.held_idx = held - first;
        v.wait_ref = t.wait_ref;
        { // the signals its reserved path runs past: looked up again only when that stretch or the track changed
            if (sig_cache_.size() <= i) sig_cache_.resize(i + 1);
            SignalsAhead& sa = sig_cache_[i];
            const u32 end = min_of<u32>(t.res_idx, static_cast<u32>(t.path.size()));
            const bool same = sa.train == v.id && sa.head == t.head_idx && sa.end == end && sa.track_rev == world_.track_revision && sa.size == t.path.size() &&
                              (end == 0 || (sa.first == t.path[t.head_idx < end ? t.head_idx : 0].ref && sa.last == t.path[end - 1].ref));
            if (!same) {
                sa.train = v.id;
                sa.head = t.head_idx;
                sa.end = end;
                sa.track_rev = world_.track_revision;
                sa.size = static_cast<u32>(t.path.size());
                sa.first = end == 0 ? 0u : t.path[t.head_idx < end ? t.head_idx : 0].ref;
                sa.last = end == 0 ? 0u : t.path[end - 1].ref;
                sa.refs.clear();
                for (u32 k = t.head_idx; k < end; ++k)
                    if (piece_has_signal(world_.map, t.path[k].ref)) sa.refs.push_back(t.path[k].ref);
            }
            snap->clear_signals.insert(snap->clear_signals.end(), sa.refs.begin(), sa.refs.end());
        }
        if (!path_pool_.empty()) {
            v.path = std::move(path_pool_.back());
            path_pool_.pop_back();
        }
        v.path.assign(t.path.begin() + first, t.path.begin() + last);
        v.head_idx = t.head_idx - first;
        v.head_off = t.head_off;
        v.frac_q = t.frac_q;
        v.last_move_q = t.last_move_q;
        v.speed_q = t.speed_q;
        v.odometer_mm = t.odometer_mm;
        v.length_mm = t.spec.length_mm;
        snap->trains.push_back(std::move(v));
    }

    // Road vehicles (docs/core/api.md 20.3), and the places they hold at stops.
    if (api_impl::publish_probe != nullptr) api_impl::publish_probe(5);
    snap->road_vehicles.reserve(world_.road_vehicles.live_count());
    for (u32 i = 0; i < world_.road_vehicles.slot_count(); ++i) {
        if (!world_.road_vehicles.alive_at(i)) continue;
        const RoadVehicle& r = world_.road_vehicles.at(i);
        present::RoadVehicleView v;
        v.id = world_.road_vehicles.id_at(i);
        v.state = static_cast<u8>(r.state);
        v.reason = static_cast<u8>(r.reason);
        v.owner = r.owner;
        v.type = r.vehicles.empty() ? static_cast<u16>(0) : r.vehicles[0];
        v.line = r.line;
        v.station = r.last_station;
        v.depot = r.state == RoadState::InDepot || r.state == RoadState::LeavingDepot ? r.depot : kNoId;
        v.depot_target = r.depot_target;
        v.slot = r.slot;
        v.at_stop = r.at_stop;
        if (const Line* line = world_.lines.get(r.line); line != nullptr && !line->stops.empty() && r.depot_target == kNoId)
            v.next_station = line->stops[(r.at_stop ? r.next_stop + 1u : r.next_stop) % line->stops.size()].station;
        // The steps the screen needs: from one behind its tail to some 100 m ahead (not the whole route).
        {
            i64 left = r.length_mm + kRoadHistoryMm - r.head_off;
            u32 k0 = r.head_idx;
            while (left > 0 && k0 > 0) left -= r.path[--k0].len;
            if (k0 > 0) --k0;
            u32 k1 = r.head_idx + 1;
            i64 ahead = r.head_idx < r.path.size() ? r.path[r.head_idx].len - r.head_off : 0;
            while (k1 < r.path.size() && ahead < 100000) ahead += r.path[k1++].len;
            if (!road_pool_.empty()) {
                v.path = std::move(road_pool_.back());
                road_pool_.pop_back();
            }
            if (!r.path.empty()) v.path.assign(r.path.begin() + k0, r.path.begin() + min_of<u32>(k1, static_cast<u32>(r.path.size())));
            else v.path.clear();
            v.head_idx = r.head_idx - k0;
        }
        if (r.goal_idx != kNoId && r.goal_idx < r.path.size() && road_step_on_piece(r.path[r.goal_idx]) && !r.at_stop) {
            i64 d = r.goal_off - (r.goal_idx == r.head_idx ? r.head_off : 0);
            for (u32 k = r.head_idx; k < r.goal_idx && d < 50000; ++k) d += k == r.head_idx ? r.path[k].len - r.head_off : r.path[k].len;
            if (r.goal_idx >= r.head_idx && d >= 0 && d < 50000) v.kerb_ahead_mm = static_cast<i32>(d);
        }
        if (r.at_stop && !r.path.empty() && road_step_on_piece(r.path[r.head_idx])) v.kerb_ahead_mm = 0;
        if (r.kerb_odo >= 0 && r.odometer_mm - r.kerb_odo < 50000) v.kerb_behind_mm = static_cast<i32>(r.odometer_mm - r.kerb_odo);
        v.mlane = r.mlane;
        v.mlane_from = r.mlane_from;
        v.mlane_t = r.mlane_t;
        v.head_off = r.head_off;
        v.last_move_q = r.last_move_q;
        v.speed_q = r.speed_q;
        v.odometer_mm = r.odometer_mm;
        v.length_mm = r.length_mm;
        for (const CargoLoad& l : r.cargo) v.load += l.amount;
        for (const u16 t : r.vehicles)
            if (t < world_.content->vehicles.size()) v.capacity += static_cast<u32>(max_of(world_.content->vehicles[t].capacity, 0));
        v.income_month = r.month.income;
        v.income_last_month = r.last_month.income;
        v.income_total = r.income_total;
        v.cost_month = r.month.cost;
        v.cost_last_month = r.last_month.cost;
        v.value = road_vehicle_value(world_, r);
        v.age_years = static_cast<i32>(train_age_q16(world_, r) >> 16);
        if (const VehicleType* e = train_engine(world_, r)) v.life_years = e->life_years;
        v.reliability = train_reliability(world_, r);
        if (r.at_stop && !r.path.empty()) { // the place it holds
            const u32 ti = r.path[r.head_idx].tile;
            const Tile& t = world_.map.tile_at(ti);
            if (t.station != 0 && world_.stations.alive_at(t.station - 1u)) {
                const Station& st = world_.stations.at(t.station - 1u);
                const u32 sid = world_.stations.id_at(t.station - 1u);
                for (StationStatus& ss : snap->stations) {
                    if (ss.id != sid) continue;
                    for (std::size_t k = 0; k < st.parts.size() && k < ss.slots.size(); ++k)
                        if (st.parts[k].contains(world_.map.tile_x(ti), world_.map.tile_y(ti))) ss.slots[k] = static_cast<u8>(ss.slots[k] | (1u << (r.slot & 7u)));
                    break;
                }
            }
        }
        snap->road_vehicles.push_back(std::move(v));
    }
    if (api_impl::publish_probe != nullptr) api_impl::publish_probe(6);
    publish_air(world_, *snap);

    if (api_impl::publish_probe != nullptr) api_impl::publish_probe(7);
    last_published_ = snap;
    // Kept for their buffers once the screen lets go of them (a few: the screen holds the newest).
    bool kept = false;
    for (std::shared_ptr<Snapshot>& r : recent_)
        if (r == nullptr) {
            r = snap;
            kept = true;
            break;
        }
    if (!kept) {
        recent_[recent_next_] = snap;
        recent_next_ = (recent_next_ + 1) % recent_.size();
    }
    if (path_pool_.size() > 4096) path_pool_.resize(4096); // (bounded: a fleet that shrank)
    if (road_pool_.size() > 8192) road_pool_.resize(8192);
    if (cargo_pool_.size() > 4096) cargo_pool_.resize(4096);
    std::lock_guard<std::mutex> lock(out_mutex_);
    snapshot_ = std::move(snap);
    map_snapshot_ = std::move(map_snap);
    if (events_.size() > kMaxPendingEvents) events_.clear(); // nobody is listening
    events_.insert(events_.end(), world_.events.begin(), world_.events.end());
    world_.events.clear();
}

} // namespace wb
