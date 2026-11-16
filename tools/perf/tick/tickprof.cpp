// What a simulation tick costs on a big map, by part (perf-cpu; build-core since 15 November: CPU cycles of this
// thread, not wall time, so a busy the build PC does not inflate it; the towns' step by part; the costliest train). Loads a save and steps it as World::step does
// (economy_step's parts, aircraft, trains, road vehicles, ships, the calendar), timing each part; then the same ticks
// through the api's Sim::step (which also publishes the snapshot the game reads). Compiled with the core whole (its
// internal functions are called directly), run on the build PC (tools/perf/saves/tickprof.sh): never on the small machine.
//
//   tickprof <save.wbsave> [ticks=3000]
#define WB_TOWNS_PROBE // towns.cpp: when a town's picture or growth list is made afresh
#include "../../../core/src/wb_core_unity.cpp"

#include <chrono>
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <dbghelp.h>
#include <atomic>
#include <map>
#include <optional>
#include <thread>
#pragma comment(lib, "dbghelp.lib")
#pragma comment(lib, "winmm.lib")
#include <timeapi.h>
#include <cstdio>
#include <cstdlib>
#include <string>

using namespace wb;

namespace {
using Clock = std::chrono::steady_clock;
double g_cycles_per_ms = 1;
u64 cycles_now() {
    ULONG64 c = 0;
    QueryThreadCycleTime(GetCurrentThread(), &c);
    return c;
}
// Cycles of this thread per millisecond: the best of a few short spins (the least interrupted).
void calibrate() {
    double best = 0;
    for (int k = 0; k < 8; ++k) {
        const auto t0 = Clock::now();
        const u64 c0 = cycles_now();
        volatile u64 x = 0;
        while (std::chrono::duration<double, std::milli>(Clock::now() - t0).count() < 20) x = x + 1;
        const double ms = std::chrono::duration<double, std::milli>(Clock::now() - t0).count();
        best = std::max(best, static_cast<double>(cycles_now() - c0) / ms);
    }
    g_cycles_per_ms = best;
}
struct Part {
    const char* name;
    double total = 0, worst = 0;
    u64 n = 0;
    u64 writes = 0; // writing accesses to the map's tiles (Map::write_version moves)
};
const World* g_world = nullptr;
Part parts[] = {{"month close"}, {"stations"}, {"town produce"}, {"industry produce"}, {"town growth plan"}, {"demand"},
                {"towns step"}, {"aircraft"}, {"trains"}, {"road vehicles"}, {"ships"}, {"whole tick"},
                {" towns: month"}, {" towns: sites"}, {" towns: yards"}, {" towns: changed"}, {" towns: take step"}, {" towns: pave/motorway"},
                {"  take: picture"}, {"  take: growth list"}, {"  take: no room, roads"}};
enum { kMonth, kStations, kTownProd, kIndProd, kGrowth, kDemand, kTowns, kAir, kTrains, kRoad, kShips, kWhole,
       kTMonth, kTSites, kTYards, kTChanged, kTStep, kTPave, kTLand, kTGrow, kTRoads };
// A sampling profiler: every millisecond the main thread is stopped and its stack walked; at the end
// each function is credited with the samples it was on the stack for (inclusive) and on top of (self).
struct Sampler {
    HANDLE target = nullptr;
    std::atomic<bool> run{false};
    std::thread th;
    // Fixed buffers, filled while the target is stopped: nothing here may allocate then (the target may
    // hold the heap's lock).
    static constexpr std::size_t kDepth = 40;
    std::vector<DWORD64> frames;
    std::vector<u8> depth;
    std::size_t count = 0;
    std::vector<std::vector<DWORD64>> stacks;
    void start() {
        HANDLE me = GetCurrentThread();
        DuplicateHandle(GetCurrentProcess(), me, GetCurrentProcess(), &target, 0, FALSE, DUPLICATE_SAME_ACCESS);
        frames.assign(400000 * kDepth, 0);
        depth.assign(400000, 0);
        run = true;
        timeBeginPeriod(1); // sleeps of a millisecond, not the default 15.6 ms
        th = std::thread([this] {
            while (run && count < depth.size()) {
                Sleep(1);
                if (SuspendThread(target) == static_cast<DWORD>(-1)) continue;
                CONTEXT ctx{};
                ctx.ContextFlags = CONTEXT_FULL;
                if (GetThreadContext(target, &ctx)) {
                    DWORD64* out = &frames[count * kDepth];
                    std::size_t k = 0;
                    while (k < kDepth && ctx.Rip != 0) {
                        out[k++] = ctx.Rip;
                        DWORD64 base = 0;
                        PRUNTIME_FUNCTION fe = RtlLookupFunctionEntry(ctx.Rip, &base, nullptr);
                        if (fe == nullptr) { // a leaf: its return address is on top of the stack
                            ctx.Rip = *reinterpret_cast<DWORD64*>(ctx.Rsp);
                            ctx.Rsp += 8;
                        } else {
                            void* handler = nullptr;
                            DWORD64 frame = 0;
                            RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, ctx.Rip, fe, &ctx, &handler, &frame, nullptr);
                        }
                    }
                    depth[count++] = static_cast<u8>(k);
                }
                ResumeThread(target);
            }
        });
    }
    void stop_and_report(int top) {
        run = false;
        th.join();
        static bool sym_ready = false;
        if (!sym_ready) {
            SymSetOptions(SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS);
            SymInitialize(GetCurrentProcess(), nullptr, TRUE);
            sym_ready = true;
        }
        for (std::size_t i = 0; i < count; ++i) stacks.emplace_back(frames.begin() + static_cast<std::ptrdiff_t>(i * kDepth), frames.begin() + static_cast<std::ptrdiff_t>(i * kDepth + depth[i]));
        std::map<std::string, std::pair<u32, u32>> fn; // inclusive, self
        std::map<DWORD64, std::string> names;
        const auto name_of = [&](DWORD64 a) -> std::string {
            auto it = names.find(a);
            if (it != names.end()) return it->second;
            char buf[sizeof(SYMBOL_INFO) + 256] = {};
            SYMBOL_INFO* si = reinterpret_cast<SYMBOL_INFO*>(buf);
            si->SizeOfStruct = sizeof(SYMBOL_INFO);
            si->MaxNameLen = 255;
            DWORD64 disp = 0;
            std::string n = SymFromAddr(GetCurrentProcess(), a, &disp, si) ? std::string(si->Name) : std::string("?");
            names[a] = n;
            return n;
        };
        const char* focus = std::getenv("TICKPROF_FOCUS"); // only the stacks through this function
        std::size_t kept = 0;
        for (const auto& st : stacks) {
            if (focus != nullptr) {
                bool through = false;
                for (const DWORD64 a : st) through = through || name_of(a).find(focus) != std::string::npos;
                if (!through) continue;
            }
            ++kept;
            std::vector<std::string> seen;
            for (std::size_t k = 0; k < st.size(); ++k) {
                const std::string n = name_of(st[k]);
                if (k == 0) fn[n].second++;
                if (std::find(seen.begin(), seen.end(), n) != seen.end()) continue;
                seen.push_back(n);
                fn[n].first++;
            }
        }
        std::vector<std::pair<u32, std::string>> order;
        for (const auto& [n, c] : fn) order.push_back({c.first, n});
        std::sort(order.rbegin(), order.rend());
        std::printf("sampled %zu stacks (%zu kept): inclusive %% / self %% by function\n", stacks.size(), kept);
        for (int k = 0; k < top && k < static_cast<int>(order.size()); ++k)
            std::printf("  %5.1f%% %5.1f%%  %s\n", 100.0 * order[k].first / std::max<std::size_t>(kept, 1), 100.0 * fn[order[k].second].second / std::max<std::size_t>(kept, 1), order[k].second.c_str());
    }
};

