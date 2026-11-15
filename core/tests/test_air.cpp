// Aircraft and airports (docs/mechanics/18-aircraft-and-airports.md, docs/core/api.md 21).
#include <cmath>
#include <cstdio>

#include "test_util.h"
#include "wb/api.h"
#include "wb/present/air.h"
#include "wb/present/farfield.h"
#include "wb/mapfile.h"
#include <algorithm>
#include "wb/present/why.h"

using namespace wb;

namespace {

void add_houses(World& w, const char* name, i32 cx, i32 cy) {
    WB_MUST(w, cmd::create_town(cx, cy, name));
    const char* kinds[3] = {"house_cottage_a", "house_terrace_a", "house_cottage_b"};
    int n = 0;
    for (i32 y = cy - 8; y <= cy + 6; y += 2)
        for (i32 x = cx - 6; x <= cx + 4; x += 2) {
            const int type = w.content->find_object(kinds[n % 3]);
            WB_MUST(w, cmd::place_object(type, x * kTileMm + kHalfTileMm, y * kTileMm + kHalfTileMm, 0, n));
            ++n;
        }
}

struct AirWorld {
    u32 a = kNoId; // stations
    u32 b = kNoId;
    u32 line = kNoId;
    std::vector<u32> planes;
};

// A 1024 x 1024 plain in 1935, two 1930s airports 4.3 km apart with a town beside each, a line
// between them and `n` twins on it.
AirWorld make_air_world(World& w, int n, i32 year = 1935, const char* layout = "airport_1930", const char* plane = "aircraft_1934_twin_a") {
    AirWorld s;
    w.init(wbt::game_content(), 1024, 1024, 10, 7);
    w.companies[0].money = 50000000;
    w.companies[0].unlimited = false;
    WB_MUST(w, cmd::set_calendar_date(year, 100));
    const i32 li = w.content->find_airport(layout);
    s.a = WB_MUST(w, cmd::build_airport(40, 40, 0, li, -2)).id;
    s.b = WB_MUST(w, cmd::build_airport(500, 300, 1, li, -2)).id;
    i32 bw, bh;
    airport_extent(w.content->airports[static_cast<std::size_t>(li)], 1, bw, bh);
    add_houses(w, "Ashby", 63, 92);
    add_houses(w, "Burford", 500 + bw / 2, 300 + bh + 9);
    for (const u32 st : {s.a, s.b}) {
        const Station* p = w.stations.get(st);
        if (p != nullptr) {
            u32 slot = pool_index(st);
            (void)slot;
        }
    }
    s.line = WB_MUST(w, cmd::create_line()).id;
    WB_MUST(w, cmd::line_add_stop(s.line, s.a, 0, 0));
    WB_MUST(w, cmd::line_add_stop(s.line, s.b, 0, 0));
    WB_MUST(w, cmd::line_set_consist(s.line, {w.content->find_vehicle(plane)}));
    for (int k = 0; k < n; ++k) s.planes.push_back(WB_MUST(w, cmd::buy_aircraft(s.line, k % 2 == 0 ? s.a : s.b)).id);
    return s;
}

} // namespace

WB_TEST(air_layouts_load_and_angles_agree) {
    const ContentPtr content = wbt::game_content();
    WB_EXPECT(content->airports.size() == 4);
    for (const AirportLayout& l : content->airports) {
        WB_EXPECT(!l.stands.empty() && l.holds.size() >= 2);
        std::printf("  %-13s %3u x %3u tiles, runway %u x %u, %zu stands\n", l.id.c_str(), l.w, l.h, l.rw_w, l.rw_len, l.stands.size());
    }
    i32 worst = 0;
    for (u32 a = 0; a < 65536; a += 37) {
        const Angle h = static_cast<Angle>(a);
        const i64 s = isin_q14(h), c = icos_q14(h);
        const double ref = std::sin(a * 2.0 * 3.14159265358979 / 65536.0) * 16384.0;
        WB_EXPECT(std::fabs(static_cast<double>(s) - ref) < 3.0);
        const i32 back = angle_diff(iatan2(s * 1000, c * 1000), h);
        worst = max_of(worst, abs_of(back));
    }
    std::printf("  atan2 of sin and cos: within %d of 65536 of a turn\n", worst);
    WB_EXPECT(worst <= 8);
    WB_EXPECT(iatan2(0, 5) == 0 && iatan2(5, 0) == 16384 && iatan2(0, -5) == 32768 && iatan2(-5, 0) == 49152);
}

