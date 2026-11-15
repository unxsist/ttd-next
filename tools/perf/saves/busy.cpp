// The performance gate's saves (docs/perf/README.md): the 32 km region with a busy company, made with nothing but
// main's core. The region (tools/mapgen/region.cpp) is generated some years before the wanted one; core 3's
// autopilot then plays its decades game on it (rail, the road company's buses and lorries, a ship line, an air line,
// trains bought as demand asks) until 1 January of that year, and the game is saved. Then a summary for the camera
// paths: the biggest town, a train, a plane, a ship, a road vehicle, as JSON beside the save.
//
//   busy <start.wbsave> <until year> <out.wbsave> <out.json>
//   busy --targets <save.wbsave> - <out.json>       (the summary of a save already made)
//
// The autopilot reads a text map; here it reads the region's snapshot instead (map_load_text is redirected below).
#include <cstdio>
#include <cstring>
#include <string>

#include "wb/mapfile.h"
#include "wb/text.h"
#include "wb/world.h"

namespace perf_saves {
inline bool load_any(wb::World& w, wb::ContentPtr content, std::string_view text, std::string* err) {
    if (text.substr(0, 5) != "wbmap") // a binary snapshot (a text map starts "wbmap 1")
        return w.load_snapshot(reinterpret_cast<const wb::u8*>(text.data()), text.size(), content, err);
    return wb::map_load_text(w, content, text, err);
}
} // namespace perf_saves

#define map_load_text(w, c, t, e) perf_saves::load_any(w, c, t, e)
#define main autopilot_main
#include "../../../core/tools/autopilot.cpp"
#undef main
#undef map_load_text

