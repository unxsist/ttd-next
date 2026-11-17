// county: from a seed, a county to build a railway through.
//
//   county --seed <n> [--out <file.wbmap>] [--density <per mille, 1000>] [--content <dir>] [--quiet]
//   county --check <file.wbmap>      regenerates from the file's own seed and compares
//
// A map of 256 x 256 tiles (2 km square), made by rules: a river valley with a flood plain,
// a ridge with a spur, a market town at the river's one bridge and two villages, lanes,
// fields, woods, and the people and animals who belong there. No railway: that is the game.
// The rules, and the county that ships, are described in docs/core/county.md.
//
// WHOLE NUMBERS ONLY. Everything that decides what is written is integer arithmetic, so the
// same seed gives the same map on every machine and compiler. No float, no double, no libm.
// Lengths are millimetres, heights centimetres until they become levels, angles 256ths of a turn.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

#include "wb/balance.h"
#include "wb/mapfile.h"
#include "wb/road.h"
#include "wb/text.h"
#include "wb/world.h"

using namespace wb;

namespace {

constexpr i64 kT = 8000;    // a tile, mm
int N = 256;                // tiles per side: 256 (the quick county, 2 km), 512 (the decades county, 4 km) or 1024 (8 km)
int C = N + 1;              // corners per side
i64 kSpan = N * kT;
int S = 1;                  // N / 256: what the county's layout scales by
void set_size(int n) {
    N = n >= 1024 ? 1024 : (n >= 512 ? 512 : 256);
    C = N + 1;
    kSpan = N * kT;
    S = N / 256;
}
// --coast east: the county's east edge is the sea (docs/core/county.md, "The coast"); -1 inland.
int g_coast = -1;
bool g_checking = false; // --check: the file is compared, the railway proofs between the places are not run again

// ---- Whole-number maths ------------------------------------------------------------------
u32 mix64(u64 z) {
    z += 0x9E3779B97F4A7C15ull;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return static_cast<u32>((z ^ (z >> 31)) >> 16);
}
u64 g_seed = 0;
u32 hash3(i64 a, i64 b, i64 c) {
    return mix64(g_seed ^ (static_cast<u64>(a) * 0x8CB92BA72F3D8DD7ull) ^ (static_cast<u64>(b) * 0xD6E8FEB86659FD93ull) ^ (static_cast<u64>(c) * 0xA0761D6478BD642Full));
}
// 0..n-1, keyed: the same place always gets the same number, whatever was asked before.
int pick(i64 a, i64 b, i64 c, int n) { return static_cast<int>((static_cast<u64>(hash3(a, b, c)) * static_cast<u64>(n)) >> 32); }
i64 isqrt(i64 v) {
    if (v <= 0) return 0;
    i64 r = 0;
    i64 bit = static_cast<i64>(1) << 62;
    while (bit > v) bit >>= 2;
    while (bit != 0) {
        if (v >= r + bit) {
            v -= r + bit;
            r = (r >> 1) + bit;
        } else {
            r >>= 1;
        }
        bit >>= 2;
    }
    return r;
}
i64 dist(i64 dx, i64 dy) { return isqrt(dx * dx + dy * dy); }
i64 floor_div(i64 a, i64 b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }
// sin of k/256 of a turn, times 16384.
const int kSinQ[65] = {0,     402,   804,   1205,  1606,  2006,  2404,  2801,  3196,  3590,  3981,  4370,  4756,  5139,  5520,  5897,  6270,
                       6639,  7005,  7366,  7723,  8076,  8423,  8765,  9102,  9434,  9760,  10080, 10394, 10702, 11003, 11297, 11585, 11866,
                       12140, 12406, 12665, 12916, 13160, 13395, 13623, 13842, 14053, 14256, 14449, 14635, 14811, 14978, 15137, 15286, 15426,
                       15557, 15679, 15791, 15893, 15986, 16069, 16143, 16207, 16261, 16305, 16340, 16364, 16379, 16384};
int isin(int a) {
    a &= 255;
    if (a < 64) return kSinQ[a];
    if (a < 128) return kSinQ[128 - a];
    if (a < 192) return -kSinQ[a - 128];
    return -kSinQ[256 - a];
}
[[maybe_unused]] int icos(int a) { return isin(a + 64); }
// 0..1024 -> 0..1024, eased at both ends.
i64 ease(i64 t) {
    t = std::clamp<i64>(t, 0, 1024);
    return (t * t * (3072 - 2 * t)) >> 20;
}
i64 lerp(i64 a, i64 b, i64 t1024) { return a + (b - a) * t1024 / 1024; }
// Value noise, -1024..1024, smooth, on a lattice of `cell`.
i64 vnoise(i64 x, i64 y, i64 cell, i64 salt) {
    const i64 gx = floor_div(x, cell);
    const i64 gy = floor_div(y, cell);
    const i64 fx = ease((x - gx * cell) * 1024 / cell);
    const i64 fy = ease((y - gy * cell) * 1024 / cell);
    const auto v = [&](i64 ix, i64 iy) { return static_cast<i64>(hash3(ix, iy, salt) & 2047) - 1024; };
    return lerp(lerp(v(gx, gy), v(gx + 1, gy), fx), lerp(v(gx, gy + 1), v(gx + 1, gy + 1), fx), fy);
}
i64 fbm(i64 x, i64 y, i64 cell, int octaves, i64 salt) { // about -1024..1024
    i64 sum = 0;
    i64 amp = 1024;
    i64 total = 0;
    for (int o = 0; o < octaves; ++o) {
        sum += vnoise(x, y, cell >> o, salt + o * 131) * amp / 1024;
        total += amp;
        amp /= 2;
    }
    return sum * 1024 / total;
}
// A smooth hump: 1024 at 0, 0 at `width` and beyond.
i64 hump(i64 d, i64 width) {
    if (d < 0) d = -d;
    if (d >= width) return 0;
    const i64 u = d * 1024 / width;
    const i64 q = 1024 - u * u / 1024;
    return q * q / 1024;
}

// ---- The county ----------------------------------------------------------------------------
struct Town {
    int now = 0; // people in the start year, after the years from 1905 ran on (the core's count)
    std::string name;
    int cx = 0, cy = 0;   // centre tile
    int level = 0;        // the level its ground was benched to
    int radius = 0;       // tiles, of the built-up place
    int want = 0;         // people asked for
    int people = 0;       // people housed
    int houses = 0;
    int extent = 0;       // tiles from its middle to where it ends (its radius in 1905; further in 2050)
    bool market = false;  // a market town: the city-to-be, or (on the 8 km county) one of the smaller towns
    int rank = 2;         // 0 the market town that becomes the city, 1 a smaller market town (8 km county), 2 a village
};

struct Gen {
    u64 seed = 0;
    int density = 1000; // per mille of the standard number of scattered things
    int era = 1905;     // the look of the country: 1905, or 2050 (rewilded) for a start from 2030 on
    int year = 1905;    // the start year, 1850 to 2050: the county is made as in 1905 (smaller before), its towns then run forward to it
    int scaled(int people) const { return year >= 1905 ? people : people * (550 + 450 * (year - 1850) / 55) / 1000; } // before 1905: smaller places
    Rng rng;
    ContentPtr content;
    World w;
    int failures = 0;
    std::map<std::string, int> counts;

    // The land.
    int Wu = 4;           // the river above the weir
    int Wl = 3;           // and below it
    int xw = 0;           // the weir's crest: a corner column
    int yrow = 0;         // the river's corner row at the weir and the bridge
    int xb = 0;           // the stone bridge's tile column
    i64 base_y = 0;       // the river's mean line, mm
    i64 amp1 = 0, amp2 = 0;
    i64 ridge_off = 0;    // the ridge's crest north of the river, mm
    i64 ridge_h = 0;      // its height, cm
    i64 spur_x = 0;       // the spur's axis, mm
    i64 hill_x = 0, hill_y = 0, hill_h = 0;
    std::vector<int> lev;  // corner levels
    std::vector<char> wet; // corner is river bed
    std::vector<Town> towns;

    static int ci(int x, int y) { return y * C + x; }
    static int ti(int x, int y) { return y * N + x; }
    void fail(const char* what) {
        std::fprintf(stderr, "county %llu: %s\n", static_cast<unsigned long long>(seed), what);
        ++failures;
    }

    // -- The valley's line: where the river would run if it ran straight. The river wanders
    // either side of it; the flood plain is the belt it wanders in.
    i64 axis_raw(i64 x) const { return base_y + amp1 * vnoise(x, 0, 760000, 11) / 1024 + amp2 * vnoise(x, 0, 250000, 12) / 1024; }
    // Near the weir and the bridge the river runs dead straight along a corner row.
    i64 straight(i64 x) const {
        const i64 d = std::abs(x - (xw + 3) * kT) / 8; // (in 8 mm units, to keep the numbers small)
        if (d <= 12000) return 1024;
        return 1024 - ease((d - 12000) * 1024 / 12000);
    }
    i64 axis_y(i64 x) const { return lerp(axis_raw(x), yrow * kT, straight(x)); }
    int water_at(i64 x) const { return x <= xw * kT ? Wu : Wl; } // the level of the river here

    // -- The coast (--coast east): where the land ends, from north to south a wandering line some
    // 26 tiles in from the east edge, with headlands and bays, drawn back into a bay at the river's
    // mouth. Beyond it the sea, at the lower river's level.
    i64 coast_x(i64 y) const {
        const i64 mouth = axis_raw(kSpan);
        i64 in = 28 * S * kT + 15 * S * kT * vnoise(0, y, 560000, 81) / 1024 + 5 * S * kT * vnoise(0, y, 150000, 82) / 1024 + 2 * kT * vnoise(0, y, 56000, 84) / 1024;
        in += 10 * S * kT * hump(y - mouth, 40 * S * kT) / 1024; // the bay round the estuary
        return kSpan - in;
    }
    // How far beyond the coastline a point lies (mm; negative inland). Without a coast, far inland.
    i64 sea_d(i64 x, i64 y) const { return g_coast < 0 ? -(static_cast<i64>(1) << 40) : x - coast_x(y); }
    // Stretches of the coast where the land meets the sea in cliffs (the rest: beaches and a low plain).
    bool cliff_at(i64 y) const { return g_coast >= 0 && vnoise(0, y, 380000, 83) > 260 && std::abs(y - axis_raw(kSpan)) > 50 * S * kT; }

    // -- The river itself: a line marched from far west of the map to far east of it, 4 m at a
    // step. Its heading swings from side to side like a sine of the distance travelled (the
    // shape real meanders have), with a swing and a wavelength that change along its length, and
    // it is steered back towards the valley's line. It never turns back on itself, so x grows
    // all the way and "upstream of the weir" is simply "west of it".
    struct RP {
        i64 x, y;
        i64 r;    // half the width of the wet bed here, mm
        int bend; // how hard it is turning, signed (left positive), about -1024..1024
    };
    std::vector<RP> riv;
    std::vector<std::pair<i64, i64>> arms; // points of side channels (a backwater): wet within 6 m
    static i64 isin16(i64 a) { // sine of a/65536 of a turn, times 16384
        a &= 65535;
        const int k = static_cast<int>(a >> 8);
        return isin(k) + (isin(k + 1) - isin(k)) * (a & 255) / 256;
    }
    void march_river() {
        i64 x = -1720000;
        i64 y = axis_y(x);
        i64 phase = static_cast<i64>(rng.below(65536));
        for (int i = 0; x < kSpan + 1730000 && i < 6000; ++i) {
            const i64 s = static_cast<i64>(i) * 4000;
            i64 swing = 8200 + 6200 * (vnoise(s, 0, 900000, 13) + 1024) / 2048;          // 45 to 79 degrees either way
            swing = swing * (1024 - straight(x)) / 1024;
            const i64 wave = 300000 + 280000 * (vnoise(s, 0, 640000, 14) + 1024) / 2048;  // 300 to 580 m of channel to a wave
            phase += 65536 * 4000 / wave;
            const i64 steer = std::clamp<i64>(-(y - axis_y(x)) * 4550 / 150000, -5500, 5500);
            const i64 th = std::clamp<i64>(steer + swing * isin16(phase) / 16384, -14500, 14500);
            riv.push_back({x, y, 0, 0});
            x += 4000 * isin16(th + 16384) / 16384;
            y += 4000 * isin16(th) / 16384;
        }
        for (RP& p : riv) p.y = lerp(p.y, yrow * kT, straight(p.x));
        const int n = static_cast<int>(riv.size());
        for (int i = 0; i < n; ++i) {
            const RP& a = riv[static_cast<std::size_t>(std::max(0, i - 8))];
            const RP& b = riv[static_cast<std::size_t>(i)];
            const RP& c = riv[static_cast<std::size_t>(std::min(n - 1, i + 8))];
            const i64 cross = (b.x - a.x) * (c.y - b.y) - (b.y - a.y) * (c.x - b.x);
            const i64 la = std::max<i64>(1, dist(b.x - a.x, b.y - a.y));
            const i64 lc = std::max<i64>(1, dist(c.x - b.x, c.y - b.y));
            riv[static_cast<std::size_t>(i)].bend = static_cast<int>(std::clamp<i64>(cross * 1024 / (la * lc) * 1024 / 560, -1024, 1024));
        }
        // Wide and slow round the bends, narrow and quick where it runs straight. (water, night 5: at its narrowest 8.4 m
        // either side of the line, so its water is three tiles wide or more wherever it runs and a barge never lies
        // across a bank; it was 6.4 m, two tiles where the line ran along a corner row.)
        for (int i = 0; i < n; ++i) {
            i64 turn = 0;
            for (int k = -6; k <= 6; ++k) turn += std::abs(riv[static_cast<std::size_t>(std::clamp(i + k, 0, n - 1))].bend);
            riv[static_cast<std::size_t>(i)].r = 8400 + 6800 * (turn / 13) / 1024;
        }
        if (g_coast >= 0) // the estuary: it widens over its last 50 tiles to the sea
            for (RP& p : riv) {
                const i64 dc = p.x - (coast_x(p.y) - 50 * S * kT);
                if (dc > 0) p.r += std::min<i64>(dc, 60 * S * kT) * 30000 / (50 * S * kT);
            }
    }
    i64 pond(i64 x) const { // the mill pond, the weir, the narrows under the bridge: -1 elsewhere
        const i64 d = x - xw * kT;
        if (d < -16 * kT || d >= 11 * kT) return -1;
        if (d < -8 * kT) return 9000 + (d + 16 * kT) * 17000 / (8 * kT);
        if (d < -2 * kT) return 26000 - (d + 8 * kT) * 9000 / (6 * kT);
        if (d < kT) return 17000;
        if (d < 2 * kT) return 9000;
        return 0;
    }
    struct Bank {
        i64 d = 0;      // distance from the river's centre line
        i64 r = 0;      // half the wet width there
        i64 t = 0;      // how far beyond the flood plain's edge (0 or less: on the plain)
        int i = 0;      // the nearest point of the line
        int side = 1;   // +1 on the left bank (the north side), -1 on the right
        bool north = false; // north of the valley's line
    };
    Bank bank(i64 x, i64 y) const {
        Bank b;
        // The nearest point: the line's x grows all the way, so look outwards from where x matches.
        int lo = 0;
        int hi = static_cast<int>(riv.size()) - 1;
        while (lo < hi) {
            const int mid = (lo + hi) / 2;
            if (riv[static_cast<std::size_t>(mid)].x < x) lo = mid + 1;
            else hi = mid;
        }
        i64 best2 = static_cast<i64>(1) << 62;
        i64 best = static_cast<i64>(1) << 31;
        for (int j = lo; j < static_cast<int>(riv.size()) && riv[static_cast<std::size_t>(j)].x - x < best; ++j) {
            const i64 dx = riv[static_cast<std::size_t>(j)].x - x;
            const i64 dy = riv[static_cast<std::size_t>(j)].y - y;
            if (dx * dx + dy * dy < best2) {
                best2 = dx * dx + dy * dy;
                best = isqrt(best2) + 1;
                b.i = j;
            }
        }
        for (int j = lo - 1; j >= 0 && x - riv[static_cast<std::size_t>(j)].x < best; --j) {
            const i64 dx = riv[static_cast<std::size_t>(j)].x - x;
            const i64 dy = riv[static_cast<std::size_t>(j)].y - y;
            if (dx * dx + dy * dy < best2) {
                best2 = dx * dx + dy * dy;
                best = isqrt(best2) + 1;
                b.i = j;
            }
        }
        // The distance to the line itself, not to its points: the two stretches that meet there.
        const int n = static_cast<int>(riv.size());
        i64 d2 = best2;
        for (int j = std::max(0, b.i - 1); j < std::min(n - 1, b.i + 1); ++j) {
            const RP& p = riv[static_cast<std::size_t>(j)];
            const RP& q = riv[static_cast<std::size_t>(j) + 1];
            const i64 sx = q.x - p.x;
            const i64 sy = q.y - p.y;
            const i64 len2 = std::max<i64>(1, sx * sx + sy * sy);
            const i64 u = std::clamp<i64>(((x - p.x) * sx + (y - p.y) * sy) * 1024 / len2, 0, 1024);
            const i64 fx = p.x + sx * u / 1024 - x;
            const i64 fy = p.y + sy * u / 1024 - y;
            d2 = std::min(d2, fx * fx + fy * fy);
        }
        b.d = isqrt(d2);
        const RP& a0 = riv[static_cast<std::size_t>(std::max(0, b.i - 1))];
        const RP& a1 = riv[static_cast<std::size_t>(std::min(n - 1, b.i + 1))];
        b.side = (a1.x - a0.x) * (y - a0.y) - (a1.y - a0.y) * (x - a0.x) >= 0 ? 1 : -1;
        const i64 pr = pond(x);
        b.r = pr >= 0 ? pr : riv[static_cast<std::size_t>(b.i)].r;
        // The flood plain: 34 m at least beside the water, and all of the belt the river wanders in.
        const i64 off = y - axis_y(x);
        b.north = off > 0;
        i64 belt = 70000 + 60000 * (vnoise(x, b.north ? 5000000 : 0, 520000, 21) + 1024) / 2048;
        i64 beside = 34000;
        const i64 dw = x - xw * kT;
        if (dw > -22 * kT && dw < -kT) belt += 50000 * hump(dw + 10 * kT, 12 * kT) / 1024; // the pond's meadows
        if (!b.north && dw > -4 * kT && dw < 18 * kT) { // the town stands at the terrace's edge
            belt = lerp(belt, 14000, hump(dw - 7 * kT, 11 * kT));
            beside = lerp(beside, 14000, hump(dw - 7 * kT, 11 * kT));
        }
        b.t = std::min(b.d - b.r - beside, std::abs(off) - belt);
        if (g_coast >= 0 && !cliff_at(y)) b.t = std::min(b.t, -sea_d(x, y) - 24000); // a low coastal plain behind the beach
        return b;
    }
    i64 ridge_crest(i64 x) const { return base_y + amp1 * vnoise(x, 0, 760000, 11) / 2048 + ridge_off + 50000 * vnoise(x, 0, 430000, 31) / 1024; }
    // The land's height in cm, anywhere (also beyond the map's edge).
    i64 land_cm(i64 x, i64 y) const { return land_cm(x, y, bank(x, y)); }
    i64 land_cm(i64 x, i64 y, const Bank& bk) const {
        const bool north = bk.north;
        // The plain lies a metre over the water; above the weir that is a metre higher, a step
        // that is three tiles long on the plain and is gone by the top of the scarp.
        const i64 step = 100 * ease(((xw * kT + 3 * kT / 2) - x) * 1024 / (3 * kT)) / 1024;
        const i64 t = bk.t;
        if (t <= 0) return (Wl + 1) * 100 + step;
        i64 h = (Wl + 1) * 100 + step * (1024 - ease(t * 1024 / 42000)) / 1024;
        h += 400 * ease(t * 1024 / 42000) / 1024;                    // the scarp up to the terrace
        h += std::min<i64>(t / 520, north ? 700 : 900);              // and on up, gently
        const i64 open = ease(t * 1024 / 170000);
        const i64 combe = 1024 - std::abs(vnoise(x, y, 340000, 47));  // dry valleys run down to the river
        h += (fbm(x, y, 420000, 3, 41) * 380 / 1024 + vnoise(x, y, 130000, 45) * 90 / 1024 - 260 * hump(1024 - combe, 300) / 1024) * open / 1024;
        if (h < (Wl + 2) * 100 + step) h = (Wl + 2) * 100 + step;
        i64 high = 0;
        if (north) {
            // The ridge: a crest some 650 m north of the river, a plateau beyond it, one saddle.
            const i64 crest = ridge_crest(x);
            i64 rh = ridge_h * (700 + 324 * (vnoise(x, 7, 600000, 33) + 1024) / 2048) / 1024;
            rh = rh * (1024 - 560 * hump(x - (spur_x > kSpan / 2 ? spur_x - 560000 : spur_x + 560000), 230000) / 1024) / 1024;
            const i64 dn = y - crest;
            const i64 across = dn < 0 ? hump(dn, 270000) : std::max<i64>(hump(dn, 420000), 560);
            high = rh * across / 1024;
            // The spur: a shoulder of the ridge that comes down to the edge of the flood plain.
            const i64 nose = axis_y(spur_x) + 190000;
            if (crest > nose + 100000) {
                const i64 axis = spur_x + 90000 * vnoise(0, y, 260000, 35) / 1024;
                const i64 v = std::clamp<i64>((y - nose) * 1024 / (crest - nose), 0, 1024);
                const i64 sh = rh * (470 + 380 * v / 1024) / 1024 * (900 + 124 * vnoise(0, y, 170000, 36) / 1024) / 1024;
                const i64 off = y >= nose ? std::abs(x - axis) : dist(x - axis, y - nose);
                high = std::max(high, sh * hump(off, 135000 + 40000 * (vnoise(0, y, 210000, 37) + 1024) / 2048) / 1024 * std::min<i64>(1024, ease(t * 1024 / 60000)) / 1024);
            }
        } else {
            high = hill_h * hump(dist(x - hill_x, y - hill_y), 260000) / 1024 * std::min<i64>(1024, ease(t * 1024 / 60000)) / 1024; // one low hill in the south
        }
        return std::min<i64>(h + high, 5800);
    }

    std::vector<int> isle;        // points of the river where it spreads round an island
    std::vector<int> brook;       // the brook's corners, from its mouth up
    std::vector<int> brook_level; // per corner: the brook's water level there, or 0
    void shape_land() {
        // The seed's choices.
        xw = (104 + static_cast<int>(rng.below(48))) * S;
        xb = xw + 5;
        base_y = (108 + static_cast<i64>(rng.below(26))) * S * kT;
        amp1 = 60000 + static_cast<i64>(rng.below(50000));
        amp2 = 20000 + static_cast<i64>(rng.below(15000));
        ridge_off = (78 + static_cast<i64>(rng.below(12))) * S * kT;
        ridge_h = 2400 + static_cast<i64>(rng.below(900));
        const int side = rng.below(2) != 0 ? 1 : -1;
        spur_x = (xw + side * (44 + static_cast<int>(rng.below(24))) * S) * kT;
        hill_x = (40 + static_cast<i64>(rng.below(176))) * S * kT;
        hill_y = (16 + static_cast<i64>(rng.below(40))) * S * kT;
        hill_h = 800 + static_cast<i64>(rng.below(700));
        yrow = static_cast<int>((axis_raw(xw * kT) + kT / 2) / kT);
        march_river();
        // An island or two: where the river turns hardest, far from the weir, it spreads round a
        // bar. And a backwater: an old bend the river has left, still joined at its lower end.
        const int n = static_cast<int>(riv.size());
        std::vector<int> bends;
        for (int i = 20; i < n - 20; ++i) {
            const RP& p = riv[static_cast<std::size_t>(i)];
            if (p.x < 12 * kT || p.x > kSpan - 12 * kT || std::abs(p.x - xw * kT) < 34 * kT) continue;
            if (std::abs(p.bend) > 480 && std::abs(p.bend) >= std::abs(riv[static_cast<std::size_t>(i) - 1].bend) && std::abs(p.bend) > std::abs(riv[static_cast<std::size_t>(i) + 1].bend)) bends.push_back(i);
        }
        int isles = 0;
        int waters = 0;
        // (In turn along the river, starting where the seed says: a backwater, an island, a bend left alone.)
        const u32 first = hash3(static_cast<i64>(bends.size()), 0, 15);
        for (std::size_t k = 0; k < bends.size(); ++k) {
            const int i = bends[k];
            const u32 h = first + static_cast<u32>(k);
            if (h % 3 == 0 && isles < 2) {
                for (int j = -9; j <= 9; ++j) riv[static_cast<std::size_t>(i + j)].r += 9500 * hump(j, 10) / 1024;
                isle.push_back(i);
                ++isles;
            } else if (h % 3 == 1 && waters < 2) {
                // It leaves on the outside of the bend and curls round for some 80 m.
                const RP& p = riv[static_cast<std::size_t>(i)];
                const int out = p.bend > 0 ? -1 : 1;
                const RP& q = riv[static_cast<std::size_t>(i) + 4];
                i64 th = steps_of_line(q.x - p.x, q.y - p.y) + out * 11000;
                i64 ax = p.x;
                i64 ay = p.y;
                for (int s = 0; s < 22; ++s) {
                    arms.push_back({ax, ay});
                    ax += 4000 * isin16(th + 16384) / 16384;
                    ay += 4000 * isin16(th) / 16384;
                    th -= out * 1500;
                }
                ++waters;
            }
        }
        lev.assign(C * C, 0);
        wet.assign(C * C, 0);
        for (int cy = 0; cy < C; ++cy)
            for (int cx = 0; cx < C; ++cx) {
                const i64 x = cx * kT;
                const i64 y = cy * kT;
                const Bank bk = bank(x, y);
                if (bk.d <= bk.r + 12 || sea_d(x, y) > 0) wet[ci(cx, cy)] = 1; // (12 mm: the line's own rounding)
                lev[ci(cx, cy)] = static_cast<int>((land_cm(x, y, bk) + 50) / 100);
            }
        for (const auto& a : arms) {
            const int ax = static_cast<int>(a.first / kT);
            const int ay = static_cast<int>(a.second / kT);
            for (int cy = std::max(1, ay - 1); cy <= std::min(N - 1, ay + 2); ++cy)
                for (int cx = std::max(1, ax - 1); cx <= std::min(N - 1, ax + 2); ++cx)
                    if (dist(cx * kT - a.first, cy * kT - a.second) <= 6000 && bank(cx * kT, cy * kT).t < -4000) wet[ci(cx, cy)] = 1;
        }
        // The island: the corner nearest the middle of the widened bend, dry, if water lies all round it.
        for (const int i : isle) {
            const RP& p = riv[static_cast<std::size_t>(i)];
            const int cx = static_cast<int>((p.x + kT / 2) / kT);
            const int cy = static_cast<int>((p.y + kT / 2) / kT);
            bool ring = cx > 1 && cy > 1 && cx < N - 1 && cy < N - 1;
            for (int dy = -1; dy <= 1 && ring; ++dy)
                for (int dx = -1; dx <= 1 && ring; ++dx) ring = wet[ci(cx + dx, cy + dy)] != 0;
            if (ring) wet[ci(cx, cy)] = 3; // (3: an island; made dry land when the bed is laid)
        }
    }
    // The heading (65536ths of a turn, 0 = east, counter-clockwise) of a line.
    static i64 steps_of_line(i64 dx, i64 dy) {
        i64 best = 0;
        i64 most = -(static_cast<i64>(1) << 60);
        for (i64 a = 0; a < 65536; a += 256) {
            const i64 dot = dx * isin16(a + 16384) + dy * isin16(a);
            if (dot > most) {
                most = dot;
                best = a;
            }
        }
        return best;
    }
};

// ---- Sites, benches and the finished ground ----------------------------------------------
// A settlement stands on a bench: its ground is levelled, as old places are, and that is also
// the level ground a station will want at its edge. The market town stands on the terrace's
// edge south of the bridge. The two villages are the two best sites that are 600 to 900 m
// from the town and from each other.
void Gen_sites(Gen& g) {
    Town m;
    m.market = true;
    m.rank = 0;
    m.cx = g.xb + (g.rng.below(2) != 0 ? 4 : -4) + static_cast<int>(g.rng.below(3)) - 1;
    m.cy = g.yrow - 14 - static_cast<int>(g.rng.below(3));
    m.radius = 24;
    m.want = g.scaled(1200);
    g.towns.push_back(m);
    struct Site {
        int x, y;
        i64 score;
    };
    std::vector<Site> sites;
    for (int y = 30; y <= N - 30; y += 3)
        for (int x = 30; x <= N - 30; x += 3) {
            const i64 dm = dist(x - m.cx, y - m.cy);
            if (dm < 76 || dm > 110) continue;
            const i64 px = x * kT;
            const i64 py = y * kT;
            if (g.bank(px, py).t < 110000) continue; // not on the flood plain, nor at its edge
            i64 lo = 1 << 30;
            i64 hi = 0;
            for (int dy = -12; dy <= 12; dy += 4)
                for (int dx = -12; dx <= 12; dx += 4) {
                    const i64 h = g.land_cm(px + dx * kT, py + dy * kT);
                    lo = std::min(lo, h);
                    hi = std::max(hi, h);
                }
            if (hi - lo > 700) continue; // too steep a place for a village
            sites.push_back({x, y, (hi - lo) + static_cast<i64>(hash3(x, y, 61) % 300)});
        }
    if (S >= 4) {
        // The 8 km county: three smaller market towns 300 to 460 tiles from the city-to-be and
        // 280 or more from each other (one across the river if the land has room), then eight
        // villages spread between them, each as far from every place as it can be (and 90 tiles
        // at least), 40 tiles or more from the county's edge. Flat sites only, off the plain.
        std::vector<Site> all;
        for (int y = 40; y <= N - 40; y += 4)
            for (int x = 40; x <= N - 40; x += 4) {
                if (g.bank(x * kT, y * kT).t < 110000) continue;
                i64 lo = 1 << 30;
                i64 hi = 0;
                for (int dy = -12; dy <= 12; dy += 4)
                    for (int dx = -12; dx <= 12; dx += 4) {
                        const i64 h = g.land_cm((x + dx) * kT, (y + dy) * kT);
                        lo = std::min(lo, h);
                        hi = std::max(hi, h);
                    }
                if (hi - lo > 700) continue;
                all.push_back({x, y, (hi - lo) + static_cast<i64>(hash3(x, y, 61) % 300)});
            }
        std::sort(all.begin(), all.end(), [](const Site& a, const Site& b) { return a.score != b.score ? a.score < b.score : (a.y != b.y ? a.y < b.y : a.x < b.x); });
        bool north_town = false;
        for (int pass = 0; pass < 2 && g.towns.size() < 4; ++pass)
            for (const Site& s : all) {
                if (g.towns.size() >= 4) break;
                const i64 dm = dist(s.x - m.cx, s.y - m.cy);
                if (dm < 300 || dm > 460 || std::min(std::min(s.x, s.y), std::min(N - 1 - s.x, N - 1 - s.y)) < 110) continue;
                const bool n_side = g.bank(s.x * kT, s.y * kT).side > 0;
                if (pass == 0 && !north_town && !n_side && g.towns.size() == 3) continue; // the last town of the first pass: across the river
                bool clear = true;
                for (const Town& o : g.towns) clear = clear && (o.rank == 0 || dist(o.cx - s.x, o.cy - s.y) >= 280);
                if (!clear) continue;
                Town t2;
                t2.cx = s.x;
                t2.cy = s.y;
                t2.market = true;
                t2.rank = 1;
                t2.radius = 18;
                t2.want = g.scaled(650 + static_cast<int>(hash3(s.x, s.y, 64) % 150));
                g.towns.push_back(t2);
                north_town = north_town || n_side;
            }
        while (g.towns.size() < 12) {
            const Site* best = nullptr;
            i64 best_d = -1;
            for (const Site& s : all) {
                i64 dmin = static_cast<i64>(1) << 40;
                for (const Town& o : g.towns) dmin = std::min(dmin, dist(o.cx - s.x, o.cy - s.y) - (o.rank == 0 ? 30 : 0));
                if (dmin < 90) continue;
                dmin = std::min(dmin, static_cast<i64>(2 * std::min(std::min(s.x, s.y), std::min(N - 1 - s.x, N - 1 - s.y)))); // the county's edge counts as a place half as far
                const i64 d = dmin * 1000 - s.score; // as far from every place as can be; the flatter of two
                if (d > best_d) {
                    best_d = d;
                    best = &s;
                }
            }
            if (best == nullptr) break;
            Town v;
            v.cx = best->x;
            v.cy = best->y;
            v.radius = 14;
            v.want = g.scaled(300 + static_cast<int>(hash3(v.cx, v.cy, 62) % 90));
            g.towns.push_back(v);
        }
        if (g.towns.size() < 12) g.fail("no room for the 8 km county's towns and villages");
        return;
    }
    if (S > 1) {
        // The decades county: five villages 110 to 200 tiles from the town (beyond the land it
        // grows over) and 80 or more from each other, the flattest first, on both sides of the river.
        std::vector<Site> far;
        for (int y = 30; y <= N - 30; y += 3)
            for (int x = 30; x <= N - 30; x += 3) {
                const i64 dm = dist(x - m.cx, y - m.cy);
                if (dm < 110 || dm > 200 || g.bank(x * kT, y * kT).t < 110000) continue;
                i64 lo = 1 << 30;
                i64 hi = 0;
                for (int dy = -12; dy <= 12; dy += 4)
                    for (int dx = -12; dx <= 12; dx += 4) {
                        const i64 h = g.land_cm((x + dx) * kT, (y + dy) * kT);
                        lo = std::min(lo, h);
                        hi = std::max(hi, h);
                    }
                if (hi - lo > 700) continue;
                far.push_back({x, y, (hi - lo) + static_cast<i64>(hash3(x, y, 61) % 300)});
            }
        std::sort(far.begin(), far.end(), [](const Site& a, const Site& b) { return a.score != b.score ? a.score < b.score : (a.y != b.y ? a.y < b.y : a.x < b.x); });
        int north = 0;
        for (int pass = 0; pass < 2 && g.towns.size() < 6; ++pass)
            for (const Site& s : far) {
                if (g.towns.size() >= 6) break;
                const bool n_side = g.bank(s.x * kT, s.y * kT).side > 0;
                if (pass == 0 && n_side && north >= 2) continue; // at most two across the river at first
                bool clear = true;
                for (const Town& o : g.towns) clear = clear && (o.market || dist(o.cx - s.x, o.cy - s.y) >= 80);
                if (!clear) continue;
                Town v;
                v.cx = s.x;
                v.cy = s.y;
                v.radius = 14;
                v.want = g.scaled(300 + static_cast<int>(hash3(v.cx, v.cy, 62) % 90));
                g.towns.push_back(v);
                north += n_side ? 1 : 0;
            }
        if (g.towns.size() < 6) g.fail("no five village sites round the town");
        return;
    }
    i64 best = 1 << 30;
    int ba = -1;
    int bb = -1;
    for (std::size_t a = 0; a < sites.size(); ++a)
        for (std::size_t b = a + 1; b < sites.size(); ++b) {
            const i64 d = dist(sites[a].x - sites[b].x, sites[a].y - sites[b].y);
            if (d < 76 || d > 110) continue;
            // One village across the river from the town if the land allows it.
            const bool na = g.bank(sites[a].x * kT, sites[a].y * kT).side > 0;
            const bool nb = g.bank(sites[b].x * kT, sites[b].y * kT).side > 0;
            i64 score = sites[a].score + sites[b].score + (na || nb ? 0 : 500) + (na && nb ? 250 : 0);
            if (g_coast >= 0) { // a port town: one of the villages as near the coast as the land lets it stand
                const i64 ca = -g.sea_d(sites[a].x * kT, sites[a].y * kT), cb = -g.sea_d(sites[b].x * kT, sites[b].y * kT);
                score += std::max<i64>(0, std::min(ca, cb)) / kT * 40;
            }
            if (score < best) {
                best = score;
                ba = static_cast<int>(a);
                bb = static_cast<int>(b);
            }
        }
    if (ba < 0) {
        g.fail("no two village sites 600 to 900 m from the town and from each other");
        return;
    }
    for (const int k : {ba, bb}) {
        Town v;
        v.cx = sites[static_cast<std::size_t>(k)].x;
        v.cy = sites[static_cast<std::size_t>(k)].y;
        v.radius = 14;
        v.want = g.scaled(300 + static_cast<int>(hash3(v.cx, v.cy, 62) % 90));
        g.towns.push_back(v);
    }
}

void Gen_finish_land(Gen& g) {
    // Benches: each place levelled to the height of its middle, easing out over 80 m.
    for (Town& tn : g.towns) {
        tn.level = static_cast<int>((g.land_cm(tn.cx * kT, tn.cy * kT) + 50) / 100);
        if (tn.market) tn.level = g.Wl + 5; // six metres over the water below the weir, as a bridge town stands
        const int reach = tn.radius + 12;
        for (int cy = std::max(0, tn.cy - reach); cy <= std::min(N, tn.cy + reach); ++cy)
            for (int cx = std::max(0, tn.cx - reach); cx <= std::min(N, tn.cx + reach); ++cx) {
                if (g.wet[Gen::ci(cx, cy)] != 0) continue;
                const i64 d = dist((cx - tn.cx) * kT, (cy - tn.cy) * kT);
                const i64 keep = ease((d - (tn.radius + 2) * kT) * 1024 / (10 * kT));
                // (Not down onto the flood plain: the bench stops where the plain begins.)
                const i64 px = cx * kT;
                const i64 py = cy * kT;
                const i64 e = g.bank(px, py).t;
                if (e <= 0) continue;
                const i64 hold = std::min<i64>(1024 - keep, ease(e * 1024 / 30000));
                g.lev[Gen::ci(cx, cy)] = static_cast<int>((lerp(g.land_cm(px, py), tn.level * 100, hold) + 50) / 100);
            }
    }
    // Islands: dry, a metre over the water.
    for (int cy = 0; cy < C; ++cy)
        for (int cx = 0; cx < C; ++cx)
            if (g.wet[Gen::ci(cx, cy)] == 3) {
                g.wet[Gen::ci(cx, cy)] = 0;
                g.lev[Gen::ci(cx, cy)] = g.water_at(cx * kT) + 1;
            }
    // The bed: a metre of water at the edge, two in the middle.
    for (int cy = 0; cy < C; ++cy)
        for (int cx = 0; cx < C; ++cx) {
            if (g.wet[Gen::ci(cx, cy)] == 0) continue;
            bool edge = false;
            for (int e = 0; e < 4; ++e) {
                const int nx = cx + (e == 0) - (e == 1);
                const int ny = cy + (e == 2) - (e == 3);
                if (nx >= 0 && ny >= 0 && nx < C && ny < C && g.wet[Gen::ci(nx, ny)] == 0) edge = true;
            }
            g.lev[Gen::ci(cx, cy)] = g.Wl - (edge ? 1 : 2);
            if (g_coast >= 0 && !edge) { // the sea: 3 m deep a few tiles out
                const i64 sd = g.sea_d(cx * kT, cy * kT);
                if (sd > 0) g.lev[Gen::ci(cx, cy)] = g.Wl - static_cast<int>(std::clamp<i64>(2 + sd / (3 * kT), 2, 3));
            }
        }
    // No brook. One that falls to the river has to step down a level at a time, and the engine
    // cannot draw water at two levels meeting (docs/core/county.md, "Not good enough yet"); one at
    // the river's level all the way would need a gully cut metres deep into the hill. The rest of
    // the generator still knows a brook (fords, its tiles), and finds none.
    g.brook_level.assign(C * C, 0);
    // Dry land beside the water stands a metre over it (the crest's own column with the pond).
    for (int cy = 0; cy < C; ++cy)
        for (int cx = 0; cx < C; ++cx)
            if (g.wet[Gen::ci(cx, cy)] == 0) g.lev[Gen::ci(cx, cy)] = std::max(g.lev[Gen::ci(cx, cy)], g.water_at(cx * kT) + 1);
    // The stone bridge: its lane meets it three metres over the water on both banks.
    for (const int cx : {g.xb, g.xb + 1})
        for (const int cy : {g.yrow - 1, g.yrow + 1}) g.lev[Gen::ci(cx, cy)] = g.Wl + 3;
    // No edge steeper than four levels: lower what stands too high over its neighbour.
    for (bool again = true; again;) {
        again = false;
        for (int cy = 0; cy < C; ++cy)
            for (int cx = 0; cx < C; ++cx) {
                if (g.wet[Gen::ci(cx, cy)] != 0) continue;
                int& h = g.lev[Gen::ci(cx, cy)];
                for (int e = 0; e < 4; ++e) {
                    const int nx = cx + (e == 0) - (e == 1);
                    const int ny = cy + (e == 2) - (e == 3);
                    if (nx < 0 || ny < 0 || nx >= C || ny >= C) continue;
                    if (h > g.lev[Gen::ci(nx, ny)] + kMaxCornerStep) {
                        h = g.lev[Gen::ci(nx, ny)] + kMaxCornerStep;
                        again = true;
                    }
                }
            }
    }
}

// ---- What stands on the land ---------------------------------------------------------------
enum Use : u8 { uFree = 0, uLane, uStreet, uSquare, uBuilt, uGarden, uYard, uStation, uChurchyard, uFord, uWood, uBar, uGreen, uBack, uWorks };

struct House {
    const char* id;
    int x, y, w, h, rot; // footprint's low corner tile, its size as it lies, quarter turns
    int town;
};
struct Strip { // level ground kept free at a settlement's edge: where a station would go
    int x0, y0, x1, y1;
    bool ns;
};
struct Dot {
    i32 x, y, r;
    u8 tree;
};
struct Leaf { // a field
    int block;
    i64 cx, cy;      // its middle, mm
    i64 size;        // its shorter side, mm
    Ground crop;
    int rows;
    bool stock;      // a pasture that may carry a herd
    bool wild;       // 2050: no longer farmed, a young wood
};
struct Node { // of a block's field tree: a split, or a leaf
    int axis;        // 0 split across u, 1 across v, -1 leaf
    i64 pos;
    int a, b;        // children, or a = the leaf's index
    i64 u0, v0, u1, v1;
};
struct Block { // a stretch of country with one lie to its fields: the land nearest to its middle
    int sx, sy;         // its middle, tiles
    int angle;          // of its field system, 256ths of a turn
    int root;
};

struct Build {
    Gen& g;
    std::vector<u8> ground;   // Ground per tile, as decided
    std::vector<u8> var;      // ground_var per tile
    std::vector<i8> water;    // water level per tile, or kNoWater
    std::vector<u8> use;
    std::vector<u8> town;     // settlement index + 1 inside its built-up round
    std::vector<int> field;   // leaf index + 1
    std::vector<House> houses;
    std::vector<Strip> strips;
    std::vector<std::vector<Dot>> dots;
    std::vector<Block> blocks;
    std::vector<Node> nodes;
    std::vector<Leaf> leaves;
    int ford_x = -1;
    bool ford_built = false;
    int objects = 0;
    bool towns_in_core = false;