// publish_locked by part (api_impl::publish_probe).
const char* kPubNames[7] = {"map picture", "header", "stations", "slow lists, water", "trains", "road vehicles", "air"};
u64 g_pub_at = 0;
double g_pub_total[7] = {}, g_pub_worst[7] = {};
u32 g_pub_n = 0;
void pub_probe(int part) {
    const u64 now = cycles_now();
    if (part > 0 && part <= 7) {
        const double ms = static_cast<double>(now - g_pub_at) / g_cycles_per_ms;
        g_pub_total[part - 1] += ms;
        g_pub_worst[part - 1] = std::max(g_pub_worst[part - 1], ms);
    }
    if (part == 7) ++g_pub_n;
    g_pub_at = cycles_now();
}

// The parts of the slowest ticks.
constexpr int kNParts = 21;
double g_cur[kNParts] = {};
struct SlowTick {
    u32 tick;
    double ms;
    double part[kNParts];
};
std::vector<SlowTick> g_slow;

u32 g_worst_train = 0;
double g_worst_train_ms = 0;
u32 g_ticks_over5 = 0;
struct Timer {
    Part& p;
    u64 c0 = cycles_now();
    u64 v0 = g_world != nullptr ? g_world->map.write_version() : 0;
    explicit Timer(Part& part) : p(part) {}
    double ms() const { return static_cast<double>(cycles_now() - c0) / g_cycles_per_ms; }
    ~Timer() {
        const double ms = static_cast<double>(cycles_now() - c0) / g_cycles_per_ms;
        g_cur[&p - parts] += ms;
        if (g_world != nullptr) p.writes += g_world->map.write_version() - v0;
        p.total += ms;
        p.worst = std::max(p.worst, ms);
        ++p.n;
    }
};