int main(int argc, char** argv) {
    if (argc < 5) {
        std::fprintf(stderr, "usage: busy <start.wbsave> <until year> <out.wbsave> <out.json>\n");
        return 2;
    }
    const bool targets_only = std::strcmp(argv[1], "--targets") == 0; // busy --targets <save> - <out.json>: the summary only
    char* args[] = {argv[0], const_cast<char*>("--map"), argv[1], const_cast<char*>("--until"), argv[2], const_cast<char*>("--destinations"), const_cast<char*>("--busy"), const_cast<char*>("12"),
                    const_cast<char*>("--save"), argv[3]};
    const int rc = targets_only ? 0 : autopilot_main(10, args);
    if (rc != 0) std::printf("(the autopilot said %d; carrying on: the save is what matters)\n", rc);
    std::string err, bytes;
    ContentPtr content = load_content_dir("content", &err);
    World w;
    if (content == nullptr || !read_file(targets_only ? argv[2] : argv[3], bytes) || !w.load_snapshot(reinterpret_cast<const u8*>(bytes.data()), bytes.size(), content, &err)) {
        std::fprintf(stderr, "the save does not load: %s\n", err.c_str());
        return 1;
    }
    u32 big = kNoId, pop = 0;
    for (u32 i = 0; i < w.towns.slot_count(); ++i)
        if (w.towns.alive_at(i) && w.towns.at(i).population > pop) {
            pop = w.towns.at(i).population;
            big = i;
        }
    u32 n_tr = 0, n_rv = 0, n_sh = 0, n_ac = 0, n_ln = 0, n_st = 0;
    for (u32 i = 0; i < w.trains.slot_count(); ++i) n_tr += w.trains.alive_at(i) ? 1u : 0u;
    for (u32 i = 0; i < w.road_vehicles.slot_count(); ++i) n_rv += w.road_vehicles.alive_at(i) ? 1u : 0u;
    for (u32 i = 0; i < w.ships.slot_count(); ++i) n_sh += w.ships.alive_at(i) ? 1u : 0u;
    for (u32 i = 0; i < w.aircraft.slot_count(); ++i) n_ac += w.aircraft.alive_at(i) ? 1u : 0u;
    for (u32 i = 0; i < w.lines.slot_count(); ++i) n_ln += w.lines.alive_at(i) ? 1u : 0u;
    for (u32 i = 0; i < w.stations.slot_count(); ++i) n_st += w.stations.alive_at(i) ? 1u : 0u;
    u32 train_id = 0, plane_id = 0, rv_id = 0, ship_id = 0; // the first of each (the interface's script follows "t<id>")
    for (u32 i = 0; i < w.trains.slot_count() && train_id == 0; ++i)
        if (w.trains.alive_at(i)) train_id = w.trains.id_at(i);
    for (u32 i = 0; i < w.aircraft.slot_count() && plane_id == 0; ++i)
        if (w.aircraft.alive_at(i)) plane_id = w.aircraft.id_at(i);
    for (u32 i = 0; i < w.road_vehicles.slot_count() && rv_id == 0; ++i)
        if (w.road_vehicles.alive_at(i)) rv_id = w.road_vehicles.id_at(i);
    for (u32 i = 0; i < w.ships.slot_count() && ship_id == 0; ++i)
        if (w.ships.alive_at(i)) ship_id = w.ships.id_at(i);
    // The busiest station (most passengers waiting) at the middle of its tiles, and the biggest town's main street: the road
    // tile nearest its middle (perf-gpu's crowded platform and busy high street).
    i32 plat_x = -1, plat_y = -1, street_x = -1, street_y = -1;
    {
        u32 most = 0;
        for (u32 i = 0; i < w.stations.slot_count(); ++i) {
            if (!w.stations.alive_at(i)) continue;
            const Station& st = w.stations.at(i);
            if (st.tiles.empty()) continue;
            u32 waiting = 0;
            for (const StationCargo& c : st.cargo) waiting += c.waiting;
            if (waiting < most && plat_x >= 0) continue;
            most = waiting;
            i64 sx = 0, sy = 0;
            for (const u32 t : st.tiles) { sx += w.map.tile_x(t); sy += w.map.tile_y(t); }
            plat_x = static_cast<i32>(sx * 8 / static_cast<i64>(st.tiles.size())) + 4;
            plat_y = static_cast<i32>(sy * 8 / static_cast<i64>(st.tiles.size())) + 4;
        }
        const Town& bt = w.towns.at(big);
        for (i32 r = 0; r < 40 && street_x < 0; ++r)
            for (i32 dy = -r; dy <= r && street_x < 0; ++dy)
                for (i32 dx = -r; dx <= r; ++dx) {
                    if (std::max(std::abs(dx), std::abs(dy)) != r || !w.map.has_tile(bt.cx + dx, bt.cy + dy)) continue;
                    if (w.map.tile(bt.cx + dx, bt.cy + dy).road != 0) { street_x = (bt.cx + dx) * 8 + 4; street_y = (bt.cy + dy) * 8 + 4; break; }
                }
    }
    std::FILE* f = std::fopen(argv[4], "w");
    if (f == nullptr) return 1;
    const Town& t = w.towns.at(big);
    // perf-gpu's camera paths read map_m, city (metres), train (1-based railway train number, 0 none) and plane.
    std::fprintf(f, "{\n  \"map_m\": %d, \"city\": [%d, %d], \"train\": %u, \"plane\": %u,\n", w.map.width() * 8, t.cx * 8 + 4, t.cy * 8 + 4, n_tr > 0 ? 1u : 0u, n_ac > 0 ? 1u : 0u);
    std::fprintf(f, "  \"year\": %d,\n  \"map_tiles\": %d,\n  \"biggest_town\": {\"name\": \"%s\", \"tile\": [%d, %d], \"people\": %u},\n", w.cal.year, w.map.width(),
                 t.name.c_str(), t.cx, t.cy, t.population);
    std::fprintf(f, "  \"trains\": %u, \"road_vehicles\": %u, \"ships\": %u, \"aircraft\": %u, \"lines\": %u, \"stations\": %u,\n", n_tr, n_rv, n_sh, n_ac, n_ln, n_st);
    std::fprintf(f, "  \"platform\": [%d, %d], \"street\": [%d, %d],\n", plat_x, plat_y, street_x, street_y);
    std::fprintf(f, "  \"train_id\": %u, \"plane_id\": %u, \"road_vehicle_id\": %u, \"ship_id\": %u,\n", train_id, plane_id, rv_id, ship_id);
    std::fprintf(f, "  \"towns\": %u, \"objects\": %u\n}\n", w.towns.live_count(), w.map.objects.live_count());
    std::fclose(f);
    std::printf("busy: %d, biggest town %s (%d, %d) %u people; %u trains, %u road vehicles, %u ships, %u aircraft, %u lines\n", w.cal.year, t.name.c_str(), t.cx, t.cy, t.population, n_tr,
                n_rv, n_sh, n_ac, n_ln);
    return 0;
}