    explicit Build(Gen& gen)
        : g(gen), ground(N * N, static_cast<u8>(Ground::Grass)), var(N * N, 0), water(N * N, kNoWater), use(N * N, uFree), town(N * N, 0), field(N * N, 0), dots(N * N) {}
    int level(int cx, int cy) const { return g.lev[Gen::ci(cx, cy)]; }
    int lo(int x, int y) const { return std::min(std::min(level(x, y), level(x + 1, y)), std::min(level(x, y + 1), level(x + 1, y + 1))); }
    int hi(int x, int y) const { return std::max(std::max(level(x, y), level(x + 1, y)), std::max(level(x, y + 1), level(x + 1, y + 1))); }
    static bool in(int x, int y) { return x >= 0 && y >= 0 && x < N && y < N; }
    Ground at(int x, int y) const { return static_cast<Ground>(ground[Gen::ti(x, y)]); }
    void set(int x, int y, Ground gr, int v = -1) {
        ground[Gen::ti(x, y)] = static_cast<u8>(gr);
        if (v >= 0) var[Gen::ti(x, y)] = static_cast<u8>(v);
    }
    bool is_water(int x, int y) const { return water[Gen::ti(x, y)] != kNoWater; }
    u8& used(int x, int y) { return use[Gen::ti(x, y)]; }
    u8 used(int x, int y) const { return use[Gen::ti(x, y)]; }
    std::vector<char> plain_t;  // per tile: on the flood plain
    std::vector<char> throat_t = std::vector<char>(N * N, 0); // per tile: in line with a station ground's end, kept from roads and buildings
    void throats(const Strip& st) { // six tiles beyond each end, in line with the middle, so a line can leave it straight
        for (int s = 1; s <= 6; ++s) {
            const int a[2][2] = {{st.ns ? (st.x0 + st.x1) / 2 : st.x0 - s, st.ns ? st.y0 - s : (st.y0 + st.y1) / 2}, {st.ns ? (st.x0 + st.x1) / 2 : st.x1 + s, st.ns ? st.y1 + s : (st.y0 + st.y1) / 2}};
            for (const auto& q : a)
                if (in(q[0], q[1])) throat_t[static_cast<std::size_t>(Gen::ti(q[0], q[1]))] = 1;
        }
    }
    bool throat(int x, int y) const { return throat_t[static_cast<std::size_t>(Gen::ti(x, y))] != 0; }
    std::vector<char> brook_t;  // per tile: the brook's water, not the river's
    bool on_plain(int x, int y) const { return plain_t[Gen::ti(x, y)] != 0; }

    void lay_water() {
        if (plain_t.empty()) {
            plain_t.assign(N * N, 0);
            for (int y = 0; y < N; ++y)
                for (int x = 0; x < N; ++x) plain_t[Gen::ti(x, y)] = g.bank(x * kT + kT / 2, y * kT + kT / 2).t < 0 ? 1 : 0;
        }
        brook_t.assign(N * N, 0);
        for (int y = 0; y < N; ++y)
            for (int x = 0; x < N; ++x) {
                bool river = false;
                int brook = 0;
                for (int k = 0; k < 4; ++k) {
                    const int c = Gen::ci(x + (k & 1), y + (k >> 1));
                    river = river || g.wet[c] == 1;
                    if (g.wet[c] == 2) brook = std::max(brook, g.brook_level[c]);
                }
                water[Gen::ti(x, y)] = river ? static_cast<i8>(x < g.xw ? g.Wu : g.Wl) : (brook != 0 ? static_cast<i8>(brook) : kNoWater);
                brook_t[Gen::ti(x, y)] = !river && brook != 0 ? 1 : 0;
            }
    }
    // Gravel on the inside of the river's bends.
    void gravel() {
        for (int y = 1; y < N - 1; ++y)
            for (int x = 1; x < N - 1; ++x) {
                if (is_water(x, y) || used(x, y) != uFree || std::abs(x - g.xw) < 20) continue;
                bool by = false;
                for (int e = 0; e < 4; ++e) by = by || (is_water(x + (e == 0) - (e == 1), y + (e == 2) - (e == 3)) && brook_t[Gen::ti(x + (e == 0) - (e == 1), y + (e == 2) - (e == 3))] == 0);
                if (!by) continue;
                const Gen::Bank bk = g.bank(x * kT + kT / 2, y * kT + kT / 2);
                const int bend = g.riv[static_cast<std::size_t>(bk.i)].bend;
                if (std::abs(bend) > 430 && (bend > 0) == (bk.side > 0)) used(x, y) = uBar;
            }
        if (g_coast >= 0) // beaches: low land beside the sea is sand
            for (int y = 1; y < N - 1; ++y)
                for (int x = 1; x < N - 1; ++x) {
                    if (is_water(x, y) || used(x, y) != uFree || hi(x, y) > g.Wl + 2) continue;
                    bool by = false;
                    for (int dy = -1; dy <= 1; ++dy)
                        for (int dx = -1; dx <= 1; ++dx) by = by || (is_water(x + dx, y + dy) && g.sea_d((x + dx) * kT + kT / 2, (y + dy) * kT + kT / 2) > 0);
                    if (by) used(x, y) = uBar;
                }
        if (g_coast >= 0) ports();
    }
    // Two ports on the coast (docs/core/county.md, "The coast"): a row of six low tiles along the
    // shore, their fronts on the sea, kept free for a quay (as a station ground is), and the sea
    // dredged 3 m deep in front of it. One near the river's mouth, one 80 tiles or more along the coast.
    struct Port {
        int x = 0, y0 = 0, len = 0; // the quay's tiles (x, y0 .. y0 + len - 1), its front facing east
    };
    std::vector<Port> port_list;
    void ports() {
        const int len = 6;
        const i64 mouth = g.axis_raw(kSpan);
        // Per row: the last land tile before the sea (scanning east from the middle), or -1.
        const auto shore = [&](int y) {
            for (int x = N / 2; x < N - 1; ++x)
                if (is_water(x + 1, y) && g.sea_d((x + 1) * kT + kT / 2, y * kT + kT / 2) > -kT) return is_water(x, y) ? -1 : x;
            return -1;
        };
        const auto site = [&](int y0, int& qx) {
            int lo_x = N, hi_x = -1;
            for (int y = y0 - 1; y <= y0 + len; ++y) {
                const int sx = shore(y);
                if (sx < 0) return false;
                lo_x = std::min(lo_x, sx);
                hi_x = std::max(hi_x, sx);
            }
            if (hi_x - lo_x > 2) return false;
            for (int y = y0 - 1; y <= y0 + len; ++y)
                for (int x = lo_x - 1; x <= hi_x; ++x)
                    if (!is_water(x, y) && (hi(x, y) > g.Wl + 3 || (used(x, y) != uFree && used(x, y) != uBar))) return false;
            qx = lo_x;
            return true;
        };
        // Port 1 beside the port town (the place nearest the coast, if one stands within 40 tiles of
        // it), else beside the estuary; port 2 80 tiles or more along the coast.
        i64 target_y = mouth;
        {
            i64 nearest = 40 * S * kT;
            for (const Town& tn : g.towns) {
                const i64 c = -g.sea_d(tn.cx * kT, tn.cy * kT);
                if (c >= 0 && c < nearest) {
                    nearest = c;
                    target_y = tn.cy * kT;
                }
            }
        }
        for (int pass = 0; pass < 2; ++pass) {
            int best_y = -1, best_x = -1;
            i64 best = static_cast<i64>(1) << 60;
            for (int y = 10; y + len < N - 10; ++y) {
                int qx = -1;
                if (!site(y, qx)) continue;
                const i64 dm = std::abs((y + len / 2) * kT - mouth);
                i64 score = std::abs((y + len / 2) * kT - target_y);
                if (pass == 0 && dm < 14 * S * kT) continue; // beside the estuary, not in its mouth
                if (pass == 1) {
                    const int d = std::abs(y - port_list[0].y0);
                    if (d < 80 * S) continue;
                    score = std::abs(d - 110 * S);
                }
                if (score < best) {
                    best = score;
                    best_x = qx;
                    best_y = y;
                }
            }
            if (best_y < 0) {
                g.fail("no port site on the coast");
                return;
            }
            Port pt;
            pt.x = best_x;
            pt.y0 = best_y;
            pt.len = len;
            port_list.push_back(pt);
            // The shore made straight: the quay's tiles and the land behind a metre over the sea, and
            // the sea from its front edge on, 3 m deep from a tile out (dredged).
            for (int cy = best_y; cy <= best_y + len; ++cy) {
                for (int cx = best_x - 1; cx <= best_x + 1; ++cx) {
                    g.wet[Gen::ci(cx, cy)] = 0;
                    g.lev[Gen::ci(cx, cy)] = g.Wl + 1;
                }
                for (int cx = best_x + 2; cx <= best_x + 5 && cx < C; ++cx) {
                    const bool end = cy == best_y || cy == best_y + len;
                    g.wet[Gen::ci(cx, cy)] = 1;
                    g.lev[Gen::ci(cx, cy)] = std::min(g.lev[Gen::ci(cx, cy)], end ? g.Wl - 1 : g.Wl - 3);
                }
            }
            for (int y = best_y; y < best_y + len; ++y) used(best_x, y) = uStation;
            lay_water();
            std::printf("port %d: quay ground x %d, y %d..%d, front east\n", pass + 1, best_x, best_y, best_y + len - 1);
        }
    }
    // The first ground: meadow on the flood plain, grass elsewhere. Everything later paints over it.
    void first_ground() {
        for (int y = 0; y < N; ++y)
            for (int x = 0; x < N; ++x) set(x, y, on_plain(x, y) ? Ground::Meadow : Ground::Grass, pick(x, y, 70, 16) << 4);
    }

    // -- Station ground: a level strip at the settlement's edge, on the side the other places lie.
    void station_ground() {
        for (std::size_t k = 0; k < g.towns.size(); ++k) {
            const Town& tn = g.towns[k];
            i64 ox = 0;
            i64 oy = 0;
            for (const Town& other : g.towns) {
                ox += other.cx - tn.cx;
                oy += other.cy - tn.cy;
            }
            const int len = tn.market ? 16 : 12;
            const int off = tn.radius * 5 / 8;
            i64 best = -(static_cast<i64>(1) << 40);
            Strip pickd{0, 0, 0, 0, false};
            bool found = false;
            const int dx[4] = {0, 1, 0, -1};
            const int dy[4] = {1, 0, -1, 0};
            for (int s = 0; s < 4; ++s) {
                const int mx = tn.cx + dx[s] * off;
                const int my = tn.cy + dy[s] * off;
                const bool ns = dx[s] != 0; // on the east or west side the strip runs north-south
                Strip st{ns ? mx - 1 : mx - len / 2, ns ? my - len / 2 : my - 1, ns ? mx + 1 : mx + len / 2 - 1, ns ? my + len / 2 - 1 : my + 1, ns};
                bool ok = true;
                for (int y = st.y0; y <= st.y1 && ok; ++y)
                    for (int x = st.x0; x <= st.x1 && ok; ++x) ok = in(x, y) && !is_water(x, y) && lo(x, y) == tn.level && hi(x, y) == tn.level && !on_plain(x, y);
                if (!ok) continue;
                const i64 score = dx[s] * ox + dy[s] * oy;
                if (score > best) {
                    best = score;
                    pickd = st;
                    found = true;
                }
            }
            if (!found) {
                g.fail("no level ground for a station at a settlement's edge");
                continue;
            }
            strips.push_back(pickd);
            throats(pickd);
            for (int y = pickd.y0; y <= pickd.y1; ++y)
                for (int x = pickd.x0; x <= pickd.x1; ++x) used(x, y) = uStation;
        }
    }

    // -- Lanes: the cheapest way on foot and by cart, round the hills, over the one bridge.
    int step_cost(int x, int y) const {
        if (is_water(x, y)) {
            if (x == g.xb && (y == g.yrow - 1 || y == g.yrow)) return 12;
            if (brook_t[Gen::ti(x, y)] != 0) return 70; // a brook is forded anywhere, straight across
            if (x == ford_x) return 110;
            return -1;
        }
        if (used(x, y) == uStation || used(x, y) == uWorks || throat(x, y)) return -1;
        if (used(x, y) == uLane || used(x, y) == uStreet) return 3;
        const int r = hi(x, y) - lo(x, y);
        return 10 + 12 * r + (r >= 4 ? 200 : 0) + (x < 2 || y < 2 || x > N - 3 || y > N - 3 ? 30 : 0);
    }
    void lane(int sx, int sy, int tx, int ty) {
        // The state is the tile and the way one came into it: a turn costs, so a lane runs in
        // long stretches with a corner now and then, never as a staircase.
        std::vector<int> cost(N * N * 4, 1 << 30);
        std::vector<int> from(N * N * 4, -1);
        std::vector<std::pair<int, int>> heap;
        const auto push = [&](int c, int i) {
            heap.push_back({-c, i});
            std::push_heap(heap.begin(), heap.end());
        };
        for (int e = 0; e < 4; ++e) {
            cost[Gen::ti(sx, sy) * 4 + e] = 0;
            push(0, Gen::ti(sx, sy) * 4 + e);
        }
        int end = -1;
        while (!heap.empty()) {
            std::pop_heap(heap.begin(), heap.end());
            const int c = -heap.back().first;
            const int i = heap.back().second;
            heap.pop_back();
            if (c != cost[i]) continue;
            if (i / 4 == Gen::ti(tx, ty)) {
                end = i;
                break;
            }
            const int x = (i / 4) % N;
            const int y = (i / 4) / N;
            for (int e = 0; e < 4; ++e) {
                const int nx = x + (e == 0) - (e == 1);
                const int ny = y + (e == 2) - (e == 3);
                if (!in(nx, ny)) continue;
                const int sc = step_cost(nx, ny);
                if (sc < 0) continue;
                // (A bridge is crossed along its length, and a ford straight over.)
                const bool brook_here = is_water(x, y) && brook_t[Gen::ti(x, y)] != 0;
                const bool brook_next = is_water(nx, ny) && brook_t[Gen::ti(nx, ny)] != 0;
                if (brook_here && e != i % 4) continue;
                if (((is_water(nx, ny) && !brook_next) || (is_water(x, y) && !brook_here)) && nx != x) continue;
                const bool road = used(nx, ny) == uLane || used(nx, ny) == uStreet;
                const int wander = static_cast<int>(26 * (vnoise(nx * kT, ny * kT, 130000, 76) + 1024) / 2048 + 10 * (vnoise(nx * kT, ny * kT, 50000, 77) + 1024) / 2048); // it keeps to the easy ground, which is never straight
                const int nc = c + sc + (e != i % 4 && !road ? 9 : 0) + pick(nx, ny, 71, 2) + (road ? 0 : wander);
                if (nc < cost[Gen::ti(nx, ny) * 4 + e]) {
                    cost[Gen::ti(nx, ny) * 4 + e] = nc;
                    from[Gen::ti(nx, ny) * 4 + e] = i;
                    push(nc, Gen::ti(nx, ny) * 4 + e);
                }
            }
        }
        if (end < 0) {
            if (!lane_may_fail) g.fail("a lane found no way");
            return;
        }
        std::vector<int> way;
        for (int i = end; i >= 0; i = from[i]) way.push_back(i / 4);
        for (const int tile : bend(way)) {
            if (use[tile] == uFree || use[tile] == uBar) use[tile] = uLane;
            if (water[tile] == kNoWater) rclass[static_cast<std::size_t>(tile)] = static_cast<u8>(std::max<int>(rclass[static_cast<std::size_t>(tile)], lane_cls));
            if (water[tile] != kNoWater && brook_t[tile] == 0 && tile % N == ford_x) ford_built = true;
        }
    }
    // A way found tile by tile is a staircase. A lane is not: it runs in long easy lines and
    // bends gently between them. So the stretches across open country are redrawn: the
    // staircase is reduced to its turning points, the corners are cut three times over, and
    // the smooth line is put back on the tiles. Water crossings, the two tiles either side of
    // them and tiles that are road already stay as found.
    std::vector<int> bend(const std::vector<int>& way) const {
        const int n = static_cast<int>(way.size());
        std::vector<char> fixed(static_cast<std::size_t>(n), 0);
        for (int i = 0; i < n; ++i) {
            const int tile = way[static_cast<std::size_t>(i)];
            if (i == 0 || i == n - 1 || use[tile] == uLane || use[tile] == uStreet) fixed[static_cast<std::size_t>(i)] = 1;
            if (water[tile] != kNoWater)
                for (int j = std::max(0, i - 2); j <= std::min(n - 1, i + 2); ++j) fixed[static_cast<std::size_t>(j)] = 1;
        }
        struct P {
            i64 x, y;
        };
        std::vector<int> out;
        int i = 0;
        while (i < n) {
            if (fixed[static_cast<std::size_t>(i)] != 0) {
                out.push_back(way[static_cast<std::size_t>(i)]);
                ++i;
                continue;
            }
            int j = i;
            while (j < n && fixed[static_cast<std::size_t>(j)] == 0) ++j;
            // The stretch way[i..j) lies between way[i-1] and way[j], which stay.
            std::vector<P> pts;
            for (int k = i - 1; k <= j; ++k) pts.push_back({(way[static_cast<std::size_t>(k)] % N) * 1024 + 512, (way[static_cast<std::size_t>(k)] / N) * 1024 + 512});
            std::vector<int> drawn;
            bool ok = j - i >= 6;
            if (ok) {
                // Its turning points: the points that stand more than 1.7 tiles off the line between two kept ones.
                std::vector<char> keep(pts.size(), 0);
                keep.front() = keep.back() = 1;
                std::vector<std::pair<std::size_t, std::size_t>> todo = {{0, pts.size() - 1}};
                while (!todo.empty()) {
                    const std::pair<std::size_t, std::size_t> seg = todo.back();
                    todo.pop_back();
                    const i64 dx = pts[seg.second].x - pts[seg.first].x;
                    const i64 dy = pts[seg.second].y - pts[seg.first].y;
                    const i64 len = std::max<i64>(1, dist(dx, dy));
                    i64 far = 1740;
                    std::size_t at = 0;
                    for (std::size_t q = seg.first + 1; q < seg.second; ++q) {
                        const i64 off = std::abs((pts[q].x - pts[seg.first].x) * dy - (pts[q].y - pts[seg.first].y) * dx) / len;
                        if (off > far) {
                            far = off;
                            at = q;
                        }
                    }
                    if (at != 0) {
                        keep[at] = 1;
                        todo.push_back({seg.first, at});
                        todo.push_back({at, seg.second});
                    }
                }
                std::vector<P> line;
                for (std::size_t q = 0; q < pts.size(); ++q)
                    if (keep[q] != 0) line.push_back(pts[q]);
                for (int round = 0; round < 3 && line.size() > 2; ++round) {
                    std::vector<P> cut = {line.front()};
                    for (std::size_t q = 0; q + 1 < line.size(); ++q) {
                        cut.push_back({(line[q].x * 3 + line[q + 1].x) / 4, (line[q].y * 3 + line[q + 1].y) / 4});
                        cut.push_back({(line[q].x + line[q + 1].x * 3) / 4, (line[q].y + line[q + 1].y * 3) / 4});
                    }
                    cut.push_back(line.back());
                    line.swap(cut);
                }
                // Back on the tiles, each joined to the next by a side.
                int px = static_cast<int>(pts.front().x / 1024);
                int py = static_cast<int>(pts.front().y / 1024);
                for (std::size_t q = 0; q + 1 < line.size() && ok; ++q) {
                    const i64 len = std::max<i64>(1, dist(line[q + 1].x - line[q].x, line[q + 1].y - line[q].y));
                    const int steps = static_cast<int>(len / 96) + 1;
                    for (int s = 1; s <= steps && ok; ++s) {
                        const int tx = static_cast<int>((line[q].x + (line[q + 1].x - line[q].x) * s / steps) / 1024);
                        const int ty = static_cast<int>((line[q].y + (line[q + 1].y - line[q].y) * s / steps) / 1024);
                        while ((tx != px || ty != py) && ok) {
                            if (tx != px && ty != py) { // a corner step: by the side that is open ground
                                if (in(tx, py) && step_cost(tx, py) >= 0 && !is_water(tx, py)) px = tx;
                                else py = ty;
                            } else if (tx != px) px += tx > px ? 1 : -1;
                            else py += ty > py ? 1 : -1;
                            ok = in(px, py) && step_cost(px, py) >= 0 && !is_water(px, py) && used(px, py) != uStation;
                            if (ok && !(px == way[static_cast<std::size_t>(j)] % N && py == way[static_cast<std::size_t>(j)] / N)) drawn.push_back(Gen::ti(px, py));
                        }
                    }
                }
                ok = ok && px == way[static_cast<std::size_t>(j)] % N && py == way[static_cast<std::size_t>(j)] / N;
            }
            if (ok) out.insert(out.end(), drawn.begin(), drawn.end());
            else
                for (int k = i; k < j; ++k) out.push_back(way[static_cast<std::size_t>(k)]);
            i = j;
        }
        return out;
    }
    void lanes() {
        // A ford, where the river runs across the column in a few tiles, far from the bridge:
        // used if a lane wants it.
        for (int k = 0; k < 60 && ford_x < 0; ++k) {
            const int x = 24 + pick(k, 0, 72, N - 48);
            if (std::abs(x - g.xw) < 56) continue;
            bool ok = true;
            for (int c = x - 1; c <= x + 1 && ok; ++c) {
                int first = -1;
                int last = -1;
                int n = 0;
                for (int y = 0; y < N; ++y)
                    if (is_water(c, y) && brook_t[Gen::ti(c, y)] == 0) {
                        if (first < 0) first = y;
                        last = y;
                        ++n;
                    }
                ok = n >= 2 && n <= 6 && last - first + 1 == n;
            }
            if (ok) ford_x = x;
        }
        const Town& m = g.towns[0];
        // Bridge Street first: from the market over the stone bridge, and on to the nearest place
        // north of the river (or out of the county that way), whatever the other lanes choose.
        lane_cls = kRoadMain; // the roads between the places, over the bridge and out of the county are main roads
        lane(m.cx, m.cy, g.xb, g.yrow + 2);
        {
            int nearest = -1;
            for (std::size_t k = 1; k < g.towns.size(); ++k)
                if (g.bank(g.towns[k].cx * kT, g.towns[k].cy * kT).side > 0 && (nearest < 0 || std::abs(g.towns[k].cx - g.xb) < std::abs(g.towns[static_cast<std::size_t>(nearest)].cx - g.xb))) nearest = static_cast<int>(k);
            if (nearest >= 0) lane(g.xb, g.yrow + 2, g.towns[static_cast<std::size_t>(nearest)].cx, g.towns[static_cast<std::size_t>(nearest)].cy);
            else lane(g.xb, g.yrow + 2, std::clamp(g.xb + pick(g.xb, 0, 75, 31) - 15, 8, N - 9), N - 1);
        }
        for (std::size_t k = 1; k < g.towns.size(); ++k) {
            if (S >= 4 && g.towns[k].rank == 2) { // a village: to its nearest market town
                std::size_t best = 0;
                for (std::size_t j = 0; j < g.towns.size(); ++j)
                    if (g.towns[j].rank <= 1 && dist(g.towns[j].cx - g.towns[k].cx, g.towns[j].cy - g.towns[k].cy) < dist(g.towns[best].cx - g.towns[k].cx, g.towns[best].cy - g.towns[k].cy)) best = j;
                lane(g.towns[k].cx, g.towns[k].cy, g.towns[best].cx, g.towns[best].cy);
            } else {
                lane(m.cx, m.cy, g.towns[k].cx, g.towns[k].cy);
            }
        }
        if (S == 1 && g.towns.size() > 2) lane(g.towns[1].cx, g.towns[1].cy, g.towns[2].cx, g.towns[2].cy);
        for (std::size_t k = 1; k < g.towns.size() && S > 1; ++k) { // each village to its nearest neighbour
            std::size_t best = 0;
            for (std::size_t j = 1; j < g.towns.size(); ++j)
                if (j != k && (best == 0 || dist(g.towns[j].cx - g.towns[k].cx, g.towns[j].cy - g.towns[k].cy) < dist(g.towns[best].cx - g.towns[k].cx, g.towns[best].cy - g.towns[k].cy))) best = j;
            bool done = false; // (once a pair)
            for (std::size_t j = 1; j < k; ++j) {
                std::size_t bj = 0;
                for (std::size_t q = 1; q < g.towns.size(); ++q)
                    if (q != j && (bj == 0 || dist(g.towns[q].cx - g.towns[j].cx, g.towns[q].cy - g.towns[j].cy) < dist(g.towns[bj].cx - g.towns[j].cx, g.towns[bj].cy - g.towns[j].cy))) bj = q;
                done = done || (j == best && bj == k);
            }
            if (best != 0 && !done) lane(g.towns[k].cx, g.towns[k].cy, g.towns[best].cx, g.towns[best].cy);
        }
        // Out of the county: a road to each edge from the place nearest to it.
        for (int e = 0; e < 4; ++e) {
            int best = 1 << 30;
            int bx = 0;
            int by = 0;
            int sx = 0;
            int sy = 0;
            for (const Town& tn : g.towns) {
                const int ex = e == 0 ? 0 : (e == 1 ? N - 1 : std::clamp(tn.cx + pick(tn.cx, e, 73, 41) - 20, 8, N - 9));
                const int ey = e == 2 ? 0 : (e == 3 ? N - 1 : std::clamp(tn.cy + pick(tn.cy, e, 74, 41) - 20, 8, N - 9));
                const int d = std::abs(ex - tn.cx) + std::abs(ey - tn.cy);
                if (d < best) {
                    best = d;
                    bx = ex;
                    by = ey;
                    sx = tn.cx;
                    sy = tn.cy;
                }
            }
            if (!is_water(bx, by)) lane(sx, sy, bx, by);
        }
        lane_cls = kRoadLane;
        // A lane down to each port's quay ground, from the nearest place (docs/core/county.md, "The coast").
        for (const Port& pt : port_list) {
            const int px = pt.x - 1, py = pt.y0 + pt.len / 2;
            std::size_t best = 0;
            for (std::size_t k = 1; k < g.towns.size(); ++k)
                if (std::abs(g.towns[k].cx - px) + std::abs(g.towns[k].cy - py) < std::abs(g.towns[best].cx - px) + std::abs(g.towns[best].cy - py)) best = k;
            lane(g.towns[best].cx, g.towns[best].cy, px, py);
        }
        if (S > 1) {
            // The decades county: lanes over the country between the places, a point about every
            // 48 tiles joined to the nearest road and to its nearest neighbour, so farms have lanes
            // to stand on everywhere and not only along the main roads.
            std::vector<std::pair<int, int>> pts;
            const int cell = S >= 4 ? 72 : 48;
            for (int gy = 0; gy < N / cell; ++gy)
                for (int gx = 0; gx < N / cell; ++gx) {
                    const int x = gx * cell + 12 + pick(gx, gy, 300, cell / 2);
                    const int y = gy * cell + 12 + pick(gx, gy, 301, cell / 2);
                    if (x < 8 || y < 8 || x > N - 9 || y > N - 9 || is_water(x, y) || on_plain(x, y) || step_cost(x, y) < 0) continue;
                    bool near_place = false;
                    for (const Town& tn : g.towns) near_place = near_place || dist(x - tn.cx, y - tn.cy) < tn.radius + 10;
                    if (!near_place) pts.push_back({x, y});
                }
            lane_may_fail = true;
            for (std::size_t a = 0; a < pts.size(); ++a) {
                // to the nearest road
                int best = 1 << 30, tx = -1, ty = -1;
                for (int y = std::max(0, pts[a].second - 60); y <= std::min(N - 1, pts[a].second + 60); ++y)
                    for (int x = std::max(0, pts[a].first - 60); x <= std::min(N - 1, pts[a].first + 60); ++x) {
                        if (used(x, y) != uLane && used(x, y) != uStreet) continue;
                        const int d = std::abs(x - pts[a].first) + std::abs(y - pts[a].second);
                        if (d < best) best = d, tx = x, ty = y;
                    }
                if (tx >= 0 && best > 1) lane(pts[a].first, pts[a].second, tx, ty);
                // and to its nearest neighbour, if near
                std::size_t nb = a;
                i64 nd = static_cast<i64>(1) << 40;
                for (std::size_t q = 0; q < pts.size(); ++q) {
                    const i64 d = dist(pts[q].first - pts[a].first, pts[q].second - pts[a].second);
                    if (q != a && d < nd) nd = d, nb = q;
                }
                if (nb != a && nd <= 72 && nb > a) lane(pts[a].first, pts[a].second, pts[nb].first, pts[nb].second);
            }
            lane_may_fail = false;
        }
        // Where a lane crosses the brook: the bed raised to the water's level under it.
        for (int y = 0; y < N; ++y)
            for (int x = 0; x < N; ++x) {
                if (used(x, y) != uLane || !is_water(x, y) || brook_t[Gen::ti(x, y)] == 0) continue;
                for (int k = 0; k < 4; ++k) {
                    const int c = Gen::ci(x + (k & 1), y + (k >> 1));
                    if (g.wet[c] != 2) continue;
                    g.wet[c] = 0;
                    g.lev[c] = g.brook_level[c] + 1; // (the water above it may be a level higher)
                }
                used(x, y) = uFord;
            }
        if (ford_built) {
            // The ford: the bed raised to the water's own level across the lane's width.
            const int wl = g.water_at(ford_x * kT);
            for (int cy = 0; cy < C; ++cy)
                for (const int cx : {ford_x, ford_x + 1})
                    if (g.wet[Gen::ci(cx, cy)] == 1) {
                        g.wet[Gen::ci(cx, cy)] = 0;
                        g.lev[Gen::ci(cx, cy)] = wl;
                    }
            lay_water();
            for (int y = 0; y < N; ++y)
                if (used(ford_x, y) == uLane && lo(ford_x, y) == wl && hi(ford_x, y) == wl) used(ford_x, y) = uFord;
        } else {
            ford_x = -1;
            lay_water();
        }
    }