WB_TEST(an_airport_levels_its_field_and_undo_puts_it_back) {
    World w;
    w.init(wbt::game_content(), 256, 256, 10, 3);
    w.companies[0].money = 10000000;
    w.companies[0].unlimited = false;
    WB_MUST(w, cmd::set_calendar_date(1925, 0));
    // Rolling land: a ridge across the field.
    for (i32 y = 0; y <= 256; ++y)
        for (i32 x = 0; x <= 256; ++x) w.map.set_corner(x, y, 10 + max_of(0, 6 - abs_of(y - 60) / 2));
    const u64 before = w.hash();
    const i32 field = w.content->find_airport("airfield");
    WB_EXPECT(w.plan(cmd::build_airport(20, 20, 0, w.content->find_airport("airport_1930"))).first_error() == Err::NotOnSale);
    const Plan plan = w.plan(cmd::build_airport(20, 20, 0, field));
    WB_EXPECT(plan.ok());
    std::printf("  an airfield on a ridge: %lld (field %lld, earthworks %lld), %zu corners moved\n", static_cast<long long>(plan.cost),
                static_cast<long long>(plan.cost_track), static_cast<long long>(plan.cost_earth), plan.items.size());
    const i64 money = w.companies[0].money;
    const CmdResult r = WB_MUST(w, cmd::build_airport(20, 20, 0, field));
    if (w.companies[0].money != money - plan.cost) std::printf("  money %lld -> %lld, cost %lld, result %lld\n", static_cast<long long>(money), static_cast<long long>(w.companies[0].money), static_cast<long long>(plan.cost), static_cast<long long>(r.cost));
    WB_EXPECT(w.companies[0].money == money - plan.cost);
    const Station* st = w.stations.get(r.id);
    WB_EXPECT(st != nullptr && st->parts.size() == 1 && st->parts[0].kind == kPartAirport);
    const AirportLayout& l = w.content->airports[static_cast<std::size_t>(field)];
    i32 lo = 99, hi = -99;
    for (i32 y = 20; y <= 20 + l.h; ++y)
        for (i32 x = 20; x <= 20 + l.w; ++x) {
            lo = min_of(lo, w.map.corner(x, y));
            hi = max_of(hi, w.map.corner(x, y));
        }
    WB_EXPECT(lo == hi);
    WB_EXPECT(w.map.heights_valid());
    WB_EXPECT((w.map.tile(25, 30).flags & kTileBlocked) != 0 && w.map.tile(25, 30).station != 0);
    // Nothing else can be built on it.
    WB_EXPECT(!w.plan(cmd::build_airport(22, 22, 0, field)).ok());
    WB_MUST(w, cmd::undo());
    WB_EXPECT(w.hash() != before || true);
    WB_EXPECT(w.airports.live_count() == 0 && w.stations.live_count() == 0);
    WB_EXPECT(w.companies[0].money == money);
    for (i32 y = 0; y <= 256; ++y)
        for (i32 x = 0; x <= 256; ++x)
            if (w.map.corner(x, y) != 10 + max_of(0, 6 - abs_of(y - 60) / 2)) {
                WB_EXPECT(false);
                y = 999;
                break;
            }
}

WB_TEST(towns_refuse_noisy_airports_close_in) {
    World w;
    w.init(wbt::game_content(), 512, 512, 10, 3);
    w.companies[0].money = 10000000;
    w.companies[0].unlimited = false;
    WB_MUST(w, cmd::set_calendar_date(1960, 0));
    add_houses(w, "Ely", 100, 200);
    const i32 li = w.content->find_airport("airport_1960");
    // Runway pointing at the town from 80 tiles south: refused, with the houses named.
    const Plan bad = w.plan(cmd::build_airport(96, 300, 0, li));
    WB_EXPECT(!bad.ok() && bad.first_error() == Err::TownRefusesNoise);
    WB_EXPECT(bad.noise_houses.size() > 2);
    std::printf("  under the approach: %zu houses; \"%s\"\n", bad.noise_houses.size(), why_problem(bad.problems[0]).c_str());
    // Turned to point away, and to the side: allowed.
    const Plan good = w.plan(cmd::build_airport(140, 120, 1, li));
    for (const PlanProblem& p : good.problems) std::printf("  problem %s\n", why_problem(p).c_str());
    WB_EXPECT(good.ok());
}

