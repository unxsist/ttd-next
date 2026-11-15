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

void Gen::choose_places() {
    struct Cand {
        i64 score;
        i32 x, y;
    };
    std::vector<Cand> cand;
    const i32 S = 16;
    // Where water is near (a river or the coast), for the bonus: distance in cells.
    const i32 margin = max_of(S * 2, N / 40); // no place against the map's edge
    for (i32 y = margin; y < N - margin; y += S)
        for (i32 x = margin; x < N - margin; x += S) {
            const i32 jx = x + static_cast<i32>(h3(x, y, 91) % 8) - 4, jy = y + static_cast<i32>(h3(x, y, 92) % 8) - 4;
            if ((mark[ti(jx, jy)] & kMarkWater) != 0 || wet_near(jx, jy, 6)) continue;
            const i32 flat = flatness(jx, jy, 10);
            if (flat > 8) continue;
            i64 sc = 1000 - flat * 60 - hd[ci(jx, jy)] * 8;
            if (wet_near(jx, jy, 24)) sc += 400; // by a river or the sea
            if (coast[static_cast<std::size_t>(jy)] - jx < 120) sc += 200;
            sc += static_cast<i64>(h3(jx, jy, 93) % 300);
            cand.push_back(Cand{sc, jx, jy});
        }
    std::sort(cand.begin(), cand.end(), [](const Cand& a, const Cand& b) { return a.score != b.score ? a.score > b.score : (a.y != b.y ? a.y < b.y : a.x < b.x); });
    const i32 big = N / 4096 > 0 ? 1 : 0;
    struct Tier {
        int count;
        i32 apart; // from places of this rank or higher
        i32 people_lo, people_hi;
        i32 radius;
    };
    const Tier tiers[4] = {
        {big ? 3 : 2, N / 3, 20000, 40000, big ? 96 : 60},  // cities
        {big ? 11 : 5, N / 8, 1600, 3200, 20},  // market towns
        {big ? 46 : 16, N / 22, 280, 650, 9},  // villages
        {big ? 90 : 30, N / 45, 40, 110, 4},   // hamlets
    };
    for (int rank = 0; rank < 4; ++rank) {
        int made = 0;
        for (const Cand& c : cand) {
            if (made >= tiers[rank].count) break;
            bool ok = true;
            for (const Place& p : places) {
                const i32 need = p.rank <= rank ? tiers[rank].apart : tiers[p.rank].apart / 2 + tiers[rank].radius;
                if (max_of(abs_of(p.x - c.x), abs_of(p.y - c.y)) < need) {
                    ok = false;
                    break;
                }
            }
            if (!ok) continue;
            // One port city at most; the others inland (the land's trade comes to the coast).
            if (rank == 0) {
                int coastal = 0;
                for (const Place& q : places) coastal += q.rank == 0 && coast[static_cast<std::size_t>(q.y)] - q.x < N / 8 ? 1 : 0;
                if (coastal >= 1 && coast[static_cast<std::size_t>(c.y)] - c.x < N / 8) continue;
            }
            Place p;
            p.x = c.x;
            p.y = c.y;
            p.rank = rank;
            p.people = tiers[rank].people_lo + static_cast<i32>(h3(c.x, c.y, 95) % static_cast<u32>(tiers[rank].people_hi - tiers[rank].people_lo));
            p.radius = tiers[rank].radius + static_cast<i32>(h3(c.x, c.y, 96) % static_cast<u32>(max_of(1, tiers[rank].radius / 3)));
            places.push_back(p);
            ++made;
        }
    }
    for (std::size_t k = 0; k < places.size(); ++k) {
        places[k].name = rg_place_name(seed * 1000 + k, gseed);
        for (std::size_t j = 0; j < k; ++j)
            if (places[j].name == places[k].name) places[k].name = rg_place_name(seed * 1000 + k + 777, gseed);
    }
}

// Each place's ground eased level, so streets and houses stand (lowering and raising towards
// the middle's level, fading out at the edge; never at the water).
void Gen::level_places() {
    for (const Place& p : places) {
        const i32 r = p.radius + 6;
        const i32 base = hd[ci(p.x, p.y)];
        for (i32 y = max_of(1, p.y - r); y <= min_of(N - 1, p.y + r); ++y)
            for (i32 x = max_of(1, p.x - r); x <= min_of(N - 1, p.x + r); ++x) {
                const i32 d = max_of(abs_of(x - p.x), abs_of(y - p.y));
                const i32 wgt = d <= p.radius ? 1024 : static_cast<i32>(1024 - (d - p.radius) * 1024 / 7);
                if (wgt <= 0) continue;
                bool wet = false;
                for (i32 j = y - 1; j <= y && !wet; ++j)
                    for (i32 i = x - 1; i <= x && !wet; ++i) wet = (mark[ti(i, j)] & kMarkWater) != 0;
                if (wet) continue;
                const i32 h = hd[ci(x, y)];
                const i32 t = h + (base - h) * wgt / 1024;
                hd[ci(x, y)] = static_cast<i16>(max_of(t, kSea + 1));
            }
    }
}


} // namespace wb::region_impl
