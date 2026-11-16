// The autopilot: plays a map headless the way a careful beginner would, and reports how the
// money, the lines and the ratings go, year by year. It is how the balance is measured
// (docs/core/api.md 16.1).
//
//   wb_autopilot [--map content/maps/marlvale.wbmap] [--content content] [--tier cozy]
//                [--years 20] [--quiet] [--check]
//
// What it does, in order, each time it has the money (and a reserve) for the next project:
// a passenger line between the two nearest towns, a second passenger line, coal from a colliery
// to a power station, grain from a farm to a mill, flour from the mill to a town, a third
// passenger line. Each line is two terminus stations with two platforms each, a depot behind one
// of them, and single track between them, routed round houses and hills. Once a month it buys a
// train for a line that has passengers or goods waiting for one; with the second it builds a
// passing loop (two trains a line at most).
// When the map has no industries yet it places one of each where they would fit.
//
// --check exits with 1 when the balance targets of docs/core/api.md 16.1 are not met.
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "wb/api.h"
#include "wb/balance.h"
#include "wb/command.h"
#include "wb/content.h"
#include "wb/mapfile.h"
#include "wb/road.h"
#include "wb/station.h"
#include "water_pilot.h"
#include "wb/text.h"
#include "wb/tool.h"
#include "wb/world.h"
#include "wb/present/why.h"
#include "road_pilot.h"

using namespace wb;

namespace {

bool g_quiet = false;
std::string g_save_path; // --save <file>: the game as it stands at the end (the v0.4 smoke's saves)
bool g_demand_report = false; // --demand: print what the overlay, the town and station windows would show at the end
int g_destinations = -1; // --destinations 1, --anywhere 0, else the map's rule (docs/core/api.md 19)
bool g_roads = false; // --roads (on in the decades game): the road company too (road_pilot.h)
int g_busy = 0; // --busy N (the performance gate's saves, tools/perf/saves): N more passenger lines, deep pockets, more trains, ships, aircraft and road lines
int g_until = 0; // --until: the decades game, played on the Saga pace to 1 January of this year (0: the economy-year game)
int g_pace = 5400; // --pace <ticks a year>: the decades game's calendar (the showcase games: the Long pace, twelve economy months a year)

#define SAY(...)                                    \
    do {                                            \
        if (!g_quiet) std::printf(__VA_ARGS__);     \
    } while (0)

// ---- Pieces from nodes -----------------------------------------------------------
// Heading h: 0 N, 1 NE, 2 E, 3 SE, 4 S, 5 SW, 6 W, 7 NW; the move in half-tile units.
constexpr int kMoveX[8] = {0, 1, 2, 1, 0, -1, -2, -1};
constexpr int kMoveY[8] = {2, 1, 0, -1, -2, -1, 0, 1};

int heading_of_edge(Edge e) { return e == kEdgeN ? 0 : (e == kEdgeE ? 2 : (e == kEdgeS ? 4 : 6)); }

Edge edge_of_node(i32 tx, i32 ty, i32 hx, i32 hy) {
    if (hx == 2 * tx + 1 && hy == 2 * ty) return kEdgeS;
    if (hx == 2 * tx + 2 && hy == 2 * ty + 1) return kEdgeE;
    if (hx == 2 * tx + 1 && hy == 2 * ty + 2) return kEdgeN;
    return kEdgeW;
}

// The piece that leaves node (hx, hy) with heading h, or false.
bool piece_from(const Map& m, i32 hx, i32 hy, int h, PieceRef& out, i32& nx, i32& ny) {
    const int mx = kMoveX[h];
    const int my = kMoveY[h];
    const bool on_ns = (hx & 1) != 0; // the middle of a south or north edge
    i32 tx = 0;
    i32 ty = 0;
    if (mx == 0 && !on_ns) return false;
    if (my == 0 && on_ns) return false;
    if (on_ns) {
        tx = (hx - 1) / 2;
        ty = my > 0 ? hy / 2 : hy / 2 - 1;
    } else {
        ty = (hy - 1) / 2;
        tx = mx > 0 ? hx / 2 : hx / 2 - 1;
    }
    if (tx < 1 || ty < 1 || tx >= m.width() - 1 || ty >= m.height() - 1) return false;
    nx = hx + mx;
    ny = hy + my;
    const Edge in = edge_of_node(tx, ty, hx, hy);
    const Edge outward = edge_of_node(tx, ty, nx, ny);
    for (int p = 0; p < kPieceCount; ++p) {
        if (kPieceEndA[p] == in && kPieceEndB[p] == outward) out = make_ref(m.tile_index(tx, ty), kLayerSurface, static_cast<Piece>(p), 0);
        else if (kPieceEndB[p] == in && kPieceEndA[p] == outward) out = make_ref(m.tile_index(tx, ty), kLayerSurface, static_cast<Piece>(p), 1);
        else continue;
        return true;
    }
    return false;
}

// How tall the buildings on each tile are (metres, 0 none): a guideway 9 m up clears kGuideLowM (3 m
// under its beam); it climbs over taller ones away from its stations, up to kGuideHighM (houses,
// terraces and low blocks; never towers).
constexpr i32 kGuideLowM = balance::kGuideHeightM - (balance::kGuideBeamMm + kLevelMm - 1) / kLevelMm - balance::kGuideOverBuildingM;
constexpr i32 kGuideHighM = balance::kGuideOverBuildingMaxM;
std::vector<u8> tall_for_guideway(const Map& m, const Content& content) {
    std::vector<u8> out(m.tile_count(), 0);
    for (u32 i = 0; i < m.objects.slot_count(); ++i) {
        if (!m.objects.alive_at(i)) continue;
        const MapObject& o = m.objects.at(i);
        const ObjectType& ot = content.objects[o.type];
        if ((ot.flags & kObjBlocks) == 0 || ot.fp_w == 0) continue;
        const i32 fw = (o.rot & 1) != 0 ? ot.fp_h : ot.fp_w;
        const i32 fh = (o.rot & 1) != 0 ? ot.fp_w : ot.fp_h;
        const i32 x0 = (o.x_mm - fw * kHalfTileMm) / kTileMm;
        const i32 y0 = (o.y_mm - fh * kHalfTileMm) / kTileMm;
        for (i32 y = y0; y < y0 + fh; ++y)
            for (i32 x = x0; x < x0 + fw; ++x)
                if (m.has_tile(x, y)) out[m.tile_index(x, y)] = static_cast<u8>(max_of<i32>(out[m.tile_index(x, y)], min_of<i32>(255, max_of<i32>(1, ot.height_m))));
    }
    return out;
}

// ---- Routing new track -----------------------------------------------------------
// A* over (node, heading): pieces round houses and industries, across existing track only at
// right angles, over water only straight on and not turning near it, preferring level ground
// and few turns. The result is laid with tool::lay_route.
struct Router {
    const Map& m;
    std::vector<u8> tile_kind; // 0 free, 1 never, 2 water (straight on only), 3 a road (a level crossing only), 4 a guideway over a road or
                               // track, 5 a guideway over a low building (no pylon there), 6 over a taller one (away from its ends),
                               // 7 a taller one still (farther from its ends), 8 a guideway along its own railway (pylons at the lineside)
    std::vector<u8> near_water;
    // The search runs inside a box round the two ends: states (node, heading, straight run).
    static constexpr int kRun = 4; // pieces straight on before the next 45 degree turn: curves of 50 km/h
    i32 bx0 = 0, by0 = 0, bw = 0, bh = 0; // the box, in nodes
    std::vector<i32> cost;
    std::vector<u32> parent;
    std::vector<u32> stamp;
    std::vector<u8> via; // how a state was reached: 0 one piece, else a big curve (wide: macro index + 1)
    u32 gen = 0;
    u32 last_expanded = 0;
    u32 dbg[8] = {}; // big curves: [0] tried, [3] out of the box, [4] blocked, [5] spans too long

    const Content* content = nullptr; // (building heights, for a guideway)
    explicit Router(const Map& map) : m(map) {}

    bool wide = false; // an elevated guideway: big curves only (docs/core/api.md 8.1), over roads, track, water and low buildings
    std::vector<TrackCurve> curves; // wide: the big curves of the route found

    // A big curve as a move (wide): from its first node A, the node moves of its staircase, for a
    // heading in, a turn, a radius and the parity of A (the staircase is the same wherever A lies).
    static constexpr int kRadiusCount = 5;
    static constexpr i32 kRadii[kRadiusCount] = {800000, 550000, 400000, 300000, 200000}; // under 400 m only near a station
    static constexpr int kNearRadii = 3; // kRadii[kNearRadii..]: within kGuideNearStationTiles of an end
    struct Macro {
        bool ok = false;
        std::vector<std::pair<i8, i8>> moves; // half-tile moves, A to B
        i32 ka = 0;                           // A lies this many steps before the corner
    };
    std::vector<Macro> macros; // [heading 8][turn 2][radius][parity 4]
    const Macro& macro(int h, int turn, int ri, i32 hx, i32 hy) {
        if (macros.empty()) macros.resize(8 * 2 * kRadiusCount * 4);
        const std::size_t idx = ((static_cast<std::size_t>(h) * 2 + (turn > 0 ? 1 : 0)) * kRadiusCount + static_cast<std::size_t>(ri)) * 4 + static_cast<std::size_t>((hx & 1) * 2 + (hy & 1));
        Macro& mc = macros[idx];
        if (mc.ok || !mc.moves.empty()) return mc;
        mc.moves.push_back({0, 0}); // computed (and empty of moves when it cannot be)
        TrackCurve cv;
        cv.layer = kLayerGuide;
        cv.heading = static_cast<u8>(h);
        cv.turn = static_cast<i8>(turn);
        cv.radius_mm = kRadii[ri];
        const i64 t = static_cast<i64>(cv.radius_mm) * kTan22Ppm / 1000000;
        const i64 step = (h & 1) != 0 ? 5656854249LL : 8000000000LL;
        mc.ka = static_cast<i32>((t * 1000000 + step - 1) / step);
        const i32 ax = 2 * (m.width() / 2) + (hx & 1); // a node in the middle of the map, of A's parity
        const i32 ay = 2 * (m.height() / 2) + (hy & 1);
        cv.hx = ax + mc.ka * kHeadingHx[h];
        cv.hy = ay + mc.ka * kHeadingHy[h];
        CurveInfo info;
        mc.moves.clear();
        if (!curve_walk(m, cv, info) || info.ahx != ax || info.ahy != ay) {
            mc.moves.push_back({0, 0});
            return mc;
        }
        i32 x = ax;
        i32 y = ay;
        for (const u32 r : info.pieces) {
            const Edge out = ref_exit_edge(r);
            const i32 nx = m.tile_x(ref_tile(r)) * 2 + kEdgeHx[out];
            const i32 ny = m.tile_y(ref_tile(r)) * 2 + kEdgeHy[out];
            mc.moves.push_back({static_cast<i8>(nx - x), static_cast<i8>(ny - y)});
            x = nx;
            y = ny;
        }
        mc.ok = true;
        return mc;
    }
    static int heading_of_move(int dx, int dy) {
        for (int h = 0; h < 8; ++h)
            if (kHeadingHx[h] == dx && kHeadingHy[h] == dy) return h;
        return -1;
    }

    void prepare(const std::vector<u32>& forbidden, bool maglev = false) {
        const u32 n = m.tile_count();
        tile_kind.assign(n, 0);
        near_water.assign(n, 0);
        wide = maglev;
        for (u32 ti = 0; ti < n; ++ti) {
            const Tile& t = m.tile_at(ti);
            const i32 x = m.tile_x(ti);
            const i32 y = m.tile_y(ti);
            if (x < 2 || y < 2 || x >= m.width() - 2 || y >= m.height() - 2) tile_kind[ti] = 1;
            else if (maglev) // up on pylons: over roads, track and water, but not over buildings (a 9 m beam clears hardly any);
                             // along a straight road too, its pylons on the verge
                tile_kind[ti] = t.station != 0 || t.depot != 0 || t.guide != 0 ? 1
                                : (t.flags & kTileBlocked) != 0                 ? 5
                                : t.track != 0 && track_takes_pylon(t) && t.owner == 0 ? 8 // its own line: the old corridor into town
                                : (t.track != 0 || (t.road != 0 && !road_takes_pylon(t.road)) ? 4 : 0);
            else if ((t.flags & kTileBlocked) != 0 || t.station != 0 || t.depot != 0 || t.bridge != kAxisNone || t.tunnel != kAxisNone) tile_kind[ti] = 1;
            else if (t.track != 0) tile_kind[ti] = 1; // round other lines, not across them (a train holds a single line all the way)
            else if (t.ground == static_cast<u8>(Ground::Water)) tile_kind[ti] = 2;
            else if (t.road != 0) {
                // Track crosses a road only square, over a straight road on flat ground.
                const u8 e = road_edges(t.road);
                const bool straight_road = e == ((1u << kEdgeS) | (1u << kEdgeN)) || e == ((1u << kEdgeE) | (1u << kEdgeW));
                tile_kind[ti] = !maglev && straight_road && m.tile_low(x, y) == m.tile_high(x, y) ? 3 : 1; // a guideway crosses no road
            }
        }
        if (maglev && content != nullptr) { // over a building only where a guideway 9 m up clears it
            const std::vector<u8> tall = tall_for_guideway(m, *content);
            for (u32 ti = 0; ti < n; ++ti) {
                if (tall[ti] > kGuideHighM) tile_kind[ti] = 1;
                else if (tall[ti] > kGuideLowM + 4 && tile_kind[ti] == 5) tile_kind[ti] = 7; // only where the guideway has climbed far
                else if (tall[ti] > kGuideLowM && tile_kind[ti] == 5) tile_kind[ti] = 6;     // ... or a little
            }
        }
        for (const u32 ti : forbidden) tile_kind[ti] = 1;
        for (u32 ti = 0; ti < n; ++ti) {
            if (tile_kind[ti] != 2) continue;
            const i32 x = m.tile_x(ti);
            const i32 y = m.tile_y(ti);
            for (i32 dy = -2; dy <= 2; ++dy)
                for (i32 dx = -2; dx <= 2; ++dx)
                    if (m.has_tile(x + dx, y + dy)) near_water[m.tile_index(x + dx, y + dy)] = 1;
        }
    }

    i32 ground2(i32 hx, i32 hy) const { // the land at a node: the two corners of its edge, summed
        if ((hx & 1) != 0) return m.corner((hx - 1) / 2, hy / 2) + m.corner((hx + 1) / 2, hy / 2);
        return m.corner(hx / 2, (hy - 1) / 2) + m.corner(hx / 2, (hy + 1) / 2);
    }

    static i32 octile(i32 dx, i32 dy) {
        dx = abs_of(dx);
        dy = abs_of(dy);
        // in half tiles: a straight half tile is 4 m, a diagonal step (1, 1) is 5.657 m
        const i32 diag = min_of(dx, dy);
        const i32 rest = max_of(dx, dy) - diag;
        return diag * kDiagonalMm + rest * kHalfTileMm;
    }

