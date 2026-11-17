// Building tools (wb/tool.h). They read the map and return commands; they change nothing.
#include "wb/tool.h"

#include <algorithm>
#include <array>
#include <functional>
#include <map>
#include <queue>
#include <vector>

#include "build_rules.h"

namespace wb::tool {

Node nearest_node(i32 x_mm, i32 y_mm) {
    // Nodes lie on a diagonal lattice: of the four edge midpoints of the tile under the point,
    // take the nearest.
    const i32 tx = x_mm >= 0 ? x_mm / kTileMm : -((-x_mm + kTileMm - 1) / kTileMm);
    const i32 ty = y_mm >= 0 ? y_mm / kTileMm : -((-y_mm + kTileMm - 1) / kTileMm);
    const i32 lx = x_mm - tx * kTileMm;
    const i32 ly = y_mm - ty * kTileMm;
    Node best;
    i64 best_d = -1;
    for (int e = 0; e < 4; ++e) {
        const i64 dx = lx - kEdgeHx[e] * kHalfTileMm;
        const i64 dy = ly - kEdgeHy[e] * kHalfTileMm;
        const i64 d = dx * dx + dy * dy;
        if (best_d < 0 || d < best_d) {
            best_d = d;
            best.hx = tx * 2 + kEdgeHx[e];
            best.hy = ty * 2 + kEdgeHy[e];
        }
    }
    return best;
}

namespace {

struct RouteStep {
    i32 x = 0;
    i32 y = 0;
    Piece piece = kPieceNS;
    u32 dir = 0;
    Node to; // the node it ends at
};

bool node_ok(Node n) { return ((n.hx ^ n.hy) & 1) != 0; }
bool node_on_ns_track(Node n) { return (n.hx & 1) != 0; } // the midpoint of a south or north edge

// One piece from node `at` by the move (mx, my): (0, +-2) and (+-2, 0) are straights, (+-1, +-1) diagonals.
bool step_from(Node at, i32 mx, i32 my, RouteStep& out) {
    const bool horizontal_edge = node_on_ns_track(at);
    Edge entry = kEdgeS;
    Edge exit_edge = kEdgeN;
    if (mx == 0) {
        if (!horizontal_edge) return false;
        out.x = (at.hx - 1) / 2;
        out.y = my > 0 ? at.hy / 2 : at.hy / 2 - 1;
        entry = my > 0 ? kEdgeS : kEdgeN;
        exit_edge = my > 0 ? kEdgeN : kEdgeS;
    } else if (my == 0) {
        if (horizontal_edge) return false;
        out.y = (at.hy - 1) / 2;
        out.x = mx > 0 ? at.hx / 2 : at.hx / 2 - 1;
        entry = mx > 0 ? kEdgeW : kEdgeE;
        exit_edge = mx > 0 ? kEdgeE : kEdgeW;
    } else if (horizontal_edge) {
        out.x = (at.hx - 1) / 2;
        out.y = my > 0 ? at.hy / 2 : at.hy / 2 - 1;
        entry = my > 0 ? kEdgeS : kEdgeN;
        exit_edge = mx > 0 ? kEdgeE : kEdgeW;
    } else {
        out.y = (at.hy - 1) / 2;
        out.x = mx > 0 ? at.hx / 2 : at.hx / 2 - 1;
        entry = mx > 0 ? kEdgeW : kEdgeE;
        exit_edge = my > 0 ? kEdgeN : kEdgeS;
    }
    for (int p = 0; p < kPieceCount; ++p) {
        if (kPieceEndA[p] == entry && kPieceEndB[p] == exit_edge) {
            out.piece = static_cast<Piece>(p);
            out.dir = 0;
        } else if (kPieceEndB[p] == entry && kPieceEndA[p] == exit_edge) {
            out.piece = static_cast<Piece>(p);
            out.dir = 1;
        }
    }
    out.to.hx = at.hx + mx;
    out.to.hy = at.hy + my;
    return true;
}

// The dogleg from a to b: a run along an axis and a run at 45 degrees to it, in either
// order. False when no such route joins the two nodes.
bool dogleg(Node a, Node b, bool diagonal_first, std::vector<RouteStep>& out) {
    out.clear();
    const i32 dx = b.hx - a.hx;
    const i32 dy = b.hy - a.hy;
    const i32 ax = abs_of(dx);
    const i32 ay = abs_of(dy);
    const bool along_x = ax >= ay;
    const i32 diagonals = along_x ? ay : ax;
    const i32 straights = (along_x ? ax - ay : ay - ax) / 2;
    const i32 sx = dx > 0 ? 1 : -1;
    const i32 sy = dy > 0 ? 1 : -1;
    Node at = a;
    for (int part = 0; part < 2; ++part) {
        const bool diagonal = (part == 0) == diagonal_first;
        const i32 count = diagonal ? diagonals : straights;
        for (i32 k = 0; k < count; ++k) {
            RouteStep st;
            const bool fits = diagonal ? step_from(at, sx, sy, st) : step_from(at, along_x ? 2 * sx : 0, along_x ? 0 : 2 * sy, st);
            if (!fits) return false;
            out.push_back(st);
            at = st.to;
        }
    }
    return at.hx == b.hx && at.hy == b.hy && !out.empty();
}

// Three runs from a to b: `form` 0 is straight (k pieces), all the diagonals, straight (the
// rest); form 1 is diagonal (k), all the straights, diagonal (the rest). k = 0 or k = all give
// the two doglegs. Used to bring the straight run onto a road, so that it crosses it square.
bool three_runs(Node a, Node b, int form, i32 k, std::vector<RouteStep>& out) {
    out.clear();
    const i32 dx = b.hx - a.hx;
    const i32 dy = b.hy - a.hy;
    const bool along_x = abs_of(dx) >= abs_of(dy);
    const i32 diagonals = along_x ? abs_of(dy) : abs_of(dx);
    const i32 straights = (along_x ? abs_of(dx) - abs_of(dy) : abs_of(dy) - abs_of(dx)) / 2;
    const i32 sx = dx > 0 ? 1 : -1;
    const i32 sy = dy > 0 ? 1 : -1;
    const i32 first = form == 0 ? straights : diagonals;
    if (k < 0 || k > first) return false;
    const struct {
        bool diagonal;
        i32 count;
    } runs[3] = {{form != 0, k}, {form == 0, form == 0 ? diagonals : straights}, {form != 0, first - k}};
    Node at = a;
    for (const auto& run : runs) {
        for (i32 i = 0; i < run.count; ++i) {
            RouteStep st;
            const bool fits = run.diagonal ? step_from(at, sx, sy, st) : step_from(at, along_x ? 2 * sx : 0, along_x ? 0 : 2 * sy, st);
            if (!fits) return false;
            out.push_back(st);
            at = st.to;
        }
    }
    return at.hx == b.hx && at.hy == b.hy && !out.empty();
}

// Does the route cross a road anywhere but square, on flat ground?
bool crosses_road_badly(const Map& m, const std::vector<RouteStep>& steps, bool bridge = false) {
    for (const RouteStep& st : steps) {
        if (!m.has_tile(st.x, st.y)) continue;
        const Tile& t = m.tile(st.x, st.y);
        if (t.road == 0) continue;
        if (bridge) { // night 5: over it on a deck, which is straight: no diagonal on a road tile
            if (!piece_is_straight(st.piece)) return true;
            continue;
        }
        if (!road_track_compatible(t.road, static_cast<u8>(t.track | piece_bit(st.piece))) || m.tile_low(st.x, st.y) != m.tile_high(st.x, st.y)) return true;
    }
    return false;
}

// When the dogleg crosses a road badly, the three-run shape nearest to it that crosses every
// road square (the player drags across a street and the tool lays a level crossing).
void square_to_roads(const Map& m, Node from, Node end, bool diagonal_first, std::vector<RouteStep>& steps, bool bridge = false) {
    if (!crosses_road_badly(m, steps, bridge)) return;
    const i32 dx = end.hx - from.hx;
    const i32 dy = end.hy - from.hy;
    const bool along_x = abs_of(dx) >= abs_of(dy);
    const i32 diagonals = along_x ? abs_of(dy) : abs_of(dx);
    const i32 straights = (along_x ? abs_of(dx) - abs_of(dy) : abs_of(dy) - abs_of(dx)) / 2;
    // The wanted dogleg is form 0 with k = straights (straight first) or form 1 with k = diagonals.
    const int form0 = diagonal_first ? 1 : 0;
    const i32 k0 = diagonal_first ? diagonals : straights;
    std::vector<RouteStep> trial;
    const i32 most = max_of(straights, diagonals);
    for (i32 off = 0; off <= most; ++off) {
        for (int f = 0; f < 2; ++f) {
            const int form = f == 0 ? form0 : 1 - form0;
            const i32 kmax = form == 0 ? straights : diagonals;
            const i32 kwant = form == form0 ? k0 : (form == 0 ? 0 : 0);
            for (const i32 k : {kwant - off, kwant + off}) {
                if (k < 0 || k > kmax || (off == 0 && k != kwant - off)) continue;
                if (three_runs(from, end, form, k, trial) && !crosses_road_badly(m, trial, bridge)) {
                    steps = trial;
                    return;
                }
            }
        }
    }
}

// The dogleg in the wanted shape, else in the other; to `to`, else to the nearest node a dogleg reaches.
bool route_between(Node from, Node to, bool diagonal_first, std::vector<RouteStep>& out, Node& reached) {
    if (!node_ok(from)) return false;
    i64 best = -1;
    std::vector<RouteStep> trial;
    for (i32 oy = -3; oy <= 3; ++oy) {
        for (i32 ox = -3; ox <= 3; ++ox) {
            const Node cand{to.hx + ox, to.hy + oy};
            const i64 d = static_cast<i64>(ox) * ox + static_cast<i64>(oy) * oy;
            if (!node_ok(cand) || (best >= 0 && d >= best)) continue;
            if (dogleg(from, cand, diagonal_first, trial) || dogleg(from, cand, !diagonal_first, trial)) {
                best = d;
                out = trial;
                reached = cand;
            }
        }
    }
    return best >= 0;
}

// The height, in half metres, of track that already ends at (or runs through) a node, or -1.
i32 track_h2_at(const Map& m, Node n) {
    const bool horizontal_edge = node_on_ns_track(n);
    for (int side = 0; side < 2; ++side) {
        i32 x = 0;
        i32 y = 0;
        Edge e = kEdgeS;
        if (horizontal_edge) {
            x = (n.hx - 1) / 2;
            y = side == 0 ? n.hy / 2 : n.hy / 2 - 1;
            e = side == 0 ? kEdgeS : kEdgeN;
        } else {
            y = (n.hy - 1) / 2;
            x = side == 0 ? n.hx / 2 : n.hx / 2 - 1;
            e = side == 0 ? kEdgeW : kEdgeE;
        }
        if (!m.has_tile(x, y)) continue;
        const Tile& t = m.tile(x, y);
        for (int p = 0; p < kPieceCount; ++p)
            if ((t.track & (1u << p)) != 0 && (kPieceEndA[p] == e || kPieceEndB[p] == e)) return formation_edge_mm(t.formation, t.formation_level, e) / 500;
        const Piece along = horizontal_edge ? kPieceNS : kPieceEW;
        if (t.bridge != kAxisNone && axis_piece(t.bridge) == along) return t.bridge_level * 2;
        if (t.tunnel != kAxisNone && axis_piece(t.tunnel) == along) return t.tunnel_level * 2;
    }
    return -1;
}

// ---- Relaying the company's own track (docs/mechanics/19 4.5) ------------------------------------

// The height (half metres) at which track on tile t meets its edge e, on any layer, or -1.
i32 meets_h2(const Tile& t, Edge e) {
    for (int p = 0; p < kPieceCount; ++p)
        if ((t.track & (1u << p)) != 0 && (kPieceEndA[p] == e || kPieceEndB[p] == e)) return formation_edge_mm(t.formation, t.formation_level, e) / 500;
    const Piece along = (e == kEdgeN || e == kEdgeS) ? kPieceNS : kPieceEW;
    if (t.bridge != kAxisNone && axis_piece(t.bridge) == along) return t.bridge_level * 2;
    if (t.tunnel != kAxisNone && axis_piece(t.tunnel) == along) return t.tunnel_level * 2;
    return -1;
}

// The tile's only surface piece, when it has exactly one, else -1.
int lone_piece(const Tile& t) {
    int found = -1;
    for (int p = 0; p < kPieceCount; ++p)
        if ((t.track & (1u << p)) != 0) {
            if (found >= 0) return -1;
            found = p;
        }
    return found;
}

// From tile (x, y)'s edge `out`, where the track will now meet it at h2 (half metres), along the plain
// line beyond: each tile relaid towards its old heights, as steeply as track climbs, until the new
// heights meet the old. Appends relay items. False when the line forks, belongs to another company,
// carries a station or depot, joins a bridge or a tunnel at another level, or has not met within
// `most` tiles, or a tile's new formation would not fit its ground.
bool ramp_out(const Map& m, i32 x, i32 y, Edge out, i32 h2, u8 company, std::vector<TrackItem>& items, i32 most = 48) {
    for (i32 k = 0; k < most; ++k) {
        const i32 nx = x + kEdgeDx[out];
        const i32 ny = y + kEdgeDy[out];
        if (!m.has_tile(nx, ny)) return true;
        const Tile& t = m.tile(nx, ny);
        const Edge in = opposite_edge(out);
        const i32 old_in = meets_h2(t, in);
        if (old_in < 0 || old_in == h2) return true; // nothing joins there, or it already meets
        const int p = lone_piece(t);
        if (p < 0 || t.owner != company || t.station != 0 || t.depot != 0 || t.formation == kFormNone || (kPieceEndA[p] != in && kPieceEndB[p] != in)) return false;
        const u32 dir = kPieceEndA[p] == in ? 0u : 1u;
        const Edge ex = dir == 0 ? kPieceEndB[p] : kPieceEndA[p];
        const i32 old_ex = formation_edge_mm(t.formation, t.formation_level, ex) / 500;
        const i32 climb = piece_is_straight(static_cast<Piece>(p)) ? 2 : 1;
        const i32 new_ex = h2 + clamp_of(old_ex - h2, -climb, climb);
        u8 formation = kFormFlat;
        i32 level = 0;
        if (!rules::formation_for_piece(static_cast<Piece>(p), dir, h2, new_ex, formation, level)) return false;
        if (rules::fit_ground(m, nx, ny, formation, level).err != Err::Ok) return false;
        TrackItem it;
        it.x = nx;
        it.y = ny;
        it.piece = static_cast<u8>(p);
        it.formation = formation;
        it.level = static_cast<i8>(level);
        it.rail = rail_of(t, kLayerSurface);
        it.relay = true;
        items.push_back(it);
        x = nx;
        y = ny;
        out = ex;
        h2 = new_ex;
    }
    return false;
}

// Tile (x, y), a plain line of the company's that climbs, laid level at h2 (half metres, even) with
// the ramps either side re-profiled: the items for the ramps (not the tile itself). False when that
// cannot be done within the gradient.
bool level_tile(const Map& m, i32 x, i32 y, i32 h2, u8 company, std::vector<TrackItem>& ramps) {
    const Tile& t = m.tile(x, y);
    const int p = lone_piece(t);
    if (p < 0 || t.owner != company || t.formation == kFormNone || (h2 & 1) != 0) return false;
    return ramp_out(m, x, y, kPieceEndA[p], h2, company, ramps) && ramp_out(m, x, y, kPieceEndB[p], h2, company, ramps);
}

constexpr i64 kBadCost = 100000000; // a tile nothing fits on: the route still comes out, and the plan says why
constexpr i64 kParallelCost = 250;
constexpr i64 kTwinCost = 20000;    // the double track's second line off the first one's level  // a tile off the level of the parallel track beside it (match_parallel)

// What the profile needs to know of each step's tile, gathered once.
struct StepInfo {
    const Tile* t = nullptr;
    bool blocked = false;   // a building
    bool road_deck = false; // a road bridge: nothing else crosses there
    u8 force = 0;           // Force, or 0
    i32 par_in = -1;        // the parallel track beside it (match_parallel): its height at this step's
    i32 par_out = -1;       // entry and exit, half metres; -1 none
    i32 h[4] = {0, 0, 0, 0}; // the land at its corners
    bool flat = false;       // all four corners at one height (a level crossing needs it)
    u8 abut = kAxisNone;     // an existing bridge's abutment stands here: only straight track along its axis
    i64 buy = 0;             // buy_buildings: the price of the town's building on this tile (0: none, or not buyable)
    bool twin = false;       // par_in/out are the double track's first line: keeping level with it matters much more
    bool no_level_road = false; // night 5 (bridge_roads): a road here is crossed over or under, not on the level
    i32 relay_h2 = -1;       // the company's climbing track here is relaid level at this height (half metres) for
                             // the route's first or last piece (a branch from it, a join onto it); -1 no
};

struct Choice {
    i64 cost = kBadCost;
    u8 layer = kLayerSurface;
    u8 kind = 0;
    bool wants_structure = false; // the ground cannot carry it, and a straight bridge or tunnel could
};

// What profile_route found: the command, how good it is, and where it needed a straight
// structure on a diagonal (for drag_track's bends, docs/mechanics/19 4.2).
struct Profiled {
    Command c;
    i64 score = 0;
    i32 bad = 0;                  // tiles nothing fits on
    std::vector<u8> bad_at;       // per step: nothing fits it
    std::vector<i32> h2;          // per node (steps + 1): the line's height, half metres
    std::vector<std::pair<i32, i32>> stretches; // runs of diagonal steps (first, last) that want a bridge or a tunnel
};

// The cheapest way to carry one step over its tile, entering at height `a` and leaving at
// `a + d`, both in half metres (a straight climbs a whole metre, a diagonal half a one).
// docs/mechanics/19 4.1: on the ground wherever a bank or a cutting can carry it; a bridge only
// where the ground (or water) is too far below or the surface is taken (a road it cannot cross
// on the level, track at another level); a tunnel only where the ground is too far above or the
// surface is built on. So the tool never tunnels under a meadow it could cut through.
Choice choose(const Map& /*m*/, const Content& content, const RouteStep& st, const StepInfo& si, i32 a, i32 d, bool deck_allowed, i32 kind_pref) {
    Choice best;
    u8 formation = kFormFlat;
    i32 level = 0;
    if (a > 2 * kMaxHeight || a + d > 2 * kMaxHeight || !rules::formation_for_piece(st.piece, st.dir, a, a + d, formation, level)) return best;
    const Tile& t = *si.t;
    const bool straight = piece_is_straight(st.piece);
    const bool road_ok = t.road == 0 || (!si.no_level_road && road_track_compatible(t.road, static_cast<u8>(t.track | piece_bit(st.piece))) && formation == kFormFlat && si.flat && level == si.h[0]);
    const i32 base_mm = min_of(a, a + d) * 500;
    const i32 top_mm = max_of(a, a + d) * 500;
    const i64 piece = rules::piece_price(st.piece);
    const Force force = static_cast<Force>(si.force);
    bool too_low = false;  // a bridge may be considered
    bool too_high = false; // a tunnel may be considered
    i64 surface = kBadCost;
    if (si.relay_h2 >= 0) { // the tile's track relaid level: only here, at that height
        if (d == 0 && a == si.relay_h2) {
            const rules::Fit fit = rules::fit_ground_on(t, si.h, kFormFlat, level);
            i64 relaid = 0;
            for (int p = 0; p < kPieceCount; ++p)
                if ((t.track & (1u << p)) != 0) relaid += rules::piece_price(static_cast<Piece>(p)) * balance::kRelayPercent / 100;
            if (fit.err == Err::Ok) best.cost = piece + relaid + fit.price;
        }
        return best;
    }
    if (t.formation != kFormNone) {
        const bool have = (t.track & piece_bit(st.piece)) != 0;
        const bool fits = t.formation == formation && t.formation_level == level && rules::formation_carries(formation, static_cast<u8>(t.track | piece_bit(st.piece)));
        if (fits && road_ok && (have || (t.station == 0 && t.depot == 0))) surface = have ? 0 : piece;
        if (si.abut != kAxisNone && (t.track | piece_bit(st.piece)) != piece_bit(axis_piece(si.abut))) surface = kBadCost; // a bridge's abutment: straight on only
        too_low = base_mm - formation_top_mm(t.formation, t.formation_level) >= balance::kUnderRail * kLevelMm; // it can cross over what is there
        too_high = t.formation_level * kLevelMm - top_mm >= balance::kBoreHeadroom * kLevelMm;                  // ... or under it
    } else {
        const rules::Fit fit = rules::fit_ground_on(t, si.h, formation, level);
        const bool under = t.bridge == kAxisNone || t.bridge_level * kLevelMm - top_mm >= balance::kUnderRail * kLevelMm;
        const bool over = t.tunnel == kAxisNone || base_mm - t.tunnel_level * kLevelMm >= balance::kBoreHeadroom * kLevelMm;
        if (fit.err == Err::Ok && under && over && (!si.blocked || si.buy > 0) && road_ok) surface = piece + fit.price + si.buy;
        if (si.abut != kAxisNone && st.piece != axis_piece(si.abut)) surface = kBadCost;
        const bool road_blocks = t.road != 0 && !road_ok; // a road it cannot cross on the level
        too_low = fit.err == Err::GroundTooLow || fit.err == Err::WaterInTheWay || fit.err == Err::BankInWater || road_blocks;
        too_high = fit.err == Err::GroundTooHigh || si.blocked || road_blocks;
    }
    if (surface < kBadCost && !si.twin && si.par_in >= 0 && (si.par_in != a || si.par_out != a + d)) surface += kParallelCost;
    if (force != Force::Bridge && force != Force::Tunnel) {
        best.cost = surface;
        best.layer = kLayerSurface;
    }
    best.wants_structure = surface >= kBadCost && (too_low || too_high);
    if (force == Force::Ground || !straight || d != 0 || (a & 1) != 0) return best; // decks and bores: straight, level, at whole metres
    const i32 metres = a / 2;
    const u8 axis = st.piece == kPieceNS ? kAxisNS : kAxisEW;
    // On a bridge.
    if (force != Force::Tunnel) {
        if (t.bridge != kAxisNone) {
            if (t.bridge == axis && t.bridge_level == metres && best.cost > 0) {
                best.cost = 0;
                best.layer = kLayerBridge;
                best.kind = t.bridge_kind;
            }
        } else if (deck_allowed && !si.blocked && !si.road_deck && (too_low || force == Force::Bridge)) {
            const rules::Fit fit = rules::fit_deck_on(t, si.h, content, metres, kind_pref);
            const bool clear = t.formation == kFormNone || metres * kLevelMm - formation_top_mm(t.formation, t.formation_level) >= balance::kUnderRail * kLevelMm;
            if (fit.err == Err::Ok && clear && piece + fit.price < best.cost) {
                best.cost = piece + fit.price;
                best.layer = kLayerBridge;
                best.kind = static_cast<u8>(fit.kind);
            } else if (force == Force::Bridge && best.layer != kLayerBridge) { // the player's bridge: the plan says why not
                best.layer = kLayerBridge;
                best.kind = static_cast<u8>(fit.kind);
            }
        }
    }
    // In a tunnel.
    if (force != Force::Bridge) {
        if (t.tunnel != kAxisNone) {
            if (t.tunnel == axis && t.tunnel_level == metres && best.cost > 0) {
                best.cost = 0;
                best.layer = kLayerTunnel;
            }
        } else if (too_high || force == Force::Tunnel) {
            const rules::Fit fit = rules::fit_bore_on(t, si.h, metres);
            const bool clear = t.formation == kFormNone || t.formation_level * kLevelMm - top_mm >= balance::kBoreHeadroom * kLevelMm;
            // Only where the land itself stands too high for a cutting (docs/mechanics/19 4.1): never a
            // cutting dug on level land to pass under a house, a road or a line (go round, cross on the
            // level, or bridge it). The player may still ask for one (force).
            const i32 highest = max_of(max_of(si.h[0], si.h[1]), max_of(si.h[2], si.h[3]));
            const bool natural = (highest - metres) > balance::kCutMax;
            // Never under houses unless the player asks (a line into a village ends at its edge; the
            // player who wants the tunnel forces it).
            if (fit.err == Err::Ok && clear && ((natural && !si.blocked) || force == Force::Tunnel) && piece + fit.price < best.cost) {
                best.cost = piece + fit.price;
                best.layer = kLayerTunnel;
            } else if (force == Force::Tunnel && best.layer != kLayerTunnel) {
                best.layer = kLayerTunnel;
            }
        }
    }
    return best;
}

} // namespace

namespace {
constexpr i32 kCurveSizesTrackM[3] = {100, 200, 400};  // night 5: tight, normal, wide (the tight one is the least the corner allows)
constexpr i32 kCurveSizesGuideM[3] = {400, 800, 1600};
const i32* curve_sizes_of(const DragOptions& o) { return o.curve_size == 0 ? (o.elevated || o.rail == kRailMaglev ? kCurveSizesGuideM : kCurveSizesTrackM) : nullptr; }
} // namespace

i32 curve_size_m(bool guideway, i32 size) { return (guideway ? kCurveSizesGuideM : kCurveSizesTrackM)[clamp_of(size, 1, 3) - 1]; }

std::vector<TrackCurve> fit_curves(const Map& map, std::vector<PieceRef>& route, Layer layer, i32 radius_m, i32 least_mm, const std::vector<Node>* skip, const i32* sizes_m,
                                   i32 start_less, i32 end_less) {
    std::vector<TrackCurve> out;
    const std::size_t n = route.size();
    if (n < 2) return out;
    // The nodes: node[k] is where piece k begins, node[n] where the last ends.
    const auto node_of = [&](PieceRef r, bool exit_node) {
        const u32 ti = ref_tile(r);
        const Edge e = exit_node ? ref_exit_edge(r) : ref_entry_edge(r);
        return Node{map.tile_x(ti) * 2 + kEdgeHx[e], map.tile_y(ti) * 2 + kEdgeHy[e]};
    };
    std::vector<std::size_t> bends; // k: a bend at node k (between piece k-1 and piece k)
    for (std::size_t k = 1; k < n; ++k)
        if (ref_heading(route[k]) != ref_heading(route[k - 1])) bends.push_back(k);
    if (bends.empty()) return out;
    std::vector<PieceRef> result;
    std::size_t done = 0; // route[0, done) are settled; node `done` is where the last curve (or the start) ends
    for (std::size_t b = 0; b < bends.size(); ++b) {
        const std::size_t k = bends[b];
        if (k < done) continue; // inside the last curve's staircase
        const u32 hin = ref_heading(route[k - 1]);
        const u32 hout = ref_heading(route[k]);
        const std::size_t next = b + 1 < bends.size() ? bends[b + 1] : n;
        // Room: back to the last curve's end, and halfway to the next bend (all the way to the end).
        const i64 step_in = (hin & 1) != 0 ? 5656854 : 8000000; // nm/1000: micrometres
        const i64 step_out = (hout & 1) != 0 ? 5656854 : 8000000;
        const i64 room_in = max_of<i64>(0, static_cast<i64>(k - done) - (done == 0 ? start_less : 0)) * step_in;
        const i64 room_out = max_of<i64>(0, static_cast<i64>(b + 1 < bends.size() ? (next - k) / 2 : next - k) - (b + 1 < bends.size() ? 0 : end_less)) * step_out;
        const i64 t_max_um = min_of(room_in, room_out);
        i64 r_mm = radius_m > 0 ? static_cast<i64>(radius_m) * 1000 : min_of<i64>(kCurveMaxRadiusMm, t_max_um * 1000 / kTan22Ppm);
        if (radius_m == 0) r_mm = r_mm / 1000 * 1000; // whole metres
        const Node corner = node_of(route[k], false);
        if (skip != nullptr && std::any_of(skip->begin(), skip->end(), [&](const Node& s) { return s.hx == corner.hx && s.hy == corner.hy; })) continue;
        const i32 least = least_mm > 0 ? least_mm : curve_least_radius_mm(map, layer, corner.hx, corner.hy);
        if (radius_m == 0 && sizes_m != nullptr) { // night 5: the widest of the three sizes that fits (the tight one at least the least)
            i64 pick = 0;
            for (int s = 0; s < 3; ++s) {
                const i64 want = s == 0 ? static_cast<i64>(least) : max_of<i64>(static_cast<i64>(sizes_m[s]) * 1000, least);
                if (want * kTan22Ppm / 1000 <= t_max_um) pick = want;
            }
            r_mm = pick;
        }
        if (r_mm < least || r_mm * kTan22Ppm / 1000 > t_max_um) continue; // no room: the kink stays
        TrackCurve cv;
        cv.layer = layer;
        cv.heading = static_cast<u8>(hin);
        cv.turn = static_cast<i8>(heading_turn(hin, hout));
        cv.hx = corner.hx;
        cv.hy = corner.hy;
        cv.radius_mm = static_cast<i32>(r_mm);
        CurveInfo info;
        if (!curve_walk(map, cv, info)) continue;
        // Not across a platform: the platform stands on straight track (the kink stays; docs/core/api.md 25.12).
        if (std::any_of(info.pieces.begin(), info.pieces.end(), [&](u32 r) { return map.tile_at(ref_tile(r)).station != 0; })) continue;
        // Its ends on the route: A on the run in, B on the run out.
        std::size_t ia = n + 1;
        std::size_t ib = n + 1;
        for (std::size_t j = done; j <= k; ++j) {
            const Node at = j < n ? node_of(route[j], false) : node_of(route[n - 1], true);
            if (at.hx == info.ahx && at.hy == info.ahy) ia = j;
        }
        for (std::size_t j = k; j <= next && j <= n; ++j) {
            const Node at = j < n ? node_of(route[j], false) : node_of(route[n - 1], true);
            if (at.hx == info.bhx && at.hy == info.bhy) ib = j;
        }
        if (ia > n || ib > n) continue;
        for (std::size_t j = done; j < ia; ++j) result.push_back(route[j]);
        for (const u32 r : info.pieces) result.push_back(r);
        done = ib;
        out.push_back(cv);
    }
    if (out.empty()) return out;
    for (std::size_t j = done; j < n; ++j) result.push_back(route[j]);
    route = std::move(result);
    return out;
}

namespace {
// start_h2, finish_h2: the line's heights at its ends when they are given (a stretch of a line, half
// metres; -1: as for a drag). open_start, open_end: a bridge may begin at that end without track
// beyond it (the route's own end), not so in the middle of a line.
Profiled profile_route(const Map& map, const Content& content, const std::vector<RouteStep>& steps, Node from, Node end, const DragOptions& options, i32 start_h2 = -1,
                       i32 finish_h2 = -1, bool open_start = true, bool open_end = true, const std::vector<std::pair<i32, i32>>* twin_of = nullptr);
Command profile_route_cmd(const Map& map, const Content& content, const std::vector<RouteStep>& steps, Node from, Node end, const DragOptions& options);
std::vector<std::vector<RouteStep>> bend_candidates(Node from, Node end, const std::vector<RouteStep>& steps, i32 bad_first, i32 bad_last);
Command lay_steps(const Map& map, const Content& content, std::vector<RouteStep> steps, Node from, Node end, const DragOptions& options);
Command lay_steps_one(const Map& map, const Content& content, std::vector<RouteStep>& steps, Node from, Node end, const DragOptions& options);
Command profile_guide(const Map& map, const Content& content, const std::vector<RouteStep>& steps, Node from, Node end, const DragOptions& options);
Command lay_route_once(const Map& map, const Content& content, const std::vector<PieceRef>& route_in, const DragOptions& options, const std::vector<TrackCurve>* given,
                       const std::vector<Node>& kinked);
} // namespace

namespace {
std::vector<PieceRef> pieces_at_node(const Map& map, Node n);

// Night 5: the options as the tools use them: a curve size becomes the radius it asks for.
DragOptions sized(const DragOptions& in) {
    DragOptions o = in;
    if (o.curve_size == 0) o.curve_radius_m = 0;
    else if (o.curve_size > 0) o.curve_radius_m = curve_size_m(o.elevated || o.rail == kRailMaglev, o.curve_size);
    return o;
}

// Night 5: the player's rules ride on the command for its plan (build.cpp: a[4] bit 1 kinks spaced, bit 2 no level crossings).
Command with_rules(Command c, const DragOptions& o) {
    if (c.type != CmdType::LayTrack || c.ext.empty()) return c;
    if (o.player) c.a[4] |= 2;
    if (o.bridge_roads && !o.level_crossing) c.a[4] |= 4;
    return c;
}

// Night 5: a dogleg whose bend has no room for the curve it must take runs its free end on until it fits: each leg at
// least the curve's tangent (R tan 22.5). `want_mm` the radius; the end moves along the legs' own headings.
Node room_for_curve(Node from, Node end, const std::vector<RouteStep>& steps, i64 want_mm) {
    std::size_t k = 0; // the bend: the first step whose move differs from the first
    const auto move = [&](std::size_t i, i32& mx, i32& my) {
        const Node a = i == 0 ? from : steps[i - 1].to;
        mx = steps[i].to.hx - a.hx;
        my = steps[i].to.hy - a.hy;
    };
    i32 ax = 0, ay = 0, bx = 0, by = 0;
    move(0, ax, ay);
    for (k = 1; k < steps.size(); ++k) {
        move(k, bx, by);
        if (bx != ax || by != ay) break;
    }
    if (k >= steps.size()) return end; // straight: no bend
    const i64 len_in = (ax != 0 && ay != 0) ? 5656854 : 8000000; // micrometres a piece
    const i64 len_out = (bx != 0 && by != 0) ? 5656854 : 8000000;
    const i64 tangent = want_mm * kTan22Ppm / 1000;
    const i64 have_in = static_cast<i64>(k) * len_in, have_out = static_cast<i64>(steps.size() - k) * len_out;
    const i64 more_in = have_in >= tangent ? 0 : (tangent - have_in + len_in - 1) / len_in;
    const i64 more_out = have_out >= tangent ? 0 : (tangent - have_out + len_out - 1) / len_out;
    if (more_in + more_out == 0 || more_in + more_out > 400) return end;
    return Node{end.hx + static_cast<i32>(more_in) * ax + static_cast<i32>(more_out) * bx, end.hy + static_cast<i32>(more_in) * ay + static_cast<i32>(more_out) * by};
}
} // namespace

Command drag_track(const Map& map, const Content& content, Node from, Node to, const DragOptions& options_in, Node* reached) {
    const DragOptions options = sized(options_in);
    Command none = cmd::lay_track({});
    none.company = options.company;
    if (reached != nullptr) *reached = from;
    std::vector<RouteStep> steps;
    Node end = from;
    if (!route_between(from, to, options.bend_late, steps, end) || steps.size() > 1024) return none;
    // Night 5: a guideway (or a curve size the player chose) gets its curve without being drawn: a free end runs on.
    if (options.curve_size >= 0 && options.tracks < 2 && (options.elevated || options.curve_size > 0) && pieces_at_node(map, end).empty()) {
        const i64 want = options.curve_size > 0 ? static_cast<i64>(options.curve_radius_m) * 1000
                                                : static_cast<i64>(options.elevated ? balance::kGuideMinRadiusMm : kCurveMinRadiusMm);
        const Node further = room_for_curve(from, end, steps, want);
        std::vector<RouteStep> trial;
        if ((further.hx != end.hx || further.hy != end.hy) && map.has_tile(further.hx / 2, further.hy / 2) && further.hx > 2 && further.hy > 2 &&
            further.hx < 2 * map.width() - 2 && further.hy < 2 * map.height() - 2 &&
            dogleg(from, further, steps.front().to.hx != from.hx && steps.front().to.hy != from.hy, trial)) {
            steps = trial;
            end = further;
        }
    }
    if (!options.elevated) square_to_roads(map, from, end, options.bend_late, steps, options.bridge_roads && !options.level_crossing); // (a guideway passes over the roads)
    if (reached != nullptr) *reached = end;
    return with_rules(lay_steps(map, content, steps, from, end, options), options);
}

namespace {
// A route's pieces as a LayTrack: bends for what only a straight structure carries, the profile, big curves.
// `steps` comes back as laid (bent where it had to be).
Command lay_steps_one(const Map& map, const Content& content, std::vector<RouteStep>& steps, Node from, Node end, const DragOptions& options) {
    Command none = cmd::lay_track({});
    none.company = options.company;
    // A diagonal that only a bridge or a tunnel could carry: bend the route to cross on a straight,
    // as near the drawn line as it can (docs/mechanics/19 4.2).
    if (!options.elevated) {
        Profiled first = profile_route(map, content, steps, from, end, options);
        bool bent = false;
        int evals = 0;
        const std::size_t n = steps.size();
        std::vector<TrackItem> line; // the line, with each chosen stretch's own profile spliced in
        track_items_of(first.c, line);
        for (std::size_t k = 0; k < first.stretches.size() && evals < 40; ++k) {
            const auto [b0, b1] = first.stretches[k];
            // Every candidate for the stretch; the one that leaves the fewest bad tiles there, then the cheapest.
            std::vector<RouteStep> pick;
            Profiled pick_p;
            std::size_t pick_w0 = 0, pick_w1 = 0;
            i32 pick_bad = 0;
            for (const std::vector<RouteStep>& cand : bend_candidates(from, end, steps, b0, b1)) {
                if (++evals > 40) break;
                if (cand.size() != n) continue;
                bool inside = true;
                for (const RouteStep& st : cand) inside = inside && map.has_tile(st.x, st.y);
                if (!inside) continue;
                // Profile only the stretch that differs, a few tiles either side, between the line's
                // heights there (it is spliced into the line: the heights meet at its ends).
                std::size_t f = 0;
                while (f < n && cand[f].x == steps[f].x && cand[f].y == steps[f].y && cand[f].piece == steps[f].piece) ++f;
                std::size_t l = n;
                while (l > f && cand[l - 1].x == steps[l - 1].x && cand[l - 1].y == steps[l - 1].y && cand[l - 1].piece == steps[l - 1].piece) --l;
                if (f >= l) continue;
                const std::size_t w0 = f > 6 ? f - 6 : 0;
                const std::size_t w1 = min_of(n, l + 6);
                const std::vector<RouteStep> sub(cand.begin() + static_cast<std::ptrdiff_t>(w0), cand.begin() + static_cast<std::ptrdiff_t>(w1));
                const Node sub_from = w0 == 0 ? from : cand[w0 - 1].to;
                i32 had = 0;
                for (std::size_t i = w0; i < w1; ++i) had += first.bad_at[i];
                Profiled p = profile_route(map, content, sub, sub_from, cand[w1 - 1].to, options, first.h2[w0], first.h2[w1], w0 == 0, w1 == n);
                if (p.c.ext.empty() || p.bad >= had) continue;
                const i32 gain = had - p.bad;
                if (!pick.empty() && (gain < pick_bad || (gain == pick_bad && p.score >= pick_p.score))) continue;
                pick = cand;
                pick_p = std::move(p);
                pick_w0 = w0;
                pick_w1 = w1;
                pick_bad = gain;
                if (pick_p.bad == 0) break;
            }
            if (pick.empty()) continue;
            steps = pick;
            std::vector<TrackItem> part;
            track_items_of(pick_p.c, part);
            for (std::size_t i = pick_w0; i < pick_w1 && i - pick_w0 < part.size(); ++i) line[i] = part[i - pick_w0];
            for (std::size_t i = pick_w0; i < pick_w1; ++i) first.bad_at[i] = pick_p.bad_at[i - pick_w0];
            for (std::size_t i = pick_w0; i <= pick_w1; ++i) first.h2[i] = pick_p.h2[i - pick_w0];
            bent = true;
        }
        if (bent) {
            Command c = cmd::lay_track(line);
            c.company = options.company;
            c.a[1] = first.c.a[1];
            c.a[2] = first.c.a[2];
            c.a[3] = first.c.a[3];
            c.a[4] = first.c.a[4];
            first.c = c;
        }
        if (options.curve_radius_m < 0) return first.c;
        // Big curves: when no bend of the route takes one, the line is already profiled.
        std::vector<PieceRef> trial;
        for (const RouteStep& st : steps) trial.push_back(make_ref(map.tile_index(st.x, st.y), kLayerSurface, st.piece, st.dir));
        if (fit_curves(map, trial, kLayerSurface, max_of(0, options.curve_radius_m), 0, nullptr, curve_sizes_of(options)).empty()) return first.c;
    }
    if (options.elevated || options.curve_radius_m >= 0) { // with big curves: as a route
        std::vector<PieceRef> route;
        for (const RouteStep& st : steps) {
            if (!map.has_tile(st.x, st.y)) return none;
            route.push_back(make_ref(map.tile_index(st.x, st.y), options.elevated ? kLayerGuide : kLayerSurface, st.piece, st.dir));
        }
        return lay_route(map, content, route, options);
    }
    return profile_route_cmd(map, content, steps, from, end, options);
}
} // namespace

// ---- Finding a way (docs/mechanics/19 4.7) ------------------------------------------------------

namespace {

constexpr i32 kWayMoveX[8] = {0, 1, 2, 1, 0, -1, -2, -1}; // the move of each heading (0 N .. 7 NW), half tiles
constexpr i32 kWayMoveY[8] = {2, 1, 0, -1, -2, -1, 0, 1};
constexpr i64 kWayBend = 400;       // per 45 degree change of heading: a bend must pay for itself (four tiles of track)
constexpr i64 kWayCrossing = 200;   // a level crossing (or a bridge) over a road at right angles
constexpr i64 kWayRoadBridge = 1200; // a bridge over a road it cannot cross on the level
constexpr i64 kWayWater = 900;      // a bridge over water, per tile
constexpr i64 kWayDiamond = 300;    // crossing the company's own straight track
constexpr i64 kWayJoin = 150;       // a turnout where the route leaves or joins track
constexpr i64 kWayTrackBridge = 2000; // a bridge over a line it cannot cross on the level
constexpr i32 kWayMostStates = 60000;
constexpr i64 kWayGreed = 300;      // the distance still to go counts 1.5 times: a good way found fast, not the very best slowly

// What laying the piece of `st` costs the search (heights aside), or -1 where it cannot go.
// `at_end`: the route's first or last piece (it may share a tile with track it leaves or joins).
i64 way_cost(const Map& m, const RouteStep& st, u8 company, bool at_end) {
    if (st.x < 1 || st.y < 1 || st.x >= m.width() - 1 || st.y >= m.height() - 1) return -1;
    const Tile& t = m.tile(st.x, st.y);
    const bool straight = piece_is_straight(st.piece);
    i64 c = straight ? 100 : 71;
    if ((t.flags & (kTileBlocked | kTileRoadDeck)) != 0 || t.station != 0 || t.depot != 0) return -1;
    if (t.track != 0) {
        const bool own = t.owner == company;
        if (own && (t.track & piece_bit(st.piece)) != 0) return c / 2; // the company's own track, used again
        if (own && at_end) return c + kWayJoin;
        const bool diamond = own && straight && (t.track == piece_bit(kPieceNS) || t.track == piece_bit(kPieceEW)) && form_kind(t.formation) == kFormFlat;
        if (diamond) return c + kWayDiamond;
        return straight ? c + kWayTrackBridge : -1; // over it on a bridge
    }
    if (t.guide != 0 && (t.flags & kTilePylon) != 0) return -1;
    if (t.ground == static_cast<u8>(Ground::Water)) {
        if (!straight) return -1;
        c += kWayWater;
    }
    // Alongside a line or a road on the next tile over, running the same way: where a person would lay it.
    if (straight) {
        const Edge side_a = st.piece == kPieceEW ? kEdgeN : kEdgeE;
        for (const Edge e : {side_a, opposite_edge(side_a)}) {
            const i32 nx = st.x + kEdgeDx[e], ny = st.y + kEdgeDy[e];
            if (!m.has_tile(nx, ny)) continue;
            const Tile& nb = m.tile(nx, ny);
            const u8 along = st.piece == kPieceEW ? static_cast<u8>((1u << kEdgeE) | (1u << kEdgeW)) : static_cast<u8>((1u << kEdgeN) | (1u << kEdgeS));
            if ((nb.track & piece_bit(st.piece)) != 0 || (nb.road != 0 && (road_edges(nb.road) & along) == along)) {
                c = c * 4 / 5;
                break;
            }
        }
    }
    if (t.road != 0) {
        if (!straight) return -1;
        const bool level = m.tile_low(st.x, st.y) == m.tile_high(st.x, st.y); // a level crossing wants level ground
        c += road_track_compatible(t.road, piece_bit(st.piece)) && level ? kWayCrossing : kWayRoadBridge;
    }
    return c;
}

// The headings track already at node `n` lets a route take away from it (bit h), or 0xFF: any.
u8 headings_from(const Map& m, Node n) {
    u8 mask = 0;
    bool any = false;
    const bool horizontal_edge = (n.hx & 1) != 0;
    for (int side = 0; side < 2; ++side) {
        const i32 x = horizontal_edge ? (n.hx - 1) / 2 : (side == 0 ? n.hx / 2 : n.hx / 2 - 1);
        const i32 y = horizontal_edge ? (side == 0 ? n.hy / 2 : n.hy / 2 - 1) : (n.hy - 1) / 2;
        const Edge e = horizontal_edge ? (side == 0 ? kEdgeS : kEdgeN) : (side == 0 ? kEdgeW : kEdgeE);
        if (!m.has_tile(x, y)) continue;
        const Tile& t = m.tile(x, y);
        for (int p = 0; p < kPieceCount; ++p) {
            if ((t.track & (1u << p)) == 0) continue;
            u32 dir = 2;
            if (kPieceEndB[p] == e) dir = 0; // the piece runs A to B into the node
            else if (kPieceEndA[p] == e) dir = 1;
            if (dir == 2) continue;
            any = true;
            const u32 h = kPieceHeading[p][dir]; // the heading arriving at the node: go on within 45 degrees
            mask = static_cast<u8>(mask | (1u << h) | (1u << ((h + 1) & 7)) | (1u << ((h + 7) & 7)));
        }
    }
    return any ? mask : static_cast<u8>(0xFF);
}

// The headings a route may arrive at node `n` with, to join the track there (bit h), or 0xFF: any.
u8 headings_into(const Map& m, Node n) {
    const u8 away = headings_from(m, n);
    if (away == 0xFF) return away;
    u8 mask = 0;
    for (int h = 0; h < 8; ++h) // arriving at h means the route, reversed, leaves at h + 4 into track that goes on
        if ((away & (1u << ((h + 4) & 7))) != 0) mask = static_cast<u8>(mask | (1u << h));
    return mask;
}

// The states the search has seen: an open-addressed table of keys, in insertion order (lookups only).
template <class V>
struct KeyTable {
    std::vector<u64> keys;   // 0: empty slot (keys are never 0: a heading bit pattern is part of them, plus 1)
    std::vector<u32> slots;  // index into values
    std::vector<V> values;
    void reset(std::size_t want) {
        std::size_t cap = 1024;
        while (cap < want * 2) cap *= 2;
        keys.assign(cap, 0);
        slots.assign(cap, 0);
        values.clear();
    }
    V* find(u64 key) {
        const std::size_t mask = keys.size() - 1;
        for (std::size_t i = (key * 0x9E3779B97F4A7C15ull) >> 40 & mask;; i = (i + 1) & mask) {
            if (keys[i] == 0) return nullptr;
            if (keys[i] == key + 1) return &values[slots[i]];
        }
    }
    V& put(u64 key, const V& v) {
        if ((values.size() + 1) * 2 > keys.size()) grow();
        const std::size_t mask = keys.size() - 1;
        for (std::size_t i = (key * 0x9E3779B97F4A7C15ull) >> 40 & mask;; i = (i + 1) & mask) {
            if (keys[i] == key + 1) return values[slots[i]] = v;
            if (keys[i] == 0) {
                keys[i] = key + 1;
                slots[i] = static_cast<u32>(values.size());
                values.push_back(v);
                return values.back();
            }
        }
    }
    void grow() {
        std::vector<u64> old_keys = std::move(keys);
        std::vector<u32> old_slots = std::move(slots);
        keys.assign(old_keys.size() * 2, 0);
        slots.assign(old_keys.size() * 2, 0);
        const std::size_t mask = keys.size() - 1;
        for (std::size_t j = 0; j < old_keys.size(); ++j) {
            if (old_keys[j] == 0) continue;
            for (std::size_t i = ((old_keys[j] - 1) * 0x9E3779B97F4A7C15ull) >> 40 & mask;; i = (i + 1) & mask)
                if (keys[i] == 0) {
                    keys[i] = old_keys[j];
                    slots[i] = old_slots[j];
                    break;
                }
        }
    }
};

int step_heading(Node at, const RouteStep& st) {
    for (int h = 0; h < 8; ++h)
        if (st.to.hx - at.hx == kWayMoveX[h] && st.to.hy - at.hy == kWayMoveY[h]) return h;
    return -1;
}

bool turn_ok(int a, int b) { return a < 0 || b < 0 || ((a - b + 8) & 7) <= 1 || ((b - a + 8) & 7) <= 1; }

// A found way, straightened: wherever a stretch of it can be a dogleg (one bend) that goes only where
// the way may go and turns no sharper at its ends, it becomes one (fewer bends, the drawn line's shape).
void straighten(const Map& m, u8 company, Node from, u8 start_ok, u8 goal_ok, std::vector<RouteStep>& steps) {
    const std::size_t n = steps.size();
    std::vector<Node> node(n + 1);
    node[0] = from;
    for (std::size_t k = 0; k < n; ++k) node[k + 1] = steps[k].to;
    std::vector<int> head(n);
    for (std::size_t k = 0; k < n; ++k) head[k] = step_heading(node[k], steps[k]);
    std::vector<RouteStep> out;
    std::vector<RouteStep> trial;
    int prev = -1; // the heading of the last step laid
    std::size_t i = 0;
    while (i < n) {
        bool done = false;
        for (std::size_t j = min_of(n, i + 96); j >= i + 2 && !done; --j) {
            // The bends the original has between i and j: a dogleg must not have more.
            int had = 0;
            for (std::size_t k = i + 1; k < j; ++k) had += head[k] != head[k - 1];
            if (had < 2) continue; // already a dogleg or straight
            for (const bool diagonal_first : {false, true}) {
                if (!dogleg(node[i], node[j], diagonal_first, trial)) continue;
                const int h0 = step_heading(node[i], trial.front());
                Node before_last = node[i];
                for (std::size_t k = 0; k + 1 < trial.size(); ++k) before_last = trial[k].to;
                const int h1 = step_heading(before_last, trial.back());
                if (i == 0 ? (start_ok & (1u << h0)) == 0 : !turn_ok(prev, h0)) continue;
                if (j == n ? (goal_ok & (1u << h1)) == 0 : !turn_ok(h1, head[j])) continue;
                bool clear = true;
                for (std::size_t k = 0; k < trial.size() && clear; ++k)
                    clear = way_cost(m, trial[k], company, (i == 0 && k == 0) || (j == n && k + 1 == trial.size())) >= 0;
                if (!clear) continue;
                out.insert(out.end(), trial.begin(), trial.end());
                prev = h1;
                i = j;
                done = true;
                break;
            }
            if (j == i + 2) break;
        }
        if (done) continue;
        out.push_back(steps[i]);
        prev = head[i];
        ++i;
    }
    steps = std::move(out);
}

i64 isqrt64(i64 v) {
    if (v <= 0) return 0;
    i64 r = 1;
    while (r * r <= v) r *= 2;
    i64 lo = r / 2, hi = r;
    while (lo + 1 < hi) {
        const i64 mid = (lo + hi) / 2;
        if (mid * mid <= v) lo = mid;
        else hi = mid;
    }
    return lo;
}

} // namespace

namespace {
// One search for a way (route_track): its steps, straightened where that still builds. `forbidden`
// (sorted tile indices) are tiles the way may not use (where the last way's profile was refused).
bool route_once(const Map& map, const Content& content, Node from, Node to, const DragOptions& options, const std::vector<u32>& forbidden,
                std::vector<RouteStep>& out) {
    const auto barred = [&](const RouteStep& st) { return !forbidden.empty() && std::binary_search(forbidden.begin(), forbidden.end(), map.tile_index(st.x, st.y)); };
    // The corridor: within 40 % of the line's length of the segment from `from` to `to` (half tiles).
    const i64 ax = from.hx, ay = from.hy, bx = to.hx, by = to.hy;
    const i64 len = max_of<i64>(1, isqrt64((bx - ax) * (bx - ax) + (by - ay) * (by - ay)));
    const i64 reach = max_of<i64>(16, len * 2 / 5);
    const auto off_line = [&](i64 x, i64 y) { // distance from the segment, half tiles
        const i64 vx = bx - ax, vy = by - ay;
        const i64 t = (x - ax) * vx + (y - ay) * vy;
        if (t <= 0) return isqrt64((x - ax) * (x - ax) + (y - ay) * (y - ay));
        if (t >= len * len) return isqrt64((x - bx) * (x - bx) + (y - by) * (y - by));
        const i64 cross = (x - ax) * vy - (y - ay) * vx;
        return abs_of(cross) / len;
    };
    // The way still to go: the distance (counted kWayGreed %), and the bends it needs at least: none when
    // the goal lies straight ahead, one when the heading is one of the two a dogleg to it would use.
    const auto heuristic = [&](i64 x, i64 y, int h) {
        const i64 ddx = bx - x, ddy = by - y;
        const i64 dx = abs_of(ddx), dy = abs_of(ddy);
        const i64 d = min_of(dx, dy);
        const i64 dist = (71 * d + 100 * ((max_of(dx, dy) - d) / 2)) * kWayGreed / 100;
        if (dx == 0 && dy == 0) return dist;
        const auto sgn = [](i64 v) { return v > 0 ? 1 : (v < 0 ? -1 : 0); };
        // The two headings of the dogleg: the axis one and the diagonal one.
        const int axis_h = dx >= dy ? (ddx > 0 ? 2 : 6) : (ddy > 0 ? 0 : 4);
        int diag_h = -1;
        for (int k = 1; k < 8; k += 2)
            if (sgn(kWayMoveX[k]) == sgn(ddx) && sgn(kWayMoveY[k]) == sgn(ddy)) diag_h = k;
        const bool straight_on = (dx == dy && h == diag_h) || (d == 0 && h == axis_h);
        i64 bends = straight_on ? 0 : (h == axis_h || h == diag_h ? 1 : 2);
        return dist + bends * kWayBend;
    };
    const auto key_of = [](i64 x, i64 y, int h) { return (static_cast<u64>(static_cast<u32>(y)) << 36) | (static_cast<u64>(static_cast<u32>(x)) << 4) | static_cast<u64>(h); };
    struct Entry {
        i64 f, g;
        u64 key;
        bool operator<(const Entry& o) const { return f != o.f ? f > o.f : (g != o.g ? g < o.g : key > o.key); } // a min-heap, fully ordered
    };
    struct Seen {
        i64 g;
        u64 parent; // ~0: the start
        RouteStep st;
    };
    std::priority_queue<Entry> open;
    KeyTable<Seen> seen;
    seen.reset(4096);
    const u8 start_ok = headings_from(map, from);
    const u8 goal_ok = headings_into(map, to);
    for (int h = 0; h < 8; ++h) {
        if ((start_ok & (1u << h)) == 0) continue;
        RouteStep st;
        if (!step_from(from, kWayMoveX[h], kWayMoveY[h], st)) continue;
        const i64 c = way_cost(map, st, options.company, true);
        if (c < 0 || barred(st)) continue;
        const u64 k = key_of(st.to.hx, st.to.hy, h);
        const Seen* had = seen.find(k);
        if (had != nullptr && had->g <= c) continue;
        seen.put(k, Seen{c, ~0ull, st});
        open.push(Entry{c + heuristic(st.to.hx, st.to.hy, h), c, k});
    }
    u64 goal = ~0ull;
    u64 nearest = ~0ull;
    i64 nearest_d = -1;
    i32 states = 0;
    while (!open.empty() && states < kWayMostStates) {
        const Entry e = open.top();
        open.pop();
        const Seen cur = *seen.find(e.key);
        if (cur.g != e.g) continue; // a better way here was found since
        ++states;
        const i32 x = static_cast<i32>((e.key >> 4) & 0xFFFFFFFFu);
        const i32 y = static_cast<i32>(e.key >> 36);
        const int h = static_cast<int>(e.key & 15u);
        const i64 d = (static_cast<i64>(x) - bx) * (x - bx) + (static_cast<i64>(y) - by) * (y - by);
        if (x == to.hx && y == to.hy && (goal_ok & (1u << h)) != 0) {
            goal = e.key;
            break;
        }
        if (nearest_d < 0 || d < nearest_d || (d == nearest_d && e.key < nearest)) {
            nearest_d = d;
            nearest = e.key;
        }
        for (const int turn : {0, -1, 1}) {
            const int nh = (h + 8 + turn) & 7;
            RouteStep st;
            if (!step_from(Node{x, y}, kWayMoveX[nh], kWayMoveY[nh], st)) continue;
            if (off_line(st.to.hx, st.to.hy) > reach) continue;
            const bool last = st.to.hx == to.hx && st.to.hy == to.hy;
            const i64 c = way_cost(map, st, options.company, last);
            if (c < 0 || barred(st)) continue;
            // Near the drawn line where it costs no more: a little for every half tile off it.
            const i64 g = e.g + c + (turn != 0 ? kWayBend : 0) + off_line(st.to.hx, st.to.hy) / 4;
            const u64 k = key_of(st.to.hx, st.to.hy, nh);
            const Seen* had = seen.find(k);
            if (had != nullptr && had->g <= g) continue;
            seen.put(k, Seen{g, e.key, st});
            open.push(Entry{g + heuristic(st.to.hx, st.to.hy, nh), g, k});
        }
    }
    const u64 last = goal != ~0ull ? goal : nearest;
    if (last == ~0ull) return false;
    std::vector<RouteStep> steps;
    for (u64 k = last; k != ~0ull;) {
        const Seen* s = seen.find(k);
        if (s == nullptr) break;
        steps.push_back(s->st);
        k = s->parent;
    }
    std::reverse(steps.begin(), steps.end());
    if (steps.empty() || steps.size() > 4096) return false;
    // Straightened where that still builds (heights are the profile's business, not the search's).
    {
        std::vector<RouteStep> straight = steps;
        straighten(map, options.company, from, start_ok, goal_ok, straight);
        if (straight.size() != steps.size() || !std::equal(straight.begin(), straight.end(), steps.begin(), [](const RouteStep& p, const RouteStep& q) {
                return p.x == q.x && p.y == q.y && p.piece == q.piece;
            })) {
            const Node e = steps.back().to;
            const i32 bad_straight = profile_route(map, content, straight, from, e, options).bad;
            if (bad_straight == 0 || bad_straight <= profile_route(map, content, steps, from, e, options).bad) steps = std::move(straight);
        }
    }
    out = std::move(steps);
    return true;
}
} // namespace

namespace {
Command route_track_inner(const Map& map, const Content& content, Node from, Node to, const DragOptions& options, Node* reached);
}
Command route_track(const Map& map, const Content& content, Node from, Node to, const DragOptions& options, Node* reached) {
    const DragOptions o = sized(options);
    return with_rules(route_track_inner(map, content, from, to, o, reached), o);
}
namespace {
Command route_track_inner(const Map& map, const Content& content, Node from, Node to, const DragOptions& options, Node* reached) {
    Command none = cmd::lay_track({});
    none.company = options.company;
    if (reached != nullptr) *reached = from;
    if (!node_ok(from) || options.elevated) return options.elevated ? drag_track(map, content, from, to, options, reached) : none;
    const u8 start_ok = headings_from(map, from);
    const u8 goal_ok = headings_into(map, to);
    // The line as drawn, when nothing is in its way and its profile builds.
    std::vector<RouteStep> line;
    i32 line_bad = -1; // the drawn line's refused tiles (-1: no such line)
    if (dogleg(from, to, options.bend_late, line) && line.size() <= 1024) {
        line_bad = profile_route(map, content, line, from, to, options).bad;
        bool clear = line_bad == 0;
        for (std::size_t k = 0; k < line.size() && clear; ++k) clear = way_cost(map, line[k], options.company, k == 0 || k + 1 == line.size()) >= 0;
        const int h0 = step_heading(from, line.front());
        const Node before_last = line.size() > 1 ? line[line.size() - 2].to : from;
        clear = clear && (start_ok & (1u << h0)) != 0 && (goal_ok & (1u << step_heading(before_last, line.back()))) != 0;
        if (clear) {
            if (reached != nullptr) *reached = to;
            return lay_steps(map, content, std::move(line), from, to, options);
        }
    }
    // Ways round: a way whose profile is refused somewhere is searched again round those tiles (three
    // times at most); the best way found, or the drawn line when it is no worse (a refused route is
    // never handed back when a buildable one was found).
    std::vector<u32> forbidden;
    std::vector<RouteStep> best;
    i32 best_bad = -1;
    for (int round = 0; round < 3; ++round) {
        std::vector<RouteStep> way;
        if (!route_once(map, content, from, to, options, forbidden, way)) break;
        const Profiled pf = profile_route(map, content, way, from, way.back().to, options);
        if (best_bad < 0 || pf.bad < best_bad) {
            best = way;
            best_bad = pf.bad;
        }
        if (pf.bad == 0) break;
        for (std::size_t i = 0; i < way.size(); ++i)
            if (pf.bad_at[i] != 0 && i > 0 && i + 1 < way.size()) forbidden.push_back(map.tile_index(way[i].x, way[i].y));
        std::sort(forbidden.begin(), forbidden.end());
        forbidden.erase(std::unique(forbidden.begin(), forbidden.end()), forbidden.end());
    }
    if (best_bad < 0 || (best_bad > 0 && line_bad >= 0 && line_bad <= best_bad)) return drag_track(map, content, from, to, options, reached);
    const Node end = best.back().to;
    if (reached != nullptr) *reached = end;
    return lay_steps(map, content, std::move(best), from, end, options);
}
} // namespace


namespace {

// ---- Double track and signals along a drag (docs/core/api.md 25.6) ------------------------------

constexpr i32 kTwinX[8] = {0, 1, 2, 1, 0, -1, -2, -1}; // the move of each heading, half tiles
constexpr i32 kTwinY[8] = {2, 1, 0, -1, -2, -1, 0, 1};

int move_heading(Node a, Node b) {
    for (int h = 0; h < 8; ++h)
        if (b.hx - a.hx == kTwinX[h] && b.hy - a.hy == kTwinY[h]) return h;
    return -1;
}

// The second line of a double track: a track over from `steps` (on the left of its direction, or the
// right), joined node to node through the bends. False when it cannot be made (a bend too sharp for it).
bool twin_route(const std::vector<RouteStep>& steps, Node from, bool left, std::vector<RouteStep>& out, Node& twin_from) {
    out.clear();
    const std::size_t n = steps.size();
    if (n == 0) return false;
    std::vector<Node> node(n + 1);
    node[0] = from;
    for (std::size_t i = 0; i < n; ++i) node[i + 1] = steps[i].to;
    std::vector<int> head(n);
    for (std::size_t i = 0; i < n; ++i) {
        head[i] = move_heading(node[i], node[i + 1]);
        if (head[i] < 0) return false;
    }
    const auto off = [&](Node p, int h) {
        const int side = left ? (h + 6) & 7 : (h + 2) & 7; // a quarter turn to that side: a tile over on a straight, the parallel piece on a diagonal
        return Node{p.hx + kTwinX[side], p.hy + kTwinY[side]};
    };
    // The twin's nodes: each node offset for the piece arriving and the piece leaving; on the inside of a
    // bend (it turns towards the twin's side) the twin's own bend comes sooner: the leaving offset is behind.
    std::vector<Node> u;
    const auto add = [&](Node p) {
        if (u.empty() || u.back().hx != p.hx || u.back().hy != p.hy) u.push_back(p);
    };
    for (std::size_t i = 0; i <= n; ++i) {
        if (i > 0) add(off(node[i], head[i - 1]));
        if (i == n) continue;
        const int turn = i == 0 ? 0 : (((head[i] - head[i - 1] + 8) & 7) == 1 ? 1 : (((head[i - 1] - head[i] + 8) & 7) == 1 ? -1 : 0)); // +1 right, -1 left
        const bool inside = turn != 0 && (turn < 0) == left;
        if (!inside) add(off(node[i], head[i]));
    }
    if (u.size() < 2) return false;
    twin_from = u[0];
    std::vector<RouteStep> part;
    int last = -1;
    for (std::size_t k = 1; k < u.size(); ++k) {
        bool ok = false;
        for (const bool diag_first : {false, true}) {
            if (!dogleg(u[k - 1], u[k], diag_first, part)) continue;
            int h0 = move_heading(u[k - 1], part.front().to);
            if (last >= 0 && ((h0 - last + 8) & 7) > 1 && ((last - h0 + 8) & 7) > 1) continue; // no turn over 45 degrees
            ok = true;
            break;
        }
        if (!ok) return false;
        Node at = u[k - 1];
        for (const RouteStep& st : part) {
            last = move_heading(at, st.to);
            at = st.to;
            out.push_back(st);
        }
    }
    return !out.empty();
}

// Which way each item of a chain runs (0: from its end A to B), the chain starting at node `from`.
std::vector<u32> chain_dirs(const std::vector<TrackItem>& items, std::size_t first, std::size_t count, Node from) {
    std::vector<u32> dirs(count, 0);
    Node at = from;
    for (std::size_t k = 0; k < count; ++k) {
        const TrackItem& it = items[first + k];
        const Edge a = kPieceEndA[it.piece];
        const Node na{it.x * 2 + kEdgeHx[a], it.y * 2 + kEdgeHy[a]};
        dirs[k] = na.hx == at.hx && na.hy == at.hy ? 0u : 1u;
        const Edge ex = dirs[k] == 0 ? kPieceEndB[it.piece] : a;
        at = Node{it.x * 2 + kEdgeHx[ex], it.y * 2 + kEdgeHy[ex]};
    }
    return dirs;
}

// Signals on a chain of items, one every `every` pieces where a signal may stand: `bits(dir)` says which
// directions for an item running `dir`.
void signal_chain(const Map& map, std::vector<TrackItem>& items, std::size_t first, std::size_t count, Node from, i32 every, const std::function<u8(u32)>& bits) {
    if (every <= 0 || count == 0) return;
    const std::vector<u32> dirs = chain_dirs(items, first, count, from);
    i32 since = 0;
    for (std::size_t k = 0; k < count; ++k) {
        ++since;
        if (since < every) continue;
        TrackItem& it = items[first + k];
        const bool end_of_deck = it.layer == kLayerBridge && ((k > 0 && items[first + k - 1].layer != kLayerBridge) || (k + 1 < count && items[first + k + 1].layer != kLayerBridge));
        if (end_of_deck || k + 1 == count) continue; // (not at a bridge's end, nor at the line's own end)
        if (it.layer == kLayerSurface && map.has_tile(it.x, it.y) && surface_piece_in_conflict(map.tile(it.x, it.y).track, static_cast<Piece>(it.piece))) continue;
        bool shared = false; // a turnout the command itself makes
        for (std::size_t j = 0; j < items.size() && !shared; ++j)
            shared = j != first + k && items[j].x == it.x && items[j].y == it.y && items[j].layer == it.layer && pieces_conflict(static_cast<Piece>(items[j].piece), static_cast<Piece>(it.piece));
        if (shared) continue;
        it.signals = bits(dirs[k]);
        since = 0;
    }
}

} // namespace


// ---- A station's throat (docs/core/api.md 25.9) ----------------------------------------------------

// The throat that joins a line arriving at platform end `to` (heading h, the line's last pieces
// straight) to the station's other platform tracks beside it: a ladder per side, a diagonal spine
// leaving the line n tiles before the station, a straight from each of its nodes to the next track's
// end. Appends the pieces (flat at the platform's level) to `items`; false when there is no throat to lay.
namespace {
bool station_throat(const Map& map, const std::vector<RouteStep>& steps, Node from, Node to, u8 rail, std::vector<TrackItem>& items) {
    if (steps.empty()) return false;
    const RouteStep& last = steps.back();
    if (!piece_is_straight(last.piece)) return false;
    // The platform tile beyond `to`, along the line.
    const Edge ex = last.dir == 0 ? kPieceEndB[last.piece] : kPieceEndA[last.piece];
    const i32 px = last.x + kEdgeDx[ex], py = last.y + kEdgeDy[ex];
    if (!map.has_tile(px, py)) return false;
    const Tile& pt = map.tile(px, py);
    if (pt.station == 0 || pt.track != piece_bit(last.piece) || form_kind(pt.formation) != kFormFlat) return false;
    const i32 level = pt.formation_level;
    // The heading of the line arriving.
    const int head = move_heading(steps.size() >= 2 ? steps[steps.size() - 2].to : from, to);
    if (head < 0 || (head & 1) != 0) return false;
    bool any = false;
    for (const int side : {-1, 1}) {
        // Platform tracks of the same station beside it, one tile over each: how many in a row.
        const int sideways = (head + 8 + 2 * side) & 7; // a quarter turn
        const i32 sx = kTwinX[sideways] / 2, sy = kTwinY[sideways] / 2;
        i32 n = 0;
        while (n < 8) {
            const i32 tx = px + sx * (n + 1), ty = py + sy * (n + 1);
            if (!map.has_tile(tx, ty)) break;
            const Tile& t = map.tile(tx, ty);
            if (t.station != pt.station || t.track != piece_bit(last.piece) || t.formation != pt.formation || t.formation_level != pt.formation_level) break;
            ++n;
        }
        if (n == 0) continue;
        // The line's last n + 1 pieces must run straight on into the station: the spine leaves it there.
        if (steps.size() < static_cast<std::size_t>(n + 1)) continue;
        bool straight_in = true;
        for (std::size_t k = steps.size() - static_cast<std::size_t>(n + 1); k < steps.size(); ++k) straight_in = straight_in && steps[k].piece == last.piece;
        if (!straight_in) continue;
        const int diag = (head + 8 + side) & 7;
        const i32 mx = kTwinX[head], my = kTwinY[head];
        Node at{to.hx - mx * (n + 1), to.hy - my * (n + 1)}; // n + 1 tiles back from the platform end
        std::vector<RouteStep> pieces;
        bool ok = true;
        for (i32 i = 1; i <= n && ok; ++i) {
            for (int k = 0; k < 2 && ok; ++k) { // two diagonals: a tile over and a tile on
                RouteStep st;
                ok = step_from(at, kTwinX[diag], kTwinY[diag], st);
                if (ok) {
                    pieces.push_back(st);
                    at = st.to;
                }
            }
            // From this node straight on to the i-th track's end.
            Node b = at;
            const Node end{to.hx + kTwinX[sideways] * i, to.hy + kTwinY[sideways] * i};
            for (int guard = 0; guard < 16 && ok && (b.hx != end.hx || b.hy != end.hy); ++guard) {
                RouteStep st;
                ok = step_from(b, mx, my, st);
                if (ok) {
                    pieces.push_back(st);
                    b = st.to;
                }
            }
            ok = ok && b.hx == end.hx && b.hy == end.hy;
        }
        if (!ok) continue;
        for (const RouteStep& st : pieces) {
            TrackItem it;
            it.x = st.x;
            it.y = st.y;
            it.piece = static_cast<u8>(st.piece);
            it.formation = kFormFlat;
            it.level = static_cast<i8>(level);
            it.rail = rail;
            items.push_back(it);
        }
        any = true;
    }
    return any;
}
} // namespace

namespace {
// lay_steps: the route laid, a double track's second line beside it, and signals along both.
Command lay_steps(const Map& map, const Content& content, std::vector<RouteStep> steps, Node from, Node end, const DragOptions& options) {
    DragOptions o = options;
    if (o.tracks >= 2) o.curve_radius_m = -1;
    Command c = lay_steps_one(map, content, steps, from, end, o);
    std::vector<TrackItem> throat;
    const bool has_throat = o.station_throat && o.tracks < 2 && !c.ext.empty() && station_throat(map, steps, from, end, o.rail, throat);
    if ((o.tracks < 2 && o.signal_every <= 0 && !has_throat) || c.ext.empty()) return c;
    std::vector<TrackItem> items;
    track_items_of(c, items);
    std::vector<TrackCurve> curves;
    track_curves_of(c, curves);
    const std::size_t main_n = c.a[3] > 0 ? static_cast<std::size_t>(c.a[3]) : items.size();
    std::vector<TrackItem> line(items.begin(), items.begin() + static_cast<std::ptrdiff_t>(main_n));
    std::vector<TrackItem> rest(items.begin() + static_cast<std::ptrdiff_t>(main_n), items.end()); // ramps relaid
    std::size_t twin_n = 0;
    Node twin_from = from;
    if (o.tracks >= 2) {
        std::vector<RouteStep> tw;
        if (twin_route(steps, from, !o.twin_right, tw, twin_from)) {
            // Each twin piece's partner on the first line: the same straight a tile over, or the parallel
            // diagonal on the same tile; its heights at the twin's ends.
            std::vector<std::pair<i32, i32>> target(tw.size(), {-1, -1});
            for (std::size_t i = 0; i < tw.size(); ++i) {
                const RouteStep& st = tw[i];
                const bool straight = piece_is_straight(st.piece);
                for (const TrackItem& m : line) {
                    const bool partner = straight ? (m.piece == st.piece && abs_of(m.x - st.x) + abs_of(m.y - st.y) == 1 &&
                                                     ((st.piece == kPieceEW && m.x == st.x) || (st.piece == kPieceNS && m.y == st.y)))
                                                  : (m.x == st.x && m.y == st.y && !pieces_conflict(static_cast<Piece>(m.piece), st.piece) && m.piece != st.piece);
                    if (!partner) continue;
                    const Edge in = st.dir == 0 ? kPieceEndA[st.piece] : kPieceEndB[st.piece];
                    const Edge ex = st.dir == 0 ? kPieceEndB[st.piece] : kPieceEndA[st.piece];
                    const u8 form = m.layer == kLayerSurface ? m.formation : static_cast<u8>(kFormFlat);
                    target[i] = {formation_edge_mm(form, m.level, in) / 500, formation_edge_mm(form, m.level, ex) / 500};
                    break;
                }
            }
            DragOptions t = o;
            t.match_parallel = false;
            t.start_level = -1;
            t.end_level = -1;
            Profiled tp = profile_route(map, content, tw, twin_from, tw.back().to, t, -1, -1, true, true, &target);
            std::vector<TrackItem> twin;
            track_items_of(tp.c, twin);
            const std::size_t own = tp.c.a[3] > 0 ? static_cast<std::size_t>(tp.c.a[3]) : twin.size();
            twin_n = own;
            line.insert(line.end(), twin.begin(), twin.begin() + static_cast<std::ptrdiff_t>(own));
            rest.insert(rest.end(), twin.begin() + static_cast<std::ptrdiff_t>(own), twin.end());
        }
    }
    if (o.signal_every > 0) {
        const bool twin_drag_way = !o.twin_right; // left-hand running: the line on the left carries the drag's direction
        signal_chain(map, line, 0, main_n, from, o.signal_every, [&](u32 dir) -> u8 {
            const u8 drag = static_cast<u8>(1u << dir), back = static_cast<u8>(1u << (1u - dir));
            if (twin_n == 0) return o.signals_one_way ? drag : static_cast<u8>(drag | back);
            return twin_drag_way ? back : drag;
        });
        if (twin_n > 0)
            signal_chain(map, line, main_n, twin_n, twin_from, o.signal_every, [&](u32 dir) -> u8 {
                const u8 drag = static_cast<u8>(1u << dir), back = static_cast<u8>(1u << (1u - dir));
                return twin_drag_way ? drag : back;
            });
    }
    std::vector<TrackItem> all = line;
    all.insert(all.end(), throat.begin(), throat.end()); // (counted with a double track's second line: after the line's own items)
    twin_n += throat.size();
    all.insert(all.end(), rest.begin(), rest.end());
    Command d = cmd::lay_track(all, curves);
    d.company = c.company;
    d.a[1] = c.a[1];
    d.a[2] = c.a[2];
    d.a[3] = static_cast<i32>(main_n);
    d.a[4] = c.a[4];
    d.a[5] = static_cast<i32>(twin_n);
    return d;
}
} // namespace

Command lay_route(const Map& map, const Content& content, const std::vector<PieceRef>& route_in, const DragOptions& options, const std::vector<TrackCurve>* given) {
    Command none = cmd::lay_track({});
    none.company = options.company;
    if (route_in.empty() || route_in.size() > 4096) return none;
    // Big curves at its bends (a guideway always: it takes no kinks). Track whose profile puts part
    // of a curve on a bridge or in a tunnel, or over water, keeps that bend's kink instead (a curve
    // is surface track: docs/core/api.md 8.1), and the route is laid again.
    std::vector<Node> kinked;
    for (int again = 0; again < 8; ++again) {
        Command c = lay_route_once(map, content, route_in, options, given, kinked);
        if (given != nullptr || options.elevated || options.curve_radius_m < 0 || c.ext.empty()) return c;
        std::vector<TrackItem> items;
        std::vector<TrackCurve> curves;
        track_items_of(c, items);
        track_curves_of(c, curves);
        bool whole = true;
        for (const TrackCurve& cv : curves) {
            CurveInfo info;
            if (!curve_walk(map, cv, info)) continue;
            for (const u32 r : info.pieces) {
                const i32 px = map.tile_x(ref_tile(r));
                const i32 py = map.tile_y(ref_tile(r));
                const bool on = std::any_of(items.begin(), items.end(), [&](const TrackItem& it) { return it.x == px && it.y == py && it.piece == ref_piece(r) && it.layer == cv.layer; });
                if (on && map.tile(px, py).ground != static_cast<u8>(Ground::Water)) continue; // (water: only a straight bridge crosses it)
                kinked.push_back(Node{cv.hx, cv.hy});
                whole = false;
                break;
            }
        }
        if (whole) return c;
    }
    return lay_route_once(map, content, route_in, options, given, kinked);
}

namespace {
Command lay_route_once(const Map& map, const Content& content, const std::vector<PieceRef>& route_in, const DragOptions& options, const std::vector<TrackCurve>* given,
                       const std::vector<Node>& kinked) {
    Command none = cmd::lay_track({});
    none.company = options.company;
    std::vector<PieceRef> route = route_in;
    std::vector<TrackCurve> curves;
    if (given != nullptr) curves = *given;
    else if (options.elevated || options.curve_radius_m >= 0) {
        const Layer layer = options.elevated ? kLayerGuide : kLayerSurface;
        for (PieceRef& r : route) r = make_ref(ref_tile(r), layer, ref_piece(r), ref_dir(r));
        // Night 5: where the route joins track that turns away at its end (or turned into its start), the curve
        // keeps clear of that kink (the curve's end would be the kink: CurveInTheWay).
        i32 start_less = 0, end_less = 0;
        if (options.player && !route.empty()) {
            const PieceRef first = route.front(), last = route.back();
            const u32 ti0 = ref_tile(first), ti1 = ref_tile(last);
            const Edge e0 = ref_entry_edge(first), e1 = ref_exit_edge(last);
            for (const PieceRef r : pieces_at_node(map, Node{map.tile_x(ti0) * 2 + kEdgeHx[e0], map.tile_y(ti0) * 2 + kEdgeHy[e0]}))
                if (ref_tile(r) != ti0 && heading_turn(ref_heading(ref_reverse(r)), ref_heading(first)) != 0) start_less = 2;
            for (const PieceRef r : pieces_at_node(map, Node{map.tile_x(ti1) * 2 + kEdgeHx[e1], map.tile_y(ti1) * 2 + kEdgeHy[e1]}))
                if (ref_tile(r) != ti1 && heading_turn(ref_heading(last), ref_heading(r)) != 0) end_less = 2;
        }
        curves = fit_curves(map, route, layer, max_of(0, options.curve_radius_m), 0, &kinked, curve_sizes_of(options), start_less, end_less);
        if (route.size() > 4096) return none;
    }
    const auto with_curves = [&](Command c) {
        if (curves.empty() || c.ext.empty()) return c;
        std::vector<TrackItem> items;
        track_items_of(c, items);
        Command d = cmd::lay_track(items, curves);
        d.company = c.company;
        d.a[1] = c.a[1]; // the far end asked for, and the climb the route has (ClimbTooSteep)
        d.a[2] = c.a[2];
        d.a[3] = c.a[3]; // the line's own items (the rest relay track that is there)
        d.a[4] = c.a[4]; // buy the buildings in the way
        return d;
    };
    std::vector<RouteStep> steps;
    steps.reserve(route.size());
    for (std::size_t i = 0; i < route.size(); ++i) {
        const PieceRef r = route[i];
        if (ref_tile(r) >= map.tile_count()) return none;
        RouteStep st;
        st.x = map.tile_x(ref_tile(r));
        st.y = map.tile_y(ref_tile(r));
        st.piece = ref_piece(r);
        st.dir = ref_dir(r);
        const Edge out = ref_exit_edge(r);
        st.to = Node{st.x * 2 + kEdgeHx[out], st.y * 2 + kEdgeHy[out]};
        if (i > 0) { // each piece must start where the last one ended, at most 45 degrees round
            const Edge in = ref_entry_edge(r);
            const Node at{st.x * 2 + kEdgeHx[in], st.y * 2 + kEdgeHy[in]};
            if (at.hx != steps.back().to.hx || at.hy != steps.back().to.hy || heading_turn(ref_heading(route[i - 1]), ref_heading(r)) == 2) return none;
        }
        steps.push_back(st);
    }
    const Edge in = ref_entry_edge(route[0]);
    const Node from{steps[0].x * 2 + kEdgeHx[in], steps[0].y * 2 + kEdgeHy[in]};
    if (options.elevated) return with_curves(profile_guide(map, content, steps, from, steps.back().to, options));
    return with_curves(profile_route_cmd(map, content, steps, from, steps.back().to, options));
}


// ---- The elevated guideway (docs/core/api.md 17.8) ---------------------------------------

// The level (metres) of track or guideway that already ends at a node, or -1.
i32 guide_meets_at(const Map& m, Node n) {
    const bool horizontal_edge = node_on_ns_track(n);
    for (int side = 0; side < 2; ++side) {
        i32 x = 0;
        i32 y = 0;
        Edge e = kEdgeS;
        if (horizontal_edge) {
            x = (n.hx - 1) / 2;
            y = side == 0 ? n.hy / 2 : n.hy / 2 - 1;
            e = side == 0 ? kEdgeS : kEdgeN;
        } else {
            y = (n.hy - 1) / 2;
            x = side == 0 ? n.hx / 2 : n.hx / 2 - 1;
            e = side == 0 ? kEdgeW : kEdgeE;
        }
        if (!m.has_tile(x, y)) continue;
        const Tile& t = m.tile(x, y);
        for (int p = 0; p < kPieceCount; ++p)
            if ((t.guide & (1u << p)) != 0 && (kPieceEndA[p] == e || kPieceEndB[p] == e)) return formation_edge_mm(t.guide_form, t.guide_level, e) / kLevelMm;
    }
    const i32 h2 = track_h2_at(m, n);
    return h2 >= 0 ? h2 / 2 : -1;
}

Command profile_guide(const Map& map, const Content& content, const std::vector<RouteStep>& steps, Node from, Node end, const DragOptions& options) {
    using namespace balance;
    Command none = cmd::lay_track({});
    none.company = options.company;
    const std::size_t n = steps.size();
    if (n == 0) return none;
    // What stands on the tiles it crosses, and how tall (one pass over the objects).
    std::vector<std::pair<u32, i32>> tall;
    {
        std::vector<u32> want;
        for (const RouteStep& st : steps)
            if (map.has_tile(st.x, st.y) && (map.tile(st.x, st.y).flags & (kTileBlocked | kTilePylon)) == kTileBlocked) want.push_back(map.tile_index(st.x, st.y));
        std::sort(want.begin(), want.end());
        if (!want.empty())
            for (u32 i = 0; i < map.objects.slot_count(); ++i) {
                if (!map.objects.alive_at(i)) continue;
                const MapObject& o = map.objects.at(i);
                const ObjectType& ot = content.objects[o.type];
                if ((ot.flags & kObjBlocks) == 0 || ot.fp_w == 0) continue;
                const i32 fw = (o.rot & 1) != 0 ? ot.fp_h : ot.fp_w;
                const i32 fh = (o.rot & 1) != 0 ? ot.fp_w : ot.fp_h;
                const i32 x0 = (o.x_mm - fw * kHalfTileMm) / kTileMm;
                const i32 y0 = (o.y_mm - fh * kHalfTileMm) / kTileMm;
                for (i32 y = y0; y < y0 + fh; ++y)
                    for (i32 x = x0; x < x0 + fw; ++x)
                        if (map.has_tile(x, y) && std::binary_search(want.begin(), want.end(), map.tile_index(x, y))) tall.push_back({map.tile_index(x, y), ot.height_m});
            }
    }
    // Each tile: the lowest running level it allows (room for what lies below), and the level
    // wanted (kGuideHeightM over the ground). Metres.
    std::vector<i32> hard(n);
    std::vector<i32> want(n);
    for (std::size_t i = 0; i < n; ++i) {
        const RouteStep& st = steps[i];
        if (!map.has_tile(st.x, st.y)) return none;
        const Tile& t = map.tile(st.x, st.y);
        const i32 ground = map.tile_high(st.x, st.y);
        i32 below = -1000000; // mm the beam's underside must clear
        const bool wired = (t.track != 0 || t.station != 0) && balance::rail_wired(rail_of(t, kLayerSurface)); // its catenary: kGuideOverWiresMm
        if (t.track != 0 || t.station != 0 || t.depot != 0 || t.road != 0)
            below = max_of(ground, t.formation != kFormNone ? static_cast<i32>(t.formation_level) : ground) * kLevelMm + (wired ? kGuideOverWiresMm : kGuideOverMm);
        if (t.bridge != kAxisNone) below = max_of(below, t.bridge_level * kLevelMm + (balance::rail_wired(rail_of(t, kLayerBridge)) ? kGuideOverWiresMm : kGuideOverMm));
        if (t.ground == static_cast<u8>(Ground::Water)) below = max_of(below, t.water_level * kLevelMm + kLevelMm);
        if ((t.flags & (kTileBlocked | kTilePylon)) == kTileBlocked) {
            i32 h = 10;
            for (const auto& [ti, ht] : tall)
                if (ti == map.tile_index(st.x, st.y)) h = max_of(h, ht);
            // Over a house or a low block. A taller one the plan refuses (its own sentence): the line is not
            // lifted for it.
            if (h <= kGuideOverBuildingMaxM) below = max_of(below, (ground + h + kGuideOverBuildingM) * kLevelMm);
        }
        hard[i] = below > -1000000 ? (below + kGuideBeamMm + kLevelMm - 1) / kLevelMm : map.tile_low(st.x, st.y);
        want[i] = max_of(hard[i], ground + kGuideHeightM);
        if (t.guide != 0) hard[i] = want[i] = t.guide_level; // over guideway already there: its level (it is joined, not crossed)
    }
    // Node levels: n + 1 of them. A straight piece climbs at most a metre, a diagonal stays level.
    std::vector<i32> slope(n);
    for (std::size_t i = 0; i < n; ++i) slope[i] = piece_is_straight(steps[i].piece) ? 1 : 0;
    const i32 fixed_a = options.start_level >= 0 ? options.start_level : guide_meets_at(map, from);
    const i32 fixed_b = options.end_level >= 0 ? options.end_level : guide_meets_at(map, end);
    // Upper bounds from the fixed ends: a ramp can come down at its slope only.
    constexpr i32 kFree = 1 << 20;
    std::vector<i32> cap(n + 1, kFree);
    if (fixed_a >= 0) {
        cap[0] = fixed_a;
        for (std::size_t i = 0; i < n; ++i) cap[i + 1] = min_of(cap[i + 1], cap[i] >= kFree ? kFree : cap[i] + slope[i]);
    }
    if (fixed_b >= 0) {
        i32 c = fixed_b;
        cap[n] = min_of(cap[n], c);
        for (std::size_t i = n; i-- > 0;) {
            c = c >= kFree ? kFree : c + slope[i];
            cap[i] = min_of(cap[i], c);
        }
    }
    // Hold the level (docs/core/api.md 17.8). Each node may lie in a band: at least what the pieces
    // either side need (clearance) and a comfortable kGuideBandLowM over the ground, at most
    // kGuideBandHighM over it (more where the clearance asks) and what a fixed end's ramp allows.
    // The line through the bands is pulled taut, so it holds its level for as long as it can and
    // changes it at a steady grade; a node takes the nearest whole metre.
    std::vector<i32> h(n + 1, 0);
    std::vector<i32> need(n + 1, -kFree);
    std::vector<i32> lo(n + 1, -kFree);
    std::vector<i32> hi(n + 1, kFree);
    for (std::size_t k = 0; k <= n; ++k) {
        for (std::size_t i : {k - 1, k}) {
            if (i >= n) continue; // (k - 1 wraps at k 0)
            const Tile& t = map.tile(steps[i].x, steps[i].y);
            const i32 g = map.tile_high(steps[i].x, steps[i].y);
            need[k] = max_of(need[k], hard[i]);
            i32 band_lo = max_of(hard[i], g + kGuideBandLowM);
            i32 band_hi = max_of(band_lo, g + kGuideBandHighM);
            if (t.guide != 0) band_lo = band_hi = t.guide_level; // joining guideway already there: its level
            lo[k] = max_of(lo[k], band_lo);
            hi[k] = min_of(hi[k], band_hi);
        }
        hi[k] = min_of(max_of(hi[k], lo[k]), min_of(cap[k], kMaxHeight));
        lo[k] = min_of(lo[k], hi[k]);
    }
    if (fixed_a >= 0) lo[0] = hi[0] = fixed_a;
    if (fixed_b >= 0) lo[n] = hi[n] = fixed_b;
    {
        // Distance along the line counts straight pieces only (a diagonal stays level): nodes at
        // the same distance are one point, with the bands of all of them.
        std::vector<i32> gx;  // the points' distances
        std::vector<i32> glo, ghi;
        std::vector<std::size_t> group(n + 1, 0);
        i32 dist = 0;
        for (std::size_t k = 0; k <= n; ++k) {
            if (k > 0) dist += slope[k - 1];
            if (gx.empty() || gx.back() != dist) {
                gx.push_back(dist);
                glo.push_back(lo[k]);
                ghi.push_back(hi[k]);
            } else {
                glo.back() = max_of(glo.back(), lo[k]);
                ghi.back() = max_of(glo.back(), min_of(ghi.back(), hi[k]));
            }
            group[k] = gx.size() - 1;
        }
        const std::size_t g = gx.size();
        // Slopes are fractions (metres over straight pieces): every bend of the line lies on a
        // band's edge, a whole metre, so the line is exact in integers.
        struct Frac {
            i64 p, q; // q > 0
        };
        const auto less = [](Frac a, Frac b) { return a.p * b.q < b.p * a.q; };
        std::vector<Frac> sv(g, Frac{0, 1}); // each point's height, as a fraction
        // The start: a fixed level, else kGuideHeightM over the ground within its band.
        const i32 g0 = map.tile_high(steps[0].x, steps[0].y) + kGuideHeightM;
        i64 va = clamp_of(g0, glo[0], ghi[0]);
        std::size_t a = 0;
        sv[0] = Frac{va, 1};
        const auto fill = [&](std::size_t at, std::size_t to, Frac sl) { // the points after `at`, before `to`
            for (std::size_t j = at + 1; j < to; ++j) {
                const i64 dx = gx[j] - gx[at];
                sv[j] = Frac{va * sl.q + sl.p * dx, sl.q};
            }
        };
        while (a + 1 < g) {
            bool has_up = false, has_dn = false;
            Frac up{0, 1}, dn{0, 1}; // the slopes the line from a may take
            std::size_t iu = a, id = a;
            std::size_t pivot = g;
            i64 pv = 0;
            Frac used{0, 1};
            for (std::size_t b = a + 1; b < g; ++b) {
                const i64 dx = gx[b] - gx[a];
                const Frac su{ghi[b] - va, dx};
                const Frac sd{glo[b] - va, dx};
                if (has_dn && less(su, dn)) { // below what a lower point forces: bend over that point
                    pivot = id;
                    pv = glo[id];
                    used = dn;
                    break;
                }
                if (has_up && less(up, sd)) { // above what a higher point allows: bend under it
                    pivot = iu;
                    pv = ghi[iu];
                    used = up;
                    break;
                }
                if (!has_up || less(su, up)) {
                    up = su;
                    iu = b;
                    has_up = true;
                }
                if (!has_dn || less(dn, sd)) {
                    dn = sd;
                    id = b;
                    has_dn = true;
                }
            }
            if (pivot == g) { // through to the end: as level as the bands let it be
                used = Frac{0, 1};
                if (has_dn && dn.p > 0) used = dn;
                if (has_up && up.p < 0) used = up;
                fill(a, g, used);
                break;
            }
            fill(a, pivot, used);
            sv[pivot] = Frac{pv, 1};
            a = pivot;
            va = pv;
        }
        for (std::size_t k = 0; k <= n; ++k) {
            const Frac v = sv[group[k]];
            const i64 r = v.p >= 0 ? (2 * v.p + v.q) / (2 * v.q) : -((-2 * v.p + v.q) / (2 * v.q)); // the nearest whole metre
            h[k] = clamp_of(static_cast<i32>(r), lo[k], max_of(lo[k], hi[k]));
        }
    }
    if (fixed_a >= 0) h[0] = fixed_a;
    if (fixed_b >= 0) h[n] = fixed_b;
    for (int pass = 0; pass < 2; ++pass) { // the slopes: raise the lower side of any step too steep
        for (std::size_t i = 0; i < n; ++i) h[i + 1] = max_of(h[i + 1], h[i] - slope[i]);
        for (std::size_t i = n; i-- > 0;) h[i] = max_of(h[i], h[i + 1] - slope[i]);
    }
    // The fixed ends hold: nothing rises faster than a ramp can from them (the slopes stay within
    // bounds). Where that leaves too little room below, the plan says so at that tile.
    for (std::size_t k = 0; k <= n; ++k) h[k] = min_of(min_of(h[k], cap[k]), kMaxHeight); // (never above the highest level: the plan says where it has too little room)
    // Pylons: every kGuideMaxSpanTiles tiles at most, as far apart as the ground lets them be.
    std::vector<u8> pylon(n, 0);
    const auto supported = [&](std::size_t i) {
        const Tile& t = map.tile(steps[i].x, steps[i].y);
        return (t.flags & kTilePylon) != 0 || t.station != 0 || t.depot != 0 || min_of(h[i], h[i + 1]) <= map.tile_high(steps[i].x, steps[i].y) + 1;
    };
    const auto can_stand = [&](std::size_t i) {
        const Tile& t = map.tile(steps[i].x, steps[i].y);
        const bool lineside = t.track != 0 && track_takes_pylon(t) && t.owner == options.company; // its own railway's lineside
        if ((t.road != 0 && !road_takes_pylon(t.road)) || (t.track != 0 && !lineside) || t.station != 0 || t.depot != 0 || (t.formation != kFormNone && !lineside) ||
            t.bridge != kAxisNone || (t.flags & kTileBlocked) != 0)
            return false;
        return min_of(h[i], h[i + 1]) - map.tile_low(steps[i].x, steps[i].y) <= kGuidePylonMaxM;
    };
    i32 last = -1; // the last support (a tile index), -1: before the start
    if (guide_meets_at(map, from) >= 0) last = -1; // the guideway or track it starts from carries its first beam end
    else if (!supported(0) && can_stand(0)) {
        pylon[0] = 1;
        last = 0;
    }
    for (std::size_t i = 0; i < n; ++i) {
        if (supported(i) || pylon[i] != 0) {
            last = static_cast<i32>(i);
            continue;
        }
        if (static_cast<i32>(i) - last < kGuideMaxSpanTiles) continue;
        // The farthest tile back from here that can carry a pylon.
        for (i32 k = static_cast<i32>(i); k > last; --k)
            if (can_stand(static_cast<std::size_t>(k))) {
                pylon[static_cast<std::size_t>(k)] = 1;
                last = k;
                break;
            }
        // None: the next tile that can carry one gets it (the gap as short as it can be; the plan
        // says the span is too long).
    }
    if (guide_meets_at(map, end) < 0 && !supported(n - 1) && pylon[n - 1] == 0) // its far end stands on a pylon too
        for (i32 k = static_cast<i32>(n) - 1; k > last; --k)
            if (can_stand(static_cast<std::size_t>(k))) {
                pylon[static_cast<std::size_t>(k)] = 1;
                break;
            }
    std::vector<TrackItem> items;
    for (std::size_t i = 0; i < n; ++i) {
        const RouteStep& st = steps[i];
        u8 formation = kFormFlat;
        i32 level = 0;
        if (!rules::formation_for_piece(st.piece, st.dir, 2 * h[i], 2 * h[i + 1], formation, level)) return none;
        TrackItem it;
        it.x = st.x;
        it.y = st.y;
        it.layer = kLayerGuide;
        it.piece = static_cast<u8>(st.piece);
        it.formation = formation;
        it.level = static_cast<i8>(level);
        it.bridge_kind = pylon[i];
        it.rail = kRailMaglev;
        items.push_back(it);
    }
    (void)content;
    Command c = cmd::lay_track(items);
    c.company = options.company;
    return c;
}

// How many pieces must pass after a climb before the next, for a gradient of 1 m per g tiles.
i32 cool_after(Piece p, i32 g) { return piece_is_straight(p) ? g - 1 : max_of(0, (707 * g + 999) / 1000 - 1); }

Profiled profile_route(const Map& map, const Content& content, const std::vector<RouteStep>& steps, Node from, Node end, const DragOptions& options, i32 start_h2,
                       i32 finish_h2, bool open_start, bool open_end, const std::vector<std::pair<i32, i32>>* twin_of) {
    Profiled out;
    out.c = cmd::lay_track({});
    out.c.company = options.company;
    const std::size_t n = steps.size();
    if (n == 0) return out;
    const i32 g = clamp_of(options.grade_tiles, 1, 8);
    const std::size_t cools = static_cast<std::size_t>(g);

    // A bridge may end at the route's own end only where nothing but the same straight goes on beyond it.
    const auto open_beyond = [&](const RouteStep& st, bool exit_node) {
        const Edge e = (st.dir == 0) == exit_node ? kPieceEndB[st.piece] : kPieceEndA[st.piece];
        const i32 bx = st.x + kEdgeDx[e];
        const i32 by = st.y + kEdgeDy[e];
        if (!map.has_tile(bx, by)) return true;
        const u8 t = map.tile(bx, by).track;
        return t == 0 || t == piece_bit(st.piece);
    };
    open_start = open_start && open_beyond(steps[0], false);
    open_end = open_end && open_beyond(steps[n - 1], true);
    // How much straight track of the same line lies on either side of each step: a bridge
    // needs that much for its abutments.
    std::vector<i32> straight_before(n, 0);
    std::vector<i32> straight_after(n, 0);
    for (std::size_t i = 1; i < n; ++i)
        if (piece_is_straight(steps[i].piece) && steps[i - 1].piece == steps[i].piece) straight_before[i] = straight_before[i - 1] + 1;
    for (std::size_t i = n - 1; i-- > 0;)
        if (piece_is_straight(steps[i].piece) && steps[i + 1].piece == steps[i].piece) straight_after[i] = straight_after[i + 1] + 1;

    // The tiles, once. Heights are in half metres from here on. The ones worth considering: from a
    // cutting under the lowest ground to a tall bridge over the highest.
    std::vector<StepInfo> info(n);
    i32 lo = kMaxHeight;
    i32 hi = 0;
    for (std::size_t i = 0; i < n; ++i) {
        const RouteStep& st = steps[i];
        if (!map.has_tile(st.x, st.y)) return out;
        StepInfo& si = info[i];
        si.t = &map.tile(st.x, st.y);
        si.blocked = (si.t->flags & kTileBlocked) != 0;
        si.road_deck = (si.t->flags & kTileRoadDeck) != 0;
        rules::corners_of(map, st.x, st.y, si.h);
        if (twin_of != nullptr && i < twin_of->size() && (*twin_of)[i].first >= 0) { // the double track's first line beside it: its heights here
            si.par_in = (*twin_of)[i].first;
            si.par_out = (*twin_of)[i].second;
            si.twin = true;
        }
        // Within an abutment's reach beyond the end of a bridge that is there.
        for (const u8 axis : {static_cast<u8>(kAxisNS), static_cast<u8>(kAxisEW)}) {
            const i32 dx = axis == kAxisEW ? 1 : 0;
            const i32 dy = axis == kAxisNS ? 1 : 0;
            for (const i32 sgn : {-1, 1})
                for (i32 k = 1; k <= 3 && si.abut == kAxisNone; ++k) {
                    const i32 bx = st.x + sgn * dx * k;
                    const i32 by = st.y + sgn * dy * k;
                    if (!map.has_tile(bx, by)) break;
                    const Tile& b = map.tile(bx, by);
                    if (b.bridge != axis) continue;
                    if (k > rules::abutment_tiles(content, b.bridge_kind)) break;
                    // An end: the tile beyond it, towards this one, is not the same deck.
                    const i32 nx = bx - sgn * dx;
                    const i32 ny = by - sgn * dy;
                    const Tile& nb = map.tile(nx, ny);
                    if (nb.bridge == axis && nb.bridge_level == b.bridge_level) break;
                    si.abut = axis;
                }
        }
        si.flat = si.h[0] == si.h[1] && si.h[1] == si.h[2] && si.h[2] == si.h[3];
        si.no_level_road = options.bridge_roads && !options.level_crossing && si.t->road != 0 && (si.t->track & piece_bit(st.piece)) == 0;
        for (const ForceStretch& f : options.force)
            if (st.x >= min_of(f.x0, f.x1) && st.x <= max_of(f.x0, f.x1) && st.y >= min_of(f.y0, f.y1) && st.y <= max_of(f.y0, f.y1)) si.force = static_cast<u8>(f.kind);
        if (options.match_parallel && piece_is_straight(st.piece) && si.t->formation == kFormNone) { // the same piece on a tile beside it
            const Edge in = st.dir == 0 ? kPieceEndA[st.piece] : kPieceEndB[st.piece];
            const Edge outward = opposite_edge(in);
            for (const int side : {1, 3}) {
                const Edge e = static_cast<Edge>((in + side) & 3);
                const i32 nx = st.x + kEdgeDx[e];
                const i32 ny = st.y + kEdgeDy[e];
                if (!map.has_tile(nx, ny)) continue;
                const Tile& nb = map.tile(nx, ny);
                if ((nb.track & piece_bit(st.piece)) == 0) continue;
                si.par_in = formation_edge_mm(nb.formation, nb.formation_level, in) / 500;
                si.par_out = formation_edge_mm(nb.formation, nb.formation_level, outward) / 500;
                break;
            }
        }
        lo = min_of(lo, static_cast<i32>(map.tile_low(st.x, st.y)));
        hi = max_of(hi, static_cast<i32>(map.tile_high(st.x, st.y)));
    }
    // It starts on the track that is there, else at the level asked for, else on the ground.
    // Buildings to buy (buy_buildings): one pass over the objects, only when the route meets one. A building
    // is priced on the first of its tiles the route crosses (the plan prices it once); its other tiles 1.
    if (options.buy_buildings) {
        std::vector<std::pair<u32, std::size_t>> want; // tile, step
        for (std::size_t i = 0; i < n; ++i)
            if (info[i].blocked && (info[i].t->flags & kTilePylon) == 0) want.push_back({map.tile_index(steps[i].x, steps[i].y), i});
        std::sort(want.begin(), want.end());
        if (!want.empty())
            for (u32 o = 0; o < map.objects.slot_count(); ++o) {
                if (!map.objects.alive_at(o)) continue;
                const MapObject& mo = map.objects.at(o);
                const ObjectType& ot = content.objects[mo.type];
                if (ot.fp_w == 0 || (ot.flags & kObjBlocks) == 0) continue;
                const bool buyable = !ot.keep && ot.plot != 2 /* industry */ && ot.category == ObjCategory::Building && ot.per_people == 0;
                const i32 fw = (mo.rot & 1) != 0 ? ot.fp_h : ot.fp_w;
                const i32 fh = (mo.rot & 1) != 0 ? ot.fp_w : ot.fp_h;
                const i32 x0 = (mo.x_mm - fw * kHalfTileMm) / kTileMm;
                const i32 y0 = (mo.y_mm - fh * kHalfTileMm) / kTileMm;
                std::size_t first = n;
                for (i32 y = y0; y < y0 + fh; ++y)
                    for (i32 x = x0; x < x0 + fw; ++x) {
                        if (!map.has_tile(x, y)) continue;
                        auto it = std::lower_bound(want.begin(), want.end(), std::pair<u32, std::size_t>{map.tile_index(x, y), 0});
                        for (; it != want.end() && it->first == map.tile_index(x, y); ++it) {
                            if (!buyable) info[it->second].buy = -1;
                            else if (info[it->second].buy == 0) info[it->second].buy = 1;
                            first = min_of(first, it->second);
                        }
                    }
                if (buyable && first < n) info[first].buy = balance::kPriceClearPerson * ot.population + balance::kPriceClearTile * fw * fh;
            }
        for (StepInfo& si : info)
            if (si.buy < 0) si.buy = 0;
    }
    // A route whose first or last tile is built on already (a branch from the side of a line's tile, a
    // join onto one): that tile's formation sets the level at the node.
    const auto formation_h2 = [&](const RouteStep& st, bool exit_node) {
        const Tile& t = map.tile(st.x, st.y);
        if (t.formation == kFormNone) return -1;
        const Edge in = st.dir == 0 ? kPieceEndA[st.piece] : kPieceEndB[st.piece];
        const Edge ex = st.dir == 0 ? kPieceEndB[st.piece] : kPieceEndA[st.piece];
        return formation_edge_mm(t.formation, t.formation_level, exit_node ? ex : in) / 500;
    };
    i32 start = start_h2 >= 0 ? start_h2 : track_h2_at(map, from);
    if (start < 0) start = formation_h2(steps[0], false);
    if (start < 0 && options.start_level >= 0) start = options.start_level * 2;
    if (start < 0) {
        const RouteStep& st = steps[0];
        const Edge entry = st.dir == 0 ? kPieceEndA[st.piece] : kPieceEndB[st.piece];
        const i32 c0 = map.corner(st.x + (entry == kEdgeE ? 1 : 0), st.y + (entry == kEdgeN ? 1 : 0));
        const i32 c1 = map.corner(st.x + (entry == kEdgeW ? 0 : 1), st.y + (entry == kEdgeS ? 0 : 1));
        i32 ground = (c0 + c1 + 1) / 2;
        const Tile& t = *info[0].t;
        if (t.ground == static_cast<u8>(Ground::Water)) ground = max_of(ground, t.water_level + 1);
        start = ground * 2;
    }
    i32 finish = finish_h2 >= 0 ? finish_h2 : track_h2_at(map, end);
    if (finish < 0) finish = formation_h2(steps[n - 1], true);
    if (finish < 0 && options.end_level >= 0) finish = options.end_level * 2;
    // A branch from (or a join onto) a tile of the company's line that climbs: that tile is laid level
    // at the height the line meets it with, its ramps re-profiled (docs/mechanics/19 4.5). At most two
    // such tiles, whose ramps do not touch each other.
    std::vector<TrackItem> ramps;
    if (start_h2 < 0 && finish_h2 < 0) { // (not for a stretch of a line: its ends are given)
        int relays = 0;
        for (std::size_t i = 0; i < n && relays < 2; ++i) {
            const RouteStep& st = steps[i];
            const Tile& t = *info[i].t;
            if (t.formation == kFormNone || form_kind(t.formation) == kFormFlat || (t.track & piece_bit(st.piece)) != 0 || lone_piece(t) < 0) continue;
            const Edge in = st.dir == 0 ? kPieceEndA[st.piece] : kPieceEndB[st.piece];
            const Edge ex = st.dir == 0 ? kPieceEndB[st.piece] : kPieceEndA[st.piece];
            i32 h2 = i == 0 && start >= 0 ? start : meets_h2(t, in);
            if (h2 < 0) h2 = i + 1 == n && finish >= 0 ? finish : meets_h2(t, ex);
            if (h2 < 0) h2 = formation_edge_mm(t.formation, t.formation_level, in) / 500;
            h2 &= ~1;
            std::vector<TrackItem> r;
            if (!level_tile(map, st.x, st.y, h2, options.company, r)) continue;
            bool clash = false;
            for (const TrackItem& a : r)
                for (const TrackItem& b : ramps) clash = clash || (a.x == b.x && a.y == b.y);
            if (clash) continue;
            info[i].relay_h2 = h2;
            ramps.insert(ramps.end(), r.begin(), r.end());
            if (i == 0) start = h2;
            if (i + 1 == n) finish = h2;
            ++relays;
        }
    }
    lo = max_of(0, lo - balance::kCutMax - 2) * 2;
    hi = min_of(static_cast<i32>(kMaxHeight), hi + 12) * 2;
    lo = min_of(lo, start);
    hi = max_of(hi, start);
    if (finish >= 0) {
        lo = min_of(lo, finish);
        hi = max_of(hi, finish);
    }
    const std::size_t levels = static_cast<std::size_t>(hi - lo + 1);
    const bool level_only = options.profile == Profile::StayLevel;

    // Best score of the route up to and including step i, leaving it at height l with slope s
    // (0 falling, 1 level, 2 rising: the trend, kept through the level pieces of a gentle
    // gradient) and c pieces still to pass before it may climb again. Two rows of scores; for
    // every step the way back (slope and cool of the step before) and the structure chosen.
    const std::size_t row = levels * 3 * cools;
    thread_local std::vector<i64> prev_row, cur_row;
    thread_local std::vector<u8> back, made;
    prev_row.assign(row, -1);
    cur_row.assign(row, -1);
    back.assign(n * row, 0);
    made.assign(n * levels * 3, 0);
    const auto at = [&](std::size_t li, int s, std::size_t c) { return (li * 3 + static_cast<std::size_t>(s)) * cools + c; };
    i32 band_lo = start;
    i32 band_hi = start;
    for (std::size_t i = 0; i < n; ++i) {
        const RouteStep& st = steps[i];
        const i32 climb = piece_is_straight(st.piece) ? 2 : 1; // half metres a climbing piece gains
        const std::size_t after = static_cast<std::size_t>(cool_after(st.piece, g));
        std::fill(cur_row.begin(), cur_row.end(), -1);
        for (i32 a = band_hi; a >= band_lo; --a) { // higher first: equal scores keep the higher line
            if (a < lo || a > hi) continue;
            const std::size_t li = static_cast<std::size_t>(a - lo);
            for (int s = 0; s < 3; ++s) {
                const i32 d = (s - 1) * climb;
                if (d != 0 && level_only) continue;
                const i32 leave = a + d;
                if (leave < lo || leave > hi) continue;
                // A bridge needs straight track beyond each end for its abutments (or the route's own end).
                Choice ch = choose(map, content, st, info[i], a, d, true, options.bridge_kind);
                if (ch.layer == kLayerBridge && ch.cost > 0 && info[i].force != static_cast<u8>(Force::Bridge)) {
                    const i32 need = rules::abutment_tiles(content, ch.kind);
                    const bool room = (straight_before[i] >= need || (open_start && straight_before[i] == static_cast<i32>(i))) &&
                                      (straight_after[i] >= need || (open_end && straight_after[i] == static_cast<i32>(n - 1 - i)));
                    if (!room) ch = choose(map, content, st, info[i], a, d, false, options.bridge_kind);
                }
                const std::size_t lo_out = static_cast<std::size_t>(leave - lo);
                made[(i * levels + lo_out) * 3 + static_cast<std::size_t>(s)] =
                    static_cast<u8>(ch.layer | ((ch.kind & 15u) << 2) | (ch.cost >= kBadCost ? 0x40u : 0u) | (ch.wants_structure ? 0x80u : 0u));
                i64 here = ch.cost + balance::kProfileLevelCost * abs_of(d) / 2;
                if (info[i].twin && (a != info[i].par_in || leave != info[i].par_out)) here += kTwinCost; // the double track's lines level with each other
                const auto relax = [&](i64 before, int ps, std::size_t pc) {
                    if (before < 0) return;
                    std::size_t c = 0;
                    int ns = s;
                    i64 total = before + here;
                    if (s != 1) { // a climb: only once the last has had its run
                        if (pc != 0) return;
                        c = after;
                        if (ps != s && i > 0) total += balance::kProfileBendCost;
                    } else {
                        c = pc > 0 ? pc - 1 : 0;
                        ns = pc > 0 ? ps : 1; // still within a gentle gradient: its trend
                        if (ns != ps && i > 0) total += balance::kProfileBendCost;
                    }
                    const std::size_t o = at(lo_out, ns, c);
                    if (cur_row[o] < 0 || total < cur_row[o]) {
                        cur_row[o] = total;
                        back[i * row + o] = static_cast<u8>(ps | (pc << 2) | (s << 5)); // the trend before, its cool, this piece's own slope
                    }
                };
                if (i == 0) {
                    if (a == start) relax(0, 1, 0);
                    continue;
                }
                for (int ps = 0; ps < 3; ++ps)
                    for (std::size_t pc = 0; pc < cools; ++pc) relax(prev_row[at(li, ps, pc)], ps, pc);
            }
        }
        std::swap(prev_row, cur_row);
        band_lo = max_of(lo, band_lo - climb);
        band_hi = min_of(hi, band_hi + climb);
    }
    // The best end: at the level asked for (track there, or end_level), else at a whole metre (what
    // comes next, a straight, a platform, a turnout, a bridge, lies on whole metres). When the asked
    // level is out of reach, the nearest the line can reach; the plan says so (ClimbTooSteep).
    i64 best = -1;
    i32 best_miss = 0;
    std::size_t best_o = 0;
    for (i32 h = hi; h >= lo; --h) {
        if ((h & 1) != 0 && h != finish) continue;
        const i32 miss = finish >= 0 ? abs_of(h - finish) : 0;
        const std::size_t li = static_cast<std::size_t>(h - lo);
        for (int s = 0; s < 3; ++s)
            for (std::size_t c = 0; c < cools; ++c) {
                const i64 v = prev_row[at(li, s, c)];
                if (v < 0) continue;
                if (best < 0 || miss < best_miss || (miss == best_miss && v < best)) {
                    best = v;
                    best_miss = miss;
                    best_o = at(li, s, c);
                }
            }
    }
    if (best < 0) return out;
    std::vector<TrackItem> items(n);
    out.bad_at.assign(n, 0);
    out.h2.assign(n + 1, 0);
    std::vector<u8> wants(n, 0);
    std::size_t o = best_o;
    for (std::size_t i = n; i-- > 0;) {
        const std::size_t li = o / cools / 3;
        const RouteStep& st = steps[i];
        const i32 climb = piece_is_straight(st.piece) ? 2 : 1;
        const u8 bk = back[i * row + o];
        const int ps = bk & 3;
        const std::size_t pc = (bk >> 2) & 7u;
        const int s = bk >> 5;
        const i32 leave = lo + static_cast<i32>(li);
        const i32 enter = leave - (s - 1) * climb;
        const u8 mk = made[(i * levels + li) * 3 + static_cast<std::size_t>(s)];
        TrackItem& it = items[i];
        it.x = st.x;
        it.y = st.y;
        it.layer = mk & 3u;
        it.piece = st.piece;
        u8 formation = kFormFlat;
        i32 level = enter / 2;
        if (it.layer == kLayerSurface) rules::formation_for_piece(st.piece, st.dir, enter, leave, formation, level);
        it.formation = formation;
        it.level = static_cast<i8>(level);
        it.bridge_kind = static_cast<u8>((mk >> 2) & 15u);
        it.relay = info[i].relay_h2 >= 0;
        out.h2[i + 1] = leave;
        out.h2[i] = enter;
        if ((mk & 0x40u) != 0) {
            ++out.bad;
            out.bad_at[i] = 1;
            wants[i] = !piece_is_straight(st.piece) && (mk & 0x80u) != 0;
        }
        it.rail = options.rail;
        o = at(static_cast<std::size_t>(enter - lo), ps, pc);
    }
    out.score = best;
    for (std::size_t i = 0; i < n; ++i) { // runs of diagonals that want a structure, a good tile or two between them joined
        if (wants[i] == 0) continue;
        if (!out.stretches.empty() && static_cast<i32>(i) - out.stretches.back().second <= 3) out.stretches.back().second = static_cast<i32>(i);
        else out.stretches.push_back({static_cast<i32>(i), static_cast<i32>(i)});
    }
    const std::size_t route_items = items.size();
    items.insert(items.end(), ramps.begin(), ramps.end());
    out.c = cmd::lay_track(items);
    out.c.company = options.company;
    if (!ramps.empty()) out.c.a[3] = static_cast<i32>(route_items);
    if (options.buy_buildings) out.c.a[4] = 1; // the line's own items; the rest relay what is there
    if (finish >= 0) { // the far end asked for: the plan checks the line gets there (ClimbTooSteep)
        i32 can = 0;   // half metres the route can climb at this gradient
        i32 cool = 0;
        for (const RouteStep& st : steps) {
            if (cool == 0) {
                can += piece_is_straight(st.piece) ? 2 : 1;
                cool = cool_after(st.piece, g);
            } else {
                --cool;
            }
        }
        out.c.a[1] = finish + 1;
        out.c.a[2] = can / 2;
    }
    return out;
}

Command profile_route_cmd(const Map& map, const Content& content, const std::vector<RouteStep>& steps, Node from, Node end, const DragOptions& options) {
    return profile_route(map, content, steps, from, end, options).c;
}

// A route as runs: (move x, move y, pieces). Moves as step_from's.
struct Run {
    i32 mx = 0;
    i32 my = 0;
    i32 count = 0;
};

bool walk_runs(Node a, const std::vector<Run>& runs, std::vector<RouteStep>& out) {
    out.clear();
    Node at = a;
    for (const Run& r : runs)
        for (i32 k = 0; k < r.count; ++k) {
            RouteStep st;
            if (!step_from(at, r.mx, r.my, st)) return false;
            out.push_back(st);
            at = st.to;
        }
    return true;
}

// Routes from `from` to `end` that cross the diagonal stretch [bad_first, bad_last] of `steps` on a
// straight instead (docs/mechanics/19 4.2), nearest the drawn route first.
std::vector<std::vector<RouteStep>> bend_candidates(Node from, Node end, const std::vector<RouteStep>& steps, i32 bad_first, i32 bad_last) {
    std::vector<std::vector<RouteStep>> out;
    // The runs of the route.
    std::vector<Run> runs;
    Node at = from;
    for (const RouteStep& st : steps) {
        const i32 mx = st.to.hx - at.hx;
        const i32 my = st.to.hy - at.hy;
        if (runs.empty() || runs.back().mx != mx || runs.back().my != my) runs.push_back(Run{mx, my, 0});
        runs.back().count++;
        at = st.to;
    }
    // The diagonal run holding the stretch, and where in it the stretch starts.
    std::size_t r = 0;
    i32 index = 0;
    for (; r < runs.size(); ++r) {
        if (bad_first < index + runs[r].count) break;
        index += runs[r].count;
    }
    if (r >= runs.size() || runs[r].mx == 0 || runs[r].my == 0 || abs_of(runs[r].mx) != 1) return out;
    const Run diag = runs[r];
    const i32 j = bad_first - index;                 // diagonals before the stretch, within the run
    const i32 m = bad_last - bad_first + 1;          // diagonals in the stretch
    const i32 a = max_of(0, j - 2);                  // the straight starts a little before it
    const Run sx{2 * diag.mx, 0, 0};
    const Run sy{0, 2 * diag.my, 0};
    std::vector<RouteStep> trial;
    const auto emit = [&](const std::vector<Run>& mid) {
        std::vector<Run> all(runs.begin(), runs.begin() + static_cast<std::ptrdiff_t>(r));
        for (const Run& x : mid)
            if (x.count > 0) all.push_back(x);
        all.insert(all.end(), runs.begin() + static_cast<std::ptrdiff_t>(r) + 1, runs.end());
        if (walk_runs(from, all, trial) && !trial.empty() && trial.back().to.hx == end.hx && trial.back().to.hy == end.hy) out.push_back(trial);
    };
    // 2. A crossing straight inserted: diagonal, straight k, diagonal, straight k the other way, diagonal.
    for (i32 k = (m + 1) / 2 + 1; k <= m + 8; ++k) {
        const i32 rest = diag.count - a - 2 * k;
        if (rest < 1) break;
        for (int order = 0; order < 2; ++order) {
            Run first = order == 0 ? sx : sy;
            Run second = order == 0 ? sy : sx;
            first.count = k;
            second.count = k;
            emit({Run{diag.mx, diag.my, a}, first, Run{diag.mx, diag.my, 1}, second, Run{diag.mx, diag.my, rest - 1}});
        }
    }
    // 3. The route's own straight run moved onto the stretch (a two-run dogleg).
    if (runs.size() == 2) {
        std::vector<Run> all = {Run{diag.mx, diag.my, a}, runs[1 - r], Run{diag.mx, diag.my, diag.count - a}};
        if (walk_runs(from, all, trial) && !trial.empty() && trial.back().to.hx == end.hx && trial.back().to.hy == end.hy) out.push_back(trial);
    }
    return out;
}

} // namespace

Command drag_remove(const Map& map, Node from, Node to, const DragOptions& options) {
    std::vector<RouteStep> steps;
    std::vector<TrackItem> items;
    Node end = from;
    if (route_between(from, to, options.bend_late, steps, end)) {
        for (const RouteStep& st : steps) {
            if (!map.has_tile(st.x, st.y)) continue;
            const Tile& t = map.tile(st.x, st.y);
            TrackItem it;
            it.x = st.x;
            it.y = st.y;
            it.piece = st.piece;
            if ((t.track & piece_bit(st.piece)) != 0) {
                it.layer = kLayerSurface;
                it.formation = t.formation;
                it.level = t.formation_level;
                items.push_back(it);
            }
            if (t.bridge != kAxisNone && axis_piece(t.bridge) == st.piece) {
                it.layer = kLayerBridge;
                it.level = t.bridge_level;
                items.push_back(it);
            }
            if (t.tunnel != kAxisNone && axis_piece(t.tunnel) == st.piece) {
                it.layer = kLayerTunnel;
                it.level = t.tunnel_level;
                items.push_back(it);
            }
            if ((t.guide & piece_bit(st.piece)) != 0) { // an elevated guideway (its pylon goes with its tile's last piece)
                it.layer = kLayerGuide;
                it.formation = t.guide_form;
                it.level = t.guide_level;
                items.push_back(it);
            }
        }
    }
    Command c = cmd::lift_track(items);
    c.company = options.company;
    return c;
}

Command rail_along(const Map& map, Node from, Node to, u8 kind, u8 company) {
    std::vector<RouteStep> steps;
    std::vector<RailItem> items;
    Node end = from;
    if (route_between(from, to, false, steps, end)) {
        for (const RouteStep& st : steps) {
            if (!map.has_tile(st.x, st.y)) continue;
            const Tile& t = map.tile(st.x, st.y);
            RailItem it;
            it.x = st.x;
            it.y = st.y;
            it.kind = kind;
            const bool straight_axis = piece_is_straight(st.piece);
            for (u8 layer = 0; layer < 3; ++layer) {
                const bool has = layer == kLayerSurface ? (t.track & piece_bit(st.piece)) != 0
                                                        : (straight_axis && (layer == kLayerBridge ? t.bridge != kAxisNone && axis_piece(t.bridge) == st.piece
                                                                                                    : t.tunnel != kAxisNone && axis_piece(t.tunnel) == st.piece));
                if (!has) continue;
                bool seen = false;
                for (const RailItem& o : items) seen = seen || (o.x == it.x && o.y == it.y && o.layer == layer);
                if (seen) continue;
                it.layer = layer;
                items.push_back(it);
            }
        }
    }
    Command c = cmd::set_rail(items);
    c.company = company;
    return c;
}

std::vector<PieceRef> track_path(const Map& map, PieceRef a, PieceRef b, u32 most) {
    std::vector<PieceRef> path;
    if (!piece_present(map, a) || !piece_present(map, b)) return path;
    if (ref_key(a) == ref_key(b)) {
        path.push_back(a);
        return path;
    }
    std::map<PieceRef, PieceRef> parent; // (ordered: the search is the same every time)
    std::queue<PieceRef> open;
    for (const PieceRef r : {ref_key(a), ref_key(a) | 1u}) {
        parent[r] = r;
        open.push(r);
    }
    PieceRef found = 0;
    bool reached = false;
    while (!open.empty() && parent.size() < most && !reached) {
        const PieceRef r = open.front();
        open.pop();
        RefList next;
        successors(map, r, next);
        for (int i = 0; i < next.n && !reached; ++i) {
            if (!parent.emplace(next.v[i], r).second) continue;
            if (ref_key(next.v[i]) == ref_key(b)) {
                found = next.v[i];
                reached = true;
            }
            open.push(next.v[i]);
        }
    }
    if (!reached) return path;
    for (PieceRef r = found;; r = parent[r]) {
        path.push_back(r);
        if (parent[r] == r) break;
    }
    std::reverse(path.begin(), path.end());
    return path;
}

namespace {
Node ref_entry_node(const Map& map, PieceRef r) {
    const Edge e = ref_entry_edge(r);
    return Node{2 * map.tile_x(ref_tile(r)) + kEdgeHx[e], 2 * map.tile_y(ref_tile(r)) + kEdgeHy[e]};
}
Node ref_exit_node(const Map& map, PieceRef r) {
    const Edge e = ref_exit_edge(r);
    return Node{2 * map.tile_x(ref_tile(r)) + kEdgeHx[e], 2 * map.tile_y(ref_tile(r)) + kEdgeHy[e]};
}
} // namespace

namespace {
Command passing_loop_once(const Map& map, const Content& content, PieceRef a, PieceRef b, bool left, const DragOptions& options, std::string* why) {
    Command none = cmd::lay_track({});
    none.company = options.company;
    const auto fail = [&](const char* text) {
        if (why != nullptr) *why = text;
        return none;
    };
    const std::vector<PieceRef> p = track_path(map, a, b);
    if (p.empty()) return fail("Point at two places on the same line: no track joins them.");
    const std::size_t n = p.size();
    if (n < 8) return fail("Too short for a passing loop: drag along at least eight tiles of the line.");
    for (const PieceRef r : p) {
        if (ref_layer(r) != kLayerSurface) return fail("A passing loop goes beside track on the ground, not on a bridge, in a tunnel or on a guideway.");
        if (curve_at(map, r) >= 0) return fail("A passing loop needs a straight stretch: the line curves here. Start it after the curve.");
    }
    std::vector<Node> node(n + 1);
    node[0] = ref_entry_node(map, p[0]);
    for (std::size_t i = 0; i < n; ++i) node[i + 1] = ref_exit_node(map, p[i]);
    // The twin of the middle, two pieces in from each end, joined back to the line at both ends.
    std::vector<RouteStep> middle;
    for (std::size_t k = 2; k + 2 < n; ++k) {
        RouteStep st;
        st.x = map.tile_x(ref_tile(p[k]));
        st.y = map.tile_y(ref_tile(p[k]));
        st.piece = ref_piece(p[k]);
        st.dir = ref_dir(p[k]);
        st.to = node[k + 1];
        middle.push_back(st);
    }
    std::vector<RouteStep> tw;
    Node twin_from;
    if (!twin_route(middle, node[2], left, tw, twin_from)) return fail("The line bends too sharply here for a second track beside it.");
    const Node twin_to = tw.back().to;
    const auto heading_of = [&](Node from, const RouteStep& st) { return move_heading(from, st.to); };
    const int h_in = static_cast<int>(ref_heading(p[0]));
    const int h_out = static_cast<int>(ref_heading(p[n - 1]));
    std::vector<RouteStep> route;
    bool joined = false;
    for (const bool diag_first : {true, false}) {
        std::vector<RouteStep> in, out;
        if (!dogleg(node[0], twin_from, diag_first, in) || in.empty()) continue;
        for (const bool diag_last : {false, true}) {
            if (!dogleg(twin_to, node[n], diag_last, out) || out.empty()) continue;
            std::vector<RouteStep> all = in;
            all.insert(all.end(), tw.begin(), tw.end());
            all.insert(all.end(), out.begin(), out.end());
            // Points at each end: the loop leaves and rejoins the line at 45 degrees; no turn on it over 45.
            bool ok = true;
            Node at = node[0];
            int last = -1, first = -1;
            for (std::size_t k = 0; k < all.size() && ok; ++k) {
                const int h = heading_of(at, all[k]);
                ok = h >= 0 && (last < 0 || heading_turn(static_cast<u32>(last), static_cast<u32>(h)) != 2);
                if (k == 0) ok = ok && abs_of(heading_turn(static_cast<u32>(h_in), static_cast<u32>(h))) == 1;
                if (k == 0) first = h;
                last = h;
                at = all[k].to;
            }
            ok = ok && abs_of(heading_turn(static_cast<u32>(last), static_cast<u32>(h_out))) == 1;
            // And with the line beyond its ends: where the line bends at (or just past) the points, a loop that
            // meets the stretch at 45 degrees may meet the bend at 90, a way no train can take (the line's own
            // track between the points being one-way the other way, trains had no route at all).
            if (ok) {
                RefList after;
                successors(map, p[n - 1], after);
                for (int q = 0; q < after.n && ok; ++q) ok = heading_turn(static_cast<u32>(last), ref_heading(after.v[q])) != 2;
                RefList before; // the pieces before `a`, directed away from it
                successors(map, ref_reverse(p[0]), before);
                for (int q = 0; q < before.n && ok; ++q) ok = heading_turn((ref_heading(before.v[q]) + 4u) & 7u, static_cast<u32>(first)) != 2;
            }
            if (!ok) continue;
            route = all;
            joined = true;
            break;
        }
        if (joined) break;
    }
    if (!joined) return fail("The line bends too sharply near its ends for points: start or end the loop on a straighter stretch.");
    std::vector<PieceRef> loop;
    for (const RouteStep& st : route) {
        if (!map.has_tile(st.x, st.y)) return fail("The loop would run off the map.");
        const PieceRef r = make_ref(map.tile_index(st.x, st.y), kLayerSurface, st.piece, st.dir);
        if (piece_present(map, r)) return fail("There is track already where the loop would go: try the other side.");
        if (map.tile(st.x, st.y).ground == static_cast<u8>(Ground::Water) || (map.tile(st.x, st.y).flags & kTileBlocked) != 0)
            return fail("Water or a building is where the loop would go: try the other side, or a shorter stretch.");
        loop.push_back(r);
    }
    DragOptions o = options;
    o.curve_radius_m = -1; // points and a short loop: kinks
    o.tracks = 1;
    o.signal_every = 0;
    o.station_throat = false;
    o.rail = piece_rail(map, p[n / 2]);
    Command c = lay_route(map, content, loop, o);
    if (c.ext.empty()) return fail("The loop cannot be laid there.");
    std::vector<TrackItem> items;
    track_items_of(c, items);
    std::vector<TrackCurve> curves;
    track_curves_of(c, curves);
    const std::size_t own = items.size();
    // Left-hand running: the track on the left, seen from `a`, carries the trains from `a` to `b`.
    // Each track gets an exit signal on the last plain piece before the far points, facing its trains.
    const bool loop_forward = left;
    const auto plain_after = [&](PieceRef r, const std::vector<TrackItem>& its) {
        const Tile& t = map.tile_at(ref_tile(r));
        u8 mask = t.track;
        for (const TrackItem& it : its)
            if (it.layer == kLayerSurface && map.tile_index(it.x, it.y) == ref_tile(r)) mask = static_cast<u8>(mask | piece_bit(static_cast<Piece>(it.piece)));
        return !surface_piece_in_conflict(mask, ref_piece(r));
    };
    // On the loop.
    bool loop_sig = false;
    for (std::size_t s = 1; s + 1 < loop.size() && !loop_sig; ++s) {
        const std::size_t k = loop_forward ? loop.size() - 1 - s : s;
        const PieceRef r = loop_forward ? loop[k] : ref_reverse(loop[k]);
        if (!plain_after(r, items)) continue;
        for (TrackItem& it : items)
            if (it.layer == kLayerSurface && map.tile_index(it.x, it.y) == ref_tile(r) && it.piece == ref_piece(r)) {
                it.signals = static_cast<u8>(1u << ref_dir(r));
                loop_sig = true;
            }
    }
    // On the line: its pieces as they are, with the signal.
    bool main_sig = false;
    for (std::size_t s = 1; s + 1 < n && !main_sig; ++s) {
        const std::size_t k = loop_forward ? s : n - 1 - s;
        const PieceRef r = loop_forward ? ref_reverse(p[k]) : p[k];
        if (!plain_after(r, items)) continue;
        const Tile& t = map.tile_at(ref_tile(r));
        TrackItem it;
        it.x = map.tile_x(ref_tile(r));
        it.y = map.tile_y(ref_tile(r));
        it.layer = kLayerSurface;
        it.piece = static_cast<u8>(ref_piece(r));
        it.formation = t.formation;
        it.level = static_cast<i8>(t.formation_level);
        it.rail = rail_of(t, kLayerSurface);
        it.signals = static_cast<u8>(1u << ref_dir(r));
        items.push_back(it);
        main_sig = true;
    }
    if (!loop_sig || !main_sig) return fail("No room for the signals between the points: make the loop longer.");
    Command out = cmd::lay_track(items, curves);
    out.company = c.company;
    for (int k = 0; k < 6; ++k) out.a[k] = c.a[k];
    out.a[3] = static_cast<i32>(own);
    out.a[5] = 0;
    if (why != nullptr) why->clear();
    return out;
}
} // namespace

// The loop asked for, else trimmed a piece or a few at either end (points right at a bend of the line cannot
// meet it within 45 degrees): the first that can be made.
Command passing_loop(const Map& map, const Content& content, PieceRef a, PieceRef b, bool left, const DragOptions& options, std::string* why) {
    std::string first_why;
    const std::vector<PieceRef> p = track_path(map, a, b);
    // Trimmed a little at either end (points at a bend), then shorter from either end (water, a building beside
    // part of the stretch), down to the shortest loop there is (eight pieces).
    std::vector<std::array<int, 2>> trims = {{0, 0}, {0, 1}, {1, 0}, {1, 1}, {0, 2}, {2, 0}, {2, 2}, {0, 3}, {3, 0}, {3, 3}};
    for (int t = 4; !p.empty() && static_cast<std::size_t>(t) + 8 < p.size(); t += 2) {
        trims.push_back({0, t});
        trims.push_back({t, 0});
        trims.push_back({t / 2, t / 2});
    }
    for (const auto& t : trims) {
        if (p.size() < 8 + static_cast<std::size_t>(t[0] + t[1]) && (t[0] + t[1]) > 0) break;
        const PieceRef ta = p.empty() ? a : p[static_cast<std::size_t>(t[0])];
        const PieceRef tb = p.empty() ? b : p[p.size() - 1 - static_cast<std::size_t>(t[1])];
        std::string w1;
        Command c = passing_loop_once(map, content, ta, tb, left, options, &w1);
        if (!c.ext.empty()) {
            if (why != nullptr) why->clear();
            return c;
        }
        if (first_why.empty()) first_why = w1;
        if (p.empty()) break;
    }
    if (why != nullptr) *why = first_why;
    Command none = cmd::lay_track({});
    none.company = options.company;
    return none;
}

// ---- Night 5: a second track beside a line, and the stations along it -----------------------------------

Command parallel_track(const Map& map, const Content& content, PieceRef a, PieceRef b, bool left, const DragOptions& options_in, std::string* why) {
    const DragOptions options = sized(options_in);
    Command none = cmd::lay_track({});
    none.company = options.company;
    const auto fail = [&](const char* text) {
        if (why != nullptr) *why = text;
        return none;
    };
    const std::vector<PieceRef> p = track_path(map, a, b);
    if (p.empty()) return fail("Point at two places on the same line: no track joins them.");
    const std::size_t n = p.size();
    if (n < 2) return fail("Drag along the line, at least two tiles, beside it on the side the new track goes.");
    for (std::size_t i = 0; i < n; ++i) {
        if (ref_layer(p[i]) != kLayerSurface) return fail("A second track goes beside track on the ground, not on a bridge, in a tunnel or on a guideway.");
        if (curve_at(map, p[i]) >= 0) // a big curve keeps its tiles to itself (CurveInTheWay): no track beside it, not even a second curve
            return fail("A wide curve keeps its tiles to itself: lay the second track up to the curve and on from its other end.");
    }
    // The twin of p[s0, n - s1): its pieces, none on the line's own (or crossing them: where the line bends near the drag's
    // ends the twin of the inside of the bend runs over it). Trimmed from either end, a few pieces at most, until clear.
    const char* refused = "The line bends too sharply here for a second track beside it.";
    const auto twin_of = [&](std::size_t s0, std::size_t s1, std::vector<PieceRef>& out) {
        out.clear();
        if (s0 + s1 + 2 > n) return false;
        std::vector<RouteStep> line;
        const Node from = ref_entry_node(map, p[s0]);
        for (std::size_t i = s0; i < n - s1; ++i) {
            RouteStep st;
            st.x = map.tile_x(ref_tile(p[i]));
            st.y = map.tile_y(ref_tile(p[i]));
            st.piece = ref_piece(p[i]);
            st.dir = ref_dir(p[i]);
            st.to = ref_exit_node(map, p[i]);
            line.push_back(st);
        }
        std::vector<RouteStep> tw;
        Node twin_from;
        if (!twin_route(line, from, left, tw, twin_from)) return false;
        for (const RouteStep& st : tw) {
            if (!map.has_tile(st.x, st.y)) {
                refused = "The second track would run off the map.";
                return false;
            }
            const PieceRef r = make_ref(map.tile_index(st.x, st.y), kLayerSurface, st.piece, st.dir);
            const u8 there = map.tile(st.x, st.y).track;
            // (a tile the line climbs through would have to be relaid for the second piece: stop short of it too)
            const bool climbs = there != 0 && form_kind(map.tile(st.x, st.y).formation) != kFormFlat;
            if (piece_present(map, r) || surface_piece_in_conflict(there, st.piece) || climbs) {
                refused = climbs ? "The line climbs here: a second track goes beside it where it runs level, or on the other side."
                                 : "There is track already where the second track would go: drag on the other side of the line.";
                return false;
            }
            out.push_back(r);
        }
        return !out.empty();
    };
    std::vector<PieceRef> route;
    bool found = false;
    for (std::size_t trim = 0; trim <= 8 && !found; ++trim)
        for (std::size_t s0 = 0; s0 <= trim && !found; ++s0) found = twin_of(s0, trim - s0, route);
    if (!found) return fail(refused);
    DragOptions o = options;
    o.curve_size = -1;
    o.curve_radius_m = -1; // straight and diagonal beside straight and diagonal: kinks where the line has them
    o.tracks = 1;
    o.signal_every = 0;
    o.station_throat = false;
    o.match_parallel = true;
    o.rail = piece_rail(map, p[n / 2]);
    Command c = lay_route(map, content, route, o);
    if (c.ext.empty()) return fail("The second track cannot be laid there.");
    if (why != nullptr) why->clear();
    return with_rules(c, options);
}

std::vector<u32> stations_along(const Map& map, i32 x, i32 y, u32 most) { // (station slots: Tile::station - 1)
    std::vector<u32> out;
    if (!map.has_tile(x, y)) return out;
    const u32 t0 = map.tile_index(x, y);
    std::vector<PieceRef> todo;
    std::vector<u32> seen; // directed refs met
    for (int pc = 0; pc < kPieceCount; ++pc)
        if ((map.tile_at(t0).track & (1u << pc)) != 0)
            for (u32 d = 0; d < 2; ++d) todo.push_back(make_ref(t0, kLayerSurface, static_cast<Piece>(pc), d));
    std::size_t at = 0;
    while (at < todo.size() && at < static_cast<std::size_t>(most) * 2) {
        const PieceRef r = todo[at++];
        const u32 key = static_cast<u32>(r);
        const auto it = std::lower_bound(seen.begin(), seen.end(), key);
        if (it != seen.end() && *it == key) continue;
        seen.insert(it, key);
        const Tile& t = map.tile_at(ref_tile(r));
        if (t.station != 0) {
            const u32 sid = static_cast<u32>(t.station) - 1;
            const auto si = std::lower_bound(out.begin(), out.end(), sid);
            if (si == out.end() || *si != sid) out.insert(si, sid);
        }
        RefList nx;
        successors(map, r, nx);
        for (int q = 0; q < nx.n; ++q) todo.push_back(nx.v[q]);
    }
    return out;
}

namespace {
// The directed pieces of existing track leaving node `n` (any layer but the tunnel's is fine: all of them).
std::vector<PieceRef> pieces_at_node(const Map& map, Node n) {
    std::vector<PieceRef> out;
    if (!node_ok(n)) return out;
    struct Side {
        i32 x, y;
        Edge e;
    };
    Side sides[2];
    if ((n.hy & 1) == 0) {
        sides[0] = Side{n.hx >> 1, n.hy / 2, kEdgeS};
        sides[1] = Side{n.hx >> 1, n.hy / 2 - 1, kEdgeN};
    } else {
        sides[0] = Side{n.hx / 2, n.hy >> 1, kEdgeW};
        sides[1] = Side{n.hx / 2 - 1, n.hy >> 1, kEdgeE};
    }
    for (const Side& sd : sides) {
        if (!map.has_tile(sd.x, sd.y)) continue;
        const Tile& t = map.tile(sd.x, sd.y);
        const u32 ti = map.tile_index(sd.x, sd.y);
        for (int pc = 0; pc < kPieceCount; ++pc) {
            if ((t.track & (1u << pc)) == 0) continue;
            if (kPieceEndA[pc] == sd.e) out.push_back(make_ref(ti, kLayerSurface, static_cast<Piece>(pc), 0));
            else if (kPieceEndB[pc] == sd.e) out.push_back(make_ref(ti, kLayerSurface, static_cast<Piece>(pc), 1));
        }
    }
    return out;
}

// The heading a command's own line arrives at node `n` with, or -1.
int arrival_heading(const Command& c, Node n) {
    std::vector<TrackItem> items;
    track_items_of(c, items);
    const std::size_t own = c.a[3] > 0 ? min_of<std::size_t>(items.size(), static_cast<std::size_t>(c.a[3])) : items.size();
    for (std::size_t i = 0; i < own; ++i) {
        const TrackItem& it = items[i];
        if (it.piece >= kPieceCount) continue;
        const Edge ea = kPieceEndA[it.piece], eb = kPieceEndB[it.piece];
        const Node na{2 * it.x + kEdgeHx[ea], 2 * it.y + kEdgeHy[ea]}, nb{2 * it.x + kEdgeHx[eb], 2 * it.y + kEdgeHy[eb]};
        if (na.hx == n.hx && na.hy == n.hy) return move_heading(nb, na);
        if (nb.hx == n.hx && nb.hy == n.hy) return move_heading(na, nb);
    }
    return -1;
}

// ---- Night 5: a drag out of a track end (or into one) that keeps the kink rules (build.cpp check_kinks) ----------
// A track end: a node with one piece of surface track, not on a big curve. `away` is that piece directed away from the
// node into the line; `run` the pieces straight on from it (up to kKinkCornerRun) and `kink` the turn where the run ends
// (+1 or -1 seen travelling away from the node, 0: none within reach, points or a curve: no rule applies there).
constexpr i32 kKinkGapRun = 2;    // (build.cpp kKinkGap, kKinkCorner)
constexpr i32 kKinkCornerRun = 4;
struct TrackEnd {
    bool ok = false;
    PieceRef away = 0;
    i32 run = 0;
    int kink = 0;
};
TrackEnd track_end_at(const Map& map, Node n) {
    TrackEnd e;
    const std::vector<PieceRef> here = pieces_at_node(map, n);
    if (here.size() != 1 || curve_at(map, here[0]) >= 0) return e;
    e.ok = true;
    e.away = here[0];
    const u32 h = ref_heading(here[0]);
    PieceRef at = here[0];
    e.run = 1;
    while (e.run < kKinkCornerRun) {
        RefList nx;
        successors(map, at, nx);
        if (nx.n != 1 || curve_at(map, nx.v[0]) >= 0) return e; // points, a curve or the line's other end: no kink rule
        const int t = heading_turn(h, ref_heading(nx.v[0]));
        if (t != 0) {
            e.kink = (t == 1 || t == -1) ? t : 0;
            return e;
        }
        at = nx.v[0];
        ++e.run;
    }
    return e;
}

// Whether a line keeps the kink rules: runs of one heading (len) with a joint of at most 45 degrees between each two; a
// run between two kinks is at least kKinkGapRun long, kKinkCornerRun when they turn the same way. `kink_before`: the turn
// into the first run (0 none), `kink_after`: out of the last.
bool kinks_legal(const std::vector<std::pair<int, i32>>& runs, int kink_before, int kink_after) {
    std::vector<int> turns{kink_before};
    for (std::size_t i = 1; i < runs.size(); ++i) {
        const int t = heading_turn(static_cast<u32>(runs[i - 1].first), static_cast<u32>(runs[i].first));
        if (t != 1 && t != -1) return false;
        turns.push_back(t);
    }
    turns.push_back(kink_after);
    for (std::size_t i = 0; i < runs.size(); ++i) {
        const int a = turns[i], b = turns[i + 1];
        if (a == 0 || b == 0) continue;
        if (runs[i].second < (a == b ? kKinkCornerRun : kKinkGapRun)) return false;
    }
    return true;
}

// The runs of a route out of `from` (the track end `se` behind it when ok) into `to` (`ee` beyond it when ok).
bool route_legal(const std::vector<RouteStep>& steps, Node from, const TrackEnd& se, const TrackEnd& ee) {
    std::vector<std::pair<int, i32>> runs;
    const auto add = [&runs](int h, i32 n) {
        if (n <= 0) return;
        if (!runs.empty() && runs.back().first == h) runs.back().second += n;
        else runs.push_back({h, n});
    };
    if (se.ok) add(static_cast<int>((ref_heading(se.away) + 4u) & 7u), se.run);
    Node at = from;
    for (const RouteStep& st : steps) {
        const int h = move_heading(at, st.to);
        if (h < 0) return false;
        add(h, 1);
        at = st.to;
    }
    if (ee.ok) add(static_cast<int>(ref_heading(ee.away)), ee.run);
    // The turn into the start's run, seen in the drag's direction, is the end's kink seen from the node, reversed in sign:
    // heading_turn(a, b) == -heading_turn(b + 4, a + 4).
    return kinks_legal(runs, se.ok ? -se.kink : 0, ee.ok ? ee.kink : 0);
}

// `n` steps in heading h from `at` (false where a piece cannot go: a straight from a diagonal's node).
bool run_steps(Node at, int h, i32 n, std::vector<RouteStep>& out) {
    for (i32 k = 0; k < n; ++k) {
        RouteStep st;
        if (!step_from(at, kTwinX[h], kTwinY[h], st)) return false;
        out.push_back(st);
        at = st.to;
    }
    return true;
}

// A drag from a track end that turns too sharply there (or into a track end too sharply) for the kink rules: the line
// leads out of the end straight on, then turns by a dogleg whose kinks keep their spacing (and leads into an end the
// same way). To `to` when a legal line reaches it; with `to` a free end, else the legal line ending nearest to it.
// Empty steps when none is legal.
bool lead_route(const Map& map, Node from, Node to, bool bend_late, bool level_crossing, u8 company, const TrackEnd& se, const TrackEnd& ee, std::vector<RouteStep>& best, Node& reached) {
    constexpr i32 kMostLead = 10;
    constexpr i64 kNearMiss = 6; // half tiles: three tiles
    constexpr std::size_t kRoadRoom = 7; // straight pieces either side of a road the line bridges (about 56 m)
    const int h0 = se.ok ? static_cast<int>((ref_heading(se.away) + 4u) & 7u) : -1; // the way out of the start
    const int h1 = ee.ok ? static_cast<int>(ref_heading(ee.away)) : -1;             // the way into the end's track
    // Rank: a line clear of buildings, stations and depots (way_cost: what the route search avoids), then one that reaches
    // `to` (only that, when `to` is on track), then the nearest end, then the cheapest by the route search's own costs.
    bool best_blocked = true;
    i64 best_d = -1, best_cost = 0;
    best.clear();
    const auto offer = [&](std::vector<RouteStep>& s, i32 /*lead*/) {
        if (s.empty() || !route_legal(s, from, se, ee)) return;
        bool blocked = false;
        i64 cost = 0;
        for (std::size_t i = 0; i < s.size(); ++i) {
            if (!map.has_tile(s[i].x, s[i].y)) return;
            const i64 c = way_cost(map, s[i], company, i == 0 || i + 1 == s.size());
            if (c < 0) blocked = true;
            else cost += c;
            // A road is bridged (or tunnelled) unless a level crossing is asked for: that wants a straight run either side.
            if (!level_crossing && map.tile(s[i].x, s[i].y).road != 0) {
                const std::size_t lo = i >= kRoadRoom ? i - kRoadRoom : 0, hi = i + kRoadRoom;
                bool room = i >= kRoadRoom && hi < s.size();
                for (std::size_t j = lo; j <= hi && j < s.size() && room; ++j) room = s[j].piece == s[i].piece;
                if (!room) blocked = true;
            }
        }
        const Node e = s.back().to;
        const i64 d = static_cast<i64>(e.hx - to.hx) * (e.hx - to.hx) + static_cast<i64>(e.hy - to.hy) * (e.hy - to.hy);
        if (ee.ok && d != 0) return;
        if (!best.empty()) {
            if (blocked != best_blocked) {
                if (blocked) return;
            } else if (d != best_d) {
                if (d > best_d) return;
            } else if (cost >= best_cost) return;
        }
        best_blocked = blocked;
        best_d = d;
        best_cost = cost;
        best = s;
        reached = e;
    };
    // The line: `la` pieces straight on out of the start's end, `m` pieces turned 45 degrees one way or the other (a
    // second kink a legal distance on), the dogleg, then `lb` pieces straight into the end's track.
    for (i32 la = 0; la <= (se.ok ? kMostLead : 0); ++la)
        for (i32 lb = 0; lb <= (ee.ok ? kMostLead : 0); ++lb)
            for (i32 m = 0; m <= (se.ok ? kMostLead : 0); ++m)
                for (const int side : {-1, 1}) {
                    if (m == 0 && side > 0) continue;
                    std::vector<RouteStep> lead_out;
                    if (la > 0 && !run_steps(from, h0, la, lead_out)) continue;
                    if (m > 0 && !run_steps(lead_out.empty() ? from : lead_out.back().to, (h0 + side + 8) & 7, m, lead_out)) continue;
                    const Node p = lead_out.empty() ? from : lead_out.back().to;
                    // The lead into the end: lb pieces in heading h1 ending at `to`; the dogleg ends where it begins.
                    const Node q{to.hx - lb * kTwinX[h1 < 0 ? 0 : h1], to.hy - lb * kTwinY[h1 < 0 ? 0 : h1]};
                    if (!node_ok(q)) continue;
                    std::vector<RouteStep> lead_in;
                    if (lb > 0 && !run_steps(q, h1, lb, lead_in)) continue;
                    const auto try_mid = [&](const std::vector<RouteStep>& mid) {
                        std::vector<RouteStep> s = lead_out;
                        s.insert(s.end(), mid.begin(), mid.end());
                        s.insert(s.end(), lead_in.begin(), lead_in.end());
                        offer(s, la + lb + m);
                    };
                    std::vector<RouteStep> mid;
                    if (p.hx == q.hx && p.hy == q.hy) try_mid(mid);
                    for (const bool late : {bend_late, !bend_late})
                        if (dogleg(p, q, late, mid)) try_mid(mid);
                    // Three runs (straight, the diagonals, straight; or diagonal, the straights, diagonal): the turn-out
                    // may leave the line a row over, and the diagonals bring it back where the way is clear.
                    const i32 ax = abs_of(q.hx - p.hx), ay = abs_of(q.hy - p.hy);
                    const i32 n_diag = ax >= ay ? ay : ax, n_straight = (ax >= ay ? ax - ay : ay - ax) / 2;
                    for (int form = 0; form < 2; ++form) {
                        const i32 first = form == 0 ? n_straight : n_diag;
                        if (first < 2 || (form == 0 ? n_diag : n_straight) == 0) continue;
                        // (every split near either end, sampled between: a long drag stays quick to plan)
                        const i32 every = max_of<i32>(1, first / 24);
                        for (i32 k = 1; k < first; k = (k < 8 || k >= first - 8) ? k + 1 : min_of<i32>(k + every, max_of<i32>(k + 1, first - 8)))
                            if (three_runs(p, q, form, k, mid)) try_mid(mid);
                    }
                    // A free end that no legal line reaches: straight on from the lead, or turned once, as near to `to`
                    // as it goes (only a near miss: within kNearMiss half tiles).
                    if (!ee.ok && lb == 0 && m == 0) {
                        for (const int dh : {0, -1, 1}) {
                            const int h = (h0 + dh + 8) & 7;
                            std::vector<RouteStep> s = lead_out;
                            Node at = p;
                            i64 last = -1;
                            for (i32 k = 0; k < 600; ++k) {
                                RouteStep st;
                                if (!step_from(at, kTwinX[h], kTwinY[h], st)) break;
                                const i64 d = static_cast<i64>(st.to.hx - to.hx) * (st.to.hx - to.hx) + static_cast<i64>(st.to.hy - to.hy) * (st.to.hy - to.hy);
                                if (last >= 0 && d > last) break; // past the nearest point
                                s.push_back(st);
                                at = st.to;
                                last = d;
                            }
                            if (s.size() > lead_out.size() && last <= kNearMiss * kNearMiss) offer(s, la);
                        }
                    }
                }
    return !best.empty();
}

// The drag as drag_track lays it; for the player, out of a track end (or into one) where that line would turn too sharply
// at the joint for the kink rules, the lead route instead (lead_route). The plain line is kept whenever it keeps the rules
// at its joints, or breaks them on its own (the plan says so).
Command join_drag(const Map& map, const Content& content, Node from, Node to, const DragOptions& options, Node* reached) {
    Command c = drag_track(map, content, from, to, options, reached);
    if (!options.player || options.tracks >= 2 || options.elevated || options.rail == kRailMaglev) return c;
    const TrackEnd se = track_end_at(map, from);
    TrackEnd ee = track_end_at(map, to);
    if (!se.ok && !ee.ok) return c;
    std::vector<RouteStep> plain;
    Node plain_end = from;
    if (route_between(from, to, options.bend_late, plain, plain_end)) {
        TrackEnd pe = ee;
        if (plain_end.hx != to.hx || plain_end.hy != to.hy) pe.ok = false;
        if (route_legal(plain, from, se, pe) || !route_legal(plain, from, TrackEnd{}, TrackEnd{})) return c;
    }
    std::vector<RouteStep> steps;
    Node end = from;
    if (!lead_route(map, from, to, options.bend_late, options.level_crossing, options.company, se, ee, steps, end)) return c; // (none legal: the plan says why)
    if (reached != nullptr) *reached = end;
    return with_rules(lay_steps(map, content, steps, from, end, sized(options)), options);
}

// Night 5: a drag pressed near the free end of a line (within two tiles, nothing nearer) continues the line from that
// end, when it goes on ahead of it or square to it: the line the last drag laid may end beside where it was asked to
// (a turn the kink rules made longer).
Node near_track_end(const Map& map, Node from, Node to) {
    for (i32 dy = -2; dy <= 2; ++dy)
        for (i32 dx = -2; dx <= 2; ++dx)
            if (!pieces_at_node(map, Node{from.hx + dx, from.hy + dy}).empty()) return from; // track nearer: drag_join's own join
    Node best = from;
    i64 best_d = -1;
    for (i32 dy = -4; dy <= 4; ++dy)
        for (i32 dx = -4; dx <= 4; ++dx) {
            const Node n{from.hx + dx, from.hy + dy};
            if (!node_ok(n)) continue;
            const TrackEnd e = track_end_at(map, n);
            if (!e.ok || ref_layer(e.away) != kLayerSurface) continue;
            const int h = static_cast<int>((ref_heading(e.away) + 4u) & 7u);
            if (static_cast<i64>(to.hx - n.hx) * kTwinX[h] + static_cast<i64>(to.hy - n.hy) * kTwinY[h] < 0) continue; // behind it
            const i64 d = static_cast<i64>(dx) * dx + static_cast<i64>(dy) * dy;
            if (best_d >= 0 && d >= best_d) continue;
            best_d = d;
            best = n;
        }
    return best;
}
} // namespace

Command drag_join(const Map& map, const Content& content, Node from, Node to, const DragOptions& options, Node* end, bool* joined) {
    if (joined != nullptr) *joined = false;
    if (options.player && options.tracks < 2 && !options.elevated && pieces_at_node(map, from).empty()) from = near_track_end(map, from, to);
    // Each end: as asked when it is on track (or no track is near), else the nodes of existing track
    // within a tile of it, nearest first.
    struct Cand {
        i32 d;
        Node n;
    };
    const auto near_track = [&](Node at0) {
        const Node at = at0;
        std::vector<Cand> c; // (the node itself first when it is on track: d 0)
        for (i32 dy = -2; dy <= 2; ++dy)
            for (i32 dx = -2; dx <= 2; ++dx) {
                const Node n{at.hx + dx, at.hy + dy};
                if (!node_ok(n)) continue;
                const std::vector<PieceRef> here = pieces_at_node(map, n);
                if (here.empty()) continue;
                // No points on a big curve or at its ends (the curve takes nothing but straight track there), and
                // beside a curve's end they get no room to bend (a kink in the rails): the nodes clear of curves first.
                bool on_curve = false, curve = false;
                for (const PieceRef r : here) {
                    on_curve = on_curve || curve_at(map, r) >= 0;
                    RefList on; // and the piece beyond: a fillet needs a piece of straight each side
                    successors(map, r, on);
                    for (int q = 0; q < on.n; ++q) curve = curve || curve_at(map, on.v[q]) >= 0;
                    if (curve_at(map, r) >= 0) {
                        // Landed on a curve: the nodes one and two pieces beyond each of its ends instead.
                        const i32 k = curve_at(map, r);
                        if (k >= 0 && static_cast<std::size_t>(k) < map.curve_info.size() && map.curve_info[static_cast<std::size_t>(k)].ok) {
                            const CurveInfo& ci = map.curve_info[static_cast<std::size_t>(k)];
                            for (const PieceRef curve_end : {ci.pieces.back(), ref_reverse(ci.pieces.front())}) {
                                PieceRef walk = curve_end;
                                for (int step = 1; step <= 3; ++step) {
                                    RefList nx;
                                    successors(map, walk, nx);
                                    if (nx.n != 1 || curve_at(map, nx.v[0]) >= 0) break;
                                    walk = nx.v[0];
                                    if (step < 2) continue;
                                    const Node bn = ref_exit_node(map, walk);
                                    c.push_back(Cand{60 + (bn.hx - at0.hx) * (bn.hx - at0.hx) + (bn.hy - at0.hy) * (bn.hy - at0.hy), bn});
                                }
                            }
                        }
                    }
                }
                if (on_curve) continue;
                c.push_back(Cand{dx * dx + dy * dy + (curve ? 20 : 0), n});
            }
        std::sort(c.begin(), c.end(), [](const Cand& a, const Cand& b) { return a.d != b.d ? a.d < b.d : (a.n.hy != b.n.hy ? a.n.hy < b.n.hy : a.n.hx < b.n.hx); });
        if (c.size() > 6) c.resize(6);
        return c;
    };
    const auto same = [](Node a, Node b) { return a.hx == b.hx && a.hy == b.hy; };
    const std::vector<Cand> starts = near_track(from), ends = near_track(to);
    const bool from_on = !pieces_at_node(map, from).empty(), to_on = !pieces_at_node(map, to).empty();
    if (!same(from, to) && (!starts.empty() || !ends.empty())) {
        // A start or an end moved onto the track: the drag must reach it and meet the track there at 45
        // degrees or less (points), leaving the start the same way.
        std::vector<Cand> ss = starts.empty() ? std::vector<Cand>{Cand{0, from}} : starts;
        std::vector<Cand> es = ends.empty() ? std::vector<Cand>{Cand{0, to}} : ends;
        if (!from_on && !starts.empty()) ss.push_back(Cand{99, from}); // (or not joined at that end)
        if (!to_on && !ends.empty()) es.push_back(Cand{99, to});
        for (const Cand& sc : ss)
            for (const Cand& ec : es) {
                if (sc.d == 99 && ec.d == 99) continue;
                if (same(sc.n, ec.n)) continue;
                const bool escape = (sc.d >= 60 && sc.d != 99) || (ec.d >= 60 && ec.d != 99); // beyond a curve's end
                for (int shape = 0; shape < (escape ? 3 : 2); ++shape) { // the dogleg's shape that meets the track; past a curve, a way that bends
                const bool late = shape == 0 ? options.bend_late : !options.bend_late;
                Node reached = ec.n;
                DragOptions o = options;
                o.bend_late = late;
                Command c = shape < 2 ? join_drag(map, content, sc.n, ec.n, o, &reached) : route_track(map, content, sc.n, ec.n, options, &reached);
                const bool end_on_track = ec.d != 99 && !pieces_at_node(map, ec.n).empty();
                if (c.ext.empty() || (end_on_track && !same(reached, ec.n))) continue; // (a free end may stop short, as drag_track does)
                if (options.player) { // night 5: a join never runs the drag along the track it joins (two ends beside a line)
                    std::vector<TrackItem> its;
                    track_items_of(c, its);
                    const std::size_t own = c.a[3] > 0 ? min_of<std::size_t>(its.size(), static_cast<std::size_t>(c.a[3])) : its.size();
                    bool along = false;
                    for (std::size_t i = 0; i < own && !along; ++i)
                        along = its[i].layer == kLayerSurface && its[i].piece < kPieceCount && map.has_tile(its[i].x, its[i].y) &&
                                (map.tile(its[i].x, its[i].y).track & piece_bit(static_cast<Piece>(its[i].piece))) != 0;
                    if (along) continue;
                }
                bool ok = true;
                if (sc.d != 99 && !pieces_at_node(map, sc.n).empty()) {
                    const int in = arrival_heading(c, sc.n);
                    bool meets = false; // an existing piece arrives there within 45 degrees of the way the drag leaves
                    for (const PieceRef r : pieces_at_node(map, sc.n))
                        meets = meets || (in >= 0 && heading_turn((ref_heading(r) + 4u) & 7u, static_cast<u32>((in + 4) & 7)) != 2);
                    ok = meets;
                }
                if (ok && ec.d != 99 && !pieces_at_node(map, ec.n).empty()) {
                    const int arrive = arrival_heading(c, ec.n);
                    bool meets = false;
                    for (const PieceRef r : pieces_at_node(map, ec.n)) meets = meets || (arrive >= 0 && heading_turn(static_cast<u32>(arrive), ref_heading(r)) != 2);
                    ok = meets;
                }
                if (!ok) continue;
                if (end != nullptr) *end = reached;
                if (joined != nullptr) *joined = (sc.d != 99 && !pieces_at_node(map, sc.n).empty()) || (ec.d != 99 && !pieces_at_node(map, ec.n).empty());
                return c;
                }
            }
    }
    Node reached = to;
    Command c = drag_track(map, content, from, to, options, &reached);
    if (options.player && !c.ext.empty()) {
        // Night 5: the drag as asked, but never along the track that is there (beside a line, a dogleg between nodes next
        // to it runs on its own pieces): the other shape, else nothing (the game offers a second track or a loop instead).
        const auto along = [&](const Command& cmd_) {
            std::vector<TrackItem> its;
            track_items_of(cmd_, its);
            const std::size_t own = cmd_.a[3] > 0 ? min_of<std::size_t>(its.size(), static_cast<std::size_t>(cmd_.a[3])) : its.size();
            i32 n = 0;
            for (std::size_t i = 0; i < own; ++i)
                n += its[i].layer == kLayerSurface && its[i].piece < kPieceCount && map.has_tile(its[i].x, its[i].y) &&
                             (map.tile(its[i].x, its[i].y).track & piece_bit(static_cast<Piece>(its[i].piece))) != 0 ? 1 : 0;
            return n;
        };
        if (along(c) > 1 && !(from_on && to_on)) {
            DragOptions o = options;
            o.bend_late = !options.bend_late;
            Node r2 = to;
            Command c2 = drag_track(map, content, from, to, o, &r2);
            if (!c2.ext.empty() && along(c2) <= 1) {
                c = std::move(c2);
                reached = r2;
            } else {
                c = cmd::lay_track({});
                c.company = options.company;
                reached = from;
            }
        }
    }
    if (end != nullptr) *end = reached;
    if (joined != nullptr) *joined = (from_on || (same(reached, to) && to_on));
    return c;
}

DepotPick depot_facing(const Map& map, const Content& content, i32 x, i32 y, Edge pointer_edge, const DragOptions& options) {
    DepotPick out;
    out.entry = pointer_edge;
    out.depot = depot(map, x, y, pointer_edge, options.company);
    out.stub = cmd::lay_track({});
    out.stub.company = options.company;
    if (!map.has_tile(x, y)) return out;
    static constexpr int kOut[4] = {4, 2, 0, 6}; // the heading out of the door: south, east, north, west
    i64 best = -1;
    for (int k = 0; k < 4; ++k) {
        const Edge e = static_cast<Edge>((pointer_edge + k) & 3);
        const Node door{2 * x + kEdgeHx[e], 2 * y + kEdgeHy[e]};
        const int heading = kOut[e];
        // Track at the door already, going on straight out (a depot's track runs straight through it).
        bool there = false;
        for (const PieceRef r : pieces_at_node(map, door)) there = there || (ref_tile(r) != map.tile_index(x, y) && heading_turn(static_cast<u32>(heading), ref_heading(r)) == 0);
        if (there) {
            const i64 score = static_cast<i64>(k);
            if (best < 0 || score < best) {
                best = score;
                out.entry = e;
                out.joined = true;
                out.stub = cmd::lay_track({});
                out.stub.company = options.company;
            }
            continue;
        }
        for (i32 dy = -6; dy <= 6; ++dy)
            for (i32 dx = -6; dx <= 6; ++dx) {
                const Node n{door.hx + dx, door.hy + dy};
                if (!node_ok(n) || (dx == 0 && dy == 0)) continue;
                const std::vector<PieceRef> at = pieces_at_node(map, n);
                if (at.empty()) continue;
                const i64 near_bonus = 10 * static_cast<i64>(dx * dx + dy * dy); // among stubs as long: the door nearest the track
                const i64 rough = 1000 * ((max_of(abs_of(dx), abs_of(dy)) + 1) / 2) + near_bonus + k;
                if (best >= 0 && rough >= best) continue; // (no stub shorter than its distance)
                Node reached = n;
                DragOptions o = options;
                o.curve_radius_m = -1;
                o.tracks = 1;
                o.signal_every = 0;
                // The stub runs level from the track it joins (the depot stands at that level, in a cutting or on
                // a bank as the ground asks): from the ground at the door it may have to climb more than it can.
                const i32 join_h2 = track_h2_at(map, n);
                if (join_h2 >= 0) o.start_level = join_h2 / 2;
                const Command c = drag_track(map, content, door, n, o, &reached);
                if (c.ext.empty() || reached.hx != n.hx || reached.hy != n.hy) continue;
                std::vector<TrackItem> items;
                track_items_of(c, items);
                bool off = true; // off the depot's tile, and new pieces only (it does not relay the line it joins)
                for (const TrackItem& it : items)
                    off = off && !(it.x == x && it.y == y) && !(map.has_tile(it.x, it.y) && (map.tile(it.x, it.y).track & piece_bit(static_cast<Piece>(it.piece))) != 0);
                if (!off) continue;
                const int leave = arrival_heading(c, door);
                const int arrive = arrival_heading(c, n);
                if (leave < 0 || arrive < 0 || abs_of(heading_turn(static_cast<u32>(heading), static_cast<u32>((leave + 4) & 7))) > 1) continue;
                bool meets = false;
                for (const PieceRef r : at) meets = meets || heading_turn(static_cast<u32>(arrive), ref_heading(r)) != 2;
                if (!meets) continue;
                const i64 score = 1000 * static_cast<i64>(items.size()) + near_bonus + k;
                if (best >= 0 && score >= best) continue;
                best = score;
                out.entry = e;
                out.joined = true;
                out.stub = c;
                out.level = join_h2 >= 0 ? join_h2 / 2 : -1;
            }
    }
    out.depot = depot(map, x, y, out.entry, options.company);
    if (out.level >= 0 && !out.stub.ext.empty()) { // at the stub's level, not the ground's
        const u8 rail = static_cast<u8>(out.depot.a[4]);
        out.depot = cmd::build_depot(x, y, out.entry, out.level, rail);
        out.depot.company = options.company;
    }
    return out;
}

Command signals_along(const Map& map, Node from, Node to, i32 spacing, bool both, u8 company) {
    std::vector<RouteStep> steps;
    std::vector<SignalItem> items;
    Node end = from;
    if (spacing < 1) spacing = 1;
    if (route_between(from, to, false, steps, end)) {
        i32 since = 0;
        for (const RouteStep& st : steps) {
            ++since;
            if (since < spacing || !map.has_tile(st.x, st.y)) continue;
            const Tile& t = map.tile(st.x, st.y);
            SignalItem it;
            it.x = st.x;
            it.y = st.y;
            it.piece = st.piece;
            it.directions = static_cast<u8>(both ? 3 : (st.dir == 0 ? 1 : 2));
            if ((t.track & piece_bit(st.piece)) != 0) {
                if (surface_piece_in_conflict(t.track, st.piece)) continue; // not on a junction: the next plain piece
                it.layer = kLayerSurface;
            } else if (t.bridge != kAxisNone && axis_piece(t.bridge) == st.piece) {
                it.layer = kLayerBridge;
            } else if (t.tunnel != kAxisNone && axis_piece(t.tunnel) == st.piece) {
                it.layer = kLayerTunnel;
            } else {
                continue;
            }
            items.push_back(it);
            since = 0;
        }
    }
    Command c = cmd::set_signals(items);
    c.company = company;
    return c;
}

i32 standing_room_mm(const Map& map, PieceRef at) {
    if (!piece_present(map, at) || piece_in_conflict(map, at)) return 0;
    i64 room = ref_base_len(at);
    PieceRef cur = at;
    for (int guard = 0; guard < 512 && room < 2000000; ++guard) {
        RefList behind;
        successors(map, ref_reverse(cur), behind);
        if (behind.n != 1) break; // the end of the track, or a junction
        const PieceRef prev = ref_reverse(behind.v[0]);
        if (piece_in_conflict(map, prev) || piece_has_signal(map, prev)) break;
        RefList onward;
        successors(map, prev, onward);
        if (onward.n != 1) break; // a trailing junction joins here
        room += ref_base_len(prev);
        cur = prev;
    }
    return static_cast<i32>(min_of<i64>(room, 2000000));
}

// The level a new flat site (a platform run, a depot) of `length` tiles from (x, y) along (dx, dy)
// would best have (docs/mechanics/19 4.4): the level of what is built there or at its ends, else
// the whole metre that moves the least earth over all its tiles within reach (where none reaches
// every tile, the one that misses by least: the plan says where).
static i32 flat_level_for(const Map& map, i32 x, i32 y, i32 dx, i32 dy, i32 length, Node a, Node b) {
    if (!map.has_tile(x, y)) return 0;
    for (i32 i = 0; i < length; ++i)
        if (map.has_tile(x + dx * i, y + dy * i) && map.tile(x + dx * i, y + dy * i).formation != kFormNone) return map.tile(x + dx * i, y + dy * i).formation_level;
    const i32 la = track_h2_at(map, a);
    if (la >= 0) return la / 2;
    const i32 lb = track_h2_at(map, b);
    if (lb >= 0) return lb / 2;
    i32 lo = kMaxHeight;
    i32 hi = 0;
    for (i32 i = 0; i < length; ++i) {
        if (!map.has_tile(x + dx * i, y + dy * i)) continue;
        lo = min_of(lo, static_cast<i32>(map.tile_low(x + dx * i, y + dy * i)));
        hi = max_of(hi, static_cast<i32>(map.tile_high(x + dx * i, y + dy * i)));
    }
    if (lo > hi) return (map.tile_low(x, y) + map.tile_high(x, y) + 1) / 2;
    i32 best = (lo + hi + 1) / 2;
    i64 best_miss = -1;
    i64 best_price = 0;
    const i32 first = max_of(0, min_of(lo, hi - balance::kCutMax) - 1);
    const i32 last = min_of(static_cast<i32>(kMaxHeight), max_of(hi, lo + balance::kFillMax) + 1);
    for (i32 l = first; l <= last; ++l) {
        i64 miss = 0;
        i64 price = 0;
        for (i32 i = 0; i < length; ++i) {
            const i32 tx = x + dx * i;
            const i32 ty = y + dy * i;
            if (!map.has_tile(tx, ty)) continue;
            i32 h[4];
            rules::corners_of(map, tx, ty, h);
            for (const i32 c : h) miss += max_of(0, c - l - balance::kCutMax) + max_of(0, l - c - balance::kFillMax);
            const rules::Fit f = rules::fit_ground(map, tx, ty, kFormFlat, l);
            price += f.price;
            const Tile& t = map.tile(tx, ty);
            if (t.ground == static_cast<u8>(Ground::Water) && l < t.water_level + 1) miss += t.water_level + 1 - l;
        }
        if (best_miss < 0 || miss < best_miss || (miss == best_miss && price < best_price)) {
            best = l;
            best_miss = miss;
            best_price = price;
        }
    }
    return best;
}

Command platform(const Map& map, i32 x, i32 y, Axis axis, i32 length, u32 station, u8 company) {
    // The nodes at the two ends of the run: track that ends there gives the level.
    const i32 n = max_of(length, 1);
    const i32 dx = axis == kAxisEW ? 1 : 0;
    const i32 dy = axis == kAxisNS ? 1 : 0;
    const Node a = axis == kAxisNS ? Node{2 * x + 1, 2 * y} : Node{2 * x, 2 * y + 1};
    const Node b = axis == kAxisNS ? Node{2 * x + 1, 2 * (y + n)} : Node{2 * (x + n), 2 * y + 1};
    // Track under the run that climbs, or lies at more than one level: relay it level, with ramps
    // either side within the gradient (docs/mechanics/19 4.4), at the level that relays least.
    const Piece piece = axis_piece(static_cast<u8>(axis));
    i32 lo = 1 << 20, hi = -1;
    bool uneven = false;
    i32 first_level = -1;
    for (i32 i = 0; i < n; ++i) {
        if (!map.has_tile(x + dx * i, y + dy * i)) continue;
        const Tile& t = map.tile(x + dx * i, y + dy * i);
        if (t.formation == kFormNone || t.track != piece_bit(piece) || t.owner != company) continue;
        for (const Edge e : {kPieceEndA[piece], kPieceEndB[piece]}) {
            const i32 h = formation_edge_mm(t.formation, t.formation_level, e) / 500;
            lo = min_of(lo, h);
            hi = max_of(hi, h);
        }
        if (t.formation != kFormFlat || (first_level >= 0 && t.formation_level != first_level)) uneven = true;
        if (first_level < 0) first_level = t.formation_level;
    }
    if (uneven && hi >= 0) {
        std::vector<TrackItem> best;
        i32 best_level = -1;
        for (i32 l2 = lo & ~1; l2 <= hi; l2 += 2) {
            std::vector<TrackItem> items;
            bool ok = true;
            i32 first = -1, last = -1;
            for (i32 i = 0; i < n && ok; ++i) {
                const i32 tx = x + dx * i;
                const i32 ty = y + dy * i;
                if (!map.has_tile(tx, ty)) continue;
                const Tile& t = map.tile(tx, ty);
                if (t.track == 0) continue;
                if (t.track != piece_bit(piece) || t.owner != company) {
                    ok = false;
                    break;
                }
                if (first < 0) first = i;
                last = i;
                if (t.formation == kFormFlat && t.formation_level * 2 == l2) continue;
                if (rules::fit_ground(map, tx, ty, kFormFlat, l2 / 2).err != Err::Ok) ok = false;
                TrackItem it;
                it.x = tx;
                it.y = ty;
                it.piece = static_cast<u8>(piece);
                it.formation = kFormFlat;
                it.level = static_cast<i8>(l2 / 2);
                it.rail = rail_of(t, kLayerSurface);
                it.relay = true;
                items.push_back(it);
            }
            if (!ok || first < 0) continue;
            ok = ramp_out(map, x + dx * first, y + dy * first, axis == kAxisEW ? kEdgeW : kEdgeS, l2, company, items) &&
                 ramp_out(map, x + dx * last, y + dy * last, axis == kAxisEW ? kEdgeE : kEdgeN, l2, company, items);
            if (ok && (best_level < 0 || items.size() < best.size())) {
                best = std::move(items);
                best_level = l2 / 2;
            }
        }
        if (best_level >= 0) {
            Command c = cmd::build_platform_relaying(x, y, axis, length, best_level, station, best);
            c.company = company;
            return c;
        }
    }
    Command c = cmd::build_platform(x, y, axis, length, flat_level_for(map, x, y, dx, dy, n, a, b), station);
    c.company = company;
    return c;
}

Command platform_for(const Map& map, i32 x, i32 y, Axis axis, i32 longest_train_mm, u32 station, u8 company) {
    if (!map.has_tile(x, y)) return platform(map, x, y, axis, 5, station, company);
    const Tile& here = map.tile(x, y);
    if (here.track == piece_bit(kPieceNS)) axis = kAxisNS;
    else if (here.track == piece_bit(kPieceEW)) axis = kAxisEW;
    // Long enough for the train and 2 m to spare at each end: whole tiles, at least 3, at most 24.
    const i32 n = longest_train_mm > 0 ? clamp_of((longest_train_mm + 4000 + kTileMm - 1) / kTileMm, 3, 24) : 5;
    const i32 dx = axis == kAxisEW ? 1 : 0;
    const i32 dy = axis == kAxisNS ? 1 : 0;
    const Piece piece = axis_piece(static_cast<u8>(axis));
    const auto fits = [&](i32 first) { // tiles first .. first + n - 1 along the axis: plain, free
        for (i32 k = 0; k < n; ++k) {
            const i32 tx = x + dx * (first + k), ty = y + dy * (first + k);
            if (!map.has_tile(tx, ty) || tx < 1 || ty < 1 || tx >= map.width() - 1 || ty >= map.height() - 1) return false;
            const Tile& t = map.tile(tx, ty);
            if (t.station != 0 || t.depot != 0 || (t.flags & kTileBlocked) != 0 || t.road != 0) return false;
            if (t.track != 0 && t.track != piece_bit(piece)) return false; // a turnout or a crossing
            if (t.track != 0 && curve_at(map, make_ref(map.tile_index(tx, ty), kLayerSurface, piece, 0)) >= 0) return false; // a big curve's staircase
        }
        return true;
    };
    const i32 centred = -(n - 1) / 2;
    i32 first = centred;
    for (i32 shift = 0; shift <= n; ++shift) { // centred, then sliding either way, the nearest first
        if (fits(centred - shift)) {
            first = centred - shift;
            break;
        }
        if (shift > 0 && fits(centred + shift)) {
            first = centred + shift;
            break;
        }
    }
    return platform(map, x + dx * first, y + dy * first, axis, n, station, company);
}

Command depot(const Map& map, i32 x, i32 y, Edge entry, u8 company) {
    const Node a{2 * x + kEdgeHx[entry], 2 * y + kEdgeHy[entry]};
    // The kind of the track at its door: a maglev depot on a guideway.
    u8 rail = kRailPlain;
    const i32 nx = x + kEdgeDx[entry];
    const i32 ny = y + kEdgeDy[entry];
    if (map.has_tile(nx, ny) && map.tile(nx, ny).track != 0 && rail_of(map.tile(nx, ny), kLayerSurface) == kRailMaglev) rail = kRailMaglev;
    Command c = cmd::build_depot(x, y, entry, flat_level_for(map, x, y, 0, 0, 1, a, a), rail);
    c.company = company;
    return c;
}

} // namespace wb::tool
