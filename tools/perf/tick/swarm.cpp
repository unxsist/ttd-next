// A busy region for measuring the simulation (build-core, quality pass): a save of perf-cpu's busy
// company, then many more lines built the way the autopilot builds them (the player's own commands):
// passenger railway lines between neighbouring towns with several trains each (passing loops), and bus
// lines in the towns with many buses each. Run on the build PC (tools/perf/tick/swarm.sh): never on the small machine.
//
//   swarm <in.wbsave> <out.wbsave> <out.json> [rail lines 80] [trains a line 4] [bus towns 150] [buses a line 10]
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "wb/mapfile.h"
#include "wb/text.h"
#include "wb/world.h"

#define main autopilot_main
#include "../../../core/tools/autopilot.cpp"
#undef main

int main(int argc, char** argv) {
    using namespace wb;
    if (argc < 4) {
        std::fprintf(stderr, "usage: swarm <in.wbsave> <out.wbsave> <out.json> [rail lines] [trains a line] [bus towns] [buses a line]\n");
        return 2;
    }
    const int rail_lines = argc > 4 ? std::atoi(argv[4]) : 80;
    const int trains_a_line = argc > 5 ? std::atoi(argv[5]) : 4;
    const int bus_towns = argc > 6 ? std::atoi(argv[6]) : 150;
    const int buses_a_line = argc > 7 ? std::atoi(argv[7]) : 10;
    std::string err, bytes;
    Pilot p;
    p.content = load_content_dir("content", &err);
    if (p.content == nullptr || !read_file(argv[1], bytes) || !p.w.load_snapshot(reinterpret_cast<const u8*>(bytes.data()), bytes.size(), p.content, &err)) {
        std::fprintf(stderr, "cannot load: %s\n", err.c_str());
        return 1;
    }
    bytes.clear();
    bytes.shrink_to_fit();
    World& w = p.w;
    w.companies[0].unlimited = true; // the swarm is a measure, not a business
    p.max_trains = static_cast<u32>(trains_a_line);
    g_quiet = true;
    g_print = false;
    g_until = w.cal.year + 1; // the decades' rules: the era's engines and coaches (the default consist is 1905's)
    const auto t0 = std::chrono::steady_clock::now();

    // Railway lines: neighbouring towns 40 to 220 tiles apart, each town in at most two lines.
    std::vector<u32> towns;
    for (u32 i = 0; i < w.towns.slot_count(); ++i)
        if (w.towns.alive_at(i)) towns.push_back(i);
    struct Pair {
        i32 d;
        u32 a, b;
    };
    std::vector<Pair> pairs;
    for (std::size_t i = 0; i < towns.size(); ++i)
        for (std::size_t j = i + 1; j < towns.size(); ++j) {
            const Town& a = w.towns.at(towns[i]);
            const Town& b = w.towns.at(towns[j]);
            const i32 d = max_of(abs_of(a.cx - b.cx), abs_of(a.cy - b.cy));
            if (d >= 40 && d <= 220) pairs.push_back(Pair{d, towns[i], towns[j]});
        }
    std::sort(pairs.begin(), pairs.end(), [](const Pair& x, const Pair& y) { return x.d != y.d ? x.d < y.d : (x.a != y.a ? x.a < y.a : x.b < y.b); });
    std::vector<u8> used(w.towns.slot_count(), 0);
    int built = 0, tried = 0, trains = 0;
    for (const Pair& pr : pairs) {
        if (built >= rail_lines) break;
        if (used[pr.a] >= 2 || used[pr.b] >= 2) continue;
        ++tried;
        const bool swap = w.towns.at(pr.b).population > w.towns.at(pr.a).population;
        const Project project{Kind::Passengers, town_place(w, swap ? pr.b : pr.a), town_place(w, swap ? pr.a : pr.b), {}};
        if (!p.build_line(project)) continue;
        ++used[pr.a];
        ++used[pr.b];
        ++built;
        LineRec& l = p.lines.back();
        ++trains; // build_line buys the first
        for (int k = 1; k < trains_a_line; ++k) {
            if (!l.loop && !p.build_loop(l)) break;
            if (!p.buy_train(l)) break;
            ++trains;
        }
        if (built % 10 == 0)
            std::printf("  %d rail lines (%d tried), %d trains, %.0f s\n", built, tried, trains, std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
    }
    // Buses: lines across the towns, the biggest first, each with many buses.
    road_pilot::RoadPilot rp;
    int bus_lines = 0, buses = 0;
    // As the road pilot's town buses, two stops across the town, looked for further out and both ways.
    const auto town_line = [&](u32 slot) {
        const Town& t = w.towns.at(slot);
        road_pilot::RLine l;
        l.name = t.name + " buses";
        for (const int axis : {0, 1})
            for (const i32 half : {15, 12, 18, 10}) {
                std::vector<u32> taken;
                i32 ax = 0, ay = 0, bx = 0, by = 0;
                const i32 dx = axis == 0 ? half : 0, dy = axis == 0 ? 0 : half;
                if (!road_pilot::RoadPilot::stop_tile(w, t.cx - dx, t.cy - dy, 8, ax, ay, taken)) continue;
                taken.push_back(w.map.tile_index(ax, ay));
                if (!road_pilot::RoadPilot::stop_tile(w, t.cx + dx, t.cy + dy, 8, bx, by, taken)) continue;
                if (!road_pilot::RoadPilot::joined(w, w.map.tile_index(ax, ay), w.map.tile_index(bx, by))) continue;
                i32 ddx = 0, ddy = 0;
                int rot = 0;
                if (!road_pilot::RoadPilot::off_road(w, t.cx, t.cy, 16, 0, ddx, ddy, rot)) continue;
                const CmdResult a = w.execute(cmd::build_road_stop(ax, ay, kPartBusStop, 0, -2));
                if (!a.ok()) continue;
                const CmdResult b = w.execute(cmd::build_road_stop(bx, by, kPartBusStop, 0, -2));
                const CmdResult d = b.ok() ? w.execute(cmd::build_road_depot(ddx, ddy, rot)) : CmdResult{};
                if (!b.ok() || !d.ok()) continue;
                l.st_a = a.id;
                l.st_b = b.id;
                l.depot = d.id;
                return rp.open_line(w, l, w.content->passengers, 2);
            }
        return false;
    };
    for (const u32 slot : rp.towns_by_size(w)) {
        if (bus_lines >= bus_towns) break;
        const std::size_t before = rp.lines.size();
        if (!town_line(slot) || rp.lines.size() == before) continue;
        ++bus_lines;
        road_pilot::RLine& l = rp.lines.back();
        buses += 2;
        for (int k = 2; k < buses_a_line; ++k) {
            if (!w.execute(cmd::buy_road_vehicle(l.line, l.depot)).ok()) break;
            ++buses;
        }
    }
    std::printf("swarm: %d rail lines (%d tried), %d trains bought; %d bus lines, %d buses; %.0f s\n", built, tried, trains, bus_lines, buses,
                std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
    // Let them all get going: a month of game time.
    for (int k = 0; k < 3000; ++k) w.step();
    std::vector<u8> out;
    w.save_snapshot(out);
    if (!write_file(argv[2], out.data(), out.size())) {
        std::fprintf(stderr, "cannot write %s\n", argv[2]);
        return 1;
    }
    // The summary perf-cpu's and perf-gpu's scripts read.
    u32 big = kNoId, pop = 0;
    for (u32 i = 0; i < w.towns.slot_count(); ++i)
        if (w.towns.alive_at(i) && w.towns.at(i).population > pop) {
            pop = w.towns.at(i).population;
            big = i;
        }
    const auto first_id = [](const auto& pool) {
        for (u32 i = 0; i < pool.slot_count(); ++i)
            if (pool.alive_at(i)) return pool.id_at(i);
        return 0u;
    };
    std::FILE* f = std::fopen(argv[3], "w");
    if (f == nullptr) return 1;
    const Town& t = w.towns.at(big);
    std::fprintf(f, "{\n  \"map_m\": %d, \"city\": [%d, %d], \"train\": %u, \"plane\": %u,\n", w.map.width() * 8, t.cx * 8 + 4, t.cy * 8 + 4, w.trains.live_count() > 0 ? 1u : 0u,
                 w.aircraft.live_count() > 0 ? 1u : 0u);
    std::fprintf(f, "  \"year\": %d,\n  \"map_tiles\": %d,\n  \"biggest_town\": {\"name\": \"%s\", \"tile\": [%d, %d], \"people\": %u},\n", w.cal.year, w.map.width(),
                 t.name.c_str(), t.cx, t.cy, t.population);
    std::fprintf(f, "  \"trains\": %u, \"road_vehicles\": %u, \"ships\": %u, \"aircraft\": %u, \"lines\": %u, \"stations\": %u,\n", w.trains.live_count(),
                 w.road_vehicles.live_count(), w.ships.live_count(), w.aircraft.live_count(), w.lines.live_count(), w.stations.live_count());
    std::fprintf(f, "  \"train_id\": %u, \"plane_id\": %u, \"road_vehicle_id\": %u, \"ship_id\": %u,\n", first_id(w.trains), first_id(w.aircraft), first_id(w.road_vehicles),
                 first_id(w.ships));
    std::fprintf(f, "  \"towns\": %u, \"objects\": %u\n}\n", w.towns.live_count(), w.map.objects.live_count());
    std::fclose(f);
    std::printf("saved %s: %u trains, %u road vehicles, %u ships, %u aircraft, %u lines\n", argv[2], w.trains.live_count(), w.road_vehicles.live_count(),
                w.ships.live_count(), w.aircraft.live_count(), w.lines.live_count());
    return 0;
}