    // From node a leaving with a heading within 45 degrees of ha, to node b arriving with a
    // heading within 45 degrees of hb.
    bool route(i32 ax, i32 ay, int ha, i32 bx, i32 by, int hb, std::vector<PieceRef>& out) {
        out.clear();
        const i32 margin = wide ? 2 * 120 : 2 * 48; // (room for big curves)
        bx0 = max_of(0, min_of(ax, bx) - margin);
        by0 = max_of(0, min_of(ay, by) - margin);
        bw = min_of(2 * m.width() + 1, max_of(ax, bx) + margin + 1) - bx0;
        bh = min_of(2 * m.height() + 1, max_of(ay, by) + margin + 1) - by0;
        const std::size_t states = static_cast<std::size_t>(bw) * static_cast<std::size_t>(bh) * 8 * (kRun + 1);
        if (cost.size() < states) {
            cost.assign(states, 0);
            parent.assign(states, 0);
            stamp.assign(states, 0);
            via.assign(states, 0);
            gen = 0;
        }
        curves.clear();
        if (++gen == 0) {
            std::fill(stamp.begin(), stamp.end(), 0u);
            gen = 1;
        }
        std::vector<std::pair<i64, u32>> heap;
        const auto state = [&](i32 hx, i32 hy, int h, int run) {
            return ((static_cast<u32>(hy - by0) * static_cast<u32>(bw) + static_cast<u32>(hx - bx0)) * 8u + static_cast<u32>(h)) * (kRun + 1) + static_cast<u32>(run);
        };
        const auto unpack = [&](u32 s, i32& hx, i32& hy, int& h, int& run) {
            run = static_cast<int>(s % (kRun + 1));
            s /= (kRun + 1);
            h = static_cast<int>(s % 8u);
            s /= 8u;
            hx = static_cast<i32>(s % static_cast<u32>(bw)) + bx0;
            hy = static_cast<i32>(s / static_cast<u32>(bw)) + by0;
        };
        const auto inside = [&](i32 hx, i32 hy) { return hx >= bx0 && hy >= by0 && hx < bx0 + bw && hy < by0 + bh; };
        const auto near_ends = [&](i32 hx, i32 hy, u8 kind) { // near a station end, where a guideway is still low:
            const i32 r = kind == 7 ? 16 : 8;                    // a metre a tile up from 9 m
            return max_of(abs_of(hx - ax), abs_of(hy - ay)) <= r || max_of(abs_of(hx - bx), abs_of(hy - by)) <= r;
        };
        const auto near_station = [&](i32 hx, i32 hy) { // a curve's corner within 1 km of either end's station (a little short: the throat)
            const i32 r = 2 * (balance::kGuideNearStationTiles - 4);
            return max_of(abs_of(hx - ax), abs_of(hy - ay)) <= r || max_of(abs_of(hx - bx), abs_of(hy - by)) <= r;
        };
        // A piece's length, cheaper along its own railway: the guideway follows the old corridor into town.
        const auto corridor_len = [&](PieceRef r, u8 kind) { return kind == 8 ? ref_base_len(r) * 6 / 10 : ref_base_len(r); };
        const auto push = [&](u32 s, i32 c, u32 from, i32 hx, i32 hy, u8 how = 0) {
            if (stamp[s] == gen && cost[s] <= c) return;
            stamp[s] = gen;
            cost[s] = c;
            parent[s] = from;
            via[s] = how;
            heap.emplace_back(-(static_cast<i64>(c) + octile(bx - hx, by - hy)), s);
            std::push_heap(heap.begin(), heap.end());
        };
        const u32 kStart = 0xFFFFFFFFu;
        // The start: at a, heading ha, after the throat's two straight tiles.
        const u32 s0 = state(ax, ay, ha, wide ? 0 : 2);
        stamp[s0] = gen;
        cost[s0] = 0;
        parent[s0] = kStart;
        heap.emplace_back(-octile(bx - ax, by - ay), s0);
        u32 found = kStart;
        u32 expanded = 0;
        while (!heap.empty() && expanded < 8000000) {
            std::pop_heap(heap.begin(), heap.end());
            const auto [neg, s] = heap.back();
            heap.pop_back();
            i32 hx = 0, hy = 0;
            int h = 0, run = 0;
            unpack(s, hx, hy, h, run);
            if (-neg > static_cast<i64>(cost[s]) + octile(bx - hx, by - hy)) continue; // stale
            ++expanded;
            if (hx == bx && hy == by && s != s0) {
                found = s;
                break;
            }
            if (wide) // big curves: from here, a whole curve of each radius each way
                for (int turn = -1; turn <= 1; turn += 2)
                    for (int ri = 0; ri < kRadiusCount; ++ri) {
                        const Macro& mc = macro(h, turn, ri, hx, hy);
                        ++dbg[0];
                        if (!mc.ok) continue;
                        i32 cx = hx;
                        i32 cy = hy;
                        if (ri >= kNearRadii && !near_station(hx + mc.ka * kHeadingHx[h], hy + mc.ka * kHeadingHy[h])) continue; // tight: near a station only
                        i32 c = cost[s] + 12000 + ri * 5000; // the wider, the better
                        int over = run; // tiles in a row where no pylon can stand (wide: the state's run)
                        bool fine = true;
                        for (const auto& mv : mc.moves) {
                            PieceRef r = 0;
                            i32 nx = 0;
                            i32 ny = 0;
                            const int hm = heading_of_move(mv.first, mv.second);
                            if (hm < 0 || !piece_from(m, cx, cy, hm, r, nx, ny) || !inside(nx, ny)) {
                                ++dbg[3];
                                fine = false;
                                break;
                            }
                            u8 kind = tile_kind[ref_tile(r)];
                            if ((kind == 6 || kind == 7) && near_ends(nx, ny, kind)) kind = 1;
                            over = kind >= 4 && kind <= 7 ? over + 1 : 0; // (8: a pylon at the lineside)
                            if (kind == 1 || over > 2) {
                                ++dbg[kind == 1 ? 4 : 5];
                                fine = false;
                                break;
                            }
                            c += corridor_len(r, kind) + 1500 * abs_of(ground2(nx, ny) - ground2(cx, cy)) + (kind == 4 ? 6000 : (kind >= 5 && kind <= 7 ? 9000 : 0));
                            if (nx == bx && ny == by) { // arriving inside a curve: no
                                fine = false;
                                break;
                            }
                            cx = nx;
                            cy = ny;
                        }
                        if (!fine) continue;
                        const int h2 = (h + turn + 8) % 8;
                        push(state(cx, cy, h2, over), c, s, cx, cy, static_cast<u8>(1 + (turn > 0 ? kRadiusCount : 0) + ri));
                    }
            for (int turn = -1; turn <= 1; ++turn) {
                if (wide && turn != 0) continue; // (a guideway turns only on big curves)
                // Curves no sharper than that, except in the first and last 12 tiles, where the
                // line threads its way out of a town and trains are slow anyway.
                const bool near_end = !wide && (max_of(abs_of(hx - ax), abs_of(hy - ay)) < 24 || max_of(abs_of(hx - bx), abs_of(hy - by)) < 24);
                if (turn != 0 && run < (near_end ? 1 : kRun)) continue;
                const int h2 = (h + turn + 8) % 8;
                PieceRef r = 0;
                i32 nx = 0;
                i32 ny = 0;
                if (!piece_from(m, hx, hy, h2, r, nx, ny) || !inside(nx, ny)) continue;
                const u32 ti = ref_tile(r);
                u8 kind = tile_kind[ti];
                if ((kind == 6 || kind == 7) && near_ends(nx, ny, kind)) kind = 1;
                const bool straight = piece_is_straight(ref_piece(r));
                if (kind == 1) continue;
                if (kind == 2 && (!straight || turn != 0)) continue;   // a bridge: straight on
                if (wide && kind >= 4 && kind <= 7 && run >= 2) continue; // a guideway: at most three tiles in a row where no pylon stands
                if (kind == 4 && !wide) { // (unused: a guideway crosses at any angle, its spans counted)
                    const Tile& t4 = m.tile_at(ti);
                    const u8 e = t4.road != 0 ? road_edges(t4.road) : 0;
                    const bool ns_road = e == ((1u << kEdgeS) | (1u << kEdgeN)) || (t4.road == 0 && t4.track == piece_bit(kPieceNS));
                    const bool ew_road = e == ((1u << kEdgeE) | (1u << kEdgeW)) || (t4.road == 0 && t4.track == piece_bit(kPieceEW));
                    if (!((ref_piece(r) == kPieceEW && ns_road) || (ref_piece(r) == kPieceNS && ew_road))) continue;
                }
                if (kind == 3) {                                        // a level crossing: square to the road
                    const u8 e = road_edges(m.tile_at(ti).road);
                    const bool across = ref_piece(r) == kPieceEW ? e == ((1u << kEdgeS) | (1u << kEdgeN)) : (ref_piece(r) == kPieceNS && e == ((1u << kEdgeE) | (1u << kEdgeW)));
                    if (!across) continue;
                }
                if (turn != 0 && near_water[ti] != 0) continue;         // room for the bridge's abutments
                const int run2 = wide ? (kind >= 4 && kind <= 7 ? run + 1 : 0) : (turn != 0 ? 0 : min_of(run + 1, kRun));
                if (nx == bx && ny == by) {                             // arriving: it must join the throat
                    const int d = (h2 - hb + 8) % 8;
                    if (d != 0 && (wide || (d != 1 && d != 7))) continue; // a guideway straight on
                }
                i32 c = cost[s] + corridor_len(r, kind) + 1500 * abs_of(ground2(nx, ny) - ground2(hx, hy));
                if (turn != 0) c += 12000;
                if (kind == 2) c += 6000;
                if (kind == 3) c += 4000; // few crossings
                if (kind == 4) c += 6000; // a guideway over a road or track: no pylon there, so across it rather than along it
                if (kind >= 5 && kind <= 7) c += 9000; // over a building: rather not
                push(state(nx, ny, h2, run2), c, s, nx, ny);
            }
        }
        last_expanded = expanded;
        if (found == kStart && wide && std::getenv("WB_ROUTE_DUMP") != nullptr) { // (debug) the box: kinds, and the nodes reached
            const i32 tw = bw / 2 + 1;
            const i32 th = bh / 2 + 1;
            std::vector<u8> img(static_cast<std::size_t>(tw * th) * 3, 0);
            for (i32 ty = 0; ty < th; ++ty)
                for (i32 tx = 0; tx < tw; ++tx) {
                    const i32 x = bx0 / 2 + tx;
                    const i32 y = by0 / 2 + ty;
                    u8* px = &img[static_cast<std::size_t>((th - 1 - ty) * tw + tx) * 3];
                    if (!m.has_tile(x, y)) continue;
                    const u8 k = tile_kind[m.tile_index(x, y)];
                    const u8 col[9][3] = {{40, 90, 40}, {200, 40, 40}, {40, 40, 160}, {160, 160, 160}, {220, 200, 80}, {200, 120, 40}, {150, 90, 30}, {120, 60, 20}, {120, 120, 200}};
                    for (int c = 0; c < 3; ++c) px[c] = col[k < 9 ? k : 1][c];
                }
            for (u32 st = 0; st < stamp.size(); ++st) {
                if (stamp[st] != gen) continue;
                i32 hx = 0, hy = 0;
                int h = 0, run = 0;
                unpack(st, hx, hy, h, run);
                const i32 tx = hx / 2 - bx0 / 2;
                const i32 ty = hy / 2 - by0 / 2;
                if (tx < 0 || ty < 0 || tx >= tw || ty >= th) continue;
                u8* px = &img[static_cast<std::size_t>((th - 1 - ty) * tw + tx) * 3];
                px[0] = 255; px[1] = 255; px[2] = 255;
            }
            for (const auto& [nx, ny] : {std::pair<i32, i32>{ax, ay}, std::pair<i32, i32>{bx, by}}) {
                const i32 tx = nx / 2 - bx0 / 2;
                const i32 ty = ny / 2 - by0 / 2;
                for (i32 d = -2; d <= 2; ++d)
                    for (const auto& q : {std::pair<i32, i32>{tx + d, ty}, std::pair<i32, i32>{tx, ty + d}})
                        if (q.first >= 0 && q.second >= 0 && q.first < tw && q.second < th) {
                            u8* px = &img[static_cast<std::size_t>((th - 1 - q.second) * tw + q.first) * 3];
                            px[0] = 255; px[1] = 0; px[2] = 255;
                        }
            }
            if (FILE* f = std::fopen(std::getenv("WB_ROUTE_DUMP"), "wb")) {
                std::fprintf(f, "P6 %d %d 255\n", tw, th);
                std::fwrite(img.data(), 1, img.size(), f);
                std::fclose(f);
            }
        }
        if (found == kStart) return false;
        std::vector<PieceRef> rev;
        std::vector<TrackCurve> rev_curves;
        for (u32 s = found; parent[s] != kStart; s = parent[s]) {
            i32 px = 0, py = 0, hx = 0, hy = 0;
            int ph = 0, prun = 0, h = 0, run = 0;
            unpack(parent[s], px, py, ph, prun);
            unpack(s, hx, hy, h, run);
            if (via[s] != 0) { // a big curve: its staircase, backwards
                const int turn = (via[s] - 1) >= kRadiusCount ? 1 : -1;
                const int ri = (via[s] - 1) % kRadiusCount;
                const Macro& mc = macro(ph, turn, ri, px, py);
                std::vector<PieceRef> fwd;
                i32 cx = px;
                i32 cy = py;
                for (const auto& mv : mc.moves) {
                    PieceRef r = 0;
                    i32 nx = 0;
                    i32 ny = 0;
                    piece_from(m, cx, cy, heading_of_move(mv.first, mv.second), r, nx, ny);
                    fwd.push_back(r);
                    cx = nx;
                    cy = ny;
                }
                rev.insert(rev.end(), fwd.rbegin(), fwd.rend());
                TrackCurve cv;
                cv.layer = kLayerGuide;
                cv.heading = static_cast<u8>(ph);
                cv.turn = static_cast<i8>(turn);
                cv.radius_mm = kRadii[ri];
                cv.hx = px + mc.ka * kHeadingHx[ph];
                cv.hy = py + mc.ka * kHeadingHy[ph];
                rev_curves.push_back(cv);
            } else {
                PieceRef r = 0;
                i32 nx = 0;
                i32 ny = 0;
                piece_from(m, px, py, h, r, nx, ny);
                rev.push_back(r);
            }
            if (rev.size() > 4096) return false;
        }
        out.assign(rev.rbegin(), rev.rend());
        curves.assign(rev_curves.rbegin(), rev_curves.rend());
        return true;
    }
};

// ---- Stations ----------------------------------------------------------------------
// A terminus: two platforms side by side, a straight throat of two tiles with the turnout to
// the second platform on the first of them, and a depot behind the first platform.
constexpr i32 kPlatformTiles = 8;
constexpr i32 kMaglevPlatformTiles = 10; // a Swift's two lead cars, 76 m
constexpr i32 platform_tiles(u8 rail) { return rail == kRailMaglev ? kMaglevPlatformTiles : kPlatformTiles; }

struct Site {
    i32 ox = 0, oy = 0; // the platform tile at the throat end
    Edge fwd = kEdgeE;  // from the platform towards the throat and the line
    Edge side = kEdgeN; // where the second platform lies
    i32 level = 0;
    i64 score = 0;
};

i32 step_x(Edge e) { return kEdgeDx[e]; }
i32 step_y(Edge e) { return kEdgeDy[e]; }

Piece piece_between(Edge a, Edge b) {
    for (int p = 0; p < kPieceCount; ++p)
        if ((kPieceEndA[p] == a && kPieceEndB[p] == b) || (kPieceEndA[p] == b && kPieceEndB[p] == a)) return static_cast<Piece>(p);
    return kPieceNS;
}

struct SiteCommands {
    Command guide; // a maglev station: the guideway along its platforms first (has_guide)
    bool has_guide = false;
    bool single = false; // one platform only (an elevated guideway's station: no S-bend turnout up there)
    Command platform1, platform2, throat, depot;
    Command reserve; // the decades game's passenger stations: track behind both platforms, kept for lengthening them
    bool has_reserve = false;
};

// The decades game's passenger stations start at 8 tiles with this many more held behind them as
// plain track, and grow onto it when the era's trains would carry more (12 tiles in all).
constexpr i32 kReserveTiles = 4;

SiteCommands site_commands(const Site& s, u8 rail = kRailPlain, i32 reserve = 0) {
    SiteCommands c;
    const i32 pt = platform_tiles(rail);
    const Axis axis = (s.fwd == kEdgeE || s.fwd == kEdgeW) ? kAxisEW : kAxisNS;
    const i32 fx = step_x(s.fwd);
    const i32 fy = step_y(s.fwd);
    const i32 sx = step_x(s.side);
    const i32 sy = step_y(s.side);
    const bool runs_back = s.fwd == kEdgeE || s.fwd == kEdgeN; // the platform lies towards lower x / y
    const i32 bx = runs_back ? s.ox - fx * (pt - 1) : s.ox;
    const i32 by = runs_back ? s.oy - fy * (pt - 1) : s.oy;
    c.platform1 = cmd::build_platform(bx, by, axis, pt, s.level);
    c.platform2 = cmd::build_platform(bx + sx, by + sy, axis, pt, s.level);
    const Piece along = axis == kAxisEW ? kPieceEW : kPieceNS;
    if (rail == kRailMaglev) { // an elevated station on the guideway, and its throat up there
        const i32 up = s.level + balance::kGuideHeightM;
        c.platform1 = cmd::build_platform(bx, by, axis, pt, up, kNoId, kLayerGuide);
        c.platform2 = cmd::build_platform(bx + sx, by + sy, axis, pt, up, kNoId, kLayerGuide);
        std::vector<TrackItem> items;
        const auto add = [&](i32 x, i32 y, Piece p) {
            TrackItem it;
            it.x = x;
            it.y = y;
            it.layer = kLayerGuide;
            it.piece = static_cast<u8>(p);
            it.formation = kFormFlat;
            it.level = static_cast<i8>(up);
            it.rail = kRailMaglev;
            items.push_back(it);
        };
        add(s.ox + fx, s.oy + fy, along);
        add(s.ox + 2 * fx, s.oy + 2 * fy, along);
        items.back().bridge_kind = 1; // a pylon under the throat's end (the line starts from it)
        c.throat = cmd::lay_track(items);
        c.single = true; // one platform: the maglev drives from either end and turns there
        // The depot on the ground, ten tiles behind the first platform: a ramp climbs to it (line_attempt lays it).
        c.depot = cmd::build_depot(s.ox - fx * (pt + 10), s.oy - fy * (pt + 10), s.fwd, s.level, kRailMaglev);
        return c;
    }
    if (rail != kRailPlain) { // a platform takes the kind of the track already there
        std::vector<TrackItem> guide;
        for (int row = 0; row < 2; ++row)
            for (int k = 0; k < pt; ++k) {
                TrackItem it;
                it.x = bx + (axis == kAxisEW ? k : 0) + (row == 1 ? sx : 0);
                it.y = by + (axis == kAxisNS ? k : 0) + (row == 1 ? sy : 0);
                it.piece = along;
                it.level = static_cast<i8>(s.level);
                it.rail = rail;
                guide.push_back(it);
            }
        c.guide = cmd::lay_track(guide);
        c.has_guide = true;
    }
    std::vector<TrackItem> items;
    for (int k = 1; k <= 2; ++k) {
        TrackItem it;
        it.x = s.ox + fx * k;
        it.y = s.oy + fy * k;
        it.piece = along;
        it.level = static_cast<i8>(s.level);
        items.push_back(it);
    }
    TrackItem turnout; // on the first throat tile: from the line's side of it to the second platform's row
    turnout.x = s.ox + fx;
    turnout.y = s.oy + fy;
    turnout.piece = piece_between(s.fwd, s.side);
    turnout.level = static_cast<i8>(s.level);
    items.push_back(turnout);
    TrackItem link; // and beside it, into the second platform
    link.x = s.ox + fx + sx;
    link.y = s.oy + fy + sy;
    link.piece = piece_between(opposite_edge(s.side), opposite_edge(s.fwd));
    link.level = static_cast<i8>(s.level);
    items.push_back(link);
    for (TrackItem& it : items) it.rail = rail;
    c.throat = cmd::lay_track(items);
    c.depot = cmd::build_depot(s.ox - fx * (pt + reserve), s.oy - fy * (pt + reserve), s.fwd, s.level, rail);
    if (reserve > 0) { // straight on behind both platforms
        std::vector<TrackItem> back;
        for (int row = 0; row < 2; ++row)
            for (i32 k = pt; k < pt + reserve; ++k) {
                TrackItem it;
                it.x = s.ox - fx * k + (row == 1 ? sx : 0);
                it.y = s.oy - fy * k + (row == 1 ? sy : 0);
                it.piece = along;
                it.level = static_cast<i8>(s.level);
                it.rail = rail;
                back.push_back(it);
            }
        c.reserve = cmd::lay_track(back);
        c.has_reserve = true;
    }
    return c;
}

// Platforms over a station's reserve: row 0 (the first platform) or 1, `reserve` tiles behind the first `pt`.
Command lengthen_platform(const Site& s, i32 pt, i32 reserve, int row, u32 station) {
    const Axis axis = (s.fwd == kEdgeE || s.fwd == kEdgeW) ? kAxisEW : kAxisNS;
    const i32 fx = step_x(s.fwd);
    const i32 fy = step_y(s.fwd);
    const i32 ox = s.ox + (row == 1 ? step_x(s.side) : 0);
    const i32 oy = s.oy + (row == 1 ? step_y(s.side) : 0);
    const i32 x = min_of(ox - fx * pt, ox - fx * (pt + reserve - 1));
    const i32 y = min_of(oy - fy * pt, oy - fy * (pt + reserve - 1));
    return cmd::build_platform(x, y, axis, reserve, s.level, station);
}

// The node where the line starts: the outer end of the throat.
void site_node(const Site& s, i32& hx, i32& hy) {
    const i32 tx = s.ox + 2 * step_x(s.fwd);
    const i32 ty = s.oy + 2 * step_y(s.fwd);
    hx = 2 * tx + kEdgeHx[s.fwd];
    hy = 2 * ty + kEdgeHy[s.fwd];
}

struct Place {
    std::string name;
    i32 cx = 0, cy = 0;
    u32 town = kNoId;
    u32 industry = kNoId;
    i16 must_accept = -1; // the cargo the station must take in (flour at the town)
};

i32 accept_points(const World& w, const Site& s, int cargo) {
    // houses (objects) in reach of the platforms that take this cargo in
    i32 pts = 0;
    for (u32 t = 0; t < w.towns.slot_count(); ++t) {
        if (!w.towns.alive_at(t)) continue;
        for (const House& h : w.towns.at(t).houses) {
            const MapObject* o = w.map.objects.get(h.object);
            if (o == nullptr) continue;
            const ObjectType& ot = w.content->objects[o->type];
            if (ot.accepts_points(static_cast<int>(cargo)) == 0) continue;
            const i32 hx = w.map.tile_x(h.tile);
            const i32 hy = w.map.tile_y(h.tile);
            for (int k = 0; k < kPlatformTiles; ++k) {
                const i32 px = s.ox - step_x(s.fwd) * k;
                const i32 py = s.oy - step_y(s.fwd) * k;
                if (max_of(abs_of(px - hx), abs_of(py - hy)) <= balance::kReachTiles) {
                    pts += ot.accepts_points(static_cast<int>(cargo));
                    break;
                }
            }
        }
    }
    return pts;
}

bool industry_in_reach(const World& w, const Site& s, u32 industry) {
    const Industry* ind = w.industries.get(industry);
    if (ind == nullptr) return false;
    const IndustryType& it = w.content->industries[ind->type];
    for (int k = 0; k < kPlatformTiles; ++k) {
        const i32 px = s.ox - step_x(s.fwd) * k;
        const i32 py = s.oy - step_y(s.fwd) * k;
        const i32 dx = px < ind->x ? ind->x - px : (px > ind->x + it.fp_w - 1 ? px - ind->x - it.fp_w + 1 : 0);
        const i32 dy = py < ind->y ? ind->y - py : (py > ind->y + it.fp_h - 1 ? py - ind->y - it.fp_h + 1 : 0);
        if (max_of(dx, dy) <= balance::kReachTiles) return true;
    }
    return false;
}

// The best site at a place for a line that leaves towards (tx, ty).
// An elevated guideway's station: the ramp from its depot on the ground (ten tiles behind the
// platform) up to the back of the platform.
Command maglev_ramp(const World& w, const Site& s) {
    const i32 fx = step_x(s.fwd);
    const i32 fy = step_y(s.fwd);
    const i32 dxt = s.ox - fx * (kMaglevPlatformTiles + 10);
    const i32 dyt = s.oy - fy * (kMaglevPlatformTiles + 10);
    const i32 bxt = s.ox - fx * (kMaglevPlatformTiles - 1);
    const i32 byt = s.oy - fy * (kMaglevPlatformTiles - 1);
    const tool::Node from{2 * dxt + kEdgeHx[s.fwd], 2 * dyt + kEdgeHy[s.fwd]};
    const tool::Node to{2 * bxt + kEdgeHx[opposite_edge(s.fwd)], 2 * byt + kEdgeHy[opposite_edge(s.fwd)]};
    tool::DragOptions ro;
    ro.rail = kRailMaglev;
    ro.elevated = true;
    ro.start_level = s.level;
    ro.end_level = s.level + balance::kGuideHeightM;
    return tool::drag_track(w.map, *w.content, from, to, ro);
}

// The best site at a place for a line towards tile (tx, ty), away from the sites already tried.
// `depot`: the site must have room for the line's depot (and, for a guideway, its ramp); the far
// end of a line needs none, so a guideway's station there may stand in the middle of the town.
bool find_site(const World& w, const Place& p, i32 tx, i32 ty, Site& best, const std::vector<Site>& tried = {}, u8 rail = kRailPlain, i32 reserve = 0, bool depot = true,
               i32 min_d = 0, bool buy = false) {
    const Map& m = w.map;
    bool any = false;
    const i32 dx = tx - p.cx;
    const i32 dy = ty - p.cy;
    std::vector<Edge> fwds;
    const Edge ex = dx >= 0 ? kEdgeE : kEdgeW;
    const Edge ey = dy >= 0 ? kEdgeN : kEdgeS;
    if (abs_of(dx) >= abs_of(dy)) fwds = {ex, ey};
    else fwds = {ey, ex};
    const i32 radius = p.industry != kNoId ? 10 : (rail == kRailMaglev ? 45 : 14); // a guideway's station may stand further out (a city's edge)
    std::vector<u8> tall;
    if (rail == kRailMaglev) tall = tall_for_guideway(m, *w.content);
    for (std::size_t fi = 0; fi < fwds.size(); ++fi) {
        const Edge fwd = fwds[fi];
        for (const Edge side : {static_cast<Edge>((fwd + 1) & 3), static_cast<Edge>((fwd + 3) & 3)}) {
            for (i32 oy = p.cy - radius; oy <= p.cy + radius; ++oy) {
                for (i32 ox = p.cx - radius; ox <= p.cx + radius; ++ox) {
                    Site s;
                    s.ox = ox;
                    s.oy = oy;
                    s.fwd = fwd;
                    s.side = side;
                    // The whole layout on the map, a level for it, and every part plannable.
                    i32 lo = 1000;
                    i32 hi = -1000;
                    bool inside = true;
                    for (int k = -(platform_tiles(rail) + reserve); k <= 2 && inside; ++k) {
                        for (int j = 0; j <= 1; ++j) {
                            const i32 x = ox + step_x(fwd) * k + step_x(side) * j;
                            const i32 y = oy + step_y(fwd) * k + step_y(side) * j;
                            if (x < 3 || y < 3 || x >= m.width() - 3 || y >= m.height() - 3) {
                                inside = false;
                                break;
                            }
                            lo = min_of(lo, static_cast<i32>(m.tile_low(x, y)));
                            hi = max_of(hi, static_cast<i32>(m.tile_high(x, y)));
                        }
                    }
                    if (!inside || hi - lo > 4) continue;
                    if (max_of(abs_of(ox - p.cx), abs_of(oy - p.cy)) < min_d) continue; // (further out, after a failure)
                    bool near_tried = false;
                    for (const Site& t : tried) near_tried = near_tried || (t.fwd == fwd && max_of(abs_of(t.ox - ox), abs_of(t.oy - oy)) <= 6);
                    if (near_tried) continue;
                    // The line must be able to leave: open land straight on beyond the throat.
                    bool open = true;
                    for (int k = 3; k <= 6 && open; ++k) {
                        const i32 x = ox + step_x(fwd) * k;
                        const i32 y = oy + step_y(fwd) * k;
                        if (!m.has_tile(x, y)) {
                            open = false;
                            break;
                        }
                        const Tile& t = m.tile(x, y);
                        open = (t.flags & kTileBlocked) == 0 && t.track == 0 && t.station == 0 && t.depot == 0 && t.ground != static_cast<u8>(Ground::Water);
                        if (open && rail == kRailMaglev) open = t.road == 0 || road_takes_pylon(t.road); // a guideway's station leaves where pylons can stand
                        if (open && t.road != 0 && rail != kRailMaglev) { // a road there: only one it can cross square, on flat ground
                            const u8 across = (fwd == kEdgeE || fwd == kEdgeW) ? static_cast<u8>((1u << kEdgeS) | (1u << kEdgeN)) : static_cast<u8>((1u << kEdgeE) | (1u << kEdgeW));
                            open = road_edges(t.road) == across && m.tile_low(x, y) == m.tile_high(x, y);
                        }
                    }
                    // A guideway turns only on wide curves: a long way straight on clear of tall buildings.
                    for (int k = 7; k <= 28 && open && rail == kRailMaglev; ++k) {
                        const i32 x = ox + step_x(fwd) * k;
                        const i32 y = oy + step_y(fwd) * k;
                        if (!m.has_tile(x, y)) {
                            open = false;
                            break;
                        }
                        const Tile& t = m.tile(x, y);
                        open = tall[m.tile_index(x, y)] <= (k <= 6 ? kGuideLowM : (k <= 10 ? kGuideLowM + 4 : kGuideHighM)) && t.station == 0 && t.depot == 0 && t.guide == 0;
                    }
                    if (!open) continue;
                    s.level = (lo + hi + 1) / 2;
                    i64 score = 0;
                    if (p.industry != kNoId) {
                        if (!industry_in_reach(w, s, p.industry)) continue;
                        score = 1000 - 10 * max_of(abs_of(ox - p.cx), abs_of(oy - p.cy));
                    }
                    if (p.must_accept >= 0 && accept_points(w, s, p.must_accept) < 100) continue;
                    const SiteCommands c = site_commands(s, rail, reserve);
                    if ((c.has_guide && !w.plan(c.guide).ok()) || (c.has_reserve && !w.plan(c.reserve).ok())) continue;
                    const Plan p1 = w.plan(c.platform1);
                    if (!p1.ok()) continue;
                    if (!buy) { // (not buying houses for its plaza)
                        bool buys = false;
                        for (const PlanItem& it : p1.items) buys = buys || it.what == PlanWhat::Building;
                        if (buys) continue;
                    }
                    if (p.industry == kNoId) {
                        if (p1.info[0] < (rail == kRailMaglev ? 6 : 12)) continue; // a station in the town, not beside it
                        score = p1.info[0] * 10 - max_of(abs_of(ox - p.cx), abs_of(oy - p.cy));
                    }
                    if (fi > 0) score -= 200; // the line would have to turn at once
                    if (any && score <= best.score) continue;
                    // (A guideway's throat rests on the platforms, which are not there yet: its spans are judged when it is built.)
                    const Plan throat = w.plan(c.throat);
                    bool throat_ok = throat.ok();
                    if (rail == kRailMaglev && !throat_ok) {
                        throat_ok = true;
                        for (const PlanProblem& pr : throat.problems) throat_ok = throat_ok && pr.code == Err::SpanTooLong;
                    }
                    if ((!c.single && !w.plan(c.platform2).ok()) || !throat_ok || (depot && !w.plan(c.depot).ok())) continue;
                    if (rail == kRailMaglev && depot) { // its ramp: only its top, which rests on the platform not built yet, may be missing a support
                        const Plan ramp = w.plan(maglev_ramp(w, s));
                        bool ramp_ok = !ramp.problems.empty() || ramp.ok();
                        const i32 topx = ox - step_x(fwd) * platform_tiles(rail); // the ramp's top tile, next to the platform's back
                        const i32 topy = oy - step_y(fwd) * platform_tiles(rail);
                        for (const PlanProblem& pr : ramp.problems) ramp_ok = ramp_ok && pr.code == Err::SpanTooLong && max_of(abs_of(pr.x - topx), abs_of(pr.y - topy)) <= 1;
                        if (!ramp_ok) continue;
                    }
                    s.score = score;
                    best = s;
                    any = true;
                }
            }
        }
        if (any) break;
    }
    return any;
}

// ---- The company ------------------------------------------------------------------

// What a line carries: passengers, or one freight cargo (its id is kKindName). The cargo web of
// night 3 (docs/mechanics/09-industries.md 7) after the first chains.
enum class Kind { Passengers, Coal, Grain, Flour, Wood, Planks, Pulp, Paper, IronOre, Steel, Goods, Oil, Fuel };
constexpr int kKinds = 13;
const char* kKindName[kKinds] = {"passengers", "coal", "grain", "flour", "wood", "planks", "pulp", "paper", "iron_ore", "steel", "goods", "oil", "fuel"};

struct LineRec {
    std::string name;
    Site sa, sb;          // its two stations' sites
    i32 tiles = 8;        // its platforms' length
    i32 reserve = 0;      // track behind them to lengthen them onto (the decades game's passenger stations)
    Kind kind = Kind::Passengers;
    u32 line = kNoId;
    u32 depot = kNoId;
    u32 st_a = kNoId, st_b = kNoId;
    i64 construction = 0; // what the line cost to build
    i64 trains_bought = 0;
    i64 income = 0;       // since it opened
    i64 running = 0;
    i32 trains = 0;
    u32 opened_month = 0;
    i32 paid_back_month = -1; // economy months after opening, or -1
    i64 year_income = 0;      // this year so far
    i64 year_running = 0;
    i64 rating_sum = 0;       // this year: ratings at its two stations, summed over months ...
    i32 rating_n = 0;         // ... and how many
    i32 cargo = -1;
    i64 train_price = 0;
    i64 arrivals = 0;            // trains arriving at either end, since it opened
    i64 late_rating_sum = 0;     // its stations' rating for its cargo, summed over the months after the second year ...
    i32 late_rating_n = 0;       // ... and how many
    i64 state_ticks[12] = {};    // train-ticks by TrainState
    i64 speed_sum = 0;           // mm/s summed over running ticks
    i64 dwell_reason[12] = {};   // while standing at a platform: why (WaitReason)
    i64 loaded_units = 0;        // what its trains delivered
    std::vector<PieceRef> route; // the line's track, from the first station's throat to the second's
    bool loop = false;           // it has a passing loop (two trains can run)
    u8 rail = kRailPlain;        // the kind of its track (wired, high speed: upgraded in the decades game)
};

struct Project {
    Kind kind;
    Place a, b;
    std::vector<Place> other_b; // places to try instead of b, in order, when no line reaches b
    u8 rail = kRailPlain;       // kRailMaglev: a guideway line
};

Place town_place(const World& w, u32 slot);

struct Pilot {
    World w;
    ContentPtr content;
    Router router{w.map};
    std::vector<LineRec> lines;
    // Road lines (docs/core/api.md 20): buses between near towns, lorries for a works' small
    // cargoes; their own list, so none of the railway's rules (trains, loops, wires) reach them.
    struct RoadProject {
        Kind kind;
        Place a, b;
    };
    std::vector<RoadProject> road_projects;
    std::size_t next_road = 0;
    std::vector<LineRec> road_lines;
    i64 dec_road_income = 0;
    // Ship lines (core 4's water_pilot: a maker and a taker by the same water, quays, a shipyard).
    std::vector<LineRec> ship_lines;
    i64 dec_ship_income = 0;
    // Air lines (core 5's airports and aircraft): one between the biggest towns far apart.
    std::vector<LineRec> air_lines;
    i64 dec_air_income = 0;
    i32 air_retry_year = 0;
    std::vector<u32> air_towns; // towns with an air line (the busy game opens several)
    std::vector<u32> ships_to_sell; // old ships sent to their yard, sold once they are in
    struct RoadFreight {
        u32 from = kNoId, to = kNoId; // industry ids
        i32 cargo = -1;
        std::string name;
    };
    std::vector<RoadFreight> road_freight_wanted; // freight the railway could not reach, for core 1's road company
    i32 site_min_d = 0;         // a guideway's stations: how far from the town's centre at least (it grows with failed attempts)
    bool site_central = false;  // ... and whether a station may buy the houses under its plaza (and the far one go without a depot)
    std::vector<Project> projects;
    std::size_t next_project = 0;
    i64 min_balance = 0;
    u32 max_trains = 2;
    i64 reserve = 0;
    bool failed_project = false;
    std::vector<std::string> log;
    // The decades game: what happened since the last decade's line of the table.
    i64 dec_income[kKinds] = {};
    i64 dec_rating[2] = {};
    i32 dec_rating_n[2] = {};
    std::vector<std::pair<std::string, int>> dec_bought; // engine id, how many
    std::vector<std::string> dec_done;                    // track upgraded, lines built
    bool maglev_tried = false;
    i32 maglev_retry_year = 0;
    void bought(const std::string& what) {
        for (auto& b : dec_bought)
            if (b.first == what) {
                ++b.second;
                return;
            }
        dec_bought.push_back({what, 1});
    }