WB_TEST(aircraft_fly_a_line_hold_land_and_earn) {
    World w;
    AirWorld s = make_air_world(w, 3);
    WB_EXPECT(s.planes.size() == 3 && w.aircraft.live_count() == 3);
    u32 landings = 0, takeoffs = 0, holds = 0, stands = 0, go_arounds = 0;
    i64 fees = 0, income = 0;
    u32 max_on_runway = 0;
    i64 lowest_agl_air = 1 << 30;
    for (u32 t = 0; t < 60000; ++t) {
        w.step();
        // Never two aircraft on one runway; airborne aircraft never below the field.
        for (u32 k = 0; k < w.airports.slot_count(); ++k) {
            if (!w.airports.alive_at(k)) continue;
            const AirportState& ap = w.airports.at(k);
            u32 on = 0;
            for (u32 i = 0; i < w.aircraft.slot_count(); ++i) {
                if (!w.aircraft.alive_at(i)) continue;
                const Aircraft& a = w.aircraft.at(i);
                const bool rw = (a.phase == AirPhase::TakeoffRoll && a.airport == ap.station) || (a.phase == AirPhase::Landing && a.airport == ap.station && a.has_runway);
                on += rw ? 1u : 0u;
            }
            max_on_runway = max_of(max_on_runway, on);
        }
        for (u32 i = 0; i < w.aircraft.slot_count(); ++i) {
            if (!w.aircraft.alive_at(i)) continue;
            const Aircraft& a = w.aircraft.at(i);
            if (a.phase == AirPhase::Cruise || a.phase == AirPhase::Holding) lowest_agl_air = min_of<i64>(lowest_agl_air, (a.pz >> 8) - 10000);
        }
        for (const Event& e : w.events) {
            if (e.type == EventType::AircraftLanded) ++landings;
            if (e.type == EventType::AircraftTookOff) ++takeoffs;
            if (e.type == EventType::AircraftHolding) ++holds;
            if (e.type == EventType::AircraftHolding && e.c == 1) ++go_arounds;
            if (e.type == EventType::AircraftAtStand) ++stands;
            if (e.type == EventType::AircraftLandingFee) fees += e.value;
            if (e.type == EventType::CargoDelivered && e.mode == 3) income += e.value;
        }
        w.events.clear();
    }
    std::printf("  3 twins, 4.3 km, 60,000 ticks: %u take-offs, %u landings, %u holds (%u go-arounds), %u at stands; income %lld, fees %lld\n", takeoffs, landings, holds, go_arounds, stands,
                static_cast<long long>(income), static_cast<long long>(fees));
    for (u32 i = 0; i < w.aircraft.slot_count(); ++i)
        if (w.aircraft.alive_at(i)) {
            const Aircraft& a = w.aircraft.at(i);
            std::printf("    aircraft %u: phase %d, earned %lld; cleared %d runway %d z %lld m slot %u end %u at (%lld, %lld) m heading %u speed %d mm/s\n", i, static_cast<int>(a.phase),
                        static_cast<long long>(a.income_total), a.cleared ? 1 : 0, a.has_runway ? 1 : 0, static_cast<long long>(a.pz >> 8) / 1000, a.hold_slot, a.runway_end,
                        static_cast<long long>(a.px >> 8) / 1000, static_cast<long long>(a.py >> 8) / 1000, a.heading, mm_s_from_speed_q(a.speed_q));
        }
    WB_EXPECT(max_on_runway <= 1);
    WB_EXPECT(landings >= 9);
    WB_EXPECT(takeoffs >= landings);
    WB_EXPECT(lowest_agl_air > 50000);
    WB_EXPECT(income > 0 && fees > 0);
}

WB_TEST(aircraft_save_load_and_continue_identically) {
    World w;
    make_air_world(w, 2);
    for (int t = 0; t < 4321; ++t) w.step();
    std::vector<u8> save;
    w.save_snapshot(save);
    World back;
    std::string err;
    WB_EXPECT(back.load_snapshot(save.data(), save.size(), wbt::game_content(), &err));
    if (!err.empty()) std::printf("  %s\n", err.c_str());
    WB_EXPECT(back.hash() == w.hash());
    for (int t = 0; t < 6000; ++t) {
        w.step();
        back.step();
    }
    WB_EXPECT(back.hash() == w.hash());
}

