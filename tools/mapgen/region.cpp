// region: the region generator from the command line (docs/core/api.md 23.1, docs/core/region.md).
// The generator itself is in the core (wb/region.h: generate_region), which the game runs too.
//
//   region --seed 3 --size 4096 --year 1930 --out <name>.wbsave [--preview p.ppm --scale 4] [--content content]
//   region ... --play           and play it: two airports, a line, a game year
//
// The map is written as a compressed state (Sim::load_state).
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <map>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#include <psapi.h>
#pragma comment(lib, "psapi.lib")
#endif

#include "wb/api.h"
#include "wb/command.h"
#include "wb/mapfile.h"
#include "wb/region.h"
#include "wb/water.h"
#include "wb/road.h"
#include "wb/text.h"
#include "wb/world.h"

using namespace wb;

namespace {

double since(std::chrono::steady_clock::time_point t0) { return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); }
double rss_mb() {
    FILE* f = std::fopen("/proc/self/statm", "r");
    if (f == nullptr) return 0;
    long pages = 0, resident = 0;
    const int n = std::fscanf(f, "%ld %ld", &pages, &resident);
    std::fclose(f);
    return n == 2 ? static_cast<double>(resident) * 4096.0 / 1048576.0 : 0;
}
double peak_mb() {
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS pmc{};
    if (GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof pmc)) return static_cast<double>(pmc.PeakWorkingSetSize) / 1048576.0;
    return 0;
#endif
    FILE* f = std::fopen("/proc/self/status", "r");
    if (f == nullptr) return 0;
    char line[256];
    double v = 0;
    while (std::fgets(line, sizeof line, f) != nullptr)
        if (std::strncmp(line, "VmHWM:", 6) == 0) v = std::atof(line + 6) / 1024.0;
    std::fclose(f);
    return v;
}

