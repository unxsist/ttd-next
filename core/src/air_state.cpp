// The air state in the save stream (docs/core/api.md 21.4): airports and aircraft, in a tagged
// block that is written only when there is any, so a game without aircraft saves (and hashes)
// exactly as before.
#include "air_internal.h"
#include "wb/serial.h"

namespace wb {

namespace air_impl {}
using namespace air_impl;

namespace air_impl {

void save_airport(Writer& w, const AirportState& a) {
    w.put_u32(a.station);
    w.put_u16(a.layout);
    w.put_i32(a.x0);
    w.put_i32(a.y0);
    w.put_u8(a.rot);
    w.put_i32(a.level);
    w.put_i32(a.built_year);
    w.put_u8(a.owner);
    w.put_u32(a.runway);
    w.put_u32(static_cast<u32>(a.stands.size()));
    for (const u32 s : a.stands) w.put_u32(s);
    w.put_u8(a.wind_end);
    w.put_u32(a.built_seq);
    w.put_u32(a.arrival);
}

void load_airport(Reader& r, AirportState& a) {
    a.station = r.get_u32();
    a.layout = r.get_u16();
    a.x0 = r.get_i32();
    a.y0 = r.get_i32();
    a.rot = r.get_u8();
    a.level = r.get_i32();
    a.built_year = r.get_i32();
    a.owner = r.get_u8();
    a.runway = r.get_u32();
    a.stands.resize(r.get_count(4));
    for (u32& s : a.stands) s = r.get_u32();
    a.wind_end = r.get_u8();
    a.built_seq = r.get_u32();
    a.arrival = r.get_u32();
}

void save_aircraft(Writer& w, const Aircraft& a) {
    w.put_u8(a.world);
    w.put_u8(a.owner);
    w.put_u16(a.type);
    w.put_u32(a.line);
    w.put_u8(static_cast<u8>(a.phase));
    w.put_u32(a.airport);
    w.put_u32(a.last_station);
    w.put_u32(a.dest);
    w.put_u16(a.next_stop);
    w.put_i16(a.stand);
    w.put_u8(a.runway_end);
    w.put_u8(static_cast<u8>((a.cleared ? 1 : 0) | (a.has_runway ? 2 : 0) | (a.gear_down ? 4 : 0) | (a.reverse ? 8 : 0) | (a.ever_left ? 16 : 0) |
                             (a.to_hangar ? 32 : 0) | (a.loaded_last_step ? 64 : 0)));
    for (const i64 v : {a.px, a.py, a.pz, a.prev_px, a.prev_py, a.prev_pz}) w.put_i64(v);
    w.put_u16(a.heading);
    w.put_u16(a.prev_heading);
    w.put_i32(a.speed_q);
    w.put_i32(a.climb_q);
    w.put_i32(a.turn);
    w.put_u32(static_cast<u32>(a.path.size()));
    for (const i32 v : a.path) w.put_i32(v);
    w.put_u32(a.path_at);
    w.put_u32(a.release_at);
    w.put_u32(a.wait);
    w.put_u32(a.asked_tick);
    w.put_u8(a.hold_slot);
    w.put_i64(a.rolled_mm);
    w.put_i32(a.built_year);
    w.put_u32(a.built_q16);
    w.put_i64(a.price_paid);
    w.put_u32(static_cast<u32>(a.cargo.size()));
    for (const CargoLoad& l : a.cargo) {
        w.put_u8(l.vehicle);
        w.put_u8(l.cargo);
        w.put_u16(l.amount);
        w.put_u32(l.origin_station);
        w.put_u32(l.origin_tile);
        w.put_u32(l.loaded_tick);
    }
    w.put_u32(a.stood);
    for (const i64 v : {a.month.income, a.month.cost, a.last_month.income, a.last_month.cost, a.income_total}) w.put_i64(v);
}

void load_aircraft(Reader& r, Aircraft& a) {
    a.world = r.get_u8();
    a.owner = r.get_u8();
    a.type = r.get_u16();
    a.line = r.get_u32();
    a.phase = static_cast<AirPhase>(r.get_u8());
    if (static_cast<u8>(a.phase) >= static_cast<u8>(AirPhase::Count)) r.fail();
    a.airport = r.get_u32();
    a.last_station = r.get_u32();
    a.dest = r.get_u32();
    a.next_stop = r.get_u16();
    a.stand = r.get_i16();
    a.runway_end = r.get_u8();
    const u8 f = r.get_u8();
    a.cleared = (f & 1) != 0;
    a.has_runway = (f & 2) != 0;
    a.gear_down = (f & 4) != 0;
    a.reverse = (f & 8) != 0;
    a.ever_left = (f & 16) != 0;
    a.to_hangar = (f & 32) != 0;
    a.loaded_last_step = (f & 64) != 0;
    for (i64* v : {&a.px, &a.py, &a.pz, &a.prev_px, &a.prev_py, &a.prev_pz}) *v = r.get_i64();
    a.heading = r.get_u16();
    a.prev_heading = r.get_u16();
    a.speed_q = r.get_i32();
    a.climb_q = r.get_i32();
    a.turn = r.get_i32();
    a.path.resize(r.get_count(4));
    for (i32& v : a.path) v = r.get_i32();
    a.path_at = r.get_u32();
    a.release_at = r.get_u32();
    a.wait = r.get_u32();
    a.asked_tick = r.get_u32();
    a.hold_slot = r.get_u8();
    a.rolled_mm = r.get_i64();
    a.built_year = r.get_i32();
    a.built_q16 = r.get_u32();
    a.price_paid = r.get_i64();
    a.cargo.resize(r.get_count(16));
    for (CargoLoad& l : a.cargo) {
        l.vehicle = r.get_u8();
        l.cargo = r.get_u8();
        l.amount = r.get_u16();
        l.origin_station = r.get_u32();
        l.origin_tile = r.get_u32();
        l.loaded_tick = r.get_u32();
    }
    a.stood = r.get_u32();
    for (i64* v : {&a.month.income, &a.month.cost, &a.last_month.income, &a.last_month.cost, &a.income_total}) *v = r.get_i64();
}

} // namespace air_impl

void air_save(Writer& out, const World& w) {
    if (w.airports.live_count() == 0 && w.aircraft.live_count() == 0) return;
    std::vector<u8> body;
    Writer b(&body);
    w.airports.save(b, save_airport);
    w.aircraft.save(b, save_aircraft);
    out.put_u32(0x20524941u); // "AIR "
    out.put_u32(static_cast<u32>(body.size()));
    out.put_bytes(body.data(), body.size());
}

bool air_load(Reader& in, World& w) {
    const u32 n = in.get_u32();
    if (!in.ok() || n > in.remaining()) return false;
    std::vector<u8> body(n);
    if (!in.get_bytes(body.data(), n)) return false;
    Reader b(body.data(), body.size());
    w.airports.load(b, load_airport);
    w.aircraft.load(b, load_aircraft);
    // Each airport is a part of its station: put it back when the station parts were not saved
    // with the station (they are when Core 1's part block is there; then this finds it present).
    for (u32 k = 0; k < w.airports.slot_count(); ++k) {
        if (!w.airports.alive_at(k)) continue;
        const AirportState& ap = w.airports.at(k);
        Station* st = w.stations.get(ap.station);
        if (st == nullptr || ap.layout >= w.content->airports.size()) return false;
        bool has = false;
        for (const StationPart& p : st->parts) has = has || p.kind == kPartAirport;
        if (has) continue;
        StationPart part;
        part.kind = kPartAirport;
        i32 fw, fh;
        airport_extent(w.content->airports[ap.layout], ap.rot, fw, fh);
        part.x0 = static_cast<i16>(ap.x0);
        part.y0 = static_cast<i16>(ap.y0);
        part.w = static_cast<u16>(fw);
        part.h = static_cast<u16>(fh);
        part.rot = ap.rot;
        part.built_year = static_cast<i16>(ap.built_year);
        part.extra = ap.layout;
        st->parts.push_back(part);
    }
    return b.ok() && b.at_end();
}

} // namespace wb
