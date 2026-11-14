// Trains, determinism, snapshots, map files and the golden replay.
#include <algorithm>
#include <cmath>

#include "test_util.h"

#include "wb/present/object.h"
#include "wb/present/terrain.h"

using namespace wb;

namespace {

// Distance of the head along the row-6 main line, for the loop scenario (mm from x = 0).
struct Seen {
    int arrivals = 0;
    int departures = 0;
    int whistles = 0;
    u32 first_arrival_tick = 0;
    u32 second_arrival_tick = 0;
};

void drain(World& w, Seen& seen) {
    for (const Event& e : w.events) {
        if (e.type == EventType::TrainArrived) {
            ++seen.arrivals;
            if (seen.arrivals == 1) seen.first_arrival_tick = e.tick;
            if (seen.arrivals == 2) seen.second_arrival_tick = e.tick;
        } else if (e.type == EventType::TrainDeparted) {
            ++seen.departures;
        } else if (e.type == EventType::TrainWhistle) {
            ++seen.whistles;
        }
    }
    w.events.clear();
}

std::vector<u8> snapshot_of(const World& w) {
    std::vector<u8> out;
    w.save_snapshot(out);
    return out;
}

} // namespace

WB_TEST(train_runs_laps_and_stops_centred) {
    World w;
    const wbt::LoopScenario sc = wbt::make_loop_world(w, wbt::test_content(), 11);
    const Train& t = *w.trains.get(sc.train);
    WB_EXPECT(t.state == TrainState::Dwelling);
    WB_EXPECT_EQ(t.spec.length_mm, 9600 + 6800 + 4 * 16600 + 16600);
    Seen seen;
    i32 top_speed = 0;
    const u32 head_tile = w.map.tile_index(28, 6);
    for (int i = 0; i < 30 * 60 * 12; ++i) {
        w.step();
        top_speed = max_of(top_speed, mm_s_from_speed_q(t.speed_q));
        // The plan always reaches beyond the head: two legs are kept.
        if (t.state != TrainState::Dwelling) WB_EXPECT(t.leg_count >= 1);
        if (t.state == TrainState::Dwelling && t.dwell_left > 0) {
            // Standing exactly where it was first placed: centred on the platform.
            WB_EXPECT_EQ(ref_tile(t.path[t.head_idx].ref), head_tile);
            WB_EXPECT_EQ(t.head_off, 1700);
            WB_EXPECT_EQ(t.speed_q, 0);
        }
        drain(w, seen);
    }
    WB_EXPECT(seen.arrivals >= 4);
    WB_EXPECT(seen.departures >= 4);
    WB_EXPECT(seen.whistles >= 4);
    WB_EXPECT(top_speed > 8000);                       // it gets going
    WB_EXPECT(top_speed <= t.spec.max_speed_mm_s + 40);
    const u32 lap = seen.second_arrival_tick - seen.first_arrival_tick;
    WB_EXPECT(lap > 30 * 60 && lap < 30 * 240);        // between one and four minutes
    // The path does not grow without bound.
    WB_EXPECT(t.path.size() < 400);
}

WB_TEST(train_obeys_curve_and_line_limits) {
    World w;
    const wbt::LoopScenario sc = wbt::make_loop_world(w, wbt::test_content(), 11);
    const Train& t = *w.trains.get(sc.train);
    const i32 curve_limit = kink_speed_limit_mm_s(5 * kDiagonalMm);
    for (int i = 0; i < 30 * 60 * 5; ++i) {
        w.step();
        // Whenever any part of the train is on a kink, it is within that kink's limit.
        i64 behind = t.head_off;
        for (u32 k = t.head_idx; k > 0 && behind <= t.spec.length_mm; --k) {
            if (t.path[k].kink != 0) WB_EXPECT(mm_s_from_speed_q(t.speed_q) <= curve_limit + 40);
            behind += t.path[k - 1].len;
        }
    }
    WB_MUST(w, cmd::line_set_speed(sc.line, 6000));
    for (int i = 0; i < 30 * 30; ++i) w.step(); // time to brake down to the new limit
    for (int i = 0; i < 30 * 60 * 3; ++i) {
        w.step();
        WB_EXPECT(mm_s_from_speed_q(t.speed_q) <= 6040);
    }
}

WB_TEST(train_slows_uphill) {
    // Two straight lines, one level and one climbing a level per tile; the same train on each.
    i64 run_mm[2] = {0, 0};
    i32 speed[2] = {0, 0};
    for (int variant = 0; variant < 2; ++variant) {
        World w;
        w.init(wbt::test_content(), 150, 8, 4, 5);
        if (variant == 1) {
            for (i32 x = 24; x <= 150; ++x) {
                const i32 level = min_of(4 + (x - 24), 54);
                for (i32 y = 0; y <= 8; ++y) w.map.set_corner(x, y, level);
            }
            WB_EXPECT(w.map.heights_valid());
        }
        Turtle turtle = Turtle::at(2, 4, kEdgeW, 2);
        WB_EXPECT(wbt::lay(w, turtle, 140));
        const u32 far_station = WB_MUST(w, cmd::build_station(120, 4, kAxisEW, 14, kTilePlatformA)).id;
        const u32 line = WB_MUST(w, cmd::create_line()).id;
        WB_MUST(w, cmd::line_add_stop(line, far_station, 0, 60));
        const u32 train = WB_MUST(w, cmd::create_train(line)).id;
        for (const char* v : {"loco_express_a", "tender_express_a", "coach_bogie_a", "coach_bogie_a", "coach_bogie_a", "coach_bogie_a", "coach_brake_a"})
            WB_MUST(w, cmd::train_add_vehicle(train, w.content->find_vehicle(v)));
        WB_MUST(w, cmd::place_train(train, 17, 4, kLayerSurface, kPieceEW, 0, 4000));
        for (int i = 0; i < 30 * 60; ++i) w.step();
        run_mm[variant] = w.trains.get(train)->odometer_mm;
        speed[variant] = mm_s_from_speed_q(w.trains.get(train)->speed_q);
    }
    if (!(run_mm[1] > 100000 && run_mm[1] < run_mm[0] - 50000))
        std::printf("  level: %lld mm at %d mm/s; uphill: %lld mm at %d mm/s\n", static_cast<long long>(run_mm[0]), speed[0],
                    static_cast<long long>(run_mm[1]), speed[1]);
    WB_EXPECT(run_mm[1] > 100000);            // it does climb
    WB_EXPECT(run_mm[1] < run_mm[0] - 50000); // but clearly slower than on the level
    WB_EXPECT(speed[1] < speed[0]);
}

