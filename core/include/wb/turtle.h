// A "turtle" for laying track: it stands on a track node (a tile edge
// midpoint), has a compass heading, and tells you which piece lies straight
// ahead. Pure geometry: it issues no commands itself. Used by the map
// generator, the stress test and the unit tests; bots can use it too.
#pragma once

#include "wb/track.h"
#include "wb/types.h"

namespace wb {

struct TurtleStep {
    i32 x = 0;          // tile
    i32 y = 0;
    Piece piece = kPieceNS;
    u32 dir = 0;        // direction of travel along the piece (see PieceRef)
};

struct Turtle {
    i32 hx = 0;      // node position in half-tile units (edge midpoints: exactly one of hx, hy is odd)
    i32 hy = 0;
    u32 heading = 0; // 0 N, 1 NE, 2 E, 3 SE, 4 S, 5 SW, 6 W, 7 NW

    // Standing on edge `e` of tile (x, y), facing `heading_in`.
    static Turtle at(i32 x, i32 y, Edge e, u32 heading_in) {
        Turtle t;
        t.hx = x * 2 + kEdgeHx[e];
        t.hy = y * 2 + kEdgeHy[e];
        t.heading = heading_in & 7u;
        return t;
    }

    void turn_left() { heading = (heading + 7u) & 7u; }
    void turn_right() { heading = (heading + 1u) & 7u; }

    // The piece straight ahead. False when no piece leaves this node in this
    // heading (a straight heading from the wrong kind of edge).
    bool peek(TurtleStep& out) const {
        static constexpr int kDx[8] = {0, 1, 2, 1, 0, -1, -2, -1};
        static constexpr int kDy[8] = {2, 1, 0, -1, -2, -1, 0, 1};
        const int dx = kDx[heading];
        const int dy = kDy[heading];
        // Twice the piece's midpoint, so that the tile is found without fractions.
        const i32 mx2 = hx * 2 + dx;
        const i32 my2 = hy * 2 + dy;
        const i32 tx = floor_div(mx2, 4);
        const i32 ty = floor_div(my2, 4);
        const int lx = hx - tx * 2;
        const int ly = hy - ty * 2;
        const int ex = lx + dx;
        const int ey = ly + dy;
        int entry = -1;
        int exit = -1;
        for (int e = 0; e < 4; ++e) {
            if (kEdgeHx[e] == lx && kEdgeHy[e] == ly) entry = e;
            if (kEdgeHx[e] == ex && kEdgeHy[e] == ey) exit = e;
        }
        if (entry < 0 || exit < 0 || entry == exit) return false;
        for (int p = 0; p < kPieceCount; ++p) {
            if (kPieceEndA[p] == entry && kPieceEndB[p] == exit) {
                out = TurtleStep{tx, ty, static_cast<Piece>(p), 0};
                return true;
            }
            if (kPieceEndB[p] == entry && kPieceEndA[p] == exit) {
                out = TurtleStep{tx, ty, static_cast<Piece>(p), 1};
                return true;
            }
        }
        return false;
    }

    // peek(), then move to the far end of that piece.
    bool advance(TurtleStep& out) {
        static constexpr int kDx[8] = {0, 1, 2, 1, 0, -1, -2, -1};
        static constexpr int kDy[8] = {2, 1, 0, -1, -2, -1, 0, 1};
        if (!peek(out)) return false;
        hx += kDx[heading];
        hy += kDy[heading];
        return true;
    }

private:
    static constexpr i32 floor_div(i32 a, i32 b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }
};

} // namespace wb
