// Turning round (docs/mechanics/03-train-movement.md, "Turning round"): at a buffer stop, at the last stop of
// a through line, once and no more when no track leads anywhere, and when the player asks (TurnTrain).
#include "test_util.h"

using namespace wb;

namespace {

constexpr i32 kRow = 10;

struct ThroughLine {
    u32 a = kNoId; // station A, tiles 10..17
    u32 b = kNoId; // station B, tiles 40..47
    u32 line = kNoId;
    u32 train = kNoId;
};

// One straight track along row 10 from x = 4 to x = 59, a buffer stop at either end, two stations on it and a
// line A, B. The train (tank engine, two coaches: 41.8 m) is made but not placed.
ThroughLine make_through_line(World& w, int signalling) {
    ThroughLine s;
    w.init(wbt::test_content(), 64, 24, 4, 11);
    WB_MUST(w, cmd::set_rules(signalling));
    for (i32 x = 4; x <= 59; ++x) WB_MUST(w, cmd::build_track(x, kRow, piece_bit(kPieceEW)));
    s.a = WB_MUST(w, cmd::build_station(10, kRow, kAxisEW, 8, kTilePlatformA)).id;
    s.b = WB_MUST(w, cmd::build_station(40, kRow, kAxisEW, 8, kTilePlatformA)).id;
    s.line = WB_MUST(w, cmd::create_line()).id;
    WB_MUST(w, cmd::line_add_stop(s.line, s.a, 0, 10 * kTicksPerSecond));
    WB_MUST(w, cmd::line_add_stop(s.line, s.b, 0, 10 * kTicksPerSecond));
    s.train = WB_MUST(w, cmd::create_train(s.line)).id;
    for (const char* v : {"loco_tank_a", "coach_bogie_a", "coach_brake_a"}) WB_MUST(w, cmd::train_add_vehicle(s.train, w.content->find_vehicle(v)));
    return s;
}

struct Watch {
    int turned = 0;
    std::vector<u32> arrivals; // stations, in order
};

void watch(World& w, Watch& seen) {
    for (const Event& e : w.events) {
        if (e.type == EventType::TrainTurned) ++seen.turned;
        if (e.type == EventType::TrainArrived) seen.arrivals.push_back(e.b);
    }
    w.events.clear();
}

// Head position along the row, mm from x = 0 (the line runs east-west).
i64 head_x_mm(const World& w, const Train& t) {
    const PieceRef h = t.path[t.head_idx].ref;
    const i64 x0 = static_cast<i64>(w.map.tile_x(ref_tile(h))) * kTileMm;
    return ref_dir(h) == 0 ? x0 + t.head_off : x0 + kTileMm - t.head_off;
}

} // namespace

// Nose to the buffer stop at the end of the line, its next stop behind it: it changes ends there and runs back.
WB_TEST(turn_train_at_a_buffer_stop_reaches_its_stop) {
    World w;
    const ThroughLine s = make_through_line(w, 1);
    WB_MUST(w, cmd::place_train(s.train, 58, kRow, kLayerSurface, kPieceEW, 0, 6000)); // heading east, 2 m short of the end
    const Train& t = *w.trains.get(s.train);
    Watch seen;
    bool turning_seen = false;
    for (int i = 0; i < 30 * 300 && seen.arrivals.empty(); ++i) {
        w.step();
        turning_seen = turning_seen || (t.state == TrainState::Turning && t.reason == WaitReason::Turning);
        watch(w, seen);
    }
    WB_EXPECT(turning_seen);
    WB_EXPECT_EQ(seen.turned, 1);
    WB_EXPECT(!seen.arrivals.empty() && seen.arrivals[0] == s.a);
}

// The last stop of a through line (track goes on beyond it, to a buffer stop): the next stop lies back the way it
// came, so it changes ends there, both under station blocks and in the diorama's braking-distance rule.
WB_TEST(turn_train_at_the_last_stop_of_a_through_line) {
    for (const int signalling : {0, 1}) {
        World w;
        const ThroughLine s = make_through_line(w, signalling);
        WB_MUST(w, cmd::place_train(s.train, 17, kRow, kLayerSurface, kPieceEW, 0, 4000)); // at A, heading east
        Watch seen;
        u32 turned_at = kNoId;
        for (int i = 0; i < 30 * 600 && seen.arrivals.size() < 3; ++i) {
            w.step();
            for (const Event& e : w.events)
                if (e.type == EventType::TrainTurned && turned_at == kNoId) turned_at = e.b;
            watch(w, seen);
        }
        WB_EXPECT(seen.arrivals.size() >= 3);
        if (seen.arrivals.size() >= 3) {
            WB_EXPECT_EQ(seen.arrivals[0], s.b);
            WB_EXPECT_EQ(seen.arrivals[1], s.a);
            WB_EXPECT_EQ(seen.arrivals[2], s.b);
        }
        WB_EXPECT_EQ(turned_at, s.b); // its first turn is at B, where it stands
        WB_EXPECT(seen.turned >= 2);  // and at A again
    }
}

