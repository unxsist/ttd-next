// What a simulation tick costs on a big map, by part (perf-cpu). Loads a save and steps it as World::step does
// (economy_step's parts, aircraft, trains, road vehicles, ships, the calendar), timing each part; then the same ticks
// through the api's Sim::step (which also publishes the snapshot the game reads). Compiled with the core whole (its
// internal functions are called directly), run on the build PC (tools/perf/saves/tickprof.sh): never on the small machine.
//
//   tickprof <save.wbsave> [ticks=3000]
#include "../../../core/src/wb_core_unity.cpp"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>

using namespace wb;

namespace {
using Clock = std::chrono::steady_clock;
struct Part {
    const char* name;
    double total = 0, worst = 0;
    u64 n = 0;
};
Part parts[] = {{"month close"}, {"stations"}, {"town produce"}, {"industry produce"}, {"town growth plan"}, {"demand"},
                {"towns step"}, {"aircraft"}, {"trains"}, {"road vehicles"}, {"ships"}, {"whole tick"}};
enum { kMonth, kStations, kTownProd, kIndProd, kGrowth, kDemand, kTowns, kAir, kTrains, kRoad, kShips, kWhole };
struct Timer {
    Part& p;
    Clock::time_point t0 = Clock::now();
    explicit Timer(Part& part) : p(part) {}
    ~Timer() {
        const double ms = std::chrono::duration<double, std::milli>(Clock::now() - t0).count();
        p.total += ms;
        p.worst = std::max(p.worst, ms);
        ++p.n;
    }
};

void step_timed(World& w) {
    using namespace balance;
    using namespace economy_impl;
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
    { Timer t(parts[kTowns]); towns_step(w); }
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
                if (w.trains.alive_at(static_cast<u32>(key & 0xFFFFFFFFu))) train_step(w, static_cast<u32>(key & 0xFFFFFFFFu));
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
}
} // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: tickprof <save.wbsave> [ticks]\n");
        return 2;
    }
    const int ticks = argc > 2 ? std::atoi(argv[2]) : 3000;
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
        for (int i = 0; i < ticks; ++i) step_timed(w);
        std::printf("%d ticks of %s (year %d), by part: mean ms a tick, worst ms, share\n", ticks, argv[1], w.cal.year);
        const double whole = parts[kWhole].total;
        for (const Part& p : parts)
            std::printf("  %-18s %8.3f %9.2f %6.1f%%\n", p.name, p.total / std::max<u64>(p.n, 1), p.worst, 100.0 * p.total / std::max(whole, 1e-9));
    }
    Sim sim(content);
    if (!sim.load_state(reinterpret_cast<const u8*>(bytes.data()), bytes.size(), &err)) return 1;
    const auto t0 = Clock::now();
    double worst = 0;
    for (int i = 0; i < ticks; ++i) {
        const auto ts = Clock::now();
        sim.step(1);
        worst = std::max(worst, std::chrono::duration<double, std::milli>(Clock::now() - ts).count());
    }
    std::printf("through Sim::step (world and the published snapshot): %.3f ms a tick, worst %.1f ms\n",
                std::chrono::duration<double, std::milli>(Clock::now() - t0).count() / ticks, worst);
    return 0;
}
