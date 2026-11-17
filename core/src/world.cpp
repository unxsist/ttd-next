#include "wb/world.h"

#include "wb/compress.h"

#include <algorithm>
#include <utility>

#include "air_internal.h"
#include "sim_internal.h"
#include "water_internal.h"
#include "wb/balance.h"
#include "wb/text.h"

namespace wb {

// ---- Calendar --------------------------------------------------------------

u32 Calendar::season_q16() const {
    // 1 March is day 59 of 365.
    const u32 spring = static_cast<u32>((59u * 65536u) / static_cast<u32>(kDaysPerYear));
    return (year_q16() + 65536u - spring) & 0xFFFFu;
}

void calendar_month_day(i32 day_of_year, i32& month, i32& day) {
    static const i32 kMonthDays[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    i32 d = clamp_of(day_of_year, 0, kDaysPerYear - 1);
    month = 1;
    for (int m = 0; m < 12; ++m) {
        if (d < kMonthDays[m]) break;
        d -= kMonthDays[m];
        ++month;
    }
    day = d + 1;
}

// ---- Lifecycle -------------------------------------------------------------

void World::init(ContentPtr content_in, i32 width, i32 height, i32 base_level, u64 seed_in) {
    content = std::move(content_in);
    seed = seed_in;
    tick = 0;
    rng.seed(seed_in);
    cal = Calendar();
    map.reset(width, height, base_level);
    stations.clear();
    lines.clear();
    trains.clear();
    towns.clear();
    depots.clear();
    industries.clear();
    airports.clear();
    aircraft.clear();
    road_vehicles.clear();
    ships.clear();
    locks.clear();
    undo.clear();
    undo_seq = 0;
    signalling = 0;
    crashes = 0;
    demand_rule = 0;
    link_counts.clear();
    demand_cache.p.reset();
    tier = content != nullptr && content->default_tier >= 0 ? static_cast<u8>(content->default_tier) : static_cast<u8>(0xFF);
    for (Company& c : companies) c = Company();
    companies[0].active = true;
    companies[0].unlimited = true;
    companies[0].name = "Company";
    queue.clear();
    events.clear();
    rebuild_derived();
}

TrainSpec World::make_spec(const std::vector<u16>& vehicles) const {
    TrainSpec s;
    for (const u16 vi : vehicles) {
        if (content == nullptr || vi >= content->vehicles.size()) continue;
        const VehicleType& v = content->vehicles[vi];
        s.length_mm += v.length_mm;
        if (v.needs > s.needs) s.needs = v.needs;
        s.mass_kg += v.mass_kg;
        s.power_w += v.power_w;
        s.tractive_n += v.tractive_n;
        if (v.max_speed_mm_s > 0 && (s.max_speed_mm_s == 0 || v.max_speed_mm_s < s.max_speed_mm_s))
            s.max_speed_mm_s = v.max_speed_mm_s;
        if (s.brake_mm_s2 == 0 || v.brake_mm_s2 < s.brake_mm_s2) s.brake_mm_s2 = v.brake_mm_s2;
    }
    if (s.max_speed_mm_s == 0) s.max_speed_mm_s = 20000;
    if (s.brake_mm_s2 <= 0) s.brake_mm_s2 = 600;
    if (s.mass_kg <= 0) s.mass_kg = 1000;
    return s;
}

void World::rebuild_derived() {
    graph_dirty = true;
    graph.forget();
    res.reset(map.tile_count());
    upkeep_cache = UpkeepCache();
    road_surface_cache = RoadSurfaceCache();
    if (content != nullptr) { // fill the cache now, so that the first month's end does not read the whole map
        i64 warm[kMaxCompanies] = {};
        upkeep_by_chunk(*this, warm);
        towns_warm_caches(*this);
    }
    for (u32 i = 0; i < road_vehicles.slot_count(); ++i)
        if (road_vehicles.alive_at(i)) road_vehicle_refresh(*this, road_vehicles.at(i));
    for (u32 i = 0; i < trains.slot_count(); ++i) {
        if (!trains.alive_at(i)) continue;
        Train& t = trains.at(i);
        train_refresh_spec(*this, t);
        if (t.state == TrainState::Limbo) continue;
        for (u32 k = t.tail_idx; k <= t.res_idx && k < t.path.size(); ++k) res.try_reserve(t.path[k].ref, i);
    }
}

const TrackGraph& World::track_graph() {
    if (graph_dirty) {
        graph.build(map);
        graph_dirty = false;
    }
    return graph;
}

void World::station_runs(const Station& st, std::vector<PlatformRun>& out) const {
    out.clear();
    if (st.tiles.empty()) return;
    const u16 tag = map.tile_at(st.tiles[0]).station;
    for (const u32 ti : st.tiles) {
        const Tile& t = map.tile_at(ti);
        const u8 pieces = platform_pieces(t);
        const u8 axis = (pieces == piece_bit(kPieceNS)) ? kAxisNS : (pieces == piece_bit(kPieceEW) ? kAxisEW : kAxisNone);
        if (axis == kAxisNone) continue;
        const i32 x = map.tile_x(ti);
        const i32 y = map.tile_y(ti);
        const i32 dx = axis == kAxisEW ? 1 : 0;
        const i32 dy = axis == kAxisNS ? 1 : 0;
        const u8 want = piece_bit(axis_piece(axis));
        if (map.has_tile(x - dx, y - dy)) {
            const Tile& p = map.tile(x - dx, y - dy);
            if (p.station == tag && platform_pieces(p) == want) continue; // not the first tile of its run
        }
        PlatformRun run;
        run.first_tile = ti;
        run.axis = axis;
        run.layer = platform_layer(t);
        i32 cx = x;
        i32 cy = y;
        while (map.has_tile(cx, cy) && map.tile(cx, cy).station == tag && platform_pieces(map.tile(cx, cy)) == want) {
            ++run.tiles;
            cx += dx;
            cy += dy;
        }
        out.push_back(run);
    }
}

i32 path_height_mm(const Map& map, const PathStep& step, i32 off) {
    const i32 zin = ref_entry_mm(map, step.ref);
    const i32 zout = ref_exit_mm(map, step.ref);
    if (zin == zout || step.len == 0) return zin;
    return zin + static_cast<i32>((static_cast<i64>(zout - zin) * off) / step.len);
}

// ---- Running ---------------------------------------------------------------

void World::submit(const Command& c) {
    Command q = c;
    if (q.tick < tick) q.tick = tick;
    std::size_t pos = queue.size();
    while (pos > 0 && queue[pos - 1].tick > q.tick) --pos;
    queue.insert(queue.begin() + static_cast<std::ptrdiff_t>(pos), q);
}

CmdResult World::validate(const Command& c) const {
    // command_apply() with exec == false leaves the world exactly as it found it.
    return command_apply(const_cast<World&>(*this), c, false);
}

Plan World::plan(const Command& c) const {
    if (c.world != map.world) {
        Plan p;
        PlanProblem pr;
        pr.code = Err::OutOfMap;
        p.problems.push_back(pr);
        return p;
    }
    // Until a command has a planner of its own, its plan is its validation: the cost, or the
    // one problem found.
    if (c.company < kMaxCompanies && companies[c.company].active && build_handles(c.type))
        return build_command(const_cast<World&>(*this), c, false);
    if (air_handles(c.type)) return air_command(const_cast<World&>(*this), c, false);
    Plan p;
    const CmdResult r = validate(c);
    p.cost = r.cost;
    p.id = r.id;
    if (c.type == CmdType::SellTrain) {
        p.cost_vehicles = r.cost;
    } else if (c.type == CmdType::BuyTrain) {
        // What the money buys: seats, room for mail, and how long a platform it wants.
        p.cost_vehicles = r.cost;
        if (const Line* line = lines.get(static_cast<u32>(c.a[0])); line != nullptr && content != nullptr) {
            for (const u16 v : line->consist) {
                const VehicleType& vt = content->vehicles[v];
                if (vt.cargo >= 0 && vt.cargo == content->passengers) p.info[0] += vt.capacity;
                if (vt.cargo >= 0 && vt.cargo == content->mail) p.info[1] += vt.capacity;
                p.info[2] += vt.length_mm;
            }
        }
    } else {
        p.cost_track = r.cost;
    }
    if (c.company < kMaxCompanies) p.available = companies[c.company].unlimited ? (static_cast<i64>(1) << 60) : companies[c.company].money;
    if (!r.ok()) {
        PlanProblem pr;
        pr.code = r.err;
        pr.x = r.x;
        pr.y = r.y;
        p.problems.push_back(pr);
    }
    return p;
}

CmdResult World::execute(const Command& c) {
    Command applied = c;
    applied.tick = tick;
    if (log != nullptr) log->push_back(applied);
    ++commands_done;
    return command_apply(*this, applied, true);
}

void World::step() {
    std::size_t due = 0;
    while (due < queue.size() && queue[due].tick <= tick) ++due;
    if (due != 0) {
        const std::vector<Command> batch(queue.begin(), queue.begin() + static_cast<std::ptrdiff_t>(due));
        queue.erase(queue.begin(), queue.begin() + static_cast<std::ptrdiff_t>(due));
        for (const Command& c : batch) execute(c);
    }
    // Then each world in turn, in the order of their ids (one world today: this map's).
    for (const WorldId world_now : {map.world}) {
        (void)world_now;
        step_world();
    }
    if (!cal.frozen) {
        if (++cal.num >= cal.den) {
            cal.num = 0;
            const int was = era();
            ++cal.year;
            if (era() != was) world_event(*this, EventType::EraBegins, static_cast<u32>(era()), static_cast<u32>(cal.year));
        }
    }
    ++tick;
}

// One world's tick: its towns, industries and stations, then its trains.
void World::step_world() {
    economy_step(*this);
    air_step(*this); // aircraft (docs/core/api.md 21)
    const u32 n = trains.slot_count();
    if (signalling == 0) {
        for (u32 i = 0; i < n; ++i)
            if (trains.alive_at(i)) train_step(*this, i);
    } else {
        // Trains that have waited longest for track go first, so that none is passed over for ever.
        std::vector<u64> order;
        order.reserve(n);
        for (u32 i = 0; i < n; ++i)
            if (trains.alive_at(i)) order.push_back((static_cast<u64>(trains.at(i).need_since) << 32) | i);
        std::sort(order.begin(), order.end());
        for (const u64 key : order) {
            const u32 i = static_cast<u32>(key & 0xFFFFFFFFu);
            if (trains.alive_at(i)) train_step(*this, i);
        }
        trains_check_crashes(*this);
        if (tick % balance::kDeadlockCheck == 0) trains_check_deadlocks(*this);
    }
    road_vehicles_step(*this);
    ships_step(*this);
}

// ---- Snapshots and hashing ---------------------------------------------------

namespace world_impl {

constexpr u32 kMagic = 0x56534257u; // "WBSV"

constexpr u32 kTagHedge = 0x47444548u; // 'HEDG': field boundaries (docs/core/api.md 23.3), after 'ROAD', before 'WATR'
constexpr u32 kTagDest = 0x54534544u; // 'DEST': destinations and transfers (demand.cpp)
constexpr u32 kTagWreck = 0x58435257u; // 'WRCX': train crashes (docs/mechanics/20), after 'DEST'

template <class Fn>
void save_block(Writer& w, u32 tag, Fn fn) {
    std::vector<u8> buf;
    Writer o(&buf);
    fn(o);
    w.put_u32(tag);
    w.put_u32(static_cast<u32>(buf.size()));
    w.put_bytes(buf.data(), buf.size());
}

void save_command(Writer& w, const Command& c) {
    w.put_u32(c.tick);
    w.put_u8(c.company);
    w.put_u8(c.world);
    w.put_u8(static_cast<u8>(c.type));
    for (const i32 v : c.a) w.put_i32(v);
    w.put_bytes(c.text, sizeof(c.text));
    w.put_u32(static_cast<u32>(c.ext.size()));
    for (const i32 v : c.ext) w.put_i32(v);
}

void load_command(Reader& r, Command& c) {
    c.tick = r.get_u32();
    c.company = r.get_u8();
    c.world = r.get_u8();
    c.type = static_cast<CmdType>(r.get_u8());
    for (i32& v : c.a) v = r.get_i32();
    r.get_bytes(c.text, sizeof(c.text));
    c.text[sizeof(c.text) - 1] = 0;
    c.ext.resize(r.get_count(4));
    for (i32& v : c.ext) v = r.get_i32();
}

void save_pair(Writer& w, const MoneyPair& p) {
    w.put_i64(p.income);
    w.put_i64(p.cost);
}
void load_pair(Reader& r, MoneyPair& p) {
    p.income = r.get_i64();
    p.cost = r.get_i64();
}
void save_books(Writer& w, const Books& b) {
    w.put_i64(b.income);
    w.put_i64(b.construction);
    w.put_i64(b.vehicles);
    w.put_i64(b.running);
    w.put_i64(b.upkeep);
}
void load_books(Reader& r, Books& b) {
    b.income = r.get_i64();
    b.construction = r.get_i64();
    b.vehicles = r.get_i64();
    b.running = r.get_i64();
    b.upkeep = r.get_i64();
}
void save_town_month(Writer& w, const TownMonth& m) {
    w.put_u32(m.passengers_offered);
    w.put_u32(m.passengers_carried);
    w.put_u32(m.mail_offered);
    w.put_u32(m.mail_carried);
}
void load_town_month(Reader& r, TownMonth& m) {
    m.passengers_offered = r.get_u32();
    m.passengers_carried = r.get_u32();
    m.mail_offered = r.get_u32();
    m.mail_carried = r.get_u32();
}

void save_station(Writer& ww, const Station& s) {
    ww.put_u8(s.world);
    ww.put_str(s.name);
    ww.put_u8(s.owner);
    ww.put_u32(static_cast<u32>(s.tiles.size()));
    for (const u32 ti : s.tiles) ww.put_u32(ti);
    ww.put_u32(s.ref_tile);
    ww.put_u32(s.town);
    for (const StationCargo& c : s.cargo) {
        ww.put_u8(static_cast<u8>((c.active ? 1 : 0) | (c.accepted ? 2 : 0)));
        ww.put_u16(c.accept_points);
        ww.put_u32(c.waiting);
        ww.put_i32(c.rating);
        ww.put_u32(c.since);
        ww.put_u32(c.served_tick);
        ww.put_i32(c.last_age_permille);
        ww.put_u16(c.carry);
        ww.put_i32(c.last_speed_mm_s);
        ww.put_u32(c.loaded_month);
        ww.put_u32(c.loaded_last);
        ww.put_u32(c.delivered_month);
        ww.put_u32(c.delivered_last);
        ww.put_u32(c.lost_month);
        ww.put_u32(c.lost_last);
    }
}
void load_station(Reader& rr, Station& s) {
    s.world = rr.get_u8();
    s.name = rr.get_str();
    s.owner = rr.get_u8();
    s.tiles.resize(rr.get_count(4));
    for (u32& ti : s.tiles) ti = rr.get_u32();
    s.ref_tile = rr.get_u32();
    s.town = rr.get_u32();
    for (StationCargo& c : s.cargo) {
        const u8 bits = rr.get_u8();
        c.active = (bits & 1) != 0;
        c.accepted = (bits & 2) != 0;
        c.accept_points = rr.get_u16();
        c.waiting = rr.get_u32();
        c.rating = rr.get_i32();
        c.since = rr.get_u32();
        c.served_tick = rr.get_u32();
        c.last_age_permille = rr.get_i32();
        c.carry = rr.get_u16();
        c.last_speed_mm_s = rr.get_i32();
        c.loaded_month = rr.get_u32();
        c.loaded_last = rr.get_u32();
        c.delivered_month = rr.get_u32();
        c.delivered_last = rr.get_u32();
        c.lost_month = rr.get_u32();
        c.lost_last = rr.get_u32();
    }
}

void save_line(Writer& ww, const Line& l) {
    ww.put_str(l.name);
    ww.put_u8(l.owner);
    ww.put_i32(l.speed_limit_mm_s);
    ww.put_u32(static_cast<u32>(l.stops.size()));
    for (const LineStop& s : l.stops) {
        ww.put_u32(s.station);
        ww.put_u16(s.platform);
        ww.put_u32(s.dwell_ticks);
    }
    ww.put_u32(static_cast<u32>(l.consist.size()));
    for (const u16 v : l.consist) ww.put_u16(v);
    save_pair(ww, l.month);
    save_pair(ww, l.last_month);
    for (const u32 v : l.carried_month) ww.put_u32(v);
    for (const u32 v : l.carried_last) ww.put_u32(v);
}
void load_line(Reader& rr, Line& l) {
    l.name = rr.get_str();
    l.owner = rr.get_u8();
    l.speed_limit_mm_s = rr.get_i32();
    l.stops.resize(rr.get_count(10));
    for (LineStop& s : l.stops) {
        s.station = rr.get_u32();
        s.platform = rr.get_u16();
        s.dwell_ticks = rr.get_u32();
    }
    l.consist.resize(rr.get_count(2));
    for (u16& v : l.consist) v = rr.get_u16();
    load_pair(rr, l.month);
    load_pair(rr, l.last_month);
    for (u32& v : l.carried_month) v = rr.get_u32();
    for (u32& v : l.carried_last) v = rr.get_u32();
}

void save_town(Writer& ww, const Town& t) {
    ww.put_u8(t.world);
    ww.put_str(t.name);
    ww.put_i32(t.cx);
    ww.put_i32(t.cy);
    ww.put_u32(static_cast<u32>(t.houses.size()));
    for (const House& h : t.houses) {
        ww.put_u32(h.object);
        ww.put_u32(h.tile);
        ww.put_u16(h.population);
        ww.put_u16(h.rem_passengers);
        ww.put_u16(h.rem_mail);
        ww.put_i16(h.built);
    }
    ww.put_u32(t.population);
    save_town_month(ww, t.month);
    save_town_month(ww, t.last_month);
    ww.put_bool(t.visited);
    ww.put_i32(t.budget);
    ww.put_u16(t.steps_left);
    ww.put_u16(t.step_every);
    ww.put_u16(t.step_wait);
    ww.put_i32(t.service);
    ww.put_u32(t.grown);
    ww.put_bool(t.no_room);
    for (const u32 v : t.received_month) ww.put_u32(v);
    for (const u32 v : t.received_last) ww.put_u32(v);
    ww.put_u32(static_cast<u32>(t.plan_roads.size()));
    for (const PlanRoad& p : t.plan_roads) {
        ww.put_i16(p.x);
        ww.put_i16(p.y);
        ww.put_u16(p.road);
        ww.put_u32(p.opens_at);
        ww.put_bool(p.opened);
    }
    for (const std::vector<PlanArea>* list : {&t.plan_blocks, &t.plan_reserves}) {
        ww.put_u32(static_cast<u32>(list->size()));
        for (const PlanArea& a : *list) {
            ww.put_i16(a.x0);
            ww.put_i16(a.y0);
            ww.put_i16(a.x1);
            ww.put_i16(a.y1);
            ww.put_u8(a.kind);
        }
    }
    ww.put_u32(static_cast<u32>(t.sites.size()));
    for (const Site& s : t.sites) {
        ww.put_u32(s.id);
        ww.put_u16(s.type);
        ww.put_u8(s.rot);
        ww.put_i16(s.x0);
        ww.put_i16(s.y0);
        ww.put_i16(s.x1);
        ww.put_i16(s.y1);
        ww.put_u8(s.stage);
        ww.put_u32(s.stage_from);
        ww.put_u32(s.stage_to);
        ww.put_u32(s.started);
        ww.put_u32(static_cast<u32>(s.old.size()));
        for (const u32 o : s.old) ww.put_u32(o);
        ww.put_u16(s.people);
    }
    ww.put_u32(t.next_site);
    ww.put_i32(t.cal_month);
    ww.put_u32(t.trend_base);
    ww.put_i32(t.trend_q16);
    ww.put_i32(t.fortune);
    ww.put_u32(t.target);
    ww.put_u16(t.renew_left);
    ww.put_u16(t.decline_left);
    ww.put_u16(t.pressure);
    ww.put_u16(t.grow_from);
    ww.put_u16(t.spread);
    ww.put_u16(t.streets_left);
}
void load_town(Reader& rr, Town& t) {
    t.world = rr.get_u8();
    t.name = rr.get_str();
    t.cx = rr.get_i32();
    t.cy = rr.get_i32();
    t.houses.resize(rr.get_count(16));
    for (House& h : t.houses) {
        h.object = rr.get_u32();
        h.tile = rr.get_u32();
        h.population = rr.get_u16();
        h.rem_passengers = rr.get_u16();
        h.rem_mail = rr.get_u16();
        h.built = rr.get_i16();
    }
    t.population = rr.get_u32();
    load_town_month(rr, t.month);
    load_town_month(rr, t.last_month);
    t.visited = rr.get_bool();
    t.budget = rr.get_i32();
    t.steps_left = rr.get_u16();
    t.step_every = rr.get_u16();
    t.step_wait = rr.get_u16();
    t.service = rr.get_i32();
    t.grown = rr.get_u32();
    t.no_room = rr.get_bool();
    for (u32& v : t.received_month) v = rr.get_u32();
    for (u32& v : t.received_last) v = rr.get_u32();
    t.plan_roads.resize(rr.get_count(11));
    for (PlanRoad& p : t.plan_roads) {
        p.x = rr.get_i16();
        p.y = rr.get_i16();
        p.road = rr.get_u16();
        p.opens_at = rr.get_u32();
        p.opened = rr.get_bool();
    }
    for (std::vector<PlanArea>* list : {&t.plan_blocks, &t.plan_reserves}) {
        list->resize(rr.get_count(9));
        for (PlanArea& a : *list) {
            a.x0 = rr.get_i16();
            a.y0 = rr.get_i16();
            a.x1 = rr.get_i16();
            a.y1 = rr.get_i16();
            a.kind = rr.get_u8();
        }
    }
    t.sites.resize(rr.get_count(35));
    for (Site& s : t.sites) {
        s.id = rr.get_u32();
        s.type = rr.get_u16();
        s.rot = static_cast<u8>(rr.get_u8() & 3u);
        s.x0 = rr.get_i16();
        s.y0 = rr.get_i16();
        s.x1 = rr.get_i16();
        s.y1 = rr.get_i16();
        s.stage = rr.get_u8();
        s.stage_from = rr.get_u32();
        s.stage_to = rr.get_u32();
        s.started = rr.get_u32();
        s.old.resize(rr.get_count(4));
        for (u32& o : s.old) o = rr.get_u32();
        s.people = rr.get_u16();
    }
    t.next_site = rr.get_u32();
    t.cal_month = rr.get_i32();
    t.trend_base = rr.get_u32();
    t.trend_q16 = rr.get_i32();
    t.fortune = rr.get_i32();
    t.target = rr.get_u32();
    t.renew_left = rr.get_u16();
    t.decline_left = rr.get_u16();
    t.pressure = rr.get_u16();
    t.grow_from = rr.get_u16();
    t.spread = rr.get_u16();
    t.streets_left = rr.get_u16();
}

void save_industry(Writer& ww, const Industry& d) {
    ww.put_u8(d.world);
    ww.put_str(d.name);
    ww.put_u16(d.type);
    ww.put_i32(d.x);
    ww.put_i32(d.y);
    ww.put_i32(d.level);
    ww.put_u32(d.town);
    ww.put_u16(d.cap_rem);
    for (const IndustryCargo& c : d.cargo) {
        for (const u32 v : {c.produced_month, c.produced_last, c.transported_month, c.transported_last, c.received_month, c.received_last, c.stock}) ww.put_u32(v);
        ww.put_u16(c.rem);
        ww.put_i32(c.level);
        ww.put_i32(c.good_month);
        for (int k = 0; k < 3; ++k) {
            ww.put_u32(c.prod3[k]);
            ww.put_u32(c.trans3[k]);
        }
    }
    ww.put_u8(d.state);
    ww.put_i32(d.closes_month);
    ww.put_u16(d.failing_months);
    ww.put_u16(d.ok_months);
    ww.put_i32(d.opened_month);
    ww.put_u8(d.last_change);
}
void load_industry(Reader& rr, Industry& d) {
    d.world = rr.get_u8();
    d.name = rr.get_str();
    d.type = rr.get_u16();
    d.x = rr.get_i32();
    d.y = rr.get_i32();
    d.level = rr.get_i32();
    d.town = rr.get_u32();
    d.cap_rem = rr.get_u16();
    for (IndustryCargo& c : d.cargo) {
        for (u32* v : {&c.produced_month, &c.produced_last, &c.transported_month, &c.transported_last, &c.received_month, &c.received_last, &c.stock}) *v = rr.get_u32();
        c.rem = rr.get_u16();
        c.level = rr.get_i32();
        c.good_month = rr.get_i32();
        for (int k = 0; k < 3; ++k) {
            c.prod3[k] = rr.get_u32();
            c.trans3[k] = rr.get_u32();
        }
    }
    d.state = rr.get_u8();
    d.closes_month = rr.get_i32();
    d.failing_months = rr.get_u16();
    d.ok_months = rr.get_u16();
    d.opened_month = rr.get_i32();
    d.last_change = rr.get_u8();
}

void save_depot(Writer& ww, const Depot& d) {
    ww.put_u8(d.world);
    ww.put_str(d.name);
    ww.put_u8(d.owner);
    ww.put_u32(d.tile);
    ww.put_u8(d.entry);
}
void load_depot(Reader& rr, Depot& d) {
    d.world = rr.get_u8();
    d.name = rr.get_str();
    d.owner = rr.get_u8();
    d.tile = rr.get_u32();
    d.entry = static_cast<u8>(rr.get_u8() & 3u);
}

void save_object(Writer& ww, const MapObject& o) {
    ww.put_u16(o.type);
    ww.put_u8(static_cast<u8>(o.rot | (o.fine << 2)));
    ww.put_i32(o.x_mm);
    ww.put_i32(o.y_mm);
    ww.put_u32(o.variant);
}
void load_object(Reader& rr, MapObject& o) {
    o.type = rr.get_u16();
    const u8 turn = rr.get_u8();
    o.rot = static_cast<u8>(turn & 3u);
    o.fine = static_cast<u8>(turn >> 2);
    o.x_mm = rr.get_i32();
    o.y_mm = rr.get_i32();
    o.variant = rr.get_u32();
}
void save_undo(Writer& w, const UndoRecord& u) {
    w.put_u32(u.seq);
    w.put_u8(u.company);
    w.put_u8(u.type);
    w.put_u32(u.tick);
    w.put_i64(u.money);
    w.put_u32(static_cast<u32>(u.tiles.size()));
    for (const UndoTile& t : u.tiles) {
        w.put_u32(t.index);
        tile_save(w, t.before);
        tile_save(w, t.after);
    }
    w.put_u32(static_cast<u32>(u.corners.size()));
    for (const UndoCorner& c : u.corners) {
        w.put_i16(c.x);
        w.put_i16(c.y);
        w.put_i8(c.before);
        w.put_i8(c.after);
    }
    w.put_u32(static_cast<u32>(u.objects.size()));
    for (const UndoObject& o : u.objects) {
        w.put_u32(o.id);
        save_object(w, o.object);
    }
    w.put_u32(u.station);
    w.put_u32(u.depot);
    w.put_u8(u.has_curves ? 1 : 0);
    w.put_u32(static_cast<u32>(u.curves.size()));
    for (const TrackCurve& c : u.curves) {
        w.put_u8(c.layer);
        w.put_u8(c.heading);
        w.put_i8(c.turn);
        w.put_i32(c.hx);
        w.put_i32(c.hy);
        w.put_i32(c.radius_mm);
    }
}
void load_undo(Reader& r, UndoRecord& u) {
    u.seq = r.get_u32();
    u.company = r.get_u8();
    u.type = r.get_u8();
    u.tick = r.get_u32();
    u.money = r.get_i64();
    u.tiles.resize(r.get_count(46));
    for (UndoTile& t : u.tiles) {
        t.index = r.get_u32();
        tile_load(r, t.before);
        tile_load(r, t.after);
    }
    u.corners.resize(r.get_count(6));
    for (UndoCorner& c : u.corners) {
        c.x = r.get_i16();
        c.y = r.get_i16();
        c.before = r.get_i8();
        c.after = r.get_i8();
    }
    u.objects.resize(r.get_count(19));
    for (UndoObject& o : u.objects) {
        o.id = r.get_u32();
        load_object(r, o.object);
    }
    u.station = r.get_u32();
    u.depot = r.get_u32();
    u.has_curves = r.get_u8() != 0;
    u.curves.resize(r.get_count(15));
    for (TrackCurve& c : u.curves) {
        c.layer = r.get_u8();
        c.heading = r.get_u8();
        c.turn = r.get_i8();
        c.hx = r.get_i32();
        c.hy = r.get_i32();
        c.radius_mm = r.get_i32();
    }
    if (u.company >= kMaxCompanies) r.fail();
}

void save_train(Writer& w, const Train& t) {
    w.put_u8(t.world);
    w.put_u8(t.owner);
    w.put_u8(static_cast<u8>(t.state));
    w.put_u32(t.line);
    w.put_u32(static_cast<u32>(t.vehicles.size()));
    for (const u16 v : t.vehicles) w.put_u16(v);
    w.put_u32(static_cast<u32>(t.path.size()));
    for (const PathStep& s : t.path) {
        w.put_u32(s.ref);
        w.put_u16(s.len);
        w.put_u16(s.kink);
        w.put_u16(s.radius_m);
    }
    w.put_u32(t.head_idx);
    w.put_i32(t.head_off);
    w.put_u32(t.frac_q);
    w.put_i32(t.speed_q);
    w.put_i64(t.odometer_mm);
    w.put_i32(t.last_move_q);
    w.put_u32(t.tail_idx);
    w.put_u32(t.res_idx);
    w.put_u8(t.leg_count);
    for (const Leg& l : t.legs) {
        w.put_u16(l.stop);
        w.put_u32(l.run_first);
        w.put_u32(l.run_last);
        w.put_u32(l.stop_idx);
        w.put_i32(l.stop_off);
    }
    w.put_u16(t.next_stop);
    w.put_u32(t.last_station);
    w.put_u32(t.dwell_left);
    w.put_u32(t.retry_in);
    w.put_u32(static_cast<u32>(t.vflags.size()));
    w.put_bytes(t.vflags.data(), t.vflags.size());
    w.put_u32(static_cast<u32>(t.cargo.size()));
    for (const CargoLoad& l : t.cargo) {
        w.put_u8(l.vehicle);
        w.put_u8(l.cargo);
        w.put_u16(l.amount);
        w.put_u32(l.origin_station);
        w.put_u32(l.origin_tile);
        w.put_u32(l.loaded_tick);
    }
    w.put_u32(t.depot);
    w.put_u8(static_cast<u8>(t.reason));
    w.put_u32(t.blocked_by);
    w.put_u32(t.turn_left);
    w.put_u32(t.stood);
    w.put_u8(static_cast<u8>((t.loaded_last_step ? 1 : 0) | (t.emerging ? 2 : 0) | (t.at_stop ? 4 : 0) | (t.auto_dwell ? 8 : 0) |
                             (t.turned ? 16 : 0) | (t.claimed ? 32 : 0) | (t.deadlocked ? 64 : 0)));
    save_pair(w, t.month);
    save_pair(w, t.last_month);
    w.put_i64(t.income_total);
    w.put_u32(t.need_since);
    w.put_u32(t.wait_ref);
    w.put_u32(t.depot_target);
    w.put_u8(static_cast<u8>((t.hold ? 1 : 0) | (t.ever_left ? 2 : 0) | (t.turn_asked ? 4 : 0))); // (bit 2: older saves have none)
    w.put_u32(t.deadlock_tick);
    w.put_u8(t.fix);
    w.put_i32(t.built_year);
    w.put_u32(t.built_q16);
    w.put_u32(t.breakdown_stop);
    w.put_u32(t.breakdown_slow);
    w.put_i64(t.price_paid);
    w.put_u32(t.built_tick);
}

void load_train(Reader& r, Train& t) {
    t.world = r.get_u8();
    t.owner = r.get_u8();
    t.state = static_cast<TrainState>(r.get_u8());
    t.line = r.get_u32();
    t.vehicles.resize(r.get_count(2));
    for (u16& v : t.vehicles) v = r.get_u16();
    t.path.resize(r.get_count(10));
    for (PathStep& s : t.path) {
        s.ref = r.get_u32();
        s.len = r.get_u16();
        s.kink = r.get_u16();
        s.radius_m = r.get_u16();
    }
    t.head_idx = r.get_u32();
    t.head_off = r.get_i32();
    t.frac_q = r.get_u32();
    t.speed_q = r.get_i32();
    t.odometer_mm = r.get_i64();
    t.last_move_q = r.get_i32();
    t.tail_idx = r.get_u32();
    t.res_idx = r.get_u32();
    t.leg_count = r.get_u8();
    for (Leg& l : t.legs) {
        l.stop = r.get_u16();
        l.run_first = r.get_u32();
        l.run_last = r.get_u32();
        l.stop_idx = r.get_u32();
        l.stop_off = r.get_i32();
    }
    t.next_stop = r.get_u16();
    t.last_station = r.get_u32();
    t.dwell_left = r.get_u32();
    t.retry_in = r.get_u32();
    t.vflags.resize(r.get_count(1));
    r.get_bytes(t.vflags.data(), t.vflags.size());
    t.cargo.resize(r.get_count(16));
    for (CargoLoad& l : t.cargo) {
        l.vehicle = r.get_u8();
        l.cargo = r.get_u8();
        l.amount = r.get_u16();
        l.origin_station = r.get_u32();
        l.origin_tile = r.get_u32();
        l.loaded_tick = r.get_u32();
        if (l.cargo >= kMaxCargo) r.fail();
    }
    t.depot = r.get_u32();
    t.reason = static_cast<WaitReason>(r.get_u8());
    t.blocked_by = r.get_u32();
    t.turn_left = r.get_u32();
    t.stood = r.get_u32();
    const u8 bits = r.get_u8();
    t.loaded_last_step = (bits & 1) != 0;
    t.emerging = (bits & 2) != 0;
    t.at_stop = (bits & 4) != 0;
    t.auto_dwell = (bits & 8) != 0;
    t.turned = (bits & 16) != 0;
    t.claimed = (bits & 32) != 0;
    t.deadlocked = (bits & 64) != 0;
    load_pair(r, t.month);
    load_pair(r, t.last_month);
    t.income_total = r.get_i64();
    t.need_since = r.get_u32();
    t.wait_ref = r.get_u32();
    t.depot_target = r.get_u32();
    const u8 more = r.get_u8();
    t.hold = (more & 1) != 0;
    t.ever_left = (more & 2) != 0;
    t.turn_asked = (more & 4) != 0;
    t.deadlock_tick = r.get_u32();
    t.fix = r.get_u8();
    t.built_year = r.get_i32();
    t.built_q16 = r.get_u32();
    t.breakdown_stop = r.get_u32();
    t.breakdown_slow = r.get_u32();
    t.price_paid = r.get_i64();
    t.built_tick = r.get_u32();
    if (t.vflags.size() != t.vehicles.size()) t.vflags.assign(t.vehicles.size(), 0);
    // Reject states that would index outside the path.
    const u32 n = static_cast<u32>(t.path.size());
    if (t.state != TrainState::Limbo && t.state != TrainState::InDepot) {
        if (n == 0 || t.head_idx >= n || t.tail_idx > t.head_idx || t.res_idx < t.head_idx || t.res_idx >= n ||
            t.leg_count > 2)
            r.fail();
        for (u32 k = 0; k < t.leg_count && k < 2; ++k)
            if (t.legs[k].run_last >= n || t.legs[k].stop_idx >= n || t.legs[k].run_first > t.legs[k].run_last) r.fail();
    }
}

} // namespace world_impl

void World::save(Writer& w) const {
    w.put_u64(content != nullptr ? content->hash : 0);
    w.put_u64(seed);
    w.put_u32(tick);
    for (const u64 v : rng.s) w.put_u64(v);
    w.put_i32(cal.year);
    w.put_u32(cal.num);
    w.put_u32(cal.den);
    w.put_bool(cal.frozen);
    map.save(w);
    stations.save(w, world_impl::save_station);
    lines.save(w, world_impl::save_line);
    trains.save(w, world_impl::save_train);
    towns.save(w, world_impl::save_town);
    depots.save(w, world_impl::save_depot);
    industries.save(w, world_impl::save_industry);
    w.put_u8(signalling);
    w.put_u8(tier);
    w.put_u32(undo_seq);
    w.put_u32(static_cast<u32>(undo.size()));
    for (const UndoRecord& u : undo) world_impl::save_undo(w, u);
    for (const Company& c : companies) {
        w.put_str(c.name);
        w.put_i64(c.money);
        w.put_bool(c.active);
        w.put_bool(c.unlimited);
        world_impl::save_books(w, c.month);
        world_impl::save_books(w, c.last_month);
        world_impl::save_books(w, c.total);
        w.put_i64(c.upkeep_carry);
    }
    w.put_u32(static_cast<u32>(queue.size()));
    for (const Command& c : queue) world_impl::save_command(w, c);
    // Tagged blocks (u32 tag, u32 byte count, payload) in ascending tag order, each only when it
    // has something to say: a game without them keeps its exact stream and hash.
    std::vector<u8> road;
    road_save_block(*this, road); // 'ROAD' (docs/core/api.md 20.1): empty without road parts, road lines and road vehicles
    if (!road.empty()) {
        w.put_u32(kSaveBlockRoad);
        w.put_u32(static_cast<u32>(road.size()));
        w.put_bytes(road.data(), road.size());
    }
    // 'HEDG' (0x47444548, docs/core/api.md 23.3): the field boundaries, one byte a tile, only when there are any.
    {
        bool any = false;
        for (u32 i = 0; i < map.tile_count() && !any; ++i) any = map.tile_at(i).hedge != 0;
        if (any)
            world_impl::save_block(w, world_impl::kTagHedge, [&](Writer& o) {
                std::vector<u8> row(static_cast<std::size_t>(map.width()));
                for (i32 y = 0; y < map.height(); ++y) {
                    for (i32 x = 0; x < map.width(); ++x) row[static_cast<std::size_t>(x)] = map.tile(x, y).hedge;
                    o.put_bytes(row.data(), row.size());
                }
            });
    }
    {
        std::vector<u8> block;
        road_geo_save_block(*this, block); // 'RGEO' (0x4F454752): road curves and the road vehicles' step geometry
        if (!block.empty()) world_impl::save_block(w, kSaveBlockRoadGeo, [&](Writer& o) { o.put_bytes(block.data(), block.size()); });
    }
    // 'WATR' (0x52544157), 'AIRS' (0x53524941), then 'DEST', whose cargo records follow the ships and aircraft.
    {
        std::vector<u8> block;
        water_save_block(*this, block);
        if (!block.empty()) world_impl::save_block(w, kSaveBlockWater, [&](Writer& o) { o.put_bytes(block.data(), block.size()); });
    }
    { // 'AIRS': before 'DEST', whose cargo records follow the aircraft
        std::vector<u8> block;
        air_save_block(*this, block);
        if (!block.empty()) world_impl::save_block(w, kSaveBlockAir, [&](Writer& o) { o.put_bytes(block.data(), block.size()); });
    }
    if (demand_rule != 0) world_impl::save_block(w, world_impl::kTagDest, [&](Writer& o) { demand_save(*this, o); });
    // 'WRCX' (0x58435257, docs/mechanics/20-train-crashes.md): the crash rule and the trains running on sight,
    // only when there is something to keep (older saves and the goldens stay as they were).
    {
        std::vector<u32> sight;
        for (u32 i = 0; i < trains.slot_count(); ++i)
            if (trains.alive_at(i) && trains.at(i).on_sight) sight.push_back(trains.id_at(i));
        if (crashes != 0 || !sight.empty())
            world_impl::save_block(w, world_impl::kTagWreck, [&](Writer& o) {
                o.put_u8(crashes);
                o.put_u32(static_cast<u32>(sight.size()));
                for (const u32 id : sight) o.put_u32(id);
            });
    }
}

u64 World::hash() const {
    Hasher64 h(0x57415942494C4Cull);
    Writer w(&h);
    save(w);
    return h.finish();
}

void World::save_snapshot(std::vector<u8>& out) const {
    std::vector<u8> raw;
    save_snapshot_raw(raw);
    compress(raw.data(), raw.size(), out); // a save is compressed (wb/compress.h); the state hash is of the raw state
}

void World::save_snapshot_raw(std::vector<u8>& out) const {
    out.clear();
    Writer w(&out);
    w.put_u32(world_impl::kMagic);
    w.put_u32(kSnapshotVersion);
    // The id tables let a newer build with reordered content remap indices.
    const std::size_t no = content != nullptr ? content->objects.size() : 0;
    const std::size_t nv = content != nullptr ? content->vehicles.size() : 0;
    w.put_u32(static_cast<u32>(no));
    for (std::size_t i = 0; i < no; ++i) w.put_str(content->objects[i].id);
    w.put_u32(static_cast<u32>(nv));
    for (std::size_t i = 0; i < nv; ++i) w.put_str(content->vehicles[i].id);
    const std::size_t nc = content != nullptr ? content->cargo.size() : 0;
    const std::size_t nb = content != nullptr ? content->bridges.size() : 0;
    const std::size_t ni = content != nullptr ? content->industries.size() : 0;
    w.put_u32(static_cast<u32>(nc));
    for (std::size_t i = 0; i < nc; ++i) w.put_str(content->cargo[i].id);
    w.put_u32(static_cast<u32>(nb));
    for (std::size_t i = 0; i < nb; ++i) w.put_str(content->bridges[i].id);
    w.put_u32(static_cast<u32>(ni));
    for (std::size_t i = 0; i < ni; ++i) w.put_str(content->industries[i].id);
    const std::size_t nt = content != nullptr ? content->tiers.size() : 0;
    w.put_u32(static_cast<u32>(nt));
    for (std::size_t i = 0; i < nt; ++i) w.put_str(content->tiers[i].id);
    save(w);
}

bool World::load_snapshot(const u8* data, std::size_t n, ContentPtr content_in, std::string* err) {
    std::vector<u8> raw;
    if (is_compressed(data, n)) { // (a raw snapshot, as saved before saves were compressed, loads too)
        if (!decompress(data, n, raw, err)) return false;
        data = raw.data();
        n = raw.size();
    }
    Reader r(data, n);
    if (r.get_u32() != world_impl::kMagic) return text_error(err, 0, "not a Waybill snapshot");
    const u32 version = r.get_u32();
    if (version != kSnapshotVersion) return text_error(err, 0, "unsupported snapshot version");
    if (content_in == nullptr) return text_error(err, 0, "no content loaded");

    std::vector<u16> object_map(r.get_count(4));
    for (u16& m : object_map) {
        const int idx = content_in->find_object(r.get_str());
        if (idx < 0) return text_error(err, 0, "snapshot uses an object type this content does not have");
        m = static_cast<u16>(idx);
    }
    std::vector<u16> vehicle_map(r.get_count(4));
    for (u16& m : vehicle_map) {
        const int idx = content_in->find_vehicle(r.get_str());
        if (idx < 0) return text_error(err, 0, "snapshot uses a vehicle type this content does not have");
        m = static_cast<u16>(idx);
    }

    // Cargo and bridge kinds are indexed all over the state: they must be the same list.
    const u32 cargo_count = r.get_count(4);
    for (u32 i = 0; i < cargo_count; ++i)
        if (i >= content_in->cargo.size() || content_in->cargo[i].id != r.get_str()) return text_error(err, 0, "snapshot was made with other cargo types");
    const u32 bridge_count = r.get_count(4);
    for (u32 i = 0; i < bridge_count; ++i)
        if (i >= content_in->bridges.size() || content_in->bridges[i].id != r.get_str()) return text_error(err, 0, "snapshot was made with other bridge kinds");
    const u32 industry_count = r.get_count(4);
    for (u32 i = 0; i < industry_count; ++i)
        if (i >= content_in->industries.size() || content_in->industries[i].id != r.get_str()) return text_error(err, 0, "snapshot was made with other industry types");
    const u32 tier_count = r.get_count(4);
    for (u32 i = 0; i < tier_count; ++i)
        if (i >= content_in->tiers.size() || content_in->tiers[i].id != r.get_str()) return text_error(err, 0, "snapshot was made with other difficulty tiers");

    World tmp;
    tmp.content = content_in;
    r.get_u64(); // content hash at save time; indices are remapped below instead
    tmp.seed = r.get_u64();
    tmp.tick = r.get_u32();
    for (u64& v : tmp.rng.s) v = r.get_u64();
    tmp.cal.year = r.get_i32();
    tmp.cal.num = r.get_u32();
    tmp.cal.den = r.get_u32();
    tmp.cal.frozen = r.get_bool();
    if (!r.ok() || tmp.cal.den == 0 || tmp.cal.num >= tmp.cal.den) return text_error(err, 0, "snapshot is damaged (calendar)");
    if (!tmp.map.load(r)) return text_error(err, 0, "snapshot is damaged (map)");
    tmp.stations.load(r, world_impl::load_station);
    tmp.lines.load(r, world_impl::load_line);
    tmp.trains.load(r, world_impl::load_train);
    tmp.towns.load(r, world_impl::load_town);
    tmp.depots.load(r, world_impl::load_depot);
    tmp.industries.load(r, world_impl::load_industry);
    tmp.signalling = r.get_u8();
    tmp.tier = r.get_u8();
    if (tmp.tier != 0xFF && tmp.tier >= content_in->tiers.size()) return text_error(err, 0, "snapshot was made with other difficulty tiers");
    tmp.undo_seq = r.get_u32();
    tmp.undo.resize(r.get_count(40));
    for (UndoRecord& u : tmp.undo) world_impl::load_undo(r, u);
    for (Company& c : tmp.companies) {
        c.name = r.get_str();
        c.money = r.get_i64();
        c.active = r.get_bool();
        c.unlimited = r.get_bool();
        world_impl::load_books(r, c.month);
        world_impl::load_books(r, c.last_month);
        world_impl::load_books(r, c.total);
        c.upkeep_carry = r.get_i64();
    }
    tmp.queue.resize(r.get_count(66));
    for (Command& c : tmp.queue) world_impl::load_command(r, c);
    u32 last_tag = 0;
    bool road_geo = false;
    while (r.ok() && !r.at_end()) { // tagged blocks
        const u32 tag = r.get_u32();
        std::vector<u8> block(r.get_count(1));
        r.get_bytes(block.data(), block.size());
        if (!r.ok()) break;
        if (tag <= last_tag) return text_error(err, 0, "snapshot is damaged (blocks out of order)");
        last_tag = tag;
        Reader br(block.data(), block.size());
        if (tag == kSaveBlockRoad) {
            if (!road_load_block(tmp, block.data(), block.size(), vehicle_map)) return text_error(err, 0, "snapshot is damaged (roads)");
        } else if (tag == world_impl::kTagHedge) {
            if (block.size() != static_cast<std::size_t>(tmp.map.tile_count())) return text_error(err, 0, "snapshot is damaged (hedges)");
            for (i32 y = 0; y < tmp.map.height(); ++y)
                for (i32 x = 0; x < tmp.map.width(); ++x) {
                    const u8 v = block[static_cast<std::size_t>(y) * static_cast<std::size_t>(tmp.map.width()) + static_cast<std::size_t>(x)];
                    if (v != 0) tmp.map.tile(x, y).hedge = v;
                }
        } else if (tag == kSaveBlockRoadGeo) {
            if (!road_geo_load_block(tmp, block.data(), block.size())) return text_error(err, 0, "snapshot is damaged (road geometry)");
            road_geo = true;
        } else if (tag == world_impl::kTagDest) {
            if (!demand_load(tmp, br) || !br.at_end()) return text_error(err, 0, "snapshot is damaged (destinations)");
        } else if (tag == kSaveBlockWater) {
            if (!water_load_block(tmp, block.data(), block.size(), vehicle_map)) return text_error(err, 0, "snapshot is damaged (water)");
        } else if (tag == world_impl::kTagWreck) {
            tmp.crashes = br.get_u8();
            const u32 sight = br.get_count(4);
            for (u32 k = 0; k < sight && br.ok(); ++k) {
                Train* t = tmp.trains.get(br.get_u32());
                if (t == nullptr) return text_error(err, 0, "snapshot is damaged (crashes)");
                t->on_sight = true;
            }
            if (!br.ok() || !br.at_end()) return text_error(err, 0, "snapshot is damaged (crashes)");
        } else if (tag == kSaveBlockAir) {
            if (!air_load_block(tmp, block.data(), block.size())) return text_error(err, 0, "snapshot is damaged (aircraft)");
        } else {
            return text_error(err, 0, "snapshot has a part this version does not know");
        }
    }
    if (!r.ok() || !r.at_end()) return text_error(err, 0, "snapshot is damaged");
    if (!road_geo) road_geo_after_old_load(tmp); // a save from before the roads in eight directions

    // Remap content indices and check every reference into the map.
    const u32 tiles = tmp.map.tile_count();
    for (u32 i = 0; i < tmp.map.objects.slot_count(); ++i) {
        if (!tmp.map.objects.alive_at(i)) continue;
        MapObject& o = tmp.map.objects.at(i);
        if (o.type >= object_map.size()) return text_error(err, 0, "snapshot is damaged (object type)");
        o.type = object_map[o.type];
    }
    const auto remap_forest = [&](Tile& t) {
        if (t.forest_type == 0) return true;
        if (t.forest_type > object_map.size() || object_map[t.forest_type - 1u] >= 255) return false;
        t.forest_type = static_cast<u8>(object_map[t.forest_type - 1u] + 1u);
        return true;
    };
    for (u32 ti = 0; ti < tiles; ++ti)
        if (!remap_forest(tmp.map.tile_at(ti))) return text_error(err, 0, "snapshot is damaged (forest type)");
    for (UndoRecord& u : tmp.undo) {
        for (UndoTile& t : u.tiles)
            if (t.index >= tiles || !remap_forest(t.before) || !remap_forest(t.after)) return text_error(err, 0, "snapshot is damaged (undo record)");
        for (UndoCorner& c : u.corners)
            if (!tmp.map.has_corner(c.x, c.y)) return text_error(err, 0, "snapshot is damaged (undo record)");
        for (UndoObject& o : u.objects) {
            if (o.object.type >= object_map.size()) return text_error(err, 0, "snapshot is damaged (undo record)");
            o.object.type = object_map[o.object.type];
        }
    }
    for (u32 i = 0; i < tmp.stations.slot_count(); ++i) {
        if (!tmp.stations.alive_at(i)) continue;
        for (const u32 ti : tmp.stations.at(i).tiles)
            if (ti >= tiles) return text_error(err, 0, "snapshot is damaged (station tile)");
        if (tmp.stations.at(i).ref_tile >= tiles) return text_error(err, 0, "snapshot is damaged (station tile)");
    }
    for (u32 i = 0; i < tmp.towns.slot_count(); ++i) {
        if (!tmp.towns.alive_at(i)) continue;
        for (const House& h : tmp.towns.at(i).houses)
            if (h.tile >= tiles) return text_error(err, 0, "snapshot is damaged (house tile)");
        for (Site& s : tmp.towns.at(i).sites) {
            if (!tmp.map.has_tile(s.x0, s.y0) || !tmp.map.has_tile(s.x1, s.y1) || s.x1 < s.x0 || s.y1 < s.y0 || s.stage > kSiteFrame)
                return text_error(err, 0, "snapshot is damaged (building site)");
            if (s.type != kSiteNoType) {
                if (s.type >= object_map.size()) return text_error(err, 0, "snapshot is damaged (building site)");
                s.type = object_map[s.type];
            }
        }
    }
    for (u32 i = 0; i < tmp.depots.slot_count(); ++i)
        if (tmp.depots.alive_at(i) && tmp.depots.at(i).tile >= tiles) return text_error(err, 0, "snapshot is damaged (depot tile)");
    for (u32 i = 0; i < tmp.industries.slot_count(); ++i) {
        if (!tmp.industries.alive_at(i)) continue;
        const Industry& ind = tmp.industries.at(i);
        if (ind.type >= content_in->industries.size() || !tmp.map.has_tile(ind.x, ind.y)) return text_error(err, 0, "snapshot is damaged (industry)");
        const IndustryType& it = content_in->industries[ind.type];
        if (!tmp.map.has_tile(ind.x + it.fp_w - 1, ind.y + it.fp_h - 1)) return text_error(err, 0, "snapshot is damaged (industry)");
    }
    for (u32 ti = 0; ti < tiles; ++ti)
        if (tmp.map.tile_at(ti).bridge_kind != 0 && tmp.map.tile_at(ti).bridge_kind >= content_in->bridges.size())
            return text_error(err, 0, "snapshot is damaged (bridge kind)");
    for (u32 i = 0; i < tmp.lines.slot_count(); ++i) {
        if (!tmp.lines.alive_at(i)) continue;
        for (u16& v : tmp.lines.at(i).consist) {
            if (v >= vehicle_map.size()) return text_error(err, 0, "snapshot is damaged (vehicle type)");
            v = vehicle_map[v];
        }
    }
    for (u32 i = 0; i < tmp.trains.slot_count(); ++i) {
        if (!tmp.trains.alive_at(i)) continue;
        Train& t = tmp.trains.at(i);
        for (u16& v : t.vehicles) {
            if (v >= vehicle_map.size()) return text_error(err, 0, "snapshot is damaged (vehicle type)");
            v = vehicle_map[v];
        }
        for (const PathStep& s : t.path)
            if (!piece_present(tmp.map, s.ref)) return text_error(err, 0, "snapshot is damaged (train path)");
        for (const CargoLoad& l : t.cargo)
            if (l.origin_tile >= tiles || l.vehicle >= t.vehicles.size()) return text_error(err, 0, "snapshot is damaged (train cargo)");
    }

    std::vector<Command>* keep_log = log;
    track_clear_after_load(tmp); // games from before night 5: houses and forest under a big curve's line
    town_yards_all(tmp); // derived from the towns: not in the snapshot
    *this = std::move(tmp);
    log = keep_log;
    rebuild_derived();
    return true;
}

} // namespace wb