    // -- A settlement: streets, a square, plots along them, the church, the inn, houses to a number.
    int people_of(const char* id) const { // the registry's number: what the core will count
        const int type = g.content->find_object(id);
        return type < 0 ? 0 : static_cast<int>(g.content->objects[static_cast<std::size_t>(type)].population);
    }
    bool loose = false; // 2050: a street may run on over ground that is not the old place's level
    bool lane_may_fail = false; // 2050: the way to the station is laid if there is one
    bool free_loose(int x, int y) const { return in(x, y) && used(x, y) == uFree && !is_water(x, y) && !on_plain(x, y) && hi(x, y) - lo(x, y) <= 2 && !throat(x, y); }
    bool free_flat(int x, int y, int lv) const { return in(x, y) && used(x, y) == uFree && !is_water(x, y) && lo(x, y) == lv && hi(x, y) == lv && !throat(x, y); }
    void add_house(const char* id, int x, int y, int w, int h, int rot, int tn) {
        houses.push_back({id, x, y, w, h, rot, tn});
        for (int yy = y; yy < y + h; ++yy)
            for (int xx = x; xx < x + w; ++xx) used(xx, yy) = uBuilt;
        g.towns[static_cast<std::size_t>(tn)].people += people_of(id);
        if (people_of(id) > 0) ++g.towns[static_cast<std::size_t>(tn)].houses;
    }
    // A street grown from a street's tile: so many tiles the way it sets out, with a dog-leg now
    // and then. It stops at whatever is in its way and joins a street it meets. Never two side by side.
    int grow(const Town& tn, int x, int y, int d, int len, Use kind, int rmax, u32 salt) {
        const int dx[4] = {1, 0, -1, 0};
        const int dy[4] = {0, 1, 0, -1};
        const auto way = [&](int tx, int ty) { return in(tx, ty) && (used(tx, ty) == uStreet || used(tx, ty) == uSquare || used(tx, ty) == uBack || used(tx, ty) == uLane); };
        const auto inside = [&](int tx, int ty) { return in(tx, ty) && (tx - tn.cx) * (tx - tn.cx) + (ty - tn.cy) * (ty - tn.cy) <= rmax * rmax; };
        std::vector<std::pair<int, int>> made;
        int cx = x;
        int cy = y;
        int straight = 0;
        for (int s = 0; s < len; ++s) {
            int nd = d;
            // A dog-leg: one tile to the side, then on as before.
            if (straight >= 2 && s + 2 < len && hash3(cx, cy, salt) % 100 < 26) nd = (d + (hash3(cx, cy, salt + 1) % 2 != 0 ? 1 : 3)) % 4;
            const int nx = cx + dx[nd];
            const int ny = cy + dy[nd];
            if (way(nx, ny) && !made.empty()) break; // it has met another street: joined
            if (!inside(nx, ny) || !(loose ? free_loose(nx, ny) : free_flat(nx, ny, tn.level))) break;
            // Room for a house between it and any street it does not come from.
            bool beside = false;
            for (int e = 0; e < 4 && !beside; ++e) {
                const int qx = nx + dx[e];
                const int qy = ny + dy[e];
                if ((qx == cx && qy == cy) || e == nd) continue;
                bool own = false;
                for (const auto& m : made) own = own || (m.first == qx && m.second == qy);
                beside = way(qx, qy) && !own && !(made.empty() && qx == x && qy == y);
            }
            if (beside && !made.empty()) break;
            if (beside && made.empty()) return 0;
            made.push_back({nx, ny});
            straight = nd == d ? straight + 1 : 0;
            cx = nx;
            cy = ny;
        }
        if (made.size() < 2) return 0;
        for (const auto& m : made) used(m.first, m.second) = kind;
        return static_cast<int>(made.size());
    }
    // A place. The market town: an L of a market place where the roads meet, streets that set
    // out from it and dog-leg, side streets and closes off those, back lanes behind. A street
    // village: its houses strung along the road through it and one back lane. A green village:
    // a green with the road round it and the houses facing it. Then the church in its yard, the
    // inn, a school and a smithy, and houses from the middle out until everyone has a roof: not
    // every plot built, some houses set back behind a front garden.
    void settle(int k) {
        Town& tn = g.towns[static_cast<std::size_t>(k)];
        const int R = tn.radius;
        const int kind = tn.market ? 0 : (k == 1 || (k >= 3 && hash3(tn.cx, tn.cy, 63) % 2 == 0) ? 1 : 2);
        const auto inside = [&](int x, int y, int r) { return in(x, y) && (x - tn.cx) * (x - tn.cx) + (y - tn.cy) * (y - tn.cy) <= r * r; };
        for (int y = tn.cy - R; y <= tn.cy + R; ++y)
            for (int x = tn.cx - R; x <= tn.cx + R; ++x)
                if (inside(x, y, R)) town[Gen::ti(x, y)] = static_cast<u8>(k + 1);
        // The roads that come in are its main streets.
        for (int y = tn.cy - R; y <= tn.cy + R; ++y)
            for (int x = tn.cx - R; x <= tn.cx + R; ++x)
                if (inside(x, y, R - 2) && used(x, y) == uLane) used(x, y) = uStreet;
        const auto street = [&](int x, int y) { return in(x, y) && (used(x, y) == uStreet || used(x, y) == uSquare || used(x, y) == uBack); };
        if (used(tn.cx, tn.cy) == uFree) used(tn.cx, tn.cy) = uStreet;
        const int qx = hash3(tn.cx, tn.cy, 77) % 2 != 0 ? 1 : -1; // which way the market place or the green lies from the crossing
        const int qy = hash3(tn.cx, tn.cy, 78) % 2 != 0 ? 1 : -1;
        if (kind == 0) {
            // The market place: an L, three by two and two by two, with one corner built on.
            for (int i = 1; i <= 3; ++i)
                for (int j = 0; j <= 3; ++j) {
                    if ((j >= 2 && i == 3) || (i == 3 && j == 0 && hash3(tn.cx, tn.cy, 79) % 2 != 0)) continue;
                    const int x = tn.cx + qx * i;
                    const int y = tn.cy + qy * j;
                    if (free_flat(x, y, tn.level)) used(x, y) = uSquare;
                }
        } else if (kind == 1) {
            // A widening of the street by the inn.
            for (int j = 0; j <= 1; ++j)
                if (free_flat(tn.cx + qx, tn.cy + qy * j, tn.level)) used(tn.cx + qx, tn.cy + qy * j) = uSquare;
        } else {
            // The green: four by three less a corner, grass, and the road goes round it.
            for (int j = -1; j <= 1; ++j)
                for (int i = -2; i <= 1; ++i) {
                    if (i == -2 * qx / 1 && j == qy && qx < 0) continue;
                    if (i == 1 && j == qy && qx > 0) continue;
                    const int x = tn.cx + i;
                    const int y = tn.cy + j;
                    if (in(x, y) && (free_flat(x, y, tn.level) || used(x, y) == uStreet)) used(x, y) = uGreen;
                }
            for (int j = -2; j <= 2; ++j)
                for (int i = -3; i <= 2; ++i) {
                    const int x = tn.cx + i;
                    const int y = tn.cy + j;
                    if (!in(x, y) || used(x, y) == uGreen || !free_flat(x, y, tn.level)) continue;
                    bool by = false;
                    for (int dy = -1; dy <= 1; ++dy)
                        for (int dx = -1; dx <= 1; ++dx) by = by || (in(x + dx, y + dy) && used(x + dx, y + dy) == uGreen);
                    if (by) used(x, y) = uStreet;
                }
        }
        // The streets (the market town's and a village's alike): a Victorian town of terraces. Long straight streets five tiles
        // apart at right angles to the main streets (they meet them in T-junctions), two rows of
        // houses back to back between each pair (fronts on the street, back gardens meeting in the
        // middle), and now and then a cross street joining their far ends. No street runs right
        // beside another; a street stops where it meets one.
        {
            int along_ew = 0; // the main streets: mostly east-west, or north-south?
            for (int y = tn.cy - R; y <= tn.cy + R; ++y)
                for (int x = tn.cx - R; x <= tn.cx + R; ++x) {
                    if (!street(x, y)) continue;
                    along_ew += (street(x - 1, y) || street(x + 1, y)) ? 1 : 0;
                    along_ew -= (street(x, y - 1) || street(x, y + 1)) ? 1 : 0;
                }
            const auto lay_rows = [&](bool rows_x, int spacing, int phase, bool both_ends) {
                // rows_x: the streets run east-west (a row is a y); each row at a = phase (mod spacing).
                int laid = 0;
                for (int a = -(R - 3); a <= R - 3; ++a) {
                    if (((a - phase) % spacing + spacing) % spacing != 0) continue;
                    int s0 = -(R - 3);
                    while (s0 <= R - 3) {
                        const auto at = [&](int q) { return rows_x ? std::pair<int, int>{tn.cx + q, tn.cy + a} : std::pair<int, int>{tn.cx + a, tn.cy + q}; };
                        const auto fits = [&](int q) {
                            const auto [x, y] = at(q);
                            if (!inside(x, y, R - 3) || !free_flat(x, y, tn.level)) return false;
                            // not right beside a street running the same way
                            const int ox = rows_x ? 0 : 1;
                            const int oy = rows_x ? 1 : 0;
                            return !street(x + ox, y + oy) && !street(x - ox, y - oy);
                        };
                        if (!fits(s0)) {
                            ++s0;
                            continue;
                        }
                        int s1 = s0;
                        while (s1 + 1 <= R - 3 && fits(s1 + 1)) ++s1;
                        const auto [ax, ay] = at(s0 - 1);
                        const auto [bx2, by2] = at(s1 + 1);
                        const bool joins_a = street(ax, ay);
                        const bool joins_b = street(bx2, by2);
                        if (s1 - s0 + 1 >= 4 && (both_ends ? joins_a && joins_b : joins_a || joins_b)) {
                            for (int q = s0; q <= s1; ++q) {
                                const auto [x, y] = at(q);
                                used(x, y) = uStreet;
                            }
                            ++laid;
                        }
                        s0 = s1 + 1;
                    }
                }
                return laid;
            };
            const bool rows_x = along_ew < 0; // the terrace streets run across the main ones
            const int phase = static_cast<int>(hash3(tn.cx, tn.cy, 80) % 5);
            const int cross_phase = static_cast<int>(hash3(tn.cx, tn.cy, 81) % 16);
            for (int pass = 0; pass < 3; ++pass) {
                lay_rows(rows_x, 5, phase, false);       // terrace streets off the streets there are
                lay_rows(!rows_x, 16, cross_phase, true); // cross streets joining them up
            }
        }
        // Plots: every free tile beside a street or the square, facing it.
        struct Plot {
            int x, y, rot, d2, sq;
        };
        std::vector<Plot> plots;
        const int rx[4] = {0, 1, 0, -1}; // the way a front faces at rotation 0..3: south, east, north, west
        const int ry[4] = {-1, 0, 1, 0};
        const auto gather = [&]() {
            plots.clear();
            for (int y = tn.cy - R; y <= tn.cy + R; ++y)
                for (int x = tn.cx - R; x <= tn.cx + R; ++x) {
                    if (!inside(x, y, R - 2) || !free_flat(x, y, tn.level)) continue;
                    for (int r = 0; r < 4; ++r) {
                        const int fx = x + rx[r];
                        const int fy = y + ry[r];
                        if (!street(fx, fy) || used(fx, fy) == uBack) continue;
                        plots.push_back({x, y, r, (x - tn.cx) * (x - tn.cx) + (y - tn.cy) * (y - tn.cy), used(fx, fy) == uSquare || (kind == 2 && std::abs(fx - tn.cx) <= 3 && std::abs(fy - tn.cy) <= 2) ? 1 : 0});
                        break;
                    }
                }
            std::sort(plots.begin(), plots.end(), [](const Plot& a, const Plot& b) { return a.d2 != b.d2 ? a.d2 < b.d2 : (a.y != b.y ? a.y < b.y : a.x < b.x); });
        };
        gather();
        // The church in its yard: the first place for it from the middle out, beside a street.
        bool church = false;
        for (const Plot& p : plots) {
            if (church || p.d2 < (kind == 0 ? (R * R) / 9 : 10)) continue;
            // Yard 4 x 5 lying away from the street, the church 2 x 3 in the middle of it, its front to the street.
            const bool along_y = p.rot == 0 || p.rot == 2;
            const int w = along_y ? 4 : 5;
            const int h = along_y ? 5 : 4;
            const int x0 = p.rot == 3 ? p.x : (p.rot == 1 ? p.x - w + 1 : p.x - 1);
            const int y0 = p.rot == 0 ? p.y : (p.rot == 2 ? p.y - h + 1 : p.y - 1);
            bool ok = true;
            for (int yy = y0; yy < y0 + h && ok; ++yy)
                for (int xx = x0; xx < x0 + w && ok; ++xx) ok = inside(xx, yy, R - 1) && free_flat(xx, yy, tn.level);
            if (!ok) continue;
            for (int yy = y0; yy < y0 + h; ++yy)
                for (int xx = x0; xx < x0 + w; ++xx) used(xx, yy) = uChurchyard;
            add_house("church_a", x0 + 1, y0 + 1, along_y ? 2 : 3, along_y ? 3 : 2, p.rot, k);
            church = true;
        }
        if (!church) g.fail("no room for the church");
        // Side streets and closes off the streets there are, at odd places and of odd lengths;
        // the last ones are back lanes. A village has only a few; the market town's terraces need
        // them only when they give too few plots.
        const int need = tn.want * 10 / 52 + 10; // plots: a house holds six or so, and not every plot is built
        int stale = 0;
        for (int round = 0; round < 60 && stale < 9; ++round) {
            gather();
            const int before = static_cast<int>(plots.size());
            if (before >= need) break;
            std::vector<std::pair<int, int>> from;
            for (int y = tn.cy - R; y <= tn.cy + R; ++y)
                for (int x = tn.cx - R; x <= tn.cx + R; ++x)
                    if ((used(x, y) == uStreet || (round >= 3 && used(x, y) == uBack)) && inside(x, y, R - 3)) from.push_back({x, y});
            for (const auto& s : from) {
                if (pick(s.first, s.second, 87 + round, 100) >= std::min(75, (kind == 0 ? 24 : 16) + round * 3)) continue;
                const bool ew = street(s.first - 1, s.second) || street(s.first + 1, s.second);
                const bool ns = street(s.first, s.second - 1) || street(s.first, s.second + 1);
                if (ew == ns) continue; // a corner or a crossing already
                const int sign = pick(s.first, s.second, 88 + round, 2) != 0 ? 1 : -1;
                const int d = ew ? (sign > 0 ? 1 : 3) : (sign > 0 ? 0 : 2);
                const bool back = pick(s.first, s.second, 89 + round, 4) == 0;
                grow(tn, s.first, s.second, d, 2 + pick(s.first, s.second, 90 + round, kind == 0 ? 9 : 6), back ? uBack : uStreet, R - 3, 91 + static_cast<u32>(round));
            }
            gather();
            stale = static_cast<int>(plots.size()) > before ? 0 : stale + 1;
        }
        gather();
        // The inn on the square or as near to the middle as two plots lie side by side.
        const auto take2 = [&](const char* id, bool on_square) {
            for (const Plot& p : plots) {
                if (on_square && p.sq == 0) continue;
                if (!free_flat(p.x, p.y, tn.level)) continue;
                const int nx = p.x + (p.rot == 0 || p.rot == 2 ? 1 : 0);
                const int ny = p.y + (p.rot == 0 || p.rot == 2 ? 0 : 1);
                if (!free_flat(nx, ny, tn.level) || !street(nx + rx[p.rot], ny + ry[p.rot])) continue;
                add_house(id, p.x, p.y, nx > p.x ? 2 : 1, ny > p.y ? 2 : 1, p.rot, k);
                return true;
            }
            return false;
        };
        if (!take2("inn_a", true) && !take2("inn_a", false)) g.fail("no room for the inn");
        if (tn.market) take2("inn_a", false);
        // One of each trade, then houses from the middle out until everyone has a roof.
        int nth = 0;
        const char* const kTrades[] = {"school_a", "smithy_a"};
        for (const Plot& p : plots) {
            if (!free_flat(p.x, p.y, tn.level)) continue;
            const int h1 = pick(p.x, p.y, 84, 100);
            const int ring = p.d2 * 100 / ((R - 2) * (R - 2)); // 0 in the middle, 100 at the edge
            const char* id = nullptr;
            if (p.sq != 0 && kind == 0) id = h1 < 45 ? "shop_a" : (h1 < 85 ? "shop_b" : "house_corner_a");
            else if (nth < 2 && ring > (kind == 0 ? 25 : 8)) id = kTrades[nth++];
            else if (tn.people >= tn.want) break;
            else if (h1 < 8 + ring / 12) continue; // a gap: a yard, a garden, a way through; more of them further out
            else if (kind != 0) id = h1 < 34 ? "house_cottage_a" : (h1 < 54 ? "house_cottage_b" : (h1 < 72 ? "house_cottage_c" : (h1 < 84 ? "house_timber_a" : (h1 < 94 ? "house_terrace_b" : "shop_a"))));
            else if (ring < 30) id = h1 < 44 ? "house_terrace_a" : (h1 < 72 ? "house_terrace_b" : (h1 < 76 ? "shop_a" : (h1 < 87 ? "house_timber_a" : (h1 < 97 ? "house_corner_a" : "shop_b"))));
            else if (ring < 62) id = h1 < 34 ? "house_terrace_a" : (h1 < 58 ? "house_terrace_b" : (h1 < 72 ? "house_timber_a" : (h1 < 86 ? "house_cottage_b" : "house_cottage_a")));
            else id = h1 < 30 ? "house_cottage_a" : (h1 < 55 ? "house_cottage_b" : (h1 < 78 ? "house_cottage_c" : (h1 < 90 ? "house_terrace_b" : "house_timber_a")));
            if (ring > 55 && h1 >= 94 && take2("house_villa_a", false)) continue;
            // Set back behind a front garden, now and then, where there is ground behind.
            const int bx = p.x - rx[p.rot];
            const int by = p.y - ry[p.rot];
            if (ring > 20 && pick(p.x, p.y, 92, 100) < 16 && inside(bx, by, R - 2) && free_flat(bx, by, tn.level)) {
                bool lone = true; // (not onto another street's frontage)
                for (int e = 0; e < 4; ++e) lone = lone && !street(bx + rx[e], by + ry[e]);
                if (lone) {
                    used(p.x, p.y) = uGarden;
                    add_house(id, bx, by, 1, 1, p.rot, k);
                    continue;
                }
            }
            add_house(id, p.x, p.y, 1, 1, p.rot, k);
        }
        for (const Plot& p : plots) { // not enough roofs: the gaps are built after all
            if (tn.people >= tn.want) break;
            if (free_flat(p.x, p.y, tn.level)) add_house(kind == 0 ? "house_terrace_a" : "house_cottage_b", p.x, p.y, 1, 1, p.rot, k);
        }
        if (tn.people * 100 < tn.want * 95) {
            // Still short: houses on the gentle slopes along the streets, on a foundation (the core
            // allows a building 2 m out of level), nearest the middle first.
            std::vector<std::pair<int, int>> slope;
            for (int y = tn.cy - R + 2; y <= tn.cy + R - 2; ++y)
                for (int x = tn.cx - R + 2; x <= tn.cx + R - 2; ++x) {
                    if (!inside(x, y, R - 2) || used(x, y) != uFree || throat(x, y) || is_water(x, y) || hi(x, y) - lo(x, y) > 2 || std::abs(lo(x, y) - tn.level) > 2) continue;
                    for (int r = 0; r < 4; ++r)
                        if (street(x + rx[r], y + ry[r]) && used(x + rx[r], y + ry[r]) != uBack) {
                            slope.push_back({(x - tn.cx) * (x - tn.cx) + (y - tn.cy) * (y - tn.cy), Gen::ti(x, y) * 4 + r});
                            break;
                        }
                }
            std::sort(slope.begin(), slope.end());
            for (const auto& s : slope) {
                if (tn.people >= tn.want) break;
                const int x = (s.second / 4) % N;
                const int y = (s.second / 4) / N;
                if (used(x, y) == uFree) add_house(kind == 0 ? "house_terrace_a" : "house_cottage_b", x, y, 1, 1, s.second % 4, k);
            }
        }
        if (tn.people < tn.want * 9 / 10) {
            std::fprintf(stderr, "county %llu: the place at (%d, %d) houses %d of %d people (%d plots)\n", static_cast<unsigned long long>(g.seed), tn.cx, tn.cy, tn.people, tn.want, static_cast<int>(plots.size()));
            g.fail("a settlement has not the houses for its people");
        }
        // Gardens behind and beside the houses.
        for (int y = tn.cy - R; y <= tn.cy + R; ++y)
            for (int x = tn.cx - R; x <= tn.cx + R; ++x) {
                if (!inside(x, y, R) || used(x, y) != uFree || is_water(x, y)) continue;
                bool by = false;
                for (int e = 0; e < 4; ++e) {
                    const int nx = x + (e == 0) - (e == 1);
                    const int ny = y + (e == 2) - (e == 3);
                    by = by || (in(nx, ny) && used(nx, ny) == uBuilt);
                }
                if (by) used(x, y) = uGarden;
            }
    }

    // ================= 2050 =================
    // The maglev's centre line: from the ridge in the north-west, over the river, down the east
    // side of the market town a little east of south, where its station stands on 96 m of
    // straight clear of the old houses, and out to the south-east. Two curves of 30 degrees, of
    // 640 m and 560 m radius. A point every 16 m (a pylon's spacing).
    std::vector<std::pair<i64, i64>> guide;
    std::vector<char> guide_t; // per tile: 1 under the guideway (no building), 2 beside it (no tall tree)
    i64 st_x = 0, st_y = 0, st_a = 0; // the station's middle and heading (65536ths of a turn, 0 = east, counter-clockwise)
    std::string guide_text;
    static void mm(std::string& out, i64 v) { // millimetres as metres with three decimals
        char buf[48];
        std::snprintf(buf, sizeof(buf), "%s%lld.%03lld", v < 0 ? "-" : "", static_cast<long long>(std::abs(v) / 1000), static_cast<long long>(std::abs(v) % 1000));
        out += buf;
    }
    void guideway() {
        trace_guide();
        // What stood in its way in 1905 is gone, and the station has a paved concourse round it.
        const i64 ex = 48000 * Gen::isin16(st_a + 16384) / 16384;
        const i64 ey = 48000 * Gen::isin16(st_a) / 16384;
        clear_guide(ex, ey);
    }
    void trace_guide() {
        const Town& m = g.towns[0];
        st_x = (m.cx + m.radius + 8) * kT;
        st_y = m.cy * kT + kT / 2;
        st_a = -13653 + static_cast<i64>(hash3(m.cx, m.cy, 200) % 1100) - 550; // about 165 degrees by the compass
        const auto leg = [&](i64 x, i64 y, i64 a, i64 before, i64 radius, i64 turn, std::vector<std::pair<i64, i64>>& out) {
            const i64 da = 65536 * static_cast<i64>(16000) * 1000 / (radius * 6283); // the heading 16 m of that curve turns
            i64 run = 0;
            for (int step = 0; step < 400; ++step) {
                x += 16000 * Gen::isin16(a + 16384) / 16384;
                y += 16000 * Gen::isin16(a) / 16384;
                run += 16000;
                out.push_back({x, y});
                if (run > before && turn != 0) {
                    const i64 d = std::min<i64>(std::abs(turn), da);
                    a += turn > 0 ? d : -d;
                    turn -= turn > 0 ? d : -d;
                }
                if (x < -160000 || y < -160000 || x > kSpan + 160000 || y > kSpan + 160000) break;
            }
        };
        std::vector<std::pair<i64, i64>> back;
        const i64 ex = 48000 * Gen::isin16(st_a + 16384) / 16384;
        const i64 ey = 48000 * Gen::isin16(st_a) / 16384;
        leg(st_x - ex, st_y - ey, st_a + 32768, 200000, 640000, 5461, back); // 30 degrees of curve on the way in, north of the river
        guide.assign(back.rbegin(), back.rend());
        for (int s = -3; s <= 3; ++s) guide.push_back({st_x + ex * s / 3, st_y + ey * s / 3});
        leg(st_x + ex, st_y + ey, st_a, 150000, 560000, 5461, guide);          // and 30 back again on the way out
        guide_t.assign(N * N, 0);
        for (std::size_t i = 0; i + 1 < guide.size(); ++i)
            for (int s = 0; s < 4; ++s) {
                const i64 px = guide[i].first + (guide[i + 1].first - guide[i].first) * s / 4;
                const i64 py = guide[i].second + (guide[i + 1].second - guide[i].second) * s / 4;
                const int tx = static_cast<int>(floor_div(px, kT));
                const int ty = static_cast<int>(floor_div(py, kT));
                for (int y = ty - 3; y <= ty + 3; ++y)
                    for (int x = tx - 3; x <= tx + 3; ++x) {
                        if (!in(x, y)) continue;
                        const i64 d = dist(x * kT + kT / 2 - px, y * kT + kT / 2 - py);
                        if (d < 9600) guide_t[Gen::ti(x, y)] = 1;
                        else if (d < 16000 && guide_t[Gen::ti(x, y)] == 0) guide_t[Gen::ti(x, y)] = 2;
                    }
            }
        // The file the guideway is built from.
        const i64 bearing10 = ((16384 - st_a) * 3600 / 65536 % 3600 + 3600) % 3600;
        guide_text = "# Marlvale 2050: the centre line of the maglev guideway (docs/core/county.md, \"2050\").\n"
                     "# Written by tools/mapgen/county.cpp with --era 2050; do not edit, generate.\n"
                     "# Metres in the map's own coordinates, x east, y north. The points run from the north-west\n"
                     "# to the south-east, 16 m apart (a pylon's spacing); the first and the last lie beyond the map's edge.\n"
                     "# The running surface is 9 m above the ground under each point. Curves: 640 m and 560 m radius.\n"
                     "# station <x> <y> <bearing>: the middle of the station's 96 m of straight; the bearing is in\n"
                     "# degrees clockwise from north, the way the points run.\n";
        guide_text += "station ";
        mm(guide_text, st_x);
        guide_text += " ";
        mm(guide_text, st_y);
        char buf[32];
        std::snprintf(buf, sizeof(buf), " %lld.%lld\n", static_cast<long long>(bearing10 / 10), static_cast<long long>(bearing10 % 10));
        guide_text += buf;
        for (const auto& pt : guide) {
            mm(guide_text, pt.first);
            guide_text += " ";
            mm(guide_text, pt.second);
            guide_text += "\n";
        }
    }
    void clear_guide(i64 ex, i64 ey) {
        std::vector<House> kept;
        for (const House& h : houses) {
            bool under = false;
            for (int yy = h.y; yy < h.y + h.h; ++yy)
                for (int xx = h.x; xx < h.x + h.w; ++xx) under = under || guide_t[Gen::ti(xx, yy)] == 1;
            if (!under) {
                kept.push_back(h);
                continue;
            }
            for (int yy = h.y; yy < h.y + h.h; ++yy)
                for (int xx = h.x; xx < h.x + h.w; ++xx) used(xx, yy) = uGreen;
            if (h.town >= 0) {
                g.towns[static_cast<std::size_t>(h.town)].people -= people_of(h.id);
                if (people_of(h.id) > 0) --g.towns[static_cast<std::size_t>(h.town)].houses;
            }
        }
        houses.swap(kept);
        // Under the station the ground is paved, and on the town's side a forecourt in front of the middle of it.
        const std::vector<char> c = concourse(ex, ey);
        for (int i = 0; i < N * N; ++i) {
            const u8 u = use[static_cast<std::size_t>(i)];
            if (c[static_cast<std::size_t>(i)] != 0 && (u == uFree || u == uGarden || u == uLane) && !is_water(i % N, i / N)) use[static_cast<std::size_t>(i)] = uSquare;
        }
    }
    std::vector<char> concourse(i64 ex, i64 ey) const {
        std::vector<char> c(N * N, 0);
        for (int s = -12; s <= 12; ++s) {
            const i64 px = st_x + ex * s / 12;
            const i64 py = st_y + ey * s / 12;
            const int tx = static_cast<int>(px / kT);
            const int ty = static_cast<int>(py / kT);
            for (int y = ty - 5; y <= ty + 5; ++y)
                for (int x = tx - 5; x <= tx + 5; ++x) {
                    if (!in(x, y)) continue;
                    const i64 d = dist(x * kT + kT / 2 - px, y * kT + kT / 2 - py);
                    const bool town_side = x * kT + kT / 2 < px;
                    if (d < 13000 || (town_side && std::abs(s) <= 5 && d < 27000)) c[static_cast<std::size_t>(Gen::ti(x, y))] = 1;
                }
        }
        return c;
    }
    // ================= Industries =================
    // Two chains for freight: a colliery in the hills and a power station by the river or a town;
    // a farm among the fields and a flour mill between it and the market town, whose shops take
    // the flour. Each has level ground for a station (8 x 2 tiles) within reach of it (12 tiles),
    // the two ends of a chain lie 60 to 140 tiles apart (by the sum of the two ways, as fares are
    // reckoned), and the railway between them is proved before they are kept: coal, grain, and
    // flour from the mill to the town's station ground. The sites are chosen before the two eras
    // part, so 1905 and 2050 have the same ones; none lies under the guideway of 2050. In 2050
    // the colliery is closed and grown over.
    struct Works {
        const char* id = nullptr;
        int x = 0, y = 0, w = 0, h = 0; // footprint: its south-west tile and size
        Strip st{0, 0, 0, 0, false};    // its station ground
        int sl = 0;                     // the station ground's level
        int gx = -1, gy = -1;           // its gate, on the way in
        bool open = true;               // 2050: the colliery is not
        i64 score = 0;
    };
    std::vector<Works> works;  // colliery, power station, farm, flour mill
    std::vector<char> line_t;  // the guideway's corridor, widened
    std::vector<char> works_lane; // per tile: a lane laid to an industry (no avenue along it)
    static int manh(const Works& a, const Works& b) { return std::abs(2 * a.x + a.w - 2 * b.x - b.w) / 2 + std::abs(2 * a.y + a.h - 2 * b.y - b.h) / 2; }
    int corner_spread(int x0, int y0, int w, int h, int* low = nullptr) const {
        int a = 99, b = 0;
        for (int cy = y0; cy <= y0 + h; ++cy)
            for (int cx = x0; cx <= x0 + w; ++cx) {
                a = std::min(a, level(cx, cy));
                b = std::max(b, level(cx, cy));
            }
        if (low != nullptr) *low = a;
        return b - a;
    }
    // Chebyshev distance in tiles to the nearest tile that is `what`, up to `cap`.
    template <typename F>
    std::vector<int> reach_of(F what, int cap) const {
        std::vector<int> d(N * N, cap);
        std::vector<int> todo;
        for (int i = 0; i < N * N; ++i)
            if (what(i % N, i / N)) {
                d[static_cast<std::size_t>(i)] = 0;
                todo.push_back(i);
            }
        for (std::size_t k = 0; k < todo.size(); ++k) {
            const int i = todo[k];
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx) {
                    const int x = i % N + dx;
                    const int y = i / N + dy;
                    if (!in(x, y) || d[static_cast<std::size_t>(Gen::ti(x, y))] <= d[static_cast<std::size_t>(i)] + 1 || d[static_cast<std::size_t>(i)] + 1 >= cap) continue;
                    d[static_cast<std::size_t>(Gen::ti(x, y))] = d[static_cast<std::size_t>(i)] + 1;
                    todo.push_back(Gen::ti(x, y));
                }
        }
        return d;
    }
    bool yard_ok(int x0, int y0, int w, int h) const {
        for (int y = y0 - 1; y <= y0 + h; ++y)
            for (int x = x0 - 1; x <= x0 + w; ++x) {
                if (x < 3 || y < 3 || x > N - 4 || y > N - 4 || line_t[Gen::ti(x, y)] != 0) return false;
                const u8 u = used(x, y);
                if (x >= x0 && x < x0 + w && y >= y0 && y < y0 + h) {
                    if (u != uFree || is_water(x, y) || on_plain(x, y) || town[Gen::ti(x, y)] != 0 || throat(x, y)) return false;
                } else if (u == uBuilt || u == uYard || u == uStation || u == uChurchyard || u == uWorks) {
                    return false;
                }
            }
        return corner_spread(x0, y0, w, h) <= 2;
    }
    // Level ground for a station within reach of a yard: the least earth to move, then the nearest.
    bool station_room(Works& wk) const {
        const int L = 8;
        i64 best = static_cast<i64>(1) << 40;
        bool found = false;
        for (int ns = 0; ns < 2; ++ns)
            for (int y0 = wk.y - 12; y0 <= wk.y + wk.h + 12; ++y0)
                for (int x0 = wk.x - 12; x0 <= wk.x + wk.w + 12; ++x0) {
                    const int x1 = x0 + (ns != 0 ? 1 : L - 1);
                    const int y1 = y0 + (ns != 0 ? L - 1 : 1);
                    const int gap = std::max(std::max({0, wk.x - x1, x0 - (wk.x + wk.w - 1)}), std::max({0, wk.y - y1, y0 - (wk.y + wk.h - 1)}));
                    if (gap < 2 || gap > 10) continue;
                    int lowc = 99, highc = 0;
                    bool ok = true;
                    for (int y = y0; y <= y1 && ok; ++y)
                        for (int x = x0; x <= x1 && ok; ++x) {
                            ok = x > 2 && y > 2 && x < N - 3 && y < N - 3 && used(x, y) == uFree && !is_water(x, y) && !on_plain(x, y) && town[Gen::ti(x, y)] == 0 && line_t[Gen::ti(x, y)] == 0 && !throat(x, y);
                            if (ok) {
                                lowc = std::min(lowc, lo(x, y));
                                highc = std::max(highc, hi(x, y));
                            }
                        }
                    if (!ok || highc - lowc > 4) continue;
                    for (int l = lowc; l <= highc; ++l) {
                        int sum = 0;
                        bool fits = true;
                        for (int y = y0; y <= y1 && fits; ++y)
                            for (int x = x0; x <= x1 && fits; ++x) {
                                const int e = earth(x, y, l, l, 1, 0);
                                fits = e >= 0;
                                sum += e;
                            }
                        const i64 score = static_cast<i64>(sum) * 100 + gap * 10 + ns;
                        if (fits && score < best) {
                            best = score;
                            wk.st = {x0, y0, x1, y1, ns != 0};
                            wk.sl = l;
                            found = true;
                        }
                    }
                }
        return found;
    }
    // The best sites of a kind, at least 8 tiles apart, each with room for its station.
    template <typename F>
    std::vector<Works> sites(const char* id, int w, int h, F score_of, std::size_t keep) const {
        std::vector<Works> all;
        for (int y = 3; y + h < N - 3; ++y)
            for (int x = 3; x + w < N - 3; ++x) {
                if (!yard_ok(x, y, w, h)) continue;
                i64 s = 0;
                if (!score_of(x, y, s)) continue;
                Works wk;
                wk.id = id;
                wk.x = x;
                wk.y = y;
                wk.w = w;
                wk.h = h;
                wk.score = s * 64 + static_cast<i64>(hash3(x, y, 240) % 64);
                all.push_back(wk);
            }
        std::sort(all.begin(), all.end(), [](const Works& a, const Works& b) { return a.score != b.score ? a.score > b.score : (a.y != b.y ? a.y < b.y : a.x < b.x); });
        std::vector<Works> out;
        for (Works& wk : all) {
            if (out.size() >= keep) break;
            bool near = false;
            for (const Works& o : out) near = near || std::max(std::abs(o.x - wk.x), std::abs(o.y - wk.y)) < 8;
            if (near || !station_room(wk)) continue;
            out.push_back(wk);
        }
        return out;
    }
    void reserve(Works& wk) {
        for (int y = wk.y; y < wk.y + wk.h; ++y)
            for (int x = wk.x; x < wk.x + wk.w; ++x) used(x, y) = uWorks;
        for (int y = wk.st.y0; y <= wk.st.y1; ++y)
            for (int x = wk.st.x0; x <= wk.st.x1; ++x) used(x, y) = uStation;
        throats(wk.st);
        // The way in: from the side nearest a lane, a lane of its own if it does not lie on one.
        int best = 1 << 30, tx = -1, ty = -1;
        for (int y = wk.y - 1; y <= wk.y + wk.h; ++y)
            for (int x = wk.x - 1; x <= wk.x + wk.w; ++x) {
                const bool side = (x == wk.x - 1 || x == wk.x + wk.w) != (y == wk.y - 1 || y == wk.y + wk.h);
                if (!side || !in(x, y) || is_water(x, y) || (used(x, y) != uFree && used(x, y) != uLane && used(x, y) != uStreet)) continue;
                for (int yy = std::max(0, y - 70); yy <= std::min(N - 1, y + 70); ++yy)
                    for (int xx = std::max(0, x - 70); xx <= std::min(N - 1, x + 70); ++xx) {
                        if (used(xx, yy) != uLane && used(xx, yy) != uStreet) continue;
                        const int d = std::abs(xx - x) + std::abs(yy - y);
                        if (d < best) {
                            best = d;
                            wk.gx = x;
                            wk.gy = y;
                            tx = xx;
                            ty = yy;
                        }
                    }
            }
        if (best > 0 && tx >= 0) {
            const std::vector<u8> was = use;
            lane_may_fail = true;
            lane(wk.gx, wk.gy, tx, ty);
            lane_may_fail = false;
            if (works_lane.empty()) works_lane.assign(N * N, 0);
            for (int i = 0; i < N * N; ++i)
                if (was[static_cast<std::size_t>(i)] != uLane && use[static_cast<std::size_t>(i)] == uLane) works_lane[static_cast<std::size_t>(i)] = 1;
        }
    }
    // A chain: the best pair that lies 60 to 140 tiles apart and that a railway joins (and, for
    // the grain, whose mill a railway joins to the market town's station ground as well).
    bool chain(std::vector<Works>& from, std::vector<Works>& to, bool flour, const char* what) {
        struct Pair {
            std::size_t a, b;
            i64 score;
        };
        std::vector<Pair> pairs;
        for (std::size_t a = 0; a < from.size(); ++a)
            for (std::size_t b = 0; b < to.size(); ++b) {
                const int d = manh(from[a], to[b]);
                if (S <= 2 ? (d < 60 || d > 140) : (d < 30 * S || d > 140 * S)) continue; // (the 8 km county: 120 to 560)
                bool apart = true; // two station grounds and two yards do not overlap
                for (int y = from[a].st.y0 - 1; y <= from[a].st.y1 + 1; ++y)
                    for (int x = from[a].st.x0 - 1; x <= from[a].st.x1 + 1; ++x)
                        apart = apart && !(x >= to[b].x - 1 && x <= to[b].x + to[b].w && y >= to[b].y - 1 && y <= to[b].y + to[b].h);
                if (!apart) continue;
                if (flour) { // the mill between the farm and the town, its station clear of the town's
                    const Town& m = g.towns[0];
                    const i64 fm = dist(from[a].x - to[b].x, from[a].y - to[b].y);
                    const i64 mt = dist(to[b].x - m.cx, to[b].y - m.cy);
                    const i64 ft = dist(from[a].x - m.cx, from[a].y - m.cy);
                    const int sx = (strips[0].x0 + strips[0].x1) / 2;
                    const int sy = (strips[0].y0 + strips[0].y1) / 2;
                    if (mt >= ft || (fm + mt) * 10 > ft * 13 || std::abs(to[b].x - sx) + std::abs(to[b].y - sy) < 40) continue;
                }
                pairs.push_back({a, b, from[a].score + to[b].score});
            }
        std::sort(pairs.begin(), pairs.end(), [](const Pair& p, const Pair& q) { return p.score != q.score ? p.score > q.score : (p.a != q.a ? p.a < q.a : p.b < q.b); });
        int tries = 0;
        for (const Pair& p : pairs) {
            if (tries >= 20) break;
            Works one = from[p.a];
            Works two = to[p.b];
            if (!yard_ok(one.x, one.y, one.w, one.h) || !yard_ok(two.x, two.y, two.w, two.h)) continue;
            ++tries;
            const std::vector<u8> before = use;
            const std::vector<char> lanes_before = works_lane;
            const std::vector<char> throats_before = throat_t;
            reserve(one);
            reserve(two);
            const Rail r = rail(one.st, one.sl, two.st, two.sl);
            Rail r2;
            if (r.ok && flour) r2 = rail(two.st, two.sl, strips[0], g.towns[0].level);
            if (r.ok && (!flour || r2.ok)) {
                works.push_back(one);
                works.push_back(two);
                freight.push_back(r);
                if (flour) freight.push_back(r2);
                return true;
            }
            use = before;
            works_lane = lanes_before;
            throat_t = throats_before;
        }
        std::fprintf(stderr, "county %llu: no place for the %s (%d pairs, %d tried)\n", static_cast<unsigned long long>(g.seed), what, static_cast<int>(pairs.size()), tries);
        g.fail("no place for an industry chain");
        return false;
    }
    void industries() {
        // The corridor of the guideway of 2050, and four tiles beside it.
        trace_guide();
        const std::vector<int> near_line = reach_of([&](int x, int y) { return guide_t[Gen::ti(x, y)] != 0; }, 6);
        line_t.assign(N * N, 0);
        for (int i = 0; i < N * N; ++i) line_t[static_cast<std::size_t>(i)] = near_line[static_cast<std::size_t>(i)] <= 4 ? 1 : 0;
        // And the ground the places grow over by 2050 (grow_2050): the market town on its side of the
        // guideway within 41 tiles, a village within 23.
        {
            const Town& m = g.towns[0];
            const i64 hx = Gen::isin16(st_a + 16384);
            const i64 hy = Gen::isin16(st_a);
            const auto off = [&](i64 px, i64 py) { return (hx * (py - st_y) - hy * (px - st_x)) / 16384; };
            const bool home = off(m.cx * kT, m.cy * kT) > 0;
            for (int y = 0; y < N; ++y)
                for (int x = 0; x < N; ++x) {
                    bool grown = S == 1 ? std::max(std::abs(x - m.cx), std::abs(y - m.cy)) <= 41 && (off(x * kT + kT / 2, y * kT + kT / 2) > 0) == home
                                        : std::max(std::abs(x - m.cx), std::abs(y - m.cy)) <= (S >= 4 ? 92 : 77);
                    for (std::size_t k = 1; k < g.towns.size(); ++k) grown = grown || dist(x - g.towns[k].cx, y - g.towns[k].cy) <= (S == 1 ? 23 : (g.towns[k].rank == 1 ? 52 : 32));
                    if (grown) line_t[static_cast<std::size_t>(Gen::ti(x, y))] = 1;
                }
        }
        guide.clear();
        guide_t.clear();
        guide_text.clear();
        const auto road = [&](int x, int y) { return used(x, y) == uLane || used(x, y) == uStreet; };
        const std::vector<int> lane_d = reach_of(road, 30);
        const std::vector<int> river_d = reach_of([&](int x, int y) { return is_water(x, y) && brook_t[Gen::ti(x, y)] == 0; }, 30);
        const std::vector<int> water_d = reach_of([&](int x, int y) { return is_water(x, y); }, 30);
        i64 top = 0;
        for (const int hgt : g.lev) top = std::max<i64>(top, hgt);
        const int hills = g.Wl + 14;
        const int mid = g.Wl + static_cast<int>((top - g.Wl) / 2);
        const auto at_d = [&](const std::vector<int>& d, int x, int y, int w, int h) {
            int m = 99;
            for (int yy = y; yy < y + h; ++yy)
                for (int xx = x; xx < x + w; ++xx) m = std::min(m, d[static_cast<std::size_t>(Gen::ti(xx, yy))]);
            return m;
        };
        // The colliery: on the ridge or its spur (north of the river, 14 m or more above it), about
        // half way up; a lane is laid to it if it has none.
        std::vector<Works> pits = sites("colliery", 3, 3, [&](int x, int y, i64& s) {
            int low = 0;
            const int sp = corner_spread(x, y, 3, 3, &low);
            if (low < hills || !g.bank(x * kT + kT * 3 / 2, y * kT + kT * 3 / 2).north) return false;
            const int edge = std::min(std::min(x, y), std::min(N - 3 - x, N - 3 - y));
            s = 1000 - 15 * std::abs(low - mid) - 40 * sp - 6 * at_d(lane_d, x, y, 3, 3) - (edge < 30 ? 8 * (30 - edge) : 0);
            return true;
        }, 24);
        // The power station: by the river (within 4 tiles of it) or at the edge of a place.
        std::vector<Works> plants = sites("power_station", 3, 3, [&](int x, int y, i64& s) {
            const int rd = at_d(river_d, x, y, 3, 3);
            i64 edge = 1 << 20;
            for (const Town& tn : g.towns) edge = std::min(edge, dist(x + 1 - tn.cx, y + 1 - tn.cy) - tn.radius);
            const bool by_river = rd <= 4;
            const bool by_town = edge <= 22;
            if (!by_river && !by_town) return false;
            s = 1000 + (by_river ? 300 : 0) + (by_town ? 200 : 0) - 10 * rd - 40 * corner_spread(x, y, 3, 3) - 6 * at_d(lane_d, x, y, 3, 3);
            return true;
        }, 24);
        // The farm: among the fields, below the woods, away from the places and the other farms, on a lane.
        std::vector<Works> farmsites = sites("farm", 2, 2, [&](int x, int y, i64& s) {
            int low = 0;
            const int sp = corner_spread(x, y, 2, 2, &low);
            if (low > g.Wl + 14) return false;
            for (const Town& tn : g.towns)
                if (dist(x - tn.cx, y - tn.cy) < tn.radius + 10) return false;
            for (const auto& f : farms)
                if (std::max(std::abs(f.first - x), std::abs(f.second - y)) < 12) return false;
            s = 1000 - 40 * sp - 10 * at_d(lane_d, x, y, 2, 2);
            return true;
        }, 24);
        // The mill: by water if it can be (the brook or the river), on a lane.
        std::vector<Works> mills = sites("flour_mill", 2, 2, [&](int x, int y, i64& s) {
            for (const Town& tn : g.towns)
                if (dist(x - tn.cx, y - tn.cy) < tn.radius + 3) return false;
            const int wd = at_d(water_d, x, y, 2, 2);
            s = 1000 + (wd <= 3 ? 250 : 0) - 40 * corner_spread(x, y, 2, 2) - 8 * at_d(lane_d, x, y, 2, 2);
            return true;
        }, 40);
        shops_for_flour();
        if (chain(pits, plants, false, "coal chain")) chain(farmsites, mills, true, "grain chain");
        if (g.year >= 1990 && !works.empty()) {
            // The pit closed long ago: its yard and its station ground are a young wood.
            Works& pit = works[0];
            pit.open = false;
            for (int y = pit.y - 1; y <= pit.y + pit.h; ++y)
                for (int x = pit.x - 1; x <= pit.x + pit.w; ++x)
                    if (in(x, y) && (used(x, y) == uWorks || used(x, y) == uFree)) {
                        used(x, y) = uWood;
                        wild_t[Gen::ti(x, y)] = 1;
                    }
            for (int y = pit.st.y0; y <= pit.st.y1; ++y)
                for (int x = pit.st.x0; x <= pit.st.x1; ++x) used(x, y) = uFree;
        }
    }
    // The market town takes flour at its station ground: three shops (or two and the inn) in reach.
    // Where the market's shops lie too far off, the nearest houses on the high street are shops.
    int flour_houses(const Strip& st) const {
        const int flour = g.content->find_cargo("flour");
        int pts = 0;
        for (const House& h : houses) {
            const int type = g.content->find_object(h.id);
            if (type < 0 || flour < 0 || g.content->objects[static_cast<std::size_t>(type)].accepts_points(flour) == 0) continue;
            const int tx = h.x + h.w / 2;
            const int ty = h.y + h.h / 2;
            if (std::max(std::max({0, st.x0 - tx, tx - st.x1}), std::max({0, st.y0 - ty, ty - st.y1})) <= balance::kReachTiles) pts += g.content->objects[static_cast<std::size_t>(type)].accepts_points(flour);
        }
        return pts;
    }
    void shops_for_flour() {
        Town& m = g.towns[0];
        const Strip& st = strips[0];
        std::vector<std::pair<int, std::size_t>> near;
        for (std::size_t i = 0; i < houses.size(); ++i) {
            const House& h = houses[i];
            const bool plain = std::strncmp(h.id, "house_terrace", 13) == 0 || std::strncmp(h.id, "house_cottage", 13) == 0 || std::strcmp(h.id, "house_timber_a") == 0;
            if (h.town != 0 || h.w != 1 || h.h != 1 || !plain) continue;
            if (std::max(std::max({0, st.x0 - h.x, h.x - st.x1}), std::max({0, st.y0 - h.y, h.y - st.y1})) > balance::kReachTiles - 1) continue;
            near.push_back({(h.x - m.cx) * (h.x - m.cx) + (h.y - m.cy) * (h.y - m.cy), i});
        }
        std::sort(near.begin(), near.end());
        for (std::size_t k = 0; k < near.size() && flour_houses(st) < 100; ++k) {
            House& h = houses[near[k].second];
            const char* id = k % 2 == 0 ? "shop_a" : "shop_b";
            m.people += people_of(id) - people_of(h.id);
            h.id = id;
        }
    }
    // The core's industries, after the towns: each takes the nearest town's name.
    void place_works() {
        for (const Works& wk : works) {
            if (!wk.open) continue;
            const CmdResult res = g.w.execute(cmd::place_industry(g.content->find_industry(wk.id), wk.x, wk.y));
            if (!res.ok()) {
                std::fprintf(stderr, "county %llu: the core will not have %s at (%d, %d)\n", static_cast<unsigned long long>(g.seed), wk.id, wk.x, wk.y);
                g.fail("an industry could not be placed");
            }
        }
    }
    // The night 3 chains (docs/mechanics/09-industries.md 7.2, 7.6): each type open in the start
    // year, up to its target count, at keyed sites on free land (off the towns' growth land and the
    // guideway's corridor) that keep the core's own placement rule.
    int new_works = 0;
    void place_new_chains() { // (the rules and the search are the core's: industries_place_start)
        const auto free = [](const void* ctx, i32 x, i32 y) {
            const Build& b = *static_cast<const Build*>(ctx);
            if (!b.in(x, y) || b.is_water(x, y) || (b.used(x, y) != uFree && b.used(x, y) != uWood)) return false;
            const std::size_t i = static_cast<std::size_t>(Gen::ti(x, y));
            return (b.line_t.empty() || b.line_t[i] == 0) && (b.planned.empty() || b.planned[i] == 0);
        };
        const i32 before = static_cast<i32>(g.w.industries.live_count());
        new_works = wb::industries_place_start(g.w, g.year, g.seed, free, this, {"colliery", "power_station", "farm", "flour_mill"});
        // Their yards are taken: nothing else is laid there.
        for (u32 i = 0; i < g.w.industries.slot_count(); ++i) {
            if (!g.w.industries.alive_at(i)) continue;
            const Industry& ind = g.w.industries.at(i);
            const IndustryType& it = g.content->industries[ind.type];
            if (it.id == "colliery" || it.id == "power_station" || it.id == "farm" || it.id == "flour_mill") continue;
            for (int yy = ind.y; yy < ind.y + it.fp_h; ++yy)
                for (int xx = ind.x; xx < ind.x + it.fp_w; ++xx) used(xx, yy) = uWorks;
        }
        (void)before;
    }
    // Flour taken at a station on a strip: the points of the shops and inns in its reach.
    int flour_points(const Strip& st) const {
        const int flour = g.content->find_cargo("flour");
        const Map& m = g.w.map;
        int pts = 0;
        for (u32 i = 0; i < m.objects.slot_count(); ++i) {
            if (!m.objects.alive_at(i)) continue;
            const MapObject& o = m.objects.at(i);
            const ObjectType& type = g.content->objects[o.type];
            if (flour < 0 || type.accepts_points(flour) == 0) continue;
            const int tx = std::min(o.x_mm / static_cast<i32>(kT), N - 1);
            const int ty = std::min(o.y_mm / static_cast<i32>(kT), N - 1);
            const int d = std::max(std::max({0, st.x0 - tx, tx - st.x1}), std::max({0, st.y0 - ty, ty - st.y1}));
            if (d <= balance::kReachTiles) pts += type.accepts_points(flour);
        }
        return pts;
    }


