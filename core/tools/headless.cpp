// wb_headless: runs the simulation without any graphics.
//
//   wb_headless run <map.wbmap> [ticks] [--content dir]     load a map, run it, print hash and timing
//   wb_headless replay <file.wbreplay> [--content dir] [--map file.wbmap] [--bless]
//                                                           check a replay's hashes, or rewrite them
//   wb_headless hash <map.wbmap>                            print the state hash of a freshly loaded map
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "wb/mapfile.h"
#include "wb/replay.h"
#include "wb/text.h"
#include "wb/world.h"

namespace {

std::string dir_of(const std::string& path) {
    const std::size_t slash = path.find_last_of('/');
    return slash == std::string::npos ? "." : path.substr(0, slash);
}

const char* option(int argc, char** argv, const char* name) {
    for (int i = 2; i + 1 < argc; ++i)
        if (std::strcmp(argv[i], name) == 0) return argv[i + 1];
    return nullptr;
}

bool flag(int argc, char** argv, const char* name) {
    for (int i = 2; i < argc; ++i)
        if (std::strcmp(argv[i], name) == 0) return true;
    return false;
}

void print_hash(const char* label, wb::u64 h) {
    std::string hex;
    wb::append_hex_u64(hex, h);
    std::printf("%s %s\n", label, hex.c_str());
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 3) {
        std::fprintf(stderr, "usage: wb_headless run|hash <map.wbmap> [ticks]   |   wb_headless replay <file.wbreplay> [--bless]\n");
        return 2;
    }
    const std::string mode = argv[1];
    const std::string file = argv[2];
    const char* content_opt = option(argc, argv, "--content");
    const std::string content_dir = content_opt != nullptr ? content_opt : dir_of(file) + "/..";
    std::string err;
    const wb::ContentPtr content = wb::load_content_dir(content_dir.c_str(), &err);
    if (content == nullptr) {
        std::fprintf(stderr, "%s\n", err.c_str());
        return 1;
    }
    std::string text;
    if (!wb::read_file(file.c_str(), text)) {
        std::fprintf(stderr, "cannot read %s\n", file.c_str());
        return 1;
    }
    if (mode == "run" || mode == "hash") {
        wb::World w;
        if (!wb::map_load_text(w, content, text, &err)) {
            std::fprintf(stderr, "%s: %s\n", file.c_str(), err.c_str());
            return 1;
        }
        print_hash("hash at tick 0:", w.hash());
        if (mode == "hash") return 0;
        const int ticks = argc > 3 && argv[3][0] != '-' ? std::atoi(argv[3]) : 9000;
        int arrivals = 0;
        wb::u32 last_arrival = 0;
        wb::u32 lap_ticks = 0;
        const auto t0 = std::chrono::steady_clock::now();
        for (int i = 0; i < ticks; ++i) {
            w.step();
            for (const wb::Event& e : w.events) {
                if (e.type != wb::EventType::TrainArrived || wb::pool_index(e.a) != 0) continue;
                if (arrivals > 0) lap_ticks = e.tick - last_arrival;
                last_arrival = e.tick;
                ++arrivals;
            }
            w.events.clear();
        }
        const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        std::printf("ran %d ticks (%.1f s of game time) in %.3f s: %.2f microseconds per tick, %.0f times real time\n", ticks, ticks / 30.0, seconds,
                    seconds * 1e6 / ticks, ticks / 30.0 / seconds);
        std::printf("trains: %u, arrivals of the first train: %d", w.trains.live_count(), arrivals);
        if (lap_ticks != 0) std::printf(", last lap %.1f s", lap_ticks / 30.0);
        std::printf("\n");
        // Positions do not depend on how the state is laid out in a save: use them to check
        // that a change to the save format did not change behaviour.
        for (wb::u32 i = 0; i < w.trains.slot_count(); ++i)
            if (w.trains.alive_at(i))
                std::printf("train %u: ran %lld mm, state %d, money %lld\n", i, static_cast<long long>(w.trains.at(i).odometer_mm),
                            static_cast<int>(w.trains.at(i).state), static_cast<long long>(w.companies[w.trains.at(i).owner].money));
        print_hash("hash at the end:", w.hash());
        return 0;
    }
    if (mode == "replay") {
        wb::Replay rp;
        if (!wb::replay_parse(text, rp, &err)) {
            std::fprintf(stderr, "%s: %s\n", file.c_str(), err.c_str());
            return 1;
        }
        std::string map_text;
        if (!rp.map_file.empty()) {
            const char* map_opt = option(argc, argv, "--map");
            const std::string map_path = map_opt != nullptr ? map_opt : dir_of(file) + "/" + rp.map_file;
            if (!wb::read_file(map_path.c_str(), map_text)) {
                std::fprintf(stderr, "cannot read %s\n", map_path.c_str());
                return 1;
            }
        }
        wb::World w;
        if (flag(argc, argv, "--bless")) {
            std::vector<wb::ReplayCheck> computed;
            if (!wb::replay_run(rp, content, map_text, w, &err, &computed)) {
                std::fprintf(stderr, "%s\n", err.c_str());
                return 1;
            }
            rp.checks = computed;
            wb::replay_write(rp, text);
            if (!wb::write_file(file.c_str(), text.data(), text.size())) return 1;
            std::printf("blessed %s (%zu hashes)\n", file.c_str(), computed.size());
            return 0;
        }
        if (!wb::replay_run(rp, content, map_text, w, &err)) {
            std::fprintf(stderr, "FAILED: %s\n", err.c_str());
            return 1;
        }
        std::printf("replay ok: %zu commands, %u ticks, %zu hashes matched\n", rp.commands.size(), rp.end_tick, rp.checks.size());
        return 0;
    }
    std::fprintf(stderr, "unknown mode %s\n", mode.c_str());
    return 2;
}
