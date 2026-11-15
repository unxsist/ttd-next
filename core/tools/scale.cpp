// wb_scale: what a big map costs the simulation (docs/core/api.md 21.5): memory per tile, a map
// snapshot, a tick, an economy month (its tile scan), a save. Linux only (reads /proc).
//
//   wb_scale [--content dir] [--size 4096] [--map file.wbmap | --state file.wbsave] [--ticks 3000]
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>

#include "wb/api.h"
#include "wb/compress.h"
#include "wb/present/traffic.h"
#include "wb/text.h"
#include "wb/world.h"

using namespace wb;

namespace {

double seconds_since(std::chrono::steady_clock::time_point t0) { return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); }

double rss_mb() {
    FILE* f = std::fopen("/proc/self/statm", "r");
    if (f == nullptr) return 0;
    long pages = 0, resident = 0;
    const int n = std::fscanf(f, "%ld %ld", &pages, &resident);
    std::fclose(f);
    return n == 2 ? static_cast<double>(resident) * 4096.0 / 1048576.0 : 0;
}

} // namespace

int main(int argc, char** argv) {
    std::string content_dir = "content";
    std::string map_file;
    std::string state_file;
    int size = 4096;
    int ticks = 3000;
    for (int i = 1; i + 1 < argc; ++i) {
        if (std::strcmp(argv[i], "--content") == 0) content_dir = argv[i + 1];
        if (std::strcmp(argv[i], "--size") == 0) size = std::atoi(argv[i + 1]);
        if (std::strcmp(argv[i], "--map") == 0) map_file = argv[i + 1];
        if (std::strcmp(argv[i], "--state") == 0) state_file = argv[i + 1];
        if (std::strcmp(argv[i], "--ticks") == 0) ticks = std::atoi(argv[i + 1]);
    }
    std::string err;
    const ContentPtr content = load_content_dir(content_dir.c_str(), &err);
    if (content == nullptr) {
        std::fprintf(stderr, "%s\n", err.c_str());
        return 1;
    }
    std::printf("sizeof(Tile) %zu bytes, a chunk of tiles %zu KiB\n", sizeof(Tile), sizeof(Tile) * kMapChunk * kMapChunk / 1024);
    const double rss0 = rss_mb();
    auto t0 = std::chrono::steady_clock::now();
    Sim sim(content);
    if (!map_file.empty()) {
        std::string text;
        if (!read_file(map_file.c_str(), text) || !sim.load_map(text, &err)) {
            std::fprintf(stderr, "cannot load %s: %s\n", map_file.c_str(), err.c_str());
            return 1;
        }
    } else if (!state_file.empty()) {
        std::string bytes;
        if (!read_file(state_file.c_str(), bytes) || !sim.load_state(reinterpret_cast<const u8*>(bytes.data()), bytes.size(), &err)) {
            std::fprintf(stderr, "cannot load %s: %s\n", state_file.c_str(), err.c_str());
            return 1;
        }
    } else {
        sim.new_world(size, size, 10, 1);
    }
    const World& w = sim.world();
    const double load_s = seconds_since(t0);
    const double rss1 = rss_mb();
    const double tiles = static_cast<double>(w.map.tile_count());
    std::printf("map %d x %d (%.1f km), %u objects, %u towns, %u industries: loaded in %.2f s\n", w.map.width(), w.map.height(), w.map.width() * 0.008,
                w.map.objects.live_count(), w.towns.live_count(), w.industries.live_count(), load_s);
    std::printf("memory: %.0f MB resident for the world and its first snapshot (%.1f bytes a tile)\n", rss1 - rss0, (rss1 - rss0) * 1048576.0 / tiles);
    {
        t0 = std::chrono::steady_clock::now();
        std::vector<u16> per_tile;
        present::road_traffic(*sim.snapshot(), per_tile);
        std::printf("road_traffic (the game calls it when the map snapshot changes): %.0f ms\n", seconds_since(t0) * 1000.0);
    }
    // A tick, and an economy month.
    t0 = std::chrono::steady_clock::now();
    double worst = 0;
    for (int i = 0; i < ticks; ++i) {
        const auto ts = std::chrono::steady_clock::now();
        sim.step(1);
        const double dt = seconds_since(ts);
        if (dt > 0.005) std::printf("  tick %d: %.1f ms\n", i, dt * 1000.0);
        worst = std::max(worst, dt);
    }
    const double run = seconds_since(t0);
    std::printf("%d ticks: %.3f ms a tick on average, %.1f ms the worst (a 30 Hz tick has 33 ms)\n", ticks, run * 1000.0 / ticks, worst * 1000.0);
    std::printf("memory after running: %.0f MB resident\n", rss_mb() - rss0);
    // A capture (what save_state and state_hash copy under the lock).
    {
        const auto tc = std::chrono::steady_clock::now();
        const std::shared_ptr<const World> cap = sim.capture();
        std::printf("capture (under the world lock): %.1f ms\n", seconds_since(tc) * 1000.0);
    }
    // A save.
    t0 = std::chrono::steady_clock::now();
    std::vector<u8> save;
    sim.save_state(save);
    const double save_s = seconds_since(t0);
    std::vector<u8> raw;
    t0 = std::chrono::steady_clock::now();
    sim.world().save_snapshot_raw(raw);
    std::printf("raw stream: %.2f s\n", seconds_since(t0));
    t0 = std::chrono::steady_clock::now();
    {
        std::vector<u8> packed;
        compress(raw.data(), raw.size(), packed);
        std::printf("compressing it: %.2f s\n", seconds_since(t0));
    }
    std::printf("save: %.1f MB raw, %.1f MB compressed, %.2f s\n", static_cast<double>(raw.size()) / 1048576.0, static_cast<double>(save.size()) / 1048576.0, save_s);
    t0 = std::chrono::steady_clock::now();
    const u64 h = sim.state_hash();
    std::printf("state hash %016llx in %.0f ms\n", static_cast<unsigned long long>(h), seconds_since(t0) * 1000.0);
    return 0;
}
