#include "wb/world.h"

#include <utility>

#include "sim_internal.h"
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
    res.reset(map.tile_count());
    for (u32 i = 0; i < trains.slot_count(); ++i) {
        if (!trains.alive_at(i)) continue;
        Train& t = trains.at(i);
        t.spec = make_spec(t.vehicles);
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
        const u8 axis = (t.track == piece_bit(kPieceNS)) ? kAxisNS : (t.track == piece_bit(kPieceEW) ? kAxisEW : kAxisNone);
        if (axis == kAxisNone) continue;
        const i32 x = map.tile_x(ti);
        const i32 y = map.tile_y(ti);
        const i32 dx = axis == kAxisEW ? 1 : 0;
        const i32 dy = axis == kAxisNS ? 1 : 0;
        const u8 want = piece_bit(axis_piece(axis));
        if (map.has_tile(x - dx, y - dy)) {
            const Tile& p = map.tile(x - dx, y - dy);
            if (p.station == tag && p.track == want) continue; // not the first tile of its run
        }
        PlatformRun run;
        run.first_tile = ti;
        run.axis = axis;
        i32 cx = x;
        i32 cy = y;
        while (map.has_tile(cx, cy) && map.tile(cx, cy).station == tag && map.tile(cx, cy).track == want) {
            ++run.tiles;
            cx += dx;
            cy += dy;
        }
        out.push_back(run);
    }
}

i32 path_height_mm(const Map& map, const PathStep& step, i32 off) {
    const i32 zin = ref_entry_level(map, step.ref) * kLevelMm;
    const i32 zout = ref_exit_level(map, step.ref) * kLevelMm;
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
    // Until a command has a planner of its own, its plan is its validation: the cost, or the
    // one problem found.
    Plan p;
    const CmdResult r = validate(c);
    p.cost = r.cost;
    p.cost_track = r.cost;
    p.id = r.id;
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
    const u32 n = trains.slot_count();
    for (u32 i = 0; i < n; ++i)
        if (trains.alive_at(i)) train_step(*this, i);
    if (!cal.frozen) {
        if (++cal.num >= cal.den) {
            cal.num = 0;
            ++cal.year;
        }
    }
    ++tick;
}

// ---- Snapshots and hashing ---------------------------------------------------