    // Builds and records; false when the plan has a problem (nothing is built then, and the log says why).
    bool build(const Command& c, i64* cost, u32* id) {
        const Plan p = w.plan(c);
        if (!p.ok()) {
            const PlanProblem& f = p.problems[0];
            log.push_back(std::string(cmd_name(c.type)) + ": " + err_text(f.code) + " at " + std::to_string(f.x) + "," + std::to_string(f.y) + " (" + std::to_string(f.n1) + ", " + std::to_string(f.n2) + ")");
            return false;
        }
        const CmdResult r = w.execute(c);
        if (!r.ok()) return false;
        if (cost != nullptr) *cost += r.cost;
        if (id != nullptr) *id = r.id;
        return true;
    }

    // The decades game: the era's train for a line, from what is on sale this year and what its
    // track allows; it fills an 8-tile platform (64 m).
    std::vector<i32> era_consist(Kind k, u8 rail, i32 tiles = 0) const {
        const i32 year = w.cal.year;
        const auto id = [&](const char* name) { return content->find_vehicle(name); };
        const auto sale = [&](int v) { return v >= 0 && content->vehicles[static_cast<std::size_t>(v)].on_sale(year); };
        std::vector<i32> v;
        const i32 room = (tiles > 0 ? tiles : platform_tiles(rail)) * kTileMm; // what the platform takes
        const auto len_of = [&](int vi) { return content->vehicles[static_cast<std::size_t>(vi)].length_mm; };
        // A set: its two ends, and as many middle cars between them as the platform has room for.
        const auto set_of = [&](int head, int mid, int tail, int least_mids) {
            std::vector<i32> out;
            if (!sale(head) || !sale(tail) || (mid >= 0 && !sale(mid))) return out;
            i32 used = len_of(head) + len_of(tail);
            out.push_back(head);
            while (mid >= 0 && used + len_of(mid) <= room && out.size() < 9) {
                out.push_back(mid);
                used += len_of(mid);
            }
            if (used > room || static_cast<int>(out.size()) - 1 < least_mids) return std::vector<i32>();
            out.push_back(tail);
            return out;
        };
        if (k == Kind::Passengers && rail == kRailMaglev) {
            v = set_of(id("maglev_2045_lead_a"), id("maglev_2045_mid_a"), id("maglev_2045_lead_a_rear"), 0);
            if (!v.empty()) return v;
            const int car = id("maglev_car_a");
            if (sale(car))
                for (i32 used = 0; used + len_of(car) <= room; used += len_of(car)) v.push_back(car);
            return v;
        }
        if (k == Kind::Passengers && rail == kRailHighSpeed)
            for (const char* set : {"hst_2040_a", "hst_1995_a"}) { // the newest high-speed set on sale that fits, with a trailer at least
                const std::string n = set;
                v = set_of(id((n + "_power").c_str()), id((n + "_trailer").c_str()), id((n + "_power_rear").c_str()), 1);
                if (!v.empty()) return v;
            }
        // An engine: the fastest for passengers, the strongest for freight, of those on sale that run on this track.
        int loco = -1;
        for (std::size_t i = 0; i < content->vehicles.size(); ++i) {
            const VehicleType& vt = content->vehicles[i];
            if (vt.mode != kModeRail || vt.role != VehicleRole::Loco || vt.power_w <= 0 || vt.capacity > 0 || !vt.on_sale(year) || !rail_allows(rail, vt.needs) || vt.needs == kRailHighSpeed) continue;
            if (loco < 0) {
                loco = static_cast<int>(i);
                continue;
            }
            const VehicleType& b = content->vehicles[static_cast<std::size_t>(loco)];
            const bool better = k == Kind::Passengers ? (vt.max_speed_mm_s != b.max_speed_mm_s ? vt.max_speed_mm_s > b.max_speed_mm_s : vt.power_w > b.power_w)
                                                      : (vt.power_w != b.power_w ? vt.power_w > b.power_w : vt.max_speed_mm_s > b.max_speed_mm_s);
            if (better) loco = static_cast<int>(i);
        }
        if (loco < 0) return v;
        v.push_back(loco);
        i32 used = content->vehicles[static_cast<std::size_t>(loco)].length_mm;
        const std::string& ltender = content->vehicles[static_cast<std::size_t>(loco)].tender; // its own tender (docs/design/fleet.md 6.3)
        const int tender = ltender.empty() ? -1 : id(ltender.c_str());
        if (tender >= 0) {
            v.push_back(tender);
            used += content->vehicles[static_cast<std::size_t>(tender)].length_mm;
        }
        // The cars: the newest kind on sale that carries the cargo, then a brake (and mail) if there is one.
        const int cargo = k == Kind::Passengers ? content->passengers : content->find_cargo(kKindName[static_cast<int>(k)]);
        int car = -1;
        for (std::size_t i = 0; i < content->vehicles.size(); ++i) {
            const VehicleType& vt = content->vehicles[i];
            if (vt.mode != kModeRail || vt.role == VehicleRole::Loco || vt.cargo != cargo || vt.capacity <= 0 || !vt.on_sale(year) || !rail_allows(rail, vt.needs) || vt.needs == kRailHighSpeed) continue;
            if (vt.role == VehicleRole::Brake || vt.id.rfind("hst_", 0) == 0) continue; // not a high-speed set's trailer
            if (car < 0 || vt.year_from > content->vehicles[static_cast<std::size_t>(car)].year_from) car = static_cast<int>(i);
        }
        if (car < 0) {
            // No coaches any more: a passenger line under wires runs electric units, the newest on sale:
            // a cab car at each end and middle cars between, filling the platform.
            if (k != Kind::Passengers) return {};
            for (const char* set : {"emu_2040_a", "emu_2005_a", "emu_1970_a"}) {
                const std::string n = set;
                const int cab = id((n + "_cab").c_str());
                const int mid = id((n + "_mid").c_str());
                const int rear = id((n + "_cab_rear").c_str());
                if (!sale(cab) || !sale(mid) || !sale(rear) || !rail_allows(rail, content->vehicles[static_cast<std::size_t>(cab)].needs)) continue;
                const i32 car_len = content->vehicles[static_cast<std::size_t>(mid)].length_mm;
                const int mids = clamp_of<i32>(room / max_of(1, car_len) - 2, 0, 6);
                std::vector<i32> u{cab};
                for (int i = 0; i < mids; ++i) u.push_back(mid);
                u.push_back(rear);
                return u;
            }
            return {};
        }
        const int brake = k == Kind::Passengers ? id("coach_brake_a") : id("wagon_brake_a");
        const bool with_brake = sale(brake);
        if (with_brake) used += content->vehicles[static_cast<std::size_t>(brake)].length_mm;
        const i32 len = content->vehicles[static_cast<std::size_t>(car)].length_mm;
        const int n = clamp_of<i32>((room - used) / max_of(1, len), 1, 8);
        for (int i = 0; i < n; ++i) v.push_back(car);
        if (with_brake) v.push_back(brake);
        return v;
    }

    std::vector<i32> consist_for(Kind k, u8 rail = kRailPlain) const {
        if (g_until > 0) return era_consist(k, rail);
        std::vector<i32> v;
        v.push_back(content->find_vehicle("loco_tank_a"));
        const char* wagon = k == Kind::Passengers ? "coach_a" : (k == Kind::Coal ? "wagon_coal_a" : (k == Kind::Grain ? "wagon_grain_a" : "wagon_van_a"));
        const int n = k == Kind::Passengers ? 3 : 8; // three coaches and a brake coach, or eight wagons and a van, fill an 8-tile platform
        for (int i = 0; i < n; ++i) v.push_back(content->find_vehicle(wagon));
        v.push_back(content->find_vehicle(k == Kind::Passengers ? "coach_brake_a" : "wagon_brake_a"));
        return v;
    }

    i64 consist_price(Kind k, u8 rail = kRailPlain) const {
        i64 p = 0;
        for (const i32 v : consist_for(k, rail)) p += content->vehicles[static_cast<std::size_t>(v)].price;
        const TierRules* t = w.tier_rules();
        return t != nullptr ? p * t->build_permille / 1000 : p;
    }

    // Everything for one line: two stations, the track between, a depot, the line, one train.
    // A line between two places: several pairs of sites are tried (in a town of narrow streets
    // the best-placed station may have no way out), and the shortest line is built.
    bool build_line(const Project& pr) {
        std::vector<Site> tried_a;
        std::vector<Site> tried_b;
        bool any = false;
        Site best_a;
        Site best_b;
        std::size_t best_pieces = 0;
        const int attempts = pr.rail == kRailMaglev ? 10 : 6;
        for (int attempt = 0; attempt < attempts; ++attempt) {
            Site sa;
            Site sb;
            std::size_t pieces = 0;
            // A guideway's stations: as central as the line can still leave from (it turns only on
            // wide curves, never through towers): each failure looks further out.
            // The first tries as a player would: a station in the middle of the town over its streets (the
            // plaza's houses bought), the far one without a depot. Then as before: open ground.
            site_central = pr.rail == kRailMaglev && attempt < 4;
            site_min_d = pr.rail == kRailMaglev && attempt < 4 ? (attempt < 2 ? 0 : 15) : 0;
            const bool routed = line_attempt(pr, tried_a, tried_b, nullptr, nullptr, false, sa, sb, pieces);
            if (routed && (!any || pieces < best_pieces)) {
                any = true;
                best_a = sa;
                best_b = sb;
                best_pieces = pieces;
            }
            // Near enough the straight line: no need to look further.
            i32 ax = 0, ay = 0, bx = 0, by = 0;
            site_node(sa, ax, ay);
            site_node(sb, bx, by);
            // The best-placed pair that has a way out; a guideway tries each of its central pairs and
            // keeps the shortest (one tower in the way can double a line that turns only on wide curves).
            if (routed && (pr.rail != kRailMaglev || attempt >= 3)) break;
            if (routed) {
                if (attempt % 2 == 0) tried_b.push_back(sb);
                else tried_a.push_back(sa);
                continue;
            }
            if (pr.rail == kRailMaglev && any && attempt >= 3) break; // (past the central tries with one in hand)
            if (attempt % 2 == 0) tried_b.push_back(sb);
            else tried_a.push_back(sa);
        }
        site_min_d = 0;
        site_central = false;
        if (!any) return false;
        Site a;
        Site b;
        std::size_t pieces = 0;
        return line_attempt(pr, tried_a, tried_b, &best_a, &best_b, true, a, b, pieces);
    }

