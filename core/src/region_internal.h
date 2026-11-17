// The region generator's shared state (docs/core/region.md). Internal to the core.
#pragma once

#include <string>
#include <utility>
#include <vector>

#include "wb/command.h"
#include "wb/road.h"
#include "wb/region.h"
#include "wb/world.h"

namespace wb::region_impl {

// ---- Keyed noise: whole numbers only --------------------------------------------------------
u64 rg_mix(u64 z);
std::string rg_place_name(u64 k, u64 gseed);
i64 rg_ease(i64 t); // 0..1024 -> 0..1024, smooth
i64 rg_hump(i64 d, i64 r); // 1024 at 0, 0 from r on

constexpr i32 kSea = 3; // the sea's level (core 4's convention)

enum TileMark : u8 { kMarkWater = 1, kMarkSea = 2, kMarkTown = 4, kMarkRoad = 8, kMarkWood = 16, kMarkField = 32, kMarkKeep = 64, kMarkFarm = 128 };

// The land's character, per tile.
enum Zone : u8 { kZoneVale = 0, kZoneMoor = 1, kZoneScarp = 2, kZoneDowns = 3, kZonePlain = 4, kZoneHeath = 5, kZoneSea = 6 };

struct Place {
    i32 x = 0, y = 0;
    int rank = 0;   // 0 city, 1 market town, 2 village, 3 hamlet
    int kind = 0;   // RegionPlaceKind
    i32 people = 0; // wanted at the start year
    i32 radius = 0; // tiles of streets
    u32 town = kNoId;
    std::string name;
};

struct River {
    std::vector<i32> px, py; // path points, quarter tiles
    std::vector<i32> level;  // water level at each point
    std::vector<i32> width;  // tiles
    bool to_sea = false;
    i32 catchment = 0;
};

struct Farm {
    i32 x = 0, y = 0; // the farmstead's tile
    u8 kind = 0;      // 0 mixed, 1 arable, 2 dairy, 3 hill, 4 market garden
    u8 stage = 0;     // the harvest stage offset of its fields
    bool built = false;
};

// Where a new country road joins one that is there (Gen::snap_to_road): the road's tile and the side the new road comes in by.
struct RgSnap {
    bool ok = false;
    i32 x = 0, y = 0, ox = 0, oy = 0;
    // The node on the tile's edge to that side, k tiles further out (mm).
    std::pair<i32, i32> node_mm(i32 k) const { return {(2 * x + 1 + ox) * kHalfTileMm + k * ox * kTileMm, (2 * y + 1 + oy) * kHalfTileMm + k * oy * kTileMm}; }
};

struct Gen {
    // Parameters
    i32 N = 4096;
    u32 nmask = 4095; // N - 1 (N is a power of two: a tile index's x is idx & nmask, its y idx >> nshift)
    int nshift = 12;
    i32 year = 1935;
    u64 seed = 3;
    i32 hedge_share = 100;
    bool road_curves = true;
    u64 gseed = 1;
    World* w = nullptr;
    RegionProgress* prog = nullptr;
    RegionReport* rep = nullptr;
    bool cancelled = false;

    // The land
    std::vector<i32> hd;    // corner heights, decimetres, (N+1)^2
    std::vector<u8> mark;   // per tile
    std::vector<u8> brook;  // per tile: 1 a brook's water (a tile wide, too shallow for boats), filled by carve_rivers
    std::vector<u8> zone;   // per tile
    std::vector<i32> coast; // per row: the first sea tile's x (N: no sea)
    std::vector<u8> cliff;  // per row: 1 where the coast is a cliff
    std::vector<u8> seam;   // per tile: 1 sea
    std::vector<u8> shore_d; // per tile: tiles to the nearest tile of the other kind (land to sea, sea to land), at most 255
    i64 coast_off(i32 x, i32 y) const; // how far the shore stands out to sea (+) or cuts in (-) from the row's line
    bool sea_at(i32 x, i32 y) const { return in_map(x, y) && seam[ti(x, y)] != 0; }
    bool cliff_at(i32 x, i32 y) const { return cliff[static_cast<std::size_t>(clamp_of(y, 0, N - 1))] != 0 || coast_off(x, y) > sc(45); }
    i32 moor_x(i32 y) const;
    i32 scarp_x(i32 y) const;
    i32 downs_end_x(i32 y) const;
    std::vector<i32> gaps; // rows where a river breaks through the downs
    std::vector<River> rivers;
    std::vector<Place> places;
    std::vector<Farm> farms;
    i32 mouth_x = -1, mouth_y = -1; // the main river's mouth (the port)
    const std::vector<u8>* road_dist = nullptr; // (while industries are placed)

