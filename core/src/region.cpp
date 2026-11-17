// The region generator's driver (docs/core/api.md 23.1, docs/core/region.md).
#include "wb/region.h"

#include <algorithm>
#include <cstdio>

#include "wb/balance.h"
#include "wb/command.h"
#include "wb/water.h"

#include "region_internal.h"

namespace wb {

namespace region_impl {

namespace {
// The share of the whole run each stage takes (per mille, summing to 1000), for the progress bar.
constexpr u32 kRgStageShare[kRegionStages] = {80, 40, 60, 60, 120, 110, 330, 170, 30};
const char* const kRgStageName[kRegionStages] = {"The land", "Rivers", "The coast and the valleys", "Towns and villages", "Roads", "Streets and houses",
                                                 "Farms, fields and woods", "Industries", "Finishing"};
} // namespace

void Gen::industries() {
    // Core 3's rules (forests by woods, mines in the hills, a refinery by water, works near their
    // suppliers), one type at a time in the content's order (makers before the works they feed), each
    // also kept to the land that suits it: coal and iron on the moor and its edge (the coalfield), oil on
    // the coastal plain, a refinery by the estuary, farms on farmland, power stations and mills by rivers;
    // never on the places, roads, water, farmyards or the coast's covers; within reach of a road.
    const Content& ct = *w->content;
    struct Ctx {
        const Gen* g;
        int rule;
    };
    std::vector<std::string> ids;
    for (const IndustryType& it : ct.industries) ids.push_back(it.id);
    // Distance to the nearest road (tiles, up to 40), for "a player can serve it".
    std::vector<u8> road_d(static_cast<std::size_t>(N) * static_cast<std::size_t>(N), 255);
    {
        std::vector<u32> q;
        for (i32 y = 0; y < N; ++y)
            for (i32 x = 0; x < N; ++x)
                if (joinable_road(w->map.tile(x, y))) {
                    road_d[ti(x, y)] = 0;
                    q.push_back(static_cast<u32>(ti(x, y)));
                }
        for (std::size_t k = 0; k < q.size(); ++k) {
            const i32 x = static_cast<i32>(q[k] & nmask), y = static_cast<i32>(q[k] >> nshift);
            const u8 d = road_d[q[k]];
            if (d >= 40) continue;
            for (int e = 0; e < 4; ++e) {
                const i32 nx = x + kEdgeDx[e], ny = y + kEdgeDy[e];
                if (!in_map(nx, ny) || road_d[ti(nx, ny)] <= d + 1) continue;
                road_d[ti(nx, ny)] = static_cast<u8>(d + 1);
                q.push_back(static_cast<u32>(ti(nx, ny)));
            }
        }
    }
    road_dist = &road_d;
    i32 inds = 0;
    std::string counts;
    for (std::size_t t = 0; t < ct.industries.size(); ++t) {
        const std::string& id = ct.industries[t].id;
        int rule = 0; // 0 anywhere fit, 1 coalfield, 2 coastal plain, 3 estuary/coast, 4 farmland, 5 river
        if (id == "colliery" || id == "iron_mine" || id == "steel_mill") rule = 1;
        else if (id == "oil_wells") rule = 2;
        else if (id == "refinery") rule = 3;
        else if (id == "farm") rule = 4;
        else if (id == "power_station" || id == "flour_mill" || id == "paper_mill") rule = 5;
        std::vector<std::string> skip;
        for (std::size_t k = 0; k < ids.size(); ++k)
            if (k != t) skip.push_back(ids[k]);
        Ctx cx{this, rule};
        const i32 n = industries_place_start(*w, year, seed, [](const void* ctx, i32 x, i32 y) {
            const Ctx& c = *static_cast<const Ctx*>(ctx);
            const Gen& g = *c.g;
            if (!g.in_map(x, y) || (g.mark[g.ti(x, y)] & (kMarkWater | kMarkTown | kMarkRoad | kMarkFarm | kMarkKeep)) != 0) return false;
            if ((*g.road_dist)[g.ti(x, y)] > 30) return false;
            const u8 z = g.zone[g.ti(x, y)];
            switch (c.rule) {
            case 1: return z == kZoneMoor || (z == kZoneVale && x < g.moor_x(y) + g.sc(420));
            case 2: return z == kZonePlain || (g.shore_d[g.ti(x, y)] < min_of<i64>(g.sc(260), 250) && z != kZoneDowns);
            case 3: return g.shore_d[g.ti(x, y)] < min_of<i64>(g.sc(200), 250) || (g.mouth_x >= 0 && max_of(abs_of(x - g.mouth_x), abs_of(y - g.mouth_y)) < g.sc(500));
            case 4: return z == kZoneVale || z == kZoneDowns || z == kZonePlain;
            case 5: return z != kZoneMoor && z != kZoneHeath;
            default: return z != kZoneScarp;
            }
        }, &cx, skip);
        i32 n2 = 0;
        if (rule == 1) { // the coalfield is not enough: the rest west of the scarp, in the hills
            Ctx cx2{this, 6};
            n2 = industries_place_start(*w, year, seed + 7, [](const void* ctx, i32 x, i32 y) {
                const Ctx& c = *static_cast<const Ctx*>(ctx);
                const Gen& g = *c.g;
                if (!g.in_map(x, y) || (g.mark[g.ti(x, y)] & (kMarkWater | kMarkTown | kMarkRoad | kMarkFarm | kMarkKeep)) != 0) return false;
                return (*g.road_dist)[g.ti(x, y)] <= 30 && x < g.scarp_x(y) - g.sc(40);
            }, &cx2, skip);
        }
        inds += n + n2;
        counts += " " + id + " " + std::to_string(n + n2);
    }
    road_dist = nullptr;
    // Where an industry stands, no field boundary runs through it.
    Map& m = w->map;
    for (i32 y = 0; y < N; ++y)
        for (i32 x = 0; x < N; ++x) {
            const Tile& t = static_cast<const Map&>(m).tile(x, y);
            if (t.hedge != 0 && ((t.flags & kTileBlocked) != 0 || t.road != 0 || t.track != 0 || t.station != 0)) m.tile(x, y).hedge = 0;
        }
    note("industries " + std::to_string(inds) + ":" + counts);
}

// Wind farms (from 1995, when the content has the turbines): rows on the high open ground of the downs and the
// moor, well away from the places; the 1995 machine (50 m rotor) about 190 m apart, the 2025 one (125 m) about
// 420 m apart, the older ones standing on beside the new. A row runs on one of the eight headings.
void Gen::wind_farms() {
    if (year < 1995) return;
    const Content& ct = *w->content;
    const int t95 = ct.find_object("wind_turbine_1995_a"), t25 = ct.find_object("wind_turbine_2025_a");
    if (t95 < 0 && t25 < 0) return;
    const Map& cm = w->map;
    const auto open_at = [&](i32 x, i32 y) {
        if (!in_map(x, y) || x < 2 || y < 2 || x >= N - 2 || y >= N - 2) return false;
        if ((mark[ti(x, y)] & (kMarkWater | kMarkTown | kMarkRoad | kMarkFarm | kMarkKeep)) != 0) return false;
        const Tile& t = cm.tile(x, y);
        return (t.flags & kTileBlocked) == 0 && t.road == 0 && t.track == 0 && cm.tile_high(x, y) - cm.tile_low(x, y) <= 2;
    };
    const auto far_from_places = [&](i32 x, i32 y) {
        for (const Place& p : places)
            if (max_of(abs_of(p.x - x), abs_of(p.y - y)) < p.radius + (p.rank <= 1 ? sc(180) : sc(90))) return false;
        return true;
    };
    struct Cand {
        i32 h, x, y;
    };
    std::vector<Cand> cands;
    const i32 step = max_of<i32>(16, static_cast<i32>(sc(48)));
    for (i32 y = step; y < N - step; y += step)
        for (i32 x = step; x < N - step; x += step) {
            const u8 z = zone[ti(x, y)];
            if ((z != kZoneDowns && z != kZoneMoor) || !open_at(x, y) || !far_from_places(x, y)) continue;
            cands.push_back(Cand{cm.tile_low(x, y), x, y});
        }
    std::sort(cands.begin(), cands.end(), [](const Cand& a, const Cand& b) { return a.h != b.h ? a.h > b.h : (a.y != b.y ? a.y < b.y : a.x < b.x); });
    const int want = static_cast<int>(max_of<i64>(2, sc(9))); // farms on the 32 km map: 9
    std::vector<std::pair<i32, i32>> made;
    int n_farms = 0, turbines = 0;
    static const i32 hx8[8] = {1, 1, 0, -1, -1, -1, 0, 1}, hy8[8] = {0, 1, 1, 1, 0, -1, -1, -1};
    for (const Cand& c : cands) {
        if (n_farms >= want) break;
        bool apart = true;
        for (const auto& m0 : made) apart = apart && max_of(abs_of(m0.first - c.x), abs_of(m0.second - c.y)) > sc(420);
        if (!apart) continue;
        const u32 r = h3(c.x, c.y, 401);
        const bool big = year >= 2025 && t25 >= 0 && (t95 < 0 || r % 4 != 0);
        const int type = big ? t25 : t95;
        if (type < 0) continue;
        const i32 spacing = big ? 52 : 24;
        const int hd8 = static_cast<int>((r >> 4) % 8);
        const int n = 4 + static_cast<int>((r >> 8) % (big ? 4 : 6));
        int placed = 0;
        for (int k = 0; k < n; ++k) {
            const i32 off = (k - n / 2) * spacing;
            const i32 x = c.x + hx8[hd8] * off + static_cast<i32>((h3(c.x, k, 403) % 5)) - 2, y = c.y + hy8[hd8] * off + static_cast<i32>((h3(c.y, k, 405) % 5)) - 2;
            if (!open_at(x, y) || !far_from_places(x, y)) continue;
            Tile& t = w->map.tile(x, y);
            t.forest_density = 0;
            t.hedge = 0;
            if (w->execute(cmd::place_object(type, x * kTileMm + kHalfTileMm, y * kTileMm + kHalfTileMm, static_cast<i32>(h3(x, y, 407) % 4), static_cast<i32>(h3(x, y, 409) & 0xFFFF))).ok()) {
                ++placed;
                mark[ti(x, y)] |= kMarkKeep;
            }
        }
        if (placed >= 3) {
            ++n_farms;
            turbines += placed;
            made.emplace_back(c.x, c.y);
        }
    }
    note("wind farms " + std::to_string(n_farms) + " (" + std::to_string(turbines) + " turbines)");
}

// Trees wherever a real landscape has them and the map had none, as tile forest (sparse densities, drawn by the
// woods): a tree in almost half the towns' gardens (and on a quarter of their open grass) (fruit trees, limes,
// birches), more in the parks and greens, copses scattered through the pasture and meadows, woods with soft edges
// (thinner at the rim, a few strays beyond it), willows and alders along the banks, and more hedgerow trees.
void Gen::lush() {
    const Content& ct = *w->content;
    const int oak = ct.find_object("tree_oak_a"), beech = ct.find_object("tree_beech_a"), lime = ct.find_object("tree_lime_a"), birch = ct.find_object("tree_birch_a"),
              willow = ct.find_object("tree_willow_a"), poplar = ct.find_object("tree_poplar_a"), apple = ct.find_object("tree_apple_a");
    const auto tr = [](int t, int fallback) { return static_cast<u8>((t >= 0 ? t : fallback) + 1); };
    if (oak < 0) return;
    Map& m = w->map;
    const Map& cm = m;
    i64 gardens = 0, parks = 0, copses = 0, edges = 0, banks = 0, rows = 0;
    // The woods' rims first (from the map as the fields left it), so the strays do not count as wood.
    std::vector<u8> rim(static_cast<std::size_t>(N) * static_cast<std::size_t>(N), 0);
    for (i32 y = 1; y < N - 1; ++y)
        for (i32 x = 1; x < N - 1; ++x) {
            const Tile& t = cm.tile(x, y);
            if (t.ground != static_cast<u8>(Ground::ForestFloor) || t.forest_density == 0) continue;
            for (int e = 0; e < 4; ++e) {
                const Tile& o = cm.tile(x + kEdgeDx[e], y + kEdgeDy[e]);
                if (o.ground != static_cast<u8>(Ground::ForestFloor)) rim[ti(x, y)] = 1;
            }
        }
    for (i32 y = 2; y < N - 2; ++y)
        for (i32 x = 2; x < N - 2; ++x) {
            Tile& t = m.tile(x, y);
            const u32 r = h3(x, y, 421);
            const u8 g = t.ground;
            if (rim[ti(x, y)] != 0) { // a wood's rim: thinner, so the edge is soft
                t.forest_density = static_cast<u8>(t.forest_density * (55 + r % 25) / 100);
                // and a stray or two beyond it, on open grassy land
                const int e = static_cast<int>((r >> 8) & 3);
                const i32 sx = x + kEdgeDx[e] * (1 + static_cast<i32>((r >> 10) % 2)), sy = y + kEdgeDy[e] * (1 + static_cast<i32>((r >> 10) % 2));
                Tile& o = m.tile(sx, sy);
                const u8 og = o.ground;
                if ((r >> 12) % 100 < 22 && o.forest_density == 0 && (o.flags & kTileBlocked) == 0 && o.road == 0 && o.track == 0 &&
                    (og == static_cast<u8>(Ground::Pasture) || og == static_cast<u8>(Ground::Meadow) || og == static_cast<u8>(Ground::Scrub) || og == static_cast<u8>(Ground::Heath) ||
                     og == static_cast<u8>(Ground::Grass))) {
                    o.forest_type = t.forest_type;
                    o.forest_density = static_cast<u8>(50 + (r >> 16) % 50);
                    ++edges;
                }
                continue;
            }
            if (t.forest_density != 0 || (t.flags & kTileBlocked) != 0 || t.road != 0 || t.track != 0 || t.station != 0 || g == static_cast<u8>(Ground::Water)) continue;
            const bool town_grass = g == static_cast<u8>(Ground::Grass) && (mark[ti(x, y)] & kMarkTown) != 0;
            if (g == static_cast<u8>(Ground::Garden) || town_grass) {
                if (r % 100 < (town_grass ? 25u : 45u)) {
                    const u32 k = (r >> 8) % 100;
                    t.forest_type = k < 35 ? tr(apple, oak) : k < 60 ? tr(lime, oak) : k < 80 ? tr(birch, oak) : k < 90 ? tr(beech, oak) : tr(oak, oak);
                    t.forest_density = static_cast<u8>(55 + (r >> 16) % 55);
                    ++gardens;
                }
                continue;
            }
            if (g == static_cast<u8>(Ground::Park)) {
                if (r % 100 < 20) {
                    const u32 k = (r >> 8) % 100;
                    t.forest_type = k < 40 ? tr(lime, oak) : k < 75 ? tr(oak, oak) : tr(beech, oak);
                    t.forest_density = static_cast<u8>(80 + (r >> 16) % 60);
                    ++parks;
                }
                continue;
            }
            // Banks: willows and alders (poplars) on the grass beside the water.
            bool by_water = false;
            for (int e = 0; e < 4 && !by_water; ++e) by_water = cm.tile(x + kEdgeDx[e], y + kEdgeDy[e]).ground == static_cast<u8>(Ground::Water);
            const bool grassy = g == static_cast<u8>(Ground::Pasture) || g == static_cast<u8>(Ground::Meadow) || g == static_cast<u8>(Ground::Grass) || g == static_cast<u8>(Ground::Marsh);
            if (by_water && grassy && (mark[ti(x, y)] & kMarkSea) == 0) {
                if (r % 100 < 30) {
                    t.forest_type = (r >> 8) % 3 == 0 ? tr(poplar, willow) : tr(willow, oak);
                    t.forest_density = static_cast<u8>(70 + (r >> 16) % 60);
                    ++banks;
                }
                continue;
            }
            // Copses: clumps of a few tiles in the grass, about one to every 30 hectares.
            if (g == static_cast<u8>(Ground::Pasture) || g == static_cast<u8>(Ground::Meadow)) {
                const i32 cx = (x / 28) * 28 + static_cast<i32>(h3(x / 28, y / 28, 423) % 28), cy = (y / 28) * 28 + static_cast<i32>(h3(x / 28, y / 28, 425) % 28);
                const i32 cr = 1 + static_cast<i32>(h3(x / 28, y / 28, 427) % 3);
                if (h3(x / 28, y / 28, 429) % 100 < 45 && (x - cx) * (x - cx) + (y - cy) * (y - cy) <= cr * cr + static_cast<i32>(r % 3)) {
                    const u32 k = h3(x / 28, y / 28, 431) % 100;
                    t.forest_type = k < 50 ? tr(oak, oak) : k < 75 ? tr(beech, oak) : tr(birch, oak);
                    t.forest_density = static_cast<u8>(110 + (r >> 16) % 70);
                    ++copses;
                    continue;
                }
            }
            // More hedgerow trees: now and then on any tile with a hedgerow edge.
            if ((hedge_south(t) == kHedgeRow || hedge_west(t) == kHedgeRow) && r % 100 < 9) {
                t.forest_type = (r >> 8) % 4 == 0 ? tr(lime, oak) : tr(oak, oak);
                t.forest_density = static_cast<u8>(50 + (r >> 16) % 40);
                ++rows;
            }
        }
    note("lush: garden trees " + std::to_string(gardens) + ", park trees " + std::to_string(parks) + ", copse tiles " + std::to_string(copses) + ", strays by the woods " +
         std::to_string(edges) + ", bank trees " + std::to_string(banks) + ", hedgerow trees " + std::to_string(rows));
}

// Harbours: the generated coast shelves about a metre a tile, so no sea-going ship could reach any dry tile. For
// the port city and every town or village with the coast within reach, a channel three tiles wide is dredged from
// the dry shore tile nearest its middle straight out to where the sea is three metres deep of itself (the main
// sea's), so a quay on that shore faces water deep enough for a ferry (water_class Sea) all the way out. A corner is
// lowered only where all four tiles round it are sea, and never further than the step rule allows from its
// neighbours. Returns nothing; the log says how many.
void Gen::harbours() {
    Map& m = w->map;
    const Map& cm = m;
    const auto sea_at = [&](i32 x, i32 y) { return in_map(x, y) && (mark[ti(x, y)] & kMarkSea) != 0; };
    const auto dry_at = [&](i32 x, i32 y) { return in_map(x, y) && (mark[ti(x, y)] & kMarkWater) == 0; };
    int made = 0;
    std::vector<std::pair<i32, i32>> lowered;
    for (const Place& p : places) {
        if (p.rank > 2) continue;
        const i32 reach = p.radius + (p.kind == kPlacePort ? 40 : 25);
        i64 best = -1;
        i32 lx = 0, ly = 0;
        int le = 0;
        for (i32 y = max_of<i32>(2, p.y - reach); y <= min_of<i32>(N - 3, p.y + reach); ++y)
            for (i32 x = max_of<i32>(2, p.x - reach); x <= min_of<i32>(N - 3, p.x + reach); ++x) {
                if (!dry_at(x, y)) continue;
                for (int e = 0; e < 4; ++e) {
                    const i32 nx = x + kEdgeDx[e], ny = y + kEdgeDy[e];
                    // the shore: dry here, sea there, and sea on beyond (not a puddle)
                    if (!sea_at(nx, ny) || !sea_at(nx + kEdgeDx[e], ny + kEdgeDy[e]) || !sea_at(nx + 2 * kEdgeDx[e], ny + 2 * kEdgeDy[e])) continue;
                    if (cm.tile_high(x, y) - kSea > 3) continue; // (a quay stands at most 3 m over the water)
                    // (low shore first: the step rule keeps the dredged corners within 4 m of the land's)
                    const i64 d = static_cast<i64>(x - p.x) * (x - p.x) + static_cast<i64>(y - p.y) * (y - p.y) + (cm.tile_high(x, y) - kSea > 1 ? 1000000 : 0);
                    if (best < 0 || d < best) {
                        best = d;
                        lx = x;
                        ly = y;
                        le = e;
                    }
                }
            }
        if (best < 0) continue;
        const i32 ex = kEdgeDx[le], ey = kEdgeDy[le], px = ey != 0 ? 1 : 0, py = ex != 0 ? 1 : 0; // out, and across
        int deep_run = 0;
        for (i32 k = 1; k <= 40 && deep_run < 3; ++k) {
            bool all_deep = true;
            for (i32 o = -1; o <= 1; ++o) {
                const i32 tx = lx + ex * k + px * o, ty = ly + ey * k + py * o;
                if (!sea_at(tx, ty)) continue;
                for (int c = 0; c < 4; ++c) {
                    const i32 cx = tx + (c & 1), cy = ty + (c >> 1);
                    if (!sea_at(cx - 1, cy - 1) || !sea_at(cx, cy - 1) || !sea_at(cx - 1, cy) || !sea_at(cx, cy)) continue;
                    if (cm.corner(cx, cy) > 0) {
                        m.set_corner(cx, cy, 0);
                        lowered.emplace_back(cx, cy);
                        all_deep = false;
                    }
                }
                if (water_depth(cm, tx, ty) < 3) all_deep = false;
            }
            deep_run = all_deep ? deep_run + 1 : 0;
        }
        ++made;
    }
    // The main river's mouth: a channel from the mouth straight out to sea (east, the open sea's side), three tiles
    // wide, so a coaster (2 m) coming down the river's bed reaches the sea.
    if (mouth_x >= 0 && mouth_y >= 0) {
        int deep_run = 0;
        for (i32 k = 0; k <= 60 && deep_run < 3; ++k) {
            bool all_deep = true;
            for (i32 o = -1; o <= 1; ++o) {
                const i32 tx = mouth_x + k, ty = mouth_y + o;
                if (!sea_at(tx, ty)) {
                    all_deep = false;
                    continue;
                }
                for (int c = 0; c < 4; ++c) {
                    const i32 cx = tx + (c & 1), cy = ty + (c >> 1);
                    if (!sea_at(cx - 1, cy - 1) || !sea_at(cx, cy - 1) || !sea_at(cx - 1, cy) || !sea_at(cx, cy)) continue;
                    if (cm.corner(cx, cy) > 0) {
                        m.set_corner(cx, cy, 0);
                        lowered.emplace_back(cx, cy);
                        all_deep = false;
                    }
                }
                if (water_depth(cm, tx, ty) < 3) all_deep = false;
            }
            deep_run = all_deep ? deep_run + 1 : 0;
        }
        ++made;
    }
    // The step rule: a lowered corner comes back up as far as its neighbours need (they are only ever lowered).
    for (int pass = 0; pass < 4; ++pass)
        for (const auto& c : lowered) {
            i32 need = 0;
            static const i32 dx4[4] = {1, -1, 0, 0}, dy4[4] = {0, 0, 1, -1};
            for (int k = 0; k < 4; ++k)
                if (cm.has_corner(c.first + dx4[k], c.second + dy4[k])) need = max_of(need, cm.corner(c.first + dx4[k], c.second + dy4[k]) - kMaxCornerStep);
            if (cm.corner(c.first, c.second) < need) m.set_corner(c.first, c.second, need);
        }
    note("harbours " + std::to_string(made) + " (" + std::to_string(lowered.size()) + " corners dredged)");
}

// Clear of the roads (roads-engine: the drawn motorway, two carriageways, shoulders, barrier and verges, reaches
// about 3 tiles beyond its own tiles): no tile forest, tile hedge or nature object within 3 tiles of a motorway
// tile, and no tree on the tile of a main road or arterial except at the kerb of a straight stretch in town (the
// street trees). Last, after everything that plants.
void Gen::clear_road_corridors() {
    Map& m = w->map;
    const Map& cm = m;
    const Content& ct = *w->content;
    std::vector<u8> near_mw(static_cast<std::size_t>(N) * static_cast<std::size_t>(N), 0);
    for (i32 y = 0; y < N; ++y)
        for (i32 x = 0; x < N; ++x) {
            if (road_class(cm.tile(x, y).road) != kRoadMotorway) continue;
            for (i32 oy = -3; oy <= 3; ++oy)
                for (i32 ox = -3; ox <= 3; ++ox)
                    if (in_map(x + ox, y + oy)) near_mw[ti(x + ox, y + oy)] = 1;
        }
    i64 tiles = 0, objs = 0;
    for (i32 y = 0; y < N; ++y)
        for (i32 x = 0; x < N; ++x) {
            Tile& t = m.tile(x, y);
            const int cls = road_class(t.road);
            if (near_mw[ti(x, y)] != 0 || cls == kRoadMain || cls == kRoadArterial || cls == kRoadMotorway) {
                if (t.forest_density != 0 || (near_mw[ti(x, y)] != 0 && t.hedge != 0)) ++tiles;
                t.forest_density = 0;
                t.forest_type = 0;
                if (near_mw[ti(x, y)] != 0) t.hedge = 0;
            }
        }
    for (u32 i = 0; i < m.objects.slot_count(); ++i) {
        if (!m.objects.alive_at(i)) continue;
        const MapObject& o = m.objects.at(i);
        const ObjectType& ot = ct.objects[o.type];
        if (ot.height_class != 0 || ot.fp_w != 0 || ot.population != 0) continue; // (nature: trees, bushes, props; not buildings)
        const i32 x = o.x_mm / kTileMm, y = o.y_mm / kTileMm;
        if (!in_map(x, y) || near_mw[ti(x, y)] == 0) continue;
        m.objects.destroy(m.objects.id_at(i));
        ++objs;
    }
    note("clear of the motorways: " + std::to_string(tiles) + " tiles cleared, " + std::to_string(objs) + " objects taken away");
}

void Gen::finish() {
    // The layout rules' last word (night 5, docs/mechanics/14 section 9): farm lanes and yards laid after the towns, and
    // every place joined to the network (before the way search's cells and marks go).
    const int rejoined = rejoin_places();
    const i32 tidied = road_layout_tidy(w->map, 0, 0, N - 1, N - 1);
    const i32 breaking = road_layout_breaks(w->map, 0, 0, N - 1, N - 1);
    note("roads: places joined again at the end " + std::to_string(rejoined) + ", layout tidy at the end " + std::to_string(tidied) + ", still breaking " + std::to_string(breaking));
    // The generator's own maps go before the core rebuilds what it derives (that is the run's highest point).
    std::vector<u8>().swap(mark);
    std::vector<u8>().swap(zone);
    std::vector<u8>().swap(seam);
    std::vector<u8>().swap(shore_d);
    std::vector<i16>().swap(cell_cost);
    std::vector<i16>().swap(cell_h);
    w->map.name = rg_place_name(seed * 31 + 5, gseed) + " Region";
    w->execute(cmd::set_calendar_pace(36000));
    w->execute(cmd::set_rules(1));
    w->execute(cmd::set_demand(kDemandDestinations));
    w->defer_yards = false;
    w->map.rebuild_road_curves(); // (deferred while the map was made)
    w->road_cache.curves_dirty = false;
    town_yards_settle(*w);
    Company& co = w->companies[0];
    co.active = true;
    co.name = w->map.name + " Transport";
    const TierRules* tier = w->tier_rules();
    co.money = tier != nullptr ? tier->start_money : balance::kStartMoney;
    co.unlimited = false;
    w->rebuild_derived();
    // The generator's own commands are not the player's to take back.
    w->undo.clear();
    w->events.clear();
}

} // namespace region_impl

const char* region_stage_name(u32 stage) { return stage < kRegionStages ? region_impl::kRgStageName[stage] : ""; }

bool generate_region(const RegionParams& p, ContentPtr content, World& out, RegionProgress* progress, std::string* err, RegionReport* report) {
    using namespace region_impl;
    if (p.size != 1024 && p.size != 2048 && p.size != 4096) {
        if (err != nullptr) *err = "the size must be 1024, 2048 or 4096 tiles";
        return false;
    }
    Gen g;
    g.N = p.size;
    g.nmask = static_cast<u32>(p.size - 1);
    g.nshift = p.size == 1024 ? 10 : (p.size == 2048 ? 11 : 12);
    g.year = clamp_of(p.year, 1850, 2050);
    g.seed = p.seed;
    g.hedge_share = clamp_of(p.hedge_share, 0, 100);
    g.road_curves = p.road_curves;
    g.gseed = rg_mix(p.seed * 0x2545F4914F6CDD1Dull + 0x9E3779B97F4A7C15ull);
    g.w = &out;
    g.prog = progress;
    g.rep = report;
    out = World();
    out.init(content, g.N, g.N, 10, p.seed);
    out.defer_yards = true; // (settled once in finish)
    out.execute(cmd::set_calendar_date(g.year, 131));
    g.mark.assign(static_cast<std::size_t>(g.N) * static_cast<std::size_t>(g.N), 0);
    u32 base = 0;
    u32 st = 0;
    g.pbase = 0;
    g.pshare = kRgStageShare[0];
    const auto next = [&](const char* name) {
        if (report != nullptr && report->stage_done != nullptr) report->stage_done(report->ctx, st, name);
        base += kRgStageShare[st];
        ++st;
        g.pbase = base;
        g.pshare = st < kRegionStages ? kRgStageShare[st] : 0;
        if (progress != nullptr) {
            progress->stage.store(st);
            progress->permille.store(base);
        }
        return !g.stop();
    };
    if (progress != nullptr) progress->stage.store(0);

    g.lay_out_land();
    g.shape_land();
    if (!next("land")) return false;
    g.lay_sea();
    g.find_rivers();
    g.make_spit();
    if (!next("rivers found")) return false;
    g.carve_rivers();
    if (!next("rivers carved")) return false;
    g.choose_places();
    g.level_places();
    g.lay_sea(); // (the coast's corners again, after the places' levelling)
    g.settle_heights();
    g.write_land();
    g.harbours();
    if (!next("places, land written")) return false;
    g.road_network();
    if (!next("roads")) return false;
    g.build_places();
    if (!next("streets and houses")) return false;
    g.farms_and_fields();
    g.weirs();
    g.wind_farms();
    g.lush();
    if (!next("farms, fields, woods")) return false;
    g.industries();
    g.clear_road_corridors();
    if (!next("industries")) return false;
    g.finish();
    next("finish");
    int bad_x = 0, bad_y = 0;
    if (!out.map.heights_valid(&bad_x, &bad_y)) {
        if (err != nullptr) *err = "heights break the slope rule at corner (" + std::to_string(bad_x) + ", " + std::to_string(bad_y) + ")";
        return false;
    }
    if (report != nullptr)
        for (const Place& pl : g.places) {
            RegionPlace rp;
            rp.x = pl.x;
            rp.y = pl.y;
            rp.rank = pl.rank;
            rp.kind = pl.kind;
            rp.town = pl.town;
            rp.name = pl.name;
            report->places.push_back(rp);
        }
    return true;
}

} // namespace wb