    static i32 reserve_for(const Project& pr) { return g_until > 0 && pr.kind == Kind::Passengers && pr.rail != kRailMaglev ? kReserveTiles : 0; }

    // A line from a site at each end, or (keep false) only whether one can be built and how long
    // it would be, everything built for it taken back again.
    bool line_attempt(const Project& pr, const std::vector<Site>& tried_a, const std::vector<Site>& tried_b, const Site* force_a, const Site* force_b, bool keep,
                      Site& out_a, Site& out_b, std::size_t& pieces) {
        Site sa;
        Site sb;
        const i32 held = reserve_for(pr); // track kept behind the platforms
        if (force_a != nullptr) sa = *force_a;
        else if (!find_site(w, pr.a, pr.b.cx, pr.b.cy, sa, tried_a, pr.rail, held, true, site_min_d, site_central)) {
            log.push_back("no site at " + pr.a.name);
            return false;
        }
        const u32 undo_before = w.undo_seq;
        i64 cost = 0;
        const SiteCommands ca = site_commands(sa, pr.rail, held);
        u32 st_a = kNoId;
        u32 depot = kNoId;
        bool ok = (!ca.has_guide || build(ca.guide, &cost, nullptr)) && build(ca.platform1, &cost, &st_a);
        Command p2 = ca.platform2;
        p2.a[5] = static_cast<i32>(st_a);
        ok = ok && (ca.single || build(p2, &cost, nullptr)) && build(ca.throat, &cost, nullptr) && (!ca.has_reserve || build(ca.reserve, &cost, nullptr)) &&
             build(ca.depot, &cost, &depot);
        if (ok && pr.rail == kRailMaglev) { // the ramp from the depot up to the back of the first platform
            ok = build(maglev_ramp(w, sa), &cost, nullptr);
            if (!ok) log.push_back("no ramp up to the guideway's station at " + pr.a.name + (log.empty() ? std::string() : " (" + log.back() + ")"));
        }
        Site sb_found;
        if (ok && force_b != nullptr) sb_found = *force_b;
        else if (ok && !find_site(w, pr.b, pr.a.cx, pr.a.cy, sb_found, tried_b, pr.rail, held, !site_central, site_min_d, site_central)) { // (central: its depot is at the first end)
            log.push_back("no site at " + pr.b.name);
            ok = false;
        }
        sb = sb_found;
        u32 st_b = kNoId;
        if (ok) {
            const SiteCommands cb = site_commands(sb, pr.rail, held);
            ok = (!cb.has_guide || build(cb.guide, &cost, nullptr)) && build(cb.platform1, &cost, &st_b);
            Command q2 = cb.platform2;
            q2.a[5] = static_cast<i32>(st_b);
            ok = ok && (cb.single || build(q2, &cost, nullptr)) && build(cb.throat, &cost, nullptr) && (!cb.has_reserve || build(cb.reserve, &cost, nullptr));
        }
        std::vector<PieceRef> laid_route;
        if (ok) {
            i32 ax = 0, ay = 0, bx = 0, by = 0;
            site_node(sa, ax, ay);
            site_node(sb, bx, by);
            std::vector<u32> forbidden;
            bool laid = false;
            for (int attempt = 0; attempt < 10 && !laid; ++attempt) {
                router.content = content.get();
                router.prepare(forbidden, pr.rail == kRailMaglev);
                std::vector<PieceRef> route;
                if (!router.route(ax, ay, heading_of_edge(sa.fwd), bx, by, heading_of_edge(opposite_edge(sb.fwd)), route)) {
                    for (const auto& [nx0, ny0] : {std::pair<i32, i32>{ax, ay}, std::pair<i32, i32>{bx, by}}) {
                        std::string pic;
                        const i32 cx0 = nx0 / 2;
                        const i32 cy0 = ny0 / 2;
                        for (i32 yy = cy0 + 4; yy >= cy0 - 4; --yy) {
                            pic += "\n      ";
                            for (i32 xx = cx0 - 6; xx <= cx0 + 6; ++xx)
                                pic += w.map.has_tile(xx, yy) ? "0#~=XBhH-"[router.tile_kind[w.map.tile_index(xx, yy)]] : ' ';
                        }
                        log.push_back("around node " + std::to_string(nx0) + "," + std::to_string(ny0) + ":" + pic);
                    }
                    log.push_back("routing found no way (attempt " + std::to_string(attempt) + ") from node " + std::to_string(ax) + "," + std::to_string(ay) + " h" +
                                  std::to_string(heading_of_edge(sa.fwd)) + " to " + std::to_string(bx) + "," + std::to_string(by) + " h" +
                                  std::to_string(heading_of_edge(opposite_edge(sb.fwd))) + ", " + std::to_string(router.last_expanded) + " states; big curves " + std::to_string(router.dbg[0]) + " tried, " + std::to_string(router.dbg[3]) + " out of the box, " + std::to_string(router.dbg[4]) + " blocked, " + std::to_string(router.dbg[5]) + " spans too long");
                    break;
                }
                tool::DragOptions opt;
                opt.rail = pr.rail;
                opt.elevated = pr.rail == kRailMaglev;
                const Command lay = tool::lay_route(w.map, *content, route, opt, pr.rail == kRailMaglev ? &router.curves : nullptr);
                const Plan plan = w.plan(lay);
                if (plan.ok()) {
                    laid = build(lay, &cost, nullptr);
                    laid_route = route;
                    break;
                }
                bool money = false;
                if (!plan.problems.empty()) {
                    const PlanProblem& f = plan.problems[0];
                    log.push_back("attempt " + std::to_string(attempt) + ": " + std::to_string(plan.problems.size()) + " problems, first " + err_text(f.code) + " at " +
                                  std::to_string(f.x) + "," + std::to_string(f.y) + ", route " + std::to_string(route.size()) + " pieces");
                }
                for (const PlanProblem& pr2 : plan.problems) {
                    if (pr2.code == Err::NotEnoughMoney) money = true;
                    if (pr2.x >= 0 && w.map.has_tile(pr2.x, pr2.y)) forbidden.push_back(w.map.tile_index(pr2.x, pr2.y));
                }
                if (money) break;
            }
            if (!laid) log.push_back("no way from " + pr.a.name + " to " + pr.b.name);
            ok = laid;
        }
        out_a = sa;
        out_b = sb;
        pieces = laid_route.size();
        if (!ok || !keep) { // take it all back
            while (w.undo_seq > undo_before && w.execute(cmd::undo()).ok()) {
            }
            return ok;
        }
        LineRec rec;
        rec.kind = pr.kind;
        rec.name = pr.a.name + " - " + pr.b.name;
        rec.construction = cost;
        rec.depot = depot;
        rec.st_a = st_a;
        rec.st_b = st_b;
        rec.opened_month = w.economy_month();
        rec.cargo = pr.kind == Kind::Passengers ? content->passengers : content->find_cargo(kKindName[static_cast<int>(pr.kind)]);
        rec.line = w.execute(cmd::create_line()).id;
        w.execute(cmd::set_name(2, rec.line, rec.name.c_str()));
        w.execute(cmd::line_add_stop(rec.line, st_a, 0, 0));
        w.execute(cmd::line_add_stop(rec.line, st_b, 0, 0));
        rec.rail = pr.rail;
        rec.sa = sa;
        rec.sb = sb;
        rec.tiles = platform_tiles(pr.rail);
        rec.reserve = reserve_for(pr);
        w.execute(cmd::line_set_consist(rec.line, consist_for(pr.kind, pr.rail)));
        rec.train_price = consist_price(pr.kind, pr.rail);
        rec.route = laid_route;
        lines.push_back(rec);
        buy_train(lines.back());
        SAY("  %s: line %s opened, construction %lld\n", date().c_str(), rec.name.c_str(), static_cast<long long>(cost));
        return true;
    }

    // A passing loop on the longest straight near the middle of the line, with a one-way
    // signal at the leaving end of each track: trains running out keep to the line, trains
    // running back take the loop. Two trains can then share the single track.
    bool build_loop(LineRec& l) {
        const std::vector<PieceRef>& r = l.route;
        const std::size_t n = r.size();
        if (n < 30) return false;
        struct Run {
            std::size_t first, len;
        };
        std::vector<Run> runs;
        for (std::size_t i = 6; i + 6 < n;) {
            std::size_t j = i;
            while (j + 6 < n && ref_heading(r[j]) == ref_heading(r[i])) ++j; // straight on, along an axis or a diagonal
            if (j - i >= 16) runs.push_back(Run{i, j - i}); // a train must fit between the turnouts
            i = j > i ? j : i + 1;
        }
        std::sort(runs.begin(), runs.end(), [&](const Run& a, const Run& b) {
            const i64 da = abs_of(static_cast<i64>(a.first + a.len / 2) - static_cast<i64>(n / 2));
            const i64 db = abs_of(static_cast<i64>(b.first + b.len / 2) - static_cast<i64>(n / 2));
            return da != db ? da < db : a.first < b.first;
        });
        for (const Run& run : runs) {
            const i64 mid = static_cast<i64>(run.first + run.len / 2);
            if (abs_of(mid - static_cast<i64>(n / 2)) > static_cast<i64>(n / 4)) break; // near the middle, or the trains still take turns
            const std::size_t len = min_of<std::size_t>(run.len, 22);
            const std::size_t a = run.first + (run.len - len) / 2 + 1; // the turnout tiles
            const std::size_t b = a + len - 3;
            const int h = static_cast<int>(ref_heading(r[a]));
            for (int variant = 0; variant < 4; ++variant) {
                const int toward = (variant & 1) != 0 ? -1 : 1;
                const std::size_t a2 = a + static_cast<std::size_t>(variant >> 1); // a diagonal run's nodes alternate: try both
                std::vector<PieceRef> loop;
                const Edge in = ref_entry_edge(r[a2]);
                i32 hx = 2 * w.map.tile_x(ref_tile(r[a2])) + kEdgeHx[in];
                i32 hy = 2 * w.map.tile_y(ref_tile(r[a2])) + kEdgeHy[in];
                bool ok = true;
                const auto step = [&](int heading) {
                    PieceRef pr2 = 0;
                    i32 nx = 0, ny = 0;
                    if (!ok || !piece_from(w.map, hx, hy, (heading + 8) % 8, pr2, nx, ny)) {
                        ok = false;
                        return;
                    }
                    loop.push_back(pr2);
                    hx = nx;
                    hy = ny;
                };
                step(h + toward);
                step(h + toward);
                for (std::size_t k = a2 + 1; k < b; ++k) step(h);
                step(h - toward);
                step(h - toward);
                if (!ok) continue;
                // It must come back onto the line: the last piece ends on a node of the line.
                bool back = false;
                std::size_t rejoin = 0;
                for (std::size_t k = b; k < min_of(n, b + 6) && !back; ++k) {
                    const Edge out = ref_exit_edge(r[k]);
                    back = 2 * w.map.tile_x(ref_tile(r[k])) + kEdgeHx[out] == hx && 2 * w.map.tile_y(ref_tile(r[k])) + kEdgeHy[out] == hy;
                    rejoin = k;
                }
                if (!back) continue;
                tool::DragOptions opt;
                opt.rail = l.rail;
                opt.elevated = l.rail == kRailMaglev;
                const Command lay = tool::lay_route(w.map, *content, loop, opt);
                if (!w.plan(lay).ok()) continue;
                const u32 undo_before = w.undo_seq;
                i64 cost = 0;
                bool built = build(lay, &cost, nullptr);
                // the signals: on the line before the far turnout, facing out; on the loop after the near one, facing back
                const PieceRef main_sig = r[rejoin - 2];
                const PieceRef loop_sig = loop[2];
                const auto signal = [&](PieceRef at, u32 dir) {
                    const u32 ti = ref_tile(at);
                    return cmd::place_signal(w.map.tile_x(ti), w.map.tile_y(ti), kLayerSurface, ref_piece(at), static_cast<int>(1u << dir));
                };
                built = built && build(signal(main_sig, ref_dir(main_sig)), &cost, nullptr) && build(signal(loop_sig, ref_dir(loop_sig) ^ 1u), &cost, nullptr);
                if (!built) {
                    while (w.undo_seq > undo_before && w.execute(cmd::undo()).ok()) {
                    }
                    continue;
                }
                l.construction += cost;
                l.loop = true;
                SAY("  %s: passing loop on %s, pieces %zu to %zu of %zu, %lld\n", date().c_str(), l.name.c_str(), a, b, n, static_cast<long long>(cost));
                return true;
            }
        }
        return false;
    }

    bool buy_train(LineRec& l) {
        const CmdResult r = w.execute(cmd::buy_train(l.line, l.depot));
        if (!r.ok()) return false;
        l.trains_bought += r.cost;
        ++l.trains;
        if (const Line* line = w.lines.get(l.line); line != nullptr && !line->consist.empty()) bought(content->vehicles[line->consist[0]].id);
        return true;
    }

    // Every tile layer of a line's track (its stations, throats, loop, depot): from its first
    // station along every piece joined to it.
    std::vector<RailItem> line_track(const LineRec& l, u8 kind) const {
        std::vector<RailItem> out;
        const Station* st = w.stations.get(l.st_a);
        if (st == nullptr) return out;
        std::vector<PieceRef> todo;
        std::vector<u64> seen;
        for (const u32 ti : st->tiles)
            for (int p = 0; p < kPieceCount; ++p)
                if ((w.map.tile_at(ti).track & (1u << p)) != 0) todo.push_back(make_ref(ti, kLayerSurface, static_cast<Piece>(p), 0));
        std::vector<std::pair<u32, u8>> tiles;
        while (!todo.empty()) {
            const PieceRef r = todo.back();
            todo.pop_back();
            const u64 key = static_cast<u64>(r) & ~1ull; // both directions alike
            if (std::find(seen.begin(), seen.end(), key) != seen.end()) continue;
            seen.push_back(key);
            tiles.push_back({ref_tile(r), static_cast<u8>(ref_layer(r))});
            for (const u32 dir : {0u, 1u}) {
                RefList next;
                successors(w.map, make_ref(ref_tile(r), ref_layer(r), ref_piece(r), dir), next);
                for (int i = 0; i < next.n; ++i) todo.push_back(next.v[i]);
            }
        }
        std::sort(tiles.begin(), tiles.end());
        tiles.erase(std::unique(tiles.begin(), tiles.end()), tiles.end());
        for (const auto& [ti, layer] : tiles) out.push_back(RailItem{w.map.tile_x(ti), w.map.tile_y(ti), layer, kind});
        if (const Depot* d = w.depots.get(l.depot); d != nullptr) out.push_back(RailItem{w.map.tile_x(d->tile), w.map.tile_y(d->tile), kLayerSurface, kind});
        return out;
    }

    // Upgrades a line's track; false when it cannot (yet), or there is not the money.
    bool upgrade(LineRec& l, u8 kind, const char* what) {
        const Command c = cmd::set_rail(line_track(l, kind));
        const Plan pl = w.plan(c);
        if (!pl.ok() || w.companies[0].money < pl.cost + reserve) return false;
        if (!w.execute(c).ok()) return false;
        l.rail = kind;
        char buf[160];
        std::snprintf(buf, sizeof(buf), "%s %s (%lld)", l.name.c_str(), what, static_cast<long long>(pl.cost));
        dec_done.push_back(buf);
        SAY("  %d: %s\n", w.cal.year, buf);
        return true;
    }

