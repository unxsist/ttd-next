// Scenes for the new modes (engine C, night 3): a map changed with the player's own commands, run on and saved, so the
// game can be recorded with buses, ships and aircraft already at work. Every command goes through Sim::plan first; a
// refusal prints the core's own words.
//
//   g++ -std=c++20 -O2 -Icore/include core/src/wb_core_unity.cpp tools/modes/scene_modes.cpp -o build/scene_modes -lpthread
//   build/scene_modes <scene file>            (run from the repository: it reads content/)
//
// The scene file, one command a line (# comments):
//   map <file.wbmap> [unlimited]       start from a map (unlimited: the company's money is no object)
//   load <file.wbsave>
//   date <year>                        the calendar set to that year
//   airport <layout> <rot> [near <x> <y>] [far <metres>]
//                                      an airport where the core allows one: the nearest place to (x, y) tiles (default the
//                                      map's middle) that plans clean, at least <metres> from the airport before
//   airline <vehicle id> <n>           a line between the last two airports, n aircraft of that type bought for it
//   run <seconds>                      the game runs on (30 ticks a second)
//   save <file.wbsave>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "wb/api.h"
#include "wb/command.h"
#include "wb/content.h"
#include "wb/plan.h"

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

bool submit(Sim& sim, const Command& c, const char* what, u32* id = nullptr) {
    const Plan p = sim.plan(c);
    if (!p.ok()) {
        std::printf("  %s: REFUSED\n", what);
        for (const PlanProblem& pr : p.problems) std::printf("    at (%d, %d): %s (n1 %d, n2 %d)\n", pr.x, pr.y, err_text(pr.code), pr.n1, pr.n2);
        return false;
    }
    sim.submit(c);
    sim.step(1);
    if (id) {
        std::vector<Event> ev;
        sim.drain_events(ev);
        *id = kNoId;
        for (const Event& e : ev) { (void)e; }
    }
    std::printf("  %s: ok, cost %lld\n", what, static_cast<long long>(p.cost));
    return true;
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 2) { std::fprintf(stderr, "usage: scene_modes <scene file>\n"); return 2; }
    std::string err, text;
    ContentPtr content = load_content_dir("content", &err);
    if (!content) { std::fprintf(stderr, "content: %s\n", err.c_str()); return 2; }
    if (!read_file(argv[1], text)) { std::fprintf(stderr, "no scene %s\n", argv[1]); return 2; }
    Sim sim(content);
    std::istringstream lines(text);
    std::string line;
    std::vector<u32> airports;            // station ids, in the order built
    std::vector<std::pair<i32, i32>> airport_at;
    int n = 0;
    while (std::getline(lines, line)) {
        ++n;
        const std::size_t hash = line.find('#');
        if (hash != std::string::npos) line.resize(hash);
        std::istringstream in(line);
        std::string cmd;
        if (!(in >> cmd)) continue;
        std::printf("%d: %s\n", n, line.c_str());
        if (cmd == "map") {
            std::string path, opt, t;
            in >> path >> opt;
            if (!read_file(path, t)) { std::printf("  cannot read %s\n", path.c_str()); return 1; }
            if (opt == "unlimited") {
                // the company line: company <index> "<name>" <money> limited|unlimited
                std::istringstream src(t);
                std::string out, l;
                while (std::getline(src, l)) {
                    if (l.rfind("company ", 0) == 0) {
                        const std::size_t p = l.rfind(" limited");
                        if (p != std::string::npos && p + 8 == l.size()) l = l.substr(0, p) + " unlimited";
                    }
                    out += l + "\n";
                }
                t = out;
            }
            if (!sim.load_map(t, &err)) { std::printf("  cannot load %s: %s\n", path.c_str(), err.c_str()); return 1; }
            sim.step(1);
            std::printf("  map %s, year %d\n", path.c_str(), sim.snapshot()->year);
        } else if (cmd == "load") {
            std::string path, bytes;
            in >> path;
            if (!read_file(path, bytes) || !sim.load_state(reinterpret_cast<const u8*>(bytes.data()), bytes.size(), &err)) { std::printf("  cannot load %s: %s\n", path.c_str(), err.c_str()); return 1; }
            sim.step(1);
        } else if (cmd == "date") {
            i32 year = 1950;
            in >> year;
            if (!submit(sim, cmd::set_calendar_date(year, 120), "date")) return 1;
        } else if (cmd == "airport") {
            std::string layout_id, word;
            i32 rot = 0;
            in >> layout_id >> rot;
            const Map& m = sim.snapshot()->map->map;
            i32 cx = m.width() / 2, cy = m.height() / 2;
            double far_m = 0;
            while (in >> word) {
                if (word == "near") in >> cx >> cy;
                else if (word == "far") in >> far_m;
            }
            const i32 li = content->find_airport(layout_id);
            if (li < 0) { std::printf("  no layout %s\n", layout_id.c_str()); return 1; }
            // Rings outward from (cx, cy), every 6 tiles: the first place the core plans clean.
            bool done = false;
            for (i32 r = 0; r < 400 && !done; r += 3) {
                for (i32 dy = -r; dy <= r && !done; dy += 3) {
                    for (i32 dx = -r; dx <= r && !done; dx += 3) {
                        if (std::max(std::abs(dx), std::abs(dy)) != r) continue;
                        const i32 x = cx + dx, y = cy + dy;
                        if (x < 2 || y < 2 || x >= i32(m.width()) - 4 || y >= i32(m.height()) - 4) continue;
                        if (far_m > 0 && !airport_at.empty()) {
                            const double d = std::hypot(double(x - airport_at.back().first), double(y - airport_at.back().second)) * 8.0;
                            if (d < far_m) continue;
                        }
                        const Command c = cmd::build_airport(x, y, rot, li, -2);
                        const Plan p = sim.plan(c);
                        if (!p.ok()) continue;
                        sim.submit(c);
                        sim.step(2);
                        // the new station: the newest airport the snapshot lists
                        const auto snap = sim.snapshot();
                        if (!snap->airports.empty()) airports.push_back(snap->airports.back().station);
                        airport_at.push_back({x, y});
                        std::printf("  airport %s at (%d, %d) rot %d, cost %lld, station %u\n", layout_id.c_str(), x, y, rot, static_cast<long long>(p.cost), airports.empty() ? 0u : airports.back());
                        done = true;
                    }
                }
            }
            if (!done) {
                std::printf("  no place for %s near (%d, %d); the core says there:\n", layout_id.c_str(), cx, cy);
                const Plan p = sim.plan(cmd::build_airport(cx, cy, rot, li, -2));
                for (std::size_t k = 0; k < p.problems.size() && k < 6; ++k) std::printf("    at (%d, %d): %s\n", p.problems[k].x, p.problems[k].y, err_text(p.problems[k].code));
                return 1;
            }
        } else if (cmd == "airline") {
            std::string plane;
            i32 count = 1;
            in >> plane >> count;
            if (airports.size() < 2) { std::printf("  needs two airports\n"); return 1; }
            const u32 a = airports[airports.size() - 2], b = airports.back();
            if (!submit(sim, cmd::create_line(), "line")) return 1;
            const auto snap = sim.snapshot();
            const u32 line_id = snap->map->lines.empty() ? kNoId : snap->map->lines.back().id;
            if (!submit(sim, cmd::line_add_stop(line_id, a, 0, 0), "stop a")) return 1;
            if (!submit(sim, cmd::line_add_stop(line_id, b, 0, 0), "stop b")) return 1;
            const i32 vt = content->find_vehicle(plane);
            if (vt < 0) { std::printf("  no vehicle %s\n", plane.c_str()); return 1; }
            if (!submit(sim, cmd::line_set_consist(line_id, {vt}), "consist")) return 1;
            for (i32 k = 0; k < count; ++k) {
                if (!submit(sim, cmd::buy_aircraft(line_id, k % 2 == 0 ? a : b), "aircraft")) return 1;
                sim.step(30 * 40);   // forty seconds apart
            }
        } else if (cmd == "run") {
            double s = 10;
            in >> s;
            sim.step(int(s * 30));
            const auto snap = sim.snapshot();
            std::printf("  ran %.0f s: year %d, %zu aircraft\n", s, snap->year, snap->aircraft.size());
            for (const auto& ap : snap->airports) std::printf("    airport %u: tiles (%d, %d) %d x %d rot %u level %d, landing toward end %u\n", ap.station, ap.x0, ap.y0, ap.w, ap.h, ap.rot, ap.level, ap.wind_end);
            for (const auto& a : snap->aircraft) std::printf("    aircraft %u phase %u at (%.0f, %.0f, %.0f)\n", a.id, a.phase, a.px / 256000.0, a.py / 256000.0, a.pz / 256000.0);
        } else if (cmd == "save") {
            std::string path;
            in >> path;
            std::vector<u8> bytes;
            sim.save_state(bytes);
            std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
            std::printf("  saved %zu bytes to %s\n", bytes.size(), path.c_str());
        } else {
            std::printf("  unknown command %s\n", cmd.c_str());
            return 1;
        }
    }
    return 0;
}