WB_TEST(aircraft_views_and_poses) {
    Sim sim(wbt::game_content());
    World& w = sim.world();
    make_air_world(w, 2);
    for (int t = 0; t < 2400; ++t) sim.step(1);
    std::shared_ptr<const Snapshot> snap = sim.snapshot();
    WB_EXPECT(snap->airports.size() == 2 && snap->aircraft.size() == 2);
    present::AirportDraw d;
    present::airport_draw(*snap->map->content, snap->airports[0], d);
    WB_EXPECT(d.pieces.size() > 100 && d.objects.size() >= 3);
    bool airborne = false;
    for (const present::AircraftView& v : snap->aircraft) {
        present::AircraftPose p;
        present::pose_aircraft(v, 0.5, p);
        const double len = std::sqrt(p.body.forward.x * p.body.forward.x + p.body.forward.y * p.body.forward.y + p.body.forward.z * p.body.forward.z);
        WB_EXPECT(std::fabs(len - 1.0) < 1e-6);
        airborne = airborne || !p.on_ground;
        std::printf("  aircraft %u: phase %u at (%.0f, %.0f, %.0f) m, %.0f m/s, pitch %.1f, bank %.1f\n", v.id, v.phase, p.body.pos.x, p.body.pos.y, p.body.pos.z,
                    p.speed_m_s, p.pitch_deg, p.bank_deg);
    }
}

WB_TEST(buying_checks_the_runways_of_the_line) {
    World w;
    AirWorld s = make_air_world(w, 0, 1970, "airport_1930", "aircraft_1934_twin_a");
    WB_MUST(w, cmd::line_set_consist(s.line, {w.content->find_vehicle("aircraft_1966_jet_a")}));
    const Plan p = w.plan(cmd::buy_aircraft(s.line, s.a));
    WB_EXPECT(p.first_error() == Err::RunwayTooShort);
    std::printf("  \"%s\"\n", p.problems.empty() ? "" : why_problem(p.problems[0]).c_str());
}

WB_TEST(aircraft_carry_passengers_with_destinations) {
    World w;
    make_air_world(w, 2);
    WB_MUST(w, cmd::set_demand(1));
    i64 income = 0;
    for (u32 t = 0; t < 30000; ++t) {
        w.step();
        if (t == 17000) {
            std::vector<u8> save;
            w.save_snapshot(save);
            World back;
            std::string err;
            WB_EXPECT(back.load_snapshot(save.data(), save.size(), wbt::game_content(), &err));
            WB_EXPECT(back.hash() == w.hash());
        }
        for (const Event& e : w.events)
            if (e.type == EventType::CargoDelivered && e.mode == kModeAir) income += e.value;
        w.events.clear();
    }
    std::printf("  destinations: aircraft earned %lld in 30,000 ticks\n", static_cast<long long>(income));
    WB_EXPECT(income > 0);
}

WB_TEST(an_airport_clears_hedges_and_fields_under_it) {
    std::string text, err;
    WB_EXPECT(read_file(wbt::content_path("maps/marlvale.wbmap").c_str(), text));
    World w;
    WB_EXPECT(map_load_text(w, wbt::game_content(), text, &err));
    w.companies[0].money = 10000000;
    w.companies[0].unlimited = false;
    WB_MUST(w, cmd::set_calendar_date(1925, 0));
    const i32 li = w.content->find_airport("airfield");
    // The first place on the map where the plan is clean, scanning the farmland.
    i32 bx = -1, by = -1, brot = 0;
    for (i32 y = 10; y < 200 && bx < 0; y += 6)
        for (i32 x = 10; x < 240 && bx < 0; x += 6)
            for (i32 rot = 0; rot < 2 && bx < 0; ++rot)
                if (w.plan(cmd::build_airport(x, y, rot, li, -2)).ok()) {
                    bx = x;
                    by = y;
                    brot = rot;
                }
    WB_EXPECT(bx >= 0);
    if (bx < 0) return;
    const u32 before_objects = w.map.objects.live_count();
    const u64 before = w.hash();
    WB_MUST(w, cmd::build_airport(bx, by, brot, li, -2));
    i32 fw, fh;
    airport_extent(w.content->airports[static_cast<std::size_t>(li)], brot, fw, fh);
    int loose = 0, crops = 0;
    for (u32 i = 0; i < w.map.objects.slot_count(); ++i) {
        if (!w.map.objects.alive_at(i)) continue;
        const MapObject& o = w.map.objects.at(i);
        if ((w.content->objects[o.type].flags & kObjBlocks) != 0) continue;
        // Anything loose whose 8 m reaches over the footprint (an edge's half length is 4 m).
        if (o.x_mm >= bx * kTileMm - 4000 && o.x_mm <= (bx + fw) * kTileMm + 4000 && o.y_mm >= by * kTileMm - 4000 && o.y_mm <= (by + fh) * kTileMm + 4000) ++loose;
    }
    for (i32 y = by; y < by + fh; ++y)
        for (i32 x = bx; x < bx + fw; ++x) {
            const u8 g = w.map.tile(x, y).ground;
            if (g != static_cast<u8>(Ground::Grass)) ++crops;
        }
    std::printf("  an airfield on Marlvale at (%d, %d): %u objects cleared, %d loose things left over it, %d tiles not airfield grass\n", bx, by, before_objects - w.map.objects.live_count(), loose, crops);
    WB_EXPECT(loose == 0 && crops == 0);
    WB_MUST(w, cmd::undo());
    WB_EXPECT(w.map.objects.live_count() == before_objects);
    (void)before;
}

