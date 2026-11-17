// The region's land: its character (moor, clay vale, a chalk scarp and its downs, a coastal plain),
// the sea and its coast, rivers found on the land itself (docs/core/region.md).
#include <algorithm>
#include <functional>

#include "region_internal.h"

namespace wb::region_impl {

u64 rg_mix(u64 z) {
    z += 0x9E3779B97F4A7C15ull;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
}
i64 rg_ease(i64 t) {
    t = clamp_of<i64>(t, 0, 1024);
    return t * t * (3 * 1024 - 2 * t) / (1024 * 1024);
}
i64 rg_hump(i64 d, i64 r) {
    if (r <= 0 || d >= r) return 0;
    return rg_ease(1024 - d * 1024 / r);
}

u32 Gen::h3(i64 a, i64 b, i64 c) const {
    return static_cast<u32>(rg_mix(gseed ^ rg_mix(static_cast<u64>(a) * 0x100000001B3ull ^ rg_mix(static_cast<u64>(b) + 0x632BE59BD9B4E019ull) ^ static_cast<u64>(c) * 0x9E3779B1ull)));
}
i64 Gen::vnoise(i64 x, i64 y, i64 cell, i64 salt) const {
    cell = max_of<i64>(cell, 1);
    const i64 gx = (x >= 0 ? x : x - cell + 1) / cell, gy = (y >= 0 ? y : y - cell + 1) / cell;
    const i64 fx = rg_ease((x - gx * cell) * 1024 / cell), fy = rg_ease((y - gy * cell) * 1024 / cell);
    VCell& vc = vcache[static_cast<std::size_t>((static_cast<u64>(salt) * 131u + static_cast<u64>(cell) * 7u) & 63u)];
    if (vc.gx != gx || vc.gy != gy || vc.cell != cell || vc.salt != salt) {
        const auto v = [&](i64 ix, i64 iy) { return static_cast<i64>(h3(ix, iy, salt) & 2047) - 1024; };
        vc.gx = gx;
        vc.gy = gy;
        vc.cell = cell;
        vc.salt = salt;
        vc.v00 = v(gx, gy);
        vc.v10 = v(gx + 1, gy);
        vc.v01 = v(gx, gy + 1);
        vc.v11 = v(gx + 1, gy + 1);
    }
    const i64 a = vc.v00 + (vc.v10 - vc.v00) * fx / 1024;
    const i64 b = vc.v01 + (vc.v11 - vc.v01) * fx / 1024;
    return a + (b - a) * fy / 1024;
}
i64 Gen::fbm(i64 x, i64 y, i64 cell, int oct, i64 salt) const {
    i64 sum = 0, amp = 1024, total = 0;
    for (int o = 0; o < oct && (cell >> o) >= 2; ++o) {
        sum += vnoise(x, y, cell >> o, salt + o * 131) * amp / 1024;
        total += amp;
        amp = amp * 55 / 100;
    }
    return total > 0 ? sum * 1024 / total : 0;
}

void Gen::tick(u32 permille) {
    if (prog != nullptr) prog->permille.store(pbase + min_of<u32>(permille, 1000) * pshare / 1000);
}
bool Gen::stop() const { return prog != nullptr && prog->cancel.load(); }

// ---- The lie of the land ---------------------------------------------------------------------
// West to east: moor (high, wet, poor), the clay vale, a chalk scarp facing west, the downs falling
// gently east to a coastal plain, the sea. Every line wanders, and a river or two breaks through
// the downs in a gap.
i32 Gen::moor_x(i32 y) const { return static_cast<i32>(N * 19 / 100 + vnoise(y, 0, N / 4, 201) * N / 11 / 1024 + vnoise(y, 0, N / 16, 202) * N / 60 / 1024); }
i32 Gen::scarp_x(i32 y) const { return static_cast<i32>(N * 47 / 100 + vnoise(y, 0, N / 3, 203) * N / 10 / 1024 + vnoise(y, 0, N / 14, 204) * N / 45 / 1024 + vnoise(y, 0, N / 50, 205) * N / 160 / 1024); }
i32 Gen::downs_end_x(i32 y) const { return static_cast<i32>(scarp_x(y) + N * 21 / 100 + vnoise(y, 0, N / 5, 206) * N / 14 / 1024); }

void Gen::lay_out_land() {
    coast.assign(static_cast<std::size_t>(N), N);
    cliff.assign(static_cast<std::size_t>(N), 0);
    for (i32 y = 0; y < N; ++y) {
        // Bays and headlands at several scales.
        const i64 c = N * 88 / 100 + vnoise(y, 0, N / 4, 11) * N / 18 / 1024 + vnoise(y, 0, N / 14, 12) * N / 48 / 1024 + vnoise(y, 0, N / 60, 13) * N / 200 / 1024;
        coast[static_cast<std::size_t>(y)] = static_cast<i32>(clamp_of<i64>(c, N * 3 / 4, N - 8));
        // Cliffs where the downs come near the sea, and on headlands.
        const i32 de = downs_end_x(y);
        cliff[static_cast<std::size_t>(y)] = static_cast<u8>((de > coast[static_cast<std::size_t>(y)] - sc(260) || vnoise(y, 0, N / 12, 51) > 520) ? 1 : 0);
    }
    // The shore: the rows' line pushed out into headlands and in into coves by a noise of its own, at a
    // few scales; the sea is what the open sea reaches from the east edge (no inland seas), the land keeps
    // its islets.
    seam.assign(static_cast<std::size_t>(N) * static_cast<std::size_t>(N), 0);
    for (i32 y = 0; y < N; ++y)
        for (i32 x = max_of(0, coast[static_cast<std::size_t>(y)] - static_cast<i32>(sc(260))); x < N; ++x)
            seam[ti(x, y)] = static_cast<i64>(x) >= coast[static_cast<std::size_t>(y)] + coast_off(x, y) ? 1 : 0;
    {
        std::vector<u8> reach(seam.size(), 0);
        std::vector<u32> q;
        for (i32 y = 0; y < N; ++y)
            if (seam[ti(N - 1, y)] != 0) {
                reach[ti(N - 1, y)] = 1;
                q.push_back(static_cast<u32>(ti(N - 1, y)));
            }
        for (std::size_t k = 0; k < q.size(); ++k) {
            const i32 x = static_cast<i32>(q[k] & nmask), y = static_cast<i32>(q[k] >> nshift);
            for (int e = 0; e < 4; ++e) {
                const i32 nx = x + kEdgeDx[e], ny = y + kEdgeDy[e];
                if (!in_map(nx, ny) || reach[ti(nx, ny)] != 0 || seam[ti(nx, ny)] == 0) continue;
                reach[ti(nx, ny)] = 1;
                q.push_back(static_cast<u32>(ti(nx, ny)));
            }
        }
        for (std::size_t t = 0; t < seam.size(); ++t) seam[t] = reach[t];
    }
    for (i32 y = 0; y < N; ++y) { // the row's westmost sea
        i32 c = N;
        for (i32 x = max_of(0, coast[static_cast<std::size_t>(y)] - static_cast<i32>(sc(260))); x < N && c == N; ++x)
            if (seam[ti(x, y)] != 0) c = x;
        coast[static_cast<std::size_t>(y)] = c;
    }
    measure_shore();
    // Gaps in the downs: one, or two on the big map, away from the map's ends.
    const int ng = N >= 4096 ? 2 : 1;
    for (int k = 0; k < ng; ++k) gaps.push_back(N * (k + 1) / (ng + 1) + static_cast<i32>(h3(k, 7, 207) % static_cast<u32>(N / 6)) - N / 12);
}

// Every tile's distance to the shore (to the sea for land, to the land for the sea).
void Gen::measure_shore() {
    shore_d.assign(seam.size(), 255);
    {
        std::vector<u32> q;
        for (i32 y = 0; y < N; ++y)
            for (i32 x = 0; x < N; ++x) {
                const u8 me = seam[ti(x, y)];
                bool edge = false;
                for (int e = 0; e < 4 && !edge; ++e) edge = in_map(x + kEdgeDx[e], y + kEdgeDy[e]) && seam[ti(x + kEdgeDx[e], y + kEdgeDy[e])] != me;
                if (edge) {
                    shore_d[ti(x, y)] = 1;
                    q.push_back(static_cast<u32>(ti(x, y)));
                }
            }
        for (std::size_t k = 0; k < q.size(); ++k) {
            const i32 x = static_cast<i32>(q[k] & nmask), y = static_cast<i32>(q[k] >> nshift);
            const u8 d = shore_d[q[k]];
            if (d >= 254) continue;
            for (int e = 0; e < 4; ++e) {
                const i32 nx = x + kEdgeDx[e], ny = y + kEdgeDy[e];
                if (!in_map(nx, ny) || seam[ti(nx, ny)] != seam[q[k]] || shore_d[ti(nx, ny)] <= d + 1) continue;
                shore_d[ti(nx, ny)] = static_cast<u8>(d + 1);
                q.push_back(static_cast<u32>(ti(nx, ny)));
            }
        }
    }
}

// A spit: a bar of shingle and sand growing along the coast from one side of the main river's mouth
// across part of it, curving out to sea, a channel left between its tip and the far shore.
void Gen::make_spit() {
    if (mouth_x < 0 || mouth_y < 0) return;
    const i32 side = h3(mouth_x, mouth_y, 231) % 2 == 0 ? 1 : -1; // it grows from the north (1) or the south (-1)
    const i32 len = static_cast<i32>(sc(170)), gap = 10;
    const i32 y_s = mouth_y + side * (len - gap), y_e = mouth_y - side * gap / 2;
    if (y_s < 8 || y_s >= N - 8) return;
    const i32 base = coast[static_cast<std::size_t>(y_s)];
    if (base >= N - 20) return;
    int laid = 0;
    for (i32 k = 0;; ++k) {
        const i32 y = y_s - side * k;
        if ((side > 0 && y < y_e) || (side < 0 && y > y_e) || y < 1 || y >= N - 1) break;
        // Out from the shore as it goes: a gentle curve, 0 at its root to about 24 tiles at its tip.
        const i32 out = static_cast<i32>(static_cast<i64>(k) * k * 24 / max_of(1, len * len));
        const i32 wd = 2 + static_cast<i32>(h3(k / 6, 0, 233) % 2);
        for (i32 x = base + out - 1; x < base + out + wd; ++x) {
            if (x < 1 || x >= N - 1) continue;
            const std::size_t t = ti(x, y);
            if (seam[t] == 0) continue;
            seam[t] = 0;
            mark[t] = static_cast<u8>(mark[t] & ~(kMarkWater | kMarkSea));
            ++laid;
        }
    }
    if (laid == 0) return;
    // Its corners a metre over the sea, its foot under water around it.
    for (i32 y = 1; y < N; ++y)
        for (i32 x = 1; x < N; ++x) {
            bool land = false, sea = false;
            for (int q = 0; q < 4; ++q) {
                const std::size_t t = ti(x - 1 + (q & 1), y - 1 + (q >> 1));
                land = land || seam[t] == 0;
                sea = sea || seam[t] != 0;
            }
            if (land && !sea && hd[ci(x, y)] < (kSea + 1) * 10) hd[ci(x, y)] = (kSea + 1) * 10;
        }
    measure_shore();
    note("a spit of " + std::to_string(laid) + " tiles at the estuary");
}

i64 Gen::coast_off(i32 x, i32 y) const {
    return vnoise(x, y, sc(300), 15) * sc(90) / 1024 + vnoise(x, y, sc(70), 16) * sc(22) / 1024 + vnoise(x, y, sc(18), 17) * sc(5) / 1024;
}

// The land before rivers, decimetres, at corner (x, y).
i64 Gen::land_dm(i32 x, i32 y) const {
    const i32 yy = clamp_of(y, 0, N - 1);
    // The vale: low, rolling, a few low hills.
    i64 h = 105 + fbm(x, y, N / 8, 4, 31) * 45 / 1024 + rg_hump(static_cast<i64>(clamp_of<i64>(1024 - fbm(x, y, N / 20, 2, 33), 0, 2048)), 700) * 0 +
            max_of<i64>(0, fbm(x, y, N / 24, 3, 35) - 260) * 170 / 764; // knolls and low hills, up to 17 m
    // The moor in the west: a high plateau with rounded tops and deep valleys of its own.
    const i32 mx = moor_x(yy);
    const i64 ramp_m = sc(150);
    const i64 tm = clamp_of<i64>((static_cast<i64>(mx) + ramp_m - x) * 1024 / (2 * ramp_m), 0, 1024);
    if (tm > 0) {
        // Rounded tops on a plateau, cut by dales (the lines where a slow noise crosses zero), deeper
        // towards the moor's edge where the water leaves it.
        const i64 ridge = 1024 - abs_of(vnoise(x, y, N / 22, 43));
        const i64 dale_n = abs_of(vnoise(x + vnoise(x, y, N / 30, 46) * N / 90 / 1024, y, N / 16, 45));
        const i64 dale = max_of<i64>(0, 260 - dale_n) * 1024 / 260; // 1024 in a dale's floor
        i64 moor = 420 + fbm(x, y, N / 12, 4, 41) * 150 / 1024 + ridge * 70 / 1024 - rg_ease(dale) * 150 / 1024;
        moor = max_of<i64>(moor, 160);
        h = h + (moor - h) * rg_ease(tm) / 1024;
    }
    // The chalk: a steep scarp facing west, the downs on top falling east, dry valleys in them.
    const i32 sx = scarp_x(yy), dx = downs_end_x(yy);
    i64 gap = 0;
    for (const i32 g : gaps) gap = max_of(gap, rg_hump(abs_of(static_cast<i64>(y) - g), sc(150)));
    if (x > sx - sc(40) && x < dx + sc(200)) {
        const i64 face = sc(28) + vnoise(y, 0, N / 40, 211) * sc(10) / 1024; // the scarp's width
        const i64 up = rg_ease(clamp_of<i64>((static_cast<i64>(x) - sx) * 1024 / max_of<i64>(face, 4), 0, 1024));
        const i64 fall = clamp_of<i64>((static_cast<i64>(x) - sx) * 1024 / max_of<i64>(dx - sx, 1), 0, 1024);
        const i64 top = 455 + fbm(x, y, N / 12, 3, 213) * 40 / 1024;
        i64 downs = top - (top - 70) * fall / 1024; // to the plain's height at the downs' end
        // Dry valleys: long hollows running down the dip slope (east), deeper further down.
        const i64 dv = 1024 - abs_of(vnoise(x / 3, y + vnoise(x, y, N / 28, 216) * N / 70 / 1024, N / 34, 215)); // wandering, not ruled
        const i64 valley = max_of<i64>(0, dv - 760) * 1024 / 264; // 0..1024 in the valley's floor
        downs -= valley * (60 + fall * 70 / 1024) / 1024;
        downs = downs * (1024 - gap * 8 / 10) / 1024 + 90 * gap * 8 / 10 / 1024; // the gap
        const i64 hd_ = h + (max_of<i64>(downs, h) - h) * up / 1024;
        const i64 beyond = clamp_of<i64>((static_cast<i64>(x) - dx) * 1024 / sc(200), 0, 1024); // fade out past the downs' end
        h = hd_ + (h - hd_) * beyond / 1024;
    }
    // The coastal plain: low and flat, a few metres over the sea; cliffs where the land is high.
    const i32 c = coast[static_cast<std::size_t>(yy)];
    const i32 tx = clamp_of(x, 0, N - 1);
    if (seam[ti(tx, yy)] != 0) return (kSea - 2) * 10;
    const i64 inland = shore_d[ti(tx, yy)];
    const i64 east = clamp_of<i64>((static_cast<i64>(x) - dx) * 1024 / max_of<i64>(c - dx, 1), 0, 1024);
    if (east > 0) {
        const i64 plain = 45 + fbm(x, y, N / 30, 2, 53) * 15 / 1024;
        h = h + (plain - h) * rg_ease(east) / 1024;
    }
    if (cliff_at(tx, yy) && inland < sc(220)) {
        // The cliff top: the land held up near the shore, easing back to its own height inland.
        const i64 lift = 160 + vnoise(x, y, sc(60), 55) * 40 / 1024;
        const i64 keep = min_of<i64>(1024, inland * 1024 / sc(220));
        h = max_of<i64>(h, lift + (h - lift) * keep / 1024);
        const i64 t = min_of<i64>(1024, inland * 1024 / 6);
        return 30 + (h - 30) * t / 1024;
    }
    const i64 t = min_of<i64>(1024, inland * 1024 / sc(60));
    return 40 + (h - 40) * t / 1024;
}

void Gen::shape_land() {
hd.assign(static_cast<std::size_t>(N + 1) * static_cast<std::size_t>(N + 1), 0);
    const i32 G = N / 4 + 1;
    std::vector<i32> coarse(static_cast<std::size_t>(G) * static_cast<std::size_t>(G));
    for (i32 j = 0; j < G; ++j) {
        for (i32 i = 0; i < G; ++i) coarse[static_cast<std::size_t>(j) * static_cast<std::size_t>(G) + static_cast<std::size_t>(i)] = static_cast<i32>(land_dm(min_of(i * 4, N), min_of(j * 4, N)));
        if ((j & 63) == 0) tick(static_cast<u32>(j * 1000 / G));
    }
// The fine roughness (vnoise over 6-tile cells) from a table of its lattice values: the same numbers.
    const i32 L = N / 6 + 3;
    std::vector<i16> lat(static_cast<std::size_t>(L) * static_cast<std::size_t>(L));
    for (i32 j = 0; j < L; ++j)
        for (i32 i = 0; i < L; ++i) lat[static_cast<std::size_t>(j) * static_cast<std::size_t>(L) + static_cast<std::size_t>(i)] = static_cast<i16>(static_cast<i64>(h3(i, j, 61) & 2047) - 1024);
    i64 ease6[6];
    for (int f = 0; f < 6; ++f) ease6[f] = rg_ease(static_cast<i64>(f) * 1024 / 6);
    const auto fine = [&](i32 x, i32 y) {
        const i32 gx = x / 6, gy = y / 6;
        const i64 fx = ease6[x - gx * 6], fy = ease6[y - gy * 6];
        const auto v = [&](i32 ix, i32 iy) { return static_cast<i64>(lat[static_cast<std::size_t>(iy) * static_cast<std::size_t>(L) + static_cast<std::size_t>(ix)]); };
        const i64 a = v(gx, gy) + (v(gx + 1, gy) - v(gx, gy)) * fx / 1024;
        const i64 b = v(gx, gy + 1) + (v(gx + 1, gy + 1) - v(gx, gy + 1)) * fx / 1024;
        return a + (b - a) * fy / 1024;
    };
    for (i32 y = 0; y <= N; ++y) {
        const i32 j = min_of(y / 4, G - 2), fy = y - j * 4;
        for (i32 x = 0; x <= N; ++x) {
            const i32 i = min_of(x / 4, G - 2), fx = x - i * 4;
            const auto c = [&](i32 a, i32 b) { return coarse[static_cast<std::size_t>(b) * static_cast<std::size_t>(G) + static_cast<std::size_t>(a)]; };
            const i64 a0 = c(i, j) * (4 - fx) + c(i + 1, j) * fx, a1 = c(i, j + 1) * (4 - fx) + c(i + 1, j + 1) * fx;
            i64 h = (a0 * (4 - fy) + a1 * fy) / 16 + fine(x, y) * 5 / 1024;
            if (seam[ti(min_of(x, N - 1), min_of(y, N - 1))] != 0) h = (kSea - 2) * 10;
            hd[ci(x, y)] = static_cast<i32>(clamp_of<i64>(h, 0, 590));
        }
    }
// Zones per tile, from the same lines.
    zone.assign(static_cast<std::size_t>(N) * static_cast<std::size_t>(N), kZoneVale);
    // The heath's slow field on a coarse grid (every 8 tiles), eased between (it varies over kilometres).
    const i32 HG = N / 8 + 2;
    std::vector<i32> heath_f(static_cast<std::size_t>(HG) * static_cast<std::size_t>(HG));
    for (i32 j = 0; j < HG; ++j)
        for (i32 i = 0; i < HG; ++i) heath_f[static_cast<std::size_t>(j * HG + i)] = static_cast<i32>(fbm(i * 8, j * 8, sc(700), 3, 223));
    const auto heath_at = [&](i32 x, i32 y) {
        const i32 i = x / 8, j = y / 8, fx = x - i * 8, fy = y - j * 8;
        const auto f = [&](i32 a, i32 b) { return static_cast<i64>(heath_f[static_cast<std::size_t>(b * HG + a)]); };
        return ((f(i, j) * (8 - fx) + f(i + 1, j) * fx) * (8 - fy) + (f(i, j + 1) * (8 - fx) + f(i + 1, j + 1) * fx) * fy) / 64;
    };
    const i64 moor_wobble = sc(40);
    for (i32 y = 0; y < N; ++y) {
        const i32 mx = moor_x(y), sx = scarp_x(y), dx = downs_end_x(y);
        for (i32 x = 0; x < N; ++x) {
            u8 z = kZoneVale;
            if (seam[ti(x, y)] != 0) z = kZoneSea;
            else if (x < mx - moor_wobble || (x <= mx + moor_wobble && x < mx + static_cast<i32>(vnoise(x, y, sc(90), 221) * moor_wobble / 1024))) z = kZoneMoor; // (the noise only where it can decide)
            else if (x >= sx - sc(4) && x < sx + sc(34)) z = kZoneScarp;
            else if (x >= sx + sc(34) && x < dx) z = kZoneDowns;
            else if (x >= dx) z = kZonePlain;
            // Sandy heath: patches on the vale's edge below the scarp and by the moor.
            if ((z == kZoneVale || z == kZonePlain) && heath_at(x, y) > 430) z = kZoneHeath;
            zone[ti(x, y)] = z;
        }
    }
}

// ---- The sea ----------------------------------------------------------------------------------
void Gen::lay_sea() {
    for (std::size_t t = 0; t < seam.size(); ++t)
        if (seam[t] != 0) mark[t] |= kMarkWater | kMarkSea;
    // A corner beside the sea lies under it, deeper further out; a corner only on land stands a metre over it.
    for (i32 y = 0; y <= N; ++y)
        for (i32 x = 0; x <= N; ++x) {
            i32 sea_n = 0, out = 4000;
            for (int k = 0; k < 4; ++k) {
                const i32 tx = x - 1 + (k & 1), ty = y - 1 + (k >> 1);
                if (!in_map(tx, ty) || seam[ti(tx, ty)] == 0) continue;
                ++sea_n;
                out = min_of<i32>(out, shore_d[ti(tx, ty)]);
            }
            if (sea_n > 0) hd[ci(x, y)] = (out <= 1 ? kSea - 1 : (out <= 3 ? kSea - 2 : kSea - 3)) * 10;
            else hd[ci(x, y)] = max_of<i32>(hd[ci(x, y)], (kSea + 1) * 10);
        }
}

// ---- Rivers: the land's own drainage, on cells of 8 tiles -----------------------------------
void Gen::find_rivers() {
    const i32 S = 8, G = N / S;
    const std::size_t n = static_cast<std::size_t>(G) * static_cast<std::size_t>(G);
    std::vector<i32> h(n), fill(n);
    std::vector<i32> recv(n, -1);
    std::vector<u8> done(n, 0);
    for (i32 j = 0; j < G; ++j)
        for (i32 i = 0; i < G; ++i) h[static_cast<std::size_t>(j * G + i)] = hd[ci(i * S + S / 2, j * S + S / 2)];
    std::vector<u64> heap;
    const auto push = [&](i32 v, i32 c) {
        heap.push_back((static_cast<u64>(static_cast<u32>(v + 100000)) << 32) | static_cast<u32>(c));
        std::push_heap(heap.begin(), heap.end(), std::greater<u64>());
    };
    for (i32 j = 0; j < G; ++j)
        for (i32 i = 0; i < G; ++i) {
            const bool sea = seam[ti(i * S + S / 2, j * S + S / 2)] != 0;
            if (sea || i == 0 || j == 0 || j == G - 1 || i == G - 1) {
                const std::size_t c = static_cast<std::size_t>(j * G + i);
                fill[c] = sea ? 0 : h[c] + 40; // the map's edges drain less readily than the sea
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
            fill[nc] = max_of(h[nc], fill[static_cast<std::size_t>(c)] + 1);
            recv[nc] = c;
            push(fill[nc], static_cast<i32>(nc));
        }
    }
    std::vector<i32> acc(n, 1), dist(n, 0);
    for (std::size_t k = order.size(); k-- > 0;) {
        const i32 c = order[k];
        if (recv[static_cast<std::size_t>(c)] >= 0) acc[static_cast<std::size_t>(recv[static_cast<std::size_t>(c)])] += acc[static_cast<std::size_t>(c)];
    }
    for (const i32 c : order)
        if (recv[static_cast<std::size_t>(c)] >= 0) dist[static_cast<std::size_t>(c)] = dist[static_cast<std::size_t>(recv[static_cast<std::size_t>(c)])] + 1;
    const i32 thr = max_of(150, static_cast<i32>(n / 350));
    std::vector<i32> up(n, 0);
    for (std::size_t c = 0; c < n; ++c)
        if (acc[c] >= thr && recv[c] >= 0) ++up[static_cast<std::size_t>(recv[c])];
    std::vector<i32> sources;
    for (std::size_t c = 0; c < n; ++c)
        if (acc[c] >= thr && up[c] == 0) sources.push_back(static_cast<i32>(c));
    std::sort(sources.begin(), sources.end(), [&](i32 a, i32 b) { return dist[static_cast<std::size_t>(a)] != dist[static_cast<std::size_t>(b)] ? dist[static_cast<std::size_t>(a)] > dist[static_cast<std::size_t>(b)] : a < b; });
    std::vector<i32> owner(n, -1);
    i32 best_mouth = -1;
    for (const i32 src : sources) {
        std::vector<i32> cells;
        i32 c = src;
        i32 join = -1;
        bool sea = false;
        while (c >= 0) {
            if (owner[static_cast<std::size_t>(c)] >= 0) {
                join = c;
                break;
            }
            cells.push_back(c);
            const i32 i = c % G, j = c / G;
            if (seam[ti(i * S + S / 2, j * S + S / 2)] != 0) {
                sea = true;
                break;
            }
            c = recv[static_cast<std::size_t>(c)];
        }
        if (cells.size() < 6) continue;
        River r;
        r.to_sea = sea;
        r.catchment = acc[static_cast<std::size_t>(cells.back())];
        std::vector<i64> qx, qy;
        for (const i32 cc : cells) {
            qx.push_back((cc % G) * S * 4 + S * 2);
            qy.push_back((cc / G) * S * 4 + S * 2);
        }
        if (join >= 0) {
            qx.push_back((join % G) * S * 4 + S * 2);
            qy.push_back((join / G) * S * 4 + S * 2);
        }
        // The cells' staircase straightened first (Douglas-Peucker at about a cell), so the smoothing below makes long
        // easy bends and the meanders come from the river's own wander, not a zig-zag of the cells.
        if (qx.size() > 2) {
            std::vector<u8> keep(qx.size(), 0);
            keep.front() = keep.back() = 1;
            std::vector<std::pair<std::size_t, std::size_t>> todo{{0, qx.size() - 1}};
            while (!todo.empty()) {
                const auto [a, b] = todo.back();
                todo.pop_back();
                if (b <= a + 1) continue;
                const i64 ldx = qx[b] - qx[a], ldy = qy[b] - qy[a];
                const i64 len = max_of<i64>(1, isqrt64(ldx * ldx + ldy * ldy));
                std::size_t worst = a + 1;
                i64 wd = -1;
                for (std::size_t q = a + 1; q < b; ++q) {
                    const i64 d = abs_of(ldx * (qy[q] - qy[a]) - ldy * (qx[q] - qx[a])) / len;
                    if (d > wd) {
                        wd = d;
                        worst = q;
                    }
                }
                if (wd <= S * 5) continue; // (a cell and a quarter, in quarter tiles)
                keep[worst] = 1;
                todo.emplace_back(a, worst);
                todo.emplace_back(worst, b);
            }
            std::vector<i64> kx, ky;
            for (std::size_t q = 0; q < qx.size(); ++q)
                if (keep[q] != 0) {
                    kx.push_back(qx[q]);
                    ky.push_back(qy[q]);
                }
            qx.swap(kx);
            qy.swap(ky);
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
        const u32 rid = static_cast<u32>(rivers.size());
        i64 s = 0;
        for (std::size_t k = 0; k + 1 < qx.size(); ++k) {
            const i64 ax = qx[k], ay = qy[k], bx = qx[k + 1], by = qy[k + 1];
            const i64 len = max_of<i64>(1, isqrt64((bx - ax) * (bx - ax) + (by - ay) * (by - ay)));
            for (i64 t = 0; t < len; t += 4) {
                const i64 x = ax + (bx - ax) * t / len, y = ay + (by - ay) * t / len;
                const std::size_t cell = static_cast<std::size_t>(clamp_of<i64>(y / (S * 4), 0, G - 1) * G + clamp_of<i64>(x / (S * 4), 0, G - 1));
                // Water a boat may use is three tiles wide at the least, so a barge never lies across a bank; a brook
                // stays a tile wide and too shallow for boats (carve_rivers).
                i32 wdt = static_cast<i32>(clamp_of<i64>(1 + isqrt64(acc[cell]) / 40, 1, 8));
                if (wdt == 2) wdt = 3;
                const i64 amp = (2 + wdt * 3) * 4; // (quarter tiles: a brook swings 5 tiles, a river of 3 eleven, the trunk two dozen)
                // Meanders at three lengths: a long swing, the bends (their size wandering too), a little irregularity.
                // (A bend's half wavelength about six widths, as rivers meander; its size wandering along the river.)
                const i64 swing = vnoise(s, rid, 400 + wdt * 120, 73) * (512 + vnoise(s, rid + 7, 260, 74) / 2) / 1024;
                const i64 off = (swing * 3 / 2 + vnoise(s, rid, 40 + wdt * 24, 71) * (640 + vnoise(s, rid + 3, 340, 75) * 3 / 8) / 1024 + vnoise(s, rid, 60, 72) / 8) * amp / 1024;
                const i64 nxv = -(by - ay) * 1024 / len, nyv = (bx - ax) * 1024 / len;
                const bool at_end = k + 2 >= qx.size() || k < 2;
                const i64 o = at_end ? 0 : off;
                r.px.push_back(static_cast<i32>(clamp_of<i64>(x + nxv * o / 1024, 0, N * 4 - 1)));
                r.py.push_back(static_cast<i32>(clamp_of<i64>(y + nyv * o / 1024, 0, N * 4 - 1)));
                r.width.push_back(wdt);
                s += 4;
            }
        }
        // The swung line smoothed (a moving mean over about three tiles each way, the ends kept): the offsets follow
        // each short segment's normal, which turns at the smoothed corners, and would fan out into a comb.
        if (r.px.size() > 16) {
            const std::size_t np = r.px.size();
            const i64 Wn = 6;
            std::vector<i32> sx(np), sy(np);
            for (std::size_t k = 0; k < np; ++k) {
                const i64 lo = max_of<i64>(0, static_cast<i64>(k) - Wn), hi = min_of<i64>(static_cast<i64>(np) - 1, static_cast<i64>(k) + Wn);
                const i64 hw = min_of(static_cast<i64>(k) - lo, hi - static_cast<i64>(k)); // symmetric, so the ends stay put
                i64 ax = 0, ay = 0;
                for (i64 q = static_cast<i64>(k) - hw; q <= static_cast<i64>(k) + hw; ++q) {
                    ax += r.px[static_cast<std::size_t>(q)];
                    ay += r.py[static_cast<std::size_t>(q)];
                }
                sx[k] = static_cast<i32>(ax / (2 * hw + 1));
                sy[k] = static_cast<i32>(ay / (2 * hw + 1));
            }
            r.px.swap(sx);
            r.py.swap(sy);
        }
        if (sea && !r.width.empty()) { // an estuary: the last stretch widens
            const i32 n_pts = static_cast<i32>(r.width.size());
            const i32 M = min_of(n_pts, static_cast<i32>(sc(110)));
            const i32 w_end = min_of(22, r.width.back() * 3 + 3);
            for (i32 k = n_pts - M; k < n_pts; ++k) {
                const i32 t = k - (n_pts - M);
                r.width[static_cast<std::size_t>(k)] = max_of(r.width[static_cast<std::size_t>(k)], r.width[static_cast<std::size_t>(n_pts - M)] + (w_end - r.width[static_cast<std::size_t>(n_pts - M)]) * t * t / (M * M));
            }
            if (best_mouth < 0 || r.catchment > rivers[static_cast<std::size_t>(best_mouth)].catchment) best_mouth = static_cast<i32>(rid);
        }
        for (const i32 cc : cells) owner[static_cast<std::size_t>(cc)] = static_cast<i32>(rid);
        const i32 n_pts = static_cast<i32>(r.px.size());
        r.level.assign(static_cast<std::size_t>(n_pts), kSea);
        i32 lv = -1, last_drop = -100;
        for (i32 k = 0; k < n_pts; ++k) {
            const i32 tx = clamp_of(r.px[static_cast<std::size_t>(k)] / 4, 0, N - 1), ty = clamp_of(r.py[static_cast<std::size_t>(k)] / 4, 0, N - 1);
            const i32 ground = hd[ci(tx, ty)] / 10 - 1;
            if (lv < 0) lv = max_of(kSea, ground);
            else if (ground < lv && k - last_drop >= 8) {
                lv -= ground < lv - 3 ? 2 : 1;
                last_drop = k;
            }
            r.level[static_cast<std::size_t>(k)] = max_of(lv, kSea);
        }
        if (join >= 0) {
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
            for (i32& l : r.level) l = max_of(l, meet);
            for (i32 k = n_pts - 1, want = meet; k >= 0; --k) {
                if (r.level[static_cast<std::size_t>(k)] <= want) break;
                r.level[static_cast<std::size_t>(k)] = want;
                if ((n_pts - 1 - k) % 8 == 7) ++want;
            }
        }
        rivers.push_back(std::move(r));
        if (rivers.size() >= 60) break;
    }
    if (best_mouth >= 0) {
        const River& r = rivers[static_cast<std::size_t>(best_mouth)];
        mouth_x = r.px.back() / 4;
        mouth_y = r.py.back() / 4;
    }
}

// Carve every river: water tiles, a bed, banks, and a valley whose width grows with the river:
// a brook in a narrow dell, the trunk in a broad flat floodplain.
void Gen::carve_rivers() {
    const std::size_t nc = hd.size();
    // (Small types: 7 bytes a tile, not 15. A squared distance here is at most 2 x 144^2 quarter tiles.)
    constexpr u16 kFar = 0xFFFF;
    std::vector<u16> best_d(nc, kFar);
    std::vector<i8> best_l(nc, 0);
    std::vector<u8> best_w(nc, 0);
    std::vector<i8> tile_level(mark.size(), -1);
    std::vector<u16> tile_d(mark.size(), kFar);
    std::vector<u8> tile_w(mark.size(), 0);
    for (const River& r : rivers) {
        // Points at most half a tile apart along the line as it swings (the meanders stretch it), so no stretch of
        // water breaks into separate pools.
        std::vector<i32> dpx, dpy, dw, dl;
        for (std::size_t k = 0; k < r.px.size(); ++k) {
            const i32 n_sub = k + 1 < r.px.size() ? max_of<i32>(1, max_of(abs_of(r.px[k + 1] - r.px[k]), abs_of(r.py[k + 1] - r.py[k])) / 2) : 1;
            for (i32 q = 0; q < n_sub; ++q) {
                dpx.push_back(k + 1 < r.px.size() ? r.px[k] + (r.px[k + 1] - r.px[k]) * q / n_sub : r.px[k]);
                dpy.push_back(k + 1 < r.px.size() ? r.py[k] + (r.py[k + 1] - r.py[k]) * q / n_sub : r.py[k]);
                dw.push_back(r.width[k]);
                dl.push_back(r.level[k]);
            }
        }
        for (std::size_t k = 0; k < dpx.size(); ++k) {
            const i32 px = dpx[k], py = dpy[k], wdt = dw[k], lv = dl[k];
            const i32 reach = wdt * 3 + 12;
            const i32 cx0 = max_of(0, px / 4 - reach), cx1 = min_of(N, px / 4 + reach + 1);
            const i32 cy0 = max_of(0, py / 4 - reach), cy1 = min_of(N, py / 4 + reach + 1);
            for (i32 y = cy0; y <= cy1; ++y)
                for (i32 x = cx0; x <= cx1; ++x) {
                    const i32 ddx = x * 4 - px, ddy = y * 4 - py;
                    const i32 d2 = ddx * ddx + ddy * ddy;
                    const std::size_t c = ci(x, y);
                    if (d2 < best_d[c] || (d2 == best_d[c] && lv < best_l[c])) {
                        best_d[c] = static_cast<u16>(d2);
                        best_l[c] = static_cast<i8>(lv);
                        best_w[c] = static_cast<u8>(wdt);
                    }
                    if (x < N && y < N) {
                        const i32 tdx = x * 4 + 2 - px, tdy = y * 4 + 2 - py;
                        const i32 t2 = tdx * tdx + tdy * tdy;
                        const std::size_t t = ti(x, y);
                        if (t2 * 4 <= max_of(wdt * wdt * 16, 40) && t2 < tile_d[t]) { // (a brook a tile wide still joins up on the diagonal)
                            tile_d[t] = static_cast<u16>(t2);
                            tile_level[t] = static_cast<i8>(lv);
                            tile_w[t] = static_cast<u8>(wdt);
                        }
                    }
                }
        }
    }
    for (std::size_t c = 0; c < nc; ++c) {
        if (best_d[c] == kFar) continue;
        const i32 d4 = static_cast<i32>(isqrt64(best_d[c]));
        const i32 lv = best_l[c], wdt = best_w[c];
        const i32 half4 = wdt * 2;
        const i32 plain4 = half4 + 2 + wdt * wdt * 2; // the floodplain: flat, a metre over the water
        i32 h = hd[c] / 10;
        if (d4 <= half4 - 2) h = lv - (wdt >= 3 ? 2 : wdt >= 2 ? 1 : 0); // (a brook's bed at its surface: no boat floats there)
        else if (d4 <= half4 + 2) h = min_of(h, lv);
        else if (d4 <= plain4) h = min_of(h, lv + 1);
        else h = min_of(h, lv + 1 + (d4 - plain4) / (wdt >= 4 ? 8 : 5)); // the valley's sides: steeper by a brook
        hd[c] = clamp_of(h, 0, 59) * 10;
    }
    brook.assign(mark.size(), 0);
    for (std::size_t t = 0; t < mark.size(); ++t)
        if (tile_level[t] >= 0) {
            brook[t] = tile_w[t] <= 1 ? 1 : 0;
            mark[t] |= kMarkWater;
            w->map.tile_at(static_cast<u32>(t)).water_level = static_cast<i8>(tile_level[t]);
        }
}

// Whole metres; no edge steeper than the core allows (lowering only, so the water stays put).
void Gen::settle_heights() {
    for (std::size_t c = 0; c < hd.size(); ++c) hd[c] = clamp_of((hd[c] + 5) / 10, 0, kMaxHeight);
    const i32 S = kMaxCornerStep;
    for (int pass = 0; pass < 3; ++pass) {
        for (i32 y = 0; y <= N; ++y)
            for (i32 x = 1; x <= N; ++x) hd[ci(x, y)] = min_of<i32>(hd[ci(x, y)], hd[ci(x - 1, y)] + S);
        for (i32 y = 0; y <= N; ++y)
            for (i32 x = N - 1; x >= 0; --x) hd[ci(x, y)] = min_of<i32>(hd[ci(x, y)], hd[ci(x + 1, y)] + S);
        for (i32 y = 1; y <= N; ++y)
            for (i32 x = 0; x <= N; ++x) hd[ci(x, y)] = min_of<i32>(hd[ci(x, y)], hd[ci(x, y - 1)] + S);
        for (i32 y = N - 1; y >= 0; --y)
            for (i32 x = 0; x <= N; ++x) hd[ci(x, y)] = min_of<i32>(hd[ci(x, y)], hd[ci(x, y + 1)] + S);
    }
}

void Gen::write_land() {
    Map& m = w->map;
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
    // Water tiles must sit over land lower than their surface. A brook's only down to its surface: water a tile wide
    // carries no boat (water night 5: boats keep to rivers three tiles wide and more), so it is not made deep enough for one.
    for (i32 y = 0; y < N; ++y)
        for (i32 x = 0; x < N; ++x) {
            Tile& t = m.tile(x, y);
            if (t.ground != static_cast<u8>(Ground::Water)) continue;
            const bool is_brook = !brook.empty() && brook[ti(x, y)] != 0 && (mark[ti(x, y)] & kMarkSea) == 0;
            const i32 floor = is_brook ? t.water_level : t.water_level - 1;
            i32 lo = 1 << 20;
            for (int k = 0; k < 4; ++k) lo = min_of(lo, hd[ci(x + (k & 1), y + (k >> 1))]);
            if (lo > floor)
                for (int k = 0; k < 4; ++k) {
                    const std::size_t c = ci(x + (k & 1), y + (k >> 1));
                    if (hd[c] > floor) hd[c] = floor;
                }
        }
    const i32 S = kMaxCornerStep;
    for (int pass = 0; pass < 2; ++pass) {
        for (i32 y = 0; y <= N; ++y)
            for (i32 x = 1; x <= N; ++x) hd[ci(x, y)] = min_of<i32>(hd[ci(x, y)], hd[ci(x - 1, y)] + S);
        for (i32 y = 0; y <= N; ++y)
            for (i32 x = N - 1; x >= 0; --x) hd[ci(x, y)] = min_of<i32>(hd[ci(x, y)], hd[ci(x + 1, y)] + S);
        for (i32 y = 1; y <= N; ++y)
            for (i32 x = 0; x <= N; ++x) hd[ci(x, y)] = min_of<i32>(hd[ci(x, y)], hd[ci(x, y - 1)] + S);
        for (i32 y = N - 1; y >= 0; --y)
            for (i32 x = 0; x <= N; ++x) hd[ci(x, y)] = min_of<i32>(hd[ci(x, y)], hd[ci(x, y + 1)] + S);
    }
    for (i32 y = 0; y <= N; ++y)
        for (i32 x = 0; x <= N; ++x) m.set_corner(x, y, clamp_of(hd[ci(x, y)], 0, kMaxHeight));
    std::vector<i32>().swap(hd); // (from here on the map's own corners: 67 MB less at 32 km)
}

i32 Gen::flatness(i32 x, i32 y, i32 r) const { // highest minus lowest corner round a tile (decimetres while the land is shaped, metres after)
    i32 lo = 1 << 20, hi = -(1 << 20);
    for (i32 j = max_of(0, y - r); j <= min_of(N, y + r); j += 2)
        for (i32 i = max_of(0, x - r); i <= min_of(N, x + r); i += 2) {
            const i32 h = hd.empty() ? w->map.corner(i, j) : hd[ci(i, j)];
            lo = min_of<i32>(lo, h);
            hi = max_of<i32>(hi, h);
        }
    return hi - lo;
}
bool Gen::wet_near(i32 x, i32 y, i32 r) const {
    for (i32 j = max_of(0, y - r); j < min_of(N, y + r + 1); ++j)
        for (i32 i = max_of(0, x - r); i < min_of(N, x + r + 1); ++i)
            if ((mark[ti(i, j)] & kMarkWater) != 0) return true;
    return false;
}

} // namespace wb::region_impl