    std::size_t ci(i32 x, i32 y) const { return static_cast<std::size_t>(y) * static_cast<std::size_t>(N + 1) + static_cast<std::size_t>(x); }
    std::size_t ti(i32 x, i32 y) const { return static_cast<std::size_t>(y) * static_cast<std::size_t>(N) + static_cast<std::size_t>(x); }
    bool in_map(i32 x, i32 y) const { return x >= 0 && y >= 0 && x < N && y < N; }
    // A road a street, a lane or a house can join (not a motorway's corridor, not a bridge deck).
    static bool joinable_road(const Tile& t) { return t.road != 0 && road_class(t.road) != kRoadMotorway && (t.flags & kTileRoadDeck) == 0; }

    // Keyed randomness
    u32 h3(i64 a, i64 b, i64 c) const;
    i64 vnoise(i64 x, i64 y, i64 cell, i64 salt) const; // -1024..1024
    struct VCell { // the last lattice cell each noise read (neighbouring tiles share its corners): hashes saved
        i64 gx = -(1LL << 62), gy = 0, cell = 0, salt = 0;
        i64 v00 = 0, v10 = 0, v01 = 0, v11 = 0;
    };
    mutable VCell vcache[64];
    i64 fbm(i64 x, i64 y, i64 cell, int oct, i64 salt) const;
    i64 sc(i64 v) const { return v * N / 4096; } // a length given for the 32 km map, at this size

    // Progress
    u32 pbase = 0, pshare = 1000; // the current stage's place in the whole run, per mille
    void tick(u32 permille);      // 0..1000 within the current stage
    bool stop() const;

    // Stages (region_land.cpp)
    void lay_out_land();
    i64 land_dm(i32 x, i32 y) const;
    void shape_land();
    void lay_sea();
    void measure_shore();
    void make_spit();
    void find_rivers();
    void carve_rivers();
    void settle_heights();
    void write_land();
    i32 flatness(i32 x, i32 y, i32 r) const;
    bool wet_near(i32 x, i32 y, i32 r) const;
    // (region_places.cpp)
    void choose_places();
    void level_places();
    void name_places();
    // (region_roads.cpp)
    void road_network();
    void plan_motorways();
    std::vector<std::vector<std::pair<i32, i32>>> motorway_lines; // tiles: the motorways' routes, simplified
    std::vector<std::vector<std::pair<i32, i32>>> motorway_cells; // tiles: the routes as found (cell centres)
    std::vector<i32> motorway_years; // the year each link opens
    i32 motorways_dropped = 0;       // links no whole motorway fitted
    i32 legs_dropped = 0;
    i32 snapped = 0; // country road stretches joined to a road there at a T
    RgSnap snap_to_road(i32 cx, i32 cy, i32 tx, i32 ty) const;
    int rejoin_places();
    std::string last_why; // why the last motorway was refused (for the log)            // road legs neither tool would lay
    std::vector<std::pair<int, int>> motorway_ends; // the places each link joins
    std::vector<std::pair<i32, i32>> coarse_way(i32 ax, i32 ay, i32 bx, i32 by) const;
    std::vector<std::pair<i32, i32>> way_search(i32 ax, i32 ay, i32 bx, i32 by, int cls) const;
    void prepare_ways();
    void cells_take_road(const std::vector<std::pair<i32, i32>>& tiles);
    std::vector<std::pair<i32, i32>> simplify(const std::vector<std::pair<i32, i32>>& pts, i32 tol) const;
    int lay_polyline(const std::vector<std::pair<i32, i32>>& line, int cls, int surface, std::vector<std::pair<i32, i32>>* laid);
    std::vector<std::pair<i32, i32>> octi_path(const std::vector<std::pair<i32, i32>>& pts) const;
    int lay_path(const std::vector<std::pair<i32, i32>>& path, int cls, int surface, std::vector<std::pair<i32, i32>>* laid);
    bool lay_motorway(const std::vector<std::pair<i32, i32>>& cells, std::vector<std::pair<i32, i32>>& line, std::vector<std::pair<i32, i32>>* laid);
    std::vector<i16> cell_cost, cell_h; // the way search's cells (4 tiles)
    // (region_towns.cpp)
    void build_places();
    // (region_farms.cpp)
    void farms_and_fields();
    void weirs();
    void wind_farms();
    void lush();
    void clear_road_corridors();
    void harbours();
    // (region.cpp)
    void industries();
    void finish();

    void note(const std::string& s) {
        if (rep != nullptr) rep->log.push_back(s);
    }
};

} // namespace wb::region_impl
