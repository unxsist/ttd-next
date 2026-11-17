// Saving what night 3 added for roads and stations made of parts (docs/core/api.md 20.1): one
// tagged block at the end of the save stream, written only when there is something in it, so a
// game without road parts, road lines or road vehicles saves exactly as before.
#include "sim_internal.h"
#include "wb/road.h"

namespace wb {

namespace road_save_impl {

void save_money(Writer& w, const MoneyPair& p) {
    w.put_i64(p.income);
    w.put_i64(p.cost);
}
void load_money(Reader& r, MoneyPair& p) {
    p.income = r.get_i64();
    p.cost = r.get_i64();
}

void save_part(Writer& w, const StationPart& p) {
    w.put_u8(p.kind);
    w.put_i16(p.x0);
    w.put_i16(p.y0);
    w.put_u16(p.w);
    w.put_u16(p.h);
    w.put_u8(p.rot);
    w.put_i16(p.built_year);
    w.put_u32(p.extra);
}
void load_part(Reader& r, StationPart& p) {
    p.kind = r.get_u8();
    p.x0 = r.get_i16();
    p.y0 = r.get_i16();
    p.w = r.get_u16();
    p.h = r.get_u16();
    p.rot = r.get_u8();
    p.built_year = r.get_i16();
    p.extra = r.get_u32();
}

void save_road_vehicle(Writer& w, const RoadVehicle& v) {
    w.put_u8(v.world);
    w.put_u8(v.owner);
    w.put_u32(v.line);
    w.put_u32(static_cast<u32>(v.vehicles.size()));
    for (const u16 t : v.vehicles) w.put_u16(t);
    w.put_u32(static_cast<u32>(v.cargo.size()));
    for (const CargoLoad& l : v.cargo) {
        w.put_u8(l.vehicle);
        w.put_u8(l.cargo);
        w.put_u16(l.amount);
        w.put_u32(l.origin_station);
        w.put_u32(l.origin_tile);
        w.put_u32(l.loaded_tick);
    }
    w.put_u32(v.last_station);
    w.put_u32(v.depot);
    w.put_u8(static_cast<u8>(v.reason));
    w.put_u8(static_cast<u8>((v.loaded_last_step ? 1 : 0) | (v.ever_left ? 2 : 0) | (v.at_stop ? 4 : 0) | (v.hold ? 8 : 0)));
    w.put_i32(v.built_year);
    w.put_u32(v.built_q16);
    w.put_i64(v.price_paid);
    w.put_u32(v.built_tick);
    save_money(w, v.month);
    save_money(w, v.last_month);
    w.put_i64(v.income_total);
    w.put_u8(static_cast<u8>(v.state));
    w.put_u32(static_cast<u32>(v.path.size()));
    for (const RoadStep& s : v.path) {
        w.put_u32(s.tile);
        w.put_u8(static_cast<u8>(s.entry | (s.exit << 2) | (s.move << 4)));
        w.put_u16(s.len);
        w.put_i32(s.deck_mm);
    }
    w.put_u32(v.head_idx);
    w.put_i32(v.head_off);
    w.put_u32(v.frac_q);
    w.put_i32(v.speed_q);
    w.put_i32(v.last_move_q);
    w.put_i64(v.odometer_mm);
    w.put_u16(v.next_stop);
    w.put_u32(v.goal_idx);
    w.put_i32(v.goal_off);
    w.put_u8(v.slot);
    w.put_u32(v.stood);
    w.put_u32(v.retry_in);
    w.put_u32(v.still);
    w.put_u32(v.depot_target);
    w.put_u32(v.breakdown_stop);
    w.put_u32(v.breakdown_slow);
}
void load_road_vehicle(Reader& r, RoadVehicle& v) {
    v.world = r.get_u8();
    v.owner = r.get_u8();
    v.line = r.get_u32();
    v.vehicles.resize(r.get_count(2));
    for (u16& t : v.vehicles) t = r.get_u16();
    v.cargo.resize(r.get_count(16));
    for (CargoLoad& l : v.cargo) {
        l.vehicle = r.get_u8();
        l.cargo = r.get_u8();
        l.amount = r.get_u16();
        l.origin_station = r.get_u32();
        l.origin_tile = r.get_u32();
        l.loaded_tick = r.get_u32();
    }
    v.last_station = r.get_u32();
    v.depot = r.get_u32();
    v.reason = static_cast<WaitReason>(r.get_u8());
    const u8 bits = r.get_u8();
    v.loaded_last_step = (bits & 1) != 0;
    v.ever_left = (bits & 2) != 0;
    v.at_stop = (bits & 4) != 0;
    v.hold = (bits & 8) != 0;
    v.built_year = r.get_i32();
    v.built_q16 = r.get_u32();
    v.price_paid = r.get_i64();
    v.built_tick = r.get_u32();
    load_money(r, v.month);
    load_money(r, v.last_month);
    v.income_total = r.get_i64();
    v.state = static_cast<RoadState>(r.get_u8());
    v.path.resize(r.get_count(11));
    for (RoadStep& s : v.path) {
        s.tile = r.get_u32();
        const u8 b = r.get_u8();
        s.entry = static_cast<u8>(b & 3u);
        s.exit = static_cast<u8>((b >> 2) & 3u);
        s.move = static_cast<u8>(b >> 4);
        s.len = r.get_u16();
        s.deck_mm = r.get_i32();
    }
    v.head_idx = r.get_u32();
    v.head_off = r.get_i32();
    v.frac_q = r.get_u32();
    v.speed_q = r.get_i32();
    v.last_move_q = r.get_i32();
    v.odometer_mm = r.get_i64();
    v.next_stop = r.get_u16();
    v.goal_idx = r.get_u32();
    v.goal_off = r.get_i32();
    v.slot = r.get_u8();
    v.stood = r.get_u32();
    v.retry_in = r.get_u32();
    v.still = r.get_u32();
    v.depot_target = r.get_u32();
    v.breakdown_stop = r.get_u32();
    v.breakdown_slow = r.get_u32();
}

} // namespace road_save_impl

void road_save_block(const World& w, std::vector<u8>& out) {
    using namespace road_save_impl;
    bool any = w.road_vehicles.slot_count() != 0;
    for (u32 i = 0; i < w.stations.slot_count() && !any; ++i) any = w.stations.alive_at(i) && !w.stations.at(i).parts.empty();
    for (u32 i = 0; i < w.lines.slot_count() && !any; ++i) any = w.lines.alive_at(i) && w.lines.at(i).mode != kModeRail;
    for (u32 i = 0; i < w.depots.slot_count() && !any; ++i) any = w.depots.alive_at(i) && w.depots.at(i).mode != kModeRail;
    if (!any) return;
    Writer o(&out);
    u32 n = 0;
    for (u32 i = 0; i < w.stations.slot_count(); ++i) n += w.stations.alive_at(i) && !w.stations.at(i).parts.empty() ? 1u : 0u;
    o.put_u32(n);
    for (u32 i = 0; i < w.stations.slot_count(); ++i) {
        if (!w.stations.alive_at(i) || w.stations.at(i).parts.empty()) continue;
        o.put_u32(w.stations.id_at(i));
        o.put_u32(static_cast<u32>(w.stations.at(i).parts.size()));
        for (const StationPart& p : w.stations.at(i).parts) save_part(o, p);
    }
    n = 0;
    for (u32 i = 0; i < w.lines.slot_count(); ++i) n += w.lines.alive_at(i) && w.lines.at(i).mode != kModeRail ? 1u : 0u;
    o.put_u32(n);
    for (u32 i = 0; i < w.lines.slot_count(); ++i)
        if (w.lines.alive_at(i) && w.lines.at(i).mode != kModeRail) {
            o.put_u32(w.lines.id_at(i));
            o.put_u8(w.lines.at(i).mode);
        }
    n = 0;
    for (u32 i = 0; i < w.depots.slot_count(); ++i) n += w.depots.alive_at(i) && w.depots.at(i).mode != kModeRail ? 1u : 0u;
    o.put_u32(n);
    for (u32 i = 0; i < w.depots.slot_count(); ++i)
        if (w.depots.alive_at(i) && w.depots.at(i).mode != kModeRail) {
            o.put_u32(w.depots.id_at(i));
            o.put_u8(w.depots.at(i).mode);
        }
    w.road_vehicles.save(o, save_road_vehicle);
}

bool road_load_block(World& w, const u8* data, std::size_t size, const std::vector<u16>& vehicle_map) {
    using namespace road_save_impl;
    Reader r(data, size);
    const u32 stations = r.get_count(8);
    for (u32 k = 0; k < stations && r.ok(); ++k) {
        Station* st = w.stations.get(r.get_u32());
        std::vector<StationPart> parts(r.get_count(14));
        for (StationPart& p : parts) load_part(r, p);
        if (st == nullptr) return false;
        st->parts = std::move(parts);
    }
    const u32 lines = r.get_count(5);
    for (u32 k = 0; k < lines && r.ok(); ++k) {
        Line* l = w.lines.get(r.get_u32());
        const u8 mode = r.get_u8();
        if (l == nullptr || mode >= kModeCount) return false;
        l->mode = mode;
    }
    const u32 depots = r.get_count(5);
    for (u32 k = 0; k < depots && r.ok(); ++k) {
        Depot* d = w.depots.get(r.get_u32());
        const u8 mode = r.get_u8();
        if (d == nullptr || mode >= kModeCount) return false;
        d->mode = mode;
    }
    w.road_vehicles.load(r, load_road_vehicle);
    if (!r.ok() || !r.at_end()) return false;
    for (u32 i = 0; i < w.road_vehicles.slot_count(); ++i) {
        if (!w.road_vehicles.alive_at(i)) continue;
        for (u16& t : w.road_vehicles.at(i).vehicles) {
            if (t >= vehicle_map.size()) return false;
            t = vehicle_map[t];
        }
    }
    return true;
}

constexpr u32 kRoadGeoVersion = 0xFFFF0001u; // 'RGEO' layout 1 (the high half marks a versioned block)

// ---- 'RGEO' (docs/core/api.md 24.8): road curves and the geometry of the road vehicles' steps ----------
void road_geo_save_block(const World& w, std::vector<u8>& out) {
    bool any = !w.map.road_curves.empty() || !w.map.road_bridges.empty() || !w.motorway_plans.empty() || !w.map.road_links.empty();
    for (u32 i = 0; i < w.road_vehicles.slot_count() && !any; ++i) any = w.road_vehicles.alive_at(i);
    if (!any) return;
    Writer o(&out);
    o.put_u32(kRoadGeoVersion); // (the block's own layout: later changes stay readable)
    o.put_u32(static_cast<u32>(w.map.road_curves.size()));
    for (const TrackCurve& c : w.map.road_curves) {
        o.put_u8(c.heading);
        o.put_i8(c.turn);
        o.put_i32(c.hx);
        o.put_i32(c.hy);
        o.put_i32(c.radius_mm);
    }
    o.put_u32(static_cast<u32>(w.map.road_bridges.size()));
    for (const RoadBridge& b : w.map.road_bridges) {
        o.put_i32(b.hx);
        o.put_i32(b.hy);
        o.put_u8(b.heading);
        o.put_u16(b.pieces);
        o.put_i32(b.a_mm);
        o.put_i32(b.b_mm);
        o.put_i32(b.top_mm);
        o.put_u16(b.road);
        o.put_u8(b.kind);
        o.put_u8(b.owner);
    }
    u32 n = 0;
    for (u32 i = 0; i < w.road_vehicles.slot_count(); ++i) n += w.road_vehicles.alive_at(i) ? 1u : 0u;
    o.put_u32(n);
    for (u32 i = 0; i < w.road_vehicles.slot_count(); ++i) {
        if (!w.road_vehicles.alive_at(i)) continue;
        const RoadVehicle& v = w.road_vehicles.at(i);
        o.put_u32(w.road_vehicles.id_at(i));
        o.put_u32(static_cast<u32>(v.path.size()));
        for (const RoadStep& st : v.path) {
            o.put_i8(st.turn_in);
            o.put_i8(st.turn_out);
            o.put_u16(st.k_in);
            o.put_u16(st.k_out);
            o.put_u16(st.d_in);
            o.put_u16(st.d_out);
            o.put_u16(st.curve);
            o.put_u16(st.cpos);
            o.put_i32(st.rmin_mm);
            o.put_u8(st.lane);
            o.put_u16(st.bridge);
        }
        o.put_u32(static_cast<u32>(v.later.size()));
        for (const u64 f : v.later) o.put_u64(f);
        o.put_i64(v.kerb_odo);
        o.put_u8(v.mlane);
        o.put_u8(v.mlane_from);
        o.put_u16(v.mlane_t);
    }
    o.put_u32(static_cast<u32>(w.map.road_links.size()));
    for (const RoadLink& l : w.map.road_links) {
        o.put_i32(l.ax);
        o.put_i32(l.ay);
        o.put_i32(l.bx);
        o.put_i32(l.by);
        o.put_u8(l.heading);
        o.put_u8(l.interchange);
        o.put_i32(l.lane_a_mm);
        o.put_i32(l.lane_b_mm);
        o.put_i32(l.len_mm);
        o.put_u16(l.road);
    }
    o.put_u32(static_cast<u32>(w.motorway_plans.size()));
    for (const MotorwayPlan& p : w.motorway_plans) {
        o.put_i32(p.opens);
        o.put_i8(p.gen);
        o.put_u8(p.state);
        o.put_u16(p.tries);
        o.put_u32(p.built);
        o.put_u32(static_cast<u32>(p.points.size()));
        for (const auto& q : p.points) {
            o.put_i32(q.first);
            o.put_i32(q.second);
        }
        o.put_u32(static_cast<u32>(p.interchanges.size()));
        for (const auto& q : p.interchanges) {
            o.put_i32(q.first);
            o.put_i32(q.second);
        }
    }
}

bool road_geo_load_block(World& w, const u8* data, std::size_t size) {
    Reader r(data, size);
    if (r.get_u32() != kRoadGeoVersion) return false; // a layout from before 2026-11-15 (only test saves of that day): make it again
    w.map.road_curves.resize(r.get_count(14));
    for (TrackCurve& c : w.map.road_curves) {
        c.layer = static_cast<u8>(kRoadCurveLayer);
        c.heading = r.get_u8();
        c.turn = r.get_i8();
        c.hx = r.get_i32();
        c.hy = r.get_i32();
        c.radius_mm = r.get_i32();
    }
    if (!r.ok()) return false;
    w.map.rebuild_road_curves();
    w.map.road_bridges.resize(r.get_count(27));
    for (RoadBridge& b : w.map.road_bridges) {
        b.hx = r.get_i32();
        b.hy = r.get_i32();
        b.heading = static_cast<u8>(r.get_u8() & 7u);
        b.pieces = r.get_u16();
        b.a_mm = r.get_i32();
        b.b_mm = r.get_i32();
        b.top_mm = r.get_i32();
        b.road = r.get_u16();
        b.kind = r.get_u8();
        b.owner = r.get_u8();
    }
    w.map.rebuild_road_bridges();
    const u32 n = r.get_count(16);
    for (u32 k = 0; k < n && r.ok(); ++k) {
        RoadVehicle* v = w.road_vehicles.get(r.get_u32());
        const u32 steps = r.get_count(21);
        if (v == nullptr || steps != v->path.size()) return false;
        for (RoadStep& st : v->path) {
            st.turn_in = r.get_i8();
            st.turn_out = r.get_i8();
            st.k_in = r.get_u16();
            st.k_out = r.get_u16();
            st.d_in = r.get_u16();
            st.d_out = r.get_u16();
            st.curve = r.get_u16();
            st.cpos = r.get_u16();
            st.rmin_mm = r.get_i32();
            st.lane = r.get_u8();
            st.bridge = r.get_u16();
            if (st.move != kMoveLink && st.bridge > w.map.road_bridges.size()) return false; // (a link's step keeps its link there: the links load later)
        }
        v->later.resize(r.get_count(8));
        for (u64& f : v->later) f = r.get_u64();
        v->kerb_odo = r.get_i64();
        v->mlane = r.get_u8();
        v->mlane_from = r.get_u8();
        v->mlane_t = r.get_u16();
    }
    w.map.road_links.resize(r.get_count(32));
    for (RoadLink& l : w.map.road_links) {
        l.ax = r.get_i32();
        l.ay = r.get_i32();
        l.bx = r.get_i32();
        l.by = r.get_i32();
        l.heading = static_cast<u8>(r.get_u8() & 7u);
        l.interchange = r.get_u8();
        l.lane_a_mm = r.get_i32();
        l.lane_b_mm = r.get_i32();
        l.len_mm = r.get_i32();
        l.road = r.get_u16();
    }
    w.map.rebuild_road_links();
    w.motorway_plans.resize(r.get_count(16));
    for (MotorwayPlan& p : w.motorway_plans) {
        p.opens = r.get_i32();
        p.gen = r.get_i8();
        p.state = r.get_u8();
        p.tries = r.get_u16();
        p.built = r.get_u32();
        p.points.resize(r.get_count(8));
        for (auto& q : p.points) {
            q.first = r.get_i32();
            q.second = r.get_i32();
        }
        p.interchanges.resize(r.get_count(8));
        for (auto& q : p.interchanges) {
            q.first = r.get_i32();
            q.second = r.get_i32();
        }
    }
    return r.ok() && r.at_end();
}

// A save from before 'RGEO': its vehicles' steps get their geometry from the map as it is now.
void road_geo_after_old_load(World& w) {
    for (u32 i = 0; i < w.road_vehicles.slot_count(); ++i) {
        if (!w.road_vehicles.alive_at(i)) continue;
        RoadVehicle& v = w.road_vehicles.at(i);
        if (v.path.empty()) continue;
        road_fill_geometry(w.map, v.path, 0, v.path.size());
        if (v.head_idx < v.path.size() && v.head_off > v.path[v.head_idx].len) v.head_off = v.path[v.head_idx].len;
        if (v.goal_idx != kNoId && v.goal_idx < v.path.size() && v.goal_off > v.path[v.goal_idx].len) v.goal_off = v.path[v.goal_idx].len;
    }
}

} // namespace wb
