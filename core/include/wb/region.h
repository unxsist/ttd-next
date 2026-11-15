// The region generator (docs/core/api.md 23.1, docs/core/region.md): a new game on a big map
// (1,024 to 4,096 tiles: 8 to 32 km) from a seed and a start year.
//
// Whole numbers, keyed randomness: the same World for the same parameters on every machine.
// Pure: no globals; one call per thread may run on any thread.
#pragma once

#include <atomic>
#include <string>
#include <vector>

#include "wb/content.h"
#include "wb/world.h"

namespace wb {

struct RegionParams {
    u64 seed = 3;
    i32 size = 4096; // tiles per side: 1024, 2048 or 4096
    i32 year = 1935; // start year, 1850..2050
    i32 hedge_share = 100; // per cent of the field boundaries that carry a hedge (tests, previews)
    bool road_curves = true; // big curves at the roads' bends (false: kinks only, for builds without road curves)
};

// Read from any thread while generate_region runs; `cancel` is set by the caller.
struct RegionProgress {
    std::atomic<u32> permille{0};
    std::atomic<u32> stage{0};
    std::atomic<bool> cancel{false};
};
constexpr u32 kRegionStages = 9;
const char* region_stage_name(u32 stage); // "The land", "Rivers", ...

// A place the generator made (for tools and tests: the towns themselves are World::towns).
struct RegionPlace {
    i32 x = 0, y = 0;
    i32 rank = 0;  // 0 city, 1 market town, 2 village, 3 hamlet
    i32 kind = 0;  // RegionPlaceKind
    u32 town = kNoId;
    std::string name;
};
enum RegionPlaceKind : i32 { kPlaceInland = 0, kPlacePort = 1, kPlaceIndustrial = 2, kPlaceRiver = 3, kPlaceSpringLine = 4 };

struct RegionReport {
    // Called as each stage ends (stage index, its name): a tool may time them (the core keeps no clock).
    void (*stage_done)(void* ctx, u32 stage, const char* name) = nullptr;
    void* ctx = nullptr;
    std::vector<std::string> log;
    std::vector<RegionPlace> places;
};

// Makes the region into `out` (which is reset). False when cancelled or when the land could not
// be made valid (`err` says why); `out` is then unusable.
bool generate_region(const RegionParams& p, ContentPtr content, World& out, RegionProgress* progress = nullptr, std::string* err = nullptr,
                     RegionReport* report = nullptr);

} // namespace wb