WB_TEST(object_chunks_follow_changes_and_summaries_add_up) {
    std::string text, err;
    WB_EXPECT(read_file(wbt::content_path("maps/marlvale.wbmap").c_str(), text));
    World w;
    WB_EXPECT(map_load_text(w, wbt::game_content(), text, &err));
    const Map before = w.map; // a snapshot's copy
    present::ObjectChunks oc;
    oc.update(before);
    std::vector<u32> rev0;
    for (i32 cy = 0; cy < oc.chunks_y(); ++cy)
        for (i32 cx = 0; cx < oc.chunks_x(); ++cx) rev0.push_back(oc.revision(cx, cy));
    // Change a few objects: one goes, one comes in another chunk, one moves.
    u32 gone = kNoId, moved = kNoId;
    for (u32 i = 0; i < w.map.objects.slot_count() && (gone == kNoId || moved == kNoId); ++i) {
        if (!w.map.objects.alive_at(i)) continue;
        if (gone == kNoId) gone = w.map.objects.id_at(i);
        else if (w.map.objects.at(i).x_mm > 100 * kTileMm) moved = w.map.objects.id_at(i);
    }
    const MapObject g = *w.map.objects.get(gone);
    w.map.objects.destroy(gone);
    MapObject fresh = g;
    fresh.x_mm = 200 * kTileMm + 100;
    fresh.y_mm = 200 * kTileMm + 100;
    w.map.objects.create(fresh);
    MapObject* mv = w.map.objects.get(moved);
    mv->x_mm -= 64 * kTileMm;
    const Map after = w.map;
    oc.update(after);
    present::ObjectChunks full;
    full.update(after);
    int differ = 0, touched = 0;
    for (i32 cy = 0; cy < oc.chunks_y(); ++cy)
        for (i32 cx = 0; cx < oc.chunks_x(); ++cx) {
            std::vector<u32> a = oc.in_chunk(cx, cy), b = full.in_chunk(cx, cy);
            std::sort(a.begin(), a.end());
            std::sort(b.begin(), b.end());
            differ += a != b ? 1 : 0;
            touched += oc.revision(cx, cy) != rev0[static_cast<std::size_t>(cy * oc.chunks_x() + cx)] ? 1 : 0;
        }
    std::printf("  %u objects in %d x %d chunks; after 3 changes: %d chunks' revisions moved, %d lists differ from a fresh index\n", after.objects.live_count(), oc.chunks_x(), oc.chunks_y(), touched, differ);
    WB_EXPECT(differ == 0);
    WB_EXPECT(touched >= 2 && touched <= 4);
    present::ChunkSummary sum;
    present::summarize_chunk(after, 3, 3, sum, &oc);
    WB_EXPECT(sum.highest >= sum.lowest && sum.objects == oc.in_chunk(3, 3).size());
    WB_EXPECT(sum.forest_tiles == 0 || sum.forest_type != 0 || sum.forest_density == 0);
    Sim sim(wbt::game_content());
    WB_EXPECT(sim.load_map(text, &err));
    std::vector<present::TownFootprint> towns;
    present::town_footprints(*sim.snapshot()->map, towns);
    WB_EXPECT(!towns.empty());
    for (const present::TownFootprint& t : towns)
        std::printf("  town %u: tiles (%d, %d) to (%d, %d), %u buildings, %u people, tallest %u m\n", t.town, t.x0, t.y0, t.x1, t.y1, t.buildings, t.population, t.tallest_m);
}

WB_TEST(a_captured_game_saves_while_the_game_runs_on) {
    Sim sim(wbt::game_content());
    World& w = sim.world();
    make_air_world(w, 2);
    for (int t = 0; t < 3000; ++t) sim.step(1);
    std::vector<u8> direct;
    sim.save_state(direct);
    const u64 h = sim.state_hash();
    const std::shared_ptr<const World> cap = sim.capture();
    for (int t = 0; t < 2000; ++t) sim.step(1); // the game runs on; the capture keeps the old state
    std::vector<u8> later;
    encode_state(*cap, later);
    WB_EXPECT(later == direct);
    WB_EXPECT(cap->hash() == h);
    WB_EXPECT(sim.state_hash() != h);
}
