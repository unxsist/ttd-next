// The v0.4 smoke's road_lorries save (core 3, with core 1's roads): Marlvale 4 km in 1955, lorries on one of night
// 3's new chains (iron ore to the steel mill, else wood, oil or steel), lorry bays at both yards joined by main road,
// built with the player's own commands through core 1's road company (core/tools/road_pilot.h), run until the line
// has been paid, saved. Built and run by road_lorries.sh.
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "../../../core/tools/road_pilot.h"
#include "wb/mapfile.h"
#include "wb/text.h"

using namespace wb;

int main(int argc, char** argv) {
    if (argc < 3) { std::fprintf(stderr, "usage: road_lorries <map.wbmap> <out.wbsave>\n"); return 2; }
    std::string err, text;
    ContentPtr content = load_content_dir("content", &err);
    std::ifstream f(argv[1], std::ios::binary);
    std::stringstream s;
    s << f.rdbuf();
    text = s.str();
    World w;
    if (content == nullptr || !map_load_text(w, content, text, &err)) { std::fprintf(stderr, "cannot load: %s\n", err.c_str()); return 2; }
    w.execute(cmd::set_calendar_date(1955, 120));
    w.companies[0].unlimited = false;
    w.companies[0].money = 2000000; // room for the roads and lorries; the save's money is the player's

    // Core 1's road company builds lorry lines nearest first; stop at the first on a new chain.
    const char* wanted[] = {"iron_ore", "wood", "oil", "steel", "planks", "fuel", "pulp", "paper"};
    road_pilot::RoadPilot rp;
    int chosen = -1;
    for (int tries = 0; tries < 8 && chosen < 0; ++tries) {
        if (!rp.lorries(w, 0)) break;
        const road_pilot::RLine& l = rp.lines.back();
        std::printf("lorry line: %s (%s)\n", l.name.c_str(), content->cargo[static_cast<std::size_t>(l.cargo)].id.c_str());
        for (const char* c : wanted)
            if (content->find_cargo(c) == l.cargo) chosen = static_cast<int>(rp.lines.size()) - 1;
    }
    for (const std::string& n : rp.notes) std::printf("  note: %s\n", n.c_str());
    if (chosen < 0) { std::fprintf(stderr, "no lorry line on a new chain\n"); return 1; }
    road_pilot::RLine& l = rp.lines[static_cast<std::size_t>(chosen)];
    for (int k = 0; k < 2; ++k) w.execute(cmd::buy_road_vehicle(l.line, l.depot)); // four in all
    const Station* a = w.stations.get(l.st_a);
    const Station* b = w.stations.get(l.st_b);
    std::printf("line %u: bays at tile %d %d and %d %d, depot %u\n", l.line, w.map.tile_x(a->ref_tile), w.map.tile_y(a->ref_tile), w.map.tile_x(b->ref_tile), w.map.tile_y(b->ref_tile),
                l.depot);

    // Run until the line has been paid for a delivery (and a little more, so lorries are spread along the road).
    i64 paid = 0;
    u32 ticks = 0, after = 0;
    while (ticks < 30u * 60u * 60u) {
        w.step();
        ++ticks;
        const Line* line = w.lines.get(l.line);
        if (line != nullptr) paid = line->month.income + line->last_month.income;
        if (paid > 0 && ++after > 30u * 120u) break;
    }
    std::printf("ran %u ticks (to %d), line income %lld, company income since the start %lld\n", ticks, w.cal.year, static_cast<long long>(paid),
                static_cast<long long>(w.companies[0].total.income));
    if (paid <= 0) { std::fprintf(stderr, "the lorries were not paid\n"); return 1; }
    std::vector<u8> bytes;
    w.save_snapshot(bytes);
    std::ofstream o(argv[2], std::ios::binary);
    o.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    std::printf("saved %zu bytes to %s\n", bytes.size(), argv[2]);
    return o.good() ? 0 : 1;
}
