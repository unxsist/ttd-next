// Waybill simulation core: basic types, units and constants.
//
// Everything in namespace wb (outside wb::present) is deterministic: integers
// and fixed point only. See docs/core/design.md.
#pragma once

#include <cstddef>
#include <cstdint>

namespace wb {

using i8 = std::int8_t;
using i16 = std::int16_t;
using i32 = std::int32_t;
using i64 = std::int64_t;
using u8 = std::uint8_t;
using u16 = std::uint16_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;

// Which world a thing is on. One world today: the home county, 0. The id is in every command
// and on everything placed on a map, so that further worlds (docs/design/beyond.md, 4.4) are a
// new map in the same game, not a change of every record.
using WorldId = u8;
constexpr WorldId kHomeWorld = 0;


// ---- Units -----------------------------------------------------------------
// Time:    one tick is 1/30 s of game time at normal speed.
// Length:  millimetres (i32 for local distances, i64 for odometers).
// Height:  levels; one level is 1 m.
// Speed:   Q16.16 millimetres per tick ("speed_q"), or mm/s where stated.
constexpr i32 kTicksPerSecond = 30;
constexpr i32 kTileMm = 8000;      // one tile is 8 m square
constexpr i32 kHalfTileMm = 4000;
constexpr i32 kLevelMm = 1000;     // one height level is 1 m
constexpr i32 kStraightMm = 8000;  // straight track piece, edge midpoint to opposite edge midpoint
constexpr i32 kDiagonalMm = 5657;  // diagonal track piece, edge midpoint to adjacent edge midpoint

// Terrain rules (docs/core/design.md, "Terrain").
constexpr i32 kMaxCornerStep = 4;  // neighbouring corners differ by at most this many levels per tile edge
constexpr i32 kMaxHeight = 60;     // highest corner level
constexpr i32 kMaxMapSize = 4096;  // tiles per side (32.8 km: docs/core/api.md 21.5)

constexpr u32 kNoId = 0xFFFFFFFFu;

// ---- Small integer helpers (std::min/max avoided: Windows headers define macros) ----
template <class T>
constexpr T min_of(T a, T b) { return b < a ? b : a; }
template <class T>
constexpr T max_of(T a, T b) { return a < b ? b : a; }
template <class T>
constexpr T clamp_of(T v, T lo, T hi) { return v < lo ? lo : (hi < v ? hi : v); }
template <class T>
constexpr T abs_of(T v) { return v < 0 ? -v : v; }

// Floor of the square root of a non-negative 64-bit integer.
inline i64 isqrt64(i64 v) {
    if (v <= 0) return 0;
    u64 x = static_cast<u64>(v);
    u64 r = 0;
    u64 bit = static_cast<u64>(1) << 62;
    while (bit > x) bit >>= 2;
    while (bit != 0) {
        if (x >= r + bit) {
            x -= r + bit;
            r = (r >> 1) + bit;
        } else {
            r >>= 1;
        }
        bit >>= 2;
    }
    return static_cast<i64>(r);
}

// Speed conversions. speed_q is Q16.16 mm per tick.
constexpr i32 speed_q_from_mm_s(i64 mm_s) {
    return static_cast<i32>((mm_s * 65536) / kTicksPerSecond);
}
constexpr i32 mm_s_from_speed_q(i32 speed_q) {
    return static_cast<i32>((static_cast<i64>(speed_q) * kTicksPerSecond) >> 16);
}

} // namespace wb
