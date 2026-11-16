// Train crashes (docs/mechanics/20-train-crashes.md): trains meet where no signal protects them.
#include "test_util.h"
#include "wb/balance.h"
#include "wb/tool.h"

using namespace wb;

namespace {

tool::Node west_node(i32 x, i32 y) { return tool::Node{2 * x, 2 * y + 1}; }

// A single line between two stations, a depot at each end, one train bought at each: they run towards each
// other on the same track. `loop`: a passing loop in the middle, signalled.
struct Line2 {
    World w;
    u32 trains[2] = {kNoId, kNoId};
};

void make(Line2& g, const ContentPtr& content, bool crashes, bool loop) {
    World& w = g.w;
    w.init(content, 128, 64, 20, 7);
    w.tier = static_cast<u8>(content->find_tier("medium"));
    w.companies[0].active = true;
    w.companies[0].money = 100000000;
    w.companies[0].unlimited = false;
    WB_EXPECT(w.execute(cmd::set_rules(1, crashes ? 2 : 1)).ok());
    WB_EXPECT_EQ(w.crashes, crashes ? 1 : 0);
    tool::DragOptions o;
    WB_EXPECT(w.execute(tool::drag_track(w.map, *content, west_node(10, 30), west_node(110, 30), o)).ok());
    const u32 a = w.execute(tool::platform(w.map, 12, 30, kAxisEW, 5)).id;
    const u32 b = w.execute(tool::platform(w.map, 103, 30, kAxisEW, 5)).id;
    const u32 da = w.execute(tool::depot(w.map, 9, 30, kEdgeE)).id;
    const u32 db = w.execute(tool::depot(w.map, 110, 30, kEdgeW)).id;
    if (loop) {
        std::string why;
        const Command c = tool::passing_loop(w.map, *content, make_ref(w.map.tile_index(40, 30), kLayerSurface, kPieceEW, 0),
                                             make_ref(w.map.tile_index(75, 30), kLayerSurface, kPieceEW, 0), true, o, &why);
        WB_EXPECT(w.execute(c).ok());
    }
    const u32 line = w.execute(cmd::create_line()).id;
    w.execute(cmd::line_add_stop(line, a, 0, 0));
    w.execute(cmd::line_add_stop(line, b, 0, 0));
    w.execute(cmd::line_set_consist(line, {content->find_vehicle("loco_tank_a"), content->find_vehicle("coach_a")}));
    const CmdResult t0 = w.execute(cmd::buy_train(line, da));
    const CmdResult t1 = w.execute(cmd::buy_train(line, db));
    WB_EXPECT(t0.ok() && t1.ok());
    g.trains[0] = t0.id;
    g.trains[1] = t1.id;
}

int crashes_in(const World& w) {
    int n = 0;
    for (const Event& e : w.events) n += e.type == EventType::TrainCrashed;
    return n;
}

} // namespace

WB_TEST(crash_two_trains_on_one_unsignalled_line_meet) {
    const ContentPtr content = wbt::game_content();
    Line2 g;
    make(g, content, true, false);
    i64 before = g.w.companies[0].money, paid = 0;
    int crashed = 0;
    u32 at = 0;
    for (u32 k = 0; k < 20000 && crashed == 0; ++k) {
        before = g.w.companies[0].money;
        g.w.step();
        for (const Event& e : g.w.events)
            if (e.type == EventType::TrainCrashed && e.tick == g.w.tick - 1) {
                ++crashed;
                at = e.tick;
                WB_EXPECT((e.a == g.trains[0] && e.b == g.trains[1]) || (e.a == g.trains[1] && e.b == g.trains[0]));
                WB_EXPECT(e.value > 0);
                paid = e.value;
            }
    }
    std::printf("  crashed at tick %u\n", at);
    WB_EXPECT_EQ(crashed, 1);
    const Train* a = g.w.trains.get(g.trains[0]);
    const Train* b = g.w.trains.get(g.trains[1]);
    WB_EXPECT(a != nullptr && b != nullptr && a->state == TrainState::Crashed && b->state == TrainState::Crashed);
    WB_EXPECT(a != nullptr && a->reason == WaitReason::Crashed);
    WB_EXPECT(before - g.w.companies[0].money >= paid); // clearing the line is paid for that tick
    // Save and load with the wrecks: the same afterwards.
    std::vector<u8> bytes;
    g.w.save_snapshot(bytes);
    World again;
    std::string err;
    WB_EXPECT(again.load_snapshot(bytes.data(), bytes.size(), content, &err));
    WB_EXPECT(again.hash() == g.w.hash());
    WB_EXPECT_EQ(again.crashes, 1);
    // The wrecks are cleared after a while, and the line opens again.
    int cleared = 0;
    for (u32 k = 0; k < balance::kWreckTicks + 10; ++k) {
        g.w.step();
        again.step();
    }
    for (const Event& e : g.w.events) cleared += e.type == EventType::WreckCleared;
    WB_EXPECT_EQ(cleared, 2);
    WB_EXPECT(g.w.trains.get(g.trains[0]) == nullptr && g.w.trains.get(g.trains[1]) == nullptr);
    WB_EXPECT(again.hash() == g.w.hash());
}

WB_TEST(crash_none_with_the_rule_off_or_a_signalled_loop) {
    const ContentPtr content = wbt::game_content();
    for (const int variant : {0, 1}) {
        Line2 g;
        make(g, content, variant == 1, variant == 1);
        for (u32 k = 0; k < 20000; ++k) g.w.step();
        std::printf("  variant %d: %d crashes\n", variant, crashes_in(g.w));
        WB_EXPECT_EQ(crashes_in(g.w), 0);
        // And the trains get somewhere: both have arrived at a station at least once.
        int arrived = 0;
        for (const Event& e : g.w.events) arrived += e.type == EventType::TrainArrived;
        WB_EXPECT(arrived >= 2);
    }
}

WB_TEST(crash_mid_run_save_load_continues_identically) {
    const ContentPtr content = wbt::game_content();
    Line2 g;
    make(g, content, true, false);
    // Step until a train runs on sight, then save there.
    bool sight = false;
    for (u32 k = 0; k < 20000 && !sight; ++k) {
        g.w.step();
        for (u32 i = 0; i < g.w.trains.slot_count(); ++i) sight = sight || (g.w.trains.alive_at(i) && g.w.trains.at(i).on_sight);
    }
    WB_EXPECT(sight);
    std::vector<u8> bytes;
    g.w.save_snapshot(bytes);
    World again;
    std::string err;
    WB_EXPECT(again.load_snapshot(bytes.data(), bytes.size(), content, &err));
    for (u32 k = 0; k < 6000; ++k) {
        g.w.step();
        again.step();
    }
    WB_EXPECT(again.hash() == g.w.hash());
    WB_EXPECT_EQ(crashes_in(again), crashes_in(g.w) > 0 ? crashes_in(again) : 0);
}