    // ================= Roads, and the towns' plans for the decades =================
    // Every lane, street, back lane and ford is a road tile in the core (docs/core/api.md 17.4):
    // class 3 where a main road between the places runs (through the places it is their high
    // street), 2 a town street, 1 a lane; its edges lead to every road beside it; its surface is
    // the year's. A market place is ground, but where a street meets the rest of the town only
    // across it, a road crosses it the shortest way.
    std::vector<u8> rclass = std::vector<u8>(N * N, 0); // per tile: the highest class laid over it by lane()
    int lane_cls = kRoadLane;                            // what lane() lays
    std::vector<char> square_road;                       // market-place tiles a road crosses
    bool is_road(int x, int y) const {
        if (!in(x, y) || is_water(x, y)) return false;
        const u8 u = used(x, y);
        if (u == uLane || u == uStreet || u == uBack || u == uFord) return true;
        return u == uSquare && !square_road.empty() && square_road[static_cast<std::size_t>(Gen::ti(x, y))] != 0;
    }
    // The edges a road tile leads out by (S 1, E 2, N 4, W 8): to every road beside it, and at the
    // stone bridge's two ends over the river (the bridge object joins them).
    int rmask(int x, int y) const {
        if (!is_road(x, y)) return 0;
        int m = (is_road(x, y - 1) ? 1 : 0) | (is_road(x + 1, y) ? 2 : 0) | (is_road(x, y + 1) ? 4 : 0) | (is_road(x - 1, y) ? 8 : 0);
        if (x == g.xb && y == g.yrow + 1) m |= 1;
        if (x == g.xb && y == g.yrow - 2) m |= 4;
        return m;
    }
    // Track crosses a road only straight over a straight road, at right angles (the core's rule).
    bool crossing_ok(int x, int y, int d) const {
        if (!is_road(x, y)) return true;
        const int m = rmask(x, y);
        return d % 2 == 0 ? m == 5 : m == 10;
    }
    void connect_squares() {
        square_road.assign(N * N, 0);
        const int dx4[4] = {1, 0, -1, 0};
        const int dy4[4] = {0, 1, 0, -1};
        for (int round = 0; round < 12; ++round) {
            std::vector<int> comp(N * N, -1);
            int n = 0;
            for (int i = 0; i < N * N; ++i) {
                if (comp[static_cast<std::size_t>(i)] >= 0 || !is_road(i % N, i / N)) continue;
                std::vector<int> todo = {i};
                comp[static_cast<std::size_t>(i)] = n;
                while (!todo.empty()) {
                    const int j = todo.back();
                    todo.pop_back();
                    for (int e = 0; e < 4; ++e) {
                        const int x = j % N + dx4[e];
                        const int y = j / N + dy4[e];
                        if (!is_road(x, y) || comp[static_cast<std::size_t>(Gen::ti(x, y))] >= 0) continue;
                        comp[static_cast<std::size_t>(Gen::ti(x, y))] = n;
                        todo.push_back(Gen::ti(x, y));
                    }
                }
                ++n;
            }
            const Town& m = g.towns[0];
            const int main_c = comp[static_cast<std::size_t>(Gen::ti(m.cx, m.cy))];
            if (main_c < 0) return;
            // Across the market places from the town's roads: the first piece of another road reached is joined.
            std::vector<int> from(N * N, -2);
            std::vector<int> todo;
            for (int i = 0; i < N * N; ++i)
                if (comp[static_cast<std::size_t>(i)] == main_c) {
                    from[static_cast<std::size_t>(i)] = -1;
                    todo.push_back(i);
                }
            bool joined = false;
            for (std::size_t q = 0; q < todo.size() && !joined; ++q) {
                const int j = todo[q];
                for (int e = 0; e < 4 && !joined; ++e) {
                    const int x = j % N + dx4[e];
                    const int y = j / N + dy4[e];
                    if (!in(x, y) || from[static_cast<std::size_t>(Gen::ti(x, y))] != -2) continue;
                    const int c = comp[static_cast<std::size_t>(Gen::ti(x, y))];
                    if (c >= 0 && c != main_c && used(j % N, j / N) == uSquare) {
                        for (int k = j; k >= 0 && used(k % N, k / N) == uSquare; k = from[static_cast<std::size_t>(k)]) square_road[static_cast<std::size_t>(k)] = 1;
                        joined = true;
                    } else if (used(x, y) == uSquare && !is_water(x, y)) {
                        from[static_cast<std::size_t>(Gen::ti(x, y))] = j;
                        todo.push_back(Gen::ti(x, y));
                    }
                }
            }
            if (!joined) return;
        }
    }
    int road_cls(int x, int y) const {
        if (rclass[static_cast<std::size_t>(Gen::ti(x, y))] >= kRoadMain) return kRoadMain;
        return used(x, y) == uStreet || used(x, y) == uSquare ? kRoadStreet : kRoadLane;
    }
    int road_surface(int x, int y, int cls) const {
        const int t = town[static_cast<std::size_t>(Gen::ti(x, y))];
        const Town* tn = t > 0 ? &g.towns[static_cast<std::size_t>(t - 1)] : nullptr;
        const bool middle = tn != nullptr && tn->market && (x - tn->cx) * (x - tn->cx) + (y - tn->cy) * (y - tn->cy) <= tn->radius * tn->radius / 4;
        const u8 u = used(x, y);
        if (g.era >= 2050) {
            if (cls >= kRoadMain) return kSurfaceMarked;
            if (u == uBack) return kSurfaceGravel;
            return u == uSquare || (middle && cls == kRoadStreet) ? kSurfaceSetts : kSurfaceTarmac; // the old middle keeps its setts
        }
        if (u == uSquare || (middle && cls >= kRoadStreet)) return kSurfaceSetts;
        if (cls >= kRoadMain || (cls == kRoadStreet && tn != nullptr && tn->market)) return kSurfaceGravel;
        return cls == kRoadStreet ? kSurfaceGravel : kSurfaceEarth;
    }
    int roads_by_class[5] = {0, 0, 0, 0, 0};
    void write_roads() {
        for (int y = 0; y < N; ++y)
            for (int x = 0; x < N; ++x) {
                if (!is_road(x, y)) continue;
                const int cls = road_cls(x, y);
                const CmdResult res = g.w.execute(cmd::set_road(x, y, cls, rmask(x, y), road_surface(x, y, cls)));
                if (!res.ok()) {
                    std::fprintf(stderr, "county %llu: the core will not have a road at (%d, %d)\n", static_cast<unsigned long long>(g.seed), x, y);
                    g.fail("a road could not be laid");
                    continue;
                }
                ++roads_by_class[cls];
            }
    }