    // The decades game, every 300 ticks: the era's trains, old ones renewed, track wired and made
    // fast, a maglev line when there can be one.
    void decades_tick() {
        Company& co = w.companies[0];
        const i32 year = w.cal.year;
        // A station whose trains would carry more on longer platforms grows onto the track kept behind them.
        const auto seats = [&](const std::vector<i32>& vs) {
            i64 n = 0;
            for (const i32 v : vs) n += content->vehicles[static_cast<std::size_t>(v)].capacity;
            return n;
        };
        for (LineRec& l : lines) {
            if (l.reserve <= 0 || seats(era_consist(l.kind, l.rail, l.tiles + l.reserve)) <= seats(era_consist(l.kind, l.rail, l.tiles))) continue;
            i64 cost = 0;
            const u32 undo_before = w.undo_seq;
            bool ok = true;
            for (const auto& [site, st] : {std::pair<const Site*, u32>{&l.sa, l.st_a}, std::pair<const Site*, u32>{&l.sb, l.st_b}})
                for (int row = 0; row < 2 && ok; ++row) ok = build(lengthen_platform(*site, l.tiles, l.reserve, row, st), &cost, nullptr);
            if (!ok) { // not now: take back what went up
                while (w.undo_seq > undo_before && w.execute(cmd::undo()).ok()) {
                }
                continue;
            }
            l.construction += cost;
            l.tiles += l.reserve;
            l.reserve = 0;
            dec_done.push_back(l.name + " platforms to " + std::to_string(l.tiles) + " tiles (" + std::to_string(cost) + ")");
            SAY("  %d: %s: platforms lengthened to %d tiles (%lld)\n", year, l.name.c_str(), l.tiles, static_cast<long long>(cost));
        }
        // Each line's train follows the era.
        for (LineRec& l : lines) {
            const std::vector<i32> want = era_consist(l.kind, l.rail, l.tiles);
            Line* line = w.lines.get(l.line);
            if (line == nullptr || want.empty()) continue;
            std::vector<u16> now(want.begin(), want.end());
            if (line->consist != now) {
                w.execute(cmd::line_set_consist(l.line, want));
                i64 price = 0;
                for (const i32 v : want) price += content->vehicles[static_cast<std::size_t>(v)].price;
                const TierRules* t = w.tier_rules();
                l.train_price = t != nullptr ? price * t->build_permille / 1000 : price;
            }
        }
        // One old train renewed at a time: past its life, or of an earlier era's make after 15 years.
        for (LineRec& l : lines) {
            const Line* line = w.lines.get(l.line);
            if (line == nullptr || line->consist.empty() || co.money < l.train_price + reserve) continue;
            for (u32 ti = 0; ti < w.trains.slot_count(); ++ti) {
                if (!w.trains.alive_at(ti) || w.trains.at(ti).line != l.line) continue;
                const Train& t = w.trains.at(ti);
                // Its engines and the line's: the makes of its powered vehicles (in any order: a set that
                // reversed has its rear power car in front).
                const auto engines_of = [&](const std::vector<u16>& vs) {
                    std::vector<u16> e;
                    for (const u16 v : vs)
                        if (content->vehicles[v].power_w > 0) e.push_back(v);
                    std::sort(e.begin(), e.end());
                    e.erase(std::unique(e.begin(), e.end()), e.end());
                    return e;
                };
                const std::vector<u16> mine = engines_of(t.vehicles);
                if (mine.empty()) continue;
                const VehicleType& eng = content->vehicles[mine[0]];
                const i32 age = year - t.built_year;
                if (!(age >= eng.life_years || (mine != engines_of(line->consist) && age >= 15))) continue;
                const u32 old = w.trains.id_at(ti);
                if (!buy_train(l)) break; // not to be had (its make no longer sold): the next line
                w.execute(cmd::recall(old));
                if (w.execute(cmd::sell_train(old)).ok()) --l.trains;
                SAY("  %d: %s renewed (a %s of %d years)\n", year, l.name.c_str(), eng.id.c_str(), age);
                return;
            }
        }
        // Wires, when an electric engine beats the line's best on plain track.
        const auto best_speed = [&](u8 rail) {
            i32 v = 0;
            for (const VehicleType& vt : content->vehicles)
                if (vt.mode == kModeRail && vt.role == VehicleRole::Loco && vt.power_w > 0 && vt.capacity == 0 && vt.on_sale(year) && rail_allows(rail, vt.needs) && vt.needs != kRailHighSpeed)
                    v = max_of(v, static_cast<i32>(vt.power_w / 1000));
            return v;
        };
        if (year >= content->available_from("track_electric") && best_speed(kRailElectric) > best_speed(kRailPlain))
            for (LineRec& l : lines)
                if (l.rail == kRailPlain && upgrade(l, kRailElectric, "wired")) return;
        // The busy game: one passenger line under wires as soon as an electric unit is on sale (a suburban line).
        if (g_busy > 0 && year >= content->available_from("track_electric")) {
            bool unit = false, wired = false;
            for (const VehicleType& vt : content->vehicles)
                unit = unit || (vt.mode == kModeRail && vt.needs == kRailElectric && vt.capacity > 0 && vt.on_sale(year));
            for (const LineRec& l : lines) wired = wired || l.rail != kRailPlain;
            if (unit && !wired)
                for (LineRec& l : lines)
                    if (l.kind == Kind::Passengers && l.rail == kRailPlain && upgrade(l, kRailElectric, "wired for the suburban units")) return;
        }
        // High speed for the busiest passenger line, once its trains are on sale.
        const int hst = content->find_vehicle("hst_1995_a_power");
        if (hst >= 0 && content->vehicles[static_cast<std::size_t>(hst)].on_sale(year) && year >= content->available_from("track_highspeed")) {
            LineRec* best = nullptr;
            bool have = false;
            for (LineRec& l : lines) {
                have = have || l.rail == kRailHighSpeed;
                if (l.kind == Kind::Passengers && l.rail != kRailMaglev && (best == nullptr || l.income > best->income)) best = &l;
            }
            if (!have && best != nullptr && upgrade(*best, kRailHighSpeed, "made high-speed")) return;
        }
        // A maglev line between the two biggest towns, once guideways and their trains can be had.
        const int mag = content->find_vehicle("maglev_car_a");
        const int swift = content->find_vehicle("maglev_2045_lead_a");
        const bool mag_sale = (mag >= 0 && content->vehicles[static_cast<std::size_t>(mag)].on_sale(year)) || (swift >= 0 && content->vehicles[static_cast<std::size_t>(swift)].on_sale(year));
        if (!maglev_tried && mag_sale && year >= content->available_from("track_maglev") && year >= maglev_retry_year) {
            std::vector<u32> towns;
            for (u32 i = 0; i < w.towns.slot_count(); ++i)
                if (w.towns.alive_at(i)) towns.push_back(i);
            std::sort(towns.begin(), towns.end(), [&](u32 a, u32 b) { return w.towns.at(a).population > w.towns.at(b).population; });
            if (towns.size() < 2) return;
            // The pair with the best expected return among the five biggest towns at least kMaglevApartTiles
            // (1.2 km) apart (a maglev is for distance; a near town has its railway): a year's fares grow with
            // the people at both ends, the guideway's price with the distance, so people x people / distance
            // (core 2's measurement, 2026-11-15: the biggest town's far pair did not pay back by 2050).
            // None so far apart: the two biggest.
            constexpr i32 kMaglevApartTiles = 150;
            std::size_t near_i = 0, far = 1;
            i64 best_score = -1;
            const std::size_t top = min_of<std::size_t>(towns.size(), 5);
            for (std::size_t i = 0; i < top; ++i)
                for (std::size_t j = i + 1; j < top; ++j) {
                    const Town& ti = w.towns.at(towns[i]);
                    const Town& tj = w.towns.at(towns[j]);
                    const i32 d = max_of(abs_of(ti.cx - tj.cx), abs_of(ti.cy - tj.cy));
                    if (d < kMaglevApartTiles) continue;
                    const i64 score = static_cast<i64>(ti.population) * static_cast<i64>(tj.population) / d;
                    if (score > best_score) {
                        best_score = score;
                        near_i = i;
                        far = j;
                    }
                }
            Project pr{Kind::Passengers, town_place(w, towns[near_i]), town_place(w, towns[far]), {}, kRailMaglev};
            if (co.money < estimate(pr) + reserve) return;
            const std::size_t before = lines.size();
            if (build_line(pr)) {
                maglev_tried = true;
                dec_done.push_back("maglev " + lines.back().name);
                SAY("  %d: maglev line %s opened\n", year, lines.back().name.c_str());
                { // what it is like: its length against the straight distance, its stations, curves, what it passes over
                    const LineRec& l = lines.back();
                    const auto dist = [](i32 dx, i32 dy) { return static_cast<i32>(isqrt64(static_cast<i64>(dx) * dx + static_cast<i64>(dy) * dy)); };
                    const Map& m = w.map;
                    i64 len_mm = 0;
                    int over_houses = 0, along_track = 0, over_roads = 0, pylons = 0, tallest = 0;
                    std::vector<u32> seen;
                    for (const PieceRef r : l.route) {
                        len_mm += ref_base_len(r);
                        const u32 ti = ref_tile(r);
                        if (std::find(seen.begin(), seen.end(), ti) != seen.end()) continue;
                        seen.push_back(ti);
                        const Tile& t = m.tile_at(ti);
                        if ((t.flags & kTilePylon) != 0) {
                            ++pylons;
                            tallest = max_of(tallest, t.guide_level - m.tile_low(m.tile_x(ti), m.tile_y(ti)));
                        }
                        if ((t.flags & (kTileBlocked | kTilePylon)) == kTileBlocked) ++over_houses;
                        if (t.track != 0) ++along_track;
                        if (t.road != 0) ++over_roads;
                    }
                    std::string radii;
                    for (const TrackCurve& cv : m.curves)
                        if (cv.layer == kLayerGuide) radii += (radii.empty() ? "" : " ") + std::to_string(cv.radius_mm / 1000);
                    const i32 straight = dist(l.sa.ox - l.sb.ox, l.sa.oy - l.sb.oy);
                    SAY("    %zu pieces (%lld m) over %d tiles straight (%d.%d x); stations %d and %d tiles from the centres; curves %s m;\n"
                        "    over %d tiles of buildings, %d of roads, %d of track; %d pylons, the tallest %d m\n",
                        l.route.size(), static_cast<long long>(len_mm / 1000), straight, straight > 0 ? static_cast<int>(l.route.size() / static_cast<std::size_t>(straight)) : 0,
                        straight > 0 ? static_cast<int>((l.route.size() * 10 / static_cast<std::size_t>(straight)) % 10) : 0, dist(l.sa.ox - pr.a.cx, l.sa.oy - pr.a.cy),
                        dist(l.sb.ox - pr.b.cx, l.sb.oy - pr.b.cy), radii.c_str(), over_houses, over_roads, along_track, pylons, tallest);
                }
            } else {
                maglev_retry_year = year + 5;
                dec_done.push_back("no maglev line yet (" + (log.empty() ? std::string("?") : log.back()) + ")");
            }
            (void)before;
        }
    }

    std::string date() const {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "year %u.%02u", w.economy_month() / 12 + 1, w.economy_month() % 12 + 1);
        return buf;
    }

    // The estimated price of the next project: about 130 m of line per tile of distance (a guess
    // a beginner would make from the price list) plus two stations and a train.
    i64 estimate(const Project& pr) const {
        const i64 tiles = max_of(abs_of(pr.a.cx - pr.b.cx), abs_of(pr.a.cy - pr.b.cy)) * 11 / 10;
        const i64 base = tiles * 260 + 2 * 9000 + 1500;
        const TierRules* t = w.tier_rules();
        return (t != nullptr ? base * t->build_permille / 1000 : base) * (pr.rail == kRailMaglev ? 4 : 1) + consist_price(pr.kind, pr.rail);
    }

    // ---- Road lines -------------------------------------------------------------------
    // The newest road vehicle on sale for a cargo, or -1.
    int road_vehicle_for(int cargo) const {
        int best = -1;
        for (std::size_t i = 0; i < content->vehicles.size(); ++i) {
            const VehicleType& vt = content->vehicles[i];
            if (vt.mode != kModeRoad || vt.cargo != cargo || vt.capacity <= 0 || !vt.on_sale(w.cal.year)) continue;
            if (best < 0 || vt.year_from > content->vehicles[static_cast<std::size_t>(best)].year_from) best = static_cast<int>(i);
        }
        return best;
    }
    // A stop on a straight road within `reach` tiles of the rectangle (x0..x1, y0..y1), nearest first,
    // that takes `cargo` when `must_take` (a town's end). Its station id, or kNoId.
    // `join`: the stop joins a station of the company's within 4 tiles (a lorry stop beside a works'
    // railway station: one pile, both modes load from it), else it is a station of its own.
    u32 road_stop_near(i32 x0, i32 y0, i32 x1, i32 y1, i32 reach, i32 kind, int cargo, bool must_take, i64& cost, bool join = false) {
        const Map& m = w.map;
        struct Cand {
            i32 d, x, y;
        };
        std::vector<Cand> cands;
        for (i32 y = y0 - reach; y <= y1 + reach; ++y)
            for (i32 x = x0 - reach; x <= x1 + reach; ++x) {
                if (!m.has_tile(x, y)) continue;
                const Tile& t = m.tile(x, y);
                const u8 e = road_edges(t.road);
                if (t.road == 0 || (e != 5 && e != 10) || t.station != 0 || t.track != 0) continue;
                const i32 d = max_of(max_of(x0 - x, x - x1), max_of(y0 - y, y - y1));
                cands.push_back(Cand{max_of(0, d), x, y});
            }
        std::sort(cands.begin(), cands.end(), [](const Cand& a, const Cand& b) { return a.d != b.d ? a.d < b.d : (a.y != b.y ? a.y < b.y : a.x < b.x); });
        for (std::size_t k = 0; k < cands.size() && k < 60; ++k) {
            const u8 e = road_edges(m.tile(cands[k].x, cands[k].y).road);
            const u32 undo_before = w.undo_seq;
            u32 st = kNoId;
            i64 c = 0;
            if (!build(cmd::build_road_stop(cands[k].x, cands[k].y, kind, e == 5 ? 0 : 1, join ? -1 : -2), &c, &st)) continue;
            const Station* s = w.stations.get(st);
            if (!must_take || (s != nullptr && cargo >= 0 && s->cargo[cargo].accepted)) {
                cost += c;
                return st;
            }
            while (w.undo_seq > undo_before && w.execute(cmd::undo()).ok()) {
            }
        }
        return kNoId;
    }
    // A road depot by a road within 6 tiles of (cx, cy), its door onto it.
    u32 road_depot_near(i32 cx, i32 cy, i64& cost) {
        const Map& m = w.map;
        for (i32 r = 1; r <= 6; ++r)
            for (i32 y = cy - r; y <= cy + r; ++y)
                for (i32 x = cx - r; x <= cx + r; ++x) {
                    if (max_of(abs_of(x - cx), abs_of(y - cy)) != r || !m.has_tile(x, y)) continue;
                    const Tile& t = m.tile(x, y);
                    if (t.road != 0 || t.track != 0 || t.station != 0 || (t.flags & kTileBlocked) != 0) continue;
                    for (int e = 0; e < 4; ++e) {
                        const i32 nx = x + kEdgeDx[e];
                        const i32 ny = y + kEdgeDy[e];
                        if (!m.has_tile(nx, ny) || m.tile(nx, ny).road == 0) continue;
                        u32 dep = kNoId;
                        if (build(cmd::build_road_depot(x, y, e), &cost, &dep)) return dep;
                    }
                }
        return kNoId;
    }
    // A road from an industry's yard to one of the six nearest road tiles within 60 tiles (an L
    // of street, either way round), the first that can be built.
    bool road_to(const Place& p, i64& cost) {
        const Industry* ind = w.industries.get(p.industry);
        if (ind == nullptr) return false;
        const IndustryType& it = content->industries[ind->type];
        const Map& m = w.map;
        struct Cand {
            i32 d, x, y;
        };
        std::vector<Cand> cands;
        for (i32 y = p.cy - 60; y <= p.cy + 60; ++y)
            for (i32 x = p.cx - 60; x <= p.cx + 60; ++x)
                if (m.has_tile(x, y) && m.tile(x, y).road != 0 && m.tile(x, y).track == 0) cands.push_back(Cand{abs_of(x - p.cx) + abs_of(y - p.cy), x, y});
        std::sort(cands.begin(), cands.end(), [](const Cand& a, const Cand& b) { return a.d != b.d ? a.d < b.d : (a.y != b.y ? a.y < b.y : a.x < b.x); });
        for (std::size_t c = 0; c < cands.size() && c < 6; ++c) {
            const i32 bx = cands[c].x;
            const i32 by = cands[c].y;
            // From the yard's side facing that road.
            const i32 ax = bx < ind->x ? ind->x - 1 : (bx >= ind->x + it.fp_w ? ind->x + it.fp_w : bx);
            const i32 ay = ax == bx ? (by < ind->y ? ind->y - 1 : ind->y + it.fp_h) : clamp_of(by, ind->y, ind->y + it.fp_h - 1);
            for (int late = 0; late < 2; ++late) {
                tool::RoadDragOptions o;
                o.bend_late = late != 0;
                if (build(tool::drag_road(m, ax, ay, bx, by, o), &cost, nullptr)) return true;
            }
        }
        return false;
    }
    // Everything for one road line: a stop at each end (a road to an industry if it has none), a
    // depot, the line and its vehicles. Taken back whole if any part fails.
    bool build_road_line(const RoadProject& pr) {
        const int cargo = pr.kind == Kind::Passengers ? content->passengers : content->find_cargo(kKindName[static_cast<int>(pr.kind)]);
        const int vtype = road_vehicle_for(cargo);
        if (cargo < 0 || vtype < 0) return false;
        const i32 kind = pr.kind == Kind::Passengers ? kPartBusStop : kPartLorryStop;
        const u32 undo_before = w.undo_seq;
        i64 cost = 0;
        const auto rect = [&](const Place& p, i32& x0, i32& y0, i32& x1, i32& y1) {
            if (const Industry* ind = w.industries.get(p.industry); ind != nullptr) {
                const IndustryType& it = content->industries[ind->type];
                x0 = ind->x;
                y0 = ind->y;
                x1 = ind->x + it.fp_w - 1;
                y1 = ind->y + it.fp_h - 1;
            } else {
                x0 = x1 = p.cx;
                y0 = y1 = p.cy;
            }
        };
        const auto end_stop = [&](const Place& p, bool take) {
            i32 x0, y0, x1, y1;
            rect(p, x0, y0, x1, y1);
            const i32 reach = p.industry != kNoId ? 7 : 8; // (a stop's catchment: 8)
            const bool join = p.industry != kNoId; // at a works: one station with its railway, if it has one
            u32 st = road_stop_near(x0, y0, x1, y1, reach, kind, cargo, take, cost, join);
            if (st == kNoId && p.industry != kNoId && road_to(p, cost)) st = road_stop_near(x0, y0, x1, y1, reach, kind, cargo, take, cost, join);
            return st;
        };
        const u32 sa = end_stop(pr.a, false);
        const u32 sb = sa != kNoId ? end_stop(pr.b, pr.kind != Kind::Passengers) : kNoId;
        u32 depot = kNoId;
        if (sb != kNoId) {
            const Station* s = w.stations.get(sa);
            depot = s != nullptr ? road_depot_near(w.map.tile_x(s->ref_tile), w.map.tile_y(s->ref_tile), cost) : kNoId;
        }
        u32 line = kNoId;
        bool ok = depot != kNoId;
        if (ok) {
            line = w.execute(cmd::create_line()).id;
            ok = w.execute(cmd::line_add_stop(line, sa, 0, 0)).ok() && w.execute(cmd::line_add_stop(line, sb, 0, 0)).ok() &&
                 w.execute(cmd::line_set_consist(line, {vtype})).ok();
        }
        const int n = pr.kind == Kind::Passengers ? 2 : 3;
        i64 bought = 0;
        for (int k = 0; ok && k < n; ++k) {
            i64 c = 0;
            ok = build(cmd::buy_road_vehicle(line, depot), &c, nullptr);
            bought += c;
        }
        if (!ok) {
            while (w.undo_seq > undo_before && w.execute(cmd::undo()).ok()) {
            }
            if (line != kNoId) w.execute(cmd::delete_line(line));
            return false;
        }
        LineRec rec;
        rec.kind = pr.kind;
        rec.name = pr.a.name + " - " + pr.b.name + " (road)";
        rec.construction = cost;
        rec.trains_bought = bought;
        rec.trains = n;
        rec.depot = depot;
        rec.st_a = sa;
        rec.st_b = sb;
        rec.line = line;
        rec.cargo = cargo;
        rec.opened_month = w.economy_month();
        w.execute(cmd::set_name(2, line, rec.name.c_str()));
        road_lines.push_back(rec);
        SAY("  %s: road line %s opened (%d %s), construction %lld\n", date().c_str(), rec.name.c_str(), n, content->vehicles[static_cast<std::size_t>(vtype)].id.c_str(), static_cast<long long>(cost));
        return true;
    }

    // ---- Air lines ------------------------------------------------------------------------
    // An airfield by a town: a site 12 to 70 tiles from its centre whose noise reaches no house, with
    // the most houses in reach; the cheapest layout on sale whose runway the era's aircraft use.
    u32 airport_near(const Town& t, i32 layout, i64& cost) {
        struct Cand {
            i32 score, x, y, rot;
        };
        std::vector<Cand> cands;
        const Map& m = w.map;
        for (i32 r = 12; r <= 70; r += 4)
            for (i32 k = 0; k < 16; ++k) {
                const i32 x = t.cx + (k < 4 ? -r + 2 * r * k / 4 : (k < 8 ? r : (k < 12 ? r - 2 * r * (k - 8) / 4 : -r)));
                const i32 y = t.cy + (k < 4 ? -r : (k < 8 ? -r + 2 * r * (k - 4) / 4 : (k < 12 ? r : r - 2 * r * (k - 12) / 4)));
                for (i32 rot = 0; rot < 2; ++rot) {
                    if (!m.has_tile(x, y)) continue;
                    const Plan p = w.plan(cmd::build_airport(x, y, rot, layout, -2));
                    if (!p.ok() || p.info[2] != 0) continue; // (no house under its noise)
                    cands.push_back(Cand{static_cast<i32>(p.info[0]) * 10 - r, x, y, rot});
                }
                if (cands.size() >= 12) break;
            }
        if (cands.empty()) return kNoId;
        std::sort(cands.begin(), cands.end(), [](const Cand& a, const Cand& b) { return a.score != b.score ? a.score > b.score : (a.y != b.y ? a.y < b.y : a.x < b.x); });
        u32 st = kNoId;
        if (!build(cmd::build_airport(cands[0].x, cands[0].y, cands[0].rot, layout, -2), &cost, &st)) return kNoId;
        return st;
    }
    bool open_air_line() {
        std::vector<u32> towns;
        for (u32 i = 0; i < w.towns.slot_count(); ++i)
            if (w.towns.alive_at(i)) towns.push_back(i);
        std::sort(towns.begin(), towns.end(), [&](u32 a, u32 b) { return w.towns.at(a).population > w.towns.at(b).population; });
        if (g_busy > 0) // the busy game: each air line between towns no other serves
            towns.erase(std::remove_if(towns.begin(), towns.end(), [&](u32 t) { return std::find(air_towns.begin(), air_towns.end(), t) != air_towns.end(); }), towns.end());
        if (towns.size() > 5) towns.resize(5);
        u32 ta = kNoId, tb = kNoId;
        i32 far = 0;
        for (std::size_t i = 0; i < towns.size(); ++i)
            for (std::size_t j = i + 1; j < towns.size(); ++j) {
                const i32 d = max_of(abs_of(w.towns.at(towns[i]).cx - w.towns.at(towns[j]).cx), abs_of(w.towns.at(towns[i]).cy - w.towns.at(towns[j]).cy));
                if (d > far) {
                    far = d;
                    ta = towns[i];
                    tb = towns[j];
                }
            }
        if (ta == kNoId || far < 150) return false; // a hop of 1.2 km at least: shorter is the railway's
        // The aircraft: the newest on sale.
        i32 plane = -1;
        for (std::size_t i = 0; i < content->vehicles.size(); ++i) {
            const VehicleType& vt = content->vehicles[i];
            if (vt.mode != kModeAir || !vt.on_sale(w.cal.year)) continue;
            if (plane < 0 || vt.year_from > content->vehicles[static_cast<std::size_t>(plane)].year_from) plane = static_cast<i32>(i);
        }
        if (plane < 0) return false;
        // The layouts on sale, cheapest first: the first whose runway takes the aircraft.
        std::vector<i32> layouts;
        for (std::size_t i = 0; i < content->airports.size(); ++i)
            if (content->airports[i].year_from <= w.cal.year) layouts.push_back(static_cast<i32>(i));
        std::sort(layouts.begin(), layouts.end(), [&](i32 a, i32 b) { return content->airports[static_cast<std::size_t>(a)].price < content->airports[static_cast<std::size_t>(b)].price; });
        for (const i32 layout : layouts) {
            const u32 undo_before = w.undo_seq;
            i64 cost = 0;
            const u32 sa = airport_near(w.towns.at(ta), layout, cost);
            const u32 sb = sa != kNoId ? airport_near(w.towns.at(tb), layout, cost) : kNoId;
            u32 line = kNoId;
            bool ok = sb != kNoId;
            if (ok) {
                line = w.execute(cmd::create_line()).id;
                ok = w.execute(cmd::line_add_stop(line, sa, 0, 0)).ok() && w.execute(cmd::line_add_stop(line, sb, 0, 0)).ok() &&
                     w.execute(cmd::line_set_consist(line, {plane})).ok();
            }
            i64 bought = 0;
            for (int k = 0; ok && k < 2; ++k) ok = build(cmd::buy_aircraft(line, k == 0 ? sa : sb), &bought, nullptr);
            if (!ok) {
                while (w.undo_seq > undo_before && w.execute(cmd::undo()).ok()) {
                }
                if (line != kNoId) w.execute(cmd::delete_line(line));
                continue;
            }
            LineRec rec;
            rec.kind = Kind::Passengers;
            rec.cargo = content->passengers;
            rec.line = line;
            rec.st_a = sa;
            rec.st_b = sb;
            rec.construction = cost;
            rec.trains_bought = bought;
            rec.trains = 2;
            rec.opened_month = w.economy_month();
            rec.name = w.towns.at(ta).name + " - " + w.towns.at(tb).name + " (air, " + content->airports[static_cast<std::size_t>(layout)].id + ", " +
                       content->vehicles[static_cast<std::size_t>(plane)].id + ")";
            w.execute(cmd::set_name(2, line, rec.name.c_str()));
            air_lines.push_back(rec);
            air_towns.push_back(ta);
            air_towns.push_back(tb);
            SAY("  %s: air line %s opened, %d tiles, cost %lld\n", date().c_str(), rec.name.c_str(), far, static_cast<long long>(cost + bought));
            return true;
        }
        return false;
    }