// No track leads to its stop either way (the line is cut): it turns once at the buffer stop to face the open
// line, then waits there and says why; it does not shuttle. Mended, it goes.
WB_TEST(turn_train_once_when_no_way_leads_anywhere) {
    World w;
    const ThroughLine s = make_through_line(w, 1);
    WB_MUST(w, cmd::remove_track(30, kRow, piece_bit(kPieceEW)));
    WB_MUST(w, cmd::place_train(s.train, 58, kRow, kLayerSurface, kPieceEW, 0, 6000));
    const Train& t = *w.trains.get(s.train);
    Watch seen;
    for (int i = 0; i < 30 * 300; ++i) {
        w.step();
        watch(w, seen);
    }
    WB_EXPECT_EQ(seen.turned, 1);
    WB_EXPECT(seen.arrivals.empty());
    WB_EXPECT_EQ(t.speed_q, 0);
    WB_EXPECT(t.reason == WaitReason::NoRoute);
    WB_EXPECT_EQ(ref_dir(t.path[t.head_idx].ref), 1); // facing west now, the way the line goes
    WB_MUST(w, cmd::build_track(30, kRow, piece_bit(kPieceEW)));
    for (int i = 0; i < 30 * 300 && seen.arrivals.empty(); ++i) {
        w.step();
        watch(w, seen);
    }
    WB_EXPECT_EQ(seen.turned, 1); // it set off the way it faced
    WB_EXPECT(!seen.arrivals.empty() && seen.arrivals[0] == s.a);
}

// The player turns a running train: it brakes to a stand, changes ends and runs the other way. Its stop, B, lies
// ahead and the line behind it ends at a buffer stop, so it makes for A, the stop it can reach that way.
WB_TEST(turn_train_command_reverses_a_running_train) {
    World w;
    const ThroughLine s = make_through_line(w, 1);
    WB_MUST(w, cmd::place_train(s.train, 17, kRow, kLayerSurface, kPieceEW, 0, 4000));
    const Train& t = *w.trains.get(s.train);
    WB_EXPECT(w.validate(cmd::turn_train(kNoId)).err == Err::NoSuchEntity);
    Watch seen;
    // Out of A and well under way towards B.
    for (int i = 0; i < 30 * 200 && !(t.state == TrainState::Running && head_x_mm(w, t) > 26 * kTileMm); ++i) {
        w.step();
        watch(w, seen);
    }
    WB_EXPECT(t.state == TrainState::Running);
    WB_EXPECT(t.speed_q > 0);
    const i32 v0 = t.speed_q;
    WB_MUST(w, cmd::turn_train(s.train));
    WB_EXPECT(t.turn_asked);
    WB_EXPECT(w.validate(cmd::turn_train(s.train)).err == Err::CannotTurn); // asked already
    // It brakes, never faster than before, to a stand; then changes ends.
    bool slowed = true;
    i32 last = v0;
    int ticks = 0;
    while (t.speed_q > 0 && ticks < 30 * 60) {
        w.step();
        watch(w, seen);
        slowed = slowed && t.speed_q <= last;
        last = t.speed_q;
        ++ticks;
    }
    WB_EXPECT(slowed);
    WB_EXPECT_EQ(t.speed_q, 0);
    WB_EXPECT(ticks > 1); // braking takes a while
    const i64 stood_at = head_x_mm(w, t);
    for (int i = 0; i < 5 && t.state != TrainState::Turning; ++i) w.step();
    WB_EXPECT(t.state == TrainState::Turning);
    WB_EXPECT(w.validate(cmd::turn_train(s.train)).err == Err::CannotTurn); // changing ends already
    for (int i = 0; i < 30 * 300 && seen.arrivals.empty(); ++i) {
        w.step();
        watch(w, seen);
    }
    WB_EXPECT_EQ(seen.turned, 1);
    WB_EXPECT(!seen.arrivals.empty() && seen.arrivals[0] == s.a); // (standing at A when placed was no arrival)
    WB_EXPECT(stood_at > 18 * kTileMm && stood_at < 40 * kTileMm);
}