    // A town's plan: what it may grow into over the decades, for the core to open as it grows
    // (docs/core/api.md 17.4 and 17.5). Round the old place (which keeps its streets): a net of
    // streets that takes its lines from the old ones (meshes of 15 tiles; in each, streets one way
    // 5 tiles apart, so blocks are two plots back to back with room behind the frontages), opened
    // from the old streets outwards as the people come, about 8 people for every tile of new street;
    // round the market town the line of a ring road at 30 tiles, opened at 8,000 people (the
    // 1960s), its ends led to the nearest road; blocks between the streets (housing, a station
    // quarter by the station ground, industry west of the ring, parks); reserves for the ring's
    // line, the station quarter and the growth land. The river's plain stays green, nothing is
    // planned under the 2050 guideway, and no farm or industry stands on the growth land in 1905.
    struct PRoad {
        int x, y, cls, edges, pop;
    };
    struct PArea {
        int x0, y0, x1, y1, kind;
    };
    std::vector<std::vector<PRoad>> plan_roads_of;
    std::vector<std::vector<PArea>> plan_blocks_of, plan_reserves_of;
    std::vector<u8> planned = std::vector<u8>(N * N, 0);   // per tile: the town (k + 1) whose growth land it is (no industry there)
    std::vector<char> keep_clear = std::vector<char>(N * N, 0); // per tile: a planned street, the ring's line, the station quarter (no farm there)
    std::vector<u32> town_ids;
    int lot_tiles = 0; // (of the town being planned: the tiles of its new blocks)
    std::vector<int> lots_of;
    // Rectangles that cover a set of tiles: runs along a row (max_len at most), grown north while
    // the same run is all in the set.
    static std::vector<PArea> rects(std::vector<char> mask, int kind, int max_len) {
        std::vector<PArea> out;
        for (int y = 0; y < N; ++y)
            for (int x = 0; x < N; ++x) {
                if (mask[static_cast<std::size_t>(Gen::ti(x, y))] == 0) continue;
                int x1 = x;
                while (x1 + 1 < N && x1 - x + 1 < max_len && mask[static_cast<std::size_t>(Gen::ti(x1 + 1, y))] != 0) ++x1;
                int y1 = y;
                for (bool all = true; all && y1 + 1 < N && y1 - y + 1 < max_len;) {
                    for (int q = x; q <= x1 && all; ++q) all = mask[static_cast<std::size_t>(Gen::ti(q, y1 + 1))] != 0;
                    if (all) ++y1;
                }
                for (int yy = y; yy <= y1; ++yy)
                    for (int xx = x; xx <= x1; ++xx) mask[static_cast<std::size_t>(Gen::ti(xx, yy))] = 0;
                out.push_back({x, y, x1, y1, kind});
            }
        return out;
    }
    void plan_town(int k, const std::vector<char>& under_line) {
        const Town& tn = g.towns[static_cast<std::size_t>(k)];
        const int E = tn.rank == 0 ? (S == 1 ? 50 : (S == 2 ? 75 : 90)) : (tn.rank == 1 ? 50 : (S == 1 ? 22 : 30)); // (room for a city of 100,000 and more round the market town)
        const int R = tn.radius;
        const int dx4[4] = {1, 0, -1, 0};
        const int dy4[4] = {0, 1, 0, -1};
        const auto area = [&](int x, int y) { return in(x, y) && x > 1 && y > 1 && x < N - 2 && y < N - 2 && (x - tn.cx) * (x - tn.cx) + (y - tn.cy) * (y - tn.cy) <= E * E; };
        // The old place: its houses, gardens, yards, squares and churchyard, and the ground right
        // behind them. Everything else round it, in its old round or beyond, is land to grow on.
        std::vector<char> old(N * N, 0);
        for (int y = tn.cy - E; y <= tn.cy + E; ++y)
            for (int x = tn.cx - E; x <= tn.cx + E; ++x) {
                if (!area(x, y) || is_water(x, y) || on_plain(x, y) || is_road(x, y) || town[static_cast<std::size_t>(Gen::ti(x, y))] != k + 1) continue;
                const u8 u = used(x, y);
                bool behind = false;
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx) behind = behind || (in(x + dx, y + dy) && used(x + dx, y + dy) == uBuilt);
                if (u == uBuilt || u == uGarden || (u == uFree && behind)) old[static_cast<std::size_t>(Gen::ti(x, y))] = 1;
            }
        const auto land = [&](int x, int y) {
            if (!area(x, y) || is_water(x, y) || on_plain(x, y) || planned[static_cast<std::size_t>(Gen::ti(x, y))] != 0 || hi(x, y) - lo(x, y) > 3) return false;
            const u8 u = used(x, y);
            return old[static_cast<std::size_t>(Gen::ti(x, y))] == 0 && u != uStation && u != uSquare && u != uChurchyard && u != uGreen && u != uYard && u != uWorks && u != uBuilt && u != uGarden;
        };
        const auto open = [&](int x, int y) { return land(x, y) && used(x, y) == uFree && !throat(x, y) && rail_t[static_cast<std::size_t>(Gen::ti(x, y))] == 0; };
        const auto crossing = [&](int x, int y) { return land(x, y) && used(x, y) == uFree && !throat(x, y) && rail_t[static_cast<std::size_t>(Gen::ti(x, y))] != 0; };
        std::vector<u8> plan(N * N, 0); // 4 the ring, 2 a street
        // ---- The frame. Round the market town the inner ring (the 1960s) 30 tiles out, and on the
        // decades county the outer ring (the 1990s) 58 tiles out: octagons where there is land, going
        // round a farm or a works on the line, their ends led to the nearest road where the river's
        // plain stops them. Then arterials out from the old place on the quarters where no main road
        // leaves it yet.
        std::vector<int> opens(N * N, 0); // per frame tile: the population at which it opens
        const int D = R + 6;
        const int D2 = R + 34;
        const auto lay_ring = [&](int Dr, int pop_at) {
            std::vector<char> mine(N * N, 0);
            const auto mark = [&](int i) {
                if (plan[static_cast<std::size_t>(i)] == 0) opens[static_cast<std::size_t>(i)] = pop_at;
                plan[static_cast<std::size_t>(i)] = 4;
                mine[static_cast<std::size_t>(i)] = 1;
            };
            const int c = Dr / 4;
            const int vx[9] = {tn.cx - Dr + c, tn.cx + Dr - c, tn.cx + Dr, tn.cx + Dr, tn.cx + Dr - c, tn.cx - Dr + c, tn.cx - Dr, tn.cx - Dr, tn.cx - Dr + c};
            const int vy[9] = {tn.cy - Dr, tn.cy - Dr, tn.cy - Dr + c, tn.cy + Dr - c, tn.cy + Dr, tn.cy + Dr, tn.cy + Dr - c, tn.cy - Dr + c, tn.cy - Dr};
            int x = vx[0];
            int y = vy[0];
            std::vector<int> loop;
            for (int s = 0; s < 8; ++s)
                while (x != vx[s + 1] || y != vy[s + 1]) {
                    if (x != vx[s + 1] && (y == vy[s + 1] || std::abs(vx[s + 1] - x) >= std::abs(vy[s + 1] - y))) x += vx[s + 1] > x ? 1 : -1;
                    else y += vy[s + 1] > y ? 1 : -1;
                    if (in(x, y)) loop.push_back(Gen::ti(x, y));
                }
            const auto good = [&](int i) { return open(i % N, i / N) || crossing(i % N, i / N) || (land(i % N, i / N) && is_road(i % N, i / N)); };
            std::vector<char> on_loop(N * N, 0);
            for (const int i : loop) {
                on_loop[static_cast<std::size_t>(i)] = 1;
                if (good(i)) mark(i);
            }
            const int L = static_cast<int>(loop.size());
            for (int a = 0; a < L; ++a) {
                if (!good(loop[static_cast<std::size_t>(a)]) || good(loop[static_cast<std::size_t>((a + 1) % L)])) continue;
                int b2 = a + 1;
                bool plain_gap = false;
                while (b2 < a + L && !good(loop[static_cast<std::size_t>(b2 % L)])) {
                    const int i = loop[static_cast<std::size_t>(b2 % L)];
                    plain_gap = plain_gap || is_water(i % N, i / N) || on_plain(i % N, i / N) || !area(i % N, i / N);
                    ++b2;
                }
                if (plain_gap || b2 - a > 16) continue;
                const int from_i = loop[static_cast<std::size_t>(a)];
                const int to_i = loop[static_cast<std::size_t>(b2 % L)];
                std::vector<int> from(N * N, -2);
                from[static_cast<std::size_t>(from_i)] = -1;
                std::vector<int> q = {from_i};
                bool reached = false;
                for (std::size_t h = 0; h < q.size() && !reached && h < 3000; ++h) {
                    const int j = q[h];
                    for (int e = 0; e < 4 && !reached; ++e) {
                        const int xx = j % N + dx4[e];
                        const int yy = j / N + dy4[e];
                        if (!in(xx, yy) || from[static_cast<std::size_t>(Gen::ti(xx, yy))] != -2) continue;
                        if (Gen::ti(xx, yy) == to_i) {
                            from[static_cast<std::size_t>(to_i)] = j;
                            reached = true;
                        } else if (open(xx, yy) && on_loop[static_cast<std::size_t>(Gen::ti(xx, yy))] == 0 && std::abs(xx - from_i % N) + std::abs(yy - from_i / N) <= 20) {
                            from[static_cast<std::size_t>(Gen::ti(xx, yy))] = j;
                            q.push_back(Gen::ti(xx, yy));
                        }
                    }
                }
                if (reached)
                    for (int j = from[static_cast<std::size_t>(to_i)]; j >= 0 && j != from_i; j = from[static_cast<std::size_t>(j)]) mark(j);
            }
            // Its ends, where the land gives out, are led to the nearest road.
            for (int i = 0; i < N * N; ++i) {
                if (mine[static_cast<std::size_t>(i)] == 0 || is_road(i % N, i / N)) continue;
                int nb = 0;
                for (int e = 0; e < 4; ++e) nb += in(i % N + dx4[e], i / N + dy4[e]) && mine[static_cast<std::size_t>(Gen::ti(i % N + dx4[e], i / N + dy4[e]))] != 0 ? 1 : 0;
                if (nb != 1) continue;
                std::vector<int> from(N * N, -2);
                from[static_cast<std::size_t>(i)] = -1;
                std::vector<int> todo2 = {i};
                int hit = -1;
                for (std::size_t q = 0; q < todo2.size() && hit < 0 && q < 4000; ++q) {
                    const int j = todo2[q];
                    for (int e = 0; e < 4 && hit < 0; ++e) {
                        const int xx = j % N + dx4[e];
                        const int yy = j / N + dy4[e];
                        if (!in(xx, yy) || from[static_cast<std::size_t>(Gen::ti(xx, yy))] != -2) continue;
                        from[static_cast<std::size_t>(Gen::ti(xx, yy))] = j;
                        if (is_road(xx, yy) && j != i) hit = j;
                        else if (open(xx, yy) && plan[static_cast<std::size_t>(Gen::ti(xx, yy))] == 0 && std::abs(xx - i % N) + std::abs(yy - i / N) <= 14) todo2.push_back(Gen::ti(xx, yy));
                    }
                }
                for (int j = hit; j >= 0 && j != i; j = from[static_cast<std::size_t>(j)]) mark(j);
            }
        };
        if (tn.market) {
            lay_ring(D, tn.rank == 0 ? 8000 : 4000);
            if (S > 1 && tn.rank == 0) lay_ring(D2, 18000);
        }
        // Arterials (class 3, opening at 3,000: the interwar main roads) on the quarters where no main road leaves.
        const int art_at = tn.rank == 0 ? 3000 : (tn.rank == 1 ? 2000 : 1000);
        for (int qd = 0; qd < 4; ++qd) {
            const int ux = dx4[qd];
            const int uy = dy4[qd];
            bool served = false;
            const int r0 = tn.market ? D - 6 : R - 2;
            const int r1 = tn.market ? D + 4 : R + 8;
            for (int y = tn.cy - r1; y <= tn.cy + r1 && !served; ++y)
                for (int x = tn.cx - r1; x <= tn.cx + r1 && !served; ++x) {
                    if (!in(x, y) || rclass[static_cast<std::size_t>(Gen::ti(x, y))] < kRoadMain || !is_road(x, y)) continue;
                    const int ddx = x - tn.cx;
                    const int ddy = y - tn.cy;
                    const int d2 = ddx * ddx + ddy * ddy;
                    if (d2 < r0 * r0 || d2 > r1 * r1) continue;
                    const int along = ddx * ux + ddy * uy;
                    const int across = std::abs(ddx * uy - ddy * ux);
                    served = along > 0 && across * 100 < along * 58; // within 30 degrees
                }
            if (served) continue;
            const int off = static_cast<int>(hash3(tn.cx + qd, tn.cy, 280 + k) % 7) - 3;
            bool laying = false;
            for (int s = R / 2; s <= E; ++s) {
                const int x = tn.cx + ux * s + std::abs(uy) * off;
                const int y = tn.cy + uy * s + std::abs(ux) * off;
                if (!in(x, y)) break;
                const int i = Gen::ti(x, y);
                if (!laying) {
                    if (is_road(x, y) || old[static_cast<std::size_t>(i)] != 0) continue;
                    if (!open(x, y)) break;
                    laying = true;
                }
                if (is_road(x, y) || plan[static_cast<std::size_t>(i)] == 4) continue; // over a road or a ring
                if (!open(x, y) && !crossing(x, y)) break;
                plan[static_cast<std::size_t>(i)] = 3;
                opens[static_cast<std::size_t>(i)] = art_at;
            }
        }
        // ---- Cells: the land between the frame and the old place's streets. Each has its own
        // street direction (mostly along its longer side) and phase, so streets meet the frame in
        // T-junctions and never line up across it; a street runs from the frame across to the next
        // road, or stops short as a close; a deep cell gets a spine across its streets.
        const auto frame = [&](int x, int y) { return in(x, y) && (is_road(x, y) || plan[static_cast<std::size_t>(Gen::ti(x, y))] != 0); };
        std::vector<int> cell(N * N, -1);
        struct Box {
            int x0, y0, x1, y1, n;
        };
        std::vector<Box> boxes;
        for (int y = tn.cy - E; y <= tn.cy + E; ++y)
            for (int x = tn.cx - E; x <= tn.cx + E; ++x) {
                if (!in(x, y) || !open(x, y) || plan[static_cast<std::size_t>(Gen::ti(x, y))] != 0 || cell[static_cast<std::size_t>(Gen::ti(x, y))] >= 0) continue;
                const int c = static_cast<int>(boxes.size());
                Box bx{x, y, x, y, 0};
                std::vector<int> st2 = {Gen::ti(x, y)};
                cell[static_cast<std::size_t>(Gen::ti(x, y))] = c;
                while (!st2.empty()) {
                    const int j = st2.back();
                    st2.pop_back();
                    ++bx.n;
                    bx.x0 = std::min(bx.x0, j % N);
                    bx.x1 = std::max(bx.x1, j % N);
                    bx.y0 = std::min(bx.y0, j / N);
                    bx.y1 = std::max(bx.y1, j / N);
                    for (int e = 0; e < 4; ++e) {
                        const int xx = j % N + dx4[e];
                        const int yy = j / N + dy4[e];
                        if (!in(xx, yy) || !open(xx, yy) || plan[static_cast<std::size_t>(Gen::ti(xx, yy))] != 0 || cell[static_cast<std::size_t>(Gen::ti(xx, yy))] >= 0) continue;
                        cell[static_cast<std::size_t>(Gen::ti(xx, yy))] = c;
                        st2.push_back(Gen::ti(xx, yy));
                    }
                }
                boxes.push_back(bx);
            }
        // Each cell is cut into neighbourhoods of at most 26 tiles a side by distributor streets
        // that cross only the piece they cut (so they meet in T-junctions and never make a
        // lattice); each neighbourhood has its own street direction, mostly along its longer side,
        // its streets five tiles apart from its edge, some of them closes; one in eleven is a park.
        std::vector<char> street(N * N, 0); // 1 a street, 3 a distributor
        std::vector<char> park_t(N * N, 0);
        struct Rect {
            int x0, y0, x1, y1;
        };
        for (int c = 0; c < static_cast<int>(boxes.size()); ++c) {
            const Box& bx = boxes[static_cast<std::size_t>(c)];
            if (bx.n < 12) continue;
            const auto in_cell = [&](int x, int y) { return in(x, y) && cell[static_cast<std::size_t>(Gen::ti(x, y))] == c; };
            const auto edge_road = [&](int x, int y) { return frame(x, y) || (in(x, y) && street[static_cast<std::size_t>(Gen::ti(x, y))] != 0); };
            std::vector<Rect> pieces = {{bx.x0, bx.y0, bx.x1, bx.y1}};
            while (!pieces.empty()) {
                const Rect r = pieces.back();
                pieces.pop_back();
                const int w = r.x1 - r.x0 + 1;
                const int ht = r.y1 - r.y0 + 1;
                int inside = 0;
                for (int y = r.y0; y <= r.y1; ++y)
                    for (int x = r.x0; x <= r.x1; ++x) inside += in_cell(x, y) ? 1 : 0;
                if (inside < 10) continue;
                if (w > 26 || ht > 26) {
                    const bool cut_x = w >= ht; // a line north-south, at some x
                    const u32 h = hash3(r.x0 * 7 + k, r.y0 * 3 + r.x1, 283 + r.y1);
                    const int len = cut_x ? w : ht;
                    const int at = (cut_x ? r.x0 : r.y0) + len * (40 + static_cast<int>(h % 21)) / 100;
                    for (int q = cut_x ? r.y0 : r.x0; q <= (cut_x ? r.y1 : r.x1); ++q) {
                        const int x = cut_x ? at : q;
                        const int y = cut_x ? q : at;
                        if (in_cell(x, y)) street[static_cast<std::size_t>(Gen::ti(x, y))] = 3;
                    }
                    if (cut_x) {
                        pieces.push_back({r.x0, r.y0, at - 1, r.y1});
                        pieces.push_back({at + 1, r.y0, r.x1, r.y1});
                    } else {
                        pieces.push_back({r.x0, r.y0, r.x1, at - 1});
                        pieces.push_back({r.x0, at + 1, r.x1, r.y1});
                    }
                    continue;
                }
                const u32 h = hash3(r.x0 * 5 + k, r.y0, 281 + r.x1);
                if (h % 100 < 9) { // a park
                    for (int y = r.y0; y <= r.y1; ++y)
                        for (int x = r.x0; x <= r.x1; ++x)
                            if (in_cell(x, y)) park_t[static_cast<std::size_t>(Gen::ti(x, y))] = 1;
                    continue;
                }
                const bool along_x = w >= ht ? h % 10 < 8 : h % 10 >= 8; // the streets run east-west
                const int a0 = along_x ? r.y0 : r.x0;
                const int a1 = along_x ? r.y1 : r.x1;
                const int s0 = along_x ? r.x0 : r.y0;
                const int s1 = along_x ? r.x1 : r.y1;
                for (int a = a0 + 4; a1 + 1 - a >= 3; a += 5) {
                    int s = s0;
                    while (s <= s1) {
                        if (!in_cell(along_x ? s : a, along_x ? a : s)) {
                            ++s;
                            continue;
                        }
                        int e2 = s;
                        while (e2 + 1 <= s1 && in_cell(along_x ? e2 + 1 : a, along_x ? a : e2 + 1)) ++e2;
                        const int len = e2 - s + 1;
                        const bool at_s = edge_road(along_x ? s - 1 : a, along_x ? a : s - 1);
                        const bool at_e = edge_road(along_x ? e2 + 1 : a, along_x ? a : e2 + 1);
                        int k0 = s, k1 = e2;
                        const u32 hr = hash3(a, s, 282 + k);
                        if (len >= 8 && hr % 100 < 35 && (at_s || at_e)) { // a close
                            const int keep = 4 + static_cast<int>((hr >> 8) % static_cast<u32>(std::max(1, len - 6)));
                            if (at_s) k1 = s + keep - 1;
                            else k0 = e2 - keep + 1;
                        }
                        if (len >= 2)
                            for (int q = k0; q <= k1; ++q) street[static_cast<std::size_t>(along_x ? Gen::ti(q, a) : Gen::ti(a, q))] = 1;
                        s = e2 + 1;
                    }
                }
            }
        }
        // No street runs along right beside a road.
        for (int i = 0; i < N * N; ++i) {
            if (street[static_cast<std::size_t>(i)] == 0) continue;
            const int x = i % N;
            const int y = i / N;
            const bool ew = (in(x - 1, y) && street[static_cast<std::size_t>(Gen::ti(x - 1, y))] != 0) || (in(x + 1, y) && street[static_cast<std::size_t>(Gen::ti(x + 1, y))] != 0);
            const bool ns = (in(x, y - 1) && street[static_cast<std::size_t>(Gen::ti(x, y - 1))] != 0) || (in(x, y + 1) && street[static_cast<std::size_t>(Gen::ti(x, y + 1))] != 0);
            const bool beside = ew && !ns ? frame(x, y - 1) || frame(x, y + 1) : (ns && !ew ? frame(x - 1, y) || frame(x + 1, y) : false);
            plan[static_cast<std::size_t>(i)] = beside ? 0 : 2;
        }
        // Every piece of the net that reaches no road is joined to one, the shortest way over open land.
        for (int round = 0; round < 300; ++round) {
            std::vector<char> reached(N * N, 0);
            std::vector<int> todo;
            for (int i = 0; i < N * N; ++i)
                if (is_road(i % N, i / N)) {
                    reached[static_cast<std::size_t>(i)] = 1;
                    todo.push_back(i);
                }
            for (std::size_t q = 0; q < todo.size(); ++q)
                for (int e = 0; e < 4; ++e) {
                    const int x = todo[q] % N + dx4[e];
                    const int y = todo[q] / N + dy4[e];
                    if (!in(x, y) || reached[static_cast<std::size_t>(Gen::ti(x, y))] != 0 || plan[static_cast<std::size_t>(Gen::ti(x, y))] == 0) continue;
                    reached[static_cast<std::size_t>(Gen::ti(x, y))] = 1;
                    todo.push_back(Gen::ti(x, y));
                }
            int lost = -1;
            for (int i = 0; i < N * N && lost < 0; ++i)
                if (plan[static_cast<std::size_t>(i)] != 0 && reached[static_cast<std::size_t>(i)] == 0) lost = i;
            if (lost < 0) break;
            // The lost piece, and from all of it the nearest reached road or street.
            std::vector<int> piece = {lost};
            std::vector<int> from(N * N, -2);
            from[static_cast<std::size_t>(lost)] = -1;
            for (std::size_t q = 0; q < piece.size(); ++q)
                for (int e = 0; e < 4; ++e) {
                    const int x = piece[q] % N + dx4[e];
                    const int y = piece[q] / N + dy4[e];
                    if (!in(x, y) || from[static_cast<std::size_t>(Gen::ti(x, y))] != -2 || plan[static_cast<std::size_t>(Gen::ti(x, y))] == 0) continue;
                    from[static_cast<std::size_t>(Gen::ti(x, y))] = -1;
                    piece.push_back(Gen::ti(x, y));
                }
            std::vector<int> q2 = piece;
            int hit = -1;
            for (std::size_t q = 0; q < q2.size() && hit < 0 && q < 20000; ++q)
                for (int e = 0; e < 4 && hit < 0; ++e) {
                    const int x = q2[q] % N + dx4[e];
                    const int y = q2[q] / N + dy4[e];
                    if (!in(x, y) || from[static_cast<std::size_t>(Gen::ti(x, y))] != -2) continue;
                    from[static_cast<std::size_t>(Gen::ti(x, y))] = q2[q];
                    if (reached[static_cast<std::size_t>(Gen::ti(x, y))] != 0) hit = q2[q];
                    else if (open(x, y) && plan[static_cast<std::size_t>(Gen::ti(x, y))] == 0 && (x - tn.cx) * (x - tn.cx) + (y - tn.cy) * (y - tn.cy) <= (E + 2) * (E + 2)) q2.push_back(Gen::ti(x, y));
                }
            if (hit < 0) { // nothing to join it to: it is given up
                for (const int i : piece) plan[static_cast<std::size_t>(i)] = 0;
                continue;
            }
            for (int j = hit; j >= 0 && from[static_cast<std::size_t>(j)] != -1; j = from[static_cast<std::size_t>(j)]) plan[static_cast<std::size_t>(j)] = 2;
        }
        // ---- Openings. What reaches the roads of today is kept, in the order it is reached. The
        // streets open in bands of the default curve (inside the inner ring by 8,000 people,
        // between the rings by 18,000, beyond by 45,000; a village a quarter of that), the
        // arterials and rings when their time comes; never before the road they are reached by.
        std::vector<int> pop(N * N, -1);
        std::vector<int> order;
        std::vector<int> parent(N * N, -1);
        {
            std::vector<int> todo;
            for (int i = 0; i < N * N; ++i)
                if (is_road(i % N, i / N)) {
                    pop[static_cast<std::size_t>(i)] = 0;
                    todo.push_back(i);
                }
            for (std::size_t q = 0; q < todo.size(); ++q) {
                const int j = todo[q];
                for (int e = 0; e < 4; ++e) {
                    const int x = j % N + dx4[e];
                    const int y = j / N + dy4[e];
                    if (!in(x, y)) continue;
                    const int i = Gen::ti(x, y);
                    if (plan[static_cast<std::size_t>(i)] == 0 || pop[static_cast<std::size_t>(i)] >= 0 || is_road(x, y)) continue;
                    pop[static_cast<std::size_t>(i)] = 1;
                    parent[static_cast<std::size_t>(i)] = j;
                    order.push_back(i);
                    todo.push_back(i);
                }
            }
        }
        const int bands[4] = {tn.people, tn.rank == 0 ? 8000 : (tn.rank == 1 ? 4000 : 2000), tn.rank == 0 ? 18000 : (tn.rank == 1 ? 9000 : 4500), tn.rank == 0 ? 45000 : (tn.rank == 1 ? 22000 : 11250)};
        const auto band_of = [&](int i) {
            const int ddx = i % N - tn.cx;
            const int ddy = i / N - tn.cy;
            const int d2 = ddx * ddx + ddy * ddy;
            if (tn.rank == 0) return d2 <= D * D ? 0 : (S == 1 || d2 <= D2 * D2 ? 1 : 2);
            if (tn.rank == 1) return d2 <= D * D ? 0 : (d2 <= (D + 14) * (D + 14) ? 1 : 2);
            return d2 <= 15 * 15 ? 0 : (d2 <= 25 * 25 ? 1 : 2);
        };
        int in_band[3] = {0, 0, 0};
        for (const int i : order)
            if (plan[static_cast<std::size_t>(i)] == 2) ++in_band[band_of(i)];
        int seen_band[3] = {0, 0, 0};
        for (const int i : order) {
            int own = opens[static_cast<std::size_t>(i)];
            if (plan[static_cast<std::size_t>(i)] == 2) {
                const int b = band_of(i);
                own = bands[b] + static_cast<int>(static_cast<i64>(bands[b + 1] - bands[b]) * ++seen_band[b] / std::max(1, in_band[b]));
            }
            const int par = parent[static_cast<std::size_t>(i)];
            pop[static_cast<std::size_t>(i)] = std::max(own, par >= 0 ? pop[static_cast<std::size_t>(par)] : 0);
        }
        // (A ring tile that is a road today is upgraded with the ring.)
        for (int i = 0; i < N * N; ++i)
            if (plan[static_cast<std::size_t>(i)] == 4 && is_road(i % N, i / N)) {
                pop[static_cast<std::size_t>(i)] = opens[static_cast<std::size_t>(i)] != 0 ? opens[static_cast<std::size_t>(i)] : 8000;
                order.push_back(i);
            }
        for (int i = 0; i < N * N; ++i)
            if (plan[static_cast<std::size_t>(i)] != 0 && pop[static_cast<std::size_t>(i)] < 0) plan[static_cast<std::size_t>(i)] = 0;
        std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return pop[static_cast<std::size_t>(a)] < pop[static_cast<std::size_t>(b)]; });
        std::vector<PRoad> roads;
        for (const int i : order) {
            const int x = i % N;
            const int y = i / N;
            int edges = 0;
            for (int e = 0; e < 4; ++e) {
                const int nx = x + dx4[e];
                const int ny = y + dy4[e];
                if (in(nx, ny) && (plan[static_cast<std::size_t>(Gen::ti(nx, ny))] != 0 || is_road(nx, ny))) edges |= e == 0 ? 2 : (e == 1 ? 4 : (e == 2 ? 8 : 1));
            }
            if (is_road(x, y)) edges |= rmask(x, y);
            const int pc = plan[static_cast<std::size_t>(i)];
            roads.push_back({x, y, pc == 4 ? static_cast<int>(kRoadArterial) : (pc == 3 ? static_cast<int>(kRoadMain) : static_cast<int>(kRoadStreet)), edges, pop[static_cast<std::size_t>(i)]});
        }
        // Blocks: the land between the streets, and the old place itself.
        std::vector<char> ring_near(N * N, 0);
        for (int i = 0; i < N * N; ++i)
            if (plan[static_cast<std::size_t>(i)] == 4)
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx)
                        if (in(i % N + dx, i / N + dy)) ring_near[static_cast<std::size_t>(Gen::ti(i % N + dx, i / N + dy))] = 1;
        std::vector<char> lot(N * N, 0);
        for (int y = tn.cy - E; y <= tn.cy + E; ++y)
            for (int x = tn.cx - E; x <= tn.cx + E; ++x) {
                if (!area(x, y) || is_road(x, y)) continue;
                const int i = Gen::ti(x, y);
                if (open(x, y) && plan[static_cast<std::size_t>(i)] == 0 && ring_near[static_cast<std::size_t>(i)] == 0 && under_line[static_cast<std::size_t>(i)] == 0) lot[static_cast<std::size_t>(i)] = 1;
            }
        std::vector<PArea> pblocks = rects(old, kPlotCentre, 12);
        const Strip& st = strips[static_cast<std::size_t>(k)];
        for (PArea a : rects(lot, kPlotHousing, 16)) {
            bool fronts = false;
            for (int y = a.y0 - 1; y <= a.y1 + 1 && !fronts; ++y)
                for (int x = a.x0 - 1; x <= a.x1 + 1 && !fronts; ++x)
                    if (in(x, y) && (x < a.x0 || x > a.x1 || y < a.y0 || y > a.y1) && (x == a.x0 - 1 || x == a.x1 + 1) != (y == a.y0 - 1 || y == a.y1 + 1))
                        fronts = plan[static_cast<std::size_t>(Gen::ti(x, y))] != 0 || is_road(x, y);
            if (!fronts) continue;
            lot_tiles += (a.x1 - a.x0 + 1) * (a.y1 - a.y0 + 1);
            const int mx = (a.x0 + a.x1) / 2;
            const int my = (a.y0 + a.y1) / 2;
            const u32 h = hash3(mx, my, 270 + k);
            bool riverside = false;
            for (int y = a.y0 - 1; y <= a.y1 + 1 && !riverside; ++y)
                for (int x = a.x0 - 1; x <= a.x1 + 1 && !riverside; ++x) riverside = in(x, y) && on_plain(x, y);
            if (park_t[static_cast<std::size_t>(Gen::ti(mx, my))] != 0) a.kind = kPlotPark;
            else if (std::max(std::max({0, st.x0 - mx, mx - st.x1}), std::max({0, st.y0 - my, my - st.y1})) <= (tn.market ? 10 : 6)) a.kind = kPlotStationQuarter;
            else if (h % 10 == 0 || (riverside && h % 3 == 0)) a.kind = kPlotPark;
            else if (tn.rank == 0 && mx < tn.cx - D && std::abs(my - tn.cy) < D) a.kind = kPlotIndustry;
            pblocks.push_back(a);
        }
        // Reserves: the ring's line, the station quarter, the growth land round the old place.
        std::vector<PArea> reserves;
        {
            std::vector<char> line(N * N, 0);
            for (int i = 0; i < N * N; ++i) line[static_cast<std::size_t>(i)] = ring_near[static_cast<std::size_t>(i)] != 0 && land(i % N, i / N) ? 1 : 0;
            for (const PArea& a : rects(line, kReserveRingRoad, 24)) reserves.push_back(a);
            const int x0 = std::max(st.x0 - 8, tn.cx - E), y0 = std::max(st.y0 - 8, tn.cy - E);
            const int x1 = std::min(st.x1 + 8, tn.cx + E), y1 = std::min(st.y1 + 8, tn.cy + E);
            reserves.push_back({std::max(x0, 0), std::max(y0, 0), std::min(x1, N - 1), std::min(y1, N - 1), kReserveStationQuarter});
            const int ax0 = std::max(2, tn.cx - E), ay0 = std::max(2, tn.cy - E), ax1 = std::min(N - 3, tn.cx + E), ay1 = std::min(N - 3, tn.cy + E);
            const int rx0 = std::max(ax0, tn.cx - R), ry0 = std::max(ay0, tn.cy - R), rx1 = std::min(ax1, tn.cx + R), ry1 = std::min(ay1, tn.cy + R);
            if (ry0 > ay0) reserves.push_back({ax0, ay0, ax1, ry0 - 1, kReserveGrowth});
            if (ry1 < ay1) reserves.push_back({ax0, ry1 + 1, ax1, ay1, kReserveGrowth});
            if (rx0 > ax0) reserves.push_back({ax0, ry0, rx0 - 1, ry1, kReserveGrowth});
            if (rx1 < ax1) reserves.push_back({rx1 + 1, ry0, ax1, ry1, kReserveGrowth});
        }
        for (const PRoad& r : roads) keep_clear[static_cast<std::size_t>(Gen::ti(r.x, r.y))] = 1;
        for (int i = 0; i < N * N; ++i)
            if (ring_near[static_cast<std::size_t>(i)] != 0) keep_clear[static_cast<std::size_t>(i)] = 1;
        for (const PArea& a : reserves)
            if (a.kind == kReserveStationQuarter)
                for (int y = a.y0; y <= a.y1; ++y)
                    for (int x = a.x0; x <= a.x1; ++x) keep_clear[static_cast<std::size_t>(Gen::ti(x, y))] = 1;
        // The growth land is kept from industries in 1905 (a farm may stand there, off the planned streets).
        for (int y = tn.cy - E; y <= tn.cy + E; ++y)
            for (int x = tn.cx - E; x <= tn.cx + E; ++x)
                if (area(x, y) && old[static_cast<std::size_t>(Gen::ti(x, y))] == 0 && planned[static_cast<std::size_t>(Gen::ti(x, y))] == 0) planned[static_cast<std::size_t>(Gen::ti(x, y))] = static_cast<u8>(k + 1);
        lots_of[static_cast<std::size_t>(k)] = lot_tiles;
        lot_tiles = 0;
        plan_roads_of[static_cast<std::size_t>(k)] = roads;
        plan_blocks_of[static_cast<std::size_t>(k)] = pblocks;
        plan_reserves_of[static_cast<std::size_t>(k)] = reserves;
    }
    void plan_towns() {
        connect_squares();
        plan_roads_of.assign(g.towns.size(), {});
        lots_of.assign(g.towns.size(), 0);
        plan_blocks_of.assign(g.towns.size(), {});
        plan_reserves_of.assign(g.towns.size(), {});
        // Nothing planned under the guideway of 2050.
        trace_guide();
        const std::vector<char> under = guide_t;
        line_keep = under;
        const std::vector<char> conc = concourse(48000 * Gen::isin16(st_a + 16384) / 16384, 48000 * Gen::isin16(st_a) / 16384);
        guide.clear();
        guide_t.clear();
        guide_text.clear();
        for (std::size_t k = 0; k < g.towns.size(); ++k) plan_town(static_cast<int>(k), under);
        // What no town may ever build on, as parks in its plan (the core builds nothing on a park):
        // the 2050 guideway's corridor and its concourse (the market town's), and every station
        // ground with its throats, a town's and an industry's (the nearest town's).
        std::vector<std::vector<char>> keep(g.towns.size(), std::vector<char>(N * N, 0));
        for (int i = 0; i < N * N; ++i)
            if (under[static_cast<std::size_t>(i)] == 1 || conc[static_cast<std::size_t>(i)] != 0)
                if (!is_road(i % N, i / N) && !is_water(i % N, i / N)) keep[0][static_cast<std::size_t>(i)] = 1;
        const auto keep_strip = [&](const Strip& st) {
            std::size_t near = 0;
            i64 best = static_cast<i64>(1) << 40;
            for (std::size_t k = 0; k < g.towns.size(); ++k) {
                const i64 d = dist((st.x0 + st.x1) / 2 - g.towns[k].cx, (st.y0 + st.y1) / 2 - g.towns[k].cy);
                if (d < best) best = d, near = k;
            }
            for (int y = st.y0 - 6; y <= st.y1 + 6; ++y)
                for (int x = st.x0 - 6; x <= st.x1 + 6; ++x)
                    if (in(x, y) && (used(x, y) == uStation || throat(x, y)) && !is_road(x, y)) keep[near][static_cast<std::size_t>(Gen::ti(x, y))] = 1;
        };
        for (const Strip& st : strips) keep_strip(st);
        for (const Works& wk : works) keep_strip(wk.st);
        for (int i = 0; i < N * N; ++i) {
            if (rail_t[static_cast<std::size_t>(i)] == 0 || is_road(i % N, i / N) || is_water(i % N, i / N) || used(i % N, i / N) == uBuilt) continue;
            std::size_t near = 0;
            i64 best = static_cast<i64>(1) << 40;
            for (std::size_t k = 0; k < g.towns.size(); ++k) {
                const i64 d = dist(i % N - g.towns[k].cx, i / N - g.towns[k].cy);
                if (d < best) best = d, near = k;
            }
            if (best <= 100) keep[near][static_cast<std::size_t>(i)] = 1;
        }
        // (Each kept piece goes into every town's plan: any of them may grow that far.)
        std::vector<char> all(N * N, 0);
        for (std::size_t k = 0; k < g.towns.size(); ++k)
            for (int i = 0; i < N * N; ++i) all[static_cast<std::size_t>(i)] = static_cast<char>(all[static_cast<std::size_t>(i)] | keep[k][static_cast<std::size_t>(i)]);
        for (const PArea& a : rects(all, kPlotPark, 32))
            for (std::size_t k = 0; k < g.towns.size(); ++k) {
                const int ddx = std::max({0, a.x0 - g.towns[k].cx, g.towns[k].cx - a.x1});
                const int ddy = std::max({0, a.y0 - g.towns[k].cy, g.towns[k].cy - a.y1});
                if (S < 4 || std::max(ddx, ddy) <= balance::kTownReachTiles + 36) plan_blocks_of[k].push_back(a); // (the core grows a town 64 tiles out and 30 more)
            }
    }
    // An industry that stands on a town's growth land takes the blocks it stands in: what is left
    // of them round it is industry land.
    void fit_plans_to_works() {
        for (std::vector<PArea>& blocks_k : plan_blocks_of) {
            std::vector<PArea> kept;
            for (const PArea& a : blocks_k) {
                bool hit = false;
                for (int y = a.y0; y <= a.y1 && !hit; ++y)
                    for (int x = a.x0; x <= a.x1 && !hit; ++x) hit = used(x, y) == uWorks || used(x, y) == uStation || is_road(x, y);
                if (!hit) {
                    kept.push_back(a);
                    continue;
                }
                std::vector<char> rest(N * N, 0);
                for (int y = a.y0; y <= a.y1; ++y)
                    for (int x = a.x0; x <= a.x1; ++x) rest[static_cast<std::size_t>(Gen::ti(x, y))] = used(x, y) == uFree && !is_road(x, y) ? 1 : 0;
                for (const PArea& r : rects(rest, a.kind == kPlotCentre ? kPlotCentre : kPlotIndustry, 16)) kept.push_back(r);
            }
            blocks_k.swap(kept);
        }
    }
    void write_plans() {
        for (std::size_t k = 0; k < g.towns.size() && k < town_ids.size(); ++k) {
            const u32 id = town_ids[k];
            bool ok = true;
            for (const PRoad& r : plan_roads_of[k]) ok = g.w.execute(cmd::plan_road(id, r.x, r.y, r.cls, r.edges, r.pop)).ok() && ok;
            for (const PArea& a : plan_blocks_of[k]) ok = g.w.execute(cmd::plan_block(id, a.x0, a.y0, a.x1, a.y1, a.kind)).ok() && ok;
            for (const PArea& a : plan_reserves_of[k]) ok = g.w.execute(cmd::plan_reserve(id, a.x0, a.y0, a.x1, a.y1, a.kind)).ok() && ok;
            if (!ok) g.fail("a town's plan was refused");
        }
    }

    // -- Farms: a yard beside a lane with the house, the barn and the cart shed.
    std::vector<std::pair<int, int>> farms; // yard's middle tile
    void farmsteads() {
        int made = 0;
        for (int y = 6; y < N - 8; ++y)
            for (int x = 6; x < N - 8; ++x) {
                if (used(x, y) != uLane || pick(x, y, 86, 1000) >= 140) continue;
                // Not in a settlement, not within 130 m of another farm, the yard 3 x 3 beside the lane.
                bool near = false;
                for (const auto& f : farms) near = near || std::abs(f.first - x) + std::abs(f.second - y) < 22;
                if (near) continue;
                const int side = pick(x, y, 87, 4);
                const int ox = x + (side == 0 ? 1 : (side == 1 ? -3 : -1));
                const int oy = y + (side == 2 ? 1 : (side == 3 ? -3 : -1));
                if (side < 2 ? (used(x, y - 1) != uLane && used(x, y + 1) != uLane) : (used(x - 1, y) != uLane && used(x + 1, y) != uLane)) continue;
                bool ok = true;
                int top = 0;
                int bottom = 99;
                for (int yy = oy; yy < oy + 3 && ok; ++yy)
                    for (int xx = ox; xx < ox + 3 && ok; ++xx) {
                        ok = in(xx, yy) && xx > 2 && yy > 2 && xx < N - 3 && yy < N - 3 && used(xx, yy) == uFree && !is_water(xx, yy) && !on_plain(xx, yy) && !throat(xx, yy);
                        if (ok) {
                            top = std::max(top, hi(xx, yy));
                            bottom = std::min(bottom, lo(xx, yy));
                        }
                    }
                if (!ok || top - bottom > 2) continue;
                // Level the yard at its highest corner; give it up if that makes a cliff.
                std::vector<int> keep;
                for (int cy = oy; cy <= oy + 3; ++cy)
                    for (int cx = ox; cx <= ox + 3; ++cx) {
                        keep.push_back(g.lev[Gen::ci(cx, cy)]);
                        g.lev[Gen::ci(cx, cy)] = top;
                    }
                bool cliff = false;
                for (int cy = oy - 1; cy <= oy + 4 && !cliff; ++cy)
                    for (int cx = ox - 1; cx <= ox + 4 && !cliff; ++cx) {
                        if (cx < 0 || cy < 0 || cx >= C || cy >= C) continue;
                        if (cx + 1 < C && std::abs(g.lev[Gen::ci(cx, cy)] - g.lev[Gen::ci(cx + 1, cy)]) > kMaxCornerStep) cliff = true;
                        if (cy + 1 < C && std::abs(g.lev[Gen::ci(cx, cy)] - g.lev[Gen::ci(cx, cy + 1)]) > kMaxCornerStep) cliff = true;
                    }
                if (cliff) {
                    std::size_t n = 0;
                    for (int cy = oy; cy <= oy + 3; ++cy)
                        for (int cx = ox; cx <= ox + 3; ++cx) g.lev[Gen::ci(cx, cy)] = keep[n++];
                    continue;
                }
                for (int yy = oy; yy < oy + 3; ++yy)
                    for (int xx = ox; xx < ox + 3; ++xx) used(xx, yy) = uYard;
                // The house faces the lane; the barn stands along the yard's far side.
                int tnear = -1;
                int dbest = 40 * 40;
                for (std::size_t k = 0; k < g.towns.size(); ++k) {
                    const int d2 = (g.towns[k].cx - x) * (g.towns[k].cx - x) + (g.towns[k].cy - y) * (g.towns[k].cy - y);
                    if (d2 < dbest) {
                        dbest = d2;
                        tnear = static_cast<int>(k);
                    }
                }
                const int rot = side == 0 ? 3 : (side == 1 ? 1 : (side == 2 ? 0 : 2));
                const int hx = side == 0 ? ox : (side == 1 ? ox + 2 : ox + 1);
                const int hy = side == 2 ? oy : (side == 3 ? oy + 2 : oy + 1);
                houses.push_back({"farmhouse_a", hx, hy, 1, 1, rot, tnear});
                used(hx, hy) = uBuilt;
                if (tnear >= 0) {
                    g.towns[static_cast<std::size_t>(tnear)].people += people_of("farmhouse_a");
                    ++g.towns[static_cast<std::size_t>(tnear)].houses;
                }
                if (side < 2) {
                    const int bxx = side == 0 ? ox + 2 : ox;
                    houses.push_back({"barn_a", bxx, oy, 1, 2, 0, -1});
                    used(bxx, oy) = used(bxx, oy + 1) = uBuilt;
                    houses.push_back({"shed_cart_a", bxx, oy + 2, 1, 1, rot, -1});
                    used(bxx, oy + 2) = uBuilt;
                } else {
                    const int byy = side == 2 ? oy + 2 : oy;
                    houses.push_back({"barn_a", ox, byy, 2, 1, 1, -1});
                    used(ox, byy) = used(ox + 1, byy) = uBuilt;
                    houses.push_back({"shed_cart_a", ox + 2, byy, 1, 1, rot, -1});
                    used(ox + 2, byy) = uBuilt;
                }
                farms.push_back({ox + 1, oy + 1});
                ++made;
            }
        if (made < 4) g.fail("fewer than four farms found a place");
    }

    // -- Woods: on the ridge and the spur, on every steep bank, and in a few coverts.
    void woods() {
        i64 top = 0;
        for (const int h : g.lev) top = std::max<i64>(top, h);
        const i64 tree_line = g.Wl + 9 + (top - g.Wl - 9) * 42 / 100; // above this the hill is wooded
        for (int y = 0; y < N; ++y)
            for (int x = 0; x < N; ++x) {
                if (used(x, y) != uFree || is_water(x, y) || town[Gen::ti(x, y)] != 0 || on_plain(x, y)) continue;
                bool near_town = false;
                for (const Town& tn : g.towns) near_town = near_town || dist(x - tn.cx, y - tn.cy) < tn.radius + 9;
                if (near_town) continue;
                const i64 px = x * kT + kT / 2;
                const i64 py = y * kT + kT / 2;
                // The wood's edge is not a contour: it comes down in spurs and draws back in bays
                // (the land's height with 6 m of long waves and 3 m of short ones on it), and
                // copses stand out in front of it.
                const i64 h = (lo(x, y) + hi(x, y)) * 50 + 620 * vnoise(px, py, 250000, 51) / 1024 + 300 * vnoise(px, py, 85000, 54) / 1024;
                const bool steep = hi(x, y) - lo(x, y) >= 3;
                const bool covert = fbm(px, py, 330000, 2, 52) > 560 || (h > tree_line * 100 - 1100 && fbm(px, py, 100000, 2, 55) > 540);
                // Bays of rough grass run up into the wood, and rides cross it.
                const bool bay = vnoise(px, py, 140000, 53) > 560 && !steep;
                if ((h > tree_line * 100 && !bay) || steep || covert) used(x, y) = uWood;
            }
    }

    // -- Fields: blocks of country, each with its own lie of the land, cut into fields.
    int split(int block, i64 u0, i64 v0, i64 u1, i64 v1, int depth) {
        const Block& bl = blocks[static_cast<std::size_t>(block)];
        const i64 mu = (u0 + u1) / 2;
        const i64 mv = (v0 + v1) / 2;
        const i64 bx = bl.sx * kT;
        const i64 by = bl.sy * kT;
        const i64 wx = bx + (mu * icos(bl.angle) - mv * isin(bl.angle)) / 16384;
        const i64 wy = by + (mu * isin(bl.angle) + mv * icos(bl.angle)) / 16384;
        i64 near = 1 << 30;
        for (const Town& tn : g.towns) near = std::min(near, dist(wx - tn.cx * kT, wy - tn.cy * kT) - tn.radius * kT);
        i64 want = 52000 + std::clamp<i64>(near, 0, 600000) / 9 + static_cast<i64>(hash3(mu, mv, 90 + block) % 24000); // 52 m by a village, 140 m far out
        if (S >= 4) want = want * 8 / 5; // the 8 km county: larger fields (fewer hedges for the engine)
        if (g.era == 2050) want = want * 17 / 10; // fewer and larger fields
        else if (g.year >= 1950) want = want * 27 / 20; // the hedges grubbed out for the machines
        const i64 du = u1 - u0;
        const i64 dv = v1 - v0;
        const int id = static_cast<int>(nodes.size());
        nodes.push_back({-1, 0, 0, 0, u0, v0, u1, v1});
        if (std::max(du, dv) <= want || depth > 9) {
            nodes[static_cast<std::size_t>(id)].a = static_cast<int>(leaves.size());
            leaves.push_back({block, wx, wy, std::min(du, dv), Ground::Grass, 0, false, false});
            return id;
        }
        const int axis = du >= dv ? 0 : 1;
        const i64 at = (axis == 0 ? u0 + du * (380 + static_cast<i64>(hash3(mu, mv, 91 + block) % 240)) / 1000 : v0 + dv * (380 + static_cast<i64>(hash3(mu, mv, 92 + block) % 240)) / 1000);
        const int a = axis == 0 ? split(block, u0, v0, at, v1, depth + 1) : split(block, u0, v0, u1, at, depth + 1);
        const int b = axis == 0 ? split(block, at, v0, u1, v1, depth + 1) : split(block, u0, at, u1, v1, depth + 1);
        Node& nd = nodes[static_cast<std::size_t>(id)];
        nd.axis = axis;
        nd.pos = at;
        nd.a = a;
        nd.b = b;
        return id;
    }
    std::vector<u8> blk; // per tile
    std::vector<char> wild_t = std::vector<char>(N * N, 0); // per tile: a field gone back to wood (2050)
    int block_at(int x, int y) const { return blk[Gen::ti(std::clamp(x, 0, N - 1), std::clamp(y, 0, N - 1))]; }
    int block_near(i64 wx, i64 wy) const { // the block whose middle is nearest
        int best = 0;
        i64 d2 = static_cast<i64>(1) << 60;
        for (std::size_t k = 0; k < blocks.size(); ++k) {
            const i64 dx = wx - blocks[k].sx * kT;
            const i64 dy = wy - blocks[k].sy * kT;
            if (dx * dx + dy * dy < d2) {
                d2 = dx * dx + dy * dy;
                best = static_cast<int>(k);
            }
        }
        return best;
    }
    int leaf_at(i64 wx, i64 wy, int block) const {
        const Block& bl = blocks[static_cast<std::size_t>(block)];
        const i64 dx = wx - bl.sx * kT;
        const i64 dy = wy - bl.sy * kT;
        const i64 u = (dx * icos(bl.angle) + dy * isin(bl.angle)) / 16384;
        const i64 v = (-dx * isin(bl.angle) + dy * icos(bl.angle)) / 16384;
        int n = bl.root;
        while (nodes[static_cast<std::size_t>(n)].axis >= 0) {
            const Node& nd = nodes[static_cast<std::size_t>(n)];
            n = (nd.axis == 0 ? u : v) < nd.pos ? nd.a : nd.b;
        }
        return nodes[static_cast<std::size_t>(n)].a;
    }
    static bool farmed(Ground gr) {
        return gr == Ground::FieldCereal || gr == Ground::FieldRapeseed || gr == Ground::FieldRoots || gr == Ground::FieldPloughed || gr == Ground::Meadow || gr == Ground::Pasture || gr == Ground::Grass;
    }
    void fields() {
        // Blocks: twenty-five middles on a loose grid; each takes the land nearest to it, so the
        // boundaries between two lies of fields run straight at any angle, like parish bounds.
        for (int j = 0; j < 5 * S; ++j)
            for (int i = 0; i < 5 * S; ++i) {
                const int turn = pick(i, j, 95, 45) - 22 + (pick(i, j, 96, 4) == 0 ? 32 : 0);
                blocks.push_back({i * N / (5 * S) + 10 + pick(i, j, 93, 32), j * N / (5 * S) + 10 + pick(i, j, 94, 32), turn & 255, 0});
            }
        blk.assign(N * N, 0);
        for (int y = 0; y < N; ++y)
            for (int x = 0; x < N; ++x) blk[Gen::ti(x, y)] = static_cast<u8>(block_near(x * kT + kT / 2, y * kT + kT / 2));
        for (std::size_t k = 0; k < blocks.size(); ++k) blocks[k].root = split(static_cast<int>(k), -76 * kT, -76 * kT, 76 * kT, 76 * kT, 0);
        // What grows in each field: by where it lies.
        static const Ground kCrops[] = {Ground::FieldCereal, Ground::FieldCereal, Ground::FieldCereal, Ground::FieldRapeseed, Ground::FieldRoots, Ground::FieldRoots,
                                        Ground::FieldPloughed, Ground::Pasture,  Ground::Pasture,     Ground::Meadow,        Ground::Meadow,     Ground::FieldCereal};
        for (std::size_t k = 0; k < leaves.size(); ++k) {
            Leaf& lf = leaves[k];
            const int tx = std::clamp(static_cast<int>(lf.cx / kT), 0, N - 1);
            const int ty = std::clamp(static_cast<int>(lf.cy / kT), 0, N - 1);
            const int h1 = static_cast<int>(hash3(static_cast<i64>(k), 0, 97) % 12);
            Ground crop = kCrops[h1];
            const int rise = hi(tx, ty) - lo(tx, ty);
            if (on_plain(tx, ty)) crop = h1 % 3 == 0 ? Ground::Pasture : Ground::Meadow; // the flood plain is grass: hay and grazing
            else if (rise >= 2 || lo(tx, ty) > g.Wl + 16) crop = Ground::Pasture;        // too steep or too high to plough
            if (g.era == 2050) {
                // Rewilding: along the river nearly half the old meadows are wet woodland now and the
                // rest wet meadow with no stock on it; one field in seven elsewhere, away from the
                // places, has gone back to wood.
                const int hw = static_cast<int>(hash3(static_cast<i64>(k), 4, 97) % 100);
                i64 near = 1 << 30;
                for (const Town& tn : g.towns) near = std::min(near, dist(lf.cx - tn.cx * kT, lf.cy - tn.cy * kT) - (tn.extent + 6) * kT);
                if (on_plain(tx, ty)) {
                    lf.wild = hw < 45 && near > 0;
                } else if (hw < 14 && near > 120000) {
                    lf.wild = true;
                }
            }
            lf.crop = crop;
            const int ang = blocks[static_cast<std::size_t>(lf.block)].angle + (hash3(static_cast<i64>(k), 1, 97) % 3 == 0 ? 64 : 0);
            lf.rows = ((ang + 16) & 127) / 32; // rows along the field: 0 east-west, 2 NE-SW, 1 north-south, 3 NW-SE
            lf.rows = lf.rows == 1 ? 2 : (lf.rows == 2 ? 1 : lf.rows);
            lf.stock = crop == Ground::Pasture;
        }
        for (int y = 0; y < N; ++y)
            for (int x = 0; x < N; ++x) {
                const int lf = leaf_at(x * kT + kT / 2, y * kT + kT / 2, block_at(x, y));
                (void)0;
                field[Gen::ti(x, y)] = lf + 1;
                if (used(x, y) != uFree || is_water(x, y)) continue;
                const Leaf& leaf = leaves[static_cast<std::size_t>(lf)];
                if (leaf.wild && town[Gen::ti(x, y)] == 0) {
                    used(x, y) = uWood;
                    wild_t[Gen::ti(x, y)] = 1;
                    continue;
                }
                const bool crop = leaf.crop != Ground::Pasture && leaf.crop != Ground::Meadow;
                set(x, y, leaf.crop, (crop ? leaf.rows | ((hash3(lf, 2, 97) % 3) << 2) : 0) | (static_cast<int>(hash3(lf, 3, 97) % 16) << 4));
            }
    }

    // The ground each use wears.
    void wear() {
        for (int y = 0; y < N; ++y)
            for (int x = 0; x < N; ++x) {
                const int tone = pick(x, y, 70, 16) << 4;
                switch (used(x, y)) {
                case uLane: set(x, y, Ground::LaneDirt, tone); break;
                case uStreet: set(x, y, Ground::RoadCobble, tone); break;
                case uSquare: set(x, y, Ground::Paving, tone); break;
                case uGarden: set(x, y, Ground::Garden, tone); break;
                case uYard: set(x, y, Ground::Gravel, tone); break;
                case uWorks: set(x, y, Ground::Gravel, tone); break;
                case uBuilt: set(x, y, town[Gen::ti(x, y)] != 0 ? Ground::Garden : Ground::Gravel, tone); break;
                case uStation: set(x, y, Ground::Meadow, tone); break;
                case uChurchyard: set(x, y, Ground::Grass, tone); break;
                case uFord: set(x, y, Ground::Sand, tone); break;
                case uBar: set(x, y, Ground::Sand, tone); break;
                case uGreen: set(x, y, Ground::Grass, tone); break;
                case uBack: set(x, y, Ground::LaneDirt, tone); break;
                case uWood: set(x, y, Ground::ForestFloor, tone); break;
                default: break; // (a field, or the water: as it is)
                }
            }
    }

    bool write_world() {
        const int before = g.failures;
        g.w.init(g.content, N, N, 0, g.seed);
        for (int cy = 0; cy < C; ++cy)
            for (int cx = 0; cx < C; ++cx) g.w.map.set_corner(cx, cy, g.lev[Gen::ci(cx, cy)]);
        int bx = 0;
        int by = 0;
        if (!g.w.map.heights_valid(&bx, &by)) {
            g.fail("the heights break the slope rule");
            return false;
        }
        for (int y = 0; y < N; ++y)
            for (int x = 0; x < N; ++x) {
                if (!g.w.execute(cmd::set_ground(x, y, x, y, ground[Gen::ti(x, y)], var[Gen::ti(x, y)])).ok()) g.fail("set_ground refused");
                if (is_water(x, y) && !g.w.execute(cmd::set_water(x, y, x, y, water[Gen::ti(x, y)])).ok()) g.fail("set_water refused");
                if (is_water(x, y) && g.sea_d(x * kT + kT / 2, y * kT + kT / 2) > 0) g.w.map.tile(x, y).ground_var = 3; // kWorkSea (wb/water.h)
            }
        return g.failures == before;
    }

    // -- Putting things down.
    static int steps_of(i64 dx, i64 dy) { // the rotation (256ths of a turn) whose front faces (dx, dy)
        int best = 0;
        i64 most = -(static_cast<i64>(1) << 60);
        for (int s = 0; s < 256; ++s) {
            const i64 dot = dx * isin(s) - dy * icos(s);
            if (dot > most) {
                most = dot;
                best = s;
            }
        }
        return best;
    }
    bool room(i64 x, i64 y, i64 r) const {
        const int tx = static_cast<int>(x / kT);
        const int ty = static_cast<int>(y / kT);
        for (int ny = std::max(0, ty - 1); ny <= std::min(N - 1, ty + 1); ++ny)
            for (int nx = std::max(0, tx - 1); nx <= std::min(N - 1, tx + 1); ++nx)
                for (const Dot& d : dots[Gen::ti(nx, ny)])
                    if (dist(d.x - x, d.y - y) < r + d.r) return false;
        return true;
    }
    bool put(const char* id, i64 x, i64 y, int steps, i64 r, bool tree = false) {
        if (x < 500 || y < 500 || x > kSpan - 500 || y > kSpan - 500) return false;
        const int type = g.content->find_object(id);
        if (type < 0) {
            std::fprintf(stderr, "county: %s is not in the registry\n", id);
            ++g.failures;
            return false;
        }
        if (use_at(x, y) == uWorks || use_at(x, y) == uStation) return false; // an industry's yard, ground kept for a station
        if (g.content->objects[static_cast<std::size_t>(type)].category == ObjCategory::Nature) // no tree or bush beside a yard either (a crown over its fence)
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx)
                    if (use_at(x + dx * kT, y + dy * kT) == uWorks) return false;
        steps &= 255;
        if (!g.w.execute(cmd::place_object(type, static_cast<i32>(x), static_cast<i32>(y), steps >> 6, static_cast<i32>(hash3(x, y, 99)), steps & 63)).ok()) return false;
        dots[Gen::ti(static_cast<int>(std::min<i64>(x / kT, N - 1)), static_cast<int>(std::min<i64>(y / kT, N - 1)))].push_back({static_cast<i32>(x), static_cast<i32>(y), static_cast<i32>(r), static_cast<u8>(tree ? 1 : 0)});
        ++counts(id);
        ++objects;
        return true;
    }
    int& counts(const char* id) { return g.counts[id]; }
    Use use_at(i64 x, i64 y) const { return static_cast<Use>(used(static_cast<int>(std::clamp<i64>(x / kT, 0, N - 1)), static_cast<int>(std::clamp<i64>(y / kT, 0, N - 1)))); }
    bool wet_at(i64 x, i64 y) const { return is_water(static_cast<int>(std::clamp<i64>(x / kT, 0, N - 1)), static_cast<int>(std::clamp<i64>(y / kT, 0, N - 1))); }


    // -- People, animals and the things they use: each where it belongs and can get to.
    static const char* someone(u32 h) {
        static const char* const k[] = {"person_man_a", "person_man_b", "person_man_c", "person_woman_a", "person_woman_b", "person_woman_c"};
        return k[h % 6];
    }
    // A free-standing thing on open ground: never on a building's tile or in the water, with room round it.
    std::vector<char> walk_t; // per tile: reached on foot from a road (made before the people are placed)
    void walkable() {
        walk_t.assign(N * N, 0);
        std::vector<int> todo;
        for (int i = 0; i < N * N; ++i)
            if (use[static_cast<std::size_t>(i)] == uLane || use[static_cast<std::size_t>(i)] == uStreet || use[static_cast<std::size_t>(i)] == uSquare || use[static_cast<std::size_t>(i)] == uFord) {
                walk_t[static_cast<std::size_t>(i)] = 1;
                todo.push_back(i);
            }
        while (!todo.empty()) {
            const int i = todo.back();
            todo.pop_back();
            for (int e = 0; e < 4; ++e) {
                const int nx = i % N + (e == 0) - (e == 1);
                const int ny = i / N + (e == 2) - (e == 3);
                if (!in(nx, ny) || walk_t[static_cast<std::size_t>(Gen::ti(nx, ny))] != 0 || is_water(nx, ny) || used(nx, ny) == uBuilt) continue;
                walk_t[static_cast<std::size_t>(Gen::ti(nx, ny))] = 1;
                todo.push_back(Gen::ti(nx, ny));
            }
        }
    }
    bool drop(const char* id, i64 x, i64 y, int steps, i64 r) {
        if (x < 1000 || y < 1000 || x > kSpan - 1000 || y > kSpan - 1000) return false;
        if (!walk_t.empty() && std::strncmp(id, "person_", 7) == 0) {
            const int tx = static_cast<int>(std::clamp<i64>(x / kT, 0, N - 1));
            const int ty = static_cast<int>(std::clamp<i64>(y / kT, 0, N - 1));
            if (walk_t[static_cast<std::size_t>(Gen::ti(tx, ty))] == 0) return false;
        }
        if (use_at(x, y) == uBuilt || use_at(x, y) == uStation || wet_at(x, y) || !room(x, y, r)) return false;
        return put(id, x, y, steps, r);
    }
    static void ahead(int steps, i64 d, i64& dx, i64& dy) { // d mm the way a front at `steps` faces
        dx = d * isin(steps) / 16384;
        dy = -d * icos(steps) / 16384;
    }
    static void aside(int steps, i64 d, i64& dx, i64& dy) { // d mm to its right
        dx = d * icos(steps) / 16384;
        dy = d * isin(steps) / 16384;
    }
    void knot(i64 cx, i64 cy, i64 sx, i64 sy, int n, i64 fx, i64 fy, int children, i64 salt) {
        for (int tries = 0, made = 0; tries < n * 12 && made < n; ++tries) {
            const i64 x = cx + (static_cast<i64>(hash3(cx + tries, cy, salt) % 2001) - 1000) * sx / 1000;
            const i64 y = cy + (static_cast<i64>(hash3(cx, cy + tries, salt + 1) % 2001) - 1000) * sy / 1000;
            const u32 h = hash3(x, y, salt + 2);
            const char* id = static_cast<int>(h % 100) < children ? ((h >> 8) % 2 != 0 ? "person_child_a" : "person_child_b") : someone(h >> 12);
            const int face = steps_of(fx - x, fy - y) + static_cast<int>((h >> 20) % 48) - 24;
            if (use_at(x, y) == uFree || use_at(x, y) == uStreet || use_at(x, y) == uSquare || use_at(x, y) == uLane || use_at(x, y) == uYard || use_at(x, y) == uChurchyard || use_at(x, y) == uGarden ||
                (g.era == 2050 && use_at(x, y) == uGreen))
                if (drop(id, x, y, face, 450)) ++made;
        }
    }
    void cart(const char* id, i64 x, i64 y, int steps, i64 hitch, bool horse) {
        if (!drop(id, x, y, steps, 1600)) return;
        i64 dx = 0, dy = 0, rx = 0, ry = 0;
        ahead(steps, hitch, dx, dy);
        if (horse) put("animal_horse_a", x + dx, y + dy, steps, 1200);
        aside(steps, 1500, rx, ry);
        ahead(steps, hitch - 600, dx, dy);
        drop(hash3(x, y, 150) % 2 != 0 ? "person_man_b" : "person_man_c", x + dx + rx, y + dy + ry, steps + 70, 400);
    }
    void bench(i64 x, i64 y, int steps, int sitters) {
        if (!drop("prop_life_bench_a", x, y, steps, 900)) return;
        for (int k = 0; k < sitters && k < 2; ++k) {
            i64 dx = 0, dy = 0;
            aside(steps, k == 0 ? -450 : 450, dx, dy);
            put(k == 0 ? "person_seated_a" : "person_seated_b", x + dx, y + dy, steps, 100);
        }
    }
    void town_life(int k) {
        const Town& tn = g.towns[static_cast<std::size_t>(k)];
        const int R = tn.extent > 0 ? tn.extent : tn.radius;
        std::vector<std::pair<int, int>> square;
        std::vector<std::pair<int, int>> streets;
        for (int y = tn.cy - R; y <= tn.cy + R; ++y)
            for (int x = tn.cx - R; x <= tn.cx + R; ++x) {
                if (!in(x, y) || town[Gen::ti(x, y)] != k + 1) continue;
                if (used(x, y) == uSquare) square.push_back({x, y});
                if (used(x, y) == uStreet) streets.push_back({x, y});
            }
        // The square: stalls on a market day, the well, lamps, a bench or two, people.
        int stalls = 0;
        for (std::size_t s = 0; s < square.size(); ++s) {
            const i64 x = square[s].first * kT + kT / 2;
            const i64 y = square[s].second * kT + kT / 2;
            if (s == 0) drop("prop_life_well", x - 1500, y - 1500, 0, 1300);
            else if (tn.market && (square[s].first + square[s].second) % 2 == 0 && stalls < 8) {
                const int st = (stalls % 2) * 128;
                if (drop(stalls % 2 != 0 ? "prop_village_market_stall_a" : "prop_village_market_stall_b", x, y, st, 1500)) {
                    i64 dx = 0, dy = 0;
                    ahead(st, -1600, dx, dy);
                    drop(someone(hash3(x, y, 151)), x + dx, y + dy, st, 400);
                    ahead(st, 2400, dx, dy);
                    knot(x + dx, y + dy, 2000, 1000, 4, x, y, 15, 152);
                    ++stalls;
                }
            } else if (s == square.size() - 1) {
                bench(x + 2600, y + 2600, 128, 2);
                if (tn.market) drop("prop_life_lamp_gas_a", x - 2800, y + 2800, 0, 300);
            } else if (s % 3 == 1) {
                knot(x, y, 2600, 2600, tn.market ? 5 : 3, tn.cx * kT, tn.cy * kT, 25, 153);
            }
        }
        // People in the streets, on their way, in ones and twos; a cart here and there.
        int carts = 0;
        for (const auto& s : streets) {
            const i64 x = s.first * kT + kT / 2;
            const i64 y = s.second * kT + kT / 2;
            const bool ew = in(s.first - 1, s.second) && in(s.first + 1, s.second) && (used(s.first - 1, s.second) == uStreet || used(s.first + 1, s.second) == uStreet);
            const u32 h = hash3(s.first, s.second, 154);
            const int way = (ew ? 64 : 0) + ((h >> 4) % 2 != 0 ? 128 : 0);
            if (h % 100 < 46) {
                i64 dx = 0, dy = 0;
                aside(way, 1400, dx, dy);
                drop(someone(h >> 8), x + dx, y + dy, way, 400);
                if ((h >> 16) % 2 != 0) drop(someone(h >> 20), x + dx * 2 - dx / 3, y + dy * 2 - dy / 3 + 700, way + 4, 400);
            } else if (h % 100 >= 97 && carts < (tn.market ? 3 : 1) && g.year < 1935) {
                cart((h >> 6) % 2 != 0 ? "prop_life_cart_hay" : "prop_life_wagon_delivery", x, y, way, (h >> 6) % 2 != 0 ? 2550 : 2650, true);
                ++carts;
            }
        }
        // At the doors: the inn, the church, the school, the smith at his anvil.
        const int fxs[4] = {0, 1, 0, -1};
        const int fys[4] = {-1, 0, 1, 0};
        for (const House& hs : houses) {
            if (hs.town != k) continue;
            const i64 x = (hs.x * 2 + hs.w) * kT / 2;
            const i64 y = (hs.y * 2 + hs.h) * kT / 2;
            const i64 depth = (hs.rot % 2 == 0 ? hs.h : hs.w) * kT / 2;
            const i64 fx = x + fxs[hs.rot] * (depth + 1700);
            const i64 fy = y + fys[hs.rot] * (depth + 1700);
            // Someone at one door in four: on the step, looking out at the street.
            if (people_of(hs.id) > 0 && hash3(hs.x, hs.y, 193) % 100 < 38) drop(someone(hash3(hs.x, hs.y, 194)), x + fxs[hs.rot] * (depth + 900) + static_cast<i64>(hash3(hs.x, hs.y, 195) % 3000) - 1500, y + fys[hs.rot] * (depth + 900), hs.rot * 64 + static_cast<int>(hash3(hs.x, hs.y, 196) % 40) - 20, 400);
            if (g.year >= 1950 && people_of(hs.id) >= 9 && hash3(hs.x, hs.y, 208) % 3 == 0) knot(fx, fy, 3600, 1500, people_of(hs.id) >= 20 ? 3 : 2, x, y, 20, 209); // people below the flats
            if (std::strcmp(hs.id, "inn_a") == 0) knot(fx, fy, 2400, 1200, 4, x, y, 0, 155);
            else if (std::strcmp(hs.id, "church_a") == 0) knot(fx, fy, 2000, 1500, tn.market ? 4 : 2, x, y, 10, 156);
            else if (std::strcmp(hs.id, "school_a") == 0) knot(fx, fy, 2800, 1300, 6, x, y, 80, 157);
            else if (std::strcmp(hs.id, "smithy_a") == 0) {
                drop("person_smith_a", x + fxs[hs.rot] * (depth + 900), y + fys[hs.rot] * (depth + 900), hs.rot * 64 + 64, 600);
                drop("animal_horse_c", x + fxs[hs.rot] * (depth + 3400) + 1800, y + fys[hs.rot] * (depth + 3400), hs.rot * 64 + 80, 1200);
            }
        }
        // At the edge of the station ground (the common, till a railway comes): children at play,
        // people passing the time. Beside it, never on it.
        {
            const Strip& st = strips[static_cast<std::size_t>(k)];
            const i64 mx = (st.x0 + st.x1 + 1) * kT / 2;
            const i64 my = (st.y0 + st.y1 + 1) * kT / 2;
            const i64 tx = tn.cx * kT + kT / 2;
            const i64 ty = tn.cy * kT + kT / 2;
            const i64 ox = st.ns ? (tx > mx ? 2 : -2) * kT : 0; // two tiles from its middle line, on the town's side
            const i64 oy = st.ns ? 0 : (ty > my ? 2 : -2) * kT;
            knot(mx + ox + ox / 4, my + oy + oy / 4, st.ns ? 3000 : 30000, st.ns ? 30000 : 3000, tn.market ? 9 : 5, mx, my, 55, 197);
        }
        if (tn.market && !guide.empty()) knot(st_x, st_y, 30000, 26000, 80, st_x, st_y, 10, 210); // the maglev's concourse
        if (tn.market && g.year > 1905) knot((tn.cx + 2) * kT, (tn.cy + 1) * kT, 14000, 14000, 30, tn.cx * kT, tn.cy * kT, 15, 213); // a busy town's square
        if (g.year >= 1950) {
            // The parks of its plan that the town has reached: a tree, a bench, people.
            for (const PArea& a : plan_blocks_of[static_cast<std::size_t>(k)]) {
                if (a.kind != kPlotPark) continue;
                const int mx = (a.x0 + a.x1) / 2;
                const int my = (a.y0 + a.y1) / 2;
                if (!in(mx, my) || town[Gen::ti(mx, my)] != k + 1 || (used(mx, my) != uFree && used(mx, my) != uGreen) || (a.x1 - a.x0 + 1) * (a.y1 - a.y0 + 1) < 6) continue;
                const std::pair<int, int> pk{mx, my};
                const i64 x = pk.first * kT + kT / 2;
                const i64 y = pk.second * kT + kT / 2;
                const u32 hp = hash3(pk.first, pk.second, 214);
                static const char* const kPark[] = {"tree_lime_a", "tree_lime_b", "tree_birch_a", "tree_birch_b", "tree_beech_a", "tree_oak_b"};
                if (hp % 100 < 36) {
                    tree(kPark[(hp >> 8) % 6], x + static_cast<i64>((hp >> 12) % 5000) - 2500, y + static_cast<i64>((hp >> 20) % 5000) - 2500, 3200);
                } else if (hp % 100 < 50) {
                    bench(x, y, static_cast<int>((hp >> 8) & 192), static_cast<int>((hp >> 16) % 3));
                    knot(x, y, 3400, 3400, 2 + static_cast<int>((hp >> 20) % 3), x, y, 35, 211);
                } else if (hp % 100 < 62) {
                    knot(x, y, 3400, 3400, 1 + static_cast<int>((hp >> 20) % 3), x + 9000, y, 30, 216);
                }
            }
        }
        // What lies about in the gardens: a line of washing, a woodpile, hives, a barrow.
        static const char* const kGarden[] = {"prop_life_clothesline_bare", "prop_life_woodpile", "prop_life_wheelbarrow", "prop_life_beehives", "prop_life_barrels", "log_pile_a", "prop_life_water_trough", "prop_life_clothesline_bare"};
        for (int y = tn.cy - R; y <= tn.cy + R; ++y)
            for (int x = tn.cx - R; x <= tn.cx + R; ++x) {
                if (!in(x, y) || used(x, y) != uGarden || town[Gen::ti(x, y)] != k + 1 || !sparse(x, y, 158, 480)) continue;
                const u32 h = hash3(x, y, 159);
                const char* id = kGarden[h % 8];
                const i64 px = x * kT + 2200 + (h >> 4) % 3600;
                const i64 py = y * kT + 2200 + (h >> 16) % 3600;
                const int st = static_cast<int>((h >> 8) & 255);
                if (drop(id, px, py, st, 900) && std::strcmp(id, "prop_life_clothesline_bare") == 0 && (h >> 28) % 5 != 0) put("prop_life_washing_a", px, py, st, 0);
            }
    }
    void after_advance() {
        const Map& m = g.w.map;
        // The buildings: the towns' from the core (in its order), the farms' barns and sheds as they stand.
        std::vector<House> now;
        for (const House& h : houses)
            if (h.town < 0) now.push_back(h);
        for (std::size_t k = 0; k < g.towns.size() && k < town_ids.size(); ++k) {
            const wb::Town* ct = g.w.towns.get(town_ids[k]);
            if (ct == nullptr) continue;
            int far = g.towns[k].radius;
            for (const wb::House& ch : ct->houses) {
                const MapObject* op = m.objects.get(ch.object);
                if (op == nullptr) continue;
                const MapObject& o = *op;
                const ObjectType& ot = g.content->objects[o.type];
                const int fw = (o.rot & 1) != 0 ? ot.fp_h : ot.fp_w;
                const int fh = (o.rot & 1) != 0 ? ot.fp_w : ot.fp_h;
                const int x0 = static_cast<int>((o.x_mm - fw * kT / 2) / kT);
                const int y0 = static_cast<int>((o.y_mm - fh * kT / 2) / kT);
                now.push_back({ot.id.c_str(), x0, y0, std::max(1, fw), std::max(1, fh), o.rot, static_cast<int>(k)});
                far = std::max(far, static_cast<int>(isqrt(static_cast<i64>(x0 - g.towns[k].cx) * (x0 - g.towns[k].cx) + static_cast<i64>(y0 - g.towns[k].cy) * (y0 - g.towns[k].cy))) + 3);
            }
            g.towns[k].extent = far;
            g.towns[k].now = static_cast<int>(ct->population);
        }
        houses.swap(now);
        // Tiles: the new streets, the buildings, gardens round them; the ground repainted where it changed.
        std::vector<char> built(N * N, 0);
        for (const House& h : houses)
            for (int y = h.y; y < h.y + h.h; ++y)
                for (int x = h.x; x < h.x + h.w; ++x)
                    if (in(x, y)) built[static_cast<std::size_t>(Gen::ti(x, y))] = 1;
        const auto paint = [&](int x, int y, Ground gr) {
            if (at(x, y) == gr) return;
            const int tone = pick(x, y, 70, 16) << 4;
            set(x, y, gr, tone);
            g.w.execute(cmd::set_ground(x, y, x, y, static_cast<i32>(gr), tone));
        };
        for (int y = 0; y < N; ++y)
            for (int x = 0; x < N; ++x) {
                const Tile& tl = m.tile(x, y);
                const int i = Gen::ti(x, y);
                const u8 u = used(x, y);
                if (tl.road != 0 && u != uSquare && u != uFord && u != uLane && u != uStreet && u != uBack) {
                    used(x, y) = road_class(tl.road) <= kRoadLane ? uLane : uStreet;
                    paint(x, y, road_class(tl.road) <= kRoadLane ? Ground::LaneDirt : Ground::RoadCobble);
                } else if (built[static_cast<std::size_t>(i)] != 0 && u != uBuilt && u != uWorks) {
                    used(x, y) = uBuilt;
                    paint(x, y, Ground::Garden);
                } else if (built[static_cast<std::size_t>(i)] == 0 && u == uBuilt && (tl.flags & kTileBlocked) == 0) {
                    used(x, y) = uGarden; // where an old house came down and the new one is smaller
                }
            }
        for (int y = 0; y < N; ++y)
            for (int x = 0; x < N; ++x) {
                if (used(x, y) != uFree || is_water(x, y) || on_plain(x, y)) continue;
                bool by = false;
                for (int dy = -1; dy <= 1 && !by; ++dy)
                    for (int dx = -1; dx <= 1 && !by; ++dx) by = in(x + dx, y + dy) && built[static_cast<std::size_t>(Gen::ti(x + dx, y + dy))] != 0;
                if (!by) continue;
                used(x, y) = uGarden;
                if (farmed(at(x, y)) || at(x, y) == Ground::ForestFloor) paint(x, y, Ground::Garden);
            }
        // The towns' rounds reach as far as their buildings.
        for (std::size_t k = 0; k < g.towns.size(); ++k) {
            const Town& tn = g.towns[k];
            for (int y = tn.cy - tn.extent; y <= tn.cy + tn.extent; ++y)
                for (int x = tn.cx - tn.extent; x <= tn.cx + tn.extent; ++x)
                    if (in(x, y) && town[static_cast<std::size_t>(Gen::ti(x, y))] == 0 && (x - tn.cx) * (x - tn.cx) + (y - tn.cy) * (y - tn.cy) <= tn.extent * tn.extent)
                        town[static_cast<std::size_t>(Gen::ti(x, y))] = static_cast<u8>(k + 1);
        }
        repaint_towns(built);
    }
    // Farmland a town has grown round is no longer farmed: the plan's parks are lawn with a path
    // and a few trees, the kept corridors (the railway's, the guideway's, the station grounds')
    // rough grass with a shrub here and there, other walled-in plots allotments or rough grass.
    // Their hedges, fences and walls go (stock and ploughs keep to the fields that are left).
    // Walled in: a town's building, garden or street within six tiles on three sides of four.
    int repainted = 0;
    void repaint_towns(const std::vector<char>& built) {
        std::vector<char> park(N * N, 0);
        for (const std::vector<PArea>& blocks_k : plan_blocks_of)
            for (const PArea& a : blocks_k)
                if (a.kind == kPlotPark)
                    for (int y = a.y0; y <= a.y1; ++y)
                        for (int x = a.x0; x <= a.x1; ++x)
                            if (in(x, y)) park[static_cast<std::size_t>(Gen::ti(x, y))] = 1;
        const auto kept = [&](int x, int y) {
            const std::size_t i = static_cast<std::size_t>(Gen::ti(x, y));
            return rail_t[i] != 0 || (!line_keep.empty() && line_keep[i] == 1) || throat(x, y) || used(x, y) == uStation;
        };
        const auto walled = [&](int x, int y) {
            int sides = 0;
            const int dx4[4] = {1, 0, -1, 0};
            const int dy4[4] = {0, 1, 0, -1};
            for (int e = 0; e < 4; ++e)
                for (int s = 1; s <= 6; ++s) {
                    const int qx = x + dx4[e] * s;
                    const int qy = y + dy4[e] * s;
                    if (!in(qx, qy)) break;
                    const u8 u = used(qx, qy);
                    if (built[static_cast<std::size_t>(Gen::ti(qx, qy))] != 0 || (town[static_cast<std::size_t>(Gen::ti(qx, qy))] != 0 && (u == uStreet || u == uGarden || u == uSquare))) {
                        ++sides;
                        break;
                    }
                }
            return sides >= 3;
        };
        std::vector<char> done(N * N, 0);
        for (int y = 1; y < N - 1; ++y)
            for (int x = 1; x < N - 1; ++x) {
                const std::size_t i = static_cast<std::size_t>(Gen::ti(x, y));
                if (used(x, y) != uFree && used(x, y) != uStation) continue;
                if (is_water(x, y) || on_plain(x, y) || town[i] == 0 || !(farmed(at(x, y)) || at(x, y) == Ground::Meadow) || at(x, y) == Ground::Grass) continue;
                if (!walled(x, y)) continue;
                const u32 h = hash3(x, y, 290);
                Ground gr = Ground::Meadow; // rough grass
                if (kept(x, y)) gr = Ground::Meadow;
                else if (park[i] != 0) gr = Ground::Grass;
                else if (hash3(x / 6, y / 6, 291) % 100 < 40) gr = Ground::Garden; // allotments, in patches
                const int tone = pick(x, y, 70, 16) << 4;
                set(x, y, gr, tone);
                g.w.execute(cmd::set_ground(x, y, x, y, static_cast<i32>(gr), tone));
                if (used(x, y) == uFree) used(x, y) = uGreen;
                done[i] = 1;
                ++repainted;
                (void)h;
            }
        // The hedges, fences and walls of the old fields go where the ground is no longer farmed.
        Map& m = g.w.map;
        for (u32 j = 0; j < m.objects.slot_count(); ++j) {
            if (!m.objects.alive_at(j)) continue;
            const MapObject& o = m.objects.at(j);
            if ((g.content->objects[o.type].flags & kObjEdge) == 0) continue;
            const int tx = std::min(o.x_mm / static_cast<i32>(kT), N - 1);
            const int ty = std::min(o.y_mm / static_cast<i32>(kT), N - 1);
            if (done[static_cast<std::size_t>(Gen::ti(tx, ty))] != 0) m.objects.destroy(m.objects.id_at(j));
        }
        // A path through each park the town has reached, and a shrub here and there on the corridors.
        for (const std::vector<PArea>& blocks_k : plan_blocks_of)
            for (const PArea& a : blocks_k) {
                if (a.kind != kPlotPark) continue;
                const int mx = (a.x0 + a.x1) / 2;
                const int my = (a.y0 + a.y1) / 2;
                if (!in(mx, my) || done[static_cast<std::size_t>(Gen::ti(mx, my))] == 0 || kept(mx, my)) continue;
                const bool along_x = a.x1 - a.x0 >= a.y1 - a.y0;
                for (int q = along_x ? a.x0 : a.y0; q <= (along_x ? a.x1 : a.y1); ++q) {
                    const int x = along_x ? q : mx;
                    const int y = along_x ? my : q;
                    if (in(x, y) && done[static_cast<std::size_t>(Gen::ti(x, y))] != 0 && at(x, y) == Ground::Grass) {
                        const int tone = pick(x, y, 70, 16) << 4;
                        set(x, y, Ground::Gravel, tone);
                        g.w.execute(cmd::set_ground(x, y, x, y, static_cast<i32>(Ground::Gravel), tone));
                    }
                }
            }
        static const char* const kBush[] = {"bush_a", "bush_b", "bush_c"};
        for (int y = 1; y < N - 1; ++y)
            for (int x = 1; x < N - 1; ++x) {
                if (done[static_cast<std::size_t>(Gen::ti(x, y))] == 0 || !kept(x, y) || hash3(x, y, 292) % 100 >= 12) continue;
                const i64 cx = x * kT + 1500 + static_cast<i64>(hash3(x, y, 293) % 5000);
                const i64 cy = y * kT + 1500 + static_cast<i64>(hash3(x, y, 294) % 5000);
                if (room(cx, cy, 1200)) put(kBush[hash3(x, y, 295) % 3], cx, cy, static_cast<int>(hash3(x, y, 296) & 255), 1000);
            }
    }
    void works_life() {
        static const int kPeople[] = {5, 2, 3, 3};
        for (std::size_t k = 0; k < works.size(); ++k) {
            const Works& wk = works[k];
            if (!wk.open || wk.gx < 0) continue;
            knot(wk.gx * kT + kT / 2, wk.gy * kT + kT / 2, 2600, 2600, kPeople[k % 4], (2 * wk.x + wk.w) * kT / 2, (2 * wk.y + wk.h) * kT / 2, 0, 250 + static_cast<i64>(k));
        }
    }
    void farm_life() {
        for (const auto& f : farms) {
            const i64 x = f.first * kT + kT / 2;
            const i64 y = f.second * kT + kT / 2;
            const u32 h = hash3(f.first, f.second, 160);
            cart("prop_life_cart_hay", x, y, static_cast<int>(h & 255), 2550, false);
            drop("animal_dog_a", x + 2600, y - 2200, static_cast<int>((h >> 8) & 255), 300);
            for (int n = 0; n < 5; ++n) drop("animal_hen_a", x - 2800 + static_cast<i64>(hash3(x, n, 161) % 3000), y + 1800 + static_cast<i64>(hash3(y, n, 162) % 2600), static_cast<int>(hash3(x, y + n, 163) & 255), 250);
            drop("person_woman_c", x - 2400, y - 2600, static_cast<int>((h >> 16) & 255), 400);
            drop("person_man_b", x + 1400, y + 3000, static_cast<int>((h >> 20) & 255), 400);
            drop((h >> 5) % 2 != 0 ? "person_child_b" : "person_child_a", x - 1200, y + 3200, static_cast<int>((h >> 12) & 255), 400);
            drop("person_farmhand_a", x + 3200, y - 600, static_cast<int>((h >> 3) & 255), 500);
            drop("prop_life_water_trough", x + 3000, y + 3000, 0, 900);
            drop("prop_life_woodpile", x - 3200, y + 200, 64, 1000);
            // A rick outside the yard, on the first open ground.
            for (int e = 0; e < 4; ++e) {
                const int hx = f.first + (e == 0 ? 3 : (e == 1 ? -3 : 0));
                const int hy = f.second + (e == 2 ? 3 : (e == 3 ? -3 : 0));
                if (in(hx, hy) && used(hx, hy) == uFree && !is_water(hx, hy) && drop("haystack_a", hx * kT + kT / 2, hy * kT + kT / 2, 0, 2300)) break;
            }
        }
    }
    bool in_leaf(i64 x, i64 y, int lf) const {
        if (x < 2000 || y < 2000 || x > kSpan - 2000 || y > kSpan - 2000) return false;
        const int tx = static_cast<int>(x / kT);
        const int ty = static_cast<int>(y / kT);
        return field[Gen::ti(tx, ty)] == lf + 1 && used(tx, ty) == uFree && !is_water(tx, ty) && at(tx, ty) == leaves[static_cast<std::size_t>(lf)].crop &&
               leaf_at(x, y, block_near(x, y)) == lf;
    }
    std::vector<int> stocked; // leaves that carry a herd
    void field_life() {
        for (std::size_t k = 0; k < leaves.size(); ++k) {
            const Leaf& lf = leaves[k];
            const int id = static_cast<int>(k);
            if (!in_leaf(lf.cx, lf.cy, id) || lf.size < 34000) continue;
            const u32 h = hash3(static_cast<i64>(k), 7, 164);
            const int along = blocks[static_cast<std::size_t>(lf.block)].angle + 64 + (lf.rows % 2) * 0; // roughly along the rows
            i64 dx = 0, dy = 0, rx = 0, ry = 0;
            if (g.era == 2050 && lf.crop == Ground::Meadow && on_plain(static_cast<int>(lf.cx / kT), static_cast<int>(lf.cy / kT)) && h % 2 == 0) {
                knot(lf.cx, lf.cy, 9000, 9000, 2 + static_cast<int>((h >> 8) % 4), lf.cx + 20000, lf.cy, 20, 212); // walkers in the wet meadows
            } else if (lf.crop == Ground::FieldPloughed && h % 3 == 0 && g.year < 1950) {
                if (!drop("prop_life_plough", lf.cx, lf.cy, along, 800)) continue;
                ahead(along, 2600, dx, dy);
                drop("animal_horse_a", lf.cx + dx, lf.cy + dy, along, 1200);
                ahead(along, -1400, dx, dy);
                drop("person_man_a", lf.cx + dx, lf.cy + dy, along, 400);
                ahead(along, -6500, dx, dy);
                for (int n = 0; n < 4; ++n) {
                    const i64 qx = lf.cx + dx + static_cast<i64>(hash3(lf.cx, n, 165) % 6000) - 3000;
                    const i64 qy = lf.cy + dy + static_cast<i64>(hash3(lf.cy, n, 166) % 6000) - 3000;
                    if (in_leaf(qx, qy, id)) drop("animal_rook_a", qx, qy, static_cast<int>(hash3(qx, qy, 167) & 255), 200);
                }
            } else if (lf.crop == Ground::Meadow && h % (g.year >= 1950 ? 25 : 5) == 0) {
                drop("person_mower_a", lf.cx, lf.cy, along, 500);
                ahead(along, -2400, dx, dy);
                aside(along, -2000, rx, ry);
                if (in_leaf(lf.cx + dx + rx, lf.cy + dy + ry, id)) drop("person_mower_a", lf.cx + dx + rx, lf.cy + dy + ry, along, 500);
                ahead(along, -11000, dx, dy);
                if (in_leaf(lf.cx + dx, lf.cy + dy, id)) drop("haystack_a", lf.cx + dx, lf.cy + dy, 0, 2300);
            } else if (lf.crop == Ground::FieldRoots && h % (g.year >= 1950 ? 12 : 3) == 0) {
                for (int n = 0; n < 2 + static_cast<int>((h >> 8) % 2); ++n) {
                    aside(along, n * 2300, rx, ry);
                    ahead(along, (n % 2) * 1700, dx, dy);
                    if (in_leaf(lf.cx + rx + dx, lf.cy + ry + dy, id)) drop("person_farmhand_a", lf.cx + rx + dx, lf.cy + ry + dy, along, 500);
                }
            } else if ((lf.crop == Ground::FieldCereal || lf.crop == Ground::FieldRapeseed) && h % 9 == 0) {
                drop("prop_life_scarecrow", lf.cx, lf.cy, static_cast<int>((h >> 8) & 255), 500);
            } else if (lf.stock && h % 3 == 0 && lf.size >= 44000) {
                // A herd: cows on the low ground, sheep on the high. It grazes near the hedge on
                // the side the afternoon sun does not reach, and of the sheep one in six lies there.
                const int tx = static_cast<int>(lf.cx / kT);
                const int ty = static_cast<int>(lf.cy / kT);
                const bool sheep = lo(tx, ty) > g.Wl + 9;
                i64 sx = lf.cx;
                i64 sy = lf.cy;
                while (in_leaf(sx - 1848, sy + 766, id)) { // against the light: towards the west-north-west hedge
                    sx -= 1848;
                    sy += 766;
                }
                const i64 hx = sx + 9240 > lf.cx && false ? lf.cx : (sx + lf.cx) / 2; // the herd's middle: between the shade and the field's middle
                const i64 hy = (sy + lf.cy) / 2;
                const int n = sheep ? 8 + static_cast<int>((h >> 8) % 7) : 5 + static_cast<int>((h >> 8) % 6);
                const int facing = static_cast<int>((h >> 12) & 255);
                static const char* const kCows[] = {"animal_cow_a", "animal_cow_a_brown", "animal_cow_b", "animal_cow_b_brown", "animal_cow_c", "animal_cow_c_brown"};
                int made = 0;
                int lying = 0;
                for (int tries = 0; tries < n * 14 && made < n; ++tries) {
                    const bool lie = sheep && lying < (n + 3) / 6 && made >= lying * 5;
                    const i64 spread = lie ? 2600 : std::min<i64>(lf.size / 3, 14000);
                    const i64 qx = (lie ? sx + 1700 : hx) + (static_cast<i64>(hash3(lf.cx + tries, lf.cy, 168) % 2001) - 1000) * spread / 1000;
                    const i64 qy = (lie ? sy - 700 : hy) + (static_cast<i64>(hash3(lf.cx, lf.cy + tries, 169) % 2001) - 1000) * spread / 1000;
                    if (!in_leaf(qx, qy, id)) continue;
                    const u32 hh = hash3(qx, qy, 170);
                    const char* an = sheep ? (lie ? "animal_sheep_c" : (hh % 2 != 0 ? "animal_sheep_a" : "animal_sheep_b")) : kCows[hh % 6];
                    if (!drop(an, qx, qy, facing + static_cast<int>((hh >> 8) % 60) - 30, 1100)) continue;
                    ++made;
                    if (lie) ++lying;
                }
                if (made > 0) stocked.push_back(id);
                if (made > 0 && (h >> 20) % 2 == 0) {
                    if (drop(sheep ? "person_man_c" : "person_man_b", hx + 5200, hy - 4200, facing + 128, 400) && sheep) drop("animal_dog_a", hx + 6400, hy - 3600, facing + 150, 300);
                }
                if (made > 0 && !sheep) drop("prop_life_water_trough", hx - 4000, hy + 4600, facing, 900);
            }
        }
    }
    void water_life() {
        // Reeds at the edge of slack water, lilies and ducks on the pond, boats by the town's bank.
        for (int cy = 1; cy < N; ++cy)
            for (int cx = 1; cx < N; ++cx) {
                if (g.wet[Gen::ci(cx, cy)] != 1) continue;
                const bool fast = cx >= g.xw - 1 && cx <= g.xw + 12; // the weir, its fall and the narrows below it
                const bool pond = cx > g.xw - 15 && cx < g.xw - 1;
                bool edge = false;
                for (int e = 0; e < 4; ++e) edge = edge || g.wet[Gen::ci(cx + (e == 0) - (e == 1), cy + (e == 2) - (e == 3))] == 0;
                const i64 x = cx * kT;
                const i64 y = cy * kT;
                const u32 h = hash3(cx, cy, 171);
                if (fast || cx == ford_x || cx == ford_x + 1) continue;
                if (edge && vnoise(x, y, 160000, 172) > -100 && sparse(cx, cy, 173, 380)) {
                    for (int n = 0; n < 2 + static_cast<int>(h % 3); ++n) {
                        const i64 qx = x + static_cast<i64>(hash3(cx + n, cy, 174) % 2400) - 1200;
                        const i64 qy = y + static_cast<i64>(hash3(cx, cy + n, 175) % 2400) - 1200;
                        if (room(qx, qy, 500)) put("reeds_clump_a", qx, qy, static_cast<int>(hash3(qx, qy, 176) & 255), 500);
                    }
                } else if (pond && !edge && sparse(cx, cy, 177, 260)) {
                    put("lily_pads_a", x + (h % 3000) - 1500, y + ((h >> 12) % 3000) - 1500, static_cast<int>((h >> 4) & 255), 800);
                } else if (!edge && sparse(cx, cy, 178, pond ? 180 : 14)) {
                    for (int n = 0; n < 4; ++n) {
                        const i64 qx = x + static_cast<i64>(hash3(cx + n, cy, 179) % 3600) - 1800;
                        const i64 qy = y + static_cast<i64>(hash3(cx, cy + n, 180) % 3600) - 1800;
                        if (room(qx, qy, 400)) put("animal_duck_a", qx, qy, static_cast<int>(hash3(qx, qy, 181) & 255), 300);
                    }
                }
            }
        const i64 jx = (g.xw - 5) * kT;
        const i64 jy = (g.yrow - 2) * kT - 1500;
        put("prop_life_jetty", jx, jy, 128, 1000);
        put("prop_life_rowboat", jx + 2700, jy + 1900, 0, 1200);
        put("prop_life_rowboat", jx - 3100, jy + 2500, 64, 1200);
        put("prop_life_punt", (g.xw - 8) * kT + 900, g.yrow * kT + 1200, 24, 2200);
        // The ford's stepping stones: the two flat-topped stones in turn, a stride apart.
        if (ford_built) {
            int n = 0;
            for (int y = 0; y < N; ++y) {
                if (used(ford_x, y) != uFord) continue;
                for (i64 q = y * kT + 400; q < (y + 1) * kT - 300; q += 1450, ++n)
                    put(n % 2 != 0 ? "rock_a2" : "rock_a", ford_x * kT + 750 + static_cast<i64>(hash3(q, 0, 182) % 400) - 200, q + static_cast<i64>(hash3(q, 1, 182) % 160), static_cast<int>(hash3(q, 2, 182) & 255), 650);
            }
        }
    }
    void stones() {
        // Where the rock comes through: on steep rough ground far from any road, a great boulder
        // or the low outcrop, a boulder beside it and a low stone. No two neighbours the same.
        std::vector<std::pair<int, int>> made;
        for (int tries = 0; tries < 4000 && made.size() < 10; ++tries) {
            const int x = 6 + pick(tries, 0, 183, N - 12);
            const int y = 6 + pick(tries, 1, 183, N - 12);
            if (hi(x, y) - lo(x, y) < 2 || lo(x, y) < g.Wl + 10 || is_water(x, y) || (used(x, y) != uFree && used(x, y) != uWood) || town[Gen::ti(x, y)] != 0) continue;
            if (at(x, y) != Ground::Grass && at(x, y) != Ground::Pasture && at(x, y) != Ground::ForestFloor) continue;
            bool near = false;
            for (const auto& m : made) near = near || std::abs(m.first - x) + std::abs(m.second - y) < 30;
            for (int dy = -4; dy <= 4 && !near; ++dy)
                for (int dx = -4; dx <= 4 && !near; ++dx) near = in(x + dx, y + dy) && (used(x + dx, y + dy) == uLane || used(x + dx, y + dy) == uStreet || used(x + dx, y + dy) == uBuilt);
            if (near) continue;
            static const char* const kStone[3][3] = {{"rock_a", "rock_a2", "rock_a3"}, {"rock_b", "rock_b2", "rock_b3"}, {"rock_c", "rock_c2", "rock_c3"}};
            const u32 h = hash3(x, y, 184);
            const i64 px = x * kT + kT / 2;
            const i64 py = y * kT + kT / 2;
            if (!room(px, py, 2000) || !put(kStone[2][h % 3], px, py, static_cast<int>((h >> 4) & 255), 1950)) continue;
            const int turn = static_cast<int>((h >> 12) & 255);
            i64 dx = 0, dy = 0;
            ahead(turn, 4100, dx, dy);
            if (!wet_at(px + dx, py + dy) && room(px + dx, py + dy, 1300)) put(kStone[1][(h >> 20) % 3], px + dx, py + dy, static_cast<int>((h >> 6) & 255), 1250);
            ahead(turn + 96, 3300, dx, dy);
            if (!wet_at(px + dx, py + dy) && room(px + dx, py + dy, 700)) put(kStone[0][(h >> 24) % 3], px + dx, py + dy, static_cast<int>((h >> 9) & 255), 650);
            made.push_back({x, y});
        }
    }


    // -- The proof: a railway can be built from each place's station ground to each other's, by
    // the game's own formation rules (docs/core/api.md 14.2): a level per tile; one level up or
    // down per straight tile; at most 3 m of bank and 6 m of cutting at any corner; where the
    // ground is further below, a level bridge with two straight level tiles at each end; where
    // it is further above, a level tunnel. Tiles in a row or column; a turn takes a level tile
    // and is never followed by a turn of the same hand. Nothing is built on a house, a garden,
    // a yard or the square; a lane is crossed on the level. Cheapest by the game's prices.
    struct Rail {
        bool ok = false;
        int tiles = 0, bridges = 0, bridge_tiles = 0, river = 0, tunnels = 0, tunnel_tiles = 0, fill = 0, cut = 0, climb = 0;
        std::vector<int> path; // the tiles it runs over, under or across
        i64 cost = 0;
    };
    bool rail_ground(int x, int y) const {
        if (!in(x, y) || is_water(x, y)) return false;
        const u8 u = used(x, y);
        return u == uFree || u == uLane || u == uStreet || u == uStation || u == uWood || u == uFord || u == uBar || u == uBack;
    }
    // Earthworks of a formation with the low side at `l0` and the high side `l1` along (dx, dy); -1 if out of reach.
    int earth(int x, int y, int l0, int l1, int dx, int dy, int* fill = nullptr, int* cut = nullptr) const {
        int sum = 0;
        for (int k = 0; k < 4; ++k) {
            const int cx = x + (k & 1);
            const int cy = y + (k >> 1);
            const bool far = dx != 0 ? (dx > 0 ? (k & 1) != 0 : (k & 1) == 0) : (dy > 0 ? (k >> 1) != 0 : (k >> 1) == 0);
            const int d = (far ? l1 : l0) - level(cx, cy);
            if (d > 3 || d < -6) return -1;
            sum += std::abs(d);
            if (fill != nullptr) *fill = std::max(*fill, d);
            if (cut != nullptr) *cut = std::max(*cut, -d);
        }
        return sum;
    }
    bool flat_ok(int x, int y, int l) const {
        if (!rail_ground(x, y)) return false;
        const u8 u = used(x, y);
        if ((u == uLane || u == uStreet || u == uFord || u == uBack) && !(lo(x, y) == l && hi(x, y) == l)) return false; // a level crossing
        return earth(x, y, l, l, 1, 0) >= 0;
    }
    bool deck_ok(int x, int y, int l) const {
        if (!in(x, y)) return false;
        const u8 u = used(x, y);
        if (u == uBuilt || u == uGarden || u == uYard || u == uSquare || u == uChurchyard || u == uWorks) return false;
        if (is_water(x, y)) return l >= water[Gen::ti(x, y)] + 2 && l - lo(x, y) <= 40;
        if ((u == uLane || u == uStreet) && l - hi(x, y) < 6) return false;
        return l - hi(x, y) >= 0 && l - lo(x, y) > 3 && l - lo(x, y) <= 40;
    }
    bool bore_ok(int x, int y, int l) const { return in(x, y) && !is_water(x, y) && lo(x, y) - l >= 3 && used(x, y) != uBuilt; }
    Rail rail(const Strip& a, int la, const Strip& b, int lb) const {
        // A state: just entered tile (x, y) at level l, moving in direction d, having turned (0 no, 1 left, 2 right) in the tile before.
        const auto key = [](int x, int y, int l, int d, int turned) { return static_cast<u32>((((y * N + x) * 64 + l) * 4 + d) * 3 + turned); };
        struct Seen {
            i64 cost;
            u32 from;
            u8 kind; // 0 track, 1 bridge, 2 tunnel
        };
        std::unordered_map<u32, Seen> seen;
        seen.reserve(1 << 20);
        std::vector<std::pair<i64, u32>> heap;
        const int gx = (b.x0 + b.x1) / 2;
        const int gy = (b.y0 + b.y1) / 2;
        const auto guess = [&](int x, int y) { return static_cast<i64>(std::max(0, std::abs(x - gx) + std::abs(y - gy) - 8)) * (S >= 4 ? 160 : 100); }; // (the 8 km county leans to its goal: a line, not the cheapest)
        const int dxs[4] = {1, 0, -1, 0};
        const int dys[4] = {0, 1, 0, -1};
        const auto offer = [&](u32 k, i64 c, u32 from, u8 kind, int x, int y) {
            const auto it = seen.find(k);
            if (it != seen.end() && it->second.cost <= c) return;
            seen[k] = {c, from, kind};
            heap.push_back({-(c + guess(x, y)), k});
            std::push_heap(heap.begin(), heap.end());
        };
        const int amid_x = (a.x0 + a.x1) / 2;
        const int amid_y = (a.y0 + a.y1) / 2;
        for (const int d : {a.ns ? 1 : 0, a.ns ? 3 : 2}) offer(key(amid_x, amid_y, la, d, 0), 0, 0xFFFFFFFFu, 0, amid_x, amid_y);
        Rail out;
        u32 end = 0xFFFFFFFFu;
        int spent = 0;
        while (!heap.empty() && spent < 3000000 * S * S) {
            std::pop_heap(heap.begin(), heap.end());
            const u32 k = heap.back().second;
            heap.pop_back();
            const i64 c = seen[k].cost;
            const int turned = static_cast<int>(k % 3);
            const int d = static_cast<int>((k / 3) % 4);
            const int l = static_cast<int>((k / 12) % 64);
            const int x = static_cast<int>((k / 768) % N);
            const int y = static_cast<int>((k / 768) / N);
            ++spent;
            if (x >= b.x0 && x <= b.x1 && y >= b.y0 && y <= b.y1 && l == lb && (b.ns ? d % 2 == 1 : d % 2 == 0)) {
                end = k;
                break;
            }
            if (!rail_ground(x, y)) continue;
            // Level: straight on, or a turn (not twice the same way).
            if (flat_ok(x, y, l) && crossing_ok(x, y, d)) {
                const int e0 = earth(x, y, l, l, 1, 0);
                for (int turn = 0; turn < 3; ++turn) {
                    if (turn != 0 && (turn == turned || is_road(x, y))) continue;
                    const int nd = (d + (turn == 1 ? 1 : (turn == 2 ? 3 : 0))) % 4;
                    const int nx = x + dxs[nd];
                    const int ny = y + dys[nd];
                    if (!in(nx, ny)) continue;
                    offer(key(nx, ny, l, nd, turn), c + 100 + 40 * e0 + (turn != 0 ? 30 : 0), k, 0, nx, ny);
                }
                // A bridge ahead: two level straight tiles (this one and the next), the deck, two more.
                const int x1 = x + dxs[d];
                const int y1 = y + dys[d];
                if (in(x1, y1) && flat_ok(x1, y1, l) && crossing_ok(x1, y1, d)) {
                    i64 bc = 100 + 40 * e0 + 100 + 40 * earth(x1, y1, l, l, 1, 0);
                    for (int n = 1; n <= 40; ++n) {
                        const int bx = x1 + dxs[d] * n;
                        const int by = y1 + dys[d] * n;
                        if (!deck_ok(bx, by, l)) break;
                        bc += (800 + 70 * (l - lo(bx, by))) * (is_water(bx, by) ? 3 : 2) / 2;
                        const int ex = bx + dxs[d];
                        const int ey = by + dys[d];
                        const int fx = ex + dxs[d];
                        const int fy = ey + dys[d];
                        if (in(fx + dxs[d], fy + dys[d]) && flat_ok(ex, ey, l) && flat_ok(fx, fy, l) && crossing_ok(ex, ey, d) && crossing_ok(fx, fy, d))
                            offer(key(fx + dxs[d], fy + dys[d], l, d, 0), c + bc + 200 + 40 * (earth(ex, ey, l, l, 1, 0) + earth(fx, fy, l, l, 1, 0)), k, 1, fx + dxs[d], fy + dys[d]);
                    }
                }
                // A tunnel ahead: from this tile, a cutting, straight into the hill and out at the same level.
                i64 tc = 100 + 40 * e0 + 3000;
                for (int n = 1; n <= 80; ++n) {
                    const int bx = x + dxs[d] * n;
                    const int by = y + dys[d] * n;
                    if (!bore_ok(bx, by, l)) break;
                    tc += 900;
                    const int ex = bx + dxs[d];
                    const int ey = by + dys[d];
                    if (in(ex, ey) && n >= 2 && flat_ok(ex, ey, l) && crossing_ok(ex, ey, d)) offer(key(ex, ey, l, d, 0), c + tc, k, 2, ex, ey);
                }
            }
            // A gradient: one level up or down along a straight tile (never across a lane).
            if (!is_road(x, y) && used(x, y) != uFord) {
                for (const int up : {1, -1}) {
                    const int e1 = earth(x, y, up > 0 ? l : l, l + up, dxs[d], dys[d]);
                    const int nx = x + dxs[d];
                    const int ny = y + dys[d];
                    if (e1 < 0 || !in(nx, ny) || l + up < 1 || l + up > 62) continue;
                    offer(key(nx, ny, l + up, d, 0), c + 100 + 40 * e1 + 60, k, 0, nx, ny);
                }
            }
        }
        if (end == 0xFFFFFFFFu) return out;
        out.ok = true;
        out.cost = seen[end].cost;
        for (u32 k = end; seen[k].from != 0xFFFFFFFFu; k = seen[k].from) {
            const u32 f = seen[k].from;
            const int l = static_cast<int>((k / 12) % 64);
            const int x = static_cast<int>((k / 768) % N);
            const int y = static_cast<int>((k / 768) / N);
            const int fl = static_cast<int>((f / 12) % 64);
            const int fx = static_cast<int>((f / 768) % N);
            const int fy = static_cast<int>((f / 768) / N);
            const int span = std::abs(x - fx) + std::abs(y - fy);
            out.tiles += span;
            out.climb += std::abs(l - fl);
            for (int n = 0; n <= span; ++n) out.path.push_back(Gen::ti(fx + ((x > fx) - (x < fx)) * n, fy + ((y > fy) - (y < fy)) * n));
            if (seen[k].kind == 1) {
                ++out.bridges;
                out.bridge_tiles += span - 4;
                const int sx = (x > fx) - (x < fx);
                const int sy = (y > fy) - (y < fy);
                bool over_river = false;
                for (int n = 0; n < span; ++n) over_river = over_river || is_water(fx + sx * n, fy + sy * n);
                if (over_river) ++out.river;
            } else if (seen[k].kind == 2) {
                ++out.tunnels;
                out.tunnel_tiles += span - 1;
            } else {
                earth(fx, fy, std::min(l, fl), std::max(l, fl), l >= fl ? x - fx : fx - x, l >= fl ? y - fy : fy - y, &out.fill, &out.cut);
            }
        }
        return out;
    }

    // -- The checks. Each is a rule of the place; a county that breaks one is not written.
    std::vector<Rail> proofs;
    std::vector<std::pair<int, int>> proof_pairs;
    std::vector<Rail> freight; // the industry chains: coal, grain, flour
    void verify() {
        const Map& m = g.w.map;
        // Water: every water tile has a wet corner; neighbours differ by a level at most (the weir);
        // every tile that touches a corner lower than a neighbouring water's level is water too.
        for (int y = 0; y < N; ++y)
            for (int x = 0; x < N; ++x) {
                const bool wet_tile = is_water(x, y);
                const int wl = wet_tile ? water[Gen::ti(x, y)] : 0;
                if (wet_tile && lo(x, y) >= wl) g.fail("a water tile has no wet corner");
                for (int e = 0; e < 4; ++e) {
                    const int nx = x + (e == 0) - (e == 1);
                    const int ny = y + (e == 2) - (e == 3);
                    if (!in(nx, ny) || !is_water(nx, ny)) continue;
                    if (wet_tile && std::abs(water[Gen::ti(nx, ny)] - wl) > 1) g.fail("two waters meet more than a level apart");
                }
                if (!wet_tile)
                    for (int dy = -1; dy <= 1; ++dy)
                        for (int dx = -1; dx <= 1; ++dx)
                            if (in(x + dx, y + dy) && is_water(x + dx, y + dy)) {
                                // the corners the two tiles share
                                for (int cy = std::max(y, y + dy); cy <= std::min(y, y + dy) + 1; ++cy)
                                    for (int cx = std::max(x, x + dx); cx <= std::min(x, x + dx) + 1; ++cx)
                                        if (level(cx, cy) < water[Gen::ti(x + dx, y + dy)]) g.fail("dry land lies below the water beside it");
                            }
            }
        // The stone bridge: its lane three metres over the water at both ends, water under its crown.
        if (level(g.xb, g.yrow - 1) - g.Wl < 3 || level(g.xb, g.yrow + 1) - g.Wl < 3 || !is_water(g.xb, g.yrow - 1) || !is_water(g.xb, g.yrow)) g.fail("the stone bridge does not fit its site");
        for (const int row : {g.yrow - 2, g.yrow + 1})
            if (used(g.xb, row) != uStreet && used(g.xb, row) != uLane) {
                std::fprintf(stderr, "county: at the bridge, tile (%d, %d) is use %d, water %d\n", g.xb, row, static_cast<int>(used(g.xb, row)), is_water(g.xb, row) ? 1 : 0);
                g.fail("no road leads to the stone bridge");
            }
        // Places: about the people asked for, 600 to 900 m apart.
        for (std::size_t a = 0; a < g.towns.size(); ++a) {
            const Town& ta = g.towns[a];
            if (ta.people * 100 < ta.want * 93 || ta.people * 100 > ta.want * 112) g.fail("a settlement's people are not the number asked for"); // (as built, before the years run on)
            for (std::size_t b = a + 1; b < g.towns.size(); ++b) {
                const i64 d = dist((ta.cx - g.towns[b].cx) * kT, (ta.cy - g.towns[b].cy) * kT);
                if (S == 1 && (d < 600000 || d > 900000)) g.fail("two settlements are not 600 to 900 m apart");
                if (S == 2 && (d < 80 * kT || (ta.market && (d < 110 * kT || d > 200 * kT)))) g.fail("the places are not spread over the county");
                if (S >= 4 && (d < 80 * kT || (ta.rank == 0 && d < (g.towns[b].rank == 1 ? 300 : 110) * kT))) g.fail("the places are not spread over the county");
            }
        }
        // Everything that stands: where it may, and people where they can be walked to.
        std::vector<char> reach(N * N, 0);
        std::vector<int> todo;
        for (int i = 0; i < N * N; ++i)
            if (use[i] == uLane || use[i] == uStreet || use[i] == uSquare || use[i] == uFord) {
                reach[i] = 1;
                todo.push_back(i);
            }
        while (!todo.empty()) {
            const int i = todo.back();
            todo.pop_back();
            for (int e = 0; e < 4; ++e) {
                const int nx = i % N + (e == 0) - (e == 1);
                const int ny = i / N + (e == 2) - (e == 3);
                if (!in(nx, ny) || reach[Gen::ti(nx, ny)] != 0 || is_water(nx, ny) || used(nx, ny) == uBuilt) continue;
                reach[Gen::ti(nx, ny)] = 1;
                todo.push_back(Gen::ti(nx, ny));
            }
        }
        int people = 0;
        int animals = 0;
        int total = 0;
        for (u32 i = 0; i < m.objects.slot_count(); ++i) {
            if (!m.objects.alive_at(i)) continue;
            const MapObject& o = m.objects.at(i);
            const ObjectType& type = g.content->objects[o.type];
            const int tx = std::min(o.x_mm / static_cast<i32>(kT), N - 1);
            const int ty = std::min(o.y_mm / static_cast<i32>(kT), N - 1);
            ++total;
            const bool person = type.id.rfind("person_", 0) == 0;
            const bool animal = type.id.rfind("animal_", 0) == 0;
            people += person ? 1 : 0;
            animals += animal ? 1 : 0;
            if ((type.flags & (kObjBlocks | kObjEdge)) == 0 && used(tx, ty) == uBuilt) g.fail("something stands inside a building's tile");
            if (used(tx, ty) == uStation) g.fail("something stands on the station ground");
            if (person && reach[Gen::ti(tx, ty)] == 0) g.fail("a figure stands where nobody can walk to");
            if (type.id.rfind("rock_", 0) == 0 && is_water(tx, ty)) g.fail("a stone stands in the water");
            if ((type.id.find("cow") != std::string::npos || type.id.find("sheep") != std::string::npos) && at(tx, ty) != Ground::Pasture) g.fail("stock stands off its pasture");
            // Nothing in the weir's fall but the weir.
            if (type.id.rfind("weir", 0) != 0 && tx >= g.xw - 1 && tx <= g.xw + 1 && ty >= g.yrow - 3 && ty <= g.yrow + 2 && is_water(tx, ty)) g.fail("something stands in the weir's fall");
        }
        if (total > (g.year > 1905 ? 60000 : 46000) * S * S * g.density / 1000 + 4000) g.fail("more objects than the engine's budget");
        if (people < (g.year >= 1950 ? 900 : 480) * static_cast<int>(g.towns.size()) / 3) g.fail("too few people about");
        if (!guide_t.empty())
            for (const House& h : houses)
                for (int yy = h.y; yy < h.y + h.h; ++yy)
                    for (int xx = h.x; xx < h.x + h.w; ++xx)
                        if (guide_t[Gen::ti(xx, yy)] == 1) {
                            g.fail("a building stands under the guideway");
                        }
        // Industries: all there (in 2050 not the colliery), none under the guideway, each chain's ends
        // 60 to 140 tiles apart, flour taken at the market town's station ground.
        if (works.size() != 4) g.fail("the industries are not all there");
        if (static_cast<int>(g.w.industries.live_count()) != (g.year >= 1990 ? 3 : 4) + new_works) g.fail("the core has not the industries asked for");
        if (works.size() == 4) {
            const int lo = S <= 2 ? 60 : 30 * S; // (the 8 km county: 120 to 560)
            const int hi = S <= 2 ? 140 : 140 * S;
            if (manh(works[0], works[1]) < lo || manh(works[0], works[1]) > hi || manh(works[2], works[3]) < lo || manh(works[2], works[3]) > hi) g.fail("an industry chain is not as long as its county asks");
            if (flour_points(strips[0]) < 100) g.fail("the market town does not take flour at its station ground");
            for (const Works& wk : works)
                for (int y = wk.y; y < wk.y + wk.h && !guide_t.empty() && wk.open; ++y)
                    for (int x = wk.x; x < wk.x + wk.w; ++x)
                        if (guide_t[Gen::ti(x, y)] != 0) g.fail("an industry stands under the guideway");
            for (const Rail& r : freight)
                if (!r.ok) g.fail("no railway between an industry chain's ends");
        }
        for (const Rail& r : proofs)
            if (!r.ok) g.fail("no railway can be built between two of the places");
        (void)animals;
    }
    // The railway that could be built, proved on the county as it stands in 1905 (before the
    // towns' plans): between every two places on the quick county; on the decades county from
    // the town to every village and from every village to its nearest. Its routes, and the
    // freight lines', are kept as corridors: no planned street or block on them, and nothing
    // built there by a town in any year, so a game started later can still lay its lines.
    std::vector<char> rail_t = std::vector<char>(N * N, 0);
    std::vector<char> line_keep; // the 2050 guideway's corridor (1) and its sides (2), as the plans keep it
    void prove_places() {
        std::vector<std::pair<std::size_t, std::size_t>> tree_pairs;
        if (S >= 4) { // the shortest tree that joins every place (Prim's), and the city to each market town
            std::vector<char> joined(g.towns.size(), 0);
            joined[0] = 1;
            for (std::size_t n = 1; n < g.towns.size(); ++n) {
                std::size_t ba = 0, bb = 0;
                i64 bd = static_cast<i64>(1) << 40;
                for (std::size_t a = 0; a < g.towns.size(); ++a)
                    for (std::size_t b = 0; b < g.towns.size() && joined[a] != 0; ++b) {
                        if (joined[b] != 0) continue;
                        const i64 d = dist(g.towns[a].cx - g.towns[b].cx, g.towns[a].cy - g.towns[b].cy);
                        if (d < bd) bd = d, ba = a, bb = b;
                    }
                joined[bb] = 1;
                tree_pairs.push_back({std::min(ba, bb), std::max(ba, bb)});
            }
            for (std::size_t k = 1; k < g.towns.size(); ++k)
                if (g.towns[k].rank == 1) tree_pairs.push_back({0, k});
        }
        for (std::size_t a = 0; a < strips.size(); ++a)
            for (std::size_t b = a + 1; b < strips.size(); ++b) {
                if (S >= 4) {
                    bool want = false;
                    for (const auto& pr : tree_pairs) want = want || (pr.first == a && pr.second == b);
                    if (!want) continue;
                } else if (S > 1 && a > 0) {
                    std::size_t near_a = 0, near_b = 0;
                    for (std::size_t q = 1; q < g.towns.size(); ++q) {
                        if (q != a && (near_a == 0 || dist(g.towns[q].cx - g.towns[a].cx, g.towns[q].cy - g.towns[a].cy) < dist(g.towns[near_a].cx - g.towns[a].cx, g.towns[near_a].cy - g.towns[a].cy))) near_a = q;
                        if (q != b && (near_b == 0 || dist(g.towns[q].cx - g.towns[b].cx, g.towns[q].cy - g.towns[b].cy) < dist(g.towns[near_b].cx - g.towns[b].cx, g.towns[near_b].cy - g.towns[b].cy))) near_b = q;
                    }
                    if (near_a != b && near_b != a) continue;
                }
                const Rail r = rail(strips[a], g.towns[a].level, strips[b], g.towns[b].level);
                proofs.push_back(r);
                proof_pairs.push_back({static_cast<int>(a), static_cast<int>(b)});
            }
        for (const Rail& r : proofs)
            for (const int i : r.path) rail_t[static_cast<std::size_t>(i)] = 1;
        for (const Rail& r : freight)
            for (const int i : r.path) rail_t[static_cast<std::size_t>(i)] = 1;
    }

    void build_towns() {
        towns_in_core = true;
        town_ids.clear();
        for (const Town& tn : g.towns) {
            const CmdResult res = g.w.execute(cmd::create_town(tn.cx, tn.cy, tn.name));
            if (!res.ok()) towns_in_core = false; // (the core's towns are not in yet: the houses stand all the same)
            town_ids.push_back(res.id);
        }
        for (const House& h : houses) {
            const i64 x = (h.x * 2 + h.w) * kT / 2;
            const i64 y = (h.y * 2 + h.h) * kT / 2;
            if (!put(h.id, x, y, h.rot * 64, 3000)) {
                std::fprintf(stderr, "county %llu: could not stand %s at tile (%d, %d)\n", static_cast<unsigned long long>(g.seed), h.id, h.x, h.y);
                ++g.failures;
            }
        }
        place_works();
        place_new_chains();
        // The stone bridge and the weir: four modules across the tail water and a bank end either side.
        put("bridge_road_stone_a", g.xb * kT + kT / 2, g.yrow * kT, 0, 4000);
        for (int k = -2; k <= 1; ++k) put("weir_a", g.xw * kT - 100, (g.yrow + k) * kT + kT / 2, 64, 0);
        put("weir_end_a", g.xw * kT - 100, (g.yrow + 2) * kT + kT / 2, 64, 0);
        put("weir_end_a_m", g.xw * kT - 100, (g.yrow - 3) * kT + kT / 2, 64, 0);
    }

    // -- Hedges, fences and walls: along every field boundary, as straight lines across country.
    static int edge_steps(i64 dx, i64 dy) { // the rotation (0..127) at which an edge object runs along (dx, dy)
        int best = 0;
        i64 most = -1;
        for (int s = 0; s < 128; ++s) {
            const i64 dot = std::abs(dx * icos(s) + dy * isin(s));
            if (dot > most) {
                most = dot;
                best = s;
            }
        }
        return best;
    }
    // other < 0: a boundary inside `block`. Else the bound between `block` and `other`.
    void boundary(i64 ax, i64 ay, i64 bx, i64 by, int block, int other, int steps, u32 key) {
        const i64 len = dist(bx - ax, by - ay);
        const int pieces = static_cast<int>(len / kT);
        if (pieces < 1) return;
        // One kind for the whole boundary.
        const int kh = static_cast<int>(mix64(key * 7919ull + 13) % 100);
        if (S >= 4 && static_cast<int>(mix64(key * 104729ull + 7) % 100) < 40) return; // an open field edge: no hedge
        const i64 mx = (ax + bx) / 2;
        const i64 my = (ay + by) / 2;
        const int mtx = static_cast<int>(std::clamp<i64>(mx / kT, 0, N - 1));
        const int mty = static_cast<int>(std::clamp<i64>(my / kT, 0, N - 1));
        const bool high = lo(mtx, mty) > g.Wl + 15;
        const char* kind = high ? (kh < 70 ? "prop_village_wall_stone_8m" : "hedge_8m_a") : (kh < 66 ? "hedge_8m_a" : (kh < 84 ? "hedge_8m_b" : (kh < 93 ? "prop_rail_fence_8m" : "prop_village_wall_stone_8m")));
        const bool hedge = std::strncmp(kind, "hedge", 5) == 0;
        const i64 nx = -(by - ay) * 3600 / len; // 3.6 m to either side
        const i64 ny = (bx - ax) * 3600 / len;
        for (int k = 0; k < pieces; ++k) {
            const i64 px = ax + (bx - ax) * (2 * k + 1) / (2 * pieces);
            const i64 py = ay + (by - ay) * (2 * k + 1) / (2 * pieces);
            if (px < 4500 || py < 4500 || px > kSpan - 4500 || py > kSpan - 4500) continue;
            if (other < 0) {
                if (block_near(px, py) != block) continue;
            } else {
                const int one = block_near(px + nx, py + ny);
                const int two = block_near(px - nx, py - ny);
                if (!((one == block && two == other) || (one == other && two == block))) continue;
            }
            bool open = true;
            for (const i64 s : {static_cast<i64>(-1), static_cast<i64>(0), static_cast<i64>(1)}) {
                const i64 qx = std::clamp<i64>(px + nx * s, 0, kSpan - 1);
                const i64 qy = std::clamp<i64>(py + ny * s, 0, kSpan - 1);
                const int qtx = static_cast<int>(qx / kT);
                const int qty = static_cast<int>(qy / kT);
                const u8 u = used(qtx, qty);
                open = open && !is_water(qtx, qty) && (u == uFree) && farmed(at(qtx, qty));
            }
            // The two ends as well: nothing lies across a lane, a yard or the water.
            for (const i64 s : {static_cast<i64>(-1), static_cast<i64>(1)}) {
                const i64 qx = std::clamp<i64>(px + (bx - ax) * 3900 / len * s, 0, kSpan - 1);
                const i64 qy = std::clamp<i64>(py + (by - ay) * 3900 / len * s, 0, kSpan - 1);
                open = open && use_at(qx, qy) == uFree && !wet_at(qx, qy);
            }
            if (!open) continue;
            const int gap = static_cast<int>(hash3(px, py, 100) % 100);
            if (gap < 6) continue; // a gap: the hedge has died here, or a cart goes through
            const char* id = kind;
            if (gap < 10 && hedge) id = "hedge_gap_8m";
            else if (gap < 10 && std::strcmp(kind, "prop_village_wall_stone_8m") == 0) id = "prop_village_gate";
            put(id, px, py, (steps & 127) + (hash3(px, py, 101) % 2 != 0 ? 128 : 0), 0);
            if (hedge) hedge_at.push_back({px, py});
        }
    }
    std::vector<std::pair<i64, i64>> hedge_at;
    void boundaries() {
        for (std::size_t k = 0; k < blocks.size(); ++k) {
            const Block& bl = blocks[k];
            const i64 bx = bl.sx * kT;
            const i64 by = bl.sy * kT;
            const auto world = [&](i64 u, i64 v, i64& wx, i64& wy) {
                wx = bx + (u * icos(bl.angle) - v * isin(bl.angle)) / 16384;
                wy = by + (u * isin(bl.angle) + v * icos(bl.angle)) / 16384;
            };
            // Every split of the block's field tree is a boundary.
            std::vector<int> todo = {bl.root};
            while (!todo.empty()) {
                const Node nd = nodes[static_cast<std::size_t>(todo.back())];
                todo.pop_back();
                if (nd.axis < 0) continue;
                i64 ax = 0, ay = 0, ex = 0, ey = 0;
                if (nd.axis == 0) {
                    world(nd.pos, nd.v0, ax, ay);
                    world(nd.pos, nd.v1, ex, ey);
                } else {
                    world(nd.u0, nd.pos, ax, ay);
                    world(nd.u1, nd.pos, ex, ey);
                }
                boundary(ax, ay, ex, ey, static_cast<int>(k), -1, bl.angle + (nd.axis == 0 ? 64 : 0), hash3(nd.pos, nd.u0 + nd.v0 * 3, 102 + static_cast<i64>(k)));
                todo.push_back(nd.a);
                todo.push_back(nd.b);
            }
            // And the bound with every other block: the line halfway between the two middles.
            for (std::size_t j = k + 1; j < blocks.size(); ++j) {
                const i64 ox = blocks[j].sx * kT;
                const i64 oy = blocks[j].sy * kT;
                const i64 span = dist(ox - bx, oy - by);
                if (span > 130 * kT) continue;
                const i64 mx = (bx + ox) / 2;
                const i64 my = (by + oy) / 2;
                const i64 tx = -(oy - by) * 100 * kT / span; // along the bound, 800 m either way
                const i64 ty = (ox - bx) * 100 * kT / span;
                boundary(mx - tx, my - ty, mx + tx, my + ty, static_cast<int>(k), static_cast<int>(j), edge_steps(tx, ty), hash3(static_cast<i64>(k), static_cast<i64>(j), 103));
            }
        }
    }

    // -- Trees: the woods, the river's belt, hedgerow trees, gardens, parkland, an avenue.
    bool tree(const char* id, i64 x, i64 y, i64 gap) {
        const int tx = static_cast<int>(std::clamp<i64>(x / kT, 0, N - 1));
        const int ty = static_cast<int>(std::clamp<i64>(y / kT, 0, N - 1));
        if (!guide_t.empty() && guide_t[Gen::ti(tx, ty)] != 0) return false; // nothing tall under the guideway
        for (int ny = std::max(0, ty - 1); ny <= std::min(N - 1, ty + 1); ++ny)
            for (int nx = std::max(0, tx - 1); nx <= std::min(N - 1, tx + 1); ++nx)
                for (const Dot& d : dots[Gen::ti(nx, ny)])
                    if (dist(d.x - x, d.y - y) < (d.tree != 0 ? gap : d.r + 700)) return false;
        return put(id, x, y, static_cast<int>(hash3(x, y, 105) & 255), 600, true);
    }
    bool sparse(i64 a, i64 b, i64 salt, int per_mille) const { return static_cast<int>(hash3(a, b, salt) % 1000) < per_mille * g.density / 1000; }
    void trees() {
        static const char* const kBroad[] = {"tree_oak_a", "tree_oak_b", "tree_oak_c", "tree_beech_a", "tree_lime_a", "tree_birch_a", "tree_birch_b", "tree_birch_a"};
        static const char* const kConifer[] = {"tree_spruce_a", "tree_spruce_b", "tree_spruce_c", "tree_pine_a"};
        static const char* const kBush[] = {"bush_a", "bush_b", "bush_c"};
        i64 top = 0;
        for (const int h : g.lev) top = std::max<i64>(top, h);
        const i64 dark = g.Wl + 9 + (top - g.Wl - 9) * 66 / 100; // conifers above this
        for (int y = 0; y < N; ++y)
            for (int x = 0; x < N; ++x) {
                const i64 px = x * kT;
                const i64 py = y * kT;
                if (used(x, y) == uWood) {
                    bool edge = false;
                    for (int e = 0; e < 4; ++e) {
                        const int nx = x + (e == 0) - (e == 1);
                        const int ny = y + (e == 2) - (e == 3);
                        edge = edge || (in(nx, ny) && used(nx, ny) != uWood);
                    }
                    const bool conifer = lo(x, y) * 100 + 150 * vnoise(px, py, 150000, 106) / 1024 > dark * 100;
                    for (int q = 0; q < 4; ++q) {
                        const i64 qx = px + (q & 1) * 4000 + 600 + static_cast<i64>(hash3(x, y, 110 + q) % 2800);
                        const i64 qy = py + (q >> 1) * 4000 + 600 + static_cast<i64>(hash3(x, y, 120 + q) % 2800);
                        if (sparse(qx, qy, 107, wild_t[Gen::ti(x, y)] != 0 ? 150 : (edge ? 240 : 330))) {
                            const int kind = static_cast<int>(hash3(qx / 60000, qy / 60000, 108) % 3 + hash3(qx, qy, 109) % 6); // stands of a kind, mixed at the edges
                            if (conifer && !edge) tree(kConifer[kind % 4], qx, qy, 3000);
                            else tree(edge ? kBroad[5 + kind % 3] : kBroad[kind % 8], qx, qy, edge ? 3000 : 3600);
                        } else if (edge && sparse(qx, qy, 111, 150)) {
                            if (room(qx, qy, 1200)) put(kBush[hash3(qx, qy, 112) % 3], qx, qy, static_cast<int>(hash3(qx, qy, 113) & 255), 1000);
                        }
                    }
                    continue;
                }
                if (used(x, y) != uFree && used(x, y) != uGarden && used(x, y) != uChurchyard) continue;
                if (is_water(x, y)) continue;
                const i64 cx = px + 1500 + static_cast<i64>(hash3(x, y, 114) % 5000);
                const i64 cy = py + 1500 + static_cast<i64>(hash3(x, y, 115) % 5000);
                if (used(x, y) == uGarden) {
                    if (sparse(x, y, 116, 330)) tree(hash3(x, y, 117) % 3 != 0 ? "tree_apple_a" : "tree_apple_b", cx, cy, 4200);
                    continue;
                }
                if (used(x, y) == uChurchyard) {
                    if (sparse(x, y, 118, 160)) tree(hash3(x, y, 119) % 2 != 0 ? "tree_lime_a" : "tree_pine_a", cx, cy, 6000);
                    continue;
                }
                // The river's belt: willow and birch on the bank, thick for a stretch and then open.
                bool bank = false;
                for (int e = 0; e < 4 && !bank; ++e) {
                    const int nx = x + (e == 0) - (e == 1);
                    const int ny = y + (e == 2) - (e == 3);
                    bank = in(nx, ny) && is_water(nx, ny);
                }
                const bool by_weir = std::abs(x - g.xw) < 4 || (x >= g.xb - 2 && x <= g.xb + 2);
                if (bank && !by_weir && town[Gen::ti(x, y)] == 0) {
                    if (vnoise(px, py, 220000, 130) > -200 && sparse(x, y, 131, 420)) tree(hash3(x, y, 132) % 3 != 0 ? "tree_willow_a" : (hash3(x, y, 133) % 2 != 0 ? "tree_willow_b" : "tree_birch_b"), cx, cy, 5200);
                    else if (sparse(x, y, 134, 260) && room(cx, cy, 1200)) put(kBush[hash3(x, y, 135) % 3], cx, cy, static_cast<int>(hash3(x, y, 136) & 255), 1000);
                    continue;
                }
                // Parkland: a tree here and there in the pasture, and scrub on steep rough ground.
                if (at(x, y) == Ground::Pasture && sparse(x, y, 137, 55)) tree(kBroad[hash3(x, y, 138) % 5], cx, cy, 9000);
                else if (at(x, y) == Ground::Grass && town[Gen::ti(x, y)] == 0 && sparse(x, y, 139, 90) && room(cx, cy, 1200)) put(kBush[hash3(x, y, 140) % 3], cx, cy, static_cast<int>(hash3(x, y, 141) & 255), 1000);
            }
        // Hedgerow trees: in a run, then none, then scrub.
        for (const auto& h : hedge_at) {
            const i64 run = vnoise(h.first, h.second, 140000, 142);
            const i64 ox = static_cast<i64>(hash3(h.first, h.second, 143) % 1400) - 700;
            if ((g.era == 2050 ? run > -420 : run > 250) && sparse(h.first, h.second, 144, g.era == 2050 ? 520 : 300)) tree(kBroad[hash3(h.first, h.second, 145) % 8], h.first + ox, h.second - ox, 5200);
            else if (run < -500 && sparse(h.first, h.second, 146, 200) && room(h.first + ox, h.second + ox, 900)) put(kBush[hash3(h.first, h.second, 147) % 3], h.first + ox, h.second + ox, static_cast<int>(hash3(h.first, h.second, 148) & 255), 800);
        }
        // An avenue of poplars where the road leaves the market town.
        const Town& m = g.towns[0];
        int planted = 0;
        for (int d = m.radius; d < m.radius + 30 && planted < 2; ++d)
            for (int s = 0; s < 4 && planted < 2; ++s) {
                const int x = m.cx + (s == 0 ? d : (s == 1 ? -d : 0));
                const int y = m.cy + (s == 2 ? d : (s == 3 ? -d : 0));
                if (!in(x, y) || used(x, y) != uLane || (!works_lane.empty() && works_lane[Gen::ti(x, y)] != 0)) continue;
                // Follow the lane outwards for 240 m, a poplar each side every 16 m.
                int ax = x;
                int ay = y;
                int px = -1;
                int py = -1;
                for (int k = 0; k < 30; ++k) {
                    int nx = -1;
                    int ny = -1;
                    for (int e = 0; e < 4; ++e) {
                        const int qx = ax + (e == 0) - (e == 1);
                        const int qy = ay + (e == 2) - (e == 3);
                        if (in(qx, qy) && used(qx, qy) == uLane && (works_lane.empty() || works_lane[Gen::ti(qx, qy)] == 0) && !(qx == px && qy == py) && dist(qx - m.cx, qy - m.cy) >= dist(ax - m.cx, ay - m.cy)) {
                            nx = qx;
                            ny = qy;
                        }
                    }
                    if (nx < 0) break;
                    if (k % 2 == 0) {
                        const bool ns = nx == ax;
                        for (const int side : {-1, 1}) {
                            const i64 tx = ax * kT + kT / 2 + (ns ? side * 4300 : 0);
                            const i64 ty = ay * kT + kT / 2 + (ns ? 0 : side * 4300);
                            if (use_at(tx, ty) == uFree && !wet_at(tx, ty)) tree(k % 4 == 0 ? "tree_poplar_a" : "tree_poplar_b", tx, ty, 3000);
                        }
                    }
                    px = ax;
                    py = ay;
                    ax = nx;
                    ay = ny;
                }
                ++planted;
            }
    }
};

