// What may stand where: the ground rules of docs/mechanics 01 (4.3 to 4.5) and the prices of
// 02 (4.8), as pure functions of the land. Shared by the planner of the build commands
// (build.cpp) and the drag tool (tool.cpp), so the tool never proposes what the command refuses.
#pragma once

#include "wb/balance.h"
#include "wb/command.h"
#include "wb/content.h"
#include "wb/map.h"
#include "wb/track.h"

namespace wb::rules {

struct Fit {
    Err err = Err::Ok;
    i32 n1 = 0;
    i32 n2 = 0;
    i64 price = 0; // earthworks, or the structure (without the track piece)
    int kind = 0;  // bridge kind chosen
    i8 d[4] = {0, 0, 0, 0};
};

inline void corners_of(const Map& m, i32 x, i32 y, i32 h[4]) {
    h[0] = m.corner(x, y);
    h[1] = m.corner(x + 1, y);
    h[2] = m.corner(x + 1, y + 1);
    h[3] = m.corner(x, y + 1);
}

constexpr i64 piece_price(Piece p) { return piece_is_straight(p) ? balance::kPriceStraight : balance::kPriceDiagonal; }

// The formation a straight piece needs to climb from `from_level` at its entry to `to_level`.
constexpr u8 formation_for(Edge exit_edge, i32 from_level, i32 to_level) {
    if (to_level == from_level) return kFormFlat;
    // It rises towards the exit when climbing, towards the entry when falling.
    const Edge high = to_level > from_level ? exit_edge : opposite_edge(exit_edge);
    return static_cast<u8>(kFormRiseN + ((2 - high) & 3)); // kEdgeN -> RiseN, kEdgeE -> RiseE, kEdgeS -> RiseS, kEdgeW -> RiseW
}

// A formation on the ground: every corner within 3 m of fill and 6 m of cut, clear of water.
inline Fit fit_ground(const Map& m, i32 x, i32 y, u8 formation, i32 level) {
    Fit f;
    i32 h[4];
    corners_of(m, x, y, h);
    const Tile& t = m.tile(x, y);
    const bool water = t.ground == static_cast<u8>(Ground::Water);
    int wet = 0;
    i32 worst_fill = 0;
    i32 worst_cut = 0;
    bool in_water = false;
    for (int k = 0; k < 4; ++k) {
        const i32 fh = formation_corner_level(formation, level, k);
        const i32 d = fh - h[k];
        f.d[k] = static_cast<i8>(clamp_of(d, -127, 127));
        f.price += balance::kEarthUnit * abs_of(d);
        worst_fill = max_of(worst_fill, d);
        worst_cut = max_of(worst_cut, -d);
        if (water && h[k] < t.water_level) ++wet;
        if (water && fh < t.water_level + 1) in_water = true;
    }
    if (wet == 4) {
        f.err = Err::WaterInTheWay;
    } else if (worst_fill > balance::kFillMax) {
        f.err = Err::GroundTooLow;
        f.n1 = worst_fill;
    } else if (worst_cut > balance::kCutMax) {
        f.err = Err::GroundTooHigh;
        f.n1 = worst_cut;
    } else if (wet > 0 && in_water) {
        f.err = Err::BankInWater;
        f.n1 = t.water_level;
    }
    return f;
}

// A bridge deck at `level`: the ground at least a metre below it everywhere, clear of the
// water, and a kind that can stand that tall (kind_pref, or the cheapest that can).
inline Fit fit_deck(const Map& m, const Content& content, i32 x, i32 y, i32 level, i32 kind_pref) {
    Fit f;
    i32 h[4];
    corners_of(m, x, y, h);
    const Tile& t = m.tile(x, y);
    const bool water = t.ground == static_cast<u8>(Ground::Water);
    i32 lowest = h[0];
    i32 highest = h[0];
    for (int k = 1; k < 4; ++k) {
        lowest = min_of(lowest, h[k]);
        highest = max_of(highest, h[k]);
    }
    const i32 pier = level - lowest;
    if (level - highest < 1) {
        f.err = Err::GroundTooHigh;
        f.n1 = highest - level;
        return f;
    }
    if (water && level < t.water_level + balance::kUnderWater) {
        f.err = Err::NoClearance;
        f.n1 = level - t.water_level;
        return f;
    }
    if (pier > balance::kDeckHeightMax || content.bridges.empty()) {
        f.err = Err::BridgeTooHigh;
        f.n1 = pier;
        f.n2 = balance::kDeckHeightMax;
        return f;
    }
    int best = -1;
    i64 best_price = 0;
    i32 tallest = 0;
    for (std::size_t k = 0; k < content.bridges.size(); ++k) {
        const BridgeKind& b = content.bridges[k];
        tallest = max_of(tallest, b.max_height);
        if (kind_pref >= 0 && static_cast<int>(k) != kind_pref) continue;
        if (pier > b.max_height) continue;
        i64 price = b.price_tile + static_cast<i64>(b.price_level) * pier;
        if (water) price = price * balance::kWaterFactorPercent / 100;
        if (best < 0 || price < best_price) {
            best = static_cast<int>(k);
            best_price = price;
        }
    }
    if (best < 0) {
        f.err = Err::BridgeTooHigh;
        f.n1 = pier;
        f.n2 = kind_pref >= 0 && kind_pref < static_cast<i32>(content.bridges.size()) ? content.bridges[static_cast<std::size_t>(kind_pref)].max_height : tallest;
        return f;
    }
    f.kind = best;
    f.price = best_price;
    return f;
}

// A tunnel at `level`: at least 3 m of ground over the floor at every corner.
inline Fit fit_bore(const Map& m, i32 x, i32 y, i32 level) {
    Fit f;
    i32 h[4];
    corners_of(m, x, y, h);
    const Tile& t = m.tile(x, y);
    i32 lowest = h[0];
    for (int k = 1; k < 4; ++k) lowest = min_of(lowest, h[k]);
    if (lowest - level < balance::kBoreCoverMin) {
        f.err = Err::NoCover;
        f.n1 = lowest - level;
        return f;
    }
    if (t.ground == static_cast<u8>(Ground::Water) && lowest - level < balance::kBoreHeadroom) {
        f.err = Err::WaterInTheWay;
        return f;
    }
    f.price = balance::kTunnelTile;
    return f;
}

// How many tiles beyond a bridge end must be straight track, for a bridge kind.
inline i32 abutment_tiles(const Content& content, u8 kind) {
    if (kind >= content.bridges.size()) return 1;
    return max_of(1, (content.bridges[kind].abutment_mm + kTileMm - 1) / kTileMm);
}

} // namespace wb::rules