WB_TEST(same_seed_and_commands_give_the_same_hash) {
    u64 hashes[2] = {0, 0};
    for (int run = 0; run < 2; ++run) {
        World w;
        wbt::make_loop_world(w, wbt::test_content(), 42);
        for (int i = 0; i < 2000; ++i) w.step();
        wbt::add_goods_train(w);
        for (int i = 0; i < 6000; ++i) w.step();
        hashes[run] = w.hash();
    }
    WB_EXPECT(hashes[0] == hashes[1]);
    World other;
    wbt::make_loop_world(other, wbt::test_content(), 43); // only the seed differs
    WB_EXPECT(other.hash() != hashes[0]);
}

WB_TEST(save_load_continue_equals_uninterrupted) {
    World straight;
    wbt::make_loop_world(straight, wbt::test_content(), 9);
    wbt::add_goods_train(straight);
    World broken;
    wbt::make_loop_world(broken, wbt::test_content(), 9);
    wbt::add_goods_train(broken);
    // Interrupt at awkward moments: mid-dwell, while pulling away, at speed, while braking.
    const int cuts[] = {1, 137, 599, 640, 1500, 2977, 3001, 4444};
    int done = 0;
    for (const int cut : cuts) {
        while (done < cut) {
            straight.step();
            broken.step();
            ++done;
        }
        const std::vector<u8> bytes = snapshot_of(broken);
        World loaded;
        std::string err;
        WB_EXPECT(loaded.load_snapshot(bytes.data(), bytes.size(), wbt::test_content(), &err));
        WB_EXPECT(loaded.hash() == broken.hash());
        WB_EXPECT(snapshot_of(loaded) == bytes); // saving again gives the same bytes
        broken = loaded;
        WB_EXPECT(broken.hash() == straight.hash());
    }
    for (int i = 0; i < 3000; ++i) {
        straight.step();
        broken.step();
    }
    WB_EXPECT(broken.hash() == straight.hash());
    WB_EXPECT_EQ(broken.tick, straight.tick);
}

WB_TEST(snapshot_rejects_damage) {
    World w;
    wbt::make_loop_world(w, wbt::test_content(), 9);
    for (int i = 0; i < 700; ++i) w.step();
    std::vector<u8> bytes = snapshot_of(w);
    std::string err;
    World out;
    WB_EXPECT(!out.load_snapshot(bytes.data(), bytes.size() - 1, wbt::test_content(), &err));
    WB_EXPECT(!out.load_snapshot(bytes.data(), 3, wbt::test_content(), &err));
    std::vector<u8> wrong = bytes;
    wrong[0] ^= 0xFF;
    WB_EXPECT(!out.load_snapshot(wrong.data(), wrong.size(), wbt::test_content(), &err));
    wrong = bytes;
    wrong[4] = 99; // version
    WB_EXPECT(!out.load_snapshot(wrong.data(), wrong.size(), wbt::test_content(), &err));
    // Random corruption must never crash; it either fails or loads something self-consistent.
    Rng rng;
    rng.seed(77);
    for (int i = 0; i < 300; ++i) {
        wrong = bytes;
        wrong[rng.below(static_cast<u32>(wrong.size()))] = static_cast<u8>(rng.next_u32());
        World probe;
        if (probe.load_snapshot(wrong.data(), wrong.size(), wbt::test_content(), &err)) {
            for (int k = 0; k < 5; ++k) probe.step();
        }
    }
    WB_EXPECT(out.load_snapshot(bytes.data(), bytes.size(), wbt::test_content(), &err));
}

WB_TEST(commands_apply_on_their_tick_in_order) {
    World a;
    wbt::make_loop_world(a, wbt::test_content(), 5);
    World b = a;
    // Submitted early for tick 50 ...
    Command c1 = cmd::build_track(40, 40, piece_bit(kPieceNS));
    c1.tick = 50;
    Command c2 = cmd::remove_track(40, 40, piece_bit(kPieceNS));
    c2.tick = 50;
    Command c3 = cmd::build_track(41, 40, piece_bit(kPieceNS));
    c3.tick = 20;
    a.submit(c1);
    a.submit(c2);
    a.submit(c3); // earlier tick, submitted later: still runs first
    WB_EXPECT_EQ(a.queue[0].tick, 20);
    for (int i = 0; i < 20; ++i) a.step();
    WB_EXPECT_EQ(a.map.tile(41, 40).track, 0);
    a.step();
    WB_EXPECT(a.map.tile(41, 40).track != 0);
    for (int i = 0; i < 40; ++i) a.step();
    WB_EXPECT_EQ(a.map.tile(40, 40).track, 0); // built then removed, in submission order
    // ... equals submitting on the tick itself.
    for (int i = 0; i < 20; ++i) b.step();
    b.submit(cmd::build_track(41, 40, piece_bit(kPieceNS)));
    for (int i = 0; i < 30; ++i) b.step();
    b.submit(cmd::build_track(40, 40, piece_bit(kPieceNS)));
    b.submit(cmd::remove_track(40, 40, piece_bit(kPieceNS)));
    for (int i = 0; i < 11; ++i) b.step();
    WB_EXPECT(a.hash() == b.hash());
    // Pending commands are part of a snapshot.
    Command late = cmd::build_track(42, 40, piece_bit(kPieceNS));
    late.tick = a.tick + 30;
    a.submit(late);
    const std::vector<u8> bytes = snapshot_of(a);
    World loaded;
    std::string err;
    WB_EXPECT(loaded.load_snapshot(bytes.data(), bytes.size(), wbt::test_content(), &err));
    for (int i = 0; i < 40; ++i) {
        a.step();
        loaded.step();
    }
    WB_EXPECT(loaded.map.tile(42, 40).track != 0);
    WB_EXPECT(loaded.hash() == a.hash());
}