// ---- Names: ours. A first part and an ending, both from short lists of old English place words
// (plants, birds, ground). None of the first parts is one the genre's older games build names from.
std::string place_name(u64 seed, int which, bool market) {
    static const char* const kFirst[] = {"Ash", "Wether", "Marl", "Sallow", "Corn", "Thorn", "Elm", "Fen", "Brack", "Penn", "Quarr", "Had", "Oak", "Teasel", "Hart",
                                         "Vetch", "Burnet", "Hay", "Ling", "Barrow", "Cold", "Ever", "Fair", "Swan", "Otter", "Heron", "Rook", "Lark", "Wren", "Ember",
                                         "Alder", "Birch", "Bram", "Cress", "Madder", "Farn", "Garth", "Hazel", "Ivy", "Kes", "Loom", "Mallow", "Nettle", "Orchard", "Pippin",
                                         "Quill", "Rush", "Sedge", "Tansy", "Yarrow"};
    static const char* const kTown[] = {"bridge", "ford", "wick", "ham", "minster", "market", "bourne", "mouth"};
    static const char* const kVillage[] = {"combe", "ley", "mere", "thorpe", "by", "hurst", "den", "holt", "worth", "stead", "field", "well", "ridge", "stoke", "cross", "green", "end", "hope"};
    static const char* const kLead[] = {"Upper ", "Nether ", "High ", "Long ", "Low ", "Old "};
    const u32 h = mix64(seed * 1000003ull + static_cast<u64>(which) * 7919ull + 17);
    std::string name = kFirst[(h >> 3) % 50];
    name += market ? kTown[(h >> 12) % 8] : kVillage[(h >> 12) % 18];
    if (!market && (h >> 20) % 3 == 0) name = std::string(kLead[(h >> 24) % 6]) + name;
    return name;
}
std::string county_name(u64 seed) {
    static const char* const kFirst[] = {"Wether", "Marl", "Sallow", "Thorn", "Elm", "Brack", "Penn", "Hart", "Sedge", "Tansy", "Ling", "Ever", "Swan", "Otter", "Heron", "Lark", "Ember", "Alder", "Bram", "Farn"};
    static const char* const kEnd[] = {"dale", "shire", "vale", "wold"};
    const u32 h = mix64(seed * 9176ull + 5);
    return std::string(kFirst[(h >> 4) % 20]) + kEnd[(h >> 14) % 4];
}

