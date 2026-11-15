// The v0.4 smoke's bus_feeds_train save (core 2): Marlvale under `rules destinations`, played three
// years by the autopilot with core 1's road company: railway lines between the towns, then town buses
// with one stop that is part of Madderbridge's railway station. People from the far side of town
// ride the bus to the station and change to the train (and back); each leg is paid. Built and run
// by bus_feeds_train.sh; it checks the changes happened and prints where the camera should look.
#define main autopilot_main
#include "../../../core/tools/autopilot.cpp"
#undef main

int main(int argc, char** argv) {
    if (argc < 3) {
        std::fprintf(stderr, "usage: bus_feeds_train <map.wbmap> <out.wbsave>\n");
        return 2;
    }
    char* args[] = {argv[0], const_cast<char*>("--map"), argv[1], const_cast<char*>("--roads"), const_cast<char*>("--destinations"), const_cast<char*>("--years"),
                    const_cast<char*>("3"), const_cast<char*>("--quiet"), const_cast<char*>("--save"), argv[2]};
    const int rc = autopilot_main(10, args);
    if (rc != 0) std::printf("(the autopilot's own checks said %d; carrying on: the save is what matters here)\n", rc);
    std::string err, bytes;
    ContentPtr content = load_content_dir("content", &err);
    if (content == nullptr || !read_file(argv[2], bytes)) {
        std::fprintf(stderr, "no save: %s\n", err.c_str());
        return 1;
    }
    World w;
    if (!w.load_snapshot(reinterpret_cast<const u8*>(bytes.data()), bytes.size(), content, &err)) {
        std::fprintf(stderr, "the save does not load: %s\n", err.c_str());
        return 1;
    }
    // The feeder: a bus line one of whose stops is a station that also has platforms.
    const int pax = content->passengers;
    u32 feeder_station = kNoId, bus_line = kNoId;
    for (u32 i = 0; i < w.lines.slot_count() && feeder_station == kNoId; ++i) {
        if (!w.lines.alive_at(i) || w.lines.at(i).mode != kModeRoad) continue;
        for (const LineStop& s : w.lines.at(i).stops) {
            const Station* st = w.stations.get(s.station);
            if (st != nullptr && !st->tiles.empty() && !st->parts.empty()) {
                feeder_station = s.station;
                bus_line = w.lines.id_at(i);
            }
        }
    }
    if (feeder_station == kNoId) {
        std::fprintf(stderr, "no bus line feeds a railway station\n");
        return 1;
    }
    const Station& st = *w.stations.get(feeder_station);
    const StationCargo& sc = st.cargo[pax];
    u32 lines = 0, buses = 0;
    for (u32 i = 0; i < w.lines.slot_count(); ++i) lines += w.lines.alive_at(i) ? 1u : 0u;
    for (u32 i = 0; i < w.road_vehicles.slot_count(); ++i) buses += w.road_vehicles.alive_at(i) && w.road_vehicles.at(i).line == bus_line ? 1u : 0u;
    const Line& bl = *w.lines.get(bus_line);
    std::printf("feeder: %s (%u buses) at %s, tile %d %d; changed there last month %u, this month so far %u; the bus line's legs %lld last month, %lld this; %u lines in all\n",
                bl.name.c_str(), buses, st.name.c_str(), w.map.tile_x(st.ref_tile), w.map.tile_y(st.ref_tile), sc.transferred_last, sc.transferred_month,
                static_cast<long long>(bl.leg_income_last), static_cast<long long>(bl.leg_income_month), lines);
    if (sc.transferred_last + sc.transferred_month == 0) {
        std::fprintf(stderr, "nobody changed at the feeder's station\n");
        return 1;
    }
    std::printf("camera: %d %d 260\n", w.map.tile_x(st.ref_tile), w.map.tile_y(st.ref_tile));
    return 0;
}
