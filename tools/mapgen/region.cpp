// region: a big county (2,048 or 4,096 tiles: 16 or 32 km) for aircraft and long lines
// (docs/core/api.md 21.5, docs/core/county.md "The region").
//
// Whole numbers only, keyed randomness: the same region from a seed on every machine. The land is
// regional (uplands with ridges and dales, rolling vale, a coastal plain and the sea along the east
// edge), drained by a river network found on the land itself (a trunk with tributaries, irregular
// meanders, weirs where the water steps down); places form a hierarchy (cities, market towns,
// villages, hamlets) spaced as real ones are, joined by roads by class (the game's own routed
// road tool, with bridges); woods lie in regions (tile forest, not objects), fields follow the
// roads and the lie of the land.
//
//   region --seed 3 --size 4096 --year 1930 --out content/maps/<name>.wbsave [--preview p.ppm] [--content content]
//
// The map is written as a compressed state (Sim::load_state): a 4,096 map as text would be
// 400 MB.
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

#include "wb/api.h"
#include "wb/balance.h"
#include "wb/command.h"
#include "wb/mapfile.h"
#include "wb/road.h"
#include "wb/text.h"
#include "wb/water.h"
#include "wb/world.h"

using namespace wb;

namespace {

// ---- Whole-number maths and keyed noise ------------------------------------------------------
u64 mix(u64 z) {
    z += 0x9E3779B97F4A7C15ull;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
}
u64 g_seed = 1;
u32 h3(i64 a, i64 b, i64 c) { return static_cast<u32>(mix(g_seed ^ mix(static_cast<u64>(a) * 0x100000001B3ull ^ mix(static_cast<u64>(b) + 0x632BE59BD9B4E019ull) ^ static_cast<u64>(c) * 0x9E3779B1ull))); }
i64 ease(i64 t) { // 0..1024 -> 0..1024, smooth
    t = std::clamp<i64>(t, 0, 1024);
    return t * t * (3 * 1024 - 2 * t) / (1024 * 1024);
}
// Value noise -1024..1024 on a lattice of `cell` (any unit).
i64 vnoise(i64 x, i64 y, i64 cell, i64 salt) {
    const i64 gx = (x >= 0 ? x : x - cell + 1) / cell, gy = (y >= 0 ? y : y - cell + 1) / cell;
    const i64 fx = ease((x - gx * cell) * 1024 / cell), fy = ease((y - gy * cell) * 1024 / cell);
    const auto v = [&](i64 ix, i64 iy) { return static_cast<i64>(h3(ix, iy, salt) & 2047) - 1024; };
    const i64 a = v(gx, gy) + (v(gx + 1, gy) - v(gx, gy)) * fx / 1024;
    const i64 b = v(gx, gy + 1) + (v(gx + 1, gy + 1) - v(gx, gy + 1)) * fx / 1024;
    return a + (b - a) * fy / 1024;
}
i64 fbm(i64 x, i64 y, i64 cell, int oct, i64 salt) {
    i64 sum = 0, amp = 1024, total = 0;
    for (int o = 0; o < oct && (cell >> o) >= 2; ++o) {
        sum += vnoise(x, y, cell >> o, salt + o * 131) * amp / 1024;
        total += amp;
        amp = amp * 55 / 100;
    }
    return total > 0 ? sum * 1024 / total : 0;
}
i64 hump(i64 d, i64 r) { // 1024 at 0, 0 from r on
    if (d >= r) return 0;
    const i64 u = 1024 - d * 1024 / r;
    return ease(u);
}
i64 isq(i64 v) { return isqrt64(v); }

double since(std::chrono::steady_clock::time_point t0) { return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); }
double rss_mb() {
    FILE* f = std::fopen("/proc/self/statm", "r");
    if (f == nullptr) return 0;
    long pages = 0, resident = 0;
    const int n = std::fscanf(f, "%ld %ld", &pages, &resident);
    std::fclose(f);
    return n == 2 ? static_cast<double>(resident) * 4096.0 / 1048576.0 : 0;
}

// ---- Names: our own, from short lists of old English place words ------------------------------
const char* kFirst[] = {"Ash", "Bram", "Cal", "Dun", "Elm", "Fen", "Gold", "Hart", "Ivy", "Kel", "Lark", "Mere", "Nor", "Oak", "Pen", "Rook",
                        "Sedge", "Thorn", "Wold", "Yarn", "Brack", "Cress", "Dove", "Fallow", "Hazel", "Lyn", "Marsh", "Rush", "Sand", "Wil",
                        "Alder", "Bur", "Cold", "Fox", "Holm", "Kings", "Long", "Mill", "Red", "Stan", "Wych", "Barrow", "Clay", "Ewe", "High"};
const char* kEnd[] = {"bury", "by", "combe", "den", "ford", "ham", "hurst", "ley", "mere", "stead", "ton", "well", "wick", "worth", "field",
                      "brook", "dale", "gate", "holt", "marsh", "minster", "port", "stow", "thorpe", "bridge"};
std::string place_name(u64 k) {
    const u32 a = h3(static_cast<i64>(k), 17, 901), b = h3(static_cast<i64>(k), 23, 902);
    std::string s = std::string(kFirst[a % (sizeof(kFirst) / sizeof(kFirst[0]))]) + kEnd[b % (sizeof(kEnd) / sizeof(kEnd[0]))];
    if (h3(static_cast<i64>(k), 5, 903) % 9 == 0) s = std::string(h3(static_cast<i64>(k), 6, 904) % 2 == 0 ? "Great " : "Little ") + s;
    return s;
}

// ---- The region ----------------------------------------------------------------------------
constexpr i32 kSea = 3; // the sea's level (core 4's convention: Marlvale's lower river)

enum TileMark : u8 { kMarkWater = 1, kMarkSea = 2, kMarkTown = 4, kMarkRoad = 8, kMarkWood = 16, kMarkField = 32, kMarkKeep = 64 };

struct Place {
    i32 x = 0, y = 0;
    int rank = 0;       // 0 city, 1 market town, 2 village, 3 hamlet
    i32 people = 0;
    i32 radius = 0;     // tiles of streets
    u32 town = kNoId;
    std::string name;
};

struct River {
    std::vector<i32> px, py; // path points, quarter tiles
    std::vector<i32> level;  // water level at each point
    std::vector<i32> width;  // tiles
};

struct Region {
    i32 N = 4096;
    i32 year = 1930;
    i32 hedge_share = 100; // per cent of the hedges a full region has (--hedges)
    u64 seed = 3;
    World w;
    std::vector<i16> hd;    // corner heights, decimetres, (N+1)^2
    std::vector<u8> mark;   // per tile
    std::vector<i32> coast; // per row: the first sea tile's x (N: no sea)
    std::vector<Place> places;
    std::vector<River> rivers;
    int failures = 0;
    std::vector<std::pair<std::string, double>> times;
    std::vector<std::string> log;

    std::size_t ci(i32 x, i32 y) const { return static_cast<std::size_t>(y) * static_cast<std::size_t>(N + 1) + static_cast<std::size_t>(x); }
    std::size_t ti(i32 x, i32 y) const { return static_cast<std::size_t>(y) * static_cast<std::size_t>(N) + static_cast<std::size_t>(x); }

    // ---- The land ----
    // Uplands: big humps in the west, ridged; a vale; a coastal plain falling to the sea in the east.
    struct Upland {
        i64 x, y, r, h;
    };
    std::vector<Upland> uplands;

    void lay_out_land() {
        coast.assign(static_cast<std::size_t>(N), N);
        for (i32 y = 0; y < N; ++y) {
            const i64 c = N - N / 7 + vnoise(y, 0, N / 5, 11) * N / 16 / 1024 + vnoise(y, 0, N / 20, 12) * N / 64 / 1024 + vnoise(y, 0, N / 80, 13) * N / 256 / 1024;
            coast[static_cast<std::size_t>(y)] = static_cast<i32>(std::clamp<i64>(c, N / 2, N - 8));
        }
        const int nu = N >= 4096 ? 3 : 2;
        for (int k = 0; k < nu; ++k) {
            Upland u;
            u.x = N / 10 + static_cast<i64>(h3(k, 1, 21) % static_cast<u32>(N * 4 / 10));
            u.y = N / 8 + static_cast<i64>(h3(k, 2, 22) % static_cast<u32>(N * 3 / 4));
            u.r = N / 6 + static_cast<i64>(h3(k, 3, 23) % static_cast<u32>(N / 6));
            u.h = 260 + static_cast<i64>(h3(k, 4, 24) % 200); // decimetres above the vale
            uplands.push_back(u);
        }
    }

    // The land before rivers, decimetres, at corner (x, y).
    i64 land_dm(i32 x, i32 y) const {
        i64 h = 90 + fbm(x, y, N / 6, 4, 31) * 60 / 1024 + vnoise(x, y, 24, 37) * 12 / 1024; // the vale: 9 m, rolling
        for (const Upland& u : uplands) {
            const i64 d = isq((x - u.x) * (x - u.x) + (y - u.y) * (y - u.y)) + vnoise(x, y, u.r / 2, 41) * u.r / 3 / 1024;
            const i64 m = hump(std::max<i64>(d, 0), u.r);
            if (m == 0) continue;
            const i64 ridge = 1024 - std::abs(vnoise(x, y, u.r / 3, 43)); // ridges and dales
            h += u.h * m / 1024 * (600 + 424 * ridge / 1024) / 1024 + fbm(x, y, 96, 3, 47) * 40 * m / 1024 / 1024;
        }
        // Towards the coast the land falls to a plain a few metres over the sea; some stretches end in cliffs.
        const i32 c = coast[static_cast<std::size_t>(std::clamp(y, 0, N - 1))];
        const i64 inland = c - x;
        if (inland < 0) return (kSea - 2) * 10;
        const bool cliffs = vnoise(y, 0, N / 12, 51) > 300;
        const i64 ramp = cliffs ? 6 : N / 24;
        const i64 plain = cliffs ? 150 + vnoise(x, y, 64, 53) * 40 / 1024 : 50 + std::min<i64>(inland, 60) * 1;
        const i64 t = std::min<i64>(1024, inland * 1024 / ramp);
        const i64 far = std::min<i64>(1024, inland * 1024 / (N / 5));
        const i64 base = plain + (h - plain) * far / 1024;
        return 40 + (base - 40) * t / 1024;
    }