bool towns_in_file = true;
bool g_roads = true; // the roads and the towns' plans go into the map (--no-roads leaves them out)
std::string g_guide_text; // 2050: the guideway file's text

std::string generate(Gen& g, bool quiet) {
    g.rng.seed(g.seed);
    g_seed = g.seed * 0x2545F4914F6CDD1Dull + 0x9E3779B97F4A7C15ull;
    const bool force = std::getenv("COUNTY_FORCE") != nullptr;
    g.shape_land();
    Gen_sites(g);
    if (g.failures != 0) return std::string();
    for (std::size_t k = 0; k < g.towns.size(); ++k) {
        g.towns[k].name = place_name(g.seed, static_cast<int>(k), g.towns[k].market);
        for (std::size_t j = 0; j < k; ++j)
            if (g.towns[j].name == g.towns[k].name) g.towns[k].name = place_name(g.seed + 77, static_cast<int>(k), g.towns[k].market);
    }
    Gen_finish_land(g);
    Build b(g);
    b.lay_water();
    b.gravel();
    b.first_ground();
    b.station_ground();
    if (g.failures != 0) return std::string();
    b.lanes();
    for (std::size_t k = 0; k < g.towns.size(); ++k) b.settle(static_cast<int>(k));
    b.connect_squares();
    b.farmsteads();
    b.industries();
    b.prove_places(); // the lines a game could lay, kept as corridors
    b.plan_towns();   // round the farms, industries and corridors as they stand
    if (g.failures != 0 && !force) return std::string();
    if (g.year >= 2045) { // the maglev's line, through a county that has made room for it
        b.guideway();
        g_guide_text = b.guide_text;
    }
    b.woods();
    b.fields();
    b.wear();
    if (g.failures != 0 && !force) return std::string();
    if (!b.write_world() && !force) return std::string();
    g.w.map.name = county_name(g.seed);
    g.w.execute(cmd::set_calendar_pace(36000));
    g.w.execute(cmd::set_calendar_date(std::min(g.year, 1905), 131)); // 12 May; a later start runs on from 1905 below
    g.w.execute(cmd::set_rules(1));                 // a new game: station to station is one block
    g.w.execute(cmd::set_demand(kDemandDestinations)); // people and goods go to particular places (docs/core/api.md 19)
    Company& co = g.w.companies[0];
    co.active = true;
    co.name = g.w.map.name + " Railway";
    // A new game's cash is its tier's (content/tiers.wbdata): the default tier's here, and
    // SetTier at the start of a game gives the chosen tier's.
    const TierRules* tier = g.w.tier_rules();
    co.money = tier != nullptr ? tier->start_money : balance::kStartMoney;
    co.unlimited = false;
    b.build_towns();
    b.connect_squares();
    if (g_roads) {
        b.write_roads();
        b.write_plans();
    }
    b.boundaries();
    b.trees();
    if (g.year > 1905) {
        // The years from 1905 to the start year, by the core's rules for towns (docs/core/api.md
        // 17.5 and 17.6): they follow the county's curve, open their plans, renew and pave.
        wb::advance_towns(g.w, g.year);
        g.w.execute(cmd::set_calendar_date(g.year, 131));
        b.after_advance();
    }
    b.walkable(); // people only where they can walk to
    for (std::size_t k = 0; k < g.towns.size(); ++k) b.town_life(static_cast<int>(k));
    b.farm_life();
    b.works_life();
    b.field_life();
    b.water_life();
    b.stones();
    // The land beyond the edge: the same valley carried on for a mile, every 64 m.
    {
        Backdrop& bd = g.w.map.backdrop;
        bd.cell_mm = 64000;
        bd.origin_x_mm = -1536000;
        bd.origin_y_mm = -1536000;
        const int bn = static_cast<int>((kSpan + 3072000) / 64000) + 1; // 81 round the quick county
        bd.w = bn;
        bd.h = bn;
        bd.height_dm.resize(static_cast<std::size_t>(bn) * static_cast<std::size_t>(bn));
        bd.cover.resize(static_cast<std::size_t>(bn) * static_cast<std::size_t>(bn));
        i64 top = 0;
        for (const int h : g.lev) top = std::max<i64>(top, h);
        for (int j = 0; j < bn; ++j)
            for (int i = 0; i < bn; ++i) {
                const i64 x = bd.origin_x_mm + i * static_cast<i64>(64000);
                const i64 y = bd.origin_y_mm + j * static_cast<i64>(64000);
                const Gen::Bank bk = g.bank(x, y);
                const i64 h = g.land_cm(x, y, bk);
                Ground cover = Ground::Pasture;
                if (bk.d <= bk.r + 12000 || g.sea_d(x, y) > 0) cover = Ground::Water;
                else if (h > (g.Wl + 9 + (top - g.Wl - 9) * 42 / 100) * 100) cover = Ground::ForestFloor;
                else if (hash3(i / 2, j / 2, 190) % 3 == 0) cover = Ground::FieldCereal;
                else if (hash3(i / 2, j / 2, 190) % 3 == 1) cover = Ground::Meadow;
                bd.height_dm[static_cast<std::size_t>(j) * static_cast<std::size_t>(bn) + static_cast<std::size_t>(i)] = static_cast<i16>(cover == Ground::Water ? (g.water_at(x) - 1) * 10 : h / 10);
                bd.cover[static_cast<std::size_t>(j) * static_cast<std::size_t>(bn) + static_cast<std::size_t>(i)] = static_cast<u8>(cover);
            }
    }
    b.verify();
    if (g.failures != 0 && !force) return std::string();
    // The road layout rules (night 5, docs/mechanics/14 section 9): no paved squares, junctions apart, straight arms.
    const i32 tidied = road_layout_tidy(g.w.map, 0, 0, g.w.map.width() - 1, g.w.map.height() - 1);
    if (!quiet) std::printf("roads: layout tidy %d, still breaking %d\n", tidied, road_layout_breaks(g.w.map, 0, 0, g.w.map.width() - 1, g.w.map.height() - 1));
    const u32 settled = town_yards_settle(g.w); // the towns' yards, and the old field boundaries inside them gone (docs/core/api.md 17.5)
    std::string text;
    map_save_text(g.w, text);
    std::string err;
    World check;
    if (!map_load_text(check, g.content, text, &err)) {
        std::fprintf(stderr, "county: the written map does not load: %s\n", err.c_str());
        ++g.failures;
        return std::string();
    }
    if (g.year > 1905) {
        // After the years from 1905 have run, the core holds town state a map file does not carry
        // (a town's fortune, its trend's start): the file must read back to what it says.
        std::string again;
        map_save_text(check, again);
        if (again != text) {
            std::fprintf(stderr, "county: the written map does not read back to itself\n");
            ++g.failures;
            return std::string();
        }
    } else if (settled > 0) {
        // Field boundaries were taken out of the towns' yards: the objects' numbering has gaps a file
        // does not keep, so the file must read back to itself.
        std::string again;
        map_save_text(check, again);
        if (again != text) {
            std::fprintf(stderr, "county: the written map does not read back to itself\n");
            ++g.failures;
            return std::string();
        }
    } else if (check.hash() != g.w.hash()) {
        // The core makes towns, but until the map format has a line for them the file cannot say
        // so: then the file is written without them (the houses stand all the same), and what is
        // asked of it is that it is canonical. With `town` lines in the format this is an error again.
        std::string again;
        map_save_text(check, again);
        if (!b.towns_in_core || text.find("\ntown ") != std::string::npos || again != text) {
            std::fprintf(stderr, "county: the written map loads to a different world\n");
            ++g.failures;
            return std::string();
        }
        towns_in_file = false;
    }
    int top = 0;
    int low = 99;
    for (const int h : g.lev) {
        top = std::max(top, h);
        low = std::min(low, h);
    }
    int wood = 0;
    int farm = 0;
    int wet = 0;
    for (int i = 0; i < N * N; ++i) {
        wood += b.use[i] == uWood ? 1 : 0;
        wet += b.water[i] != kNoWater ? 1 : 0;
        const Ground gr = static_cast<Ground>(b.ground[i]);
        farm += gr == Ground::FieldCereal || gr == Ground::FieldRapeseed || gr == Ground::FieldRoots || gr == Ground::FieldPloughed ? 1 : 0;
    }
    int people = 0;
    int animals = 0;
    int trees = 0;
    int edges = 0;
    int buildings = 0;
    for (const auto& kv : g.counts) {
        people += kv.first.rfind("person_", 0) == 0 ? kv.second : 0;
        animals += kv.first.rfind("animal_", 0) == 0 ? kv.second : 0;
        trees += kv.first.rfind("tree_", 0) == 0 || kv.first.rfind("bush_", 0) == 0 ? kv.second : 0;
        edges += kv.first.find("8m") != std::string::npos || kv.first == "prop_village_gate" ? kv.second : 0;
    }
    for (const House& h : b.houses) buildings += 1 + 0 * h.town;
    // One line a script can read, then the detail.
    std::printf("county seed=%llu name=%s objects=%d trees=%d boundaries=%d buildings=%d figures=%d animals=%d heights=%d..%d wood=%d%% crops=%d%% water_tiles=%d ford=%s towns_in_core=%s\n",
                static_cast<unsigned long long>(g.seed), g.w.map.name.c_str(), b.objects, trees, edges, buildings, people, animals, low, top, wood * 100 / (N * N), farm * 100 / (N * N), wet,
                b.ford_built ? "yes" : "no", !b.towns_in_core ? "no" : (towns_in_file ? "yes" : "yes-but-not-in-the-file"));
    {
        int fords = 0;
        int bars = 0;
        int isles = 0;
        for (int i = 0; i < N * N; ++i) {
            fords += b.use[i] == uFord ? 1 : 0;
            bars += b.use[i] == uBar ? 1 : 0;
        }
        for (const int i : g.isle) {
            const int c = Gen::ci(static_cast<int>((g.riv[static_cast<std::size_t>(i)].x + kT / 2) / kT), static_cast<int>((g.riv[static_cast<std::size_t>(i)].y + kT / 2) / kT));
            isles += g.wet[c] == 0 ? 1 : 0;
        }
        // The longest stretch of river that keeps one heading (within 6 degrees), outside the mill reach.
        int longest = 0;
        int run = 0;
        for (std::size_t i = 8; i + 8 < g.riv.size(); ++i) {
            const bool mill = std::abs(g.riv[i].x - (g.xw + 3) * kT) < 26 * kT;
            const bool on_map = g.riv[i].x > 0 && g.riv[i].x < kSpan;
            run = !mill && on_map && std::abs(g.riv[i].bend) < 110 ? run + 1 : 0;
            longest = std::max(longest, run);
        }
        std::printf("  water: %d island(s); %d m of backwater; gravel on %d tiles; %d ford tile(s); longest straight reach of the river %d m\n", isles,
                    static_cast<int>(g.arms.size()) * 4, bars, fords, longest * 4);
    }
    for (std::size_t k = 0; k < g.towns.size(); ++k) {
        const Town& tn = g.towns[k];
        const Strip& st = b.strips[k];
        std::printf("  %s %s: centre tile (%d, %d), level %d, %d people in %d houses; station ground tiles (%d..%d, %d..%d), %s\n", tn.market ? "town" : "village", tn.name.c_str(), tn.cx, tn.cy, tn.level,
                    tn.people, tn.houses, st.x0, st.x1, st.y0, st.y1, st.ns ? "north-south" : "east-west");
    }
    // The core's own count: every house with people joins the nearest town within 40 tiles.
    for (u32 i = 0; i < check.towns.slot_count(); ++i)
        if (check.towns.alive_at(i))
            std::printf("  the core's town %s: %u people in %d houses\n", check.towns.at(i).name.c_str(), static_cast<unsigned>(check.towns.at(i).population), static_cast<int>(check.towns.at(i).houses.size()));
    std::printf("  roads: %d lane, %d street, %d main road tiles\n", b.roads_by_class[1], b.roads_by_class[2], b.roads_by_class[3]);
    for (std::size_t k = 0; k < g.towns.size() && g.era == 1905; ++k) {
        int ring = 0, last = 0, kinds[5] = {0, 0, 0, 0, 0};
        for (const Build::PRoad& r : b.plan_roads_of[k]) {
            ring += r.cls == kRoadArterial ? 1 : 0;
            last = std::max(last, r.pop);
        }
        for (const Build::PArea& a : b.plan_blocks_of[k]) ++kinds[a.kind];
        std::printf("  plan of %s: %d road tiles (%d of the ring road), the last opening at %d people; blocks: %d centre, %d housing, %d station quarter, %d industry, %d park (%d tiles of new blocks); %d reserves\n", g.towns[k].name.c_str(),
                    static_cast<int>(b.plan_roads_of[k].size()), ring, last, kinds[kPlotCentre], kinds[kPlotHousing], kinds[kPlotStationQuarter], kinds[kPlotIndustry], kinds[kPlotPark], b.lots_of[k], static_cast<int>(b.plan_reserves_of[k].size()));
    }
    if (!b.guide.empty()) {
        int wild = 0;
        for (const char w : b.wild_t) wild += w;
        const i64 b10 = ((16384 - b.st_a) * 3600 / 65536 % 3600 + 3600) % 3600;
        std::printf("  %d: guideway of %d points from (%lld, %lld) to (%lld, %lld) m; station at (%lld, %lld) m, bearing %lld.%lld; %d tiles of field gone to wood\n", g.year, static_cast<int>(b.guide.size()),
                    static_cast<long long>(b.guide.front().first / 1000), static_cast<long long>(b.guide.front().second / 1000), static_cast<long long>(b.guide.back().first / 1000),
                    static_cast<long long>(b.guide.back().second / 1000), static_cast<long long>(b.st_x / 1000), static_cast<long long>(b.st_y / 1000), static_cast<long long>(b10 / 10), static_cast<long long>(b10 % 10),
                    wild);
    }
    {
        std::size_t live = 0;
        for (std::size_t k = 0; k < b.works.size(); ++k) {
            const Build::Works& wk = b.works[k];
            std::string name = "(closed, grown over)";
            if (wk.open)
                for (u32 i = 0; i < check.industries.slot_count(); ++i)
                    if (check.industries.alive_at(i) && check.industries.at(i).x == wk.x && check.industries.at(i).y == wk.y) name = check.industries.at(i).name;
            live += wk.open ? 1 : 0;
            std::printf("  industry %s %s: tiles (%d..%d, %d..%d), corners %d m uneven; station ground (%d..%d, %d..%d) at level %d, %s\n", wk.id, name.c_str(), wk.x, wk.x + wk.w - 1, wk.y, wk.y + wk.h - 1,
                        b.corner_spread(wk.x, wk.y, wk.w, wk.h), wk.st.x0, wk.st.x1, wk.st.y0, wk.st.y1, wk.sl, wk.st.ns ? "north-south" : "east-west");
        }
        static const char* const kFreight[] = {"coal: colliery - power station", "grain: farm - flour mill", "flour: flour mill - the market town"};
        for (std::size_t k = 0; k < b.freight.size() && b.works.size() == 4; ++k) {
            const Build::Rail& r = b.freight[k];
            const int apart = k == 0 ? Build::manh(b.works[0], b.works[1]) : (k == 1 ? Build::manh(b.works[2], b.works[3]) : std::abs(b.works[3].x - g.towns[0].cx) + std::abs(b.works[3].y - g.towns[0].cy));
            std::printf("  freight %s (%d tiles apart): %d tiles, %d bridge(s) of %d tiles (%d over the river), %d tunnel(s), bank to %d m, cutting to %d m, %d m climbed and fallen, cost %lld\n", kFreight[k], apart, r.tiles, r.bridges, r.bridge_tiles, r.river,
                        r.tunnels, r.fill, r.cut, r.climb, static_cast<long long>(r.cost));
        }
        std::printf("  flour taken in: %s %d points at its station ground", g.towns[0].name.c_str(), b.flour_points(b.strips[0]));
        for (std::size_t k = 1; k < g.towns.size(); ++k) std::printf(", %s %d", g.towns[k].name.c_str(), b.flour_points(b.strips[k]));
        std::printf(" (100 takes it); %d industries in the core\n", static_cast<int>(live));
    }
    for (std::size_t n = 0; n < b.proofs.size(); ++n) {
            const std::size_t a = static_cast<std::size_t>(b.proof_pairs[n].first);
            const std::size_t c = static_cast<std::size_t>(b.proof_pairs[n].second);
            const Build::Rail& r = b.proofs[n];
            std::printf("  railway %s - %s (%lld m apart): %s", g.towns[a].name.c_str(), g.towns[c].name.c_str(),
                        static_cast<long long>(dist((g.towns[a].cx - g.towns[c].cx) * kT, (g.towns[a].cy - g.towns[c].cy) * kT) / 1000), r.ok ? "" : "NONE FOUND\n");
            if (r.ok)
                std::printf("%d tiles, %d bridge(s) of %d tiles (%d over the river), %d tunnel(s) of %d tiles, bank to %d m, cutting to %d m, %d m climbed and fallen, cost %lld\n", r.tiles, r.bridges, r.bridge_tiles,
                            r.river, r.tunnels, r.tunnel_tiles, r.fill, r.cut, r.climb, static_cast<long long>(r.cost));
        }
    if (!quiet)
        for (const auto& kv : g.counts) std::printf("  %-28s %5d\n", kv.first.c_str(), kv.second);
    if (g_coast >= 0) text += "# coast east (county --coast east: the sea along the east edge)\n";
    return text;
}

} // namespace

