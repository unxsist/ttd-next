// Passing loops that trains can use (docs/core/api.md 25.11): a loop whose points met the line just where it bends
// joined it at 90 degrees; the line's own track between the points being one-way the other way, trains had no route
// at all (the showcase trunk, 2026-11-16). Short: one loop between two stations; long: loops all along a bent line.
#include "test_util.h"
#include "wb/tool.h"
using namespace wb;
namespace {
tool::Node wn(i32 x, i32 y) { return tool::Node{2 * x, 2 * y + 1}; }
}
WB_TEST(relief_passing_loops_leave_trains_a_way_both_ways) {
    const ContentPtr content = wbt::game_content();
    for (const int variant : {0, 1}) { // 0: one loop between two stations; 1: loops all along a bent line // 0: one loop, straight line; 1: loops on a bent route; 2: bent route, no loops
        World w;
        w.init(content, 256, 128, 20, 7);
        w.tier = static_cast<u8>(content->find_tier("medium"));
        w.companies[0].active = true;
        w.companies[0].money = 100000000;
        w.execute(cmd::set_rules(1, 2));
        tool::DragOptions o;
        const u32 a = w.execute(tool::platform(w.map, 12, 20, kAxisEW, 6)).id;
        const u32 depot = w.execute(tool::depot(w.map, 11, 20, kEdgeE)).id;
        u32 b = kNoId;
        PieceRef ra = make_ref(w.map.tile_index(17, 20), kLayerSurface, kPieceEW, 0), rb = 0;
        if (variant == 0) {
            b = w.execute(tool::platform(w.map, 90, 20, kAxisEW, 6)).id;
            w.execute(tool::drag_track(w.map, *content, wn(18, 20), wn(90, 20), o));
            rb = make_ref(w.map.tile_index(90, 20), kLayerSurface, kPieceEW, 0);
        } else {
            b = w.execute(tool::platform(w.map, 200, 100, kAxisEW, 6)).id;
            // In legs, as the showcase did: east, then north-east, then east.
            w.execute(tool::drag_join(w.map, *content, wn(18, 20), wn(80, 20), o));
            w.execute(tool::drag_join(w.map, *content, wn(80, 20), tool::Node{2 * 140 + 1, 2 * 80}, o));
            w.execute(tool::drag_join(w.map, *content, tool::Node{2 * 140 + 1, 2 * 80}, wn(200, 100), o));
            rb = make_ref(w.map.tile_index(200, 100), kLayerSurface, kPieceEW, 0);
        }
        const std::vector<PieceRef> r = tool::track_path(w.map, ra, rb, 40000);
        std::printf("  variant %d: route %zu pieces\n", variant, r.size());
        WB_EXPECT(!r.empty());
        int loops = 0;
        if (variant != 2) {
            std::size_t s = 3;
            while (s + 18 < r.size()) {
                std::size_t e = s;
                while (e + 4 < r.size() && ref_layer(r[e]) == kLayerSurface && w.map.tile_at(ref_tile(r[e])).station == 0 && ref_heading(r[e]) == ref_heading(r[s]) && e - s < 120) ++e;
                if (e - s >= 16) {
                    std::string why;
                    const Command loop = tool::passing_loop(w.map, *content, r[s], r[e - 1], true, tool::DragOptions{}, &why);
                    const bool want = true;
                    if (want && !loop.ext.empty() && w.plan(loop).ok() && w.execute(loop).ok()) {
                        ++loops;
                        std::printf("    loop %zu..%zu heading %u\n", s, e - 1, ref_heading(r[s]));
                    } else std::printf("    no loop %zu..%zu: %s\n", s, e - 1, why.c_str());
                    if (variant == 0) break;
                }
                s = e > s ? e + (e - s >= 16 ? 5 : 0) : s + 1;
            }
        }
        const u32 line = w.execute(cmd::create_line()).id;
        w.execute(cmd::line_add_stop(line, a, 0, 0));
        w.execute(cmd::line_add_stop(line, b, 0, 0));
        w.execute(cmd::line_set_consist(line, {content->find_vehicle("loco_tank_a"), content->find_vehicle("coach_a")}));
        const int n = 2;
        for (int k = 0; k < n; ++k) WB_EXPECT(w.execute(cmd::buy_train(line, depot)).ok());
        int at_a = 0, at_b = 0, crashes = 0;
        for (u32 t = 0; t < 40000; ++t) w.step();
        for (const Event& e : w.events) {
            if (e.type == EventType::TrainArrived) (e.b == a ? at_a : at_b)++;
            crashes += e.type == EventType::TrainCrashed;
        }
        std::printf("  variant %d: %d loops, arrivals A %d, B %d, crashes %d\n", variant, loops, at_a, at_b, crashes);
        for (u32 i = 0; i < w.trains.slot_count(); ++i)
            if (w.trains.alive_at(i)) std::printf("    train %u: state %d reason %d, %lld m\n", w.trains.id_at(i), static_cast<int>(w.trains.at(i).state), static_cast<int>(w.trains.at(i).reason), static_cast<long long>(w.trains.at(i).odometer_mm / 1000));
        WB_EXPECT(at_b >= 2 && at_a >= 2 && crashes == 0);
    }
}