namespace world_impl {

constexpr u32 kMagic = 0x56534257u; // "WBSV"

void save_command(Writer& w, const Command& c) {
    w.put_u32(c.tick);
    w.put_u8(c.company);
    w.put_u8(static_cast<u8>(c.type));
    for (const i32 v : c.a) w.put_i32(v);
    w.put_bytes(c.text, sizeof(c.text));
    w.put_u32(static_cast<u32>(c.ext.size()));
    for (const i32 v : c.ext) w.put_i32(v);
}

void load_command(Reader& r, Command& c) {
    c.tick = r.get_u32();
    c.company = r.get_u8();
    c.type = static_cast<CmdType>(r.get_u8());
    for (i32& v : c.a) v = r.get_i32();
    r.get_bytes(c.text, sizeof(c.text));
    c.text[sizeof(c.text) - 1] = 0;
    c.ext.resize(r.get_count(4));
    for (i32& v : c.ext) v = r.get_i32();
}

void save_train(Writer& w, const Train& t) {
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
}

void load_train(Reader& r, Train& t) {
    t.owner = r.get_u8();
    t.state = static_cast<TrainState>(r.get_u8());
    t.line = r.get_u32();
    t.vehicles.resize(r.get_count(2));
    for (u16& v : t.vehicles) v = r.get_u16();
    t.path.resize(r.get_count(8));
    for (PathStep& s : t.path) {
        s.ref = r.get_u32();
        s.len = r.get_u16();
        s.kink = r.get_u16();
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
    // Reject states that would index outside the path.
    const u32 n = static_cast<u32>(t.path.size());
    if (t.state != TrainState::Limbo) {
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
    stations.save(w, [](Writer& ww, const Station& s) {
        ww.put_str(s.name);
        ww.put_u8(s.owner);
        ww.put_u32(static_cast<u32>(s.tiles.size()));
        for (const u32 ti : s.tiles) ww.put_u32(ti);
    });
    lines.save(w, [](Writer& ww, const Line& l) {
        ww.put_str(l.name);
        ww.put_u8(l.owner);
        ww.put_i32(l.speed_limit_mm_s);
        ww.put_u32(static_cast<u32>(l.stops.size()));
        for (const LineStop& s : l.stops) {
            ww.put_u32(s.station);
            ww.put_u16(s.platform);
            ww.put_u32(s.dwell_ticks);
        }
    });
    trains.save(w, world_impl::save_train);
    for (const Company& c : companies) {
        w.put_str(c.name);
        w.put_i64(c.money);
        w.put_bool(c.active);
        w.put_bool(c.unlimited);
    }
    w.put_u32(static_cast<u32>(queue.size()));
    for (const Command& c : queue) world_impl::save_command(w, c);
}

u64 World::hash() const {
    Hasher64 h(0x57415942494C4Cull);
    Writer w(&h);
    save(w);
    return h.finish();
}

void World::save_snapshot(std::vector<u8>& out) const {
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
    save(w);
}

bool World::load_snapshot(const u8* data, std::size_t n, ContentPtr content_in, std::string* err) {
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
    tmp.stations.load(r, [](Reader& rr, Station& s) {
        s.name = rr.get_str();
        s.owner = rr.get_u8();
        s.tiles.resize(rr.get_count(4));
        for (u32& ti : s.tiles) ti = rr.get_u32();
    });
    tmp.lines.load(r, [](Reader& rr, Line& l) {
        l.name = rr.get_str();
        l.owner = rr.get_u8();
        l.speed_limit_mm_s = rr.get_i32();
        l.stops.resize(rr.get_count(10));
        for (LineStop& s : l.stops) {
            s.station = rr.get_u32();
            s.platform = rr.get_u16();
            s.dwell_ticks = rr.get_u32();
        }
    });
    tmp.trains.load(r, world_impl::load_train);
    for (Company& c : tmp.companies) {
        c.name = r.get_str();
        c.money = r.get_i64();
        c.active = r.get_bool();
        c.unlimited = r.get_bool();
    }
    tmp.queue.resize(r.get_count(66));
    for (Command& c : tmp.queue) world_impl::load_command(r, c);
    if (!r.ok() || !r.at_end()) return text_error(err, 0, "snapshot is damaged");

    // Remap content indices and check every reference into the map.
    const u32 tiles = tmp.map.tile_count();
    for (u32 i = 0; i < tmp.map.objects.slot_count(); ++i) {
        if (!tmp.map.objects.alive_at(i)) continue;
        MapObject& o = tmp.map.objects.at(i);
        if (o.type >= object_map.size()) return text_error(err, 0, "snapshot is damaged (object type)");
        o.type = object_map[o.type];
    }
    for (u32 ti = 0; ti < tiles; ++ti) {
        Tile& t = tmp.map.tile_at(ti);
        if (t.forest_type != 0) {
            if (t.forest_type > object_map.size()) return text_error(err, 0, "snapshot is damaged (forest type)");
            const u16 mapped = object_map[t.forest_type - 1u];
            if (mapped >= 255) return text_error(err, 0, "forest type index too large");
            t.forest_type = static_cast<u8>(mapped + 1u);
        }
    }
    for (u32 i = 0; i < tmp.stations.slot_count(); ++i) {
        if (!tmp.stations.alive_at(i)) continue;
        for (const u32 ti : tmp.stations.at(i).tiles)
            if (ti >= tiles) return text_error(err, 0, "snapshot is damaged (station tile)");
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
    }

    std::vector<Command>* keep_log = log;
    *this = std::move(tmp);
    log = keep_log;
    rebuild_derived();
    return true;
}

} // namespace wb