int main(int argc, char** argv) {
    std::string out_path;
    std::string check_path;
    std::string guide_path; // 2050: where the guideway's centre line is written (or, with --check, compared)
    std::string content_dir = "content";
    bool density_given = false;
    Gen g;
    bool quiet = false;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--quiet") == 0) quiet = true;
        if (std::strcmp(argv[i], "--roads") == 0) g_roads = true;
        if (std::strcmp(argv[i], "--no-roads") == 0) g_roads = false;
        if (i + 1 < argc && std::strcmp(argv[i], "--coast") == 0) g_coast = std::strcmp(argv[i + 1], "east") == 0 ? 1 : -1;
        if (i + 1 < argc && std::strcmp(argv[i], "--size") == 0) {
            set_size(std::atoi(argv[i + 1]));
            if (S > 1 && !density_given) g.density = S >= 4 ? 260 : 500; // the decades county: about 85,000 objects (its hedges do not thin); the 8 km county about 150,000
        }
        if (i + 1 >= argc) continue;
        if (std::strcmp(argv[i], "--out") == 0) out_path = argv[i + 1];
        if (std::strcmp(argv[i], "--check") == 0) check_path = argv[i + 1];
        if (std::strcmp(argv[i], "--content") == 0) content_dir = argv[i + 1];
        if (std::strcmp(argv[i], "--seed") == 0) g.seed = std::strtoull(argv[i + 1], nullptr, 10);
        if (std::strcmp(argv[i], "--density") == 0) {
            g.density = std::atoi(argv[i + 1]);
            density_given = true;
        }
        if (std::strcmp(argv[i], "--era") == 0 || std::strcmp(argv[i], "--year") == 0) g.year = std::clamp(std::atoi(argv[i + 1]), 1850, 2050);
        if (std::strcmp(argv[i], "--guideway") == 0) guide_path = argv[i + 1];
    }
    std::string err;
    g.content = load_content_dir(content_dir.c_str(), &err);
    if (g.content == nullptr) {
        std::fprintf(stderr, "county: %s\n", err.c_str());
        return 1;
    }
    std::string committed;
    if (!check_path.empty()) {
        // The file's own seed gives the file back: the generator and the map it ships agree.
        if (!read_file(check_path.c_str(), committed)) {
            std::fprintf(stderr, "county: cannot read %s\n", check_path.c_str());
            return 1;
        }
        const std::size_t at = committed.find("\nseed ");
        if (at == std::string::npos) return 1;
        g.seed = std::strtoull(committed.c_str() + at + 6, nullptr, 10);
        const std::size_t cal = committed.find("\ncalendar ");
        g.year = cal == std::string::npos ? 1905 : std::clamp(std::atoi(committed.c_str() + cal + 10), 1850, 2050); // the file's own start year
        g_roads = committed.find("\nroad ") != std::string::npos;                      // and whether it has its roads
        g_coast = committed.find("\n# coast east") != std::string::npos ? 1 : -1;    // and its coast
        g_checking = true;
        const std::size_t sz = committed.find("\nsize ");
        set_size(sz == std::string::npos ? 256 : std::atoi(committed.c_str() + sz + 6)); // and its size
        if (S > 1 && !density_given) g.density = S >= 4 ? 260 : 500;
        quiet = true;
    }
    g.era = g.year >= 2030 ? 2050 : 1905; // the look of the country follows the start year
    const std::string text = generate(g, quiet);
    if (text.empty() || (g.failures != 0 && std::getenv("COUNTY_FORCE") == nullptr)) {
        std::fprintf(stderr, "county %llu: %d problem(s); nothing written\n", static_cast<unsigned long long>(g.seed), g.failures);
        return 1;
    }
    if (!check_path.empty()) {
        std::string guide_committed;
        if (!guide_path.empty() && (!read_file(guide_path.c_str(), guide_committed) || guide_committed != g_guide_text)) {
            std::fprintf(stderr, "county: %s is not the guideway seed %llu gives\n", guide_path.c_str(), static_cast<unsigned long long>(g.seed));
            return 1;
        }
        if (text != committed) {
            std::fprintf(stderr, "county: %s is not what seed %llu gives\n", check_path.c_str(), static_cast<unsigned long long>(g.seed));
            return 1;
        }
        std::printf("%s is what seed %llu gives\n", check_path.c_str(), static_cast<unsigned long long>(g.seed));
        return 0;
    }
    if (!out_path.empty() && !write_file(out_path.c_str(), text.data(), text.size())) {
        std::fprintf(stderr, "county: cannot write %s\n", out_path.c_str());
        return 1;
    }
    if (!guide_path.empty() && !g_guide_text.empty() && !write_file(guide_path.c_str(), g_guide_text.data(), g_guide_text.size())) {
        std::fprintf(stderr, "county: cannot write %s\n", guide_path.c_str());
        return 1;
    }
    return 0;
}
