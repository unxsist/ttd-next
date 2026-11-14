// A scene: a saved game changed with the player's own commands, for a recording that can be made again.
//   build/core/... : g++ -std=c++20 -O2 -Icore/include tools/rail/scene.cpp build/core/libwb_core.a -o scene -lpthread
//   scene <scene file>          (run from the repository: it reads content/)
// The scene file, one command a line (# comments):
//   load <file.wbsave>                    the game to start from (or: map <file.wbmap>)
//   drag guide|track <x0> <y0> <x1> <y1>  a drag of the track tool between two points (map metres), as a player drags it;
//        [late] [radius <m>]              guide: the elevated guideway (DragOptions::elevated, maglev, big curves)
//   remove guide|track <x0> <y0> <x1> <y1>  the remove tool dragged between two points
//   (drag maglev ...: a guideway on the ground, as under a maglev depot)
//   depot maglev|track <tx> <ty> <s|e|n|w> [level]   a depot, its entry on that edge
//   line <station> / <station> ...        a new line calling at these stations (the stations' names, " / " between)
//   consist <vehicle id> ...              the new line's train
//   buy <depot tx> <depot ty>             a train for the new line from the depot on that tile
//   platform guide|surface <tx> <ty> <ew|ns> <tiles> [level]
//                                         a platform road; on the guideway at its level (default: the guideway's there)
//   stops <line name> <station name>...   the line's stops, in order (line_clear_stops, line_add_stop)
//   run <seconds>                         the game runs on (30 ticks a second)
//   where <line name>                     where that line's trains are
//   save <file.wbsave>
// Every command goes through Sim::plan first, as the build tools do: a refusal prints the plan's problems in the
// core's own words (err_text) and stops the scene. What the core refuses where a player would expect to build is a
// finding to report, not something to work round.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "wb/api.h"
#include "wb/command.h"
#include "wb/plan.h"
#include "wb/tool.h"
#include "wb/track.h"
#include "wb/present/pose.h"

using namespace wb;