// The towns' probe: a picture (town_land) or a growth list made afresh, timed as parts; why the picture was made.
const char* const kLandWhy[] = {"the land changed", "track changed", "a new year", "its radius grew", "its houses", "its sites", "its plan"};
u64 g_land_why[7] = {};
std::optional<Timer> g_land_timer, g_grow_timer, g_roads_timer;
u64 g_no_room = 0;
void towns_probe(int what, int reason) {
    if (what == 0) {
        ++g_land_why[reason];
        g_land_timer.emplace(parts[kTLand]);
    } else if (what == 1) {
        g_land_timer.reset();
    } else if (what == 2) {
        g_grow_timer.emplace(parts[kTGrow]);
    } else if (what == 3) {
        g_grow_timer.reset();
    } else if (what == 4) {
        ++g_no_room;
        g_roads_timer.emplace(parts[kTRoads]);
    } else {
        g_roads_timer.reset();
    }
}

// towns_step (towns.cpp), part by part.
void towns_step_timed(World& w) {
    using namespace towns_impl;
    if (w.content == nullptr) return;
    const i32 month = cal_month_index(w);
    bool paved = false;
    if (month % 12 == 0)
        for (u32 s = 0; s < w.towns.slot_count() && !paved; ++s) paved = w.towns.alive_at(s) && w.towns.at(s).cal_month == month;
    for (u32 s = 0; s < w.towns.slot_count(); ++s) {
        if (!w.towns.alive_at(s)) continue;
        Town& t = w.towns.at(s);
        if (t.cal_month != month && (t.cal_month < 0 || w.tick % kTownMonthSpread == s % kTownMonthSpread)) {
            if (t.cal_month < 0) town_begin(w, s);
            t.cal_month = month;
            if (w.cal.frozen) continue;
            if (month % 12 == 0 && !paved) {
                Timer tp(parts[kTPave]);
                pave_country(w);
                motorway_plans_year(w);
            }
            paved = true;
            Timer tm(parts[kTMonth]);
            town_month(w, s);
        }
        for (std::size_t i = 0; i < w.towns.at(s).sites.size();) {
            Town& tt0 = w.towns.at(s);
            if (w.tick < tt0.sites[i].stage_to) {
                ++i;
                continue;
            }
            const u32 tid = w.towns.id_at(s);
            const Site was = tt0.sites[i];
            TownLandCache::Entry* kept = current_entry(w, tid);
            u32 built = kNoId;
            bool done = false;
            {
                Timer ts(parts[kTSites]);
                done = advance_site(w, s, i, &built);
            }
            Town& tt = w.towns.at(s);
            if (done) tt.sites.erase(tt.sites.begin() + static_cast<std::ptrdiff_t>(i));
            else ++i;
            {
                Timer ty(parts[kTYards]);
                yards_in(w, was.x0 - kYardReach, was.y0 - kYardReach, was.x1 + kYardReach, was.y1 + kYardReach, true);
            }
            Timer tc(parts[kTChanged]);
            if (was.stage == kSiteScaffold) {
                if (kept != nullptr) {
                    patch_demolished(kept->land, was.old);
                    kept->houses = tt.houses.size();
                }
                towns_changed(w, 0, 0, -1, -1, kNoId, kept != nullptr ? tid : kNoId);
            } else if (was.stage == kSiteFrame) {
                if (kept != nullptr) {
                    patch_completed(w, tt, kept->land, was, built);
                    kept->houses = tt.houses.size();
                    kept->sites = tt.sites.size();
                }
                towns_changed(w, 0, 0, -1, -1, kNoId, kept != nullptr ? tid : kNoId);
            } else if (done) {
                towns_changed(w, was.x0, was.y0, was.x1, was.y1, tid, kNoId);
            } else {
                towns_changed(w, 0, 0, -1, -1, kNoId, kNoId);
            }
        }
        Town& t2 = w.towns.at(s);
        if (t2.steps_left == 0) continue;
        if (t2.step_wait > 0) {
            --t2.step_wait;
            continue;
        }
        t2.step_wait = t2.step_every;
        --t2.steps_left;
        Timer tk(parts[kTStep]);
        town_take_step(w, s);
    }
}