    void monthly() {
        Company& co = w.companies[0];
        for (std::vector<LineRec>* list : {&road_lines, &ship_lines, &air_lines}) // road, ship and air lines: their books
            for (LineRec& l : *list) {
                const Line* line = w.lines.get(l.line);
                if (line == nullptr) continue;
                l.income += line->last_month.income;
                l.running += line->last_month.cost;
                l.year_income += line->last_month.income;
                l.year_running += line->last_month.cost;
                (list == &road_lines ? dec_road_income : (list == &ship_lines ? dec_ship_income : dec_air_income)) += line->last_month.income;
                if (l.paid_back_month < 0 && l.income - l.running >= l.construction + l.trains_bought)
                    l.paid_back_month = static_cast<i32>(w.economy_month() - l.opened_month);
            }
        // An air line between the biggest towns far apart, once aircraft are on sale (tried every 5 years).
        if (g_until > 0 && air_lines.size() < (g_busy > 0 ? 3u : 1u) && w.cal.year >= 1925 && w.cal.year >= air_retry_year && co.money >= 80000 + reserve && (g_busy > 0 || w.economy_month() % 12 == 8)) {
            if (!open_air_line()) air_retry_year = w.cal.year + (g_busy > 0 ? 1 : 5);
            else return;
        }
        // Ships renewed: one past its life replaced by the era's best for its water and sent to the yard,
        // sold when it is in.
        for (std::size_t k = 0; k < ships_to_sell.size();) {
            const Ship* s = w.ships.get(ships_to_sell[k]);
            if (s == nullptr) { ships_to_sell.erase(ships_to_sell.begin() + static_cast<std::ptrdiff_t>(k)); continue; }
            if (s->state == ShipState::InDepot && w.execute(cmd::sell_ship(ships_to_sell[k])).ok()) { ships_to_sell.erase(ships_to_sell.begin() + static_cast<std::ptrdiff_t>(k)); continue; }
            ++k;
        }
        for (LineRec& l : ship_lines) {
            for (u32 si = 0; si < w.ships.slot_count(); ++si) {
                if (!w.ships.alive_at(si) || w.ships.at(si).line != l.line || w.ships.at(si).vehicles.empty()) continue;
                const u32 old = w.ships.id_at(si);
                if (std::find(ships_to_sell.begin(), ships_to_sell.end(), old) != ships_to_sell.end()) continue;
                const Ship& s = w.ships.at(si);
                const VehicleType& vt = content->vehicles[s.vehicles[0]];
                const i32 age = w.cal.year - s.built_year;
                if (age < vt.life_years) continue;
                const i32 nv = water_pilot::ship_for(*content, l.cargo, w.cal.year, vt.waters);
                if (nv < 0 || co.money < content->vehicles[static_cast<std::size_t>(nv)].price + reserve) continue;
                w.execute(cmd::line_set_consist(l.line, {nv}));
                if (!w.execute(cmd::buy_ship(l.line, l.depot)).ok()) continue;
                w.execute(cmd::ship_to_depot(old, static_cast<i32>(l.depot)));
                ships_to_sell.push_back(old);
                SAY("  %d: %s renewed (a %s of %d years, now a %s)\n", w.cal.year, l.name.c_str(), vt.id.c_str(), age, content->vehicles[static_cast<std::size_t>(nv)].id.c_str());
                return;
            }
        }
        // A ship line once a year until there is one, where a maker and a taker share water.
        if (g_until > 0 && ship_lines.size() < (g_busy > 0 ? 3u : 1u) && w.cal.year >= (g_busy > 0 ? 1895 : 1910) && co.money >= 20000 + reserve && w.economy_month() % 12 == (g_busy > 0 ? (5 + 4 * static_cast<u32>(ship_lines.size())) % 12 : 5u)) {
            water_pilot::ShipLine sl;
            // (the busy game, water 2026-11-16: a new line joins the quays and the shipyard already at a place, and a pair with
            // a quay at both ends already is left for another; it opened the same barge line three times, three rows of quays)
            if (water_pilot::open_ship_line(w, sl, 2, true, -1, kWaterCanal, g_busy > 0)) {
                LineRec rec;
                rec.cargo = sl.cargo;
                rec.kind = Kind::Coal;
                for (int k = 0; k < kKinds; ++k)
                    if (content->find_cargo(kKindName[k]) == sl.cargo) rec.kind = static_cast<Kind>(k);
                rec.line = sl.line;
                rec.st_a = sl.from;
                rec.st_b = sl.to;
                rec.depot = sl.yard;
                rec.construction = sl.cost;
                rec.trains = 2;
                rec.opened_month = w.economy_month();
                const Industry* ia = w.industries.get(sl.producer);
                const Industry* ib = w.industries.get(sl.consumer);
                rec.name = (ia != nullptr ? ia->name : std::string("?")) + " - " + (ib != nullptr ? ib->name : std::string("?")) + " (ship, " + sl.ship + ")";
                ship_lines.push_back(rec);
                SAY("  %s: ship line %s opened, cost %lld\n", date().c_str(), rec.name.c_str(), static_cast<long long>(sl.cost));
                return;
            }
        }
        // A road project now and then (from 1926: the lorries of the 1930s), when the railway's
        // next project waits for money anyway.
        if (g_until > 0 && !g_roads && w.cal.year >= 1926 && next_road < road_projects.size() && co.money >= 30000 + reserve && w.economy_month() % 4 == 2) { // (core 1's road company runs the roads when it is on)
            const RoadProject& rp = road_projects[next_road++];
            if (!build_road_line(rp))
                SAY("  %s: could not build the road line %s - %s (%s)\n", date().c_str(), rp.a.name.c_str(), rp.b.name.c_str(), log.empty() ? "?" : log.back().c_str());
            return;
        }
        // Lines: the month's books, ratings.
        for (LineRec& l : lines) {
            const Line* line = w.lines.get(l.line);
            if (line == nullptr) continue;
            l.income += line->last_month.income;
            l.running += line->last_month.cost;
            dec_income[static_cast<int>(l.kind)] += line->last_month.income;
            l.year_income += line->last_month.income;
            l.year_running += line->last_month.cost;
            for (const u32 st : {l.st_a, l.st_b}) {
                const Station* s = w.stations.get(st);
                if (s == nullptr || l.cargo < 0) continue;
                if (s->cargo[l.cargo].active) {
                    l.rating_sum += s->cargo[l.cargo].rating;
                    ++l.rating_n;
                    dec_rating[l.kind == Kind::Passengers ? 0 : 1] += s->cargo[l.cargo].rating;
                    ++dec_rating_n[l.kind == Kind::Passengers ? 0 : 1];
                }
            }
            if (l.paid_back_month < 0 && l.income - l.running >= l.construction + l.trains_bought)
                l.paid_back_month = static_cast<i32>(w.economy_month() - l.opened_month);
        }
        // The next project, when there is the money for it and a reserve.
        if (next_project < projects.size() && co.money >= estimate(projects[next_project]) + reserve) {
            bool built = build_line(projects[next_project]);
            for (const Place& b : projects[next_project].other_b) {
                if (built) break;
                Project alt = projects[next_project];
                alt.b = b;
                built = build_line(alt);
            }
            if (!built) {
                SAY("  %s: could not build %s - %s (%s)\n", date().c_str(), projects[next_project].a.name.c_str(), projects[next_project].b.name.c_str(),
                    log.empty() ? "?" : log.back().c_str());
                failed_project = true;
                // Freight the railway cannot reach goes by road instead: core 1's road company builds it.
                const Project& fp = projects[next_project];
                if (g_until > 0 && g_roads && fp.kind != Kind::Passengers && fp.rail != kRailMaglev && fp.a.industry != kNoId && fp.b.industry != kNoId &&
                    max_of(abs_of(fp.a.cx - fp.b.cx), abs_of(fp.a.cy - fp.b.cy)) <= 80) // (road is for short hops: over 200 tiles lorries earned 800 a year)
                    road_freight_wanted.push_back(RoadFreight{fp.a.industry, fp.b.industry, content->find_cargo(kKindName[static_cast<int>(fp.kind)]), fp.a.name + " - " + fp.b.name});
                // (without core 1's road company: the autopilot's own road lines)
                if (g_until > 0 && !g_roads && projects[next_project].kind != Kind::Passengers && projects[next_project].rail != kRailMaglev) {
                    road_projects.insert(road_projects.begin() + static_cast<std::ptrdiff_t>(next_road), RoadProject{projects[next_project].kind, projects[next_project].a, projects[next_project].b});
                    SAY("  %s: %s - %s goes by road instead\n", date().c_str(), projects[next_project].a.name.c_str(), projects[next_project].b.name.c_str());
                }
            }
            ++next_project;
            return;
        }
    }

    // Trains, looked at every 300 ticks.
    void consider_trains() {
        Company& co = w.companies[0];
        // A line that has no train yet (its train did not fit the money when it opened) gets one first.
        for (LineRec& l : lines) {
            if (l.trains == 0 && co.money >= l.train_price && buy_train(l)) {
                SAY("  %s: first train for %s\n", date().c_str(), l.name.c_str());
                return;
            }
        }
        // One more train for a line that needs it.
        for (LineRec& l : lines) {
            if (l.trains >= static_cast<i32>(max_trains) || co.money < l.train_price + reserve + (l.loop ? 0 : 8000)) continue;
            u32 waiting = 0;
            i32 rating = 1000;
            for (const u32 st : {l.st_a, l.st_b}) {
                const Station* s = w.stations.get(st);
                if (s == nullptr || l.cargo < 0) continue;
                waiting = max_of(waiting, s->cargo[l.cargo].waiting);
                rating = min_of(rating, s->cargo[l.cargo].rating);
            }
            u32 capacity = 0;
            for (const i32 v : consist_for(l.kind, l.rail)) capacity += static_cast<u32>(content->vehicles[static_cast<std::size_t>(v)].capacity);
            const u32 need = l.kind == Kind::Passengers ? capacity : 2 * capacity; // freight: one train takes what a mine makes
            // The second train starts while the first stands at the far end: they then meet at the loop
            // rather than running one behind the other.
            bool far_end = false;
            for (u32 ti = 0; ti < w.trains.slot_count(); ++ti) {
                if (!w.trains.alive_at(ti) || w.trains.at(ti).line != l.line) continue;
                const Train& t = w.trains.at(ti);
                far_end = far_end || (t.at_stop && t.last_station == l.st_b);
            }
            if (!far_end) continue;
            if (waiting >= need || (rating < 500 && waiting >= need / 2)) {
                if (!l.loop && !build_loop(l)) continue; // a second train only with a passing loop
                if (buy_train(l)) {
                    SAY("  %s: train %d for %s (waiting %u, rating %d%%)\n", date().c_str(), l.trains, l.name.c_str(), waiting, rating / 10);
                    return;
                }
            }
        }
    }
};

// Places the four industries where none are: the power station and the mill near towns, the
// colliery and the farm out in the country, at distances a line pays over.
bool place_industries(Pilot& p) {
    World& w = p.w;
    if (w.industries.live_count() > 0) return true;
    const ContentPtr& c = p.content;
    std::vector<std::pair<i32, i32>> towns;
    for (u32 i = 0; i < w.towns.slot_count(); ++i)
        if (w.towns.alive_at(i)) towns.emplace_back(w.towns.at(i).cx, w.towns.at(i).cy);
    const auto far_from_towns = [&](i32 x, i32 y, i32 d) {
        for (const auto& t : towns)
            if (max_of(abs_of(t.first - x), abs_of(t.second - y)) < d) return false;
        return true;
    };
    const auto try_place = [&](const char* id, i32 ax, i32 ay, i32 dmin, i32 dmax, i32 town_gap, i32& outx, i32& outy) {
        const int type = c->find_industry(id);
        for (i32 d = dmin; d <= dmax; d += 2) {
            for (i32 k = 0; k < 8 * d; k += 3) { // round the square ring at distance d
                const i32 side = k / (2 * d);
                const i32 off = k % (2 * d) - d;
                const i32 x = side == 0 ? ax + off : (side == 1 ? ax + d : (side == 2 ? ax - off : ax - d));
                const i32 y = side == 0 ? ay - d : (side == 1 ? ay + off : (side == 2 ? ay + d : ay - off));
                if (!w.map.has_tile(x, y) || !far_from_towns(x, y, town_gap)) continue;
                w.companies[0].unlimited = true;
                const bool ok = w.execute(cmd::place_industry(type, x, y)).ok();
                w.companies[0].unlimited = false;
                if (ok) {
                    outx = x;
                    outy = y;
                    return true;
                }
            }
        }
        return false;
    };
    if (towns.size() < 2) return false;
    i32 px = 0, py = 0, cx = 0, cy = 0, mx = 0, my = 0, fx = 0, fy = 0;
    bool ok = try_place("power_station", towns[1].first, towns[1].second, 16, 40, 12, px, py);
    ok = ok && try_place("colliery", px, py, 90, 130, 30, cx, cy);
    ok = ok && try_place("flour_mill", towns[0].first, towns[0].second, 50, 80, 25, mx, my);
    ok = ok && try_place("farm", mx, my, 70, 110, 30, fx, fy);
    SAY("  industries placed (the map had none): power station %d,%d, colliery %d,%d, mill %d,%d, farm %d,%d\n", px, py, cx, cy, mx, my, fx, fy);
    return ok;
}

Place town_place(const World& w, u32 slot) {
    Place p;
    const Town& t = w.towns.at(slot);
    p.name = t.name;
    p.cx = t.cx;
    p.cy = t.cy;
    p.town = w.towns.id_at(slot);
    return p;
}

Place industry_place(const World& w, const char* type_id) {
    Place p;
    const int type = w.content->find_industry(type_id);
    for (u32 i = 0; i < w.industries.slot_count(); ++i) {
        if (!w.industries.alive_at(i) || w.industries.at(i).type != type) continue;
        const Industry& ind = w.industries.at(i);
        const IndustryType& it = w.content->industries[ind.type];
        p.name = ind.name;
        p.cx = ind.x + it.fp_w / 2;
        p.cy = ind.y + it.fp_h / 2;
        p.industry = w.industries.id_at(i);
        return p;
    }
    p.name = "(none)";
    return p;
}

} // namespace

bool g_print = true;
#define OUT(...)                                    \
    do {                                            \
        if (g_print) std::printf(__VA_ARGS__);      \
    } while (0)

struct Outcome {
    int status = 0;
    std::vector<std::pair<std::string, i32>> late_ratings; // passenger lines: name, average rating after the second year
    i32 raised = 0, compared = 0, worst = 1 << 30;          // a second train against the twin: the rises summed, the lines, the least rise
};
// The second-train comparison of other maps (--twin-maps), added to this game's before it is judged.
i32 g_more_raised = 0, g_more_compared = 0, g_more_worst = 1 << 30, g_more_maps = 0, g_more_maps_asked = 0;

// What the demand overlay, the town window and the station window would show now (docs/core/api.md 19.3).
void demand_report(const World& w) {
    std::vector<u8> bytes;
    w.save_snapshot(bytes);
    Sim sim(w.content);
    std::string err;
    if (!sim.load_state(bytes.data(), bytes.size(), &err)) {
        OUT("demand: cannot load the snapshot: %s\n", err.c_str());
        return;
    }
    const auto snap = sim.snapshot();
    OUT("demand (rule %d): %zu flows\n", snap->demand_rule, snap->flows.size());
    std::vector<FlowView> flows = snap->flows;
    std::sort(flows.begin(), flows.end(), [](const FlowView& a, const FlowView& b) {
        if (a.potential != b.potential) return a.potential > b.potential;
        return a.from != b.from ? a.from < b.from : a.to < b.to;
    });
    int shown = 0;
    for (const FlowView& f : flows) {
        if (f.from == f.to) continue;
        const char* st = f.state == FlowState::Served ? "served" : f.state == FlowState::Stuck ? "STUCK" : "unserved";
        OUT("  %-8s %-22s -> %-26s pot %5u carried %5u waiting %4u  %s\n", st, place_name(*snap, f.from).c_str(), place_name(*snap, f.to).c_str(), f.potential,
            f.carried_last_month, f.waiting, why_flow(*snap, f).c_str());
        if (++shown >= 16) break;
    }
    const TownStatus* big = nullptr;
    for (const TownStatus& t : snap->towns)
        if (big == nullptr || t.population > big->population) big = &t;
    if (big != nullptr) {
        OUT("town window, %s (%u people):\n", big->name.c_str(), big->population);
        for (const DestinationView& d : big->destinations)
            OUT("  %-26s %-10s pot %5u carried %5u (this month %5u) waiting %4u\n", place_name(*snap, d.to).c_str(), w.content->cargo[d.cargo].id.c_str(), d.potential,
                d.carried_last_month, d.carried_month, d.waiting);
    }
    for (std::size_t i = 0; i < snap->stations.size() && snap->map != nullptr; ++i) {
        const StationStatus& st = snap->stations[i];
        for (std::size_t c = 0; c < st.cargo.size(); ++c) {
            if (st.cargo[c].groups.empty() && (st.cargo[c].waiting == 0 || !st.cargo[c].active)) continue;
            OUT("station window, %s, %s: %u waiting, rating %u%%, %u loaded and %u lost last month, %u changed here\n", snap->map->stations[i].name.c_str(), w.content->cargo[c].id.c_str(),
                st.cargo[c].waiting, st.cargo[c].rating / 10u, st.cargo[c].loaded_last_month, st.cargo[c].lost_last_month, st.cargo[c].transferred_last_month);
            int g = 0;
            for (const WaitingGroup& wg : st.cargo[c].groups) {
                OUT("    %s\n", why_waiting(*snap, st.id, static_cast<u8>(c), wg).c_str());
                if (++g >= 4) break;
            }
        }
    }
}

// One game. max_trains 1 plays the twin that never buys a second train.
// A lorry line for one pair (the railway found no way): core 1's road company's own steps for its lorry
// lines (core/tools/road_pilot.h), a bay by each yard (a road laid to the nearest one first where none
// passes), the bays joined by main road, a depot, two lorries. False when a step is refused.
bool road_freight_line(World& w, road_pilot::RoadPilot& rp, u32 from_id, u32 to_id, i32 cargo) {
    const Industry* ends[2] = {w.industries.get(from_id), w.industries.get(to_id)};
    if (ends[0] == nullptr || ends[1] == nullptr || cargo < 0 || road_pilot::RoadPilot::best_vehicle(w, cargo) < 0) return false;
    road_pilot::RLine l;
    l.freight = true;
    l.name = ends[0]->name + " to " + ends[1]->name + " lorries";
    u32 st[2] = {kNoId, kNoId};
    u32 fronts[2] = {0, 0};
    for (int k = 0; k < 2; ++k) {
        const IndustryType& it = w.content->industries[ends[k]->type];
        i32 bx = 0, by = 0;
        int rot = 0;
        if (!road_pilot::RoadPilot::off_road(w, ends[k]->x + it.fp_w / 2, ends[k]->y + it.fp_h / 2, it.fp_w + 4, kPartLorryBay, bx, by, rot)) {
            const i32 cx = ends[k]->x + it.fp_w / 2, cy = ends[k]->y - 2;
            if (!w.map.has_tile(cx, cy - 1)) return false;
            i64 best = -1;
            u32 to = 0;
            for (i32 y = cy - 40; y <= cy + 40; ++y)
                for (i32 x = cx - 40; x <= cx + 40; ++x)
                    if (w.map.has_tile(x, y) && w.map.tile(x, y).road != 0 && w.map.tile(x, y).track == 0 && (abs_of(x - cx) + abs_of(y - cy) < best || best < 0)) {
                        best = abs_of(x - cx) + abs_of(y - cy);
                        to = w.map.tile_index(x, y);
                    }
            if (best < 0) return false;
            tool::RoadDragOptions o;
            o.route = true;
            const Command road = tool::drag_road(w.map, cx, cy - 1, w.map.tile_x(to), w.map.tile_y(to), o);
            const Plan p = w.plan(road);
            if (!p.ok() || p.cost > 30000 || !rp.build(w, road, &l.built, nullptr, "lorry road")) return false;
            if (!road_pilot::RoadPilot::off_road(w, cx, cy, 3, kPartLorryBay, bx, by, rot)) return false;
        }
        if (!rp.build(w, cmd::build_road_stop(bx, by, kPartLorryBay, rot, -2), &l.built, &st[k], "lorry bay")) return false;
        fronts[k] = w.map.tile_index(bx + kEdgeDx[rot], by + kEdgeDy[rot]);
    }
    if (!rp.connect(w, fronts[0], fronts[1], 60000, l.built)) return false;
    l.st_a = st[0];
    l.st_b = st[1];
    const Station* sa = w.stations.get(st[0]);
    i32 dx = 0, dy = 0;
    int rot = 0;
    if (sa == nullptr || !road_pilot::RoadPilot::off_road(w, sa->parts[0].x0, sa->parts[0].y0, 8, 0, dx, dy, rot) || !rp.build(w, cmd::build_road_depot(dx, dy, rot), &l.built, &l.depot, "road depot"))
        return false;
    return rp.open_line(w, l, cargo, 2);
}