// A picture, north up: one pixel for every `scale` tiles; the ground in colours near the game's,
// shaded by the slope (light from the north-west), roads, buildings, and at scale 1 the hedges.
bool g_relief = false;
bool write_preview(const World& w, const char* path, int scale, int wx = 0, int wy = 0, int wsize = 0) {
    const Map& m = w.map;
    const int N = wsize > 0 ? wsize : m.width();
    const int W = N / scale;
    std::vector<u8> img(static_cast<std::size_t>(W) * static_cast<std::size_t>(W) * 3);
    const auto colour = [&](const Tile& t, int& cr, int& cg, int& cb) {
        cr = 118; cg = 146; cb = 84;
        switch (static_cast<Ground>(t.ground)) {
        case Ground::Water: cr = 52; cg = 86; cb = 120; break;
        case Ground::ForestFloor: cr = 40; cg = 66; cb = 38; break;
        case Ground::FieldCereal: cr = 196; cg = 176; cb = 104; break;
        case Ground::FieldRapeseed: cr = 214; cg = 202; cb = 60; break;
        case Ground::FieldRoots: cr = 96; cg = 132; cb = 64; break;
        case Ground::FieldPloughed: cr = 122; cg = 94; cb = 66; break;
        case Ground::Pasture: cr = 96; cg = 142; cb = 70; break;
        case Ground::Meadow: cr = 132; cg = 156; cb = 86; break;
        case Ground::Sand: cr = 214; cg = 202; cb = 162; break;
        case Ground::Gravel: cr = 150; cg = 146; cb = 136; break;
        case Ground::Heath: cr = 118; cg = 96; cb = 96; break;
        case Ground::Marsh: cr = 104; cg = 128; cb = 96; break;
        case Ground::SaltMarsh: cr = 132; cg = 136; cb = 108; break;
        case Ground::Shingle: cr = 172; cg = 168; cb = 158; break;
        case Ground::Scrub: cr = 92; cg = 110; cb = 62; break;
        case Ground::Orchard: cr = 104; cg = 140; cb = 76; break;
        case Ground::Allotment: cr = 120; cg = 128; cb = 80; break;
        case Ground::Park: cr = 110; cg = 160; cb = 90; break;
        case Ground::FieldMaize: cr = 84; cg = 120; cb = 74; break;
        case Ground::FieldFlax: cr = 120; cg = 150; cb = 170; break;
        case Ground::FieldBulbs: cr = 200; cg = 90; cb = 110; break;
        case Ground::FieldPotato: cr = 108; cg = 140; cb = 80; break;
        default: break;
        }
        if (ground_is_field(t.ground)) { // per-field tone
            const int tone = (t.ground_var >> 4) - 8;
            cr += tone * 2; cg += tone * 2; cb += tone;
        }
        if (t.forest_density > 0 && t.ground != static_cast<u8>(Ground::ForestFloor)) { cr = (cr + 46) / 2; cg = (cg + 74) / 2; cb = (cb + 40) / 2; }
    };
    for (int py = 0; py < W; ++py)
        for (int px = 0; px < W; ++px) {
            int r = 0, gg = 0, b = 0, n = 0;
            bool road = false, house = false, hedge = false, motorway = false;
            for (int j = 0; j < scale; ++j)
                for (int i = 0; i < scale; ++i) {
                    const i32 x = wx + px * scale + i, y = wy + (W - 1 - py) * scale + j;
                    if (!m.has_tile(x, y) || !m.has_tile(x + 1, y + 1)) continue;
                    const Tile& t = m.tile(x, y);
                    int cr, cg, cb;
                    colour(t, cr, cg, cb);
                    if (g_relief) { cr = t.ground == static_cast<u8>(Ground::Water) ? 60 : 150; cg = t.ground == static_cast<u8>(Ground::Water) ? 90 : 150; cb = t.ground == static_cast<u8>(Ground::Water) ? 130 : 150; }
                    if (t.ground != static_cast<u8>(Ground::Water)) {
                        // Hill shading: the slope towards the light (north-west) brightens, away darkens.
                        const i32 dzx = m.corner(x + 1, y) + m.corner(x + 1, y + 1) - m.corner(x, y) - m.corner(x, y + 1);
                        const i32 dzy = m.corner(x, y + 1) + m.corner(x + 1, y + 1) - m.corner(x, y) - m.corner(x + 1, y);
                        const int s = std::clamp((-dzx + dzy) * (g_relief ? 14 : 9), -90, 90);
                        const int hh = m.corner(x, y);
                        cr = std::clamp(cr + s + hh / 2, 0, 255); cg = std::clamp(cg + s + hh / 2, 0, 255); cb = std::clamp(cb + s + hh / 3, 0, 255);
                    }
                    r += cr; gg += cg; b += cb; ++n;
                    road = road || t.road != 0;
                    motorway = motorway || road_class(t.road) == kRoadMotorway;
                    house = house || (t.flags & kTileBlocked) != 0;
                    hedge = hedge || t.hedge != 0;
                }
            u8* p = &img[(static_cast<std::size_t>(py) * static_cast<std::size_t>(W) + static_cast<std::size_t>(px)) * 3];
            if (motorway) { p[0] = 250; p[1] = 140; p[2] = 30; }
            else if (house && !g_relief) { p[0] = 160; p[1] = 70; p[2] = 56; }
            else if (road && !g_relief) { p[0] = 232; p[1] = 226; p[2] = 214; }
            else if (hedge && scale <= 2) { p[0] = static_cast<u8>(r / max_of(n, 1) / 2); p[1] = static_cast<u8>(gg / max_of(n, 1) / 2 + 10); p[2] = static_cast<u8>(b / max_of(n, 1) / 2); }
            else { p[0] = static_cast<u8>(r / max_of(n, 1)); p[1] = static_cast<u8>(gg / max_of(n, 1)); p[2] = static_cast<u8>(b / max_of(n, 1)); }
        }
    FILE* f = std::fopen(path, "wb");
    if (f == nullptr) return false;
    std::fprintf(f, "P6\n%d %d\n255\n", W, W);
    std::fwrite(img.data(), 1, img.size(), f);
    std::fclose(f);
    return true;
}