    void shape_land() {
        hd.assign(static_cast<std::size_t>(N + 1) * static_cast<std::size_t>(N + 1), 0);
        // The slow part of the field on a coarse grid (every 4 tiles), the fine part at each corner.
        const i32 G = N / 4 + 1;
        std::vector<i32> coarse(static_cast<std::size_t>(G) * static_cast<std::size_t>(G));
        for (i32 j = 0; j < G; ++j)
            for (i32 i = 0; i < G; ++i) coarse[static_cast<std::size_t>(j) * static_cast<std::size_t>(G) + static_cast<std::size_t>(i)] = static_cast<i32>(land_dm(std::min(i * 4, N), std::min(j * 4, N)));
        for (i32 y = 0; y <= N; ++y) {
            const i32 j = std::min(y / 4, G - 2), fy = y - j * 4;
            for (i32 x = 0; x <= N; ++x) {
                const i32 i = std::min(x / 4, G - 2), fx = x - i * 4;
                const auto c = [&](i32 a, i32 b) { return coarse[static_cast<std::size_t>(b) * static_cast<std::size_t>(G) + static_cast<std::size_t>(a)]; };
                const i64 a0 = c(i, j) * (4 - fx) + c(i + 1, j) * fx, a1 = c(i, j + 1) * (4 - fx) + c(i + 1, j + 1) * fx;
                i64 h = (a0 * (4 - fy) + a1 * fy) / 16 + vnoise(x, y, 6, 61) * 5 / 1024;
                if (x >= coast[static_cast<std::size_t>(std::min(y, N - 1))]) h = (kSea - 2) * 10;
                hd[ci(x, y)] = static_cast<i16>(std::clamp<i64>(h, 0, 580));
            }
        }
    }

    // ---- Rivers: the land's own drainage, on cells of 8 tiles ----
    void find_rivers() {
        const i32 S = 8, G = N / S;
        const std::size_t n = static_cast<std::size_t>(G) * static_cast<std::size_t>(G);
        std::vector<i32> h(n), fill(n);
        std::vector<i32> recv(n, -1);
        std::vector<u8> done(n, 0);
        for (i32 j = 0; j < G; ++j)
            for (i32 i = 0; i < G; ++i) h[static_cast<std::size_t>(j * G + i)] = hd[ci(i * S + S / 2, j * S + S / 2)];
        // Priority flood from the outlets: the sea and the map's edges.
        std::vector<u64> heap;
        const auto push = [&](i32 v, i32 c) {
            heap.push_back((static_cast<u64>(static_cast<u32>(v + 100000)) << 32) | static_cast<u32>(c));
            std::push_heap(heap.begin(), heap.end(), std::greater<u64>());
        };
        for (i32 j = 0; j < G; ++j)
            for (i32 i = 0; i < G; ++i) {
                const bool sea = i * S + S / 2 >= coast[static_cast<std::size_t>(j * S + S / 2)];
                if (sea || i == 0 || j == 0 || j == G - 1 || i == G - 1) {
                    const std::size_t c = static_cast<std::size_t>(j * G + i);
                    fill[c] = sea ? 0 : h[c];
                    done[c] = 1;
                    push(fill[c], static_cast<i32>(c));
                }
            }
        std::vector<i32> order;
        order.reserve(n);
        static const i32 dx[8] = {1, -1, 0, 0, 1, 1, -1, -1};
        static const i32 dy[8] = {0, 0, 1, -1, 1, -1, 1, -1};
        while (!heap.empty()) {
            std::pop_heap(heap.begin(), heap.end(), std::greater<u64>());
            const i32 c = static_cast<i32>(heap.back() & 0xFFFFFFFFu);
            heap.pop_back();
            order.push_back(c);
            const i32 i = c % G, j = c / G;
            for (int k = 0; k < 8; ++k) {
                const i32 a = i + dx[k], b = j + dy[k];
                if (a < 0 || b < 0 || a >= G || b >= G) continue;
                const std::size_t nc = static_cast<std::size_t>(b * G + a);
                if (done[nc]) continue;
                done[nc] = 1;
                fill[nc] = std::max(h[nc], fill[static_cast<std::size_t>(c)] + 1);
                recv[nc] = c;
                push(fill[nc], static_cast<i32>(nc));
            }
        }
        // Flow: every cell drains to its receiver; accumulate from the top of the order down.
        std::vector<i32> acc(n, 1), dist(n, 0);
        for (std::size_t k = order.size(); k-- > 0;) {
            const i32 c = order[k];
            if (recv[static_cast<std::size_t>(c)] >= 0) acc[static_cast<std::size_t>(recv[static_cast<std::size_t>(c)])] += acc[static_cast<std::size_t>(c)];
        }
        for (const i32 c : order)
            if (recv[static_cast<std::size_t>(c)] >= 0) dist[static_cast<std::size_t>(c)] = dist[static_cast<std::size_t>(recv[static_cast<std::size_t>(c)])] + 1;
        const i32 thr = std::max(150, static_cast<i32>(n / 350)); // a basin of about 3 km2 makes a stream
        // Sources: river cells that no river cell drains into; the longest is traced first (the trunk).
        std::vector<i32> up(n, 0);
        for (std::size_t c = 0; c < n; ++c)
            if (acc[c] >= thr && recv[c] >= 0) ++up[static_cast<std::size_t>(recv[c])];
        std::vector<i32> sources;
        for (std::size_t c = 0; c < n; ++c)
            if (acc[c] >= thr && up[c] == 0) sources.push_back(static_cast<i32>(c));
        std::sort(sources.begin(), sources.end(), [&](i32 a, i32 b) { return dist[static_cast<std::size_t>(a)] != dist[static_cast<std::size_t>(b)] ? dist[static_cast<std::size_t>(a)] > dist[static_cast<std::size_t>(b)] : a < b; });
        std::vector<i32> owner(n, -1);  // the river that claimed a cell
        std::vector<i32> owner_at(n, 0); // and its index there
        for (const i32 src : sources) {
            std::vector<i32> cells;
            i32 c = src;
            i32 join = -1;
            while (c >= 0) {
                if (owner[static_cast<std::size_t>(c)] >= 0) {
                    join = c;
                    break;
                }
                cells.push_back(c);
                const i32 i = c % G, j = c / G;
                if (i * S + S / 2 >= coast[static_cast<std::size_t>(j * S + S / 2)]) break; // into the sea
                c = recv[static_cast<std::size_t>(c)];
            }
            if (cells.size() < 6) continue;
            River r;
            // Cell centres, then smoothed (Chaikin) and wandered sideways by noise: irregular meanders.
            std::vector<i64> qx, qy;
            for (const i32 cc : cells) {
                qx.push_back((cc % G) * S * 4 + S * 2);
                qy.push_back((cc / G) * S * 4 + S * 2);
            }
            if (join >= 0) {
                qx.push_back((join % G) * S * 4 + S * 2);
                qy.push_back((join / G) * S * 4 + S * 2);
            }
            for (int pass = 0; pass < 3; ++pass) {
                std::vector<i64> nx, ny;
                nx.push_back(qx.front());
                ny.push_back(qy.front());
                for (std::size_t k = 0; k + 1 < qx.size(); ++k) {
                    nx.push_back((3 * qx[k] + qx[k + 1]) / 4);
                    ny.push_back((3 * qy[k] + qy[k + 1]) / 4);
                    nx.push_back((qx[k] + 3 * qx[k + 1]) / 4);
                    ny.push_back((qy[k] + 3 * qy[k + 1]) / 4);
                }
                nx.push_back(qx.back());
                ny.push_back(qy.back());
                qx.swap(nx);
                qy.swap(ny);
            }
            // Resample to a point every quarter tile... every tile (4 quarters), wandering sideways.
            const u32 rid = static_cast<u32>(rivers.size());
            i64 s = 0;
            for (std::size_t k = 0; k + 1 < qx.size(); ++k) {
                const i64 ax = qx[k], ay = qy[k], bx = qx[k + 1], by = qy[k + 1];
                const i64 len = std::max<i64>(1, isq((bx - ax) * (bx - ax) + (by - ay) * (by - ay)));
                for (i64 t = 0; t < len; t += 4) {
                    const i64 x = ax + (bx - ax) * t / len, y = ay + (by - ay) * t / len;
                    const std::size_t cell = static_cast<std::size_t>(std::clamp<i64>(y / (S * 4), 0, G - 1) * G + std::clamp<i64>(x / (S * 4), 0, G - 1));
                    const i32 wdt = static_cast<i32>(std::clamp<i64>(1 + isq(acc[cell]) / 40, 1, 8)); // width by catchment: a brook 8 m, the trunk 64 m
                    // Meander: a sideways wander whose wavelength and swing change along the river.
                    const i64 amp = (wdt * 4 + 6) * 4;
                    const i64 off = (vnoise(s, rid, 90 + wdt * 30, 71) + vnoise(s, rid, 23, 72) / 3) * amp / 1024;
                    const i64 nxv = -(by - ay) * 1024 / len, nyv = (bx - ax) * 1024 / len;
                    const bool near_end = k + 2 >= qx.size() || k < 2;
                    const i64 o = near_end ? 0 : off;
                    r.px.push_back(static_cast<i32>(std::clamp<i64>(x + nxv * o / 1024, 0, N * 4 - 1)));
                    r.py.push_back(static_cast<i32>(std::clamp<i64>(y + nyv * o / 1024, 0, N * 4 - 1)));
                    r.width.push_back(wdt);
                    s += 4;
                }
            }
            // Into the sea: the last stretch widens to an estuary, three times the river's width at the mouth.
            if (join < 0 && !r.width.empty()) {
                const i32 n_pts = static_cast<i32>(r.width.size());
                const i32 M = std::min(n_pts, 80);
                const i32 w_end = std::min(18, r.width.back() * 3 + 2);
                for (i32 k = n_pts - M; k < n_pts; ++k) {
                    const i32 t = k - (n_pts - M);
                    r.width[static_cast<std::size_t>(k)] = std::max(r.width[static_cast<std::size_t>(k)], r.width[static_cast<std::size_t>(n_pts - M)] + (w_end - r.width[static_cast<std::size_t>(n_pts - M)]) * t * t / (M * M));
                }
            }
            for (const i32 cc : cells) {
                owner[static_cast<std::size_t>(cc)] = static_cast<i32>(rid);
                owner_at[static_cast<std::size_t>(cc)] = 0;
            }
            // Levels: falling with the land, at most a metre at a weir, weirs 8 tiles apart at least;
            // a tributary meets its river at the river's level there.
            const i32 n_pts = static_cast<i32>(r.px.size());
            r.level.assign(static_cast<std::size_t>(n_pts), kSea);
            i32 lv = -1, last_drop = -100;
            for (i32 k = 0; k < n_pts; ++k) {
                const i32 tx = std::clamp(r.px[static_cast<std::size_t>(k)] / 4, 0, N - 1), ty = std::clamp(r.py[static_cast<std::size_t>(k)] / 4, 0, N - 1);
                const i32 ground = hd[ci(tx, ty)] / 10 - 1;
                if (lv < 0) lv = std::max(kSea, ground);
                else if (ground < lv && k - last_drop >= 8) {
                    --lv;
                    last_drop = k;
                }
                r.level[static_cast<std::size_t>(k)] = std::max(lv, kSea);
            }
            if (join >= 0) { // meet the river it joins at that river's level
                const i32 other = owner[static_cast<std::size_t>(join)];
                const River& o = rivers[static_cast<std::size_t>(other)];
                const i32 jx = (join % G) * S * 4 + S * 2, jy = (join / G) * S * 4 + S * 2;
                i32 best = 0;
                i64 bd = -1;
                for (std::size_t k = 0; k < o.px.size(); ++k) {
                    const i64 d = static_cast<i64>(o.px[k] - jx) * (o.px[k] - jx) + static_cast<i64>(o.py[k] - jy) * (o.py[k] - jy);
                    if (bd < 0 || d < bd) {
                        bd = d;
                        best = static_cast<i32>(k);
                    }
                }
                const i32 meet = o.level[static_cast<std::size_t>(best)];
                for (i32& l : r.level) l = std::max(l, meet);
                // Step down to it near the mouth when it is still higher there, a weir every 8 points.
                for (i32 k = n_pts - 1, want = meet; k >= 0; --k) {
                    if (r.level[static_cast<std::size_t>(k)] <= want) break;
                    r.level[static_cast<std::size_t>(k)] = want;
                    if ((n_pts - 1 - k) % 8 == 7) ++want;
                }
            }
            rivers.push_back(std::move(r));
            if (rivers.size() >= 60) break;
        }
    }