void step_timed(World& w) {
    using namespace balance;
    using namespace economy_impl;
    for (double& c : g_cur) c = 0;
    Timer whole(parts[kWhole]);
    std::size_t due = 0;
    while (due < w.queue.size() && w.queue[due].tick <= w.tick) ++due;
    if (due != 0) {
        const std::vector<Command> batch(w.queue.begin(), w.queue.begin() + static_cast<std::ptrdiff_t>(due));
        w.queue.erase(w.queue.begin(), w.queue.begin() + static_cast<std::ptrdiff_t>(due));
        for (const Command& c : batch) w.execute(c);
    }
    // economy_step, part by part
    {
        Timer t(parts[kMonth]);
        if (w.tick != 0 && w.tick % static_cast<u32>(kMonthTicks) == 0) close_month(w);
    }
    {
        Timer t(parts[kStations]);
        for (u32 s = 0; s < w.stations.slot_count(); ++s) {
            if (!w.stations.alive_at(s) || (w.tick + 7u * s) % static_cast<u32>(kRatingPeriod) != 0) continue;
            station_update_acceptance(w, s);
            update_rating(w, s);
            demand_station_update(w, s);
        }
    }
    {
        Timer t(parts[kTownProd]);
        for (u32 s = 0; s < w.towns.slot_count(); ++s)
            if (w.towns.alive_at(s) && w.tick % static_cast<u32>(kGenPeriod) == (11u * s) % static_cast<u32>(kGenPeriod)) town_produce(w, s);
    }
    {
        Timer t(parts[kIndProd]);
        for (u32 s = 0; s < w.industries.slot_count(); ++s)
            if (w.industries.alive_at(s) && w.tick % static_cast<u32>(kGenPeriod) == (13u * s) % static_cast<u32>(kGenPeriod)) industry_produce(w, s);
    }
    {
        Timer t(parts[kGrowth]);
        for (u32 s = 0; s < w.towns.slot_count(); ++s)
            if (w.towns.alive_at(s) && w.tick >= kMonthTicks && w.tick % kMonthTicks == (37u * s) % kMonthTicks) town_plan_growth(w, s);
    }
    { Timer t(parts[kDemand]); demand_step(w); }
    { Timer t(parts[kTowns]); towns_step_timed(w); }
    { Timer t(parts[kAir]); air_step(w); }
    {
        Timer t(parts[kTrains]);
        const u32 n = w.trains.slot_count();
        if (w.signalling == 0) {
            for (u32 i = 0; i < n; ++i)
                if (w.trains.alive_at(i)) train_step(w, i);
        } else {
            std::vector<u64> order;
            for (u32 i = 0; i < n; ++i)
                if (w.trains.alive_at(i)) order.push_back((static_cast<u64>(w.trains.at(i).need_since) << 32) | i);
            std::sort(order.begin(), order.end());
            for (const u64 key : order)
                if (w.trains.alive_at(static_cast<u32>(key & 0xFFFFFFFFu))) {
                    const u64 c0 = cycles_now();
                    train_step(w, static_cast<u32>(key & 0xFFFFFFFFu));
                    const double ms = static_cast<double>(cycles_now() - c0) / g_cycles_per_ms;
                    if (ms > g_worst_train_ms) {
                        g_worst_train_ms = ms;
                        g_worst_train = static_cast<u32>(key & 0xFFFFFFFFu);
                    }
                }
            if (w.tick % kDeadlockCheck == 0) trains_check_deadlocks(w);
        }
    }
    { Timer t(parts[kRoad]); road_vehicles_step(w); }
    { Timer t(parts[kShips]); ships_step(w); }
    if (!w.cal.frozen && ++w.cal.num >= w.cal.den) {
        w.cal.num = 0;
        ++w.cal.year;
    }
    ++w.tick;
    if (whole.ms() > 5) {
        ++g_ticks_over5;
        SlowTick st{w.tick, whole.ms(), {}};
        for (int k = 0; k < kNParts; ++k) st.part[k] = g_cur[k];
        g_slow.push_back(st);
    }
}
} // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: tickprof <save.wbsave> [ticks]\n");
        return 2;
    }
    const int ticks = argc > 2 ? std::atoi(argv[2]) : 3000;
    calibrate();
    std::string err, bytes;
    const ContentPtr content = load_content_dir("content", &err);
    if (content == nullptr || !read_file(argv[1], bytes)) {
        std::fprintf(stderr, "cannot read: %s\n", err.c_str());
        return 1;
    }
    {
        World w;
        if (!w.load_snapshot(reinterpret_cast<const u8*>(bytes.data()), bytes.size(), content, &err)) {
            std::fprintf(stderr, "cannot load: %s\n", err.c_str());
            return 1;
        }
        {
            // The track graph: built in full after a load, then again after a change to one chunk (a build).
            u64 c0 = cycles_now();
            w.graph_dirty = true;
            (void)w.track_graph();
            const double first = static_cast<double>(cycles_now() - c0) / g_cycles_per_ms;
            const u32 any = w.trains.live_count() > 0 ? w.trains.at(0).path.empty() ? 0u : ref_tile(w.trains.at(0).path[0].ref) : 0u;
            w.map.tile_at(any).flags = w.map.tile_at(any).flags; // a write: its chunk's version moves
            w.graph_dirty = true;
            c0 = cycles_now();
            (void)w.track_graph();
            const double again = static_cast<double>(cycles_now() - c0) / g_cycles_per_ms;
            std::printf("track graph: %u pieces; built after a load %.2f ms, after a change to one chunk %.2f ms\n", w.track_graph().piece_count(), first, again);
        }
        g_world = &w;
        towns_impl::g_towns_probe = &towns_probe;
        Sampler sampler;
        if (std::getenv("TICKPROF_SAMPLE") != nullptr) sampler.start();
        for (int i = 0; i < ticks; ++i) step_timed(w);
        if (std::getenv("TICKPROF_SAMPLE") != nullptr) sampler.stop_and_report(60);
        std::printf("%d ticks of %s (year %d), CPU time of this thread (%.0f cycles a ms): mean ms a tick, worst ms, share\n", ticks, argv[1], w.cal.year, g_cycles_per_ms);
        std::printf("  %u trains, %u road vehicles, %u ships, %u towns; ticks over 5 ms: %u; costliest train step %.2f ms (train slot %u)\n", w.trains.live_count(),
                    w.road_vehicles.live_count(), w.ships.live_count(), w.towns.live_count(), g_ticks_over5, g_worst_train_ms, g_worst_train);
        const double whole = parts[kWhole].total;
        std::sort(g_slow.begin(), g_slow.end(), [](const SlowTick& a, const SlowTick& b) { return a.ms > b.ms; });
        for (std::size_t k = 0; k < g_slow.size() && k < 8; ++k) {
            std::printf("  slow tick %u: %.2f ms:", g_slow[k].tick, g_slow[k].ms);
            for (int q = 0; q < kNParts; ++q)
                if (q != kWhole && g_slow[k].part[q] >= 0.5) std::printf("  %s %.2f", parts[q].name, g_slow[k].part[q]);
            std::printf("\n");
        }
        for (const Part& p : parts)
            std::printf("  %-18s %8.3f %9.2f %6.1f%%  %8.0f map writes a tick\n", p.name, p.total / std::max<u64>(p.n, 1), p.worst, 100.0 * p.total / std::max(whole, 1e-9),
                        static_cast<double>(p.writes) / ticks);
        std::printf("  a town's picture made afresh:");
        for (int k = 0; k < 7; ++k)
            if (g_land_why[k] != 0) std::printf("  %s %llu", kLandWhy[k], static_cast<unsigned long long>(g_land_why[k]));
        std::printf("\n");
        towns_impl::g_towns_probe = nullptr;
    }
    Sim sim(content);
    if (!sim.load_state(reinterpret_cast<const u8*>(bytes.data()), bytes.size(), &err)) return 1;
    const auto t0 = Clock::now();
    double worst = 0;
    double cpu_total = 0, cpu_worst = 0;
    u32 sim_over5 = 0;
    api_impl::publish_probe = &pub_probe;
    Sampler sim_sampler;
    if (std::getenv("TICKPROF_SAMPLE") != nullptr) sim_sampler.start();
    for (int i = 0; i < ticks; ++i) {
        const auto ts = Clock::now();
        const u64 c0 = cycles_now();
        sim.step(1);
        const double cpu = static_cast<double>(cycles_now() - c0) / g_cycles_per_ms;
        cpu_total += cpu;
        if (i >= 30) cpu_worst = std::max(cpu_worst, cpu); // (the first ticks after a load build the track graph and the caches)
        if (i >= 30 && cpu > 5) ++sim_over5;
        worst = std::max(worst, std::chrono::duration<double, std::milli>(Clock::now() - ts).count());
    }
    if (std::getenv("TICKPROF_SAMPLE") != nullptr) {
        std::printf("Sim::step (the world and the snapshot it publishes):\n");
        sim_sampler.stop_and_report(40);
    }
    std::printf("through Sim::step, CPU time: %.3f ms a tick, worst %.1f ms after the first 30 ticks, %u ticks over 5 ms\n", cpu_total / ticks, cpu_worst, sim_over5);
    std::printf("the snapshot by part (%u published): mean ms, worst ms\n", g_pub_n);
    for (int k = 0; k < 7; ++k) std::printf("  %-20s %8.3f %9.2f\n", kPubNames[k], g_pub_total[k] / std::max<u32>(g_pub_n, 1), g_pub_worst[k]);
    std::printf("through Sim::step (world and the published snapshot): %.3f ms a tick, worst %.1f ms\n",
                std::chrono::duration<double, std::milli>(Clock::now() - t0).count() / ticks, worst);
    return 0;
}