Outcome run_game(const std::string& content_dir, const std::string& map_path, const std::string& tier, int years, bool check, u32 max_trains,
                 const std::vector<std::pair<std::string, i32>>* twin) {
    Outcome out;
    std::string err;
    std::string text;
    Pilot p;
    p.content = load_content_dir(content_dir.c_str(), &err);
    if (p.content == nullptr || !read_file(map_path.c_str(), text) || !map_load_text(p.w, p.content, text, &err)) {
        std::fprintf(stderr, "cannot load: %s\n", err.c_str());
        out.status = 2;
        return out;
    }
    const auto t0 = std::chrono::steady_clock::now();
    World& w = p.w;
    const int tier_index = p.content->find_tier(tier);
    if (tier_index < 0) {
        std::fprintf(stderr, "unknown tier %s\n", tier.c_str());
        out.status = 2;
        return out;
    }
    w.execute(cmd::set_tier(tier_index));
    if (g_destinations >= 0) w.execute(cmd::set_demand(g_destinations)); // docs/core/api.md 19
    if (g_until > 0) w.execute(cmd::set_calendar_pace(g_pace)); // the Saga pace (a year in three minutes) unless --pace
    w.companies[0].unlimited = false;
    w.companies[0].money = p.content->tiers[static_cast<std::size_t>(tier_index)].start_money;
    const i64 start = w.companies[0].money;
    p.reserve = start / 10;
    p.max_trains = g_busy > 0 ? 4 : max_trains;
    if (g_busy > 0) w.companies[0].money = 200000000; // the busy game: money is no object, the network is the point
    p.min_balance = start;
    if (!place_industries(p)) SAY("  could not place all four industries\n");

    // The projects: the two nearest towns, then another, then freight, then the last pair.
    std::vector<u32> towns;
    for (u32 i = 0; i < w.towns.slot_count(); ++i)
        if (w.towns.alive_at(i)) towns.push_back(i);
    if (towns.size() < 3) {
        std::fprintf(stderr, "the map needs three towns\n");
        out.status = 2;
        return out;
    }
    struct Pair {
        i32 d;
        u32 a, b;
    };
    std::vector<Pair> pairs;
    for (std::size_t i = 0; i < towns.size(); ++i)
        for (std::size_t j = i + 1; j < towns.size(); ++j) {
            const Town& a = w.towns.at(towns[i]);
            const Town& b = w.towns.at(towns[j]);
            pairs.push_back(Pair{max_of(abs_of(a.cx - b.cx), abs_of(a.cy - b.cy)), towns[i], towns[j]});
        }
    std::sort(pairs.begin(), pairs.end(), [](const Pair& x, const Pair& y) { return x.d < y.d; });
    const auto pax = [&](const Pair& pr) {
        // The bigger town first: its station is the one with the depot.
        const bool swap = w.towns.at(pr.b).population > w.towns.at(pr.a).population;
        return Project{Kind::Passengers, town_place(w, swap ? pr.b : pr.a), town_place(w, swap ? pr.a : pr.b), {}};
    };
    p.projects.push_back(pax(pairs[0]));
    p.projects.push_back(pax(pairs[1]));
    p.projects.push_back(Project{Kind::Coal, industry_place(w, "colliery"), industry_place(w, "power_station"), {}});
    p.projects.push_back(Project{Kind::Grain, industry_place(w, "farm"), industry_place(w, "flour_mill"), {}});
    {
        const Place mill = industry_place(w, "flour_mill");
        std::vector<u32> by_distance = towns; // the towns nearest the mill first
        std::sort(by_distance.begin(), by_distance.end(), [&](u32 a, u32 b) {
            const i32 da = max_of(abs_of(w.towns.at(a).cx - mill.cx), abs_of(w.towns.at(a).cy - mill.cy));
            const i32 db = max_of(abs_of(w.towns.at(b).cx - mill.cx), abs_of(w.towns.at(b).cy - mill.cy));
            return da != db ? da < db : a < b;
        });
        Project flour{Kind::Flour, mill, town_place(w, by_distance[0]), {}};
        flour.b.must_accept = static_cast<i16>(p.content->find_cargo("flour"));
        for (std::size_t k = 1; k < by_distance.size(); ++k) {
            flour.other_b.push_back(town_place(w, by_distance[k]));
            flour.other_b.back().must_accept = flour.b.must_accept;
        }
        p.projects.push_back(flour);
    }
    if (pairs.size() > 2) p.projects.push_back(pax(pairs[2]));
    if (g_busy > 0) { // the busy game: passenger lines between the bigger towns, 0.5 to 2.4 km apart, each town once
        std::vector<u32> big = towns;
        std::sort(big.begin(), big.end(), [&](u32 a, u32 b) { return w.towns.at(a).population != w.towns.at(b).population ? w.towns.at(a).population > w.towns.at(b).population : a < b; });
        if (big.size() > 48) big.resize(48);
        std::vector<u32> used;
        const auto in = [](const std::vector<u32>& v, u32 t) { return std::find(v.begin(), v.end(), t) != v.end(); };
        int added = 0;
        for (const Pair& pr : pairs) {
            if (added >= g_busy) break;
            if (pr.d < 60 || pr.d > 300 || !in(big, pr.a) || !in(big, pr.b) || in(used, pr.a) || in(used, pr.b)) continue;
            p.projects.push_back(pax(pr));
            used.push_back(pr.a);
            used.push_back(pr.b);
            ++added;
        }
    }
    if (g_until > 0) { // the decades: the cargo web's chains too, where the map has their ends
        const auto town_for = [&](const Place& from, const char* cargo, Kind k) {
            std::vector<u32> near = towns; // the towns nearest the works first; the first that takes the cargo
            std::sort(near.begin(), near.end(), [&](u32 a, u32 b) {
                const i32 da = max_of(abs_of(w.towns.at(a).cx - from.cx), abs_of(w.towns.at(a).cy - from.cy));
                const i32 db = max_of(abs_of(w.towns.at(b).cx - from.cx), abs_of(w.towns.at(b).cy - from.cy));
                return da != db ? da < db : a < b;
            });
            Project pr{k, from, town_place(w, near[0]), {}};
            pr.b.must_accept = static_cast<i16>(p.content->find_cargo(cargo));
            for (std::size_t k2 = 1; k2 < near.size() && k2 < 4; ++k2) {
                pr.other_b.push_back(town_place(w, near[k2]));
                pr.other_b.back().must_accept = pr.b.must_accept;
            }
            return pr;
        };
        // The nearest pair of a maker and a works (at least 20 tiles apart: a line worth building).
        const auto both = [&](Kind k, const char* a, const char* b) {
            const int ta = w.content->find_industry(a);
            const int tb = w.content->find_industry(b);
            u32 best_a = kNoId, best_b = kNoId;
            i32 best = 1 << 30;
            for (u32 i = 0; i < w.industries.slot_count(); ++i) {
                if (!w.industries.alive_at(i) || w.industries.at(i).type != ta) continue;
                for (u32 j = 0; j < w.industries.slot_count(); ++j) {
                    if (!w.industries.alive_at(j) || w.industries.at(j).type != tb) continue;
                    const i32 d = max_of(abs_of(w.industries.at(i).x - w.industries.at(j).x), abs_of(w.industries.at(i).y - w.industries.at(j).y));
                    if (d >= 20 && d < best) {
                        best = d;
                        best_a = i;
                        best_b = j;
                    }
                }
            }
            if (best_a == kNoId) return;
            const auto place_of = [&](u32 slot) {
                Place pl;
                const Industry& ind = w.industries.at(slot);
                const IndustryType& it = w.content->industries[ind.type];
                pl.name = ind.name;
                pl.cx = ind.x + it.fp_w / 2;
                pl.cy = ind.y + it.fp_h / 2;
                pl.industry = w.industries.id_at(slot);
                return pl;
            };
            p.projects.push_back(Project{k, place_of(best_a), place_of(best_b), {}});
        };
        // The railway: the bulk chains.
        both(Kind::Wood, "forest", "sawmill");
        both(Kind::IronOre, "iron_mine", "steel_mill");
        both(Kind::Coal, "colliery", "steel_mill");
        both(Kind::Oil, "oil_wells", "refinery");
        both(Kind::Steel, "steel_mill", "factory");
        // The road: the works' smaller products over short hops, and buses between near towns.
        const auto road = [&](Kind k, const Project& pr) { p.road_projects.push_back(Pilot::RoadProject{k, pr.a, pr.b}); };
        if (const Place saw = industry_place(w, "sawmill"); saw.industry != kNoId) road(Kind::Planks, town_for(saw, "planks", Kind::Planks));
        if (const Place fac = industry_place(w, "factory"); fac.industry != kNoId) road(Kind::Goods, town_for(fac, "goods", Kind::Goods));
        if (const Place ref = industry_place(w, "refinery"); ref.industry != kNoId) road(Kind::Fuel, town_for(ref, "fuel", Kind::Fuel));
        const std::size_t before = p.projects.size();
        both(Kind::Pulp, "sawmill", "paper_mill");
        both(Kind::Paper, "paper_mill", "printing_works");
        for (std::size_t k = before; k < p.projects.size(); ++k) road(p.projects[k].kind, p.projects[k]);
        p.projects.resize(before);
        if (const Place pw = industry_place(w, "printing_works"); pw.industry != kNoId) road(Kind::Goods, town_for(pw, "goods", Kind::Goods));
        for (std::size_t k = 0, n = 0; k < pairs.size() && n < 3; ++k) // buses on the shortest town hops (1.2 km at most)
            if (pairs[k].d <= 150) {
                p.road_projects.push_back(Pilot::RoadProject{Kind::Passengers, town_place(w, pairs[k].a), town_place(w, pairs[k].b)});
                ++n;
            }
    }

    OUT("autopilot on %s, tier %s, %d years, start %lld\n", map_path.c_str(), tier.c_str(), years, static_cast<long long>(start));
    OUT("%5s %10s %9s %9s %9s %9s %9s %9s %7s %7s %7s\n", "year", "balance", "pax/yr", "coal/yr", "grain/yr", "flour/yr", "pax/tr", "frt/tr", "trains", "r.pax", "r.frt");
    // Ratings around the second train of the first line.
    i32 second_train_month = -1;
    int deadlocks = 0;
    i32 second_line = -1;
    std::vector<i32> history[16];
    i32 after_sum = 0;
    i32 after_n = 0;
    i32 rating_before = -1;
    i32 rating_after = -1;
    bool books_ok = true;
    const u32 months = static_cast<u32>(years) * 12;
    i32 next_decade = (w.cal.year / 10 + 1) * 10;
    if (g_until > 0) {
        OUT("\nthe decades: Saga pace, %d to %d\n", w.cal.year, g_until);
        OUT("%5s %10s %10s %9s %9s %9s %9s %9s %9s %9s %9s %6s %6s %6s  %-44s %s\n", "year", "balance", "pax", "coal", "grain", "flour", "wood", "iron", "oil", "road", "ship+air", "r.pax", "r.frt", "trains", "towns (people, tallest class)", "bought; built");
    }
    road_pilot::RoadPilot roads; // buses and lorries (docs/core/api.md 20), with --roads or in the decades game
    if (g_busy > 0) {
        roads.max_steps = 18;
        roads.step_gap = 2;
    }
    for (u32 month = 0; g_until > 0 ? w.cal.year < g_until : month < months; ++month) {
        for (u32 k = 0; k < balance::kMonthTicks; ++k) {
            w.step();
            if (k % 300 == 299) {
                p.consider_trains();
                if (g_until > 0) p.decades_tick();
            }
            if ((k & 7) != 0) continue; // a sample every eighth tick
            for (LineRec& l : p.lines) {
                for (u32 ti = 0; ti < w.trains.slot_count(); ++ti) {
                    if (!w.trains.alive_at(ti) || w.trains.at(ti).line != l.line) continue;
                    const Train& t = w.trains.at(ti);
                    ++l.state_ticks[static_cast<int>(t.state) % 12];
                    if (t.state == TrainState::Dwelling) ++l.dwell_reason[static_cast<int>(t.reason) % 12];
                    l.speed_sum += mm_s_from_speed_q(t.speed_q);
                }
            }
        }
        for (const Event& e : w.events) {
            if (g_roads) roads.event(w, e);
            for (LineRec& l : p.lines) {
                if (e.type == EventType::TrainArrived && (e.b == l.st_a || e.b == l.st_b)) {
                    const Train* t = w.trains.get(e.a);
                    if (t != nullptr && t->line == l.line) ++l.arrivals;
                }
                if (e.type == EventType::Deadlock && &l == &p.lines.front()) {
                    ++deadlocks;
                    SAY("  %s: DEADLOCK of %lld trains\n", p.date().c_str(), static_cast<long long>(e.value));
                }
                if (e.type == EventType::CargoDelivered && (e.b == l.st_a || e.b == l.st_b) && static_cast<i32>(e.c) == l.cargo) {
                    const Train* t = w.trains.get(e.a);
                    if (t != nullptr && t->line == l.line) l.loaded_units += e.d;
                }
            }
        }
        w.events.clear();
        p.monthly();
        if (g_roads) {
            roads.monthly(w, g_quiet);
            // Freight the railway could not reach, by road, one pair a month while the money allows.
            if (!p.road_freight_wanted.empty() && w.companies[0].money >= 30000 + p.reserve) {
                const Pilot::RoadFreight f = p.road_freight_wanted.front();
                p.road_freight_wanted.erase(p.road_freight_wanted.begin());
                const bool ok = road_freight_line(w, roads, f.from, f.to, f.cargo);
                SAY("  %d: %s by road: %s\n", w.cal.year, f.name.c_str(), ok ? "lorries opened" : (roads.notes.empty() ? "refused" : roads.notes.back().c_str()));
            }
            for (const road_pilot::RLine& rl : roads.lines) // core 1's road company: its month in the road column
                if (const Line* line = w.lines.get(rl.line); line != nullptr) p.dec_road_income += line->last_month.income;
        }
        const Company& co = w.companies[0];
        if (month >= 24) {
            for (LineRec& l : p.lines) {
                i32 r = 0;
                for (const u32 st : {l.st_a, l.st_b}) {
                    const Station* s = w.stations.get(st);
                    r += s != nullptr && l.cargo >= 0 ? s->cargo[l.cargo].rating / 2 : 0;
                }
                l.late_rating_sum += r;
                ++l.late_rating_n;
            }
        }
        p.min_balance = min_of(p.min_balance, co.money);
        if (co.money != start - co.total.expenses() + co.total.income) books_ok = false;
        for (std::size_t li = 0; li < p.lines.size(); ++li) {
            const LineRec& l = p.lines[li];
            if (l.kind != Kind::Passengers || (second_line >= 0 && static_cast<std::size_t>(second_line) != li)) continue;
            i32 r = 0;
            for (const u32 st : {l.st_a, l.st_b}) {
                const Station* s = w.stations.get(st);
                r += s != nullptr && l.cargo >= 0 ? s->cargo[l.cargo].rating / 2 : 0;
            }
            if (second_line < 0) {
                if (l.trains < 2) {
                    history[li].push_back(r);
                    continue;
                }
                second_line = static_cast<i32>(li);
                second_train_month = static_cast<i32>(month);
                const std::vector<i32>& hs = history[li];
                i32 sum = 0;
                i32 cnt = 0;
                for (std::size_t q = hs.size() > 6 ? hs.size() - 6 : 0; q < hs.size(); ++q, ++cnt) sum += hs[q];
                rating_before = cnt > 0 ? sum / cnt : r;
            }
            if (month >= static_cast<u32>(second_train_month) + 3 && month <= static_cast<u32>(second_train_month) + 8) {
                after_sum += r;
                ++after_n;
                rating_after = after_sum / after_n;
            }
        }
        if (g_until > 0 && (w.cal.year >= next_decade || w.cal.year >= g_until)) { // a line of the decades table
            next_decade = (w.cal.year / 10 + 1) * 10;
            i32 trains = 0;
            for (const LineRec& l : p.lines) trains += l.trains;
            std::string towns_s;
            for (u32 ti = 0; ti < w.towns.slot_count() && ti < 3; ++ti) {
                if (!w.towns.alive_at(ti)) continue;
                const Town& t = w.towns.at(ti);
                int tallest = 0;
                for (const House& h : t.houses)
                    if (const MapObject* o = w.map.objects.get(h.object); o != nullptr) tallest = max_of<int>(tallest, p.content->objects[o->type].height_class);
                char tb[64];
                std::snprintf(tb, sizeof(tb), "%s%s %u H%d", towns_s.empty() ? "" : ", ", t.name.substr(0, 5).c_str(), t.population, tallest);
                towns_s += tb;
            }
            std::string bought_s;
            for (const auto& b : p.dec_bought) bought_s += (bought_s.empty() ? "" : ", ") + std::to_string(b.second) + " " + b.first;
            for (const std::string& d : p.dec_done) bought_s += "; " + d;
            if (g_roads) bought_s += "; " + roads.summary(w);
            // The new chains' income by chain: wood and paper (wood, planks, pulp, paper and the printing
            // works' goods are counted with it), iron and steel (ore, steel, goods), oil (oil, fuel).
            const i64 wood_web = p.dec_income[4] + p.dec_income[5] + p.dec_income[6] + p.dec_income[7];
            const i64 iron_web = p.dec_income[8] + p.dec_income[9] + p.dec_income[10];
            const i64 oil_web = p.dec_income[11] + p.dec_income[12];
            OUT("%5d %10lld %10lld %9lld %9lld %9lld %9lld %9lld %9lld %9lld %9lld %5d%% %5d%% %6d  %-44s %s\n", w.cal.year, static_cast<long long>(co.money), static_cast<long long>(p.dec_income[0]),
                static_cast<long long>(p.dec_income[1]), static_cast<long long>(p.dec_income[2]), static_cast<long long>(p.dec_income[3]), static_cast<long long>(wood_web),
                static_cast<long long>(iron_web), static_cast<long long>(oil_web), static_cast<long long>(p.dec_road_income), static_cast<long long>(p.dec_ship_income + p.dec_air_income),
                p.dec_rating_n[0] > 0 ? static_cast<int>(p.dec_rating[0] / p.dec_rating_n[0] / 10) : 0, p.dec_rating_n[1] > 0 ? static_cast<int>(p.dec_rating[1] / p.dec_rating_n[1] / 10) : 0,
                trains, towns_s.c_str(), bought_s.c_str());
            for (i64& v : p.dec_income) v = 0;
            p.dec_road_income = 0;
            p.dec_ship_income = 0;
            p.dec_air_income = 0;
            p.dec_rating[0] = p.dec_rating[1] = 0;
            p.dec_rating_n[0] = p.dec_rating_n[1] = 0;
            p.dec_bought.clear();
            p.dec_done.clear();
        }
        if (g_until == 0 && (month + 1) % 12 == 0) {
            const u32 year = (month + 1) / 12;
            i64 by_kind[kKinds] = {};
            i64 profit_kind[kKinds] = {};
            i32 trains_kind[kKinds] = {};
            i64 rating_kind[2] = {};
            i32 rating_n[2] = {};
            i32 trains = 0;
            for (LineRec& l : p.lines) {
                const int k = static_cast<int>(l.kind);
                by_kind[k] += l.year_income;
                profit_kind[k] += l.year_income - l.year_running;
                trains_kind[k] += l.trains;
                trains += l.trains;
                const int rk = l.kind == Kind::Passengers ? 0 : 1;
                rating_kind[rk] += l.rating_sum;
                rating_n[rk] += l.rating_n;
                l.year_income = l.year_running = l.rating_sum = 0;
                l.rating_n = 0;
            }
            i64 frt_trains = 0;
            i64 frt_profit = 0;
            for (int k = 1; k < kKinds; ++k) {
                frt_trains += trains_kind[k];
                frt_profit += profit_kind[k];
            }
            if (year % 5 == 0 || year == 1 || year == 2 || !g_quiet)
                OUT("%5u %10lld %9lld %9lld %9lld %9lld %9lld %9lld %7d %6d%% %6d%%\n", year, static_cast<long long>(co.money), static_cast<long long>(by_kind[0]),
                            static_cast<long long>(by_kind[1]), static_cast<long long>(by_kind[2]), static_cast<long long>(by_kind[3]),
                            static_cast<long long>(trains_kind[0] > 0 ? profit_kind[0] / trains_kind[0] : 0), static_cast<long long>(frt_trains > 0 ? frt_profit / frt_trains : 0), trains,
                            rating_n[0] > 0 ? static_cast<int>(rating_kind[0] / rating_n[0] / 10) : 0, rating_n[1] > 0 ? static_cast<int>(rating_kind[1] / rating_n[1] / 10) : 0);
        }
    }
    const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    if (g_until > 0) { // the biggest town as it stands: its models, the tall ones' repeats, its eras
        u32 big = kNoId;
        for (u32 s = 0; s < w.towns.slot_count(); ++s)
            if (w.towns.alive_at(s) && (big == kNoId || w.towns.at(s).population > w.towns.at(big).population)) big = s;
        if (big != kNoId) {
            const Town& t = w.towns.at(big);
            struct B {
                u16 type;
                i32 x, y;
            };
            std::vector<B> bs;
            std::vector<u32> count(w.content->objects.size(), 0);
            u32 people[5] = {0, 0, 0, 0, 0};
            u32 all = 0;
            for (const House& h : t.houses) {
                const MapObject* o = w.map.objects.get(h.object);
                if (o == nullptr) continue;
                const ObjectType& ot = w.content->objects[o->type];
                ++count[o->type];
                bs.push_back(B{o->type, static_cast<i32>(o->x_mm / kTileMm), static_cast<i32>(o->y_mm / kTileMm)});
                const i32 yf = ot.year_from;
                people[yf < 1918 ? 0 : (yf < 1950 ? 1 : (yf < 1990 ? 2 : (yf < 2030 ? 3 : 4)))] += h.population;
                all += h.population;
            }
            std::vector<u16> order;
            for (std::size_t i = 0; i < count.size(); ++i)
                if (count[i] > 0) order.push_back(static_cast<u16>(i));
            std::sort(order.begin(), order.end(), [&](u16 a, u16 b) { return count[a] != count[b] ? count[a] > count[b] : a < b; });
            OUT("%s in %d: %u people, %zu buildings; models:", t.name.c_str(), w.cal.year, t.population, bs.size());
            for (const u16 i : order) OUT(" %s %u", w.content->objects[i].id.c_str(), count[i]);
            OUT("\n  tall models (class 4 and up): pairs of one model within 50 tiles (400 m):");
            for (const u16 i : order) {
                if (w.content->objects[i].height_class < 4) continue;
                u32 near = 0;
                for (std::size_t a = 0; a < bs.size(); ++a)
                    for (std::size_t b = a + 1; b < bs.size(); ++b)
                        if (bs[a].type == i && bs[b].type == i && max_of(abs_of(bs[a].x - bs[b].x), abs_of(bs[a].y - bs[b].y)) <= 50) ++near;
                OUT(" %s %u (%u pairs)", w.content->objects[i].id.c_str(), count[i], near);
            }
            // Round each guideway station: what stands within 16 tiles.
            for (u32 si = 0; si < w.stations.slot_count(); ++si) {
                if (!w.stations.alive_at(si)) continue;
                const Station& st = w.stations.at(si);
                u32 gt = ~0u;
                for (const u32 ti : st.tiles)
                    if (gt == ~0u && platform_layer(w.map.tile_at(ti)) == kLayerGuide) gt = ti;
                if (gt == ~0u) continue;
                const i32 sx = w.map.tile_x(gt);
                const i32 sy = w.map.tile_y(gt);
                u32 by_cls[7] = {0, 0, 0, 0, 0, 0, 0};
                u32 late = 0, towers_2045 = 0, courts = 0;
                for (u32 ts = 0; ts < w.towns.slot_count(); ++ts) {
                    if (!w.towns.alive_at(ts)) continue;
                    for (const House& h : w.towns.at(ts).houses) {
                        const MapObject* o = w.map.objects.get(h.object);
                        if (o == nullptr || max_of(abs_of(static_cast<i32>(o->x_mm / kTileMm) - sx), abs_of(static_cast<i32>(o->y_mm / kTileMm) - sy)) > 16) continue;
                        const ObjectType& ot = w.content->objects[o->type];
                        ++by_cls[min_of<int>(6, ot.height_class)];
                        late += ot.year_from >= 2030 ? 1u : 0u;
                        towers_2045 += ot.id == "tower_2045_white_a" || ot.id == "tower_2045_timber_a" ? 1u : 0u;
                        courts += ot.id == "block_2040_court_a" ? 1u : 0u;
                    }
                }
                OUT("\n  round the guideway station %s (16 tiles): classes 1-6 %u %u %u %u %u %u; of 2030-50 %u; 2045 towers %u; 2040 courts %u", st.name.c_str(), by_cls[1], by_cls[2],
                    by_cls[3], by_cls[4], by_cls[5], by_cls[6], late, towers_2045, courts);
            }
            const char* const eras[5] = {"to 1917", "1918-49", "1950-89", "1990-2029", "2030-50"};
            OUT("\n  its people by their building's era:");
            for (int e = 0; e < 5; ++e) OUT(" %s %u%%", eras[e], all > 0 ? people[e] * 100 / all : 0u);
            OUT("\n");
        }
    }
    if (g_roads && g_print) roads.report(w);
    OUT("lines:\n");
    for (const LineRec& l : p.lines) {
        const u32 open_months = w.economy_month() - l.opened_month;
        const i64 per_train_year = l.trains > 0 && open_months > 0 ? (l.income - l.running) * 12 / open_months / l.trains : 0;
        OUT("  %-12s %-40s %4zu pieces, trips/train-yr %3lld, units/trip %4lld, built %7lld, trains %d (%7lld), income %9lld, running %8lld, profit per train-year %7lld, paid back %s\n",
                    kKindName[static_cast<int>(l.kind)], l.name.c_str(), l.route.size(), static_cast<long long>(open_months > 0 && l.trains > 0 ? l.arrivals * 12 / open_months / l.trains : 0),
                    static_cast<long long>(l.arrivals > 0 ? l.loaded_units / l.arrivals : 0),
                    static_cast<long long>(l.construction), l.trains, static_cast<long long>(l.trains_bought), static_cast<long long>(l.income),
                    static_cast<long long>(l.running), static_cast<long long>(per_train_year),
                    l.paid_back_month < 0 ? "never" : (std::to_string(l.paid_back_month / 12) + "y " + std::to_string(l.paid_back_month % 12) + "m").c_str());
    }
    if (g_until > 0) { // the industries as they stand: their level, what they make and how much of it is carried
        OUT("industries:\n");
        for (u32 i = 0; i < w.industries.slot_count(); ++i) {
            if (!w.industries.alive_at(i)) continue;
            const Industry& ind = w.industries.at(i);
            const IndustryType& it = w.content->industries[ind.type];
            std::string what;
            for (const CargoAmount& made : it.kind == IndustryKind::Primary ? it.produce : it.outputs) {
                const IndustryCargo& ic = ind.cargo[made.cargo];
                char b2[160];
                std::snprintf(b2, sizeof(b2), " %s: level %d, made %u, carried %u (3 months: %d%%)", w.content->cargo[static_cast<std::size_t>(made.cargo)].id.c_str(),
                              industry_level_of(ind, it, made.cargo), ic.produced_last, ic.transported_last, industry_share3(ic) < 0 ? 0 : industry_share3(ic) / 10);
                what += b2;
            }
            for (const CargoAmount& in : it.inputs) {
                char b2[96];
                std::snprintf(b2, sizeof(b2), " [%s in %u, stock %u]", w.content->cargo[static_cast<std::size_t>(in.cargo)].id.c_str(), ind.cargo[in.cargo].received_last, ind.cargo[in.cargo].stock);
                what += b2;
            }
            OUT("  %-34s%s%s\n", ind.name.c_str(), ind.state == kIndustryClosing ? " (closing)" : "", what.c_str());
        }
    }
    for (const LineRec& l : p.air_lines) {
        const u32 open_months = w.economy_month() - l.opened_month;
        OUT("air lines:\n  %-12s %-60s built %7lld, bought %7lld, income %9lld, running %8lld, profit a year %7lld, paid back %s\n", kKindName[static_cast<int>(l.kind)], l.name.c_str(),
            static_cast<long long>(l.construction), static_cast<long long>(l.trains_bought), static_cast<long long>(l.income), static_cast<long long>(l.running),
            static_cast<long long>(open_months > 0 ? (l.income - l.running) * 12 / open_months : 0),
            l.paid_back_month < 0 ? "never" : (std::to_string(l.paid_back_month / 12) + "y " + std::to_string(l.paid_back_month % 12) + "m").c_str());
    }
    for (const LineRec& l : p.ship_lines) {
        const u32 open_months = w.economy_month() - l.opened_month;
        OUT("ship lines:\n  %-12s %-60s built and bought %7lld, income %9lld, running %8lld, profit a year %7lld, paid back %s\n", kKindName[static_cast<int>(l.kind)], l.name.c_str(),
            static_cast<long long>(l.construction), static_cast<long long>(l.income), static_cast<long long>(l.running),
            static_cast<long long>(open_months > 0 ? (l.income - l.running) * 12 / open_months : 0),
            l.paid_back_month < 0 ? "never" : (std::to_string(l.paid_back_month / 12) + "y " + std::to_string(l.paid_back_month % 12) + "m").c_str());
    }
    if (!p.road_lines.empty()) OUT("road lines:\n");
    for (const LineRec& l : p.road_lines) {
        const u32 open_months = w.economy_month() - l.opened_month;
        i32 alive = 0, stuck = 0;
        for (u32 i = 0; i < w.road_vehicles.slot_count(); ++i) {
            if (!w.road_vehicles.alive_at(i) || w.road_vehicles.at(i).line != l.line) continue;
            ++alive;
            stuck += w.road_vehicles.at(i).state == RoadState::NoRoute ? 1 : 0;
        }
        const i64 per_vehicle_year = alive > 0 && open_months > 0 ? (l.income - l.running) * 12 / open_months / alive : 0;
        OUT("  %-12s %-52s vehicles %d (%d without a route), built %7lld, bought %7lld, income %9lld, running %8lld, profit per vehicle-year %7lld, paid back %s\n",
            kKindName[static_cast<int>(l.kind)], l.name.c_str(), alive, stuck, static_cast<long long>(l.construction), static_cast<long long>(l.trains_bought),
            static_cast<long long>(l.income), static_cast<long long>(l.running), static_cast<long long>(per_vehicle_year),
            l.paid_back_month < 0 ? "never" : (std::to_string(l.paid_back_month / 12) + "y " + std::to_string(l.paid_back_month % 12) + "m").c_str());
    }
    OUT("time of its trains (share):  run  brake  dwell  start  blocked  noroute  depot  turning   avg km/h when moving\n");
    for (const LineRec& l : p.lines) {
        i64 all = 0;
        for (const i64 v : l.state_ticks) all += v;
        if (all == 0) continue;
        const i64 moving = l.state_ticks[2] + l.state_ticks[3] + l.state_ticks[5];
        const auto pc = [&](int k) { return static_cast<int>(l.state_ticks[k] * 100 / all); };
        OUT("    standing at a platform: loading %d%%, waiting for track %d%%, head-on %d%%, platform %d%%, no route %d%%, deadlocked %d%%, other %d%%\n",
                    static_cast<int>(l.dwell_reason[1] * 100 / all), static_cast<int>(l.dwell_reason[2] * 100 / all), static_cast<int>(l.dwell_reason[8] * 100 / all),
                    static_cast<int>(l.dwell_reason[7] * 100 / all), static_cast<int>(l.dwell_reason[3] * 100 / all), static_cast<int>(l.dwell_reason[9] * 100 / all),
                    static_cast<int>(l.dwell_reason[0] * 100 / all));
        OUT("  %-40s %4d%% %5d%% %5d%% %5d%% %7d%% %7d%% %5d%% %7d%%   %5d\n", l.name.c_str(), pc(2), pc(3), pc(4), pc(5), pc(6), pc(7), pc(8), pc(9),
                    moving > 0 ? static_cast<int>(l.speed_sum * 36 / 10000 / moving) : 0);
    }
    for (const std::string& s : p.log) OUT("  note: %s\n", s.c_str());
    OUT("deadlocks: %d\n", deadlocks);
    for (u32 i = 0; i < w.trains.slot_count(); ++i) {
        if (!w.trains.alive_at(i)) continue;
        const Train& t = w.trains.at(i);
        const Line* line = w.lines.get(t.line);
        OUT("  train %u on %s: state %d, reason %d, blocked by %u, speed %d\n", i, line != nullptr ? line->name.c_str() : "-", static_cast<int>(t.state),
                    static_cast<int>(t.reason), t.blocked_by == kNoId ? 9999 : pool_index(t.blocked_by), mm_s_from_speed_q(t.speed_q));
    }
    OUT("lowest balance %lld; the first passenger line to get a second train (%s): rating %d%% in the six months before, %d%% in months 3 to 8 after; %.1f s\n",
                static_cast<long long>(p.min_balance), second_line >= 0 ? p.lines[static_cast<std::size_t>(second_line)].name.c_str() : "none", rating_before / 10, rating_after / 10, secs);

    for (const LineRec& l : p.lines)
        if (l.kind == Kind::Passengers && l.late_rating_n > 0) out.late_ratings.emplace_back(l.name, static_cast<i32>(l.late_rating_sum / l.late_rating_n));
    // A second train against none: the same game played with one train a line at most.
    i32 raised = 0;
    i32 compared = 0;
    if (twin != nullptr) {
        OUT("ratings after the second year, with a second train and without (the twin game):\n");
        for (const LineRec& l : p.lines) {
            if (l.kind != Kind::Passengers || l.trains < 2 || l.late_rating_n == 0) continue;
            for (const auto& t : *twin) {
                if (t.first != l.name) continue;
                const i32 mine = static_cast<i32>(l.late_rating_sum / l.late_rating_n);
                OUT("  %-40s %d%% with two trains, %d%% with one\n", l.name.c_str(), mine / 10, t.second / 10);
                raised += mine - t.second;
                ++compared;
                out.worst = min_of(out.worst, mine - t.second);
            }
        }
    }
    out.raised = raised;
    out.compared = compared;
    if (g_demand_report && g_print) demand_report(w);
    if (!g_save_path.empty() && g_print) {
        std::vector<u8> bytes;
        w.save_snapshot(bytes);
        if (!write_file(g_save_path.c_str(), bytes.data(), bytes.size())) OUT("cannot write %s\n", g_save_path.c_str());
        else OUT("saved %zu bytes to %s\n", bytes.size(), g_save_path.c_str());
    }
    if (!check) return out;
    // The targets (docs/core/api.md 16.1).
    int failures = 0;
    const auto expect = [&](bool ok, const char* what) {
        if (!ok) {
            OUT("CHECK FAILED: %s\n", what);
            ++failures;
        }
    };
    expect(books_ok, "the books add up every month");
    expect(deadlocks == 0, "no deadlock");
    const bool cozy = tier == "cozy"; // the money targets are the Cozy tier's; harder tiers are reported, not judged
    if (cozy) {
        expect(!p.lines.empty() && p.lines[0].paid_back_month >= 0 && p.lines[0].paid_back_month <= 27, "the first line pays back within about two years");
        expect(p.min_balance > 0, "money never runs out");
    }
    i64 pax_profit = 0, pax_tr = 0, coal_profit = 0, coal_tr = 0;
    for (const LineRec& l : p.lines) {
        const u32 open_months = w.economy_month() - l.opened_month;
        if (open_months == 0 || l.trains == 0) continue;
        const i64 py = (l.income - l.running) * 12 / open_months;
        if (l.kind == Kind::Passengers) {
            pax_profit += py;
            pax_tr += l.trains;
        } else if (l.kind == Kind::Coal) {
            coal_profit += py;
            coal_tr += l.trains;
        }
    }
    expect(coal_tr > 0 && pax_tr > 0 && coal_profit * pax_tr * 10 >= pax_profit * coal_tr * 9, "a coal train earns about as much as a passenger train");
    // A second train must visibly help: 4 points or more on average over every line that got one, on this map and
    // the --twin-maps (at least three maps with such a line), and no line worse off. (Until 2026-11-15 this was one
    // line on Marlvale, Long Lingholt - Elmby, standing exactly on 4: any change to the towns, even the order of
    // the registry's terraces, tipped it to 3 or 5. The mean over ~7 lines on 4 maps is about 6.)
    const i32 all_raised = raised + g_more_raised, all_compared = compared + g_more_compared;
    const i32 maps_with = (compared > 0 ? 1 : 0) + g_more_maps;
    const i32 worst = min_of(out.worst, g_more_worst);
    if (all_compared > 0)
        OUT("a second train: %d lines on %d maps, mean rise %.1f points, least %.1f\n", all_compared, maps_with, static_cast<double>(all_raised) / all_compared / 10.0, static_cast<double>(worst) / 10.0);
    expect(all_compared > 0 && maps_with >= (g_more_maps_asked > 0 ? 3 : 1) && all_raised >= 40 * all_compared && worst >= 0,
           "a second train raises the rating visibly (4 points or more on average against the twin game, over the maps' lines; none worse)");
    out.status = failures == 0 ? 0 : 1;
    return out;
}