    // Carve every river: water tiles, a bed, banks at the water, a valley falling to them.
    void carve_rivers() {
        const std::size_t nc = hd.size();
        std::vector<i32> best_d(nc, 1 << 30); // quarter tiles, squared
        std::vector<i16> best_l(nc, 0);
        std::vector<u8> best_w(nc, 0);
        std::vector<i32> tile_level(mark.size(), -1);
        std::vector<i32> tile_d(mark.size(), 1 << 30);
        for (const River& r : rivers) {
            for (std::size_t k = 0; k < r.px.size(); ++k) {
                const i32 px = r.px[k], py = r.py[k], wdt = r.width[k], lv = r.level[k];
                const i32 reach = wdt + 10; // tiles of valley each side
                const i32 cx0 = std::max(0, px / 4 - reach), cx1 = std::min(N, px / 4 + reach + 1);
                const i32 cy0 = std::max(0, py / 4 - reach), cy1 = std::min(N, py / 4 + reach + 1);
                for (i32 y = cy0; y <= cy1; ++y)
                    for (i32 x = cx0; x <= cx1; ++x) {
                        const i32 ddx = x * 4 - px, ddy = y * 4 - py;
                        const i32 d2 = ddx * ddx + ddy * ddy;
                        const std::size_t c = ci(x, y);
                        if (d2 < best_d[c] || (d2 == best_d[c] && lv < best_l[c])) {
                            best_d[c] = d2;
                            best_l[c] = static_cast<i16>(lv);
                            best_w[c] = static_cast<u8>(wdt);
                        }
                        if (x < N && y < N) { // the tile's centre
                            const i32 tdx = x * 4 + 2 - px, tdy = y * 4 + 2 - py;
                            const i32 t2 = tdx * tdx + tdy * tdy;
                            const std::size_t t = ti(x, y);
                            if (t2 * 4 <= wdt * wdt * 16 && t2 < tile_d[t]) {
                                tile_d[t] = t2;
                                tile_level[t] = lv;
                            }
                        }
                    }
            }
        }
        for (std::size_t c = 0; c < nc; ++c) {
            if (best_d[c] == (1 << 30)) continue;
            const i32 d4 = static_cast<i32>(isq(best_d[c])); // quarter tiles
            const i32 lv = best_l[c], wdt = best_w[c];
            const i32 half4 = wdt * 2; // half the width, quarter tiles
            i32 h = hd[c] / 10;
            if (d4 <= half4 - 2) h = lv - (wdt >= 3 ? 2 : 1);
            else if (d4 <= half4 + 2) h = std::min(h, lv);
            else h = std::min(h, lv + 1 + (d4 - half4 - 2) / 6); // the valley side: a metre for each 1.5 tiles
            hd[c] = static_cast<i16>(std::clamp(h, 0, 58) * 10);
        }
        for (std::size_t t = 0; t < mark.size(); ++t)
            if (tile_level[t] >= 0) {
                mark[t] |= kMarkWater;
                w.map.tile_at(static_cast<u32>(t)).water_level = static_cast<i8>(tile_level[t]);
            }
    }

    // Whole metres; no edge steeper than the core allows (lowering only, so the water stays put).
    void settle_heights() {
        for (std::size_t c = 0; c < hd.size(); ++c) hd[c] = static_cast<i16>((hd[c] + 5) / 10);
        const i32 S = kMaxCornerStep;
        for (int pass = 0; pass < 3; ++pass) {
            for (i32 y = 0; y <= N; ++y)
                for (i32 x = 1; x <= N; ++x) hd[ci(x, y)] = static_cast<i16>(std::min<i32>(hd[ci(x, y)], hd[ci(x - 1, y)] + S));
            for (i32 y = 0; y <= N; ++y)
                for (i32 x = N - 1; x >= 0; --x) hd[ci(x, y)] = static_cast<i16>(std::min<i32>(hd[ci(x, y)], hd[ci(x + 1, y)] + S));
            for (i32 y = 1; y <= N; ++y)
                for (i32 x = 0; x <= N; ++x) hd[ci(x, y)] = static_cast<i16>(std::min<i32>(hd[ci(x, y)], hd[ci(x, y - 1)] + S));
            for (i32 y = N - 1; y >= 0; --y)
                for (i32 x = 0; x <= N; ++x) hd[ci(x, y)] = static_cast<i16>(std::min<i32>(hd[ci(x, y)], hd[ci(x, y + 1)] + S));
        }
    }

    // The sea: core 4's convention (Ground::Water, water level kSea, ground_var's work bits kWorkSea),
    // a metre or two deep at the shore and three a few tiles out; sand on the shore.
    void lay_sea() {
        for (i32 y = 0; y < N; ++y) {
            const i32 c = coast[static_cast<std::size_t>(y)];
            for (i32 x = c; x < N; ++x) mark[ti(x, y)] |= kMarkWater | kMarkSea;
        }
        for (i32 y = 0; y <= N; ++y)
            for (i32 x = 0; x <= N; ++x) {
                const i32 c = std::min(coast[static_cast<std::size_t>(std::min(y, N - 1))], y > 0 ? coast[static_cast<std::size_t>(y - 1)] : N);
                const i32 out = x - c; // tiles out to sea
                if (out >= 0) hd[ci(x, y)] = static_cast<i16>(out <= 1 ? kSea - 1 : (out <= 3 ? kSea - 2 : kSea - 3));
                else hd[ci(x, y)] = static_cast<i16>(std::max<i32>(hd[ci(x, y)], kSea + 1)); // dry land stands a metre over the sea
            }
    }

    // ---- Writing the land into the map ----
    void write_land() {
        Map& m = w.map;
        for (i32 y = 0; y <= N; ++y)
            for (i32 x = 0; x <= N; ++x) m.set_corner(x, y, hd[ci(x, y)]);
        for (i32 y = 0; y < N; ++y)
            for (i32 x = 0; x < N; ++x) {
                Tile& t = m.tile(x, y);
                const u8 mk = mark[ti(x, y)];
                if ((mk & kMarkSea) != 0) {
                    t.ground = static_cast<u8>(Ground::Water);
                    t.water_level = static_cast<i8>(kSea);
                    t.ground_var = static_cast<u8>((t.ground_var & 0xF0) | kWorkSea);
                } else if ((mk & kMarkWater) != 0) {
                    t.ground = static_cast<u8>(Ground::Water);
                } else {
                    t.water_level = kNoWater;
                    t.ground = static_cast<u8>(Ground::Grass);
                    t.ground_var = static_cast<u8>((h3(x / 3, y / 3, 81) & 15) << 4);
                }
            }
        // Water tiles must sit over land lower than their surface; dry tiles beside water above it.
        for (i32 y = 0; y < N; ++y)
            for (i32 x = 0; x < N; ++x) {
                Tile& t = m.tile(x, y);
                if (t.ground != static_cast<u8>(Ground::Water)) {
                    // A beach where the sea is near.
                    const i32 c = coast[static_cast<std::size_t>(y)];
                    if (c - x <= 2 && c - x >= 1 && m.corner(x, y) <= kSea + 2) t.ground = static_cast<u8>(Ground::Sand);
                    continue;
                }
                const i32 lo = std::min(std::min(m.corner(x, y), m.corner(x + 1, y)), std::min(m.corner(x, y + 1), m.corner(x + 1, y + 1)));
                if (lo >= t.water_level) { // nothing below the surface: lower the corners that are not someone's bank
                    for (int k = 0; k < 4; ++k) {
                        const i32 cx = x + (k & 1), cy = y + (k >> 1);
                        if (m.corner(cx, cy) >= t.water_level) hd[ci(cx, cy)] = static_cast<i16>(t.water_level - 1);
                    }
                }
            }
        // Those beds may have made an edge too steep: lower what stands over them, and write again.
        const i32 S = kMaxCornerStep;
        for (int pass = 0; pass < 2; ++pass) {
            for (i32 y = 0; y <= N; ++y)
                for (i32 x = 1; x <= N; ++x) hd[ci(x, y)] = static_cast<i16>(std::min<i32>(hd[ci(x, y)], hd[ci(x - 1, y)] + S));
            for (i32 y = 0; y <= N; ++y)
                for (i32 x = N - 1; x >= 0; --x) hd[ci(x, y)] = static_cast<i16>(std::min<i32>(hd[ci(x, y)], hd[ci(x + 1, y)] + S));
            for (i32 y = 1; y <= N; ++y)
                for (i32 x = 0; x <= N; ++x) hd[ci(x, y)] = static_cast<i16>(std::min<i32>(hd[ci(x, y)], hd[ci(x, y - 1)] + S));
            for (i32 y = N - 1; y >= 0; --y)
                for (i32 x = 0; x <= N; ++x) hd[ci(x, y)] = static_cast<i16>(std::min<i32>(hd[ci(x, y)], hd[ci(x, y + 1)] + S));
        }
        for (i32 y = 0; y <= N; ++y)
            for (i32 x = 0; x <= N; ++x)
                if (m.corner(x, y) != hd[ci(x, y)]) m.set_corner(x, y, hd[ci(x, y)]);
    }