// ---- Playing it: two airports near distant cities, a line, aircraft, a game year ----------
// The first airport site of `layout` within reach of (cx, cy) that a plan accepts.
bool airport_site(Sim& sim, i32 layout, i32 cx, i32 cy, i32& ox, i32& oy, i32& orot) {
    const World& w = sim.world();
    const AirportLayout& l = w.content->airports[static_cast<std::size_t>(layout)];
    i64 best = -1;
    for (i32 r = 20; r <= 320; r += 12)
        for (i32 k = 0; k < 16; ++k)
            for (i32 rot = 0; rot < 4; ++rot) {
                i32 fw, fh;
                airport_extent(l, rot, fw, fh);
                const i64 ang = k * 4096 + rot * 1024;
                const i32 x = cx + static_cast<i32>(r * isin_q14(static_cast<Angle>(ang)) / 16384) - fw / 2;
                const i32 y = cy + static_cast<i32>(r * icos_q14(static_cast<Angle>(ang)) / 16384) - fh / 2;
                const Plan p = sim.plan(cmd::build_airport(x, y, rot, layout, -2));
                if (p.ok() && p.info[1] > best) { // the most people in reach
                    best = p.info[1];
                    ox = x;
                    oy = y;
                    orot = rot;
                }
            }
    return best >= 0;
}

