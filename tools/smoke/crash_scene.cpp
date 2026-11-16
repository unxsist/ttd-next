// A crash scene for the engine (build-core, 2026-11-16): a 128 x 64 plain, a single unsignalled line between two
// stations with a depot at each end, one train bought at each so they run at each other, the crash rule on; saved
// about ten seconds before they meet. Prints where they meet (map metres) for the camera.
//   crash_scene <content dir> <out.wbsave>
#include <cstdio>

#include "wb/text.h"
#include "wb/tool.h"
#include "wb/world.h"

using namespace wb;

int main(int argc, char** argv) {
    if (argc < 3) return 2;
    std::string err;
    const ContentPtr content = load_content_dir(argv[1], &err);
    if (content == nullptr) {
        std::fprintf(stderr, "content: %s\n", err.c_str());
        return 1;
    }
    World w;
    w.init(content, 128, 64, 20, 7);
    w.tier = static_cast<u8>(content->find_tier("medium"));
    w.companies[0].active = true;
    w.companies[0].name = "Crash Test Railway";
    w.companies[0].money = 10000000;
    w.companies[0].unlimited = false;
    w.execute(cmd::set_rules(1, 2));
    tool::DragOptions o;
    w.execute(tool::drag_track(w.map, *content, tool::Node{2 * 10, 2 * 30 + 1}, tool::Node{2 * 110, 2 * 30 + 1}, o));
    const u32 a = w.execute(tool::platform(w.map, 12, 30, kAxisEW, 5)).id;
    const u32 b = w.execute(tool::platform(w.map, 103, 30, kAxisEW, 5)).id;
    const u32 da = w.execute(tool::depot(w.map, 9, 30, kEdgeE)).id;
    const u32 db = w.execute(tool::depot(w.map, 110, 30, kEdgeW)).id;
    const u32 line = w.execute(cmd::create_line()).id;
    w.execute(cmd::line_add_stop(line, a, 0, 0));
    w.execute(cmd::line_add_stop(line, b, 0, 0));
    w.execute(cmd::line_set_consist(line, {content->find_vehicle("loco_tank_a"), content->find_vehicle("coach_a"), content->find_vehicle("coach_a")}));
    w.execute(cmd::buy_train(line, da));
    w.execute(cmd::buy_train(line, db));
    // When do they meet? A copy runs on to the crash.
    World probe = w;
    u32 crash_tick = 0;
    double cx = 0, cy = 0;
    for (u32 k = 0; k < 30000 && crash_tick == 0; ++k) {
        probe.step();
        for (const Event& e : probe.events)
            if (e.type == EventType::TrainCrashed && crash_tick == 0) {
                crash_tick = probe.tick;
                const Train* t = probe.trains.get(e.a);
                if (t != nullptr) {
                    const u32 ti = ref_tile(t->path[t->head_idx].ref);
                    cx = probe.map.tile_x(ti) * 8.0 + 4.0;
                    cy = probe.map.tile_y(ti) * 8.0 + 4.0;
                }
            }
        probe.events.clear();
    }
    if (crash_tick == 0) {
        std::fprintf(stderr, "no crash\n");
        return 1;
    }
    const u32 save_at = crash_tick > 300 ? crash_tick - 300 : 0; // ten seconds before (30 ticks a second)
    while (w.tick < save_at) w.step();
    std::vector<u8> out;
    w.save_snapshot(out);
    if (!write_file(argv[2], out.data(), out.size())) return 1;
    std::printf("saved %s at tick %u; the crash comes at tick %u (%u ticks later) at map %.0f, %.0f m\n", argv[2], w.tick, crash_tick, crash_tick - w.tick, cx, cy);
    return 0;
}