WB_TEST(two_trains_never_share_track) {
    World w;
    const wbt::LoopScenario sc = wbt::make_loop_world(w, wbt::test_content(), 21);
    const u32 goods = wbt::add_goods_train(w);
    const Train& a = *w.trains.get(sc.train);
    const Train& b = *w.trains.get(goods);
    // A slow goods train, so that the express catches it up on the single line.
    WB_MUST(w, cmd::line_set_speed(b.line, 5000));
    Seen seen;
    const int failures_before = wbt::g_failures;
    int blocked_ticks = 0;
    i64 goods_start = b.odometer_mm;
    std::vector<PieceRef> held;
    for (int i = 0; i < 30 * 60 * 25; ++i) {
        w.step();
        // The pieces under and ahead of each train are held by that train alone.
        held.clear();
        for (const Train* t : {&a, &b}) {
            const u32 index = t == &a ? pool_index(sc.train) : pool_index(goods);
            for (u32 k = t->tail_idx; k <= t->res_idx; ++k) {
                WB_EXPECT_EQ(w.res.holder(t->path[k].ref), index);
                held.push_back(ref_key(t->path[k].ref));
            }
            WB_EXPECT(t->head_idx >= t->tail_idx && t->head_idx <= t->res_idx);
        }
        std::sort(held.begin(), held.end());
        WB_EXPECT(std::adjacent_find(held.begin(), held.end()) == held.end());
        if (a.state == TrainState::Blocked || b.state == TrainState::Blocked) ++blocked_ticks;
        if (wbt::g_failures > failures_before + 10) break;
        drain(w, seen);
    }
    WB_EXPECT(seen.arrivals >= 6);          // both keep running: no deadlock
    WB_EXPECT(b.odometer_mm - goods_start > 2000000);
    WB_EXPECT(blocked_ticks > 0);           // and they did get in each other's way
}

WB_TEST(editing_track_reroutes_or_stops_trains) {
    World w;
    const wbt::LoopScenario sc = wbt::make_loop_world(w, wbt::test_content(), 8);
    const Train& t = *w.trains.get(sc.train);
    for (int i = 0; i < 1500; ++i) w.step(); // well on its way
    WB_EXPECT(t.state != TrainState::Dwelling);
    // Track under or just ahead of the train cannot be removed.
    const PieceRef head = t.path[t.head_idx].ref;
    const i32 hx = w.map.tile_x(ref_tile(head));
    const i32 hy = w.map.tile_y(ref_tile(head));
    WB_EXPECT(w.validate(cmd::remove_track(hx, hy, piece_bit(ref_piece(head)))).err == Err::TrainInTheWay);
    // Cut the loop on the far (north) side: the plan beyond is dropped and the train stops before the gap.
    WB_MUST(w, cmd::remove_track(20, 31, piece_bit(kPieceEW)));
    for (int i = 0; i < 30 * 240; ++i) w.step();
    WB_EXPECT_EQ(t.speed_q, 0);
    WB_EXPECT(t.state == TrainState::NoRoute);
    for (u32 k = t.tail_idx; k < t.path.size(); ++k) WB_EXPECT(piece_present(w.map, t.path[k].ref));
    // Mend it: the train finds its way again and arrives.
    WB_MUST(w, cmd::build_track(20, 31, piece_bit(kPieceEW)));
    Seen seen;
    w.events.clear();
    for (int i = 0; i < 30 * 240; ++i) w.step();
    drain(w, seen);
    WB_EXPECT(seen.arrivals >= 1);
}