int play(const ContentPtr& content, const std::vector<u8>& bytes, const RegionReport& g, const std::string& save_at_first_fare, const std::string& want_plane, const std::string& want_layout) {
    const double rss0 = rss_mb();
    auto t0 = std::chrono::steady_clock::now();
    Sim sim(content);
    std::string err;
    if (!sim.load_state(bytes.data(), bytes.size(), &err)) {
        std::fprintf(stderr, "cannot load the region: %s\n", err.c_str());
        return 1;
    }
    std::printf("play: loaded in %.2f s; the process holds %.0f MB (the Sim: world and snapshot, %.0f MB more than before)\n", since(t0), rss_mb(), rss_mb() - rss0);
    World& w = sim.world();
    // The two places furthest apart among the cities and market towns.
    int a = -1, b = -1;
    i64 best = -1;
    for (std::size_t i = 0; i < g.places.size(); ++i)
        for (std::size_t j = i + 1; j < g.places.size(); ++j) {
            const RegionPlace& p = g.places[i];
            const RegionPlace& q = g.places[j];
            if (p.rank > 1 || q.rank > 1) continue;
            const i64 d = static_cast<i64>(p.x - q.x) * (p.x - q.x) + static_cast<i64>(p.y - q.y) * (p.y - q.y);
            if (p.rank + q.rank <= 1 && d > best) { // a city and a city or a town
                best = d;
                a = static_cast<int>(i);
                b = static_cast<int>(j);
            }
        }
    if (a < 0) return 1;
    w.companies[0].money = 2000000;
    const i32 layout = w.content->find_airport(!want_layout.empty() ? want_layout.c_str() : (w.cal.year >= 1932 ? "airport_1930" : "airfield"));
    const std::string plane_id = !want_plane.empty() ? want_plane : (w.cal.year >= 1933 ? "aircraft_1934_twin_a" : "aircraft_1922_biplane_a");
    const char* plane = plane_id.c_str();
    u32 st[2] = {kNoId, kNoId};
    for (int k = 0; k < 2; ++k) {
        const RegionPlace& p = g.places[static_cast<std::size_t>(k == 0 ? a : b)];
        i32 x, y, rot;
        t0 = std::chrono::steady_clock::now();
        if (!airport_site(sim, layout, p.x, p.y, x, y, rot)) {
            std::printf("  no airport site near %s\n", p.name.c_str());
            return 1;
        }
        const Plan plan = sim.plan(cmd::build_airport(x, y, rot, layout, -2));
        const CmdResult r = w.execute(cmd::build_airport(x, y, rot, layout, -2));
        st[k] = r.id;
        {
            i32 fw, fh;
            airport_extent(w.content->airports[static_cast<std::size_t>(layout)], rot, fw, fh);
            std::printf("  camera: %d %d 700 (the middle of %s's airport)\n", x + fw / 2, y + fh / 2, p.name.c_str());
        }
        std::printf("  airport for %s at (%d, %d) rot %d: %s, cost %lld (earthworks %lld), %lld houses and %lld people in reach; sited in %.2f s\n", p.name.c_str(), x, y, rot,
                    r.ok() ? "built" : err_text(r.err), static_cast<long long>(plan.cost), static_cast<long long>(plan.cost_earth), static_cast<long long>(plan.info[0]),
                    static_cast<long long>(plan.info[1]), since(t0));
        if (!r.ok()) return 1;
    }
    const u32 line = w.execute(cmd::create_line()).id;
    w.execute(cmd::line_add_stop(line, st[0], 0, 0));
    w.execute(cmd::line_add_stop(line, st[1], 0, 0));
    w.execute(cmd::line_set_consist(line, {w.content->find_vehicle(plane)}));
    const i64 dx = static_cast<i64>(g.places[static_cast<std::size_t>(a)].x - g.places[static_cast<std::size_t>(b)].x) * 8, dy = static_cast<i64>(g.places[static_cast<std::size_t>(a)].y - g.places[static_cast<std::size_t>(b)].y) * 8;
    for (int k = 0; k < 4; ++k) {
        const CmdResult r = w.execute(cmd::buy_aircraft(line, st[k % 2]));
        if (!r.ok()) std::printf("  buy: %s\n", err_text(r.err));
    }
    const i64 money0 = w.companies[0].money;
    std::printf("  a line of %.1f km, four %s, money %lld\n", static_cast<double>(isqrt64(dx * dx + dy * dy)) / 1000.0, plane, static_cast<long long>(money0));
    // A game year at normal pace, snapshots published every tick as the game does.
    int takeoffs = 0, landings = 0, holds = 0;
    i64 income = 0, fees = 0;
    double worst = 0;
    t0 = std::chrono::steady_clock::now();
    const int ticks = 36000;
    std::vector<Event> ev;
    u64 phase_ticks[static_cast<int>(AirPhase::Count)] = {};
    int slow = 0;
    for (int t = 0; t < ticks; ++t) {
        const auto ts = std::chrono::steady_clock::now();
        sim.step(1);
        const double dt = since(ts);
        worst = std::max(worst, dt);
        if (dt > 0.010 && slow++ < 12) std::printf("    slow tick %d: %.1f ms\n", t, dt * 1000.0);
        for (u32 i = 0; i < w.aircraft.slot_count(); ++i)
            if (w.aircraft.alive_at(i)) ++phase_ticks[static_cast<int>(w.aircraft.at(i).phase)];
        sim.drain_events(ev);
        for (const Event& e : ev) {
            if (e.type == EventType::AircraftTookOff) ++takeoffs;
            if (e.type == EventType::AircraftLanded) ++landings;
            if (e.type == EventType::AircraftHolding) ++holds;
            if (e.type == EventType::AircraftLandingFee) fees += e.value;
            if (e.type == EventType::CargoDelivered && e.mode == kModeAir) income += e.value;
        }
        ev.clear();
        // The smoke's save (tools/smoke/v04/two_airports.sh): once a fare has been paid, with the
        // others still flying, write it and stop.
        if (!save_at_first_fare.empty() && income > 0) {
            std::vector<u8> out;
            sim.save_state(out);
            const bool wrote = write_file(save_at_first_fare.c_str(), out.data(), out.size());
            int flying = 0;
            for (u32 i = 0; i < w.aircraft.slot_count(); ++i)
                if (w.aircraft.alive_at(i) && w.aircraft.at(i).airport == kNoId) ++flying;
            std::printf("  saved %s at tick %d (%.1f MB): fares %lld so far, %d aircraft in the air\n", save_at_first_fare.c_str(), t, static_cast<double>(out.size()) / 1048576.0,
                        static_cast<long long>(income), flying);
            return wrote ? 0 : 1;
        }
    }
    const double run = since(t0);
    std::printf("  a game year: %d take-offs, %d landings, %d holds; fares %lld, landing fees %lld; money %lld -> %lld\n", takeoffs, landings, holds, static_cast<long long>(income),
                static_cast<long long>(fees), static_cast<long long>(money0), static_cast<long long>(w.companies[0].money));
    {
        static const char* names[] = {"InHangar", "AtStand", "TaxiOut", "HoldShort", "TakeoffRoll", "Climb", "Cruise", "Descent", "Holding", "Approach", "Landing", "TaxiIn"};
        u64 all = 0;
        for (const u64 v : phase_ticks) all += v;
        std::printf("  time by phase:");
        for (int k = 0; k < static_cast<int>(AirPhase::Count); ++k)
            if (phase_ticks[k] > 0) std::printf(" %s %.0f%%", names[k], 100.0 * static_cast<double>(phase_ticks[k]) / static_cast<double>(std::max<u64>(all, 1)));
        std::printf("\n");
    }
    std::printf("  ticks: %.3f ms on average, %.1f ms the worst, with %u towns (%u people) growing; %.0f MB resident\n", run * 1000.0 / ticks, worst * 1000.0, w.towns.live_count(),
                [&] { u32 n = 0; for (u32 i = 0; i < w.towns.slot_count(); ++i) if (w.towns.alive_at(i)) n += w.towns.at(i).population; return n; }(), rss_mb() - rss0);
    std::vector<u8> save;
    t0 = std::chrono::steady_clock::now();
    sim.save_state(save);
    std::printf("  save: %.1f MB in %.1f s\n", static_cast<double>(save.size()) / 1048576.0, since(t0));
    Sim back(content);
    t0 = std::chrono::steady_clock::now();
    const bool ok = back.load_state(save.data(), save.size(), &err);
    std::printf("  load: %s in %.1f s; state hash %s\n", ok ? "ok" : err.c_str(), since(t0), ok && back.state_hash() == sim.state_hash() ? "equal" : "DIFFERS");
    return ok && landings > 0 && income > 0 ? 0 : 1;
}

} // namespace

