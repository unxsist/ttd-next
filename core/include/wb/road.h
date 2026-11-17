// Roads the player builds, road stops and depots, road vehicles (docs/core/api.md 20,
// docs/mechanics/14-road-vehicles.md section 7). Keep left.
#pragma once

#include <vector>

#include "wb/command.h"
#include "wb/map.h"
#include "wb/tool.h"
#include "wb/track.h"
#include "wb/types.h"
#include "wb/world.h"

namespace wb {

// ---- Prices (Medium base; the tier scales them) ----------------------------------
namespace road_balance {
constexpr i64 kPriceArm[6] = {0, 30, 40, 70, 110, 300}; // per arm laid, by class: lane, street, main road, arterial, motorway (a tile of it: 2 arms, by generation)
constexpr i64 kPriceCrossing = 150;    // a level crossing (the road across a track)
constexpr i64 kPriceDriveThrough = 300;
constexpr i64 kPriceBay = 900;
constexpr i64 kPriceRoadDepot = 1200;
constexpr i64 kSalvagePercent = 20;    // back on removal
constexpr i64 kUpkeepArm = 2;          // a year, for the company's own arms
constexpr i64 kUpkeepDriveThrough = 20;
constexpr i64 kUpkeepBay = 40;
constexpr i64 kUpkeepRoadDepot = 150;
constexpr i32 kMaxClimbM = 3;          // a road tile's corners differ by at most this
} // namespace road_balance

// ---- Movements through a tile (keeping left) ----------------------------------------
constexpr i32 kRoadLaneMm = 1500;   // the lane centre off the road's centre line, for lengths
constexpr i32 kRoadMinGapMm = 1500; // between bumpers
// Fixed lengths by RoadMove: on a piece the step's own (road_fill_geometry); turning round and a bay's
// manoeuvre are a three-point turn (in, forward right, back, forward right, out: 4 m + pi * kTurnRadiusMm).
constexpr i32 kTurnRadiusMm = 5121;
constexpr u16 kMoveLenMm[8] = {8000, 5657, 5657, 20088, 20088, 4000, 4000, 0}; // a link: its own
constexpr i32 kBayStandMm = 8544; // where a vehicle stands in a bay: the end of the forward turn
// RoadMove for coming in by edge `entry` and leaving by `exit` (equal: turning round).
constexpr u8 road_move_of(u8 entry, u8 exit) {
    const u8 d = static_cast<u8>((exit - entry) & 3u);
    return d == 0 ? 3 : (d == 2 ? 0 : (d == 3 ? 1 : 2)); // kMoveTurn, kMoveStraight, kMoveLeft, kMoveRight
}
// Speed caps, mm/s: the road's by its surface and class, and the movements'.
constexpr i32 road_speed_mm_s(u16 road) {
    const u8 s = road_surface(road);
    if (road_class(road) == kRoadMotorway) return s == 0 ? 30556 : (s == 1 ? 33333 : (s == 2 ? 36111 : 44444)); // 110, 120, 130, 160 km/h by generation
    if (road_class(road) >= kRoadArterial && s >= kSurfaceTarmac) return 30556; // 110 km/h
    return s == kSurfaceEarth ? 8333 : (s <= kSurfaceSetts ? 13889 : (s == kSurfaceTarmac ? 22222 : 27778)); // 30, 50, 80, 100
}
constexpr i32 kMoveSpeedMmS[8] = {0, 4167, 5556, 2222, 2222, 4167, 4167, 19444}; // 0: the road's; a slip-road link 70 km/h
// The surface a new road of this class gets in a calendar year (docs/mechanics/14 7.1).
constexpr u8 road_era_surface(i32 cls, i32 year) {
    if (cls >= kRoadMotorway) return year < 1985 ? 0 : (year < 2015 ? 1 : (year < 2040 ? 2 : 3)); // a motorway's generation
    if (cls >= kRoadMain) return year < 1920 ? kSurfaceGravel : (year < 1950 ? kSurfaceTarmac : kSurfaceMarked);
    if (cls == kRoadStreet) return year < 1920 ? kSurfaceGravel : kSurfaceTarmac;
    return year < 1900 ? kSurfaceEarth : (year < 1950 ? kSurfaceGravel : kSurfaceTarmac);
}

// ---- The road in eight directions (docs/core/api.md 24.1) -----------------------------
// Every pair of a tile's arms is a piece between their edge midpoints, the track's six pieces: two
// opposite arms a straight, two adjacent ones a chord at 45 degrees. A run of chords is a diagonal road.
constexpr int road_arm_count(u16 road) { return ((road >> 0) & 1) + ((road >> 1) & 1) + ((road >> 2) & 1) + ((road >> 3) & 1); }
// The lowest edge among a set of arms (S 1, E 2, N 4, W 8), 4 when none.
constexpr u8 road_first_arm(u32 arms) { return (arms & 1u) != 0 ? 0 : ((arms & 2u) != 0 ? 1 : ((arms & 4u) != 0 ? 2 : ((arms & 8u) != 0 ? 3 : 4))); }
constexpr bool road_is_junction(u16 road) { return road_class(road) != kRoadNone && road_arm_count(road) >= 3; }
constexpr bool road_is_dead_end(u16 road) { return road_class(road) != kRoadNone && road_arm_count(road) == 1; }
// The piece between two edges of a tile (and the direction that runs from `from` to `to`), or -1.
constexpr int road_piece_of(u8 from, u8 to, u32* dir = nullptr) {
    for (int p = 0; p < kPieceCount; ++p) {
        if (kPieceEndA[p] == from && kPieceEndB[p] == to) {
            if (dir != nullptr) *dir = 0;
            return p;
        }
        if (kPieceEndB[p] == from && kPieceEndA[p] == to) {
            if (dir != nullptr) *dir = 1;
            return p;
        }
    }
    return -1;
}
constexpr u8 road_pieces(u16 road) {
    u8 out = 0;
    for (int p = 0; p < kPieceCount; ++p)
        if ((road & (1u << kPieceEndA[p])) != 0 && (road & (1u << kPieceEndB[p])) != 0) out = static_cast<u8>(out | (1u << p));
    return out;
}
// The year a class is first built: lane, street, main road 1850, arterial 1920, motorway 1960.
constexpr i32 road_class_year(i32 cls) { return cls >= kRoadMotorway ? 1960 : (cls == kRoadArterial ? 1920 : 1850); }
// The fillet's tangent at a kink is at most this, by class (none, lane, street, main road, arterial, motorway).
constexpr i32 kRoadKinkCapMm[6] = {8000, 8000, 12400, 16000, 20000, 24000};
constexpr i32 kRoadRunCapMm = 64000;   // a run longer than this makes no wider fillet
constexpr i32 kRoadCurveLayer = 7;     // TrackCurve::layer of a road curve (Map::road_curves)
constexpr i32 kRoadCurveMaxRadiusMm = 2000000;
constexpr i32 road_curve_least_radius_mm(i32 cls) { return cls >= kRoadMotorway ? 400000 : (cls == kRoadArterial ? 120000 : (cls == kRoadMain ? 60000 : 30000)); }
// The directed road piece from node (hx0, hy0) to the next node (hx1, hy1) (a PieceRef on the surface layer), or false.
bool road_piece_between(const Map& map, i32 hx0, i32 hy0, i32 hx1, i32 hy1, PieceRef& out);
// The staircase of a road curve (TrackCurve with layer kRoadCurveLayer): as curve_walk for track. False
// (and ok false) when any of its pieces is not road.
bool road_curve_walk(const Map& map, const TrackCurve& c, CurveInfo& out);
// The same staircase's nodes on any map (A first, B last), its length along the smooth line, its tangent.
bool road_curve_nodes(const TrackCurve& c, std::vector<std::pair<i32, i32>>& nodes, i32* len_mm = nullptr, i32* tangent_mm = nullptr);
// The road curve the piece of tile `tile` belongs to (index into Map::road_curves) and its place, or -1.
i32 road_curve_at(const Map& map, u32 tile, int piece, i32* pos = nullptr);
// How long the plain run is from a directed road piece onwards (forward) or back from it (backward):
// its own length and the pieces in the same heading on plain (two-arm) road tiles beyond, at most kRoadRunCapMm.
i32 road_run_mm(const Map& map, u32 tile, int piece, u32 dir, bool forward);
// The box rule (docs/mechanics/14 8.3): do two movements through a junction tile (entry and exit edges) conflict?
// Their lanes cross, or they end in one lane; one behind the other in one lane never does.
bool road_movements_conflict(u16 road, u8 entry_a, u8 exit_a, u8 entry_b, u8 exit_b);

// ---- Road bridges (docs/core/api.md 24.5) ----------------------------------------------------------
constexpr i32 kRoadRampMmPerTile = 1000;  // a bridge's road climbs at most a metre per 8 m to its top
constexpr i32 kRoadClearRoadMm = 6000;    // under a deck: over a road or a motorway
constexpr i32 kRoadClearTrackMm = 7000;   // over track
constexpr i32 kRoadClearWaterMm = 2000;   // over water
constexpr i32 kRoadBridgeMaxPieces = 160; // the longest (ramps included)
// The node `k` pieces from a bridge's A.
inline void road_bridge_node(const RoadBridge& b, i32 k, i32& hx, i32& hy) {
    hx = b.hx + k * kHeadingHx[b.heading];
    hy = b.hy + k * kHeadingHy[b.heading];
}
// Its length from A to B, and the height of its road `s` mm from A (mm): up from A, the top, down to B.
inline i32 road_bridge_len_mm(const RoadBridge& b) { return b.pieces * ((b.heading & 1) != 0 ? kDiagonalMm : kStraightMm); }
inline i32 road_bridge_z_mm(const RoadBridge& b, i32 s_mm) {
    const i32 len = road_bridge_len_mm(b);
    const i64 up = b.a_mm + static_cast<i64>(s_mm) * kRoadRampMmPerTile / kTileMm;
    const i64 down = b.b_mm + static_cast<i64>(len - s_mm) * kRoadRampMmPerTile / kTileMm;
    return static_cast<i32>(min_of<i64>(b.top_mm, min_of(up, down)));
}
// The bridge that leaves node (hx, hy) in heading `heading` (from its A, or from its B going back), its index and
// whether that is its B end; -1 none.
i32 road_bridge_from(const Map& map, i32 hx, i32 hy, u32 heading, bool* from_b = nullptr);
// The slip-road link leaving node (hx, hy) in heading `heading`, or -1.
i32 road_link_from(const Map& map, i32 hx, i32 hy, u32 heading);
// A link's integer length along its lane (the simulation's), from its ends and lane offsets.
i32 road_link_len_mm(const RoadLink& l);
// Whether node (hx, hy) is the end of any road bridge.
bool road_bridge_end_at(const Map& map, i32 hx, i32 hy);
// The road authority's monthly trunk road (docs/core/api.md 24.6): one pair of big towns (the calendar's turn),
// the country stretches of the road between them made arterial. Called by the towns' month; public for tests.
void trunk_roads_month(World& w);
// Whether node (hx, hy) is either end of any slip-road link.
bool road_link_end_at(const Map& map, i32 hx, i32 hy);
// Whether a road arm out to node (hx, hy) goes on there with no road tile beyond: a road bridge or a slip-road link
// starts or ends at the node (an arm a tidy-up must keep, though the tile beyond has no arm back).
inline bool road_node_goes_on(const Map& map, i32 hx, i32 hy) { return road_bridge_end_at(map, hx, hy) || road_link_end_at(map, hx, hy); }

// ---- Motorways (docs/core/api.md 24.6, docs/mechanics/14 8.5) -------------------------------------
// A motorway is class kRoadMotorway along one path (two arms a tile, straights and chords), the centre of its
// central reserve; its surface bits are its generation. The tiles round it within kCorridorMm of its centre line
// are its corridor: Tile::road of class kRoadMotorway with no arms (verges, banks, room to widen). Nothing else
// is built there; roads and railways cross it on bridges.
constexpr i32 kCorridorMm = 16000;
constexpr bool road_is_motorway(u16 road) { return road_class(road) == kRoadMotorway; }
constexpr bool road_is_corridor(u16 road) { return road_class(road) == kRoadMotorway && road_edges(road) == 0; }
// Its cross-section by generation: lanes each way, the central reserve's half width, lane width, hard shoulder (mm).
constexpr i32 kMotorwayLanes[4] = {2, 3, 3, 4};
constexpr i32 kMotorwayReserveHalfMm[4] = {2000, 1500, 1500, 1500};
constexpr i32 kMotorwayLaneMm[4] = {3650, 3650, 3650, 3500};
constexpr i32 kMotorwayShoulderMm[4] = {3300, 3300, 3300, 3300};
constexpr i32 kMotorwayStripMm = 600; // the marked strip between the reserve and the first lane
// A lane's centre off the centre line (to the left of travel), lane 0 the outer (slow) one.
constexpr i32 motorway_lane_offset_mm(i32 gen, i32 lane) {
    const i32 g = gen < 0 ? 0 : (gen > 3 ? 3 : gen);
    const i32 n = kMotorwayLanes[g];
    const i32 l = lane < 0 ? 0 : (lane >= n ? n - 1 : lane);
    return kMotorwayReserveHalfMm[g] + kMotorwayStripMm + kMotorwayLaneMm[g] * (n - l) - kMotorwayLaneMm[g] / 2;
}
constexpr u16 kLaneChangeTicks = 90;      // a change of lane takes 3 s
constexpr i32 kRoadHistoryMm = 32000;     // a vehicle keeps the steps of its way this far behind its tail (the pose's easing)
// A step's motorway generation, or -1 when it is not on a motorway (a bridge of one counts).
inline i32 road_step_motorway(const Map& map, const RoadStep& s) {
    if (s.move == kMoveLink) return -1;
    if (s.bridge != 0) {
        if (s.bridge > map.road_bridges.size()) return -1;
        const u16 r = map.road_bridges[s.bridge - 1u].road;
        return road_is_motorway(r) ? road_surface(r) : -1;
    }
    if (s.tile >= map.tile_count()) return -1;
    const u16 r = map.tile_at(s.tile).road;
    return road_is_motorway(r) && road_edges(r) != 0 ? road_surface(r) : -1;
}
constexpr i64 kPriceMotorwayTile = 600;   // per tile of centre line and generation (the corridor included)
constexpr i64 kUpkeepMotorwayTile = 20;

// ---- Junctions and the layout rules (docs/mechanics/14 section 9, night 5) -------------------------
// A road is built from a small set of parts, like track: straight and 45 degree pieces, and three kinds of junction.
// Kinds are read from the roads, never stored: a small junction (give way), traffic lights, a roundabout.
enum class RoadJunctionKind : u8 { None = 0, Small = 1, Lights = 2, Roundabout = 3 };
// An ordinary road tile: a lane, street, main road or arterial with at least one arm (not a motorway or its corridor).
constexpr bool road_ordinary(u16 r) { return road_class(r) >= kRoadLane && road_class(r) <= kRoadArterial && road_edges(r) != 0; }
// The junction at tile (x, y): None when it is not one (fewer than three arms, a motorway, a bridge deck). Small when
// only lanes and streets meet, or a side road meets a main road (T); Lights at a crossroads of a main road and at any
// junction of an arterial; a Roundabout at a crossroads of two main roads or of an arterial whose four arms run straight
// on for a tile and whose four corner tiles hold no road, building or station (it takes the 24 m square round the
// junction tile: in the country; in a town the corners are built on and it has lights).
RoadJunctionKind road_junction_kind(const Map& map, i32 x, i32 y);
// Traffic lights: a fixed cycle per junction (its phase offset from the tile), north-south first, then east-west.
// 15 s green, 2 s amber, 1 s all red each way.
constexpr u32 kLightsGreenTicks = 450, kLightsAmberTicks = 60, kLightsRedTicks = 30;
constexpr u32 kLightsCycleTicks = 2 * (kLightsGreenTicks + kLightsAmberTicks + kLightsRedTicks);
// The light facing traffic that comes in by edge `entry` of the lights at (x, y) at tick `tick`: 0 red, 1 amber, 2 green.
constexpr u8 road_lights_state(i32 x, i32 y, u8 entry, u32 tick) {
    const u32 off = (static_cast<u32>(x) * 73856093u ^ static_cast<u32>(y) * 19349663u) % kLightsCycleTicks;
    const u32 t = (tick + off) % kLightsCycleTicks;
    const u32 half = kLightsGreenTicks + kLightsAmberTicks + kLightsRedTicks;
    const bool ns = (entry & 1u) == 0; // S and N arms go together, E and W together
    const u32 u = ns ? t : (t + half) % kLightsCycleTicks;
    return u < kLightsGreenTicks ? 2 : (u < kLightsGreenTicks + kLightsAmberTicks ? 1 : 0);
}
// What a set of road tiles breaks (the state after a change, read through road_at(x, y) -> u16, 0 off the map):
// Square: four road tiles in a 2 x 2 (they would draw as a paved square); JunctionsTouch: two junction tiles joined
// arm to arm; JunctionApproach: a junction's arm leads onto a bend or a 45 degree piece at once (every arm runs straight
// on for a tile first, so arms meet at right angles and a diagonal road bends onto the arm a tile out).
enum class RoadLayout : u8 { Ok = 0, Square = 1, JunctionsTouch = 2, JunctionApproach = 3 };
template <class F>
RoadLayout road_layout_at(const F& road_at, i32 x, i32 y) {
    for (i32 sy = -1; sy <= 0; ++sy)
        for (i32 sx = -1; sx <= 0; ++sx) {
            bool all = true;
            for (i32 k = 0; k < 4 && all; ++k) all = road_ordinary(road_at(x + sx + (k & 1), y + sy + (k >> 1)));
            if (all) return RoadLayout::Square;
        }
    for (i32 j = -1; j < 4; ++j) {
        const i32 jx = j < 0 ? x : x + kEdgeDx[j], jy = j < 0 ? y : y + kEdgeDy[j];
        const u16 jr = road_at(jx, jy);
        if (!road_ordinary(jr) || road_arm_count(jr) < 3) continue;
        for (u32 e = 0; e < 4; ++e) {
            if ((road_edges(jr) & (1u << e)) == 0) continue;
            const u16 nr = road_at(jx + kEdgeDx[e], jy + kEdgeDy[e]);
            const u32 back = 1u << ((e + 2) & 3u);
            if (!road_ordinary(nr) || (road_edges(nr) & back) == 0) continue; // a stop, a depot, a bridge or link end: leads on
            if (road_arm_count(nr) >= 3) return RoadLayout::JunctionsTouch;
            if (road_edges(nr) == back || road_edges(nr) == (back | (1u << e))) continue; // a dead end, or straight on
            return RoadLayout::JunctionApproach;
        }
    }
    return RoadLayout::Ok;
}
RoadLayout road_layout_on(const Map& map, i32 x, i32 y);
// The map maker's tidy-up (and a check for old maps): takes away the fewest road arms that break the rules, keeping
// every road joined where it can (a tile of a paved square loses its arms into the square; a bend beside a junction
// is straightened by moving the junction's arm). Returns how many tiles changed. `x0..y1`: the area (inclusive).
i32 road_layout_tidy(Map& map, i32 x0, i32 y0, i32 x1, i32 y1);
// The road networks: per tile its network's lowest tile index (-1 no road), joined by arms, bridges and slip links.
void road_components(const Map& map, std::vector<i32>& comp);
// How many tiles in the area break the rules (for the generator's report and the tests).
i32 road_layout_breaks(const Map& map, i32 x0, i32 y0, i32 x1, i32 y1);

// ---- A vehicle's steps: their lane geometry (docs/core/api.md 24.7) ----------------------------
// Lateral acceleration a road vehicle takes an arc at (mm/s^2): v = sqrt(a * lane radius).
constexpr i32 kLatAccCar = 2500, kLatAccBus = 1800, kLatAccArtic = 1300;
// Is the step a movement along a road piece (straight on, or a chord: RoadMove straight, left, right)?
constexpr bool road_step_on_piece(const RoadStep& s) { return s.move <= kMoveRight && s.entry != s.exit; }
// Its compass heading (0 N .. 7 NW), for a step on a piece.
constexpr u32 road_step_heading(const RoadStep& s) {
    u32 dir = 0;
    const int p = road_piece_of(s.entry, s.exit, &dir);
    return p < 0 ? 0u : kPieceHeading[p][dir];
}
// Fills the geometry (turns, fillets, curve, lane length, tightest radius) of path[from, to) from the map
// and the steps either side. Steps that are not on a piece keep their fixed lengths. lane_mm: the lane's
// offset to the left of the centre line the lengths are measured on.
void road_fill_geometry(const Map& map, std::vector<RoadStep>& path, std::size_t from, std::size_t to, i32 lane_mm = 1500);
// The same for one step between its neighbours (either may be null: the path ends there).
void road_fill_step(const Map& map, const RoadStep* prev, RoadStep& s, const RoadStep* next, i32 lane_mm = 1500);
// A big curve's lane length from A to B (or back) for a vehicle whose travel turns `turn` (+1 right) along it.
i64 road_curve_lane_len_mm(const CurveInfo& info, i32 turn, i32 lane_mm);
// The kink between two consecutive steps: its turn (45 degree steps, + right) and its fillet's tangent (mm).
void road_kink(const Map& map, const RoadStep& a, const RoadStep& b, i32& turn, i32& tangent_mm);
// The lane length of a straight or chord of base length `base` with the parts of fillets that reach into it:
// tangent t, its node d behind the entry (or beyond the exit), turn (0 none).
i32 road_lane_len_mm(i32 base, i32 t_in, i32 d_in, i32 turn_in, i32 t_out, i32 d_out, i32 turn_out, i32 lane_mm);
// A fillet's radius on the centre line, from its tangent and turn.
constexpr i32 road_fillet_radius_mm(i32 tangent, i32 turn) { return turn == 1 || turn == -1 ? static_cast<i32>(static_cast<i64>(tangent) * 1000000 / 414214) : tangent; }

// One tile of a BuildRoad or RemoveRoad command: the arms laid or taken away (S 1, E 2, N 4, W 8).
struct RoadItem {
    i32 x = 0;
    i32 y = 0;
    u8 arms = 0;
    bool deck = false; // BuildRoad: this tile is a bridge deck (a straight; the run of decks spans from bank to bank)
};
constexpr i32 kRoadBridgeMaxTiles = 16; // the longest road bridge
void road_items_of(const Command& c, std::vector<RoadItem>& out);
void road_curves_of(const Command& c, std::vector<TrackCurve>& out); // a BuildRoad's big curves
void road_bridges_of(const Command& c, std::vector<RoadBridge>& out); // a BuildRoad's bridges

namespace cmd {
// a0 class (1 lane .. 4 arterial), a1 surface (-1: the era's); ext: x, y, arms per tile.
Command build_road(const std::vector<RoadItem>& items, i32 cls = kRoadStreet, i32 surface = -1);
// The same with big road curves (TrackCurve, layer kRoadCurveLayer) laid with it: a2 their count, after the items in the ext.
Command build_road(const std::vector<RoadItem>& items, i32 cls, i32 surface, const std::vector<TrackCurve>& curves);
// ... and road bridges (docs/core/api.md 24.5): a3 their count, after the curves in the ext (hx, hy, heading, pieces,
// a_mm, b_mm, top_mm, kind or -1 the cheapest that stands).
Command build_road(const std::vector<RoadItem>& items, i32 cls, i32 surface, const std::vector<TrackCurve>& curves, const std::vector<RoadBridge>& bridges);
Command remove_road(const std::vector<RoadItem>& items);
// kind: kPartBusStop, kPartLorryStop (on a straight road; rot ignored), kPartBusBay, kPartLorryBay (on free
// land, opening to edge rot). station: -1 join the company's station within 4 tiles, -2 a new one, else that one.
// A big road curve at corner node (hx, hy) (map making: docs/core/api.md 24.2); radius 0 removes the one there.
inline Command set_road_curve(i32 hx, i32 hy, i32 heading, i32 turn, i32 radius_mm) { return make(CmdType::SetRoadCurve, hx, hy, heading, turn, radius_mm); }
// The road bridge with an end at node (hx, hy) goes whole (docs/core/api.md 24.5).
inline Command remove_road_bridge(i32 hx, i32 hy) { return make(CmdType::RemoveRoadBridge, hx, hy); }
// A motorway the road authority lays in year `opens` along `points_mm` (docs/core/api.md 24.6). Map making.
inline Command plan_motorway(i32 opens, i32 gen, const std::vector<std::pair<i32, i32>>& points_mm, const std::vector<std::pair<i32, i32>>& interchanges = {}) {
    Command c = make(CmdType::PlanMotorway, opens, gen, static_cast<i32>(interchanges.size()));
    for (const auto& p : points_mm) {
        c.ext.push_back(p.first);
        c.ext.push_back(p.second);
    }
    for (const auto& p : interchanges) {
        c.ext.push_back(p.first);
        c.ext.push_back(p.second);
    }
    return c;
}
// A diamond interchange where a road crosses a motorway (docs/core/api.md 24.6): (hx, hy) the motorway's centre-line node
// at the crossing road's tile column (or row), `heading` the motorway's (0, 2, 4, 6), `slip_cls` the slip roads' class.
inline Command build_interchange(i32 hx, i32 hy, i32 heading, i32 slip_cls = -1) { return make(CmdType::BuildInterchange, hx, hy, heading, slip_cls); }
inline Command build_road_stop(i32 x, i32 y, i32 kind, i32 rot, i32 station = -1) { return make(CmdType::BuildRoadStop, x, y, kind, rot, station); }
inline Command remove_road_stop(i32 x, i32 y) { return make(CmdType::RemoveRoadStop, x, y); }
inline Command build_road_depot(i32 x, i32 y, i32 door) { return make(CmdType::BuildRoadDepot, x, y, door); }
inline Command buy_road_vehicle(u32 line, u32 depot) { return make(CmdType::BuyRoadVehicle, static_cast<i32>(line), static_cast<i32>(depot)); }
inline Command sell_road_vehicle(u32 v) { return make(CmdType::SellRoadVehicle, static_cast<i32>(v)); }
inline Command road_vehicle_set_line(u32 v, u32 line) { return make(CmdType::RoadVehicleSetLine, static_cast<i32>(v), static_cast<i32>(line)); }
inline Command road_vehicle_to_depot(u32 v, u32 depot = kNoId) { return make(CmdType::RoadVehicleToDepot, static_cast<i32>(v), static_cast<i32>(depot)); }
} // namespace cmd

namespace tool {
struct RoadDragOptions {
    bool bend_late = false; // false: along x first, then y; true: along y first
    i32 cls = kRoadStreet;  // kRoadStreet or kRoadMain (lanes and arterials too)
    i32 surface = -1;       // -1: the era's
    // Find a way round water, buildings, stations, steep ground and track it cannot cross (the
    // cheapest, preferring roads that are there and few bends) instead of the one-corner route. When
    // there is none, the one-corner route is returned and its plan says what is in the way.
    bool route = false;
    // Bridge water (and ground too low for the road) on a straight stretch from bank to bank, up to
    // kRoadBridgeMaxTiles, where both banks are at one level.
    bool bridges = true;
    // The node drag and polylines (docs/core/api.md 24.4): big curves at the route's 45 degree bends. -1 keeps
    // the kinks (arcs of up to the class's fillet), 0 the widest curve that fits each bend, else this radius (m).
    i32 curve_radius_m = 0;
};
// A road from tile (ax, ay) to tile (bx, by): along the axes with at most one right-angle corner.
// Every tile of the route gets the arms that join it to its neighbours on the route.
Command drag_road(const Map& map, i32 ax, i32 ay, i32 bx, i32 by, const RoadDragOptions& opt = {});
// A road from node to node (edge midpoints, tool::nearest_node), in the track drag's grammar (docs/core/api.md
// 24.4): a run in one of the eight headings, at most one 45 degree bend, a run in the neighbouring heading
// (opt.bend_late: the diagonal first), a big curve fitted to the bend (opt.curve_radius_m). When `to` cannot
// be reached exactly the route ends at the nearest node that can; when its last tiles cannot take a road (a
// house, a station, water) it ends short of them. `reached` gets where it really ends, and the plan's info
// carries a sentence when it ends short (RoadPlanNote).
Command drag_road(const Map& map, Node from, Node to, const RoadDragOptions& opt = {}, Node* reached = nullptr);
// A road along any polyline (millimetres): each leg between two points is snapped to a run in one of the
// eight headings and a run in a neighbouring one, and big curves are fitted at its 45 degree bends. One
// BuildRoad command (free while a map is being made). `reached`: where it really ends.
Command road_polyline(const Map& map, const std::vector<std::pair<i32, i32>>& points_mm, const RoadDragOptions& opt = {}, Node* reached = nullptr);
// Upgrade the road along a drag in place (docs/mechanics/14 8.6): every tile of the dogleg from `from` to `to`
// that has the road's piece there becomes class `cls` (a street, a main road, an arterial, a motorway where the
// shape allows), paying the difference; a town's road stays the town's. A BuildRoad command over road already
// there (its plan: an item a tile, Keep where nothing changes).
Command road_upgrade_along(const Map& map, Node from, Node to, i32 cls);
// The nodes of a road route: the start node and a heading (0 N .. 7 NW) per piece. For tools and the generator.
struct RoadRoute {
    i32 hx = 0, hy = 0;
    std::vector<u8> heads;
};
// The dogleg between two nodes (a run, a 45 degree bend, a run); false when there is none exactly.
bool road_dogleg(Node from, Node to, bool diagonal_first, RoadRoute& out);
// Big curves fitted to a route's 45 degree bends (radius_m as RoadDragOptions::curve_radius_m), each at least
// the class's least radius; the route's pieces between each curve's ends become its staircase. With `bridges_on`
// a curve is drawn tighter where its full radius would leave a crossing (water, a railway) on the bend, since a
// bridge is straight.
std::vector<TrackCurve> fit_road_curves(RoadRoute& route, i32 cls, i32 radius_m, const Map* bridges_on = nullptr);
// The tiles and arms of a route (one RoadItem per tile, in route order).
void road_route_items(const RoadRoute& route, std::vector<RoadItem>& out);
// A stop where the pointer is (tile x, y), the way a player means it: on a road tile, a drive-through
// stop (a bus stop for passenger kinds, else a lorry stop); on free land, a bay facing the road beside it
// (a straight road first, then the edge nearest the pointer's position within the tile, x_mm/y_mm; -1 none).
// `lorry`: a lorry stop or bay rather than a bus one. The station is joined as cmd::build_road_stop says.
Command road_stop(const Map& map, i32 x, i32 y, bool lorry, i32 x_mm = -1, i32 y_mm = -1, i32 station = -1);
// A road depot at (x, y), its door facing the road beside it (as road_stop's bays).
Command road_depot(const Map& map, i32 x, i32 y, i32 x_mm = -1, i32 y_mm = -1);
// The same route as a RemoveRoad command, for the arms that are there.
Command drag_road_remove(const Map& map, i32 ax, i32 ay, i32 bx, i32 by, const RoadDragOptions& opt = {});
} // namespace tool

// The route a road drag or polyline carries in its command (for the plan's parts and side profile); false: none.
bool road_route_of(const Command& c, tool::RoadRoute& out);

} // namespace wb