    // ---- Places: a hierarchy, spaced as real ones are ----
    i32 flatness(i32 x, i32 y, i32 r) const { // highest minus lowest corner round a tile
        i32 lo = 999, hi = -999;
        for (i32 j = std::max(0, y - r); j <= std::min(N, y + r); j += 2)
            for (i32 i = std::max(0, x - r); i <= std::min(N, x + r); i += 2) {
                lo = std::min<i32>(lo, hd[ci(i, j)]);
                hi = std::max<i32>(hi, hd[ci(i, j)]);
            }
        return hi - lo;
    }
    bool wet_near(i32 x, i32 y, i32 r) const {
        for (i32 j = std::max(0, y - r); j < std::min(N, y + r + 1); ++j)
            for (i32 i = std::max(0, x - r); i < std::min(N, x + r + 1); ++i)
                if ((mark[ti(i, j)] & kMarkWater) != 0) return true;
        return false;
    }

    void choose_places() {
        struct Cand {
            i64 score;
            i32 x, y;
        };
        std::vector<Cand> cand;
        const i32 S = 16;
        // Where water is near (a river or the coast), for the bonus: distance in cells.
        const i32 margin = std::max(S * 2, N / 40); // no place against the map's edge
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
                    if (std::max(std::abs(p.x - c.x), std::abs(p.y - c.y)) < need) {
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
                p.radius = tiers[rank].radius + static_cast<i32>(h3(c.x, c.y, 96) % static_cast<u32>(std::max(1, tiers[rank].radius / 3)));
                places.push_back(p);
                ++made;
            }
        }
        for (std::size_t k = 0; k < places.size(); ++k) {
            places[k].name = place_name(seed * 1000 + k);
            for (std::size_t j = 0; j < k; ++j)
                if (places[j].name == places[k].name) places[k].name = place_name(seed * 1000 + k + 777);
        }
    }

    // Each place's ground eased level, so streets and houses stand (lowering and raising towards
    // the middle's level, fading out at the edge; never at the water).
    void level_places() {
        for (const Place& p : places) {
            const i32 r = p.radius + 6;
            const i32 base = hd[ci(p.x, p.y)];
            for (i32 y = std::max(1, p.y - r); y <= std::min(N - 1, p.y + r); ++y)
                for (i32 x = std::max(1, p.x - r); x <= std::min(N - 1, p.x + r); ++x) {
                    const i32 d = std::max(std::abs(x - p.x), std::abs(y - p.y));
                    const i32 wgt = d <= p.radius ? 1024 : static_cast<i32>(1024 - (d - p.radius) * 1024 / 7);
                    if (wgt <= 0) continue;
                    bool wet = false;
                    for (i32 j = y - 1; j <= y && !wet; ++j)
                        for (i32 i = x - 1; i <= x && !wet; ++i) wet = (mark[ti(i, j)] & kMarkWater) != 0;
                    if (wet) continue;
                    const i32 h = hd[ci(x, y)];
                    const i32 t = h + (base - h) * wgt / 1024;
                    hd[ci(x, y)] = static_cast<i16>(std::max(t, kSea + 1));
                }
        }
    }

    // A way between two tiles over 16-tile cells, 8 directions, costing climbs, woods and water;
    // returned as tiles every few cells (the ends exact), smoothed so bends are gentle.
    std::vector<std::pair<i32, i32>> coarse_way(i32 ax, i32 ay, i32 bx, i32 by) const {
        const i32 C = 16, G = N / C;
        const auto cell_h = [&](i32 i, i32 j) { return static_cast<i32>(hd[ci(std::min(i * C + C / 2, N), std::min(j * C + C / 2, N))]); };
        const auto cell_cost = [&](i32 i, i32 j) {
            const i32 x = std::min(i * C + C / 2, N - 1), y = std::min(j * C + C / 2, N - 1);
            const u8 mk = mark[ti(x, y)];
            i32 c = 0;
            if ((mk & kMarkSea) != 0) return -1;
            if ((mk & kMarkWater) != 0) c += 60;
            if (static_cast<const Map&>(w.map).tile(x, y).ground == static_cast<u8>(Ground::ForestFloor)) c += 12;
            return c;
        };
        const i32 si = std::clamp(ax / C, 0, G - 1), sj = std::clamp(ay / C, 0, G - 1), ei = std::clamp(bx / C, 0, G - 1), ej = std::clamp(by / C, 0, G - 1);
        const std::size_t n = static_cast<std::size_t>(G) * static_cast<std::size_t>(G);
        std::vector<i32> dist(n, 1 << 30), from(n, -1);
        std::vector<u64> heap;
        const auto push = [&](i32 d, i32 c) {
            heap.push_back((static_cast<u64>(static_cast<u32>(d)) << 32) | static_cast<u32>(c));
            std::push_heap(heap.begin(), heap.end(), std::greater<u64>());
        };
        const i32 s0 = sj * G + si, e0 = ej * G + ei;
        dist[static_cast<std::size_t>(s0)] = 0;
        push(0, s0);
        static const i32 dx[8] = {1, -1, 0, 0, 1, 1, -1, -1}, dy[8] = {0, 0, 1, -1, 1, -1, 1, -1};
        while (!heap.empty()) {
            std::pop_heap(heap.begin(), heap.end(), std::greater<u64>());
            const i32 d = static_cast<i32>(heap.back() >> 32), c = static_cast<i32>(heap.back() & 0xFFFFFFFFu);
            heap.pop_back();
            if (d != dist[static_cast<std::size_t>(c)]) continue;
            if (c == e0) break;
            const i32 i = c % G, j = c / G;
            for (int k = 0; k < 8; ++k) {
                const i32 ni = i + dx[k], nj = j + dy[k];
                if (ni < 0 || nj < 0 || ni >= G || nj >= G) continue;
                const i32 cc = cell_cost(ni, nj);
                if (cc < 0) continue;
                const i32 step = k < 4 ? 10 : 14;
                const i32 climb = std::abs(cell_h(ni, nj) - cell_h(i, j));
                const i32 nd = d + step + cc + climb * climb * 3;
                const std::size_t nc = static_cast<std::size_t>(nj * G + ni);
                if (nd < dist[nc]) {
                    dist[nc] = nd;
                    from[nc] = c;
                    push(nd, static_cast<i32>(nc));
                }
            }
        }
        std::vector<std::pair<i32, i32>> cells;
        if (from[static_cast<std::size_t>(e0)] < 0 && e0 != s0) return {{ax, ay}, {bx, by}};
        for (i32 c = e0; c >= 0; c = from[static_cast<std::size_t>(c)]) cells.emplace_back((c % G) * C + C / 2, (c / G) * C + C / 2);
        std::reverse(cells.begin(), cells.end());
        // Smooth (a running mean of five) and keep every fifth cell: waypoints about 80 tiles apart.
        std::vector<std::pair<i32, i32>> out;
        out.emplace_back(ax, ay);
        for (std::size_t k = 5; k + 3 < cells.size(); k += 5) {
            i64 sx = 0, sy = 0, m = 0;
            for (std::size_t q = k >= 2 ? k - 2 : 0; q <= k + 2 && q < cells.size(); ++q, ++m) {
                sx += cells[q].first;
                sy += cells[q].second;
            }
            out.emplace_back(static_cast<i32>(sx / m), static_cast<i32>(sy / m));
        }
        out.emplace_back(bx, by);
        return out;
    }

    // A road from tile a to tile b as an evenly interleaved staircase (Bresenham over tiles, each
    // tile one arm in and one out), joined to what is there at both ends.
    Command staircase(i32 ax, i32 ay, i32 bx, i32 by, i32 cls, i32 surface) const {
        std::vector<std::pair<i32, i32>> pts;
        const i32 dx = std::abs(bx - ax), dy = std::abs(by - ay), sx = bx > ax ? 1 : -1, sy = by > ay ? 1 : -1;
        i32 x = ax, y = ay;
        i64 err = 0;
        pts.emplace_back(x, y);
        // 4-connected: each step moves along x or along y, whichever keeps closest to the line.
        while (x != bx || y != by) {
            const i64 ex = err + dy; // error after a step along x
            const i64 ey = err - dx; // ... along y
            if (y == by || (x != bx && std::abs(ex) <= std::abs(ey))) {
                x += sx;
                err = ex;
            } else {
                y += sy;
                err = ey;
            }
            pts.emplace_back(x, y);
        }
        std::vector<RoadItem> items;
        for (std::size_t k = 0; k < pts.size(); ++k) {
            RoadItem it;
            it.x = pts[k].first;
            it.y = pts[k].second;
            for (const std::size_t n : {k - 1, k + 1}) {
                if (n >= pts.size()) continue;
                const i32 ddx = pts[n].first - it.x, ddy = pts[n].second - it.y;
                it.arms = static_cast<u8>(it.arms | (ddy < 0 ? 1 : ddx > 0 ? 2 : ddy > 0 ? 4 : 8));
            }
            items.push_back(it);
        }
        return cmd::build_road(items, cls, surface);
    }

    // ---- Roads between the places, by class, with the game's own routed road tool ----
    void road_network() {
        struct Edge {
            i64 d;
            int a, b;
        };
        std::vector<Edge> edges;
        const int n = static_cast<int>(places.size());
        // Each place to its nearest place of a higher rank, and to its two nearest of the same rank.
        for (int i = 0; i < n; ++i) {
            const Place& p = places[static_cast<std::size_t>(i)];
            int best_up = -1;
            i64 best_up_d = -1;
            std::vector<std::pair<i64, int>> same;
            for (int j = 0; j < n; ++j) {
                if (j == i) continue;
                const Place& q = places[static_cast<std::size_t>(j)];
                const i64 d = isq(static_cast<i64>(p.x - q.x) * (p.x - q.x) + static_cast<i64>(p.y - q.y) * (p.y - q.y));
                if (q.rank < p.rank && (best_up < 0 || d < best_up_d)) {
                    best_up = j;
                    best_up_d = d;
                }
                if (q.rank == p.rank) same.emplace_back(d, j);
            }
            if (best_up >= 0) edges.push_back(Edge{best_up_d, std::min(i, best_up), std::max(i, best_up)});
            std::sort(same.begin(), same.end());
            const int keep = p.rank == 0 ? 2 : (p.rank == 1 ? 1 : 0); // cities to two cities, towns to the nearest town
            for (int k = 0; k < keep && k < static_cast<int>(same.size()); ++k) edges.push_back(Edge{same[static_cast<std::size_t>(k)].first, std::min(i, same[static_cast<std::size_t>(k)].second), std::max(i, same[static_cast<std::size_t>(k)].second)});
        }
        std::sort(edges.begin(), edges.end(), [](const Edge& a, const Edge& b) { return a.d != b.d ? a.d < b.d : (a.a != b.a ? a.a < b.a : a.b < b.b); });
        edges.erase(std::unique(edges.begin(), edges.end(), [](const Edge& a, const Edge& b) { return a.a == b.a && a.b == b.b; }), edges.end());
        // The big roads first, so the small ones join them.
        std::stable_sort(edges.begin(), edges.end(), [&](const Edge& a, const Edge& b) {
            return std::max(places[static_cast<std::size_t>(a.a)].rank, places[static_cast<std::size_t>(a.b)].rank) < std::max(places[static_cast<std::size_t>(b.a)].rank, places[static_cast<std::size_t>(b.b)].rank);
        });
        int built = 0, failed = 0;
        i64 tiles = 0;
        for (const Edge& e : edges) {
            const Place& a = places[static_cast<std::size_t>(e.a)];
            const Place& b = places[static_cast<std::size_t>(e.b)];
            const int rank = std::max(a.rank, b.rank);
            tool::RoadDragOptions opt;
            opt.route = true;
            opt.bridges = true;
            opt.cls = rank <= 1 ? kRoadMain : (rank == 2 ? kRoadStreet : kRoadLane);
            opt.surface = rank <= 1 ? (year >= 1925 ? kSurfaceTarmac : kSurfaceSetts) : (rank == 2 ? kSurfaceGravel : kSurfaceEarth);
            // Waypoints from a coarse search on 16-tile cells (8 directions): the way costs more up and
            // down hill, through woods and over water, so the road follows valleys and the lie of the
            // land; then the road tool lays it from waypoint to waypoint.
            std::vector<std::pair<i32, i32>> way = coarse_way(a.x, a.y, b.x, b.y);
            i32 px = a.x, py = a.y;
            bool ok = true;
            for (std::size_t k = 1; k < way.size() && ok; ++k) {
                const i32 qx = way[k].first, qy = way[k].second;
                if (k + 1 < way.size() && (mark[ti(qx, qy)] & kMarkWater) != 0) continue; // no waypoint in the water
                // First as an even staircase (a step east, a step north, ...): the engine draws that
                // as a straight slant road. Where it meets water or a building, the routed drag.
                Command c = staircase(px, py, qx, qy, opt.cls, opt.surface);
                CmdResult r = w.plan(c).ok() ? w.execute(c) : CmdResult{};
                if (!r.ok() || c.ext.empty()) {
                    c = tool::drag_road(w.map, px, py, qx, qy, opt);
                    r = w.execute(c);
                }
                if (r.ok()) {
                    tiles += static_cast<i64>(c.ext.size() / 3);
                    px = qx;
                    py = qy;
                } else if (k + 1 == way.size()) {
                    ok = false;
                }
            }
            if (ok) ++built;
            else ++failed;
        }
        // Roads in a new region belong to nobody (they are the county's, as a town's are).
        for (u32 t = 0; t < w.map.tile_count(); ++t) {
            const Tile& tc = static_cast<const Map&>(w.map).tile_at(t);
            if (tc.road != 0 && tc.owner != 0xFF) w.map.tile_at(t).owner = 0xFF;
            if (tc.road != 0) mark[t] |= kMarkRoad;
        }
        char buf[160];
        std::snprintf(buf, sizeof buf, "roads between places: %d built (%lld tiles), %d with no way found", built, static_cast<long long>(tiles), failed);
        log.push_back(buf);
    }

    // ---- The places themselves: streets, houses, a town in the core ----
    void build_places() {
        Map& m = w.map;
        const Content& ct = *w.content;
        // Buildings by the period they were built in (a town's core is old, its edges newer) and by
        // height class; footprints up to 2 x 2.
        const auto pick = [&](i32 built, int cls, u32 key, int max_fp) -> int {
            int found = -1;
            u32 n = 0;
            for (int want = cls; want >= 1 && found < 0; --want)
                for (std::size_t k = 0; k < ct.objects.size(); ++k) {
                    const ObjectType& o = ct.objects[k];
                    if (o.population == 0 || !o.built_in(built) || o.fp_w == 0 || o.fp_w > max_fp || o.fp_h > 2 || o.per_people > 0 || o.main_road) continue;
                    if (o.height_class != want || o.plot == kPlotIndustry) continue;
                    ++n;
                    if (h3(static_cast<i64>(key), static_cast<i64>(n), 107) % n == 0) found = static_cast<int>(k); // a keyed pick among them
                }
            return found;
        };
        int houses = 0;
        std::vector<int> fail_count(200, 0);
        for (std::size_t pk = 0; pk < places.size(); ++pk) {
            Place& p = places[pk];
            const CmdResult tr = w.execute(cmd::create_town(p.x, p.y, p.name.c_str()));
            if (!tr.ok()) continue;
            p.town = tr.id;
            // Streets: a grid of irregular blocks round the middle, along the axes.
            const i32 R = p.radius;
            std::vector<i32> cols, rows;
            for (i32 k = -R; k <= R;) {
                cols.push_back(p.x + k);
                k += 7 + static_cast<i32>(h3(p.x + k, p.y, 101) % 5);
            }
            for (i32 k = -R; k <= R;) {
                rows.push_back(p.y + k);
                k += 7 + static_cast<i32>(h3(p.x, p.y + k, 102) % 5);
            }
            if (p.rank >= 2) { // a village is a street or two
                cols = {p.x};
                rows = p.rank == 2 ? std::vector<i32>{p.y} : std::vector<i32>{};
                if (p.rank == 3) rows = {p.y};
            }
            std::vector<u8> street(static_cast<std::size_t>((2 * R + 1) * (2 * R + 1)), 0);
            const auto in = [&](i32 x, i32 y) { return x >= p.x - R && x <= p.x + R && y >= p.y - R && y <= p.y + R && x > 1 && y > 1 && x < N - 2 && y < N - 2; };
            const auto sidx = [&](i32 x, i32 y) { return static_cast<std::size_t>((y - p.y + R) * (2 * R + 1) + (x - p.x + R)); };
            const auto usable = [&](i32 x, i32 y) {
                const Tile& t = static_cast<const Map&>(m).tile(x, y);
                return (mark[ti(x, y)] & kMarkWater) == 0 && t.station == 0 && (t.flags & kTileBlocked) == 0 && t.track == 0;
            };
            // Each street ends where the town's shape (a noisy disc) ends.
            const auto inside_shape = [&](i32 x, i32 y) {
                const i64 d = isq(static_cast<i64>(x - p.x) * (x - p.x) + static_cast<i64>(y - p.y) * (y - p.y));
                return d <= R * (800 + vnoise(x, y, std::max(6, R / 2), 103) * 200 / 1024) / 1000;
            };
            for (const i32 cx : cols)
                for (i32 y = p.y - R; y <= p.y + R; ++y)
                    if (in(cx, y) && inside_shape(cx, y) && usable(cx, y)) street[sidx(cx, y)] = 1;
            for (const i32 cy : rows)
                for (i32 x = p.x - R; x <= p.x + R; ++x)
                    if (in(x, cy) && inside_shape(x, cy) && usable(x, cy)) street[sidx(x, cy)] = 1;
            // Lay them: arms to every neighbouring road tile, the town's own (owner nobody).
            const int cls = p.rank == 0 ? kRoadStreet : (p.rank == 1 ? kRoadStreet : kRoadLane);
            const int surface = p.rank <= 1 ? (year >= 1925 ? kSurfaceTarmac : kSurfaceSetts) : kSurfaceGravel;
            for (i32 y = p.y - R; y <= p.y + R; ++y)
                for (i32 x = p.x - R; x <= p.x + R; ++x) {
                    if (!in(x, y) || street[sidx(x, y)] == 0) continue;
                    Tile& t = m.tile(x, y);
                    int arms = road_edges(t.road);
                    static const i32 dx[4] = {0, 1, 0, -1}, dy[4] = {-1, 0, 1, 0};
                    for (int e = 0; e < 4; ++e) {
                        const i32 nx = x + dx[e], ny = y + dy[e];
                        const bool nb = (in(nx, ny) && street[sidx(nx, ny)] != 0);
                        if (nb) arms |= 1 << e;
                        else if (static_cast<const Map&>(m).tile(nx, ny).road != 0 && (static_cast<const Map&>(m).tile(nx, ny).flags & kTileRoadDeck) == 0) {
                            arms |= 1 << e;
                            Tile& o = m.tile(nx, ny);
                            o.road = static_cast<u16>((o.road & ~0xFu) | (road_edges(o.road) | (1 << ((e + 2) & 3))));
                        }
                    }
                    const int keep_cls = std::max<int>(cls, road_class(t.road));
                    t.road = make_road(keep_cls, arms, t.road != 0 ? std::max<int>(surface, road_surface(t.road)) : surface);
                    t.owner = 0xFF;
                    mark[ti(x, y)] |= kMarkRoad | kMarkTown;
                }
            // Houses on both sides of every road tile in the town, facing it.
            const i32 HR = R + 2;
            int placed = 0;
            const i32 want = p.people;
            i32 people = 0;
            for (i32 ring = 0; ring <= HR && people < want; ++ring) {
                for (i32 y = p.y - ring; y <= p.y + ring && people < want; ++y)
                    for (i32 x = p.x - ring; x <= p.x + ring && people < want; ++x) {
                        if (static_cast<i32>(isq(static_cast<i64>(x - p.x) * (x - p.x) + static_cast<i64>(y - p.y) * (y - p.y))) != ring) continue; // round, not square
                        if (x < 2 || y < 2 || x >= N - 2 || y >= N - 2) continue;
                        const Tile& t = static_cast<const Map&>(m).tile(x, y);
                        if (t.road != 0 || (t.flags & kTileBlocked) != 0 || (mark[ti(x, y)] & kMarkWater) != 0) continue;
                        // Which side is the road? Face it.
                        int face = -1;
                        static const i32 dx[4] = {0, 1, 0, -1}, dy[4] = {-1, 0, 1, 0};
                        for (int e = 0; e < 4 && face < 0; ++e)
                            if (static_cast<const Map&>(m).tile(x + dx[e], y + dy[e]).road != 0 && (static_cast<const Map&>(m).tile(x + dx[e], y + dy[e]).flags & kTileRoadDeck) == 0) face = e;
                        if (face < 0) continue;
                        const i32 d = std::max(std::abs(x - p.x), std::abs(y - p.y));
                        const int cls_h = p.rank == 0 ? (d < R / 3 ? 3 : 2) : (p.rank == 1 ? (d < R / 3 ? 2 : 1) : 1);
                        // Its period: the old core from the 1860s, the edges up to the start year.
                        const i32 built = 1860 + (year - 1860) * std::min<i32>(1000, d * 1300 / std::max(1, R)) / 1000;
                        const int max_fp = p.rank == 0 && d < R / 2 ? 4 : 2; // blocks of flats in a city's middle
                        int type = pick(built, cls_h, h3(x, y, 105), max_fp);
                        if (type < 0) type = pick(year, cls_h, h3(x, y, 108), max_fp);
                        if (type < 0) continue;
                        const ObjectType& o = ct.objects[static_cast<std::size_t>(type)];
                        // rot: the front (-Y at rot 0, facing south) towards the road (S 0, E 1, N 2, W 3).
                        const int rot = face;
                        const i32 fw = (rot & 1) != 0 ? o.fp_h : o.fp_w, fh = (rot & 1) != 0 ? o.fp_w : o.fp_h;
                        // The footprint grows away from the road: shift so its road side lies along the road.
                        i32 x0 = x, y0 = y;
                        if (face == 3) x0 = x;       // road west: grow east
                        if (face == 1) x0 = x - fw + 1;
                        if (face == 0) y0 = y;
                        if (face == 2) y0 = y - fh + 1;
                        const i64 cxmm = static_cast<i64>(x0) * kTileMm + fw * kTileMm / 2, cymm = static_cast<i64>(y0) * kTileMm + fh * kTileMm / 2;
                        const CmdResult r = w.execute(cmd::place_object(type, static_cast<i32>(cxmm), static_cast<i32>(cymm), rot, static_cast<i32>(h3(x, y, 106) & 0xFFFF)));
                        if (!r.ok()) ++fail_count[static_cast<int>(r.err)];
                        if (r.ok()) {
                            ++placed;
                            people += o.population;
                            for (i32 j = y0; j < y0 + fh; ++j)
                                for (i32 i = x0; i < x0 + fw; ++i) mark[ti(i, j)] |= kMarkTown;
                        }
                    }
            }
            houses += placed;
            if (p.rank <= 1) {
                int st = 0;
                for (const u8 v : street) st += v;
                char b2[160];
                std::snprintf(b2, sizeof b2, "  %s: radius %d, %zu cols %zu rows, %d street tiles, %d buildings, %d people", p.name.c_str(), R, cols.size(), rows.size(), st, placed, people);
                log.push_back(b2);
            }
            // The town's plan: its street grid carried on outwards, opening as it grows.
            if (p.rank <= 1) {
                const i32 R2 = R * 3 / 2;
                for (const i32 cx : cols)
                    for (i32 y = p.y - R2; y <= p.y + R2; ++y) {
                        if (std::abs(y - p.y) <= R || y < 2 || y >= N - 2 || cx < 2 || cx >= N - 2 || !usable(cx, y) || static_cast<const Map&>(m).tile(cx, y).road != 0) continue;
                        const i32 opens = p.people + (std::abs(y - p.y) - R) * p.people / R;
                        w.execute(cmd::plan_road(p.town, cx, y, kRoadStreet, 5, opens));
                    }
                for (const i32 cy : rows)
                    for (i32 x = p.x - R2; x <= p.x + R2; ++x) {
                        if (std::abs(x - p.x) <= R || x < 2 || x >= N - 2 || cy < 2 || cy >= N - 2 || !usable(x, cy) || static_cast<const Map&>(m).tile(x, cy).road != 0) continue;
                        const i32 opens = p.people + (std::abs(x - p.x) - R) * p.people / R;
                        w.execute(cmd::plan_road(p.town, x, cy, kRoadStreet, 10, opens));
                    }
            }
        }
        char buf[120];
        std::snprintf(buf, sizeof buf, "places: %zu, buildings %d", places.size(), houses);
        log.push_back(buf);
        for (int e = 0; e < 200; ++e)
            if (fail_count[static_cast<std::size_t>(e)] > 0) {
                std::snprintf(buf, sizeof buf, "  a building refused %d times: %s", fail_count[static_cast<std::size_t>(e)], err_text(static_cast<Err>(e)));
                log.push_back(buf);
            }
    }

    // ---- Woods in regions, fields that follow the roads, hedges along some of them ----
    void woods_and_fields() {
        Map& m = w.map;
        const Content& ct = *w.content;
        const int oak = ct.find_object("tree_oak_a"), beech = ct.find_object("tree_beech_a"), spruce = ct.find_object("tree_spruce_a"), birch = ct.find_object("tree_birch_a");
        const int hedge = ct.find_object("hedge_8m_a"), hedge_b = ct.find_object("hedge_8m_b");
        i64 wood = 0, field = 0, hedges = 0;
        // Woods: forests where the land is high or poor (a slow field leaning on height), and copses
        // and shaws scattered through the farmland (a quicker field, rarely over its threshold);
        // none in the places.
        for (i32 y = 0; y < N; ++y)
            for (i32 x = 0; x < N; ++x) {
                const u8 mk = mark[ti(x, y)];
                if ((mk & (kMarkWater | kMarkTown | kMarkRoad)) != 0) continue;
                const Tile& tc = static_cast<const Map&>(m).tile(x, y);
                if ((tc.flags & kTileBlocked) != 0 || tc.station != 0) continue;
                const i32 h = hd[ci(x, y)];
                const i64 forest = fbm(x, y, N / 8, 4, 121) + (h - 14) * 22 - 330;
                const i64 copse = vnoise(x, y, 28, 125) + vnoise(x, y, 9, 126) / 3 - 760;
                const i64 v = std::max(forest, copse);
                if (v > 0) {
                    Tile& t = m.tile(x, y);
                    t.ground = static_cast<u8>(Ground::ForestFloor);
                    const int kind = h > 30 ? (h3(x / 9, y / 9, 123) % 3 == 0 ? birch : spruce) : (h3(x / 9, y / 9, 124) % 3 == 0 ? beech : oak);
                    t.forest_type = static_cast<u8>(kind >= 0 ? kind + 1 : 0);
                    t.forest_density = static_cast<u8>(std::clamp<i64>(110 + v / 2, 110, 255));
                    mark[ti(x, y)] |= kMarkWood;
                    ++wood;
                }
            }
        // Fields: parcels grown from seeds on a jittered grid (about 2 to 10 ha), each spreading over
        // open land at a cost that is lower along its lie (the contour, or along the nearest road),
        // and stopped by roads, water, woods and the places: so parcels take their edges from the
        // roads, streams and woods round them. One use per parcel: pasture by the villages, on slopes
        // and by water, rough grazing up high, crops on the flat vale (regional, farm by farm).
        // Crops of the period: rape only from 1970 (it was rare before).
        const Ground crops[6] = {Ground::FieldCereal, Ground::FieldCereal, year >= 1970 ? Ground::FieldRapeseed : Ground::FieldCereal, Ground::FieldRoots, Ground::FieldPloughed, Ground::FieldCereal};
        const std::size_t NT = static_cast<std::size_t>(N) * static_cast<std::size_t>(N);
        std::vector<u32> parcel(NT, 0xFFFFFFFFu);
        std::vector<u16> cost(NT, 0xFFFF);
        struct Seed {
            i32 x, y;
            u8 lie; // 0 the parcel runs east-west, 1 north-south
        };
        std::vector<Seed> seeds;
        const auto open_land = [&](i32 x, i32 y) {
            const u8 mk = mark[ti(x, y)];
            if ((mk & (kMarkWater | kMarkTown | kMarkRoad | kMarkWood)) != 0) return false;
            const Tile& tc = static_cast<const Map&>(m).tile(x, y);
            return (tc.flags & kTileBlocked) == 0 && tc.station == 0 && tc.ground != static_cast<u8>(Ground::Sand) && tc.road == 0;
        };
        // Village nearness, for pasture and small paddocks round them.
        const auto near_place = [&](i32 x, i32 y) {
            i32 best = 1 << 30;
            for (const Place& p : places) best = std::min(best, std::max(std::abs(p.x - x), std::abs(p.y - y)) - p.radius);
            return best;
        };
        for (i32 gy = 0; gy < N; gy += 22)
            for (i32 gx = 0; gx < N; gx += 22) {
                const u32 r = h3(gx, gy, 151);
                const i32 x = std::clamp(gx + static_cast<i32>(r % 18), 0, N - 1), y = std::clamp(gy + static_cast<i32>((r >> 8) % 18), 0, N - 1);
                if (!open_land(x, y)) continue;
                // Bigger parcels up high and on the open vale: drop some seeds there.
                const i32 h = hd[ci(x, y)];
                if ((h > 24 && (r >> 16) % 3 == 0) || (fbm(x, y, N / 12, 2, 152) > 250 && (r >> 18) % 4 == 0)) continue;
                // Lie: along the nearest road within 12 tiles, else along the contour.
                u8 lie = 0;
                bool found = false;
                for (i32 d = 1; d <= 12 && !found; ++d)
                    for (int e = 0; e < 4 && !found; ++e) {
                        static const i32 ex[4] = {1, -1, 0, 0}, ey[4] = {0, 0, 1, -1};
                        const i32 qx = x + ex[e] * d, qy = y + ey[e] * d;
                        if (qx < 0 || qy < 0 || qx >= N || qy >= N) continue;
                        const u16 road = static_cast<const Map&>(m).tile(qx, qy).road;
                        if (road == 0) continue;
                        const u8 arms = road_edges(road);
                        lie = (arms & 5) != 0 && (arms & 10) == 0 ? 1 : 0;
                        found = true;
                    }
                if (!found) {
                    const i32 gxh = hd[ci(std::min(x + 4, N), y)] - hd[ci(std::max(x - 4, 0), y)];
                    const i32 gyh = hd[ci(x, std::min(y + 4, N))] - hd[ci(x, std::max(y - 4, 0))];
                    lie = std::abs(gxh) > std::abs(gyh) ? 1 : 0; // the land falls along x: the parcel runs north-south
                }
                seeds.push_back(Seed{x, y, lie});
            }
        // Grow them all at once: a bucket queue on the cost (2 along the lie, 3 across).
        std::vector<std::vector<u32>> buckets(1);
        for (std::size_t k = 0; k < seeds.size(); ++k) {
            const std::size_t t = ti(seeds[k].x, seeds[k].y);
            if (parcel[t] != 0xFFFFFFFFu) continue;
            parcel[t] = static_cast<u32>(k);
            cost[t] = 0;
            buckets[0].push_back(static_cast<u32>(t));
        }
        for (std::size_t c = 0; c < buckets.size(); ++c) {
            for (std::size_t q = 0; q < buckets[c].size(); ++q) {
                const u32 t = buckets[c][q];
                if (cost[t] != c) continue;
                const i32 x = static_cast<i32>(t % static_cast<u32>(N)), y = static_cast<i32>(t / static_cast<u32>(N));
                const Seed& sd = seeds[parcel[t]];
                static const i32 ex[4] = {1, -1, 0, 0}, ey[4] = {0, 0, 1, -1};
                for (int e = 0; e < 4; ++e) {
                    const i32 nx = x + ex[e], ny = y + ey[e];
                    if (nx < 0 || ny < 0 || nx >= N || ny >= N || !open_land(nx, ny)) continue;
                    const bool along = (e < 2) == (sd.lie == 0);
                    const std::size_t nc = c + (along ? 2 : 3);
                    const std::size_t nt = ti(nx, ny);
                    if (nc >= 0xFFFF || nc >= cost[nt]) continue;
                    cost[nt] = static_cast<u16>(nc);
                    parcel[nt] = parcel[t];
                    if (buckets.size() <= nc) buckets.resize(nc + 1);
                    buckets[nc].push_back(static_cast<u32>(nt));
                }
            }
            std::vector<u32>().swap(buckets[c]);
        }
        // Each parcel's use.
        std::vector<u8> use(seeds.size(), 0), tone(seeds.size(), 0);
        for (std::size_t k = 0; k < seeds.size(); ++k) {
            const Seed& sd = seeds[k];
            const u32 r = h3(sd.x, sd.y, 153);
            const i32 h = hd[ci(sd.x, sd.y)];
            const i32 steep = flatness(sd.x, sd.y, 4);
            const i32 vill = near_place(sd.x, sd.y);
            const i64 region = fbm(sd.x, sd.y, N / 10, 3, 141); // farms of one kind lie together
            Ground g;
            if (steep > 5 || wet_near(sd.x, sd.y, 3)) g = r % 4 == 0 ? Ground::Meadow : Ground::Pasture;
            else if (h > 26) g = r % 3 == 0 ? Ground::Meadow : Ground::Pasture;                        // hill grazing
            else if (vill < 30) g = r % 3 == 0 ? crops[(r >> 4) % 6] : Ground::Pasture;                  // paddocks by the village
            else if (region < -200) g = r % 4 == 0 ? crops[(r >> 4) % 6] : Ground::Pasture;              // a grazing country
            else g = r % 5 == 0 ? Ground::Pasture : crops[(r >> 4) % 6];                                 // the arable vale
            use[k] = static_cast<u8>(g);
            tone[k] = static_cast<u8>((r >> 12) & 15);
        }
        for (i32 y = 0; y < N; ++y)
            for (i32 x = 0; x < N; ++x) {
                const u32 pk = parcel[ti(x, y)];
                if (pk == 0xFFFFFFFFu) continue;
                Tile& t = m.tile(x, y);
                t.ground = use[pk];
                t.ground_var = static_cast<u8>(seeds[pk].lie | (tone[pk] << 4));
                mark[ti(x, y)] |= kMarkField;
                ++field;
            }
        // Hedges on most parcel boundaries and along the roads; now and then a shelterbelt of trees.
        const auto hedge_at = [&](i32 x, i32 y, int rot) {
            MapObject o;
            o.type = static_cast<u16>(((x + y) & 3) == 0 && hedge_b >= 0 ? hedge_b : hedge);
            o.rot = static_cast<u8>(rot);
            o.x_mm = rot == 0 ? x * kTileMm + kHalfTileMm : x * kTileMm;
            o.y_mm = rot == 0 ? y * kTileMm : y * kTileMm + kHalfTileMm;
            o.variant = h3(x, y, 155 + rot);
            m.objects.create(o);
            ++hedges;
        };
        for (i32 y = 1; y < N; ++y)
            for (i32 x = 1; x < N; ++x) {
                const u32 here = parcel[ti(x, y)];
                if (here == 0xFFFFFFFFu || hedge < 0) continue;
                for (int side = 0; side < 2; ++side) { // 0: the south edge, 1: the west edge
                    const i32 ox = side == 0 ? x : x - 1, oy = side == 0 ? y - 1 : y;
                    const u32 other = parcel[ti(ox, oy)];
                    if (other == here) continue;
                    const u8 omk = mark[ti(ox, oy)];
                    bool want = false;
                    if (other != 0xFFFFFFFFu) {
                        const u32 pair = h3(std::min(here, other), std::max(here, other), 156);
                        want = static_cast<i32>(pair % 100) < 62 * hedge_share / 100;
                        if (pair % 100 < 4) { // a shelterbelt: trees along this side of the boundary
                            Tile& t = m.tile(x, y);
                            t.ground = static_cast<u8>(Ground::ForestFloor);
                            const int kind = (pair >> 8) % 2 == 0 ? oak : beech;
                            t.forest_type = static_cast<u8>(kind >= 0 ? kind + 1 : 0);
                            t.forest_density = 190;
                            mark[ti(x, y)] |= kMarkWood;
                            want = false;
                        }
                    } else if ((omk & kMarkRoad) != 0) {
                        want = static_cast<i32>(h3(x, y, 157) % 100) < 70 * hedge_share / 100; // the roadside hedge
                    }
                    if (want) hedge_at(x, y, side == 0 ? 0 : 1);
                }
            }
        ++w.land_revision;
        char buf[160];
        std::snprintf(buf, sizeof buf, "woods %lld tiles (%lld %%), fields %lld tiles (%lld %%), hedges %lld", static_cast<long long>(wood), static_cast<long long>(wood * 100 / (static_cast<i64>(N) * N)),
                      static_cast<long long>(field), static_cast<long long>(field * 100 / (static_cast<i64>(N) * N)), static_cast<long long>(hedges));
        log.push_back(buf);
    }

    // Weirs: where a river's level steps down, a row of weir pieces across it on the upper water.
    void weirs() {
        const int weir = w.content->find_object("weir_a");
        if (weir < 0) return;
        int n = 0;
        for (const River& r : rivers)
            for (std::size_t k = 1; k < r.px.size(); ++k) {
                if (r.level[k] >= r.level[k - 1]) continue;
                const i32 tx = r.px[k - 1] / 4, ty = r.py[k - 1] / 4;
                const i32 dx = r.px[k] - r.px[k - 1], dy = r.py[k] - r.py[k - 1];
                const bool along_x = std::abs(dx) >= std::abs(dy);
                for (i32 s = -r.width[k]; s <= r.width[k]; ++s) {
                    const i32 x = along_x ? tx : tx + s, y = along_x ? ty + s : ty;
                    if (x < 0 || y < 0 || x >= N || y >= N) continue;
                    const Tile& t = static_cast<const Map&>(w.map).tile(x, y);
                    if (t.ground != static_cast<u8>(Ground::Water) || t.water_level != r.level[k - 1]) continue;
                    MapObject o;
                    o.type = static_cast<u16>(weir);
                    o.rot = static_cast<u8>(along_x ? 1 : 0);
                    o.x_mm = x * kTileMm + kHalfTileMm;
                    o.y_mm = y * kTileMm + kHalfTileMm;
                    w.map.objects.create(o);
                    ++n;
                }
            }
        char buf[80];
        std::snprintf(buf, sizeof buf, "rivers %zu, weir pieces %d", rivers.size(), n);
        log.push_back(buf);
    }

    void phase(const char* name, std::chrono::steady_clock::time_point& t0) {
        times.emplace_back(name, since(t0));
        t0 = std::chrono::steady_clock::now();
    }

    bool generate(ContentPtr content) {
        g_seed = mix(seed * 0x2545F4914F6CDD1Dull + 0x9E3779B97F4A7C15ull);
        auto t0 = std::chrono::steady_clock::now();
        w.init(content, N, N, 10, seed);
        w.execute(cmd::set_calendar_date(year, 131));
        mark.assign(static_cast<std::size_t>(N) * static_cast<std::size_t>(N), 0);
        lay_out_land();
        shape_land();
        phase("land", t0);
        lay_sea();
        find_rivers();
        phase("rivers found", t0);
        carve_rivers();
        phase("rivers carved", t0);
        choose_places();
        level_places();
        lay_sea(); // (the coast's corners again, after the places' levelling)
        settle_heights();
        write_land();
        phase("land written", t0);
        road_network();
        phase("roads", t0);
        build_places();
        phase("places", t0);
        woods_and_fields();
        weirs();
        phase("woods, fields, weirs", t0);
        // Industries by core 3's rules (a core function: forests by woods, mines in the hills, a
        // refinery by water, works near their suppliers); not in the places, on roads or water.
        const i32 inds = industries_place_start(w, year, seed, [](const void* ctx, i32 x, i32 y) {
            const Region& r = *static_cast<const Region*>(ctx);
            return x >= 0 && y >= 0 && x < r.N && y < r.N && (r.mark[r.ti(x, y)] & (kMarkWater | kMarkTown | kMarkRoad)) == 0;
        }, this, {});
        char ib[80];
        std::snprintf(ib, sizeof ib, "industries %d", inds);
        log.push_back(ib);
        phase("industries", t0);
        w.map.name = place_name(seed * 31 + 5) + " Region";
        w.execute(cmd::set_calendar_pace(36000));
        w.execute(cmd::set_rules(1));
        w.execute(cmd::set_demand(kDemandDestinations));
        town_yards_settle(w);
        Company& co = w.companies[0];
        co.active = true;
        co.name = w.map.name + " Transport";
        const TierRules* tier = w.tier_rules();
        co.money = tier != nullptr ? tier->start_money : balance::kStartMoney;
        co.unlimited = false;
        w.rebuild_derived();
        phase("finish", t0);
        int bad_x = 0, bad_y = 0;
        if (!w.map.heights_valid(&bad_x, &bad_y)) {
            std::fprintf(stderr, "heights break the slope rule at corner (%d, %d)\n", bad_x, bad_y);
            ++failures;
        }
        return failures == 0;
    }
};

