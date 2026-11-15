#include <algorithm>
#include <cstdio>
#include <functional>

#include "wb/command.h"
#include "wb/road.h"

#include "region_internal.h"

namespace wb::region_impl {

// ---- Names: our own, from short lists of old English place words ------------------------------
namespace {
const char* const kRgFirst[] = {"Ash", "Bram", "Cal", "Dun", "Elm", "Fen", "Gold", "Hart", "Ivy", "Kel", "Lark", "Mere", "Nor", "Oak", "Pen", "Rook",
                                "Sedge", "Thorn", "Wold", "Yarn", "Brack", "Cress", "Dove", "Fallow", "Hazel", "Lyn", "Marsh", "Rush", "Sand", "Wil",
                                "Alder", "Bur", "Cold", "Fox", "Holm", "Kings", "Long", "Mill", "Red", "Stan", "Wych", "Barrow", "Clay", "Ewe", "High"};
const char* const kRgEnd[] = {"bury", "by", "combe", "den", "ford", "ham", "hurst", "ley", "mere", "stead", "ton", "well", "wick", "worth", "field",
                              "brook", "dale", "gate", "holt", "marsh", "minster", "port", "stow", "thorpe", "bridge"};
u32 rg_name_hash(u64 gseed, u64 k, u64 a, u64 b) { return static_cast<u32>(rg_mix(gseed ^ rg_mix(k * 0x100000001B3ull ^ rg_mix(a + 0x632BE59BD9B4E019ull) ^ b * 0x9E3779B1ull))); }
} // namespace

std::string rg_place_name(u64 k, u64 gseed) {
    const u32 a = rg_name_hash(gseed, k, 17, 901), b = rg_name_hash(gseed, k, 23, 902);
    std::string s = std::string(kRgFirst[a % (sizeof(kRgFirst) / sizeof(kRgFirst[0]))]) + kRgEnd[b % (sizeof(kRgEnd) / sizeof(kRgEnd[0]))];
    if (rg_name_hash(gseed, k, 5, 903) % 9 == 0) s = std::string(rg_name_hash(gseed, k, 6, 904) % 2 == 0 ? "Great " : "Little ") + s;
    return s;
}

// How big places are at the start year, per mille of their size in 2000 or so.
i32 rg_era_people(i32 year) {
    static const i32 yr[] = {1850, 1905, 1935, 1965, 2000, 2050};
    static const i32 pm[] = {380, 560, 700, 900, 1080, 1300};
    if (year <= yr[0]) return pm[0];
    for (int k = 1; k < 6; ++k)
        if (year <= yr[k]) return pm[k - 1] + (pm[k] - pm[k - 1]) * (year - yr[k - 1]) / (yr[k] - yr[k - 1]);
    return pm[5];
}

void Gen::choose_places() {
    struct Cand {
        i64 score;
        i32 x, y;
        bool river, spring, coastal;
    };
    std::vector<Cand> cand;
    const i32 S = 16;
    const i32 margin = max_of(S * 2, N / 40); // no place against the map's edge
    for (i32 y = margin; y < N - margin; y += S)
        for (i32 x = margin; x < N - margin; x += S) {
            const i32 jx = x + static_cast<i32>(h3(x, y, 91) % 8) - 4, jy = y + static_cast<i32>(h3(x, y, 92) % 8) - 4;
            if ((mark[ti(jx, jy)] & kMarkWater) != 0 || wet_near(jx, jy, 5)) continue;
            const i32 flat = flatness(jx, jy, 10); // decimetres
            if (flat > 34) continue;
            const u8 z = zone[ti(jx, jy)];
            if (z == kZoneScarp) continue;
            bool river = false; // a river (not the sea) near
            for (i32 j = max_of(0, jy - 18); j <= min_of(N - 1, jy + 18) && !river; j += 2)
                for (i32 i = max_of(0, jx - 18); i <= min_of(N - 1, jx + 18) && !river; i += 2) river = (mark[ti(i, j)] & (kMarkWater | kMarkSea)) == kMarkWater;
            const bool spring = z == kZoneVale && jx < scarp_x(jy) && jx > scarp_x(jy) - sc(70);
            const bool coastal = shore_d[ti(jx, jy)] < sc(110);
            i64 score = 1000 - flat * 12 - max_of<i64>(0, hd[ci(jx, jy)] - 160) * 3;
            if (river) score += 450;               // a crossing or a ford: where towns grew
            if (spring) score += 300;              // the spring line under the scarp: a string of villages
            if (coastal) score += 60;
            if (z == kZonePlain) score -= 150;     // the marsh is wet and empty but for its ports
            if (z == kZoneMoor) score -= 350;      // the moor is thinly peopled
            if (z == kZoneHeath) score -= 250;
            score += static_cast<i64>(h3(jx, jy, 93) % 300);
            cand.push_back(Cand{score, jx, jy, river, spring, coastal});
        }
    std::sort(cand.begin(), cand.end(), [](const Cand& a, const Cand& b) { return a.score != b.score ? a.score > b.score : (a.y != b.y ? a.y < b.y : a.x < b.x); });
    const bool big = N >= 4096;
    struct Tier {
        int count;
        i32 apart;
        i32 people_lo, people_hi; // around 2000
    };
    const Tier tiers[4] = {
        {big ? 3 : (N >= 2048 ? 2 : 1), N / 3, 34000, 52000}, // cities
        {big ? 11 : (N >= 2048 ? 6 : 3), N / 8, 3200, 6500},  // market towns
        {big ? 48 : (N >= 2048 ? 18 : 8), N / 22, 380, 900},  // villages
        {big ? 90 : (N >= 2048 ? 30 : 12), N / 45, 50, 140},  // hamlets
    };
    const i32 era = rg_era_people(year);
    const auto radius_of = [](i32 people) { return static_cast<i32>(5 + isqrt64(people) * (people > 15000 ? 47 : 36) / 100); };
    const auto add = [&](i32 x, i32 y, int rank, int kind) {
        Place p;
        p.x = x;
        p.y = y;
        p.rank = rank;
        p.kind = kind;
        const Tier& t = tiers[rank];
        const i32 base = t.people_lo + static_cast<i32>(h3(x, y, 95) % static_cast<u32>(t.people_hi - t.people_lo));
        const i32 era_pm = rank >= 2 ? 700 + (era - 700) / 3 : era; // villages change least
        p.people = base * era_pm / 1000 * (kind == kPlaceIndustrial ? 15 : 10) / 10;
        // A city's old core is dense (terraces to the edge of the old town): the wider ring only for the port, whose
        // land the water takes half of (at the towns' measure a city of 1905 built twice its people).
        // The later rings are thinner (semis, estates, closes): the ring widens with the start year after 1945.
        p.radius = kind == kPlacePort || p.people <= 15000 ? radius_of(p.people) : static_cast<i32>(5 + isqrt64(p.people) * (36 + clamp_of((year - 1945) / 10, 0, 8)) / 100);
        places.push_back(p);
    };
    // The port: a city on the main river's estuary, on its dry bank.
    if (mouth_x >= 0) {
        i32 bx = -1, by = -1;
        i64 best = -1;
        for (i32 r = 6; r <= sc(140) && bx < 0; r += 4)
            for (i32 k = 0; k < 32; ++k) {
                const i32 x = mouth_x - r + static_cast<i32>(h3(r, k, 97) % static_cast<u32>(r)), y = mouth_y + static_cast<i32>(h3(r, k, 98) % static_cast<u32>(2 * r + 1)) - r;
                if (!in_map(x, y) || x < margin || y < margin || y >= N - margin || (mark[ti(x, y)] & kMarkWater) != 0 || wet_near(x, y, 3)) continue;
                const i32 fl = flatness(x, y, 8);
                if (fl > 16) continue;
                const i64 sc_ = 1000 - fl * 30 - static_cast<i64>(abs_of(x - mouth_x) + abs_of(y - mouth_y)) * 2;
                if (sc_ > best) {
                    best = sc_;
                    bx = x;
                    by = y;
                }
            }
        if (bx >= 0) add(bx, by, 0, kPlacePort);
    }
    for (int rank = 0; rank < 4; ++rank) {
        int made = 0;
        for (const Place& p : places) made += p.rank == rank ? 1 : 0;
        for (const Cand& c : cand) {
            if (made >= tiers[rank].count) break;
            bool ok = true;
            for (const Place& p : places) {
                const i32 need = p.rank <= rank ? tiers[rank].apart : tiers[p.rank].apart / 2 + radius_of(tiers[rank].people_hi) / 2;
                if (max_of(abs_of(p.x - c.x), abs_of(p.y - c.y)) < max_of(need, p.radius + 12)) {
                    ok = false;
                    break;
                }
            }
            if (!ok) continue;
            if (rank <= 1 && !c.river && (h3(c.x, c.y, 99) % 3) != 0) continue; // towns stand by rivers, mostly
            int kind = c.river ? kPlaceRiver : (c.spring ? kPlaceSpringLine : kPlaceInland);
            // One market town by the moor's edge is the industrial town (mills and pits).
            if (rank == 1) {
                bool have = false;
                for (const Place& q : places) have = have || q.kind == kPlaceIndustrial;
                if (!have && c.x < moor_x(c.y) + sc(260) && c.x > moor_x(c.y) - sc(60)) kind = kPlaceIndustrial;
            }
            add(c.x, c.y, rank, kind);
            ++made;
        }
    }
    name_places();
}

void Gen::name_places() {
    for (std::size_t k = 0; k < places.size(); ++k) {
        places[k].name = rg_place_name(seed * 1000 + k, gseed);
        for (u64 again = 1; again < 50; ++again) {
            bool dup = false;
            for (std::size_t j = 0; j < k && !dup; ++j) dup = places[j].name == places[k].name;
            if (!dup) break;
            places[k].name = rg_place_name(seed * 1000 + k + 777 * again, gseed);
        }
    }
}

// Each place's ground eased level, so streets and houses stand (lowering and raising towards
// the middle's level, fading out at the edge; never at the water).
// Each place's ground eased towards its middle's level, so streets and houses stand: within the
// place the land keeps a fifth of its relief (a town on a hillside still climbs), fading out over
// a dozen tiles round its edge; never at the water.
void Gen::level_places() {
    for (const Place& p : places) {
        const i32 R = p.radius + 4, F = 12;
        const i32 base = hd[ci(p.x, p.y)];
        for (i32 y = max_of(1, p.y - R - F); y <= min_of(N - 1, p.y + R + F); ++y)
            for (i32 x = max_of(1, p.x - R - F); x <= min_of(N - 1, p.x + R + F); ++x) {
                const i32 d = static_cast<i32>(isqrt64(static_cast<i64>(x - p.x) * (x - p.x) + static_cast<i64>(y - p.y) * (y - p.y)));
                const i32 wgt = d <= R ? 820 : static_cast<i32>(820 - (d - R) * 820 / F);
                if (wgt <= 0) continue;
                bool wet = false;
                for (i32 j = y - 1; j <= y && !wet; ++j)
                    for (i32 i = x - 1; i <= x && !wet; ++i) wet = (mark[ti(i, j)] & kMarkWater) != 0;
                if (wet) continue;
                const i32 h = hd[ci(x, y)];
                hd[ci(x, y)] = max_of(h + (base - h) * wgt / 1024, (kSea + 1) * 10);
            }
    }
}

} // namespace wb::region_impl
