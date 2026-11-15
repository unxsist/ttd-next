// What may stand where: the ground rules of docs/mechanics 01 (4.3 to 4.5) and the prices of
// 02 (4.8), as pure functions of the land. Shared by the planner of the build commands
// (build.cpp) and the drag tool (tool.cpp), so the tool never proposes what the command refuses.
#pragma once

#include "wb/balance.h"
#include "wb/command.h"
#include "wb/content.h"
#include "wb/map.h"
#include "wb/track.h"

namespace wb {

// Can a road and this track share a tile? Only as a level crossing: one straight piece at right
// angles across a straight road (edges S+N under an east-west piece, or E+W under north-south).
inline bool road_track_compatible(u16 road, u8 track) {
    if (track == 0 || road == 0) return true;
    const u8 e = road_edges(road);
    if (track == piece_bit(kPieceEW)) return e == ((1u << kEdgeS) | (1u << kEdgeN));
    if (track == piece_bit(kPieceNS)) return e == ((1u << kEdgeE) | (1u << kEdgeW));
    return false;
}

// Track across a road tile: a level crossing, on flat ground, at the ground's level.
inline bool level_crossing_ok(const Map& m, i32 x, i32 y, u16 road, u8 track_after, u8 formation, i32 level) {
    if (road == 0) return true;
    return road_track_compatible(road, track_after) && formation == kFormFlat && m.tile_low(x, y) == m.tile_high(x, y) && level == m.tile_low(x, y);
}

} // namespace wb