WB_TEST(map_file_round_trip) {
    World w;
    wbt::make_loop_world(w, wbt::test_content(), 77);
    wbt::add_goods_train(w);
    Map& m = w.map;
    // Dress it up: a pond, fields, objects, a bridge, a tunnel hill, a backdrop.
    for (i32 y = 20; y <= 23; ++y)
        for (i32 x = 18; x <= 22; ++x) m.set_corner(x, y, 2);
    WB_MUST(w, cmd::set_water(18, 20, 21, 22, 3));
    WB_MUST(w, cmd::set_ground(16, 12, 24, 18, static_cast<i32>(Ground::FieldCereal), 0x25));
    WB_MUST(w, cmd::set_ground(25, 12, 30, 18, static_cast<i32>(Ground::RoadCobble), 0));
    WB_MUST(w, cmd::place_object(w.content->find_object("church_a"), 28 * kTileMm, 22 * kTileMm + 4000, 0, 5));
    WB_MUST(w, cmd::place_object(w.content->find_object("tree_oak_b"), 300000, 170000, 3, 4000000000u));
    WB_MUST(w, cmd::place_object(w.content->find_object("hedge_straight"), 16 * kTileMm + 4000, 12 * kTileMm, 0, 1));
    WB_MUST(w, cmd::set_forest(2, 40, 6, 44, w.content->find_object("tree_spruce_a"), 180));
    WB_MUST(w, cmd::build_bridge(18, 21, 21, 21, 6));
    WB_MUST(w, cmd::set_name(0, 0, "Test Valley"));
    WB_MUST(w, cmd::set_calendar_date(1905, 131));
    w.companies[0].name = "Valley Railway";
    m.backdrop.cell_mm = 64000;
    m.backdrop.origin_x_mm = -128000;
    m.backdrop.origin_y_mm = -128000;
    m.backdrop.w = 3;
    m.backdrop.h = 2;
    m.backdrop.height_dm = {10, 20, 30, 40, 50, -5};
    m.backdrop.cover = {0, 1, 7, 7, 0, 10};
    std::string text;
    map_save_text(w, text);
    World loaded;
    std::string err;
    const bool ok = map_load_text(loaded, wbt::test_content(), text, &err);
    if (!ok) std::printf("  map load error: %s\n", err.c_str());
    WB_EXPECT(ok);
    if (!ok) return;
    std::string again;
    map_save_text(loaded, again);
    WB_EXPECT(again == text);
    // A map holds the starting state, not what trains remember of track that was
    // edited behind them, so compare two loads rather than the edited original.
    World second;
    WB_EXPECT(map_load_text(second, wbt::test_content(), again, &err));
    WB_EXPECT(loaded.hash() == second.hash());
    WB_EXPECT_EQ(loaded.map.objects.live_count(), w.map.objects.live_count());
    WB_EXPECT_EQ(loaded.trains.live_count(), 2);
    WB_EXPECT(loaded.map.name == "Test Valley");
    WB_EXPECT(loaded.cal.day_of_year() == 131 && loaded.cal.year == 1905);
    WB_EXPECT_EQ(loaded.map.tile(19, 21).water_level, 3);
    WB_EXPECT_EQ(loaded.map.tile(19, 21).bridge, kAxisEW);
    for (int i = 0; i < 4000; ++i) {
        second.step();
        loaded.step();
    }
    WB_EXPECT(loaded.hash() == second.hash());
    WB_EXPECT(loaded.trains.at(0).odometer_mm > 100000);
    // Errors carry a line number.
    std::string bad = text;
    const std::size_t pos = bad.find("\ntrack ");
    bad.replace(pos + 1, 5, "trakc");
    WB_EXPECT(!map_load_text(loaded, wbt::test_content(), bad, &err));
    WB_EXPECT(err.find("line ") == 0);
}

// ---- The golden replay ---------------------------------------------------------
// tests/golden/loop.wbreplay records a game: its commands and the state hash at
// several ticks. It must reproduce exactly, on every platform and compiler,
// forever. If it fails, the simulation's behaviour changed. See docs/core/testing.md.

WB_TEST(golden_replay) {
    std::string text;
    if (!read_file(wbt::data_path("golden/loop.wbreplay").c_str(), text)) {
        wbt::report_failure(__FILE__, __LINE__, "cannot read tests/golden/loop.wbreplay");
        return;
    }
    Replay rp;
    std::string err;
    const bool parsed = replay_parse(text, rp, &err);
    if (!parsed) std::printf("  %s\n", err.c_str());
    WB_EXPECT(parsed);
    if (!parsed) return;
    WB_EXPECT(rp.checks.size() >= 4);
    WB_EXPECT(rp.end_tick >= 9000);
    World w;
    const bool ran = replay_run(rp, wbt::test_content(), std::string_view(), w, &err);
    if (!ran) std::printf("  %s\n  (if the change in behaviour is intended: docs/core/testing.md, \"Blessing\")\n", err.c_str());
    WB_EXPECT(ran);
    // Writing it back gives the same text: the format is canonical.
    std::string again;
    replay_write(rp, again);
    WB_EXPECT(again == text);
}

WB_TEST(recorded_log_replays_to_the_same_state) {
    // Record a game through World::log, then run the recording as a replay.
    Replay rp;
    rp.width = 48;
    rp.height = 48;
    rp.base_level = 4;
    rp.seed = 99;
    World w;
    w.log = &rp.commands;
    wbt::make_loop_world(w, wbt::test_content(), 99);
    for (int i = 0; i < 900; ++i) w.step();
    wbt::add_goods_train(w);
    for (int i = 0; i < 2100; ++i) w.step();
    w.log = nullptr;
    rp.end_tick = w.tick;
    rp.checks.push_back({w.tick, w.hash()});
    std::string text;
    replay_write(rp, text);
    Replay parsed;
    std::string err;
    WB_EXPECT(replay_parse(text, parsed, &err));
    World again;
    const bool ran = replay_run(parsed, wbt::test_content(), std::string_view(), again, &err);
    if (!ran) std::printf("  %s\n", err.c_str());
    WB_EXPECT(ran);
    WB_EXPECT(again.hash() == w.hash());
}

// ---- Hollowbrook, with the real game content ------------------------------------

namespace {
bool load_hollowbrook(World& w, std::string* text_out = nullptr) {
    std::string text;
    if (!read_file(wbt::content_path("maps/hollowbrook.wbmap").c_str(), text)) {
        wbt::report_failure(__FILE__, __LINE__, "cannot read content/maps/hollowbrook.wbmap");
        return false;
    }
    std::string err;
    if (!map_load_text(w, wbt::game_content(), text, &err)) {
        std::printf("  %s\n", err.c_str());
        wbt::report_failure(__FILE__, __LINE__, "hollowbrook.wbmap does not load");
        return false;
    }
    if (text_out != nullptr) *text_out = text;
    return true;
}
} // namespace