// On a loop its stop is ahead either way: turned, it goes round the other way to the same stop.
WB_TEST(turn_train_command_on_a_loop_keeps_its_stop) {
    World w;
    const wbt::LoopScenario sc = wbt::make_loop_world(w, wbt::test_content(), 5);
    const Train& t = *w.trains.get(sc.train);
    for (int i = 0; i < 1500; ++i) w.step(); // out on the loop
    WB_EXPECT(t.state != TrainState::Dwelling && t.speed_q > 0);
    WB_MUST(w, cmd::turn_train(sc.train));
    Watch seen;
    w.events.clear();
    for (int i = 0; i < 30 * 120 && t.state != TrainState::Turning; ++i) {
        w.step();
        watch(w, seen);
    }
    WB_EXPECT(t.state == TrainState::Turning);
    const PieceRef stood_on = t.path[t.head_idx].ref;
    for (int i = 0; i < 30 * 60 && seen.turned == 0; ++i) {
        w.step();
        watch(w, seen);
    }
    WB_EXPECT_EQ(seen.turned, 1);
    WB_EXPECT_EQ(t.next_stop, 0);
    // It now runs the other way round: where its head stood, its tail end now passes the other way.
    bool other_way = false;
    for (u32 k = 0; k < t.path.size(); ++k) other_way = other_way || t.path[k].ref == ref_reverse(stood_on);
    WB_EXPECT(other_way);
    for (int i = 0; i < 30 * 300 && seen.arrivals.empty(); ++i) {
        w.step();
        watch(w, seen);
    }
    WB_EXPECT(!seen.arrivals.empty() && seen.arrivals[0] == sc.station);
}

// Refusals: not on the track yet, in a depot, or a wreck.
WB_TEST(turn_train_command_refusals) {
    World w;
    const ThroughLine s = make_through_line(w, 1);
    WB_EXPECT(w.validate(cmd::turn_train(s.train)).err == Err::CannotTurn); // not placed (Limbo)
    WB_MUST(w, cmd::place_train(s.train, 17, kRow, kLayerSurface, kPieceEW, 0, 4000));
    WB_EXPECT(w.validate(cmd::turn_train(s.train)).ok());
    w.trains.get(s.train)->state = TrainState::Crashed;
    WB_EXPECT(w.validate(cmd::turn_train(s.train)).err == Err::CannotTurn);
    Command other = cmd::turn_train(s.train);
    other.company = 1;
    w.trains.get(s.train)->state = TrainState::Dwelling;
    WB_EXPECT(!w.validate(other).ok()); // another company's train
    // Standing at A it changes ends at once, and the passengers keep boarding.
    WB_MUST(w, cmd::turn_train(s.train));
    WB_EXPECT(w.trains.get(s.train)->state == TrainState::Turning);
    WB_EXPECT(w.trains.get(s.train)->at_stop);
}

// Asked to turn while running, saved before it has stopped: the loaded game does exactly what the first does.
WB_TEST(turn_train_survives_save_and_load) {
    World w;
    const ThroughLine s = make_through_line(w, 1);
    WB_MUST(w, cmd::place_train(s.train, 17, kRow, kLayerSurface, kPieceEW, 0, 4000));
    const Train& t = *w.trains.get(s.train);
    for (int i = 0; i < 30 * 200 && !(t.state == TrainState::Running && head_x_mm(w, t) > 26 * kTileMm); ++i) w.step();
    WB_MUST(w, cmd::turn_train(s.train));
    w.step();
    WB_EXPECT(t.turn_asked && t.speed_q > 0);
    std::vector<u8> bytes;
    w.save_snapshot(bytes);
    World loaded;
    std::string err;
    WB_EXPECT(loaded.load_snapshot(bytes.data(), bytes.size(), wbt::test_content(), &err));
    WB_EXPECT(loaded.hash() == w.hash());
    WB_EXPECT(loaded.trains.get(s.train)->turn_asked);
    std::vector<u8> again;
    loaded.save_snapshot(again);
    WB_EXPECT(again == bytes);
    for (int i = 0; i < 30 * 60 && t.state != TrainState::Turning; ++i) {
        w.step();
        loaded.step();
    }
    WB_EXPECT(t.state == TrainState::Turning);
    WB_EXPECT(loaded.trains.get(s.train)->state == TrainState::Turning);
    for (int i = 0; i < 30 * 30; ++i) {
        w.step();
        loaded.step();
    }
    WB_EXPECT(loaded.hash() == w.hash());
    WB_EXPECT(!t.turn_asked);
    WB_EXPECT(ref_dir(t.path[t.head_idx].ref) == 1); // heading west, back towards A
    WB_EXPECT(t.speed_q > 0);
}