namespace wb::rules {

constexpr i32 kFreeEarthMm = 500;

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

// The formation a piece needs to run from height `from` at its entry node to `to` at its exit,
// both in half metres. A straight is level or climbs a whole metre, from whole metre to whole
// metre; a diagonal is level or climbs half a metre. False when the piece cannot do it.
inline bool formation_for_piece(Piece piece, u32 dir, i32 from, i32 to, u8& formation, i32& level) {
    const i32 base = min_of(from, to);
    if (base < 0) return false;
    level = base / 2;
    const u8 half = (base & 1) != 0 ? kFormHalf : static_cast<u8>(0);
    const i32 d = to - from;
    if (piece_is_straight(piece)) {
        if (half != 0 || (d != 0 && d != 2 && d != -2)) return false;
        if (d == 0) {
            formation = kFormFlat;
            return true;
        }
        const Edge exit_edge = dir == 0 ? kPieceEndB[piece] : kPieceEndA[piece];
        const Edge high = d > 0 ? exit_edge : opposite_edge(exit_edge);
        formation = static_cast<u8>(kFormRiseN + ((2 - high) & 3)); // kEdgeN -> RiseN, kEdgeE -> RiseE, kEdgeS -> RiseS, kEdgeW -> RiseW
        return true;
    }
    if (d == 0) {
        formation = static_cast<u8>(kFormFlat | half);
        return true;
    }
    if (d != 1 && d != -1) return false;
    u32 heading = kPieceHeading[piece][dir & 1u]; // 1 NE, 3 SE, 5 SW, 7 NW: it leans the way it climbs
    if (d < 0) heading = (heading + 4u) & 7u;
    const u8 kind = heading == 1 ? kFormTiltNE : (heading == 3 ? kFormTiltSE : (heading == 5 ? kFormTiltSW : kFormTiltNW));
    formation = static_cast<u8>(kind | half);
    return true;
}

// What a formation may carry: a one-metre rise one straight along it; a tilt the diagonals
// that run its way; a formation at a half level diagonals only.
constexpr bool formation_carries(u8 formation, u8 pieces) {
    const u8 straights = static_cast<u8>(piece_bit(kPieceNS) | piece_bit(kPieceEW));
    if ((formation & kFormHalf) != 0 && (pieces & straights) != 0) return false;
    switch (form_kind(formation)) {
    case kFormFlat: return true;
    case kFormRiseN:
    case kFormRiseS: return (formation & kFormHalf) == 0 && pieces == piece_bit(kPieceNS);
    case kFormRiseE:
    case kFormRiseW: return (formation & kFormHalf) == 0 && pieces == piece_bit(kPieceEW);
    case kFormTiltNE:
    case kFormTiltSW: return (pieces & ~(piece_bit(kPieceSE) | piece_bit(kPieceNW))) == 0;
    case kFormTiltSE:
    case kFormTiltNW: return (pieces & ~(piece_bit(kPieceNE) | piece_bit(kPieceSW))) == 0;
    default: return false;
    }
}

// A formation on the ground: every corner within 3 m of fill and 6 m of cut, clear of water.
// `h` are the heights of the land at the tile's four corners.
inline Fit fit_ground_on(const Tile& t, const i32 h[4], u8 formation, i32 level) {
    Fit f;
    const bool water = t.ground == static_cast<u8>(Ground::Water);
    int wet = 0;
    i32 worst_fill = 0;
    i32 worst_cut = 0;
    i64 moved = 0; // millimetres of fill and cut over the four corners
    bool in_water = false;
    for (int k = 0; k < 4; ++k) {
        const i32 fh = formation_corner_mm(formation, level, k);
        const i32 d = fh - h[k] * kLevelMm;
        // The first half metre at a corner is free (topsoil and ballast take it): a line over nearly
        // level land costs its pieces and shows no banks (docs/mechanics/19 4.1).
        f.d[k] = abs_of(d) <= kFreeEarthMm ? static_cast<i8>(0) : static_cast<i8>(clamp_of((d + (d >= 0 ? 500 : -500)) / kLevelMm, -127, 127));
        moved += max_of(0, abs_of(d) - kFreeEarthMm);
        worst_fill = max_of(worst_fill, d);
        worst_cut = max_of(worst_cut, -d);
        if (water && h[k] < t.water_level) ++wet;
        if (water && fh < (t.water_level + 1) * kLevelMm) in_water = true;
    }
    f.price = balance::kEarthUnit * moved / kLevelMm;
    if (wet == 4) {
        f.err = Err::WaterInTheWay;
    } else if (worst_fill > balance::kFillMax * kLevelMm) {
        f.err = Err::GroundTooLow;
        f.n1 = (worst_fill + kLevelMm - 1) / kLevelMm;
    } else if (worst_cut > balance::kCutMax * kLevelMm) {
        f.err = Err::GroundTooHigh;
        f.n1 = (worst_cut + kLevelMm - 1) / kLevelMm;
    } else if (wet > 0 && in_water) {
        f.err = Err::BankInWater;
        f.n1 = t.water_level;
    }
    return f;
}
inline Fit fit_ground(const Map& m, i32 x, i32 y, u8 formation, i32 level) {
    i32 h[4];
    corners_of(m, x, y, h);
    return fit_ground_on(m.tile(x, y), h, formation, level);
}

// A bridge deck at `level`: the ground at least a metre below it everywhere, clear of the
// water, and a kind that can stand that tall (kind_pref, or the cheapest that can).
inline Fit fit_deck_on(const Tile& t, const i32 h[4], const Content& content, i32 level, i32 kind_pref) {
    Fit f;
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
    if (t.road != 0 && level - highest < balance::kUnderRoad) { // headroom over a road (docs/mechanics/19 4.1)
        f.err = Err::NoClearance;
        f.n1 = level - highest;
        f.n2 = balance::kUnderRoad;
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

inline Fit fit_deck(const Map& m, const Content& content, i32 x, i32 y, i32 level, i32 kind_pref) {
    i32 h[4];
    corners_of(m, x, y, h);
    return fit_deck_on(m.tile(x, y), h, content, level, kind_pref);
}

// A tunnel at `level`: at least 3 m of ground over the floor at every corner, and 7 m under a
// road, a building or water (docs/mechanics/19 4.1; under track the planner checks its formation).
inline Fit fit_bore_on(const Tile& t, const i32 h[4], i32 level) {
    Fit f;
    i32 lowest = h[0];
    for (int k = 1; k < 4; ++k) lowest = min_of(lowest, h[k]);
    const bool built = t.ground == static_cast<u8>(Ground::Water) || t.road != 0 || (t.flags & kTileBlocked) != 0;
    const i32 need = built ? balance::kBoreHeadroom : balance::kBoreCoverMin;
    if (lowest - level < need) {
        f.err = Err::NoCover;
        f.n1 = lowest - level;
        f.n2 = need; // 3 m under open land, 7 m under a road, a building or water
        return f;
    }
    f.price = balance::kTunnelTile;
    return f;
}

inline Fit fit_bore(const Map& m, i32 x, i32 y, i32 level) {
    i32 h[4];
    corners_of(m, x, y, h);
    return fit_bore_on(m.tile(x, y), h, level);
}

// How many tiles beyond a bridge end must be straight track, for a bridge kind.
inline i32 abutment_tiles(const Content& content, u8 kind) {
    if (kind >= content.bridges.size()) return 1;
    return max_of(1, (content.bridges[kind].abutment_mm + kTileMm - 1) / kTileMm);
}

} // namespace wb::rules
