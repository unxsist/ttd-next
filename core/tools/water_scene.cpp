// Water scenes for the engine (docs/core/api.md 22): a county with quays, a shipyard, a lock and
// ships under way, run for a while and written as a save the game loads (.wbsave).
//
//   wb_water_scene --scene weir  --map content/maps/marlvale.wbmap   --out weir.wbsave  [--ticks 3000]
//   wb_water_scene --scene coast --map content/maps/sallowwold.wbmap --out coast.wbsave [--ticks 3000] [--year 1950]
//
// weir:  a lock beside Marlvale's weir, a quay above it and one below, a shipyard, a barge and a
//        narrowboat on a line through the lock; a canal off the lower river with a lock up to a
//        second reach where the land allows.
// coast: quays at the coast's two ports, a shipyard, a coaster and a motor barge between them.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "wb/command.h"
#include "wb/content.h"
#include "wb/mapfile.h"
#include "wb/present/why.h"
#include "wb/text.h"
#include "wb/water.h"
#include "wb/world.h"
#include "water_pilot.h"

using namespace wb;

namespace {

const char* option(int argc, char** argv, const char* name) {
    for (int i = 1; i + 1 < argc; ++i)
        if (std::strcmp(argv[i], name) == 0) return argv[i + 1];
    return nullptr;
}

bool run(World& w, const Command& c, const char* what, u32* id = nullptr) {
    const Plan p = w.plan(c);
    if (!p.ok()) {
        std::printf("  %s: %s (at %d,%d)\n", what, why_problem(p.problems[0]).c_str(), p.problems[0].x, p.problems[0].y);
        return false;
    }
    const CmdResult r = w.execute(c);
    if (id != nullptr) *id = r.id;
    std::printf("  %s: built for %lld\n", what, static_cast<long long>(p.cost));
    return r.ok();
}

// A quay of `len` tiles near (cx, cy) on water at `level` (any level: -1): the nearest row that plans clean.
bool quay_near(World& w, i32 cx, i32 cy, i32 level, i32 len, u32& station, i32 radius = 30) {
    for (i32 r = 0; r <= radius; ++r)
        for (i32 y = cy - r; y <= cy + r; ++y)
            for (i32 x = cx - r; x <= cx + r; ++x) {
                if (max_of(abs_of(x - cx), abs_of(y - cy)) != r) continue;
                for (i32 rot = 0; rot < 4; ++rot) {
                    const i32 fx = x + kEdgeDx[rot], fy = y + kEdgeDy[rot];
                    if (!w.map.has_tile(fx, fy) || water_class(w.map, fx, fy) == kWaterNone) continue;
                    if (level >= 0 && w.map.tile(fx, fy).water_level != level) continue;
                    const Command c = cmd::build_quay(x, y, rot, len, -2);
                    if (!w.plan(c).ok()) continue;
                    return run(w, c, "quay", &station);
                }
            }
    std::printf("  no quay site near %d,%d\n", cx, cy);
    return false;
}

bool yard_near(World& w, i32 cx, i32 cy, u32& depot) {
    for (i32 r = 0; r <= 30; ++r)
        for (i32 y = cy - r; y <= cy + r; ++y)
            for (i32 x = cx - r; x <= cx + r; ++x) {
                if (max_of(abs_of(x - cx), abs_of(y - cy)) != r) continue;
                for (i32 rot = 0; rot < 4; ++rot) {
                    const Command c = cmd::build_shipyard(x, y, rot);
                    if (!w.plan(c).ok()) continue;
                    return run(w, c, "shipyard", &depot);
                }
            }
    return false;
}

u32 ship_line(World& w, u32 a, u32 b, const char* type, u32 yard, int ships) {
    const u32 line = w.execute(cmd::create_line()).id;
    w.execute(cmd::line_add_stop(line, a, 0, 0));
    w.execute(cmd::line_add_stop(line, b, 0, 0));
    w.execute(cmd::line_set_consist(line, {w.content->find_vehicle(type)}));
    for (int k = 0; k < ships; ++k) run(w, cmd::buy_ship(line, yard), type);
    return line;
}

void scene_weir(World& w) {
    // The weir: its objects stand in a row across the river.
    i32 wx = -1, wy = -1;
    for (u32 i = 0; i < w.map.objects.slot_count(); ++i) {
        if (!w.map.objects.alive_at(i)) continue;
        const MapObject& o = w.map.objects.at(i);
        if (w.content->objects[o.type].id == "weir_a") {
            wx = o.x_mm / kTileMm;
            wy = o.y_mm / kTileMm;
        }
    }
    if (wx < 0) {
        std::printf("  no weir on this map\n");
        return;
    }
    const Command lock = tool::suggest_lock(w.map, wx, wy);
    if (lock.type != CmdType::BuildLock || !run(w, lock, "lock at the weir")) return;
    const i32 low = w.map.tile(wx + 1, wy).water_level, high = low + 1;
    u32 above = kNoId, below = kNoId, yard = kNoId;
    quay_near(w, wx - 24, wy, high, 3, above);
    quay_near(w, wx + 40, wy, low, 3, below);
    yard_near(w, wx - 14, wy, yard);
    if (above == kNoId || below == kNoId || yard == kNoId) return;
    ship_line(w, above, below, "barge_coal", yard, 1);
    ship_line(w, below, above, "narrowboat_grain", yard, 1);
    // A canal off the lower river, and a lock up to a second reach where the land lets it.
    for (i32 dx = 20; dx < 90; dx += 3) {
        const i32 x = wx + dx;
        for (int side = -1; side <= 1; side += 2) {
            // The bank: walk from the river's middle row until the land.
            i32 y = wy;
            while (w.map.has_tile(x, y) && is_water(w.map.tile(x, y))) y += side;
            if (!w.map.has_tile(x, y + 12 * side)) continue;
            const Command c1 = tool::drag_canal(w.map, *w.content, x, y, x, y + 7 * side);
            if (c1.ext.empty() || !w.plan(c1).ok()) continue;
            for (i32 rise = 1; rise <= 3; ++rise) {
                Command c2 = tool::drag_canal(w.map, *w.content, x, y + 11 * side, x, y + 18 * side);
                c2.a[0] = c1.a[0] + rise;
                if (c2.ext.empty() || !w.plan(c2).ok()) continue;
                const Edge up = side > 0 ? kEdgeN : kEdgeS;
                // The canals first, then the lock between them.
                World trial = w;
                trial.execute(c1);
                trial.execute(c2);
                if (!trial.plan(cmd::build_lock(x, y + 8 * side, up, 3)).ok()) continue;
                run(w, c1, "canal");
                run(w, c2, "upper canal");
                run(w, cmd::build_lock(x, y + 8 * side, up, 3), "canal lock");
                u32 top = kNoId;
                quay_near(w, x, y + 18 * side, c2.a[0], 2, top, 3);
                if (top != kNoId) ship_line(w, below, top, "narrowboat_coal", yard, 1);
                return;
            }
        }
    }
    std::printf("  no place for a canal and a lock off the river\n");
}

void scene_coast(World& w) {
    u32 a = kNoId, b = kNoId, yard = kNoId;
    const std::vector<std::pair<i32, i32>> ports = find_ports(w.map);
    if (ports.size() < 2) {
        std::printf("  no two ports on this map\n");
        return;
    }
    run(w, cmd::build_quay(ports[0].first, ports[0].second, kEdgeE, 5, -2), "port quay", &a);
    run(w, cmd::build_quay(ports[1].first, ports[1].second, kEdgeE, 6, -2), "second port's quay", &b);
    if (!run(w, cmd::build_shipyard(ports[0].first, ports[0].second + 5, kEdgeE), "shipyard", &yard)) yard_near(w, ports[0].first, ports[0].second, yard);
    if (a == kNoId || b == kNoId || yard == kNoId) return;
    ship_line(w, a, b, "coaster_goods", yard, 2);
    ship_line(w, b, a, "motorbarge_coal", yard, 1);
}

} // namespace