WB_TEST(hollowbrook_is_what_the_diorama_needs) {
    World w;
    std::string text;
    if (!load_hollowbrook(w, &text)) return;
    const Map& m = w.map;
    WB_EXPECT(m.width() == 64 && m.height() == 64);
    WB_EXPECT(m.heights_valid());
    // The file is canonical: saving the loaded world gives the same text.
    std::string again;
    map_save_text(w, again);
    WB_EXPECT(again == text);
    int low = 99;
    int high = 0;
    for (i32 y = 0; y <= 64; ++y)
        for (i32 x = 0; x <= 64; ++x) {
            low = min_of(low, m.corner(x, y));
            high = max_of(high, m.corner(x, y));
        }
    WB_EXPECT(low <= 2 && high >= 20 && high <= 24);
    int bridge_tiles = 0;
    int tunnel_tiles = 0;
    int water_tiles = 0;
    int pieces = 0;
    int grounds[static_cast<int>(Ground::Count)] = {};
    for (u32 ti = 0; ti < m.tile_count(); ++ti) {
        const Tile& t = m.tile_at(ti);
        if (t.bridge != kAxisNone) ++bridge_tiles;
        if (t.tunnel != kAxisNone) ++tunnel_tiles;
        if (t.ground == static_cast<u8>(Ground::Water)) ++water_tiles;
        ++grounds[t.ground];
        for (int p = 0; p < kPieceCount; ++p)
            if ((t.track & (1u << p)) != 0) ++pieces;
    }
    WB_EXPECT_EQ(bridge_tiles, 10 + 5); // the viaduct and the river bridge
    WB_EXPECT_EQ(tunnel_tiles, 9);
    WB_EXPECT(water_tiles > 150);
    WB_EXPECT(pieces + bridge_tiles + tunnel_tiles >= 200); // the loop, the station loops, two yard roads, a headshunt
    for (const Ground gk : {Ground::Grass, Ground::Meadow, Ground::Pasture, Ground::FieldCereal, Ground::FieldRapeseed, Ground::FieldRoots,
                            Ground::FieldPloughed, Ground::ForestFloor, Ground::RoadCobble, Ground::LaneDirt, Ground::Paving, Ground::Garden})
        WB_EXPECT(grounds[static_cast<int>(gk)] > 0);
    WB_EXPECT_EQ(w.stations.live_count(), 1);
    std::vector<PlatformRun> runs;
    w.station_runs(w.stations.at(0), runs);
    WB_EXPECT_EQ(runs.size(), 3); // two platform tracks and the goods loop
    WB_EXPECT_EQ(w.trains.live_count(), 2);
    WB_EXPECT(m.objects.live_count() > 1500);
    int buildings = 0;
    for (u32 i = 0; i < m.objects.slot_count(); ++i)
        if (m.objects.alive_at(i) && w.content->objects[m.objects.at(i).type].category == ObjCategory::Building) ++buildings;
    WB_EXPECT(buildings >= 50 && buildings <= 75); // the village, the station, three farms and the mills
    WB_EXPECT(m.backdrop.w == 57 && m.backdrop.cell_mm == 64000); // 1.5 km of land beyond every edge
    WB_EXPECT_EQ(w.cal.year, 1905);
    // A place has people in it, and they do not all face the grid.
    int people = 0;
    int turned = 0;
    for (u32 i = 0; i < m.objects.slot_count(); ++i) {
        if (!m.objects.alive_at(i)) continue;
        if (w.content->objects[m.objects.at(i).type].id.rfind("person_", 0) == 0) ++people;
        if (m.objects.at(i).fine != 0) ++turned;
    }
    WB_EXPECT(people >= 150);
    WB_EXPECT(turned >= 1000); // boundaries are laid as lines across country, not along tile edges
    // Half the valley is under trees: hedgerow trees, belts by the river and the line, copses, orchards.
    int growing = 0;
    for (u32 i = 0; i < m.objects.slot_count(); ++i) {
        if (!m.objects.alive_at(i)) continue;
        const std::string& oid = w.content->objects[m.objects.at(i).type].id;
        if (oid.rfind("tree_", 0) == 0 || oid.rfind("bush_", 0) == 0) ++growing;
    }
    WB_EXPECT(growing >= 3400 && growing <= 4600);
    // Structures fit their sites. The weir is the real thing: modules in a row along the crest
    // with a bank end at either side. The stone road bridge springs 1.9 m below its road, so
    // the lane must cross at least 2.5 m above the river.
    int weir_modules = 0;
    int weir_ends = 0;
    for (u32 i = 0; i < m.objects.slot_count(); ++i) {
        if (!m.objects.alive_at(i)) continue;
        const MapObject& o = m.objects.at(i);
        const std::string& oid = w.content->objects[o.type].id;
        if (oid == "weir_a") ++weir_modules;
        if (oid == "weir_end_a" || oid == "weir_end_a_m") ++weir_ends;
        if (oid == "weir_a" || oid == "weir_end_a" || oid == "weir_end_a_m") {
            WB_EXPECT_EQ(o.rot, 1); // the water falls east
            WB_EXPECT_EQ(m.tile(o.x_mm / kTileMm, min_of(o.y_mm / kTileMm, 63)).water_level, 3); // it stands in the pond's tiles and takes the pond's level
        }
        if (oid == "bridge_road_stone_a") {
            const i32 tx = o.x_mm / kTileMm;
            const i32 row = o.y_mm / kTileMm; // the corner row under the crown
            const i32 water = m.tile(tx, row).water_level;
            WB_EXPECT(m.corner(tx, row - 1) == m.corner(tx, row + 1));       // the lane is level across it
            WB_EXPECT(m.corner(tx, row - 1) == m.corner(tx + 1, row - 1));
            WB_EXPECT(m.corner(tx, row - 1) - water >= 3);
            WB_EXPECT(m.corner(tx, row) < water);                           // and there is water under the arch
            WB_EXPECT(present::road_bridge_level_m(m, o, w.content->objects[o.type]) == m.corner(tx, row - 1)); // what the renderer is told
        }
    }
    WB_EXPECT(weir_modules >= 4 && weir_modules <= 6);
    WB_EXPECT_EQ(weir_ends, 2);
    // The weir's tail pool is as wide as the weir with its two end pieces: water under all six.
    for (i32 y = 33; y <= 38; ++y) {
        WB_EXPECT_EQ(m.tile(29, y).ground, static_cast<u8>(Ground::Water));
        WB_EXPECT_EQ(m.tile(29, y).water_level, 2);
    }
    // Straight track before a bridge: the two tiles beyond each end of a bridge run carry the
    // one straight piece and nothing else, so a curve is over before the abutment's walls.
    for (i32 y = 0; y < 64; ++y)
        for (i32 x = 0; x < 64; ++x) {
            if (m.tile(x, y).bridge != kAxisNS) continue;
            for (const i32 step : {-1, 1}) {
                if (m.tile(x, y + step).bridge != kAxisNone) continue; // not an end of the run
                WB_EXPECT_EQ(m.tile(x, y + step).track, piece_bit(kPieceNS));
                WB_EXPECT_EQ(m.tile(x, y + 2 * step).track, piece_bit(kPieceNS));
            }
        }
    // Both platforms are twelve tiles and the goods loop ten: a station draws inside them.
    WB_EXPECT(runs[0].tiles == 12 && runs[1].tiles == 12 && runs[2].tiles == 10);
    // The cast. Every figure stands where it belongs and can get to: nobody on a tile that
    // carries track, unless it is a platform or a road crossing. The first pass's pose sets are
    // gone. People are at work, and washing hangs on a line (one origin, one rotation).
    int retired = 0;
    int on_rails = 0;
    int at_work = 0;
    int washing = 0;
    for (u32 i = 0; i < m.objects.slot_count(); ++i) {
        if (!m.objects.alive_at(i)) continue;
        const MapObject& o = m.objects.at(i);
        const std::string& oid = w.content->objects[o.type].id;
        if (oid.rfind("person_walk_", 0) == 0 || oid.rfind("animal_horse_b", 0) == 0 || oid.rfind("animal_bird_a", 0) == 0) ++retired;
        if (oid == "person_labourer_a" || oid == "person_smith_a" || oid == "person_mower_a" || oid == "person_farmhand_a" || oid == "person_angler_a") ++at_work;
        if (oid.rfind("person_", 0) == 0) {
            const Tile& t = m.tile(o.x_mm / kTileMm, o.y_mm / kTileMm);
            const Ground gr = static_cast<Ground>(t.ground);
            const bool road = gr == Ground::RoadCobble || gr == Ground::LaneDirt || gr == Ground::Paving;
            if (t.track != 0 && (t.flags & (kTilePlatformA | kTilePlatformB)) == 0 && !road) ++on_rails;
        }
        if (oid == "prop_life_washing_a") {
            ++washing;
            bool on_line = false;
            for (u32 k = 0; k < m.objects.slot_count(); ++k) {
                if (!m.objects.alive_at(k)) continue;
                const MapObject& line = m.objects.at(k);
                on_line = on_line || (w.content->objects[line.type].id == "prop_life_clothesline_bare" && line.x_mm == o.x_mm && line.y_mm == o.y_mm && line.rot == o.rot && line.fine == o.fine);
            }
            WB_EXPECT(on_line);
        }
    }
    WB_EXPECT_EQ(retired, 0);
    WB_EXPECT_EQ(on_rails, 0);
    WB_EXPECT(at_work >= 12);
    WB_EXPECT(washing >= 5);
    // Stones lie where stones lie. The ford (tiles (44, 37..40)) is crossed on the two low
    // flat-topped stones only, a stride apart; no stone stands in the water; no two stones lie
    // in one another, and no stone has its twin beside it.
    int stepping = 0;
    int stones_wrong = 0;
    const auto stone_r = [](const std::string& sid) { return sid[5] == 'a' ? 0.65 : (sid[5] == 'b' ? 1.25 : 1.95); };
    for (u32 i = 0; i < m.objects.slot_count(); ++i) {
        if (!m.objects.alive_at(i)) continue;
        const MapObject& o = m.objects.at(i);
        const std::string& oid = w.content->objects[o.type].id;
        if (oid.rfind("rock_", 0) != 0) continue;
        const i32 tx = o.x_mm / kTileMm;
        const i32 ty = o.y_mm / kTileMm;
        if (static_cast<Ground>(m.tile(tx, ty).ground) == Ground::Water) ++stones_wrong;
        const bool ford = tx == 44 && ty >= 37 && ty <= 40 && o.x_mm > 352000 && o.x_mm < 353500;
        if (ford) {
            ++stepping;
            if (oid != "rock_a" && oid != "rock_a2") ++stones_wrong;
        }
        for (u32 k = 0; k < i; ++k) {
            if (!m.objects.alive_at(k)) continue;
            const MapObject& other = m.objects.at(k);
            const std::string& kid = w.content->objects[other.type].id;
            if (kid.rfind("rock_", 0) != 0) continue;
            const double apart = std::hypot((other.x_mm - o.x_mm) / 1000.0, (other.y_mm - o.y_mm) / 1000.0);
            if (apart < stone_r(oid) + stone_r(kid)) ++stones_wrong;
            if (kid == oid && apart < (ford ? 1.0 : 6.0)) ++stones_wrong;
            if (ford && apart < 1.2) ++stones_wrong; // a stride apart, not a causeway
        }
    }
    WB_EXPECT(stepping >= 14 && stepping <= 22);
    WB_EXPECT_EQ(stones_wrong, 0);
    // About one sheep in six lies down, and never alone: another sheep is within 10 m of her.
    // An angler stands where his float can ride: his feet 0.2 to 0.4 m above the water (his
    // sidecar's water_below_m is 0.30), and water, not bank, 3 m in front of him.
    present::Terrain land;
    land.build(m);
    int sheep = 0;
    int lying = 0;
    int anglers = 0;
    for (u32 i = 0; i < m.objects.slot_count(); ++i) {
        if (!m.objects.alive_at(i)) continue;
        const MapObject& o = m.objects.at(i);
        const ObjectType& type = w.content->objects[o.type];
        if (type.id.rfind("animal_sheep", 0) == 0) ++sheep;
        if (type.id == "animal_sheep_c") {
            ++lying;
            bool company = false;
            for (u32 k = 0; k < m.objects.slot_count(); ++k) {
                if (k == i || !m.objects.alive_at(k)) continue;
                const MapObject& other = m.objects.at(k);
                company = company || (w.content->objects[other.type].id.rfind("animal_sheep", 0) == 0 && std::hypot((other.x_mm - o.x_mm) / 1000.0, (other.y_mm - o.y_mm) / 1000.0) < 10.0);
            }
            WB_EXPECT(company);
        }
        if (type.id == "person_angler_a") {
            ++anglers;
            const double x = o.x_mm / 1000.0;
            const double y = o.y_mm / 1000.0;
            const Tile& tile = m.tile(o.x_mm / kTileMm, o.y_mm / kTileMm);
            WB_EXPECT_EQ(tile.ground, static_cast<u8>(Ground::Water)); // on the bank's slope: a water tile's dry margin
            const double above = land.height(x, y) - tile.water_level;
            WB_EXPECT(above > 0.2 && above < 0.4);
            const double yaw = present::object_yaw_deg(o, type) * 3.14159265358979 / 180.0;
            WB_EXPECT(land.height(x + 3.0 * std::sin(yaw), y - 3.0 * std::cos(yaw)) < tile.water_level - 0.15);
        }
    }
    WB_EXPECT(lying * 8 >= sheep && lying * 4 <= sheep);
    WB_EXPECT_EQ(anglers, 3);
}

