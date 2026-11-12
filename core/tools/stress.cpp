// wb_stress: a large generated map with many loops and many trains, to measure
// the cost of a tick. For the performance spike (the plan, M0 spike 3).
//
//   wb_stress [--content dir] [--trains 3000] [--ticks 3000] [--per-loop 3]
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "wb/api.h"
#include "wb/text.h"
#include "wb/turtle.h"
#include "wb/world.h"

using namespace wb;

namespace {

double seconds_since(std::chrono::steady_clock::time_point t0) { return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); }

bool lay(World& w, Turtle& t, int n) {
    for (int i = 0; i < n; ++i) {
        TurtleStep s;
        if (!t.advance(s)) return false;
        const CmdResult r = w.execute(cmd::build_track(s.x, s.y, piece_bit(s.piece)));
        if (!r.ok() && r.err != Err::AlreadyBuilt) return false;
    }
    return true;
}

} // namespace

int main(int argc, char** argv) {
    std::string content_dir = "content";
    int want_trains = 3000;
    int ticks = 3000;
    int per_loop = 3;
    for (int i = 1; i + 1 < argc; ++i) {
        if (std::strcmp(argv[i], "--content") == 0) content_dir = argv[i + 1];
        if (std::strcmp(argv[i], "--trains") == 0) want_trains = std::atoi(argv[i + 1]);
        if (std::strcmp(argv[i], "--ticks") == 0) ticks = std::atoi(argv[i + 1]);
        if (std::strcmp(argv[i], "--per-loop") == 0) per_loop = std::clamp(std::atoi(argv[i + 1]), 1, 3);
    }
    std::string err;
    const ContentPtr content = load_content_dir(content_dir.c_str(), &err);
    if (content == nullptr) {
        std::fprintf(stderr, "%s\n", err.c_str());
        return 1;
    }
    // Each loop: 30 tiles east, corners of 5 diagonals, 14 tiles north; 817 m round.
    const int n1 = 30;
    const int n2 = 14;
    const int cell_w = n1 + 8;
    const int cell_h = n2 + 8;
    const int loops = (want_trains + per_loop - 1) / per_loop;
    int cols = 1;
    while (cols * cols * cell_w < loops * cell_h) ++cols; // roughly square in metres
    const int rows = (loops + cols - 1) / cols;
    const int map_w = cols * cell_w + 2;
    const int map_h = rows * cell_h + 2;
    if (map_w > kMaxMapSize || map_h > kMaxMapSize) {
        std::fprintf(stderr, "too many trains for one map\n");
        return 1;
    }
    Sim sim(content);
    sim.new_world(map_w, map_h, 4, 2026);
    World& w = sim.world();
    const int loco = content->find_vehicle("loco_tank_a");
    const int wagon = content->find_vehicle("wagon_coal_a");
    const int van = content->find_vehicle("wagon_brake_a");
    const auto t_build = std::chrono::steady_clock::now();
    int trains = 0;
    int wagons = 0;
    for (int k = 0; k < loops && trains < want_trains; ++k) {
        const int ox = 1 + (k % cols) * cell_w;
        const int oy = 1 + (k / cols) * cell_h;
        Turtle t = Turtle::at(ox + 3, oy + 1, kEdgeW, 2);
        bool ok = true;
        const int sides[4] = {n1, n2, n1, n2};
        for (int s = 0; s < 4 && ok; ++s) {
            ok = lay(w, t, sides[s]);
            t.turn_left();
            ok = ok && lay(w, t, 5);
            t.turn_left();
        }
        const CmdResult st = w.execute(cmd::build_station(ox + 12, oy + 1, kAxisEW, 12, kTilePlatformA));
        const u32 line = w.execute(cmd::create_line()).id;
        ok = ok && st.ok() && w.execute(cmd::line_add_stop(line, st.id, 0, 10 * kTicksPerSecond)).ok();
        // One train at the platform, one on the north side, one on the east side.
        const int px[3] = {ox + 22, ox + 10, ox + 3 + n1 + 2};
        const int py[3] = {oy + 1, oy + 1 + n2 + 5, oy + 10};
        const int piece[3] = {kPieceEW, kPieceEW, kPieceNS};
        const int dir[3] = {0, 1, 0};
        for (int j = 0; j < per_loop && trains < want_trains && ok; ++j) {
            const u32 id = w.execute(cmd::create_train(line)).id;
            w.execute(cmd::train_add_vehicle(id, loco));
            for (int v = 0; v < 9; ++v) w.execute(cmd::train_add_vehicle(id, wagon));
            w.execute(cmd::train_add_vehicle(id, van));
            const CmdResult placed = w.execute(cmd::place_train(id, px[j], py[j], kLayerSurface, piece[j], dir[j], 4000));
            if (!placed.ok()) {
                std::fprintf(stderr, "loop %d train %d: %s\n", k, j, err_text(placed.err));
                return 1;
            }
            ++trains;
            wagons += 10;
        }
        if (!ok) {
            std::fprintf(stderr, "could not build loop %d\n", k);
            return 1;
        }
    }
    w.events.clear();
    std::printf("map %d x %d tiles, %d loops, %d trains, %d wagons, %u track pieces; built in %.2f s\n", map_w, map_h, loops, trains, wagons,
                w.track_graph().piece_count(), seconds_since(t_build));

    // The first ticks plan every train's route; time them apart.
    auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < 60; ++i) w.step();
    std::printf("first 60 ticks (routes are planned here): %.3f ms per tick\n", seconds_since(t0) * 1000.0 / 60);
    w.events.clear();

    t0 = std::chrono::steady_clock::now();
    double worst = 0;
    for (int i = 0; i < ticks; ++i) {
        const auto t1 = std::chrono::steady_clock::now();
        w.step();
        worst = std::max(worst, seconds_since(t1));
        if (w.events.size() > 50000) w.events.clear();
    }
    const double sim_s = seconds_since(t0);
    int moving = 0;
    int blocked = 0;
    i64 distance = 0;
    for (u32 i = 0; i < w.trains.slot_count(); ++i) {
        const Train& t = w.trains.at(i);
        if (t.speed_q > 0) ++moving;
        if (t.state == TrainState::Blocked) ++blocked;
        distance += t.odometer_mm;
    }
    std::printf("%d ticks: %.3f ms per tick on average, %.3f ms worst (a 30 Hz tick has 33.3 ms)\n", ticks, sim_s * 1000.0 / ticks, worst * 1000.0);
    std::printf("  that is %.2f microseconds per train per tick; %d trains moving, %d blocked, %.0f km run in total\n", sim_s * 1e6 / ticks / trains, moving,
                blocked, static_cast<double>(distance) / 1e6);

    t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < 20; ++i) sim.publish();
    std::printf("publishing a snapshot for the renderer: %.3f ms\n", seconds_since(t0) * 1000.0 / 20);
    t0 = std::chrono::steady_clock::now();
    const u64 h = w.hash();
    const double hash_ms = seconds_since(t0) * 1000.0;
    std::string hex;
    append_hex_u64(hex, h);
    std::printf("state hash %s (computed in %.1f ms)\n", hex.c_str(), hash_ms);
    return 0;
}