int main(int argc, char** argv) {
    const char* scene = option(argc, argv, "--scene");
    const char* map_path = option(argc, argv, "--map");
    const char* out = option(argc, argv, "--out");
    const char* content_dir = option(argc, argv, "--content");
    const i32 ticks = option(argc, argv, "--ticks") != nullptr ? std::atoi(option(argc, argv, "--ticks")) : 3000;
    if (scene == nullptr || map_path == nullptr || out == nullptr) {
        std::printf("usage: wb_water_scene --scene weir|coast --map <file.wbmap> --out <file.wbsave> [--ticks n] [--year y] [--content dir]\n");
        return 2;
    }
    std::string err, text;
    ContentPtr content = load_content_dir(content_dir != nullptr ? content_dir : "content", &err);
    if (content == nullptr || !read_file(map_path, text)) {
        std::printf("cannot load: %s\n", err.c_str());
        return 1;
    }
    World w;
    if (!map_load_text(w, content, text, &err)) {
        std::printf("map: %s\n", err.c_str());
        return 1;
    }
    w.companies[0].unlimited = true;
    const i32 year = option(argc, argv, "--year") != nullptr ? std::atoi(option(argc, argv, "--year")) : (std::strcmp(scene, "coast") == 0 ? 1950 : w.cal.year);
    if (year != w.cal.year) w.execute(cmd::set_calendar_date(year, w.cal.day_of_year()));
    if (std::strcmp(scene, "weir") == 0) scene_weir(w);
    else if (std::strcmp(scene, "coast") == 0) scene_coast(w);
    else if (std::strcmp(scene, "smoke_canal") == 0 || std::strcmp(scene, "smoke_coast") == 0) {
        // The v0.4 smoke (tools/smoke/v04): a paid network. Canal: the weir scene (a lock in the weir line, a
        // canal with a lock off the river, boats on them) and the pilot's coal barges through the weir lock.
        // Coast: a colliery and a power station placed by the sea, coasters between their quays.
        const bool canal = std::strcmp(scene, "smoke_canal") == 0;
        if (canal) scene_weir(w);
        w.companies[0].unlimited = false;
        w.companies[0].money = 10000000;
        water_pilot::ShipLine sl;
        if (!canal && !water_pilot::place_waterside_pair(w, "colliery", "power_station", 70, 200)) std::printf("could not place a waterside pair\n");
        if (!water_pilot::open_ship_line(w, sl, 2, false, w.content->find_cargo("coal"))) { // coal: the colliery's barges through the weir lock (canal), the placed pair (coast)
            std::printf("no ship line found\n");
            return 1;
        }
        // Run until a boat has been paid (and at least --ticks).
        i64 paid = 0;
        u32 t = 0;
        for (; t < 200000 && (paid == 0 || t < static_cast<u32>(ticks)); ++t) {
            w.step();
            for (const Event& e : w.events)
                if (e.type == EventType::CargoDelivered && e.mode == kModeWater) paid += e.value;
            w.events.clear();
        }
        std::printf("paid %lld after %u ticks\n", static_cast<long long>(paid), t);
        if (paid == 0) return 1;
        if (canal) { // then on until a boat comes up to a lock's gates: the save opens just before it locks through
            for (u32 k = 0; k < 40000; ++k) {
                bool at_gate = false;
                for (u32 i = 0; i < w.ships.slot_count() && !at_gate; ++i)
                    at_gate = w.ships.alive_at(i) && w.ships.at(i).lock_wait != kNoId && w.ships.at(i).state != ShipState::InLock;
                if (at_gate) break;
                w.step();
                w.events.clear();
                ++t;
            }
            for (u32 i = 0; i < w.ships.slot_count(); ++i)
                if (w.ships.alive_at(i) && w.ships.at(i).lock_wait != kNoId)
                    std::printf("a boat at the gates of the lock at %d,%d, tick %u\n", w.map.tile_x(w.ships.at(i).lock_wait), w.map.tile_y(w.ships.at(i).lock_wait), t);
        }
        std::vector<u8> bytes;
        w.save_snapshot(bytes);
        if (!write_file(out, bytes.data(), bytes.size())) return 1;
        std::printf("wrote %s (%zu bytes): %u ships, %zu locks, %u lines\n", out, bytes.size(), w.ships.live_count(), w.locks.size(), w.lines.live_count());
        return 0;
    }
    else if (std::strcmp(scene, "pilot") == 0) { // the autopilot's ship line, measured year by year
        water_pilot::ShipLine sl;
        w.companies[0].unlimited = false; // measured with real money: what it costs to build, buy and run
        w.companies[0].money = 10000000;
        const int ships = option(argc, argv, "--ships") != nullptr ? std::atoi(option(argc, argv, "--ships")) : 2;
        if (option(argc, argv, "--place") != nullptr) { // --place colliery,power_station: a waterside pair to measure with
            const std::string what = option(argc, argv, "--place");
            const std::size_t comma = what.find(',');
            if (comma == std::string::npos || !water_pilot::place_waterside_pair(w, what.substr(0, comma).c_str(), what.substr(comma + 1).c_str(), 50, 140)) std::printf("could not place %s\n", what.c_str());
        }
        if (!water_pilot::open_ship_line(w, sl, ships)) {
            std::printf("no ship line found\n");
            return 1;
        }
        const int years = option(argc, argv, "--years") != nullptr ? std::atoi(option(argc, argv, "--years")) : 3;
        i64 income = 0, cost = 0;
        u32 carried = 0;
        for (int y = 0; y < years; ++y) {
            i64 yi = 0, yc = 0;
            u32 yt = 0;
            for (int mth = 0; mth < 12; ++mth) {
                for (int t = 0; t < 3000; ++t) w.step();
                w.events.clear();
                const Line* l = w.lines.get(sl.line);
                yi += l->last_month.income;
                yc += l->last_month.cost;
                yt += l->carried_last[sl.cargo];
            }
            std::printf("  year %d: income %lld, running %lld, %u %s carried\n", y + 1, static_cast<long long>(yi), static_cast<long long>(yc), yt,
                        w.content->cargo[static_cast<std::size_t>(sl.cargo)].unit.c_str());
            income += yi;
            cost += yc;
            carried += yt;
        }
        std::printf("pilot: built for %lld; %d years: income %lld, running %lld, net %lld a year, %u carried\n", static_cast<long long>(sl.cost), years,
                    static_cast<long long>(income), static_cast<long long>(cost), static_cast<long long>((income - cost) / max_of(years, 1)), carried);
    }
    else {
        std::printf("unknown scene %s\n", scene);
        return 2;
    }
    u32 arrivals = 0, cycles = 0;
    for (i32 t = 0; t < ticks; ++t) {
        w.step();
        for (const Event& e : w.events) {
            arrivals += e.type == EventType::ShipArrived ? 1u : 0u;
            cycles += e.type == EventType::LockCycle && e.b == static_cast<u32>(LockPhase::Closing) ? 1u : 0u;
        }
        w.events.clear();
    }
    std::printf("%u calls at quays, %u lock cycles\n", arrivals, cycles);
    for (u32 i = 0; i < w.ships.slot_count(); ++i)
        if (w.ships.alive_at(i))
            std::printf("  ship %u: %s, state %d, reason %d, %lld m sailed\n", w.ships.id_at(i), w.content->vehicles[w.ships.at(i).vehicles[0]].id.c_str(), static_cast<int>(w.ships.at(i).state),
                        static_cast<int>(w.ships.at(i).reason), static_cast<long long>(w.ships.at(i).odometer_mm / 1000));
    u32 under_way = 0;
    for (u32 i = 0; i < w.ships.slot_count(); ++i)
        if (w.ships.alive_at(i) && w.ships.at(i).state != ShipState::InDepot) ++under_way;
    std::printf("%u ships, %u out of the yard, %zu locks, tick %u\n", w.ships.live_count(), under_way, w.locks.size(), w.tick);
    std::vector<u8> bytes;
    w.save_snapshot(bytes);
    if (!write_file(out, bytes.data(), bytes.size())) return 1;
    std::printf("wrote %s (%zu bytes)\n", out, bytes.size());
    return 0;
}