WB_TEST(hollowbrook_trains_run_lap_after_lap) {
    World w;
    if (!load_hollowbrook(w)) return;
    const Train& express = w.trains.at(0);
    const Train& goods = w.trains.at(1);
    WB_EXPECT(express.state == TrainState::Dwelling && goods.state == TrainState::Dwelling);
    const u32 express_tile = ref_tile(express.path[express.head_idx].ref);
    const i32 express_off = express.head_off;
    int arrivals[2] = {0, 0};
    u32 last_arrival = 0;
    u32 laps[8] = {};
    int lap_count = 0;
    i32 top = 0;
    for (int i = 0; i < 30 * 60 * 20; ++i) {
        w.step();
        top = max_of(top, mm_s_from_speed_q(express.speed_q));
        for (const Event& e : w.events) {
            if (e.type != EventType::TrainArrived) continue;
            const u32 who = pool_index(e.a);
            ++arrivals[who];
            if (who == 0) {
                if (arrivals[0] > 1 && lap_count < 8) laps[lap_count++] = e.tick - last_arrival;
                last_arrival = e.tick;
                // Every time, the express stops exactly where the map put it: centred on platform 1.
                WB_EXPECT_EQ(ref_tile(express.path[express.head_idx].ref), express_tile);
                WB_EXPECT_EQ(express.head_off, express_off);
            }
        }
        w.events.clear();
    }
    WB_EXPECT(arrivals[0] >= 7);
    WB_EXPECT(arrivals[1] >= 6); // the goods train follows it round
    for (int k = 0; k < lap_count; ++k) WB_EXPECT(laps[k] > 30 * 120 && laps[k] < 30 * 180); // two to three minutes a lap
    WB_EXPECT(top > 11000 && top < 21000); // 40 to 75 km/h: the curves, not the engine, set the pace
}