// A picture: one pixel for every `scale` tiles; land by its ground, water blue, roads, houses.
bool write_preview(const Region& g, const char* path, int scale) {
    const Map& m = g.w.map;
    const int W = g.N / scale;
    std::vector<u8> img(static_cast<std::size_t>(W) * static_cast<std::size_t>(W) * 3);
    for (int py = 0; py < W; ++py)
        for (int px = 0; px < W; ++px) {
            int r = 0, gg = 0, b = 0, n = 0;
            bool road = false, house = false, wet = false;
            for (int j = 0; j < scale; ++j)
                for (int i = 0; i < scale; ++i) {
                    const i32 x = px * scale + i, y = (W - 1 - py) * scale + j;
                    const Tile& t = m.tile(x, y);
                    int cr = 120, cg = 150, cb = 90;
                    switch (static_cast<Ground>(t.ground)) {
                    case Ground::Water: cr = 52; cg = 86; cb = 120; break;
                    case Ground::ForestFloor: cr = 46; cg = 78; cb = 44; break;
                    case Ground::FieldCereal: cr = 190; cg = 170; cb = 100; break;
                    case Ground::FieldRapeseed: cr = 200; cg = 190; cb = 70; break;
                    case Ground::FieldRoots: cr = 110; cg = 140; cb = 70; break;
                    case Ground::FieldPloughed: cr = 130; cg = 100; cb = 70; break;
                    case Ground::Pasture: cr = 110; cg = 150; cb = 80; break;
                    case Ground::Meadow: cr = 130; cg = 160; cb = 90; break;
                    case Ground::Sand: cr = 210; cg = 200; cb = 160; break;
                    default: break;
                    }
                    const i32 h = m.corner(x, y);
                    if (t.ground != static_cast<u8>(Ground::Water)) { // shade by height
                        cr = std::min(255, cr + h * 2);
                        cg = std::min(255, cg + h * 2);
                        cb = std::min(255, cb + h * 2);
                    }
                    r += cr;
                    gg += cg;
                    b += cb;
                    ++n;
                    road = road || t.road != 0;
                    wet = wet || t.ground == static_cast<u8>(Ground::Water);
                    house = house || (t.flags & kTileBlocked) != 0;
                }
            u8* p = &img[(static_cast<std::size_t>(py) * static_cast<std::size_t>(W) + static_cast<std::size_t>(px)) * 3];
            if (house) {
                p[0] = 150; p[1] = 60; p[2] = 50;
            } else if (wet) {
                p[0] = 52; p[1] = 86; p[2] = 120;
            } else if (road) {
                p[0] = 235; p[1] = 230; p[2] = 220;
            } else {
                p[0] = static_cast<u8>(r / n);
                p[1] = static_cast<u8>(gg / n);
                p[2] = static_cast<u8>(b / n);
            }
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

int play(const ContentPtr& content, const std::vector<u8>& bytes, const Region& g, const std::string& save_at_first_fare, const std::string& want_plane, const std::string& want_layout) {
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
            const Place& p = g.places[i];
            const Place& q = g.places[j];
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
        const Place& p = g.places[static_cast<std::size_t>(k == 0 ? a : b)];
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
    Region g;
    int scale = 4;
    for (int i = 1; i + 1 < argc; ++i) {
        if (std::strcmp(argv[i], "--content") == 0) content_dir = argv[i + 1];
        if (std::strcmp(argv[i], "--seed") == 0) g.seed = static_cast<u64>(std::atoll(argv[i + 1]));
        if (std::strcmp(argv[i], "--size") == 0) g.N = std::atoi(argv[i + 1]);
        if (std::strcmp(argv[i], "--year") == 0) g.year = std::atoi(argv[i + 1]);
        if (std::strcmp(argv[i], "--out") == 0) out = argv[i + 1];
        if (std::strcmp(argv[i], "--preview") == 0) preview = argv[i + 1];
        if (std::strcmp(argv[i], "--scale") == 0) scale = std::max(1, std::atoi(argv[i + 1]));
        if (std::strcmp(argv[i], "--play-save") == 0) play_save = argv[i + 1];
        if (std::strcmp(argv[i], "--play-plane") == 0) play_plane = argv[i + 1];
        if (std::strcmp(argv[i], "--play-layout") == 0) play_layout = argv[i + 1];
        if (std::strcmp(argv[i], "--hedges") == 0) g.hedge_share = std::clamp(std::atoi(argv[i + 1]), 0, 100);
        if (std::strcmp(argv[i], "--wbmap") == 0) wbmap = argv[i + 1];
    }
    for (int i = 1; i < argc; ++i)
        if (std::strcmp(argv[i], "--play") == 0 || std::strcmp(argv[i], "--play-save") == 0) do_play = true;
    if (g.N != 1024 && g.N != 2048 && g.N != 4096) {
        std::fprintf(stderr, "--size must be 1024, 2048 or 4096\n");
        return 2;
    }
    std::string err;
    const ContentPtr content = load_content_dir(content_dir.c_str(), &err);
    if (content == nullptr) {
        std::fprintf(stderr, "%s\n", err.c_str());
        return 1;
    }
    const double rss0 = rss_mb();
    const auto t0 = std::chrono::steady_clock::now();
    const bool ok = g.generate(content);
    const double gen_s = since(t0);
    std::printf("region seed=%llu size=%d name=\"%s\" year=%d towns=%u objects=%u: %s in %.1f s, %.0f MB resident\n", static_cast<unsigned long long>(g.seed), g.N, g.w.map.name.c_str(), g.year,
                g.w.towns.live_count(), g.w.map.objects.live_count(), ok ? "made" : "FAILED", gen_s, rss_mb() - rss0);
    for (const auto& t : g.times) std::printf("  %-22s %6.2f s\n", t.first.c_str(), t.second);
    for (const std::string& l : g.log) std::printf("  %s\n", l.c_str());
    for (const Place& p : g.places)
        if (p.rank <= 1) {
            const Town* t = g.w.towns.get(p.town);
            std::printf("  %s %s at (%d, %d): %u people\n", p.rank == 0 ? "city" : "town", p.name.c_str(), p.x, p.y, t != nullptr ? t->population : 0u);
        }
    if (!preview.empty() && !write_preview(g, preview.c_str(), scale)) std::fprintf(stderr, "cannot write %s\n", preview.c_str());
    if (!out.empty()) {
        std::vector<u8> bytes;
        const auto ts = std::chrono::steady_clock::now();
        g.w.save_snapshot(bytes);
        if (!write_file(out.c_str(), bytes.data(), bytes.size())) {
            std::fprintf(stderr, "cannot write %s\n", out.c_str());
            return 1;
        }
        std::printf("  saved %s: %.1f MB in %.1f s\n", out.c_str(), static_cast<double>(bytes.size()) / 1048576.0, since(ts));
    }
    if (!wbmap.empty()) { // the map as a text map file (-map= in the game); big: every tile is a line's worth
        std::string text;
        const auto ts = std::chrono::steady_clock::now();
        map_save_text(g.w, text);
        if (!write_file(wbmap.c_str(), text.data(), text.size())) {
            std::fprintf(stderr, "cannot write %s\n", wbmap.c_str());
            return 1;
        }
        std::printf("  wrote %s: %.0f MB of text in %.1f s\n", wbmap.c_str(), static_cast<double>(text.size()) / 1048576.0, since(ts));
    }
    if (do_play) {
        std::vector<u8> bytes;
        g.w.save_snapshot(bytes);
        const std::vector<Place> places = g.places;
        Region& gr = g;
        gr.w = World(); // free the generator's world before the game's
        gr.hd.clear();
        gr.hd.shrink_to_fit();
        gr.mark.clear();
        gr.mark.shrink_to_fit();
        return play(content, bytes, gr, play_save, play_plane, play_layout);
    }
    return ok ? 0 : 1;
}