int main(int argc, char** argv) {
    std::string content_dir = "content", out, preview;
    bool do_play = false;
    std::string play_save, play_plane, play_layout, wbmap;
    RegionParams prm;
    int scale = 4;
    int win_x = 0, win_y = 0, win_size = 0;
    for (int i = 1; i + 1 < argc; ++i) {
        if (std::strcmp(argv[i], "--content") == 0) content_dir = argv[i + 1];
        if (std::strcmp(argv[i], "--seed") == 0) prm.seed = static_cast<u64>(std::atoll(argv[i + 1]));
        if (std::strcmp(argv[i], "--size") == 0) prm.size = std::atoi(argv[i + 1]);
        if (std::strcmp(argv[i], "--year") == 0) prm.year = std::atoi(argv[i + 1]);
        if (std::strcmp(argv[i], "--out") == 0) out = argv[i + 1];
        if (std::strcmp(argv[i], "--preview") == 0) preview = argv[i + 1];
        if (std::strcmp(argv[i], "--scale") == 0) scale = std::max(1, std::atoi(argv[i + 1]));
        if (std::strcmp(argv[i], "--play-save") == 0) play_save = argv[i + 1];
        if (std::strcmp(argv[i], "--play-plane") == 0) play_plane = argv[i + 1];
        if (std::strcmp(argv[i], "--play-layout") == 0) play_layout = argv[i + 1];
        if (std::strcmp(argv[i], "--hedges") == 0) prm.hedge_share = std::clamp(std::atoi(argv[i + 1]), 0, 100);
        if (std::strcmp(argv[i], "--wbmap") == 0) wbmap = argv[i + 1];
        if (std::strcmp(argv[i], "--window") == 0 && i + 3 < argc) { // --window x y size: a scale-1 picture of that square of tiles
            win_x = std::atoi(argv[i + 1]);
            win_y = std::atoi(argv[i + 2]);
            win_size = std::atoi(argv[i + 3]);
        }
    }
    for (int i = 1; i < argc; ++i)
        if (std::strcmp(argv[i], "--kinks") == 0) prm.road_curves = false;
    for (int i = 1; i < argc; ++i)
        if (std::strcmp(argv[i], "--relief") == 0) g_relief = true;
    for (int i = 1; i < argc; ++i)
        if (std::strcmp(argv[i], "--play") == 0 || std::strcmp(argv[i], "--play-save") == 0) do_play = true;
    std::string err;
    const ContentPtr content = load_content_dir(content_dir.c_str(), &err);
    if (content == nullptr) {
        std::fprintf(stderr, "%s\n", err.c_str());
        return 1;
    }
    const double rss0 = rss_mb();
    const auto t0 = std::chrono::steady_clock::now();
    World w;
    RegionReport rep;
    struct Timer {
        std::chrono::steady_clock::time_point t0;
        std::vector<std::pair<std::string, double>> times;
        World* w;
        bool hashes;
    } timer{std::chrono::steady_clock::now(), {}, &w, false};
    for (int i = 1; i < argc; ++i)
        if (std::strcmp(argv[i], "--stagehash") == 0) timer.hashes = true;
    rep.ctx = &timer;
    rep.stage_done = [](void* ctx, u32, const char* name) {
        Timer& t = *static_cast<Timer*>(ctx);
        if (t.hashes) std::printf("  stage %-24s hash %016llx  rss %.0f MB peak %.0f MB\n", name, static_cast<unsigned long long>(t.w->hash()), rss_mb(), peak_mb());
        t.times.emplace_back(name, since(t.t0));
        t.t0 = std::chrono::steady_clock::now();
    };
    const bool ok = generate_region(prm, content, w, nullptr, &err, &rep);
    const double gen_s = since(t0);
    std::printf("region seed=%llu size=%d name=\"%s\" year=%d towns=%u objects=%u industries=%u: %s in %.1f s, %.0f MB resident, peak %.0f MB\n", static_cast<unsigned long long>(prm.seed), prm.size,
                w.map.name.c_str(), prm.year, w.towns.live_count(), w.map.objects.live_count(), w.industries.live_count(), ok ? "made" : "FAILED", gen_s, rss_mb() - rss0, peak_mb());
    if (!ok) std::fprintf(stderr, "%s\n", err.c_str());
    for (const auto& t : timer.times) std::printf("  %-22s %6.2f s\n", t.first.c_str(), t.second);
    for (const std::string& l : rep.log) std::printf("  %s\n", l.c_str());
    bool all_places = false;
    for (int i = 1; i < argc; ++i) all_places = all_places || std::strcmp(argv[i], "--places") == 0;
    for (const RegionPlace& p : rep.places)
        if (p.rank <= 1 || all_places) {
            const Town* t = w.towns.get(p.town);
            std::printf("  %s %s at (%d, %d): %u people\n", p.rank == 0 ? "city" : p.rank == 1 ? "town" : p.rank == 2 ? "village" : "hamlet", p.name.c_str(), p.x, p.y, t != nullptr ? t->population : 0u);
        }
    // --trees: tiles with trees (tile forest), by the ground under them, and their density summed (the draw's cost).
    for (int i = 1; i < argc; ++i)
        if (std::strcmp(argv[i], "--trees") == 0) {
            std::map<int, std::pair<long long, long long>> by;
            long long n = 0, dsum = 0;
            for (u32 t = 0; t < w.map.tile_count(); ++t) {
                const Tile& tl = w.map.tile_at(t);
                if (tl.forest_density == 0) continue;
                ++n;
                dsum += tl.forest_density;
                by[tl.ground].first += 1;
                by[tl.ground].second += tl.forest_density;
            }
            std::printf("  trees: %lld tiles, density sum %lld (%.1f M)\n", n, dsum, static_cast<double>(dsum) / 1e6);
            for (const auto& [gr, v] : by) std::printf("    ground %2d: %lld tiles, density %lld\n", gr, v.first, v.second);
        }
    // --count id,id,...: how many of each object type stand on the new map.
    for (int i = 1; i + 1 < argc; ++i)
        if (std::strcmp(argv[i], "--count") == 0) {
            std::string list = argv[i + 1];
            std::printf("  count:");
            std::size_t at = 0;
            while (at <= list.size()) {
                const std::size_t comma = list.find(',', at);
                const std::string id = list.substr(at, comma == std::string::npos ? std::string::npos : comma - at);
                int n = 0;
                const int ty = content->find_object(id);
                for (u32 k = 0; k < w.map.objects.slot_count() && ty >= 0; ++k)
                    if (w.map.objects.alive_at(k) && w.map.objects.at(k).type == ty) ++n;
                std::printf(" %s %d", id.c_str(), n);
                if (comma == std::string::npos) break;
                at = comma + 1;
            }
            std::printf("\n");
        }
    // --harbours: a sea-going ship (water_class Sea, a ferry's 3 m) can lie at a quay at the port city and at one more
    // place, and get from each to the open sea (the map's east edge) through such water. Fails (exit 1) otherwise.
    for (int i = 1; i < argc; ++i)
        if (std::strcmp(argv[i], "--harbours") == 0) {
            const Map& m = w.map;
            const i32 N = m.width();
            // The sea a ferry can sail, from the east edge.
            std::vector<u8> open(static_cast<std::size_t>(N) * static_cast<std::size_t>(N), 0);
            std::vector<u32> q;
            for (i32 y = 0; y < N; ++y)
                if (water_class(m, N - 1, y) == kWaterSea) {
                    open[static_cast<std::size_t>(y) * N + (N - 1)] = 1;
                    q.push_back(static_cast<u32>(y * N + N - 1));
                }
            for (std::size_t k = 0; k < q.size(); ++k) {
                const i32 x = static_cast<i32>(q[k] % N), y = static_cast<i32>(q[k] / N);
                for (int e = 0; e < 4; ++e) {
                    const i32 nx = x + kEdgeDx[e], ny = y + kEdgeDy[e];
                    if (nx < 0 || ny < 0 || nx >= N || ny >= N || open[static_cast<std::size_t>(ny) * N + nx] != 0 || water_class(m, nx, ny) != kWaterSea) continue;
                    open[static_cast<std::size_t>(ny) * N + nx] = 1;
                    q.push_back(static_cast<u32>(ny * N + nx));
                }
            }
            // A quay front: a dry tile at most 3 m over the water beside such water; which places have one near.
            int with = 0;
            bool port_ok = false;
            for (const RegionPlace& p : rep.places) {
                if (p.rank > 2) continue;
                bool has = false;
                const Town* tw = w.towns.get(p.town);
                const i32 r = (tw != nullptr ? 0 : 0) + 160;
                for (i32 y = std::max(1, p.y - r); y <= std::min(N - 2, p.y + r) && !has; ++y)
                    for (i32 x = std::max(1, p.x - r); x <= std::min(N - 2, p.x + r) && !has; ++x) {
                        if (is_water(m.tile(x, y))) continue;
                        for (int e = 0; e < 4 && !has; ++e) {
                            const i32 nx = x + kEdgeDx[e], ny = y + kEdgeDy[e];
                            if (open[static_cast<std::size_t>(ny) * N + nx] == 0) continue;
                            if (m.tile_high(x, y) - m.tile(nx, ny).water_level <= kQuayMaxHeight) has = true;
                        }
                    }
                if (has) ++with;
                if (has && p.kind == kPlacePort) port_ok = true;
            }
            std::printf("  harbours: %d places with a quay front on ferry-deep water joined to the open sea; the port city %s\n", with, port_ok ? "has one" : "HAS NONE");
            if (!port_ok || with < 2) return 1;
        }
    // --tall: the skyline: buildings of class 4, 5 and 6 and up (offices, flats, towers), and the five most common.
    for (int i = 1; i < argc; ++i)
        if (std::strcmp(argv[i], "--tall") == 0) {
            int c4 = 0, c5 = 0, c6 = 0;
            std::map<std::string, int> by;
            for (u32 k = 0; k < w.map.objects.slot_count(); ++k) {
                if (!w.map.objects.alive_at(k)) continue;
                const ObjectType& ot = content->objects[w.map.objects.at(k).type];
                if (ot.height_class < 4 || ot.population == 0) continue;
                (ot.height_class >= 6 ? c6 : ot.height_class == 5 ? c5 : c4)++;
                ++by[ot.id];
            }
            std::printf("  tall: class 4 %d, class 5 %d, class 6+ %d:", c4, c5, c6);
            for (const auto& [id, c] : by) std::printf(" %s %d", id.c_str(), c);
            std::printf("\n");
        }
    // --eras: every building on the new map stands in its years (none before its first year); the types that do not.
    for (int i = 1; i < argc; ++i)
        if (std::strcmp(argv[i], "--eras") == 0) {
            std::map<std::string, int> early;
            int n = 0;
            for (u32 k = 0; k < w.map.objects.slot_count(); ++k) {
                if (!w.map.objects.alive_at(k)) continue;
                const ObjectType& ot = content->objects[w.map.objects.at(k).type];
                if (ot.height_class == 0 || ot.year_from == 0 || ot.year_from <= prm.year) continue;
                ++early[ot.id];
                ++n;
            }
            std::printf("  eras: %d buildings before their first year\n", n);
            for (const auto& [id, c] : early) {
                const ObjectType* ot = nullptr;
                for (const ObjectType& o : content->objects) if (o.id == id) ot = &o;
                std::printf("    %-28s %5d  (from %d)\n", id.c_str(), c, ot != nullptr ? ot->year_from : 0);
            }
            if (n > 0) return 1;
        }
    // --twice: the same seed and year make the same world (determinism); prints both hashes.
    for (int i = 1; i < argc; ++i)
        if (std::strcmp(argv[i], "--twice") == 0) {
            World w2;
            std::string err2;
            const bool ok2 = generate_region(prm, content, w2, nullptr, &err2, nullptr);
            const u64 h1 = w.hash(), h2 = w2.hash();
            std::printf("  twice: %s (%016llx, %016llx)\n", ok2 && h1 == h2 ? "the same world" : "DIFFERENT", static_cast<unsigned long long>(h1), static_cast<unsigned long long>(h2));
            if (!ok2 || h1 != h2) return 1;
        }
    // --stats: the land's covers, per cent of all land and of the farmland (fields, pasture, meadow).
    for (int i = 1; i < argc; ++i)
        if (std::strcmp(argv[i], "--stats") == 0) {
            std::vector<i64> n(static_cast<std::size_t>(Ground::Count), 0);
            i64 land = 0, farm = 0;
            for (u32 t = 0; t < w.map.tile_count(); ++t) {
                const u8 g = w.map.tile_at(t).ground;
                if (g >= static_cast<u8>(Ground::Count) || g == static_cast<u8>(Ground::Water)) continue;
                ++n[g];
                ++land;
                if (ground_is_field(g) || g == static_cast<u8>(Ground::Pasture) || g == static_cast<u8>(Ground::Meadow)) ++farm;
            }
            std::printf("  covers (%% of land / %% of farmland):");
            for (int g = 0; g < static_cast<int>(Ground::Count); ++g) {
                if (n[static_cast<std::size_t>(g)] == 0) continue;
                const bool fa = ground_is_field(static_cast<u8>(g)) || g == static_cast<int>(Ground::Pasture) || g == static_cast<int>(Ground::Meadow);
                std::printf(" %s %.1f", ground_name(static_cast<Ground>(g)), 100.0 * static_cast<double>(n[static_cast<std::size_t>(g)]) / static_cast<double>(std::max<i64>(land, 1)));
                if (fa) std::printf("/%.1f", 100.0 * static_cast<double>(n[static_cast<std::size_t>(g)]) / static_cast<double>(std::max<i64>(farm, 1)));
            }
            std::printf("\n");
        }
    if (!preview.empty() && !write_preview(w, preview.c_str(), win_size > 0 ? 1 : scale, win_x, win_y, win_size)) std::fprintf(stderr, "cannot write %s\n", preview.c_str());
    if (!out.empty()) {
        std::vector<u8> bytes;
        const auto ts = std::chrono::steady_clock::now();
        w.save_snapshot(bytes);
        if (!write_file(out.c_str(), bytes.data(), bytes.size())) {
            std::fprintf(stderr, "cannot write %s\n", out.c_str());
            return 1;
        }
        std::printf("  saved %s: %.1f MB in %.1f s\n", out.c_str(), static_cast<double>(bytes.size()) / 1048576.0, since(ts));
        // It loads as the game loads it (Sim::load_state), to the same state.
        Sim back(content);
        std::string lerr;
        const auto tl = std::chrono::steady_clock::now();
        const bool lok = back.load_state(bytes.data(), bytes.size(), &lerr);
        std::printf("  loads: %s (%.1f s)\n", lok ? "yes" : lerr.c_str(), since(tl));
        if (!lok) return 1;
    }
    if (!wbmap.empty()) {
        std::string text;
        map_save_text(w, text);
        if (!write_file(wbmap.c_str(), text.data(), text.size())) return 1;
    }
    if (do_play) {
        std::vector<u8> bytes;
        w.save_snapshot(bytes);
        w = World(); // free the generator's world before the game's
        return play(content, bytes, rep, play_save, play_plane, play_layout);
    }
    return ok ? 0 : 1;
}