int main(int argc, char** argv) {
    std::string map_path = "content/maps/marlvale.wbmap";
    std::string content_dir = "content";
    std::string tier = "cozy";
    int years = 20;
    bool check = false;
    std::vector<std::string> twin_maps;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--map" && i + 1 < argc) map_path = argv[++i];
        else if (a == "--content" && i + 1 < argc) content_dir = argv[++i];
        else if (a == "--tier" && i + 1 < argc) tier = argv[++i];
        else if (a == "--years" && i + 1 < argc) years = std::atoi(argv[++i]);
        else if (a == "--quiet") g_quiet = true;
        else if (a == "--roads") g_roads = true;
        else if (a == "--check") check = true;
        else if (a == "--until" && i + 1 < argc) g_until = std::atoi(argv[++i]), g_roads = true;
        else if (a == "--destinations") g_destinations = 1;
        else if (a == "--demand") g_demand_report = true;
        else if (a == "--save" && i + 1 < argc) g_save_path = argv[++i];
        else if (a == "--anywhere") g_destinations = 0;
        else if (a == "--busy" && i + 1 < argc) g_busy = std::atoi(argv[++i]);
        else if (a == "--pace" && i + 1 < argc) g_pace = std::max(1000, std::atoi(argv[++i]));
        else if (a == "--twin-maps" && i + 1 < argc) { // more maps for the second-train comparison, comma-separated
            std::string list = argv[++i];
            std::size_t at = 0;
            while (at <= list.size()) {
                const std::size_t comma = list.find(',', at);
                const std::string one = list.substr(at, comma == std::string::npos ? std::string::npos : comma - at);
                if (!one.empty()) twin_maps.push_back(one);
                if (comma == std::string::npos) break;
                at = comma + 1;
            }
        }
        else {
            std::fprintf(stderr, "usage: wb_autopilot [--map file] [--content dir] [--tier id] [--years n | --until year] [--destinations | --anywhere] [--demand] [--save file] [--busy n] [--twin-maps a,b,c] [--quiet] [--check]\n");
            return 2;
        }
    }
    if (g_until > 0) return run_game(content_dir, map_path, tier, years, false, 2, nullptr).status; // the decades game: no twin
    // The twin first, silently: one train a line at most.
    const bool quiet = g_quiet;
    g_quiet = true;
    g_print = false;
    const Outcome twin = run_game(content_dir, map_path, tier, years, false, 1, nullptr);
    g_quiet = quiet;
    g_print = true;
    if (twin.status != 0) return twin.status;
    // The other maps' second trains, each against its own twin, silently.
    g_more_maps_asked = static_cast<i32>(twin_maps.size());
    for (const std::string& tm : twin_maps) {
        g_quiet = true;
        g_print = false;
        const Outcome t1 = run_game(content_dir, tm, tier, years, false, 1, nullptr);
        const Outcome t2 = t1.status == 0 ? run_game(content_dir, tm, tier, years, false, 2, &t1.late_ratings) : t1;
        g_quiet = quiet;
        g_print = true;
        if (t2.status != 0 || t2.compared == 0) continue;
        g_more_raised += t2.raised;
        g_more_compared += t2.compared;
        g_more_worst = min_of(g_more_worst, t2.worst);
        ++g_more_maps;
    }
    return run_game(content_dir, map_path, tier, years, check, 2, &twin.late_ratings).status;
}