WB_TEST(hollowbrook_golden_replay) {
    // The map and the content together: fifteen minutes of Hollowbrook must always
    // give the same hashes. Re-bless when the map or the content is changed on purpose.
    std::string text;
    std::string map_text;
    if (!read_file(wbt::data_path("golden/hollowbrook.wbreplay").c_str(), text) || !read_file(wbt::content_path("maps/hollowbrook.wbmap").c_str(), map_text)) {
        wbt::report_failure(__FILE__, __LINE__, "cannot read the Hollowbrook replay or map");
        return;
    }
    Replay rp;
    std::string err;
    WB_EXPECT(replay_parse(text, rp, &err));
    World w;
    const bool ran = replay_run(rp, wbt::game_content(), map_text, w, &err);
    if (!ran) std::printf("  %s\n  (after a deliberate change to the map or the content: docs/core/testing.md, \"Blessing\")\n", err.c_str());
    WB_EXPECT(ran);
}

// ---- Writing and blessing the golden replay ------------------------------------

namespace wbt {

namespace {
std::string golden_path() { return data_path("golden/loop.wbreplay"); }
} // namespace

bool write_golden_replay() {
    // A scripted game that touches most of the simulation: two trains sharing a
    // line, a speed limit, terraforming, building and removing track under way,
    // objects, water, a bridge, the calendar.
    Replay rp;
    rp.width = 48;
    rp.height = 48;
    rp.base_level = 4;
    rp.seed = 19050512;
    World w;
    w.log = &rp.commands;
    make_loop_world(w, test_content(), rp.seed);
    const auto run_to = [&](u32 tick) {
        while (w.tick < tick) w.step();
        rp.checks.push_back({w.tick, w.hash()});
    };
    run_to(900);
    const u32 goods = add_goods_train(w);
    WB_MUST(w, cmd::line_set_speed(w.trains.get(goods)->line, 6000));
    run_to(3000);
    for (int i = 0; i < 9; ++i) WB_MUST(w, cmd::terraform(22, 20, 1));
    for (int i = 0; i < 3; ++i) WB_MUST(w, cmd::terraform(40, 6, -1));
    WB_MUST(w, cmd::set_ground(16, 10, 24, 14, static_cast<i32>(Ground::FieldRapeseed), 0x31));
    WB_MUST(w, cmd::place_object(w.content->find_object("windmill_tower_a"), 30 * kTileMm + 4000, 20 * kTileMm + 4000, 0, 3));
    WB_MUST(w, cmd::place_object(w.content->find_object("tree_oak_a"), 233333, 99999, 1, 12));
    run_to(5000);
    // A spur off the north side of the loop, and a siding with a diamond.
    Turtle t = Turtle::at(22, 31, kEdgeE, 6);
    lay(w, t, 1);
    t.turn_left();
    lay(w, t, 3);
    t.turn_right();
    lay(w, t, 4);
    WB_MUST(w, cmd::build_track(30, 31, piece_bit(kPieceNS)));
    WB_MUST(w, cmd::set_calendar_pace(9000));
    run_to(7000);
    WB_MUST(w, cmd::remove_track(30, 31, piece_bit(kPieceNS)));
    for (i32 y = 40; y <= 44; ++y)
        for (i32 x = 4; x <= 9; ++x)
            for (int k = 0; k < 2; ++k) w.execute(cmd::terraform(x, y, -1));
    WB_MUST(w, cmd::set_water(5, 41, 7, 42, 3));
    WB_MUST(w, cmd::build_bridge(4, 42, 8, 42, 5));
    WB_MUST(w, cmd::line_set_speed(w.trains.get(goods)->line, 0));
    run_to(9500);
    WB_MUST(w, cmd::remove_train(goods));
    run_to(12000);
    w.log = nullptr;
    rp.end_tick = w.tick;
    std::string text;
    replay_write(rp, text);
    if (!write_file(golden_path().c_str(), text.data(), text.size())) {
        std::printf("cannot write %s\n", golden_path().c_str());
        return false;
    }
    std::printf("wrote %s: %zu commands, %zu checks, end hash ", golden_path().c_str(), rp.commands.size(), rp.checks.size());
    std::string hex;
    append_hex_u64(hex, rp.checks.back().hash);
    std::printf("%s\n", hex.c_str());
    return g_failures == 0;
}

bool bless_golden_replay() {
    bool all = true;
    for (int which = 0; which < 2; ++which) {
        const std::string path = which == 0 ? golden_path() : data_path("golden/hollowbrook.wbreplay");
        std::string text;
        std::string map_text;
        std::string err;
        Replay rp;
        if (!read_file(path.c_str(), text) || !replay_parse(text, rp, &err)) {
            std::printf("cannot read %s: %s\n", path.c_str(), err.c_str());
            all = false;
            continue;
        }
        if (!rp.map_file.empty() && !read_file(content_path(("maps/" + rp.map_file).c_str()).c_str(), map_text)) {
            std::printf("cannot read the map %s\n", rp.map_file.c_str());
            all = false;
            continue;
        }
        World w;
        std::vector<ReplayCheck> computed;
        if (!replay_run(rp, which == 0 ? test_content() : game_content(), map_text, w, &err, &computed)) {
            std::printf("replay failed: %s\n", err.c_str());
            all = false;
            continue;
        }
        int changed = 0;
        for (std::size_t i = 0; i < computed.size() && i < rp.checks.size(); ++i)
            if (computed[i].hash != rp.checks[i].hash) ++changed;
        rp.checks = computed;
        replay_write(rp, text);
        if (!write_file(path.c_str(), text.data(), text.size())) all = false;
        std::printf("blessed %s: %d of %zu hashes changed\n", path.c_str(), changed, computed.size());
    }
    return all;
}

} // namespace wbt

// A month in which nothing on the land changes copies no chunk of the map (docs/core/api.md 12.1):
// the simulation's monthly and per-tick reads go through a const map. (Found by the engine's probe:
// the monthly upkeep once copied all 256 chunks of the 4 km county.)
WB_TEST(a_month_without_land_changes_copies_no_chunk) {
    World w;
    if (!load_hollowbrook(w, nullptr)) return;
    w.cal.frozen = true; // the towns do not plan months while the calendar stands
    for (int i = 0; i < 3000; ++i) w.step(); // trains under way
    const Map snapshot = w.map;               // what a published snapshot holds
    const u64 copies = w.map.chunk_copies();
    const u32 land = w.land_revision;
    for (u32 i = 0; i < 6000; ++i) w.step(); // two month closings (3,000 ticks a month), trains running
    WB_EXPECT_EQ(w.land_revision, land);
    WB_EXPECT_EQ(w.map.chunk_copies(), copies);
    for (i32 cy = 0; cy < w.map.chunks_y(); ++cy)
        for (i32 cx = 0; cx < w.map.chunks_x(); ++cx) WB_EXPECT(w.map.chunk_unchanged(snapshot, cx, cy));
}