namespace {

bool read_file(const std::string& path, std::string& out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    std::stringstream s;
    s << f.rdbuf();
    out = s.str();
    return true;
}

void print_plan(const Plan& p) {
    std::printf("    plan: %zu items, %zu curves, cost %lld, %s\n", p.items.size(), p.curves.size(), static_cast<long long>(p.cost), p.ok() ? "ok" : "REFUSED");
    for (const PlanProblem& pr : p.problems) std::printf("    problem at tile (%d, %d): %s (n1 %d, n2 %d)\n", pr.x, pr.y, err_text(pr.code), pr.n1, pr.n2);
}

bool submit(Sim& sim, const Command& c, const char* what) {
    const Plan p = sim.plan(c);
    std::printf("  %s\n", what);
    print_plan(p);
    if (!p.ok()) return false;
    sim.submit(c);
    sim.step(2);
    return true;
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 2) { std::fprintf(stderr, "usage: scene <scene file>\n"); return 2; }
    std::string err, text;
    ContentPtr content = load_content_dir("content", &err);
    if (!content) { std::fprintf(stderr, "content: %s\n", err.c_str()); return 2; }
    if (!read_file(argv[1], text)) { std::fprintf(stderr, "no scene %s\n", argv[1]); return 2; }
    Sim sim(content);
    std::istringstream lines(text);
    std::string line;
    int n = 0;
    u32 new_line = kNoId;
    while (std::getline(lines, line)) {
        ++n;
        const std::size_t hash = line.find('#');
        if (hash != std::string::npos) line.resize(hash);
        std::istringstream in(line);
        std::string cmd;
        if (!(in >> cmd)) continue;
        std::printf("%d: %s\n", n, line.c_str());
        if (cmd == "load") {
            std::string path, bytes;
            in >> path;
            if (!read_file(path, bytes) || !sim.load_state(reinterpret_cast<const u8*>(bytes.data()), bytes.size(), &err)) { std::printf("  cannot load %s: %s\n", path.c_str(), err.c_str()); return 1; }
            sim.step(1);
            std::printf("  loaded: year %d\n", sim.snapshot()->year);
        } else if (cmd == "map") {
            std::string path, t;
            in >> path;
            if (!read_file(path, t) || !sim.load_map(t, &err)) { std::printf("  cannot load %s: %s\n", path.c_str(), err.c_str()); return 1; }
            sim.step(1);
        } else if (cmd == "drag") {
            std::string kind, word;
            double x0, y0, x1, y1;
            in >> kind >> x0 >> y0 >> x1 >> y1;
            tool::DragOptions o;
            if (kind == "guide") { o.rail = kRailMaglev; o.elevated = true; o.curve_radius_m = 0; }
            if (kind == "maglev") { o.rail = kRailMaglev; }
            while (in >> word) {
                if (word == "late") o.bend_late = true;
                else if (word == "radius") in >> o.curve_radius_m;
            }
            const auto snap = sim.snapshot();
            tool::Node reached;
            const Command c = tool::drag_track(snap->map->map, *content, tool::nearest_node(i32(x0 * 1000), i32(y0 * 1000)), tool::nearest_node(i32(x1 * 1000), i32(y1 * 1000)), o, &reached);
            const tool::Node want = tool::nearest_node(i32(x1 * 1000), i32(y1 * 1000));
            if (reached.hx != want.hx || reached.hy != want.hy) std::printf("  the route ends short of the point asked: node (%d, %d), asked (%d, %d)\n", reached.hx, reached.hy, want.hx, want.hy);
            if (!submit(sim, c, "drag")) return 1;
        } else if (cmd == "remove") {
            std::string kind;
            double x0, y0, x1, y1;
            in >> kind >> x0 >> y0 >> x1 >> y1;
            tool::DragOptions o;
            if (kind == "guide") { o.rail = kRailMaglev; o.elevated = true; }
            const auto snap = sim.snapshot();
            const Command c = tool::drag_remove(snap->map->map, tool::nearest_node(i32(x0 * 1000), i32(y0 * 1000)), tool::nearest_node(i32(x1 * 1000), i32(y1 * 1000)), o);
            if (!submit(sim, c, "remove")) return 1;
        } else if (cmd == "platform") {
            std::string layer, axis;
            i32 tx, ty, tiles, level = -1000;
            in >> layer >> tx >> ty >> axis >> tiles;
            in >> level;
            const bool guide = layer == "guide";
            if (guide && level == -1000) {
                const Map& m = sim.snapshot()->map->map;
                level = m.has_tile(tx, ty) && m.tile(tx, ty).guide ? m.tile(tx, ty).guide_level : m.tile_low(tx, ty) + 10;
            }
            if (level == -1000) level = sim.snapshot()->map->map.tile_low(tx, ty);
            const i32 ax = axis == "ns" ? kAxisNS : kAxisEW;
            if (!submit(sim, cmd::build_platform(tx, ty, ax, tiles, level, kNoId, guide ? kLayerGuide : kLayerSurface), "platform")) return 1;
        } else if (cmd == "stops") {
            std::string name, rest;
            in >> std::ws;
            std::getline(in, rest);
            // Names may hold spaces: the line's name and the stations' names are separated by " / ".
            std::vector<std::string> parts;
            std::size_t at = 0;
            while (true) {
                const std::size_t next = rest.find(" / ", at);
                parts.push_back(rest.substr(at, next == std::string::npos ? std::string::npos : next - at));
                if (next == std::string::npos) break;
                at = next + 3;
            }
            const auto snap = sim.snapshot();
            u32 line_id = kNoId;
            for (const LineView& l : snap->map->lines) if (l.name == parts[0]) line_id = l.id;
            if (line_id == kNoId) { std::printf("  no line called %s\n", parts[0].c_str()); for (const LineView& l : snap->map->lines) std::printf("    line %s\n", l.name.c_str()); return 1; }
            if (!submit(sim, cmd::line_clear_stops(line_id), "line_clear_stops")) return 1;
            for (std::size_t i = 1; i < parts.size(); ++i) {
                // "Name#n": the n-th track of the station (in tile order); else any track.
                std::string name = parts[i];
                i32 platform = 0;
                const std::size_t sharp = name.rfind('#');
                if (sharp != std::string::npos) { platform = std::atoi(name.c_str() + sharp + 1); name.resize(sharp); }
                u32 st = kNoId;
                for (const StationView& s : sim.snapshot()->map->stations) if (s.name == name) st = s.id;
                if (st == kNoId) { std::printf("  no station called %s\n", name.c_str()); return 1; }
                if (!submit(sim, cmd::line_add_stop(line_id, st, platform, 0), parts[i].c_str())) return 1;
            }
        } else if (cmd == "depot") {
            std::string kind, edge;
            i32 tx, ty, level = -1000;
            in >> kind >> tx >> ty >> edge;
            in >> level;
            if (level == -1000) level = sim.snapshot()->map->map.tile_low(tx, ty);
            const i32 e = edge == "s" ? kEdgeS : edge == "e" ? kEdgeE : edge == "n" ? kEdgeN : kEdgeW;
            if (!submit(sim, cmd::build_depot(tx, ty, e, level, kind == "maglev" ? kRailMaglev : kRailPlain), "depot")) return 1;
        } else if (cmd == "line") {
            std::string rest;
            in >> std::ws;
            std::getline(in, rest);
            if (!submit(sim, cmd::create_line(), "create_line")) return 1;
            new_line = sim.snapshot()->map->lines.back().id;
            std::printf("  the new line: %s\n", sim.snapshot()->map->lines.back().name.c_str());
            std::size_t at = 0;
            while (true) {
                const std::size_t next = rest.find(" / ", at);
                const std::string name = rest.substr(at, next == std::string::npos ? std::string::npos : next - at);
                u32 st = kNoId;
                for (const StationView& sv : sim.snapshot()->map->stations) if (sv.name == name) st = sv.id;
                if (st == kNoId) { std::printf("  no station called %s\n", name.c_str()); return 1; }
                if (!submit(sim, cmd::line_add_stop(new_line, st, 0, 0), name.c_str())) return 1;
                if (next == std::string::npos) break;
                at = next + 3;
            }
        } else if (cmd == "consist") {
            std::vector<i32> types;
            std::string id;
            while (in >> id) {
                const int t = content->find_vehicle(id);
                if (t < 0) { std::printf("  no vehicle %s\n", id.c_str()); return 1; }
                types.push_back(t);
            }
            if (!submit(sim, cmd::line_set_consist(new_line, types), "consist")) return 1;
        } else if (cmd == "buy") {
            i32 tx, ty;
            in >> tx >> ty;
            const auto snap = sim.snapshot();
            u32 depot = kNoId;
            for (const DepotView& d : snap->map->depots) if (d.x == tx && d.y == ty) depot = d.id;
            if (depot == kNoId && !snap->map->depots.empty()) { for (const DepotView& d : snap->map->depots) std::printf("    depot %u %s\n", d.id, d.name.c_str()); }
            if (depot == kNoId) { std::printf("  no depot on (%d, %d)\n", tx, ty); return 1; }
            if (!submit(sim, cmd::buy_train(new_line, depot), "buy_train")) return 1;
        } else if (cmd == "run") {
            double seconds = 0;
            in >> seconds;
            sim.step(u32(seconds * 30));
        } else if (cmd == "where") {
            // Where a line's trains are now (map metres of the front, state): to pick the moment of a recording.
            std::string name;
            in >> std::ws;
            std::getline(in, name);
            const auto snap = sim.snapshot();
            u32 line_id = kNoId;
            for (const LineView& l : snap->map->lines) if (l.name == name) line_id = l.id;
            for (const auto& t : snap->trains) {
                if (t.line != line_id) continue;
                present::RailSample rs{};
                present::pose_point(snap->map->map, t, 1.0, 0.0, rs);
                std::printf("  train %u at (%.0f, %.0f, %.0f), state %d, reason %d, blocked by %u, tick %u\n", t.id, rs.pos.x, rs.pos.y, rs.pos.z, int(t.state), int(t.reason), t.blocked_by, snap->tick);
            }
        } else if (cmd == "save") {
            std::string path;
            in >> path;
            std::vector<u8> bytes;
            sim.save_state(bytes);
            std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
            std::printf("  saved %zu bytes\n", bytes.size());
        } else {
            std::printf("  not understood\n");
            return 1;
        }
    }
    for (const StationView& s : sim.snapshot()->map->stations) std::printf("station %s: %zu tiles, layer %d, at (%d, %d)\n", s.name.c_str(), s.tiles.size(), int(platform_layer(sim.snapshot()->map->map.tile_at(s.ref_tile))), sim.snapshot()->map->map.tile_x(s.ref_tile), sim.snapshot()->map->map.tile_y(s.ref_tile));
    return 0;
}
