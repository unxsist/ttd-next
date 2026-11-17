// Road vehicles on the move (docs/core/api.md 20, docs/mechanics/14-road-vehicles.md section 7):
// routes over the road graph, following in lanes, stops and bays, depots, level crossings.
// Keep left. Ambient town traffic is scenery and never holds a vehicle up.
#include <algorithm>
#include <array>
#include <iterator>
#include <memory>
#include <map>
#include <queue>
#include <vector>

#include "sim_internal.h"
#include "wb/road.h"

namespace wb {

namespace roadveh_impl {

using namespace road_balance;

constexpr i32 kTurnPenaltyStreet = 30000; // turning round in the street (a three-point turn): avoided where a block goes round
constexpr i32 kJunctionCost = 8000;
constexpr i32 kKinkCost = 2500;          // a 45 degree kink on the way
constexpr i32 kCornerCost = 9000;        // a right-angled corner (two kinks at one node)
constexpr i32 kStopPassedCost = 24000;
constexpr i32 kPlaceTakenCost = 120000;
constexpr u32 kSearchLimit = 60000;       // states looked at in one route search at most
constexpr u64 kTickStates = 40000;        // route-search states a tick may spend: past it, vehicles wait a tick for their turn
constexpr i64 kEstimateWeight = 5;        // the estimate counts x 5 / 2: a good way (a few per cent longer at worst in practice), found many times sooner
constexpr i64 kGuideWeight = 5;           // the guide's distance (at the roads' own speeds already) x 5 / 2, as the straight estimate
constexpr u32 kRetryTicks = 900;            // no way to its stop: it looks again in 30 s, or at once when a road changes
constexpr u32 kDwellMin = 150;            // at least 5 s at a stop ...
constexpr u32 kDwellMax = 600;            // ... at most 20 s
constexpr i32 kStopShortMm = 1000;        // the front stops this short of the stop tile's far edge
constexpr u32 kJamTicks = 1800;           // stood this long at a junction's line: it goes in regardless of conflicts (never through a vehicle)
constexpr u32 kReplanTicks = 600;         // stood this long behind others away from its goal: it looks for another way
constexpr i32 kRestartGapMm = 1500;       // a vehicle stopped behind another pulls away once the gap has grown by this (no creep and stop)
constexpr i32 kLineMm = 3000;             // a front this close to a junction's line is waiting at it
constexpr i32 kLookMm = 90000;            // how far ahead a vehicle looks for others in its lane

// ---- Lanes ----------------------------------------------------------------------
// Each movement runs through two half-lanes: the inbound one at the edge it comes in by, then the
// outbound one at the edge it leaves by; each is 4,000 lane units long, whatever the movement's length.
u64 lane_key(u32 tile, u8 edge, u8 out, u8 lane = 0) { return (static_cast<u64>(tile) << 6) | (static_cast<u64>(lane & 7u) << 3) | (static_cast<u64>(edge) << 1) | out; }

struct Occ {
    u64 key = 0;
    i32 a = 0; // tail, lane units
    i32 b = 0; // front
    u32 slot = 0;
    i32 speed_q = 0; // its speed at the start of the tick
    bool operator<(const Occ& o) const { return key != o.key ? key < o.key : (a != o.a ? a < o.a : slot < o.slot); }
};

bool in_lanes(u8 move) { return move <= kMoveTurn || move == kMoveLink; }
constexpr u8 kLinkLane = 7; // a slip-road link's own lane in the occupancy keys

// Who is in which junction at the start of the tick, and on what movement (the box rule, docs/mechanics/14 4.4).
struct Box {
    u32 tile = 0;
    u8 entry = 0, exit = 0, move = 0;
    u32 slot = 0;
    bool operator<(const Box& o) const { return tile != o.tile ? tile < o.tile : slot < o.slot; }
};

bool is_junction(const Map& m, u32 tile) {
    const u8 a = road_edges(m.tile_at(tile).road);
    return ((a & 1) + ((a >> 1) & 1) + ((a >> 2) & 1) + ((a >> 3) & 1)) >= 3;
}

// Two movements through one junction that may share it: one behind the other in the same lane (the
// following rule keeps them apart), the two straight streams, or two left turns from opposite sides.
bool movements_share(u8 e1, u8 x1, u8 m1, u8 e2, u8 x2, u8 m2) {
    if (e1 == e2 && x1 == x2) return true;
    if (m1 == kMoveStraight && m2 == kMoveStraight && ((e1 + 2) & 3) == e2) return true;
    if (m1 == kMoveLeft && m2 == kMoveLeft && ((e1 + 2) & 3) == e2) return true;
    if ((m1 == kMoveLeft && m2 == kMoveStraight && x1 != x2 && e2 != ((e1 + 2) & 3)) || (m2 == kMoveLeft && m1 == kMoveStraight && x1 != x2 && e1 != ((e2 + 2) & 3)))
        return true; // a left turn beside a straight stream that neither crosses nor meets it
    return false;
}

void register_boxes(const World& w, const RoadVehicle& v, u32 slot, std::vector<Box>& out) {
    if (v.state == RoadState::InDepot || v.path.empty()) return;
    i64 left = v.length_mm;
    for (u32 k = v.head_idx + 1; k-- > 0 && left > 0;) {
        const RoadStep& s = v.path[k];
        left -= k == v.head_idx ? v.head_off : s.len;
        if (in_lanes(s.move) && s.bridge == 0 && is_junction(w.map, s.tile)) out.push_back(Box{s.tile, s.entry, s.exit, s.move, slot});
    }
}

// Who waits at which junction's line at the start of the tick, how long, for which movement (first come, first served).
struct Wait {
    u32 tile = 0;
    u8 entry = 0, exit = 0;
    u32 still = 0;
    u32 slot = 0;
    bool operator<(const Wait& o) const { return tile != o.tile ? tile < o.tile : slot < o.slot; }
};

void register_wait(const World& w, const RoadVehicle& v, u32 slot, std::vector<Wait>& out) {
    if (v.state == RoadState::InDepot || v.at_stop || v.head_idx + 1 >= v.path.size()) return;
    const RoadStep& h = v.path[v.head_idx];
    const RoadStep& n = v.path[v.head_idx + 1];
    if (h.len - v.head_off > kLineMm || !in_lanes(n.move) || n.bridge != 0 || !is_junction(w.map, n.tile)) return;
    out.push_back(Wait{n.tile, n.entry, n.exit, v.still, slot});
}

void register_vehicle(const Map& m, const RoadVehicle& v, u32 slot, std::vector<Occ>& out) {
    if (v.state == RoadState::InDepot || v.path.empty()) return;
    i64 left = v.length_mm;
    for (u32 k = v.head_idx + 1; k-- > 0 && left > 0;) {
        const RoadStep& s = v.path[k];
        const i32 hi = k == v.head_idx ? v.head_off : s.len;
        const i32 lo = static_cast<i32>(max_of<i64>(0, hi - left));
        left -= hi - lo;
        if (!in_lanes(s.move) || s.len == 0) continue;
        const i32 mid = s.len / 2;
        // On a motorway it is in its lane (and while changing, in the one it leaves too).
        const bool mw = road_step_motorway(m, s) >= 0;
        for (int l = 0; l < (mw && v.mlane_t > 0 ? 2 : 1); ++l) {
            const u8 lane = s.move == kMoveLink ? kLinkLane : (!mw ? static_cast<u8>(0) : (l == 0 ? v.mlane : v.mlane_from));
            if (lo < mid) out.push_back(Occ{lane_key(s.tile, s.entry, 0, lane), lo * 8000 / s.len, min_of(hi, mid) * 8000 / s.len, slot, v.speed_q});
            if (hi > mid) out.push_back(Occ{lane_key(s.tile, s.exit, 1, lane), (max_of(lo, mid) - mid) * 8000 / s.len, (hi - mid) * 8000 / s.len, slot, v.speed_q});
        }
    }
}

// The distance (mm) from the vehicle's front to the tail of the nearest other vehicle ahead in its
// lanes, within kLookMm; -1 when there is none.
i32 obstacle_ahead(const Map& m, const RoadVehicle& v, u32 self, const std::vector<Occ>& occ, u32* who, i32* who_speed_q = nullptr, i32 lane = -1, i64 look = -1) {
    if (look < 0) { // as far as it needs to stop from its speed, and 30 m more (90 m at most)
        const i64 vms = static_cast<i64>(v.speed_q) * kTicksPerSecond / 65536;
        look = min_of<i64>(kLookMm, vms * vms / 1000 + 30000); // (braking at 0.5 m/s^2 or better)
    }
    i64 dist = 0;
    i64 best = -1;
    for (u32 k = v.head_idx; k < v.path.size() && dist <= look; ++k) {
        const RoadStep& s = v.path[k];
        const i32 from = k == v.head_idx ? v.head_off : 0;
        if (in_lanes(s.move) && s.len > 0) {
            const i32 mid = s.len / 2;
            const u8 ln = s.move == kMoveLink ? kLinkLane : (road_step_motorway(m, s) >= 0 ? static_cast<u8>(lane >= 0 ? lane : v.mlane) : static_cast<u8>(0));
            for (int h = 0; h < 2; ++h) {
                const i32 h0 = h == 0 ? 0 : mid;
                const i32 h1 = h == 0 ? mid : s.len;
                const i32 f = max_of(from, h0);
                if (f >= h1 && !(h == 1 && f == h1 && k == v.head_idx)) continue;
                const u64 key = lane_key(s.tile, h == 0 ? s.entry : s.exit, static_cast<u8>(h), ln);
                const i32 cf = (f - h0) * 8000 / s.len;
                auto it = std::lower_bound(occ.begin(), occ.end(), Occ{key, -1, 0, 0});
                for (; it != occ.end() && it->key == key; ++it) {
                    if (it->slot == self || it->b <= cf) continue;
                    const i64 gap = dist + (f - from) + static_cast<i64>(max_of(0, it->a - cf)) * s.len / 8000;
                    if (best < 0 || gap < best) {
                        best = gap;
                        if (who != nullptr) *who = it->slot;
                        if (who_speed_q != nullptr) *who_speed_q = it->speed_q;
                    }
                }
            }
        }
        dist += s.len - from;
        if (best >= 0 && dist > best) break;
    }
    return static_cast<i32>(best);
}

// ---- The map ----------------------------------------------------------------------

// The towns' road bridges (objects whose id starts "bridge_road"): their footprint tiles carry a
// straight road along the object at the level of the land at its ends.
void refresh_bridges(World& w) {
    // The towns' bridges are the map's: looked for again when the land has changed, at most every 30 s (a scan of every object).
    if (w.road_cache.revision == w.land_revision || (w.road_cache.revision != 0xFFFFFFFFu && w.tick % 900u != 0)) return;
    w.road_cache.revision = w.land_revision;
    w.road_cache.bridges.clear();
    const Map& m = w.map;
    for (u32 i = 0; i < m.objects.slot_count(); ++i) {
        if (!m.objects.alive_at(i)) continue;
        const MapObject& o = m.objects.at(i);
        const ObjectType& type = w.content->objects[o.type];
        if (type.fp_w == 0 || type.id.compare(0, 11, "bridge_road") != 0) continue;
        const bool turned = (o.rot & 1) != 0;
        const i32 fw = turned ? type.fp_h : type.fp_w;
        const i32 fh = turned ? type.fp_w : type.fp_h;
        const i32 x0 = o.x_mm / kTileMm - fw / 2;
        const i32 y0 = o.y_mm / kTileMm - fh / 2;
        if (!m.has_tile(x0, y0) || !m.has_tile(x0 + fw - 1, y0 + fh - 1)) continue;
        i32 level = 0;
        if (!turned)
            for (i32 x = x0; x <= x0 + fw; ++x) level = max_of(level, max_of(m.corner(x, y0), m.corner(x, y0 + fh)));
        else
            for (i32 y = y0; y <= y0 + fh; ++y) level = max_of(level, max_of(m.corner(x0, y), m.corner(x0 + fw, y)));
        const u64 arms = turned ? 10u : 5u; // the road runs along the object's Y: north-south at rotation 0
        for (i32 y = y0; y < y0 + fh; ++y)
            for (i32 x = x0; x < x0 + fw; ++x)
                w.road_cache.bridges.push_back((static_cast<u64>(m.tile_index(x, y)) << 16) | (arms << 8) | static_cast<u64>(level & 0xFF));
    }
    std::sort(w.road_cache.bridges.begin(), w.road_cache.bridges.end());
}

const u64* bridge_at(const World& w, u32 ti) {
    const auto& b = w.road_cache.bridges;
    auto it = std::lower_bound(b.begin(), b.end(), static_cast<u64>(ti) << 16);
    return it != b.end() && (*it >> 16) == ti ? &*it : nullptr;
}

// The road's arms on a tile for road vehicles: its own, or a town bridge's.
u8 arms_at(const World& w, u32 ti) {
    const u16 road = w.map.tile_at(ti).road;
    if (road != 0) return road_edges(road);
    const u64* b = bridge_at(w, ti);
    return b != nullptr ? static_cast<u8>((*b >> 8) & 0xF) : static_cast<u8>(0);
}

const StationPart* part_at(const World& w, u32 ti, u32* station_id = nullptr) {
    const Tile& t = w.map.tile_at(ti);
    if (t.station == 0 || !w.stations.alive_at(t.station - 1u)) return nullptr;
    const Station& st = w.stations.at(t.station - 1u);
    for (const StationPart& p : st.parts)
        if (p.contains(w.map.tile_x(ti), w.map.tile_y(ti))) {
            if (station_id != nullptr) *station_id = w.stations.id_at(t.station - 1u);
            return &p;
        }
    return nullptr;
}

const Depot* road_depot_at(const World& w, u32 ti, u32* id = nullptr) {
    const Tile& t = w.map.tile_at(ti);
    if (t.depot == 0 || !w.depots.alive_at(t.depot - 1u)) return nullptr;
    const Depot& d = w.depots.at(t.depot - 1u);
    if (d.mode != kModeRoad) return nullptr;
    if (id != nullptr) *id = w.depots.id_at(t.depot - 1u);
    return &d;
}

bool neighbour(const Map& m, u32 ti, u8 e, u32& out) {
    const i32 x = m.tile_x(ti) + kEdgeDx[e];
    const i32 y = m.tile_y(ti) + kEdgeDy[e];
    if (!m.has_tile(x, y)) return false;
    out = m.tile_index(x, y);
    return true;
}

bool crossing_closed(const World& w, u32 ti) {
    const Tile& t = w.map.tile_at(ti);
    if (t.track == 0) return false;
    for (int p = 0; p < kPieceCount; ++p)
        if ((t.track & (1u << p)) != 0 && w.res.blocker(make_ref(ti, kLayerSurface, static_cast<Piece>(p), 0)) != kNoId) return true;
    return false;
}

// The road's own speed on a step (its class and surface), or a fixed manoeuvre's.
i32 step_cap_mm_s(const World& w, const RoadStep& s) {
    if (s.move >= kMoveTurn) return kMoveSpeedMmS[s.move];
    const u16 road = w.map.tile_at(s.tile).road;
    return road != 0 ? road_speed_mm_s(road) : 8333;
}

// How hard a vehicle takes a bend (mm/s^2): a car or van, a bus or rigid lorry, an articulated lorry.
i32 lat_acc_of(const VehicleType& vt) {
    if (!vt.trailer_asset.empty()) return kLatAccArtic;
    return vt.length_mm > 7000 ? kLatAccBus : kLatAccCar;
}
// The speed (mm/s) a lane radius allows.
i32 arc_cap_mm_s(i32 lat_acc, i32 radius_mm) { return static_cast<i32>(isqrt64(static_cast<i64>(lat_acc) * max_of(radius_mm, 500))); }
// Where in a step its arcs are: the entry arc's lane length, and where the exit arc begins (mm from its start).
void step_arcs(const RoadStep& s, i32& in_end, i32& out_start) {
    in_end = 0;
    out_start = s.len;
    if (s.curve != 0) { // a big curve: all of it
        in_end = s.len;
        out_start = 0;
        return;
    }
    const i32 base = road_step_on_piece(s) ? kPieceLenMm[road_piece_of(s.entry, s.exit)] : s.len;
    const auto part = [base](i32 t, i32 d, i32 turn) {
        if (turn == 0 || t <= d) return static_cast<i32>(0);
        return static_cast<i32>(max_of<i64>(0, road_fillet_radius_mm(t, turn) + (turn > 0 ? 1500 : -1500)) * abs_of(turn) * 392699 / 1000000 * min_of(t - d, base) / t);
    };
    in_end = part(s.k_in, s.d_in, s.turn_in);
    out_start = s.len - part(s.k_out, s.d_out, s.turn_out);
}

RoadStep make_step(const World& w, u32 tile, u8 entry, u8 exit, u8 move) {
    RoadStep s;
    s.tile = tile;
    s.entry = entry;
    s.exit = exit;
    s.move = move;
    s.len = kMoveLenMm[move];
    const Tile& t = w.map.tile_at(tile);
    if ((t.flags & kTileRoadDeck) != 0) s.deck_mm = t.bridge_level * 1000;
    else if (t.road == 0)
        if (const u64* b = bridge_at(w, tile)) s.deck_mm = static_cast<i32>(*b & 0xFF) * 1000;
    return s;
}

// Does the step still lead where it did (the road, the stop, the depot is there)?
bool step_valid(const World& w, const RoadStep& s) {
    if (s.move == kMoveLink) return s.bridge != 0 && s.bridge <= w.map.road_links.size() && w.map.road_links[s.bridge - 1u].len_mm > 0;
    if (s.bridge != 0) return s.bridge <= w.map.road_bridges.size(); // on a bridge's deck (docs/core/api.md 24.5)
    const Tile& t = w.map.tile_at(s.tile);
    switch (s.move) {
    case kMoveBay: {
        const StationPart* p = part_at(w, s.tile);
        return p != nullptr && part_is_bay(p->kind) && p->rot == s.entry;
    }
    case kMoveDepotIn:
    case kMoveDepotOut: {
        const Depot* d = road_depot_at(w, s.tile);
        return d != nullptr && d->entry == s.entry;
    }
    default: {
        (void)t;
        const u8 a = arms_at(w, s.tile);
        return (a & (1u << s.entry)) != 0 && (a & (1u << s.exit)) != 0;
    }
    }
}

// ---- Routes -------------------------------------------------------------------------

struct Goal {
    u32 station = kNoId; // a stop of this station that takes `cargo` ...
    i32 cargo = -1;
    u32 depot = kNoId;   // ... or this depot
    u32 avoid = kNoId;   // a tile it has stood in front of for long: it takes another way if there is a reasonable one
};
constexpr i64 kAvoidCost = 400000;

// Is a drive-through place (the lane that leaves by `exit`) or a bay taken by someone else?
u64 place_key(u32 ti, u8 exit, bool bay) { return (static_cast<u64>(ti) << 3) | (bay ? 4u : static_cast<u64>(exit & 3u)); }

bool place_taken(const World& w, u32 ti, u8 exit, bool bay, u32 self) {
    if (w.road_cache.places_tick == w.tick) { // this tick's index
        const auto& pl = w.road_cache.places;
        const u64 key = place_key(ti, exit, bay);
        u32 n = 0;
        for (auto it = std::lower_bound(pl.begin(), pl.end(), std::pair<u64, u32>{key, 0u}); it != pl.end() && it->first == key; ++it)
            if (it->second != self) ++n;
        return bay ? n >= static_cast<u32>(kRoadStopPlaces) : n > 0;
    }
    u32 inside = 0;
    for (u32 i = 0; i < w.road_vehicles.slot_count(); ++i) {
        if (i == self || !w.road_vehicles.alive_at(i)) continue;
        const RoadVehicle& o = w.road_vehicles.at(i);
        if (o.state == RoadState::InDepot || o.path.empty()) continue;
        const RoadStep& h = o.path[o.head_idx];
        if (h.tile != ti) continue;
        if (bay) inside += h.move == kMoveBay ? 1u : 0u;
        else if (o.at_stop && h.exit == exit) return true;
    }
    return bay && inside >= static_cast<u32>(kRoadStopPlaces);
}

struct Node {
    i64 cost = 0;
    u32 parent = 0xFFFFFFFFu; // the state it came from
    u8 out = 0;               // the edge it left the parent's tile by
    bool closed = false;
    u16 bridge = 0;           // it came over this road bridge (index + 1) from the parent's exit node
    bool rev = false;         // from the bridge's B end to its A
    bool link = false;        // `bridge` is a slip-road link (Map::road_links) instead
};

constexpr u32 kGoalBit = 0x80000000u;

// A route search's states by key: open addressing, linear probing (looked up, never walked over, so no order
// can leak into what the search finds).
class StateMap {
public:
    // A fresh search: entries of earlier ones are stale by their stamp (no clearing, no allocation once grown).
    void begin() {
        if (keys_.empty()) grow(4096);
        if (++stamp_ == 0) { // (wrapped: clear the stamps once)
            std::fill(stamps_.begin(), stamps_.end(), 0u);
            stamp_ = 1;
        }
        used_ = 0;
    }
    Node* find(u32 key) {
        for (u32 i = slot(key);; i = (i + 1) & mask_) {
            if (stamps_[i] != stamp_) return nullptr;
            if (keys_[i] == key) return &vals_[i];
        }
    }
    Node& operator[](u32 key) {
        if ((used_ + 1) * 2 > keys_.size()) grow(static_cast<u32>(keys_.size()) * 2);
        for (u32 i = slot(key);; i = (i + 1) & mask_) {
            if (stamps_[i] == stamp_ && keys_[i] == key) return vals_[i];
            if (stamps_[i] != stamp_) {
                stamps_[i] = stamp_;
                keys_[i] = key;
                vals_[i] = Node();
                ++used_;
                return vals_[i];
            }
        }
    }

private:
    u32 slot(u32 key) const { return (key * 0x9E3779B1u) & mask_; }
    void grow(u32 n) {
        std::vector<u32> ok = std::move(keys_), os = std::move(stamps_);
        std::vector<Node> ov = std::move(vals_);
        keys_.assign(n, 0u);
        stamps_.assign(n, 0u);
        vals_.assign(n, Node());
        mask_ = n - 1;
        used_ = 0;
        const u32 was = stamp_;
        for (std::size_t i = 0; i < ok.size(); ++i)
            if (os[i] == was) (*this)[ok[i]] = ov[i];
    }
    std::vector<u32> keys_, stamps_;
    std::vector<Node> vals_;
    u32 mask_ = 0;
    u32 used_ = 0;
    u32 stamp_ = 0;
};

// The search's table, kept between searches on this thread (its contents never outlive one search).
StateMap& search_states() {
    static thread_local StateMap table;
    return table;
}

// ---- The guide for long searches: the roads between tile chunks ------------------------------------------
// A coarse graph of the road network: a node per tile chunk and layer (0 roads, 1 motorways), joined where a road
// crosses from one chunk into the next (at the best speed of those that do), where a motorway meets a road, and by
// bridges and slip links. A search's distances over it from its goal are the estimate that leads a long search
// along the way it will take (round a river, onto a motorway) instead of flooding the towns between.
constexpr u32 kGuideLayers = 2;
u32 guide_layer(const Tile& t) { return road_is_motorway(t.road) ? 1u : 0u; }

// The guide's part for chunk (cx, cy): its joins east and south (read on its east column and south row), and whether
// its motorway meets its roads (read over the whole chunk only when a motorway crosses its border).
void guide_chunk(const World& w, i32 cx, i32 cy, u16* edges, u8& meet) {
    const Map& m = w.map;
    edges[0] = edges[1] = edges[2] = edges[3] = 0;
    meet = 0;
    const i32 x0 = cx * kMapChunk, y0 = cy * kMapChunk, x1 = min_of(m.width(), x0 + kMapChunk), y1 = min_of(m.height(), y0 + kMapChunk);
    const auto speed = [](const Tile& t) { return t.road != 0 ? road_speed_mm_s(t.road) : 8333; };
    // the join from tile (x, y) by edge e into the next chunk (east or south)
    const auto join = [&](i32 x, i32 y, u8 e, int slot0) {
        const Tile& t = m.tile(x, y);
        if (t.road == 0 && t.bridge == kAxisNone) return;
        const u32 ti = m.tile_index(x, y);
        if ((arms_at(w, ti) & (1u << e)) == 0) return;
        const i32 nx = x + kEdgeDx[e], ny = y + kEdgeDy[e];
        if (!m.has_tile(nx, ny)) return;
        const u32 nb = m.tile_index(nx, ny);
        if ((arms_at(w, nb) & (1u << ((e + 2) & 3u))) == 0) return;
        const u32 layer = guide_layer(t), nlayer = guide_layer(m.tile_at(nb));
        const u16 sp = static_cast<u16>(min_of(65535, max_of(speed(t), speed(m.tile_at(nb)))));
        u16& slot = edges[slot0 + static_cast<int>(nlayer == layer ? layer : 0u)];
        slot = max_of(slot, sp);
        if (nlayer != layer) meet = 1;
    };
    for (u8 e = 0; e < 4; ++e) {
        const i32 dx = kEdgeDx[e], dy = kEdgeDy[e];
        if (dx == 1)
            for (i32 y = y0; y < y1; ++y) join(x1 - 1, y, e, 0);
        if (dy == 1)
            for (i32 x = x0; x < x1; ++x) join(x, y1 - 1, e, 2);
    }
    // a motorway on its border: where it meets the roads inside
    bool motorway = false;
    for (i32 x = x0; x < x1 && !motorway; ++x) motorway = road_is_motorway(m.tile(x, y0).road) || road_is_motorway(m.tile(x, y1 - 1).road);
    for (i32 y = y0; y < y1 && !motorway; ++y) motorway = road_is_motorway(m.tile(x0, y).road) || road_is_motorway(m.tile(x1 - 1, y).road);
    if (!motorway || meet != 0) return;
    for (i32 y = y0; y < y1 && meet == 0; ++y)
        for (i32 x = x0; x < x1 && meet == 0; ++x) {
            const Tile& t = m.tile(x, y);
            if (!road_is_motorway(t.road)) continue;
            const u8 a = arms_at(w, m.tile_index(x, y));
            for (u8 e = 0; e < 4; ++e) {
                const i32 nx = x + kEdgeDx[e], ny = y + kEdgeDy[e];
                if ((a & (1u << e)) == 0 || !m.has_tile(nx, ny)) continue;
                const Tile& n = m.tile(nx, ny);
                if (n.road != 0 && !road_is_motorway(n.road) && (arms_at(w, m.tile_index(nx, ny)) & (1u << ((e + 2) & 3u))) != 0) meet = 1;
            }
        }
}

u32 guide_node_of(const Map& m, u32 ti) {
    const u32 c = static_cast<u32>(m.tile_y(ti) >> kMapChunkShift) * static_cast<u32>(m.chunks_x()) + static_cast<u32>(m.tile_x(ti) >> kMapChunkShift);
    return c * kGuideLayers + guide_layer(m.tile_at(ti));
}

// Bring the guide up to the map (only the chunks written since, and those west and north of them).
void guide_refresh(World& w) {
    const Map& m = w.map;
    auto& rc = w.road_cache;
    // At most once a tick (the tick's first search): what it holds is then the map as that search found it, in a
    // game loaded at the tick as in the one saved.
    if (rc.guide_tick == w.tick && !rc.guide_vers.empty()) return;
    rc.guide_tick = w.tick;
    if (rc.guide_seen == m.write_version()) return;
    rc.guide_seen = m.write_version();
    const std::size_t nx = static_cast<std::size_t>(m.chunks_x()), ny = static_cast<std::size_t>(m.chunks_y()), n = nx * ny;
    bool changed = false;
    if (rc.guide_vers.size() != n) {
        rc.guide_vers.assign(n, ~0ull);
        rc.guide_edges.assign(n * 4, 0);
        rc.guide_meet.assign(n, 0);
        changed = true;
    }
    std::vector<u8> redo(n, 0);
    for (std::size_t cy = 0; cy < ny; ++cy)
        for (std::size_t cx = 0; cx < nx; ++cx) {
            const std::size_t c = cy * nx + cx;
            const u64 v = m.chunk_version(static_cast<i32>(cx), static_cast<i32>(cy));
            if (v == rc.guide_vers[c]) continue;
            rc.guide_vers[c] = v;
            redo[c] = 1;
            if (cx > 0) redo[c - 1] = 1;
            if (cy > 0) redo[c - nx] = 1;
        }
    for (std::size_t c = 0; c < n; ++c) {
        if (redo[c] == 0) continue;
        u16 e[4];
        u8 meet = 0;
        guide_chunk(w, static_cast<i32>(c % nx), static_cast<i32>(c / nx), e, meet);
        for (int k = 0; k < 4; ++k) {
            changed = changed || rc.guide_edges[c * 4 + static_cast<std::size_t>(k)] != e[k];
            rc.guide_edges[c * 4 + static_cast<std::size_t>(k)] = e[k];
        }
        changed = changed || rc.guide_meet[c] != meet;
        rc.guide_meet[c] = meet;
    }
    // Bridges and slip links: the nodes of the tiles beyond their two ends.
    std::vector<u32> jumps;
    const auto beyond = [&](i32 hx, i32 hy, u32 h, u32& node) {
        const i32 tx = (2 * hx + kHeadingHx[h]) / 4, ty = (2 * hy + kHeadingHy[h]) / 4;
        if (!m.has_tile(tx, ty)) return false;
        node = guide_node_of(m, m.tile_index(tx, ty));
        return true;
    };
    const auto jump = [&](u32 a, u32 b, i32 len, i32 cap) {
        for (int k = 0; k < 2; ++k) {
            jumps.push_back(k == 0 ? a : b);
            jumps.push_back(k == 0 ? b : a);
            jumps.push_back(static_cast<u32>(max_of(len, 0)));
            jumps.push_back(static_cast<u32>(max_of(cap, 1)));
        }
    };
    for (const RoadBridge& b : m.road_bridges) {
        if (b.pieces == 0) continue;
        i32 ex = 0, ey = 0;
        road_bridge_node(b, b.pieces, ex, ey);
        u32 na = 0, nb = 0;
        if (beyond(b.hx, b.hy, (b.heading + 4u) & 7u, na) && beyond(ex, ey, b.heading, nb)) jump(na, nb, road_bridge_len_mm(b), road_speed_mm_s(b.road));
    }
    for (const RoadLink& l : m.road_links) {
        u32 na = 0, nb = 0;
        if (l.len_mm > 0 && beyond(l.ax, l.ay, (l.heading + 4u) & 7u, na) && beyond(l.bx, l.by, l.heading, nb)) jump(na, nb, l.len_mm, kMoveSpeedMmS[kMoveLink]);
    }
    { // sorted by from node (groups of four)
        std::vector<std::array<u32, 4>> q(jumps.size() / 4);
        for (std::size_t i = 0; i < q.size(); ++i) q[i] = {jumps[4 * i], jumps[4 * i + 1], jumps[4 * i + 2], jumps[4 * i + 3]};
        std::sort(q.begin(), q.end());
        jumps.clear();
        for (const auto& j : q) jumps.insert(jumps.end(), j.begin(), j.end());
    }
    changed = changed || jumps != rc.guide_jumps;
    rc.guide_jumps = std::move(jumps);
    if (changed) ++rc.guide_gen;
}

// One goal's distances over the guide, found as far as they are asked for (Dijkstra, resumed).
struct GuideSearch {
    u64 gen = 0;
    i64 vmax = 0;
    std::vector<u32> sources; // the goal's nodes
    std::vector<i64> dist;    // -1 not reached yet
    std::vector<u8> done;
    std::priority_queue<std::pair<i64, u32>, std::vector<std::pair<i64, u32>>, std::greater<std::pair<i64, u32>>> open;
    u64 used = 0;
};
struct GuideSearches {
    std::vector<GuideSearch> all;
    u64 clock = 0;
};
constexpr std::size_t kGuideSearchesKept = 24;
constexpr i64 kChunkMm = static_cast<i64>(kMapChunk) * 8000;

i64 guide_cost(i64 len, i64 cap, i64 vmax) { return len * max_of<i64>(1000, 1000 * vmax / max_of<i64>(cap, 1)) / 1000; }

// The distance from node `node` to the search's goal over the guide, or -1 (none).
i64 guide_distance(const World& w, GuideSearch& s, u32 node) {
    const auto& rc = w.road_cache;
    const std::size_t nx = static_cast<std::size_t>(w.map.chunks_x());
    while (s.done[node] == 0 && !s.open.empty()) {
        const auto [d, u] = s.open.top();
        s.open.pop();
        if (s.done[u] != 0) continue;
        s.done[u] = 1;
        const auto relax = [&](u32 v, i64 c) {
            if (s.done[v] != 0) return;
            if (s.dist[v] < 0 || d + c < s.dist[v]) {
                s.dist[v] = d + c;
                s.open.push({d + c, v});
            }
        };
        const std::size_t c = u / kGuideLayers;
        const u32 layer = u % kGuideLayers;
        const std::size_t cx = c % nx;
        const auto edge = [&](std::size_t chunk, int k) { return rc.guide_edges[chunk * 4 + static_cast<std::size_t>(k)]; };
        if (u16 sp = edge(c, static_cast<int>(layer)); sp != 0) relax(static_cast<u32>((c + 1) * kGuideLayers + layer), guide_cost(kChunkMm, sp, s.vmax));
        if (u16 sp = edge(c, 2 + static_cast<int>(layer)); sp != 0) relax(static_cast<u32>((c + nx) * kGuideLayers + layer), guide_cost(kChunkMm, sp, s.vmax));
        if (cx > 0)
            if (u16 sp = edge(c - 1, static_cast<int>(layer)); sp != 0) relax(static_cast<u32>((c - 1) * kGuideLayers + layer), guide_cost(kChunkMm, sp, s.vmax));
        if (c >= nx)
            if (u16 sp = edge(c - nx, 2 + static_cast<int>(layer)); sp != 0) relax(static_cast<u32>((c - nx) * kGuideLayers + layer), guide_cost(kChunkMm, sp, s.vmax));
        if (rc.guide_meet[c] != 0) relax(static_cast<u32>(c * kGuideLayers + (1u - layer)), 0);
        const auto& j = rc.guide_jumps;
        std::size_t lo = 0, hi = j.size() / 4;
        while (lo < hi) {
            const std::size_t mid = (lo + hi) / 2;
            if (j[4 * mid] < u) lo = mid + 1;
            else hi = mid;
        }
        for (std::size_t k = lo; k < j.size() / 4 && j[4 * k] == u; ++k) relax(j[4 * k + 1], guide_cost(j[4 * k + 2], j[4 * k + 3], s.vmax));
    }
    return s.done[node] != 0 ? s.dist[node] : -1;
}

// The guide's search for this goal (its nodes) and this speed: kept, or begun.
GuideSearch& guide_search(World& w, const std::vector<u32>& sources, i64 vmax) {
    auto& cache = w.road_cache.guide_dist;
    if (!cache.p) cache.p = std::make_shared<GuideSearches>();
    GuideSearches& gs = *static_cast<GuideSearches*>(cache.p.get());
    ++gs.clock;
    std::size_t oldest = 0;
    for (std::size_t i = 0; i < gs.all.size(); ++i) {
        GuideSearch& s = gs.all[i];
        if (s.gen == w.road_cache.guide_gen && s.vmax == vmax && s.sources == sources) {
            s.used = gs.clock;
            return s;
        }
        if (s.used < gs.all[oldest].used) oldest = i;
    }
    if (gs.all.size() < kGuideSearchesKept) {
        gs.all.emplace_back();
        oldest = gs.all.size() - 1;
    }
    GuideSearch& s = gs.all[oldest];
    const std::size_t nodes = w.road_cache.guide_meet.size() * kGuideLayers;
    s.gen = w.road_cache.guide_gen;
    s.vmax = vmax;
    s.sources = sources;
    s.dist.assign(nodes, -1);
    s.done.assign(nodes, 0);
    s.open = {};
    for (const u32 n : sources)
        if (n < nodes) {
            s.dist[n] = 0;
            s.open.push({0, n});
        }
    s.used = gs.clock;
    return s;
}

// The cheapest way from state (tile, entry) to the goal; appends the steps to `steps` (the first
// is the movement through `tile`), and says where in them the vehicle stops. False when there is none.
// States are (tile, the edge it comes in by, the heading it arrives with: 8 none), packed (tile << 6) | (entry << 4) | heading.
bool find_route(const World& w, u32 self, const RoadVehicle& v, u32 start_tile, u8 start_entry, u32 start_heading, const Goal& goal, std::vector<RoadStep>& steps, u32& stop_step, i32& stop_off) {
    const Map& m = w.map;
    const VehicleType* vt = v.vehicles.empty() ? nullptr : &w.content->vehicles[v.vehicles[0]];
    const i64 vmax = vt != nullptr && vt->max_speed_mm_s > 0 ? vt->max_speed_mm_s : 13889;
    // Goal tiles, for the estimate.
    std::vector<std::pair<i32, i32>> targets;
    if (goal.depot != kNoId) {
        const Depot* d = w.depots.get(goal.depot);
        if (d == nullptr) return false;
        targets.emplace_back(m.tile_x(d->tile), m.tile_y(d->tile));
    } else {
        const Station* st = w.stations.get(goal.station);
        if (st == nullptr) return false;
        for (const StationPart& p : st->parts)
            if (part_is_road(p.kind) && part_takes(*w.content, p.kind, goal.cargo)) targets.emplace_back(p.x0, p.y0);
    }
    if (targets.empty()) return false;
    // The guide's distances from the goal (its chunks, on the roads layer), for the estimate of a long way.
    World& ww = const_cast<World&>(w);
    guide_refresh(ww);
    std::vector<u32> sources;
    for (const auto& t : targets) sources.push_back(guide_node_of(m, m.tile_index(t.first, t.second)));
    std::sort(sources.begin(), sources.end());
    sources.erase(std::unique(sources.begin(), sources.end()), sources.end());
    GuideSearch& guide = guide_search(ww, sources, vmax);
    const auto estimate = [&](u32 ti) {
        i64 best = -1;
        for (const auto& t : targets) {
            const i64 dx = abs_of(m.tile_x(ti) - t.first), dy = abs_of(m.tile_y(ti) - t.second);
            const i64 d = 8000 * abs_of(dx - dy) + 11314 * min_of(dx, dy); // straights and diagonals: never more than the way is
            if (best < 0 || d < best) best = d;
        }
        best = best * kEstimateWeight / 2;
        // Over the guide (the chunk it is in counted as reached): the way round what is in between, at the roads' speeds.
        const i64 g = guide_distance(w, guide, guide_node_of(m, ti));
        if (g > kChunkMm) best = max_of(best, (g - kChunkMm) * kGuideWeight / 2);
        return best;
    };
    StateMap& nodes = search_states();
    nodes.begin();
    using Item = std::pair<i64, u32>;
    std::priority_queue<Item, std::vector<Item>, std::greater<Item>> open;
    const u32 start = (start_tile << 6) | (static_cast<u32>(start_entry) << 4) | min_of<u32>(start_heading, 8u);
    nodes[start] = Node();
    open.push(Item{estimate(start_tile), start});
    const auto push = [&](u32 key, i64 cost, u32 parent, u8 out, u32 est_tile, u16 bridge = 0, bool rev = false, bool link = false) {
        const Node* it = nodes.find(key);
        if (it != nullptr && (it->closed || it->cost <= cost)) return;
        Node n;
        n.cost = cost;
        n.parent = parent;
        n.out = out;
        n.bridge = bridge;
        n.rev = rev;
        n.link = link;
        nodes[key] = n;
        open.push(Item{cost + estimate(est_tile), key});
    };
    const auto move_cost = [&](i32 len, i32 cap) { return static_cast<i64>(len) * max_of<i64>(1000, 1000 * vmax / max_of(cap, 1)) / 1000; };
    u32 looked = 0;
    u32 found = kNoId;
    while (!open.empty() && looked < kSearchLimit) {
        const u32 key = open.top().second;
        open.pop();
        if ((key & kGoalBit) != 0) {
            found = key & ~kGoalBit;
            break;
        }
        Node& here = nodes[key];
        if (here.closed) continue;
        here.closed = true;
        ++looked;
        const i64 cost = here.cost;
        const u32 ti = key >> 6;
        const u8 e = static_cast<u8>((key >> 4) & 3u);
        const u32 hin = key & 15u;
        const Tile& t = m.tile_at(ti);
        // A goal here?
        u32 sid = kNoId;
        const StationPart* p = part_at(w, ti, &sid);
        if (goal.depot == kNoId && p != nullptr && sid == goal.station && part_is_road(p->kind) && part_takes(*w.content, p->kind, goal.cargo)) {
            if (part_is_bay(p->kind) && e == p->rot) {
                const i64 c = cost + kBayStandMm + (place_taken(w, ti, e, true, self) ? kPlaceTakenCost : 0);
                push(key | kGoalBit, c, key, e, ti);
                continue;
            }
            const u8 ahead = static_cast<u8>((e + 2) & 3u);
            if (part_is_drive_through(p->kind) && (road_edges(t.road) & (1u << ahead)) != 0) {
                const i64 c = cost + kMoveLenMm[kMoveStraight] + (place_taken(w, ti, ahead, false, self) ? kPlaceTakenCost : 0);
                push(key | kGoalBit, c, key, ahead, ti);
            }
        }
        if (goal.depot != kNoId) {
            u32 did = kNoId;
            const Depot* d = road_depot_at(w, ti, &did);
            if (d != nullptr && did == goal.depot && d->entry == e) {
                push(key | kGoalBit, cost + kMoveLenMm[kMoveDepotIn], key, e, ti);
                continue;
            }
        }
        // Onwards: through a bay (in, turn, out the same way) only when it is the goal; on the road by any arm.
        const u8 arms = arms_at(w, ti);
        if (arms == 0) continue;
        if ((arms & (1u << e)) == 0) continue;
        const bool junction = (arms & 1) + ((arms >> 1) & 1) + ((arms >> 2) & 1) + ((arms >> 3) & 1) >= 3;
        for (u8 o = 0; o < 4; ++o) {
            if ((arms & (1u << o)) == 0) continue;
            const u8 move = road_move_of(e, o);
            u32 pdir = 0;
            const int piece = road_piece_of(e, o, &pdir);
            const u32 hout = piece >= 0 ? kPieceHeading[piece][pdir] : 8u;
            const i32 road_cap = t.road != 0 ? road_speed_mm_s(t.road) : 8333;
            i64 c = cost + (move == kMoveTurn ? move_cost(kMoveLenMm[kMoveTurn], kMoveSpeedMmS[kMoveTurn]) : move_cost(kPieceLenMm[piece], road_cap));
            if (hin < 8 && hout < 8) { // a kink: 45 degrees costs a little, a right angle more
                const u32 d = (hout - hin) & 7u;
                c += d == 0 ? 0 : ((d == 1 || d == 7) ? kKinkCost : kCornerCost);
            }
            if (junction) c += kJunctionCost;
            if (move == kMoveTurn && arms != (1u << e)) c += kTurnPenaltyStreet;
            if (move == kMoveStraight && p != nullptr && part_is_drive_through(p->kind) && sid != goal.station) c += kStopPassedCost;
            u32 nb = 0;
            if (!neighbour(m, ti, o, nb)) continue;
            // A slip-road link leaving the node it goes out by, in its heading (an interchange): along it to its far end.
            if (!m.road_links.empty() && hout < 8) {
                const i32 li = road_link_from(m, 2 * m.tile_x(ti) + kEdgeHx[o], 2 * m.tile_y(ti) + kEdgeHy[o], hout);
                if (li >= 0) {
                    const RoadLink& lk = m.road_links[static_cast<std::size_t>(li)];
                    const i32 fx = (2 * lk.bx + kHeadingHx[hout]) / 4, fy = (2 * lk.by + kHeadingHy[hout]) / 4;
                    if (m.has_tile(fx, fy)) {
                        u8 fe = 0;
                        for (u8 e2 = 0; e2 < 4; ++e2)
                            if (kEdgeHx[e2] == lk.bx - 2 * fx && kEdgeHy[e2] == lk.by - 2 * fy) fe = e2;
                        const u32 ft = m.tile_index(fx, fy);
                        if ((arms_at(w, ft) & (1u << fe)) != 0)
                            push((ft << 6) | (static_cast<u32>(fe) << 4) | hout, c + move_cost(lk.len_mm, kMoveSpeedMmS[kMoveLink]), key, o, ft, static_cast<u16>(li + 1), false, true);
                    }
                }
            }
            // A road bridge leaving the node it is going out by, in line: over it to the bank at its far end.
            if (!m.road_bridges.empty() && hout < 8) {
                bool from_b = false;
                const i32 bi = road_bridge_from(m, 2 * m.tile_x(ti) + kEdgeHx[o], 2 * m.tile_y(ti) + kEdgeHy[o], hout, &from_b);
                if (bi >= 0) {
                    const RoadBridge& br = m.road_bridges[static_cast<std::size_t>(bi)];
                    i32 ex = 0, ey = 0;
                    road_bridge_node(br, from_b ? 0 : br.pieces, ex, ey);
                    // the tile beyond its far end, and the edge it comes in by
                    const i32 fx = (2 * ex + kHeadingHx[hout]) / 4, fy = (2 * ey + kHeadingHy[hout]) / 4;
                    if (!m.has_tile(fx, fy)) continue;
                    u8 fe = 0;
                    for (u8 e2 = 0; e2 < 4; ++e2)
                        if (kEdgeHx[e2] == ex - 2 * fx && kEdgeHy[e2] == ey - 2 * fy) fe = e2;
                    const u32 ft = m.tile_index(fx, fy);
                    if ((arms_at(w, ft) & (1u << fe)) == 0) continue;
                    const i64 bc = c + move_cost(road_bridge_len_mm(br), road_speed_mm_s(br.road));
                    push((ft << 6) | (static_cast<u32>(fe) << 4) | hout, bc, key, o, ft, static_cast<u16>(bi + 1), from_b);
                    continue;
                }
            }
            const u8 back = static_cast<u8>((o + 2) & 3u);
            const Tile& n = m.tile_at(nb);
            (void)n;
            bool enter = (arms_at(w, nb) & (1u << back)) != 0;
            if (!enter) { // a bay or a depot of the goal opening here
                u32 nsid = kNoId;
                const StationPart* np = part_at(w, nb, &nsid);
                enter = np != nullptr && part_is_bay(np->kind) && np->rot == back && nsid == goal.station && goal.depot == kNoId;
                u32 did = kNoId;
                const Depot* d = road_depot_at(w, nb, &did);
                enter = enter || (d != nullptr && d->entry == back && did == goal.depot);
            }
            if (!enter) continue;
            if (nb == goal.avoid) c += kAvoidCost;
            push((nb << 6) | (static_cast<u32>(back) << 4) | hout, c, key, o, nb);
        }
    }
    ++const_cast<World&>(w).road_cache.searches;
    const_cast<World&>(w).road_cache.states += looked;
    if (found == kNoId) {
        ++const_cast<World&>(w).road_cache.failed;
        return false;
    }
    // The goal's own movement, then back along the parents.
    const u32 gti = found >> 6;
    const u8 ge = static_cast<u8>((found >> 4) & 3u);
    std::vector<RoadStep> rev;
    const StationPart* gp = part_at(w, gti);
    if (goal.depot != kNoId) {
        rev.push_back(make_step(w, gti, ge, ge, kMoveDepotIn));
        stop_off = kMoveLenMm[kMoveDepotIn];
    } else if (gp != nullptr && part_is_bay(gp->kind)) {
        rev.push_back(make_step(w, gti, ge, ge, kMoveBay));
        stop_off = kBayStandMm;
    } else {
        rev.push_back(make_step(w, gti, ge, static_cast<u8>((ge + 2) & 3u), kMoveStraight));
        stop_off = kMoveLenMm[kMoveStraight] - kStopShortMm;
    }
    u32 k = found;
    while (nodes[k].parent != 0xFFFFFFFFu) {
        const Node& n = nodes[k];
        const u32 pk = n.parent;
        if (n.bridge != 0 && n.link) { // a slip-road link: one step, on the tile beyond its end
            const RoadLink& lk = m.road_links[n.bridge - 1u];
            RoadStep ls;
            ls.tile = k >> 6;
            ls.entry = ls.exit = static_cast<u8>((k >> 4) & 3u);
            ls.move = kMoveLink;
            ls.bridge = n.bridge;
            ls.len = static_cast<u16>(min_of(lk.len_mm, 65535));
            rev.push_back(ls);
        } else if (n.bridge != 0) { // the bridge's pieces, last first
            const RoadBridge& br = m.road_bridges[n.bridge - 1u];
            const i32 step = (br.heading & 1) != 0 ? kDiagonalMm : kStraightMm;
            for (i32 q = br.pieces; q-- > 0;) {
                const i32 piece = n.rev ? br.pieces - 1 - q : q; // index from A of the piece travelled q-th
                i32 x0 = 0, y0 = 0, x1 = 0, y1 = 0;
                road_bridge_node(br, piece, x0, y0);
                road_bridge_node(br, piece + 1, x1, y1);
                if (n.rev) {
                    std::swap(x0, x1);
                    std::swap(y0, y1);
                }
                const i32 tx = (x0 + x1) / 4, ty = (y0 + y1) / 4;
                RoadStep bs;
                bs.tile = m.tile_index(tx, ty);
                for (u8 e2 = 0; e2 < 4; ++e2) {
                    if (kEdgeHx[e2] == x0 - 2 * tx && kEdgeHy[e2] == y0 - 2 * ty) bs.entry = e2;
                    if (kEdgeHx[e2] == x1 - 2 * tx && kEdgeHy[e2] == y1 - 2 * ty) bs.exit = e2;
                }
                bs.move = road_move_of(bs.entry, bs.exit);
                bs.len = static_cast<u16>(step);
                bs.bridge = n.bridge;
                bs.deck_mm = road_bridge_z_mm(br, piece * step + step / 2);
                rev.push_back(bs);
            }
        }
        rev.push_back(make_step(w, pk >> 6, static_cast<u8>((pk >> 4) & 3u), n.out, road_move_of(static_cast<u8>((pk >> 4) & 3u), n.out)));
        k = pk;
    }
    const std::size_t base = steps.size();
    for (std::size_t i = rev.size(); i-- > 0;) steps.push_back(rev[i]);
    stop_step = static_cast<u32>(steps.size() - 1);
    (void)base;
    return true;
}

// What the vehicle heads for now: its depot, or its line's next stop.
bool current_goal(const World& w, const RoadVehicle& v, Goal& g) {
    if (v.depot_target != kNoId) {
        g.depot = v.depot_target;
        return true;
    }
    const Line* line = w.lines.get(v.line);
    if (line == nullptr || line->stops.size() < 2 || v.vehicles.empty()) return false;
    g.station = line->stops[v.next_stop % line->stops.size()].station;
    g.cargo = w.content->vehicles[v.vehicles[0]].cargo;
    return true;
}

// ---- Road networks: which tiles a way can join -------------------------------------------------------
u32 net_find(std::vector<u32>& parent, u32 a) {
    while (parent[a] != a) a = parent[a] = parent[parent[a]];
    return a;
}
void nets_build(World& w) {
    const Map& m = w.map;
    // Every tile a road vehicle may be on, in order: the road tiles (made again only in the chunks written since the
    // last time: Map::chunk_version), and the towns' bridges.
    auto& known = w.road_cache.nets_road_tiles;
    auto& vers = w.road_cache.nets_chunk_versions;
    const std::size_t nchunks = static_cast<std::size_t>(m.chunks_x()) * static_cast<std::size_t>(m.chunks_y());
    const bool full = vers.size() != nchunks;
    if (full) {
        vers.assign(nchunks, ~0ull);
        known.clear();
    }
    std::vector<u8> changed(nchunks, 0);
    for (i32 cy = 0; cy < m.chunks_y(); ++cy)
        for (i32 cx = 0; cx < m.chunks_x(); ++cx) {
            const std::size_t c = static_cast<std::size_t>(cy) * static_cast<std::size_t>(m.chunks_x()) + static_cast<std::size_t>(cx);
            const u64 now = m.chunk_version(cx, cy);
            if (now != vers[c]) {
                changed[c] = 1;
                vers[c] = now;
            }
        }
    const auto chunk_of = [&](u32 ti) {
        return static_cast<std::size_t>(m.tile_y(ti) >> kMapChunkShift) * static_cast<std::size_t>(m.chunks_x()) + static_cast<std::size_t>(m.tile_x(ti) >> kMapChunkShift);
    };
    // (the kept tiles are in order already: the new ones and the bridges are sorted on their own and merged in)
    std::vector<u32> kept, fresh;
    kept.reserve(known.size());
    for (const u32 ti : known)
        if (changed[chunk_of(ti)] == 0) kept.push_back(ti);
    for (i32 cy = 0; cy < m.chunks_y(); ++cy)
        for (i32 cx = 0; cx < m.chunks_x(); ++cx) {
            if (changed[static_cast<std::size_t>(cy) * static_cast<std::size_t>(m.chunks_x()) + static_cast<std::size_t>(cx)] == 0) continue;
            const i32 x1 = min_of(m.width(), (cx + 1) * kMapChunk), y1 = min_of(m.height(), (cy + 1) * kMapChunk);
            for (i32 y = cy * kMapChunk; y < y1; ++y)
                for (i32 x = cx * kMapChunk; x < x1; ++x)
                    if (m.tile(x, y).road != 0) fresh.push_back(m.tile_index(x, y));
        }
    std::sort(fresh.begin(), fresh.end());
    known.clear();
    std::merge(kept.begin(), kept.end(), fresh.begin(), fresh.end(), std::back_inserter(known));
    std::vector<u32> extra;
    for (const u64 b : w.road_cache.bridges) extra.push_back(static_cast<u32>(b >> 16));
    std::sort(extra.begin(), extra.end());
    std::vector<u32> tiles;
    tiles.reserve(known.size() + extra.size());
    std::merge(known.begin(), known.end(), extra.begin(), extra.end(), std::back_inserter(tiles));
    tiles.erase(std::unique(tiles.begin(), tiles.end()), tiles.end());
    std::vector<u32> parent(tiles.size());
    for (u32 i = 0; i < parent.size(); ++i) parent[i] = i;
    const auto idx = [&](u32 ti) -> i64 {
        const auto it = std::lower_bound(tiles.begin(), tiles.end(), ti);
        return it != tiles.end() && *it == ti ? static_cast<i64>(it - tiles.begin()) : -1;
    };
    const auto join = [&](i64 a, i64 b) {
        if (a < 0 || b < 0) return;
        const u32 ra = net_find(parent, static_cast<u32>(a)), rb = net_find(parent, static_cast<u32>(b));
        if (ra != rb) parent[max_of(ra, rb)] = min_of(ra, rb);
    };
    // Each tile with its neighbours that come later in tile order (two pointers walk the sorted tiles: no search).
    {
        std::vector<u8> arms(tiles.size());
        for (u32 i = 0; i < tiles.size(); ++i) arms[i] = arms_at(w, tiles[i]);
        std::size_t far_i = 0; // (the next row's pointer)
        for (u32 i = 0; i < tiles.size(); ++i) {
            const u32 ti = tiles[i];
            for (u8 e = 0; e < 4; ++e) {
                u32 nb = 0;
                if ((arms[i] & (1u << e)) == 0 || !neighbour(m, ti, e, nb) || nb < ti) continue;
                std::size_t j = 0;
                if (nb == ti + 1) {
                    if (i + 1 >= tiles.size() || tiles[i + 1] != nb) continue;
                    j = i + 1;
                } else {
                    while (far_i < tiles.size() && tiles[far_i] < nb) ++far_i;
                    if (far_i >= tiles.size() || tiles[far_i] != nb) continue;
                    j = far_i;
                }
                if ((arms[j] & (1u << ((e + 2) & 3u))) != 0) join(static_cast<i64>(i), static_cast<i64>(j));
            }
        }
    }
    // Bridges and slip-road links join the tiles beyond their ends.
    const auto beyond = [&](i32 hx, i32 hy, u32 h) { // the tile a node leads into, travelling h
        const i32 tx = (2 * hx + kHeadingHx[h]) / 4, ty = (2 * hy + kHeadingHy[h]) / 4;
        return m.has_tile(tx, ty) ? idx(m.tile_index(tx, ty)) : -1;
    };
    for (const RoadBridge& b : m.road_bridges) {
        if (b.pieces == 0) continue;
        i32 ex = 0, ey = 0;
        road_bridge_node(b, b.pieces, ex, ey);
        join(beyond(b.hx, b.hy, (b.heading + 4u) & 7u), beyond(ex, ey, b.heading));
    }
    for (const RoadLink& l : m.road_links)
        if (l.len_mm > 0) join(beyond(l.ax, l.ay, (l.heading + 4u) & 7u), beyond(l.bx, l.by, l.heading));
    w.road_cache.nets.resize(tiles.size());
    for (u32 i = 0; i < tiles.size(); ++i) w.road_cache.nets[i] = {tiles[i], net_find(parent, i)};
    w.road_cache.nets_dirty = false;
    ++w.road_cache.nets_built;
}
// The network of a road tile, or ~0 (none).
u32 net_of(const World& w, u32 ti) {
    const auto& n = w.road_cache.nets;
    const auto it = std::lower_bound(n.begin(), n.end(), std::pair<u32, u32>{ti, 0u});
    return it != n.end() && it->first == ti ? it->second : ~0u;
}
// May a way exist from tile `from` to the goal? (Always yes while the networks are being made again.)
bool goal_reachable(const World& w, u32 from, const Goal& g) {
    if (w.road_cache.nets_dirty) return true;
    const u32 net = net_of(w, from);
    if (net == ~0u) return true;
    const Map& m = w.map;
    const auto close_to = [&](u32 ti) { // the tile itself, or a road beside it (a bay's, a depot's)
        if (net_of(w, ti) == net) return true;
        for (u8 e = 0; e < 4; ++e) {
            u32 nb = 0;
            if (neighbour(m, ti, e, nb) && net_of(w, nb) == net) return true;
        }
        return false;
    };
    if (g.depot != kNoId) {
        const Depot* d = w.depots.get(g.depot);
        return d == nullptr || close_to(d->tile);
    }
    const Station* st = w.stations.get(g.station);
    if (st == nullptr) return true;
    for (const StationPart& p : st->parts)
        if (part_is_road(p.kind) && part_takes(*w.content, p.kind, g.cargo) && close_to(m.tile_index(p.x0, p.y0))) return true;
    return false;
}

// ---- A long way kept short: the steps far ahead packed (RoadVehicle::later) ------------------------------
constexpr u32 kWindowSteps = 128; // steps ahead of the front kept whole
u64 pack_step(const RoadStep& s) {
    return static_cast<u64>(s.tile) | (static_cast<u64>(s.entry & 3u) << 32) | (static_cast<u64>(s.exit & 3u) << 34) | (static_cast<u64>(s.move & 7u) << 36) |
           (static_cast<u64>(s.bridge) << 40);
}
RoadStep unpack_step(const World& w, u64 p) {
    RoadStep s;
    s.tile = static_cast<u32>(p & 0xFFFFFFFFu);
    s.entry = static_cast<u8>((p >> 32) & 3u);
    s.exit = static_cast<u8>((p >> 34) & 3u);
    s.move = static_cast<u8>((p >> 36) & 7u);
    s.bridge = static_cast<u16>((p >> 40) & 0xFFFFu);
    s.len = kMoveLenMm[s.move];
    const Map& m = w.map;
    if (s.bridge != 0 && s.move != kMoveLink && s.bridge <= m.road_bridges.size()) { // on a deck: its height at the piece's middle
        const RoadBridge& b = m.road_bridges[s.bridge - 1u];
        const i32 step = (b.heading & 1) != 0 ? kDiagonalMm : kStraightMm;
        for (i32 k = 0; k < b.pieces; ++k) {
            i32 x0 = 0, y0 = 0, x1 = 0, y1 = 0;
            road_bridge_node(b, k, x0, y0);
            road_bridge_node(b, k + 1, x1, y1);
            if (static_cast<u32>(m.tile_index((x0 + x1) / 4, (y0 + y1) / 4)) == s.tile) {
                s.deck_mm = road_bridge_z_mm(b, k * step + step / 2);
                break;
            }
        }
    } else if (s.move != kMoveLink && s.tile < m.tile_count()) {
        const Tile& t = m.tile_at(s.tile);
        if ((t.flags & kTileRoadDeck) != 0) s.deck_mm = t.bridge_level * 1000;
        else if (t.road == 0)
            if (const u64* tb = bridge_at(w, s.tile)) s.deck_mm = static_cast<i32>(*tb & 0xFF) * 1000;
    }
    return s;
}
// Keeps kWindowSteps whole ahead of the front and packs the rest.
void pack_far(RoadVehicle& v) {
    const std::size_t keep = static_cast<std::size_t>(v.head_idx) + kWindowSteps;
    if (v.path.size() <= keep) return;
    std::vector<u64> more;
    more.reserve(v.path.size() - keep + v.later.size());
    for (std::size_t k = keep; k < v.path.size(); ++k) more.push_back(pack_step(v.path[k]));
    more.insert(more.end(), v.later.begin(), v.later.end());
    v.later = std::move(more);
    v.path.resize(keep);
}
// Takes the next steps of the far part into the path when the front gets within half the window of its end.
void unpack_near(const World& w, RoadVehicle& v) {
    if (v.later.empty() || v.path.size() > static_cast<std::size_t>(v.head_idx) + kWindowSteps / 2) return;
    const std::size_t n = min_of<std::size_t>(v.later.size(), kWindowSteps / 2);
    const std::size_t was = v.path.size();
    for (std::size_t k = 0; k < n; ++k) v.path.push_back(unpack_step(w, v.later[k]));
    v.later.erase(v.later.begin(), v.later.begin() + static_cast<std::ptrdiff_t>(n));
    road_fill_geometry(w.map, v.path, was > 0 ? was - 1 : 0, v.path.size()); // the old last step's exit too
    if (v.goal_idx != kNoId && v.goal_idx < v.path.size()) { // its stop has come into the window
        const RoadStep& gs = v.path[v.goal_idx];
        if (road_step_on_piece(gs)) v.goal_off = max_of(0, gs.len - kStopShortMm);
    }
}

// Plans from the end of the step the front is in. True when a route was found.
bool plan_ahead(World& w, u32 slot, u32 avoid = kNoId) {
    RoadVehicle& v = w.road_vehicles.at(slot);
    const u32 id = w.road_vehicles.id_at(slot);
    if (v.path.empty()) return false;
    if (w.road_cache.states - w.road_cache.states_at_tick > kTickStates) { // this tick's searching is spent: its turn next tick
        v.retry_in = 1;
        return false;
    }
    v.path.resize(v.head_idx + 1);
    v.later.clear();
    v.goal_idx = kNoId;
    Goal g;
    if (!current_goal(w, v, g)) {
        v.reason = WaitReason::NoLine;
        return false;
    }
    g.avoid = avoid;
    const RoadStep& h = v.path[v.head_idx];
    u32 nb = 0;
    bool ok = neighbour(w.map, h.tile, h.exit, nb);
    u32 stop_step = 0;
    i32 stop_off = 0;
    const u8 back = static_cast<u8>((h.exit + 2) & 3u);
    if (ok) {
        // A depot or bay straight ahead (the goal) or a road.
        ok = goal_reachable(w, nb, g) && find_route(w, slot, v, nb, back, road_step_on_piece(h) ? road_step_heading(h) : 8u, g, v.path, stop_step, stop_off);
        if (!ok && w.road_cache.nets_dirty) nets_build(w); // the next ones that cannot get there find out at once
    }
    if (!ok) {
        if (v.reason != WaitReason::NoRoute) world_event(w, EventType::RoadVehicleLost, id, g.station, 0, 0, 0, kModeRoad);
        // Again in 30 s; after a search that ran out (the road networks say it may get there), in 2 minutes.
        const bool long_search = w.road_cache.states - w.road_cache.states_at_tick >= kSearchLimit;
        v.reason = WaitReason::NoRoute;
        v.retry_in = long_search ? kRetryTicks * 4 : kRetryTicks;
        return false;
    }
    v.reason = WaitReason::None;
    v.goal_idx = stop_step;
    // The far part of a long way packed; the lanes' lengths of what is kept, the head's exit too.
    const bool on_piece_goal = road_step_on_piece(v.path[stop_step]);
    pack_far(v);
    road_fill_geometry(w.map, v.path, v.head_idx, v.path.size() + (v.later.empty() ? 0u : 0u));
    if (!v.later.empty() && !v.path.empty()) { // the kept part's last step: its exit kink needs the next one
        RoadStep next = unpack_step(w, v.later.front());
        road_fill_step(w.map, v.path.size() > 1 ? &v.path[v.path.size() - 2] : nullptr, v.path.back(), &next);
    }
    if (v.head_off > v.path[v.head_idx].len) v.head_off = v.path[v.head_idx].len;
    if (stop_step < v.path.size()) {
        const RoadStep& gs = v.path[stop_step];
        v.goal_off = on_piece_goal ? max_of(0, gs.len - kStopShortMm) : stop_off;
    } else {
        v.goal_off = on_piece_goal ? 0 : stop_off; // (set when its step comes near: unpack_near)
    }
    return true;
}

// ---- Moving -----------------------------------------------------------------------

i64 q_of_mm_s(i64 v) { return v * 65536 / kTicksPerSecond; }
i64 allow_q(i64 brake_q, i64 dist_mm, i64 cap_q) { return isqrt64(cap_q * cap_q + 2 * brake_q * max_of<i64>(0, dist_mm) * 65536); }
// The same squared: the caps are folded as squares and rooted once a vehicle a tick.
i64 allow_sq(i64 brake_q, i64 dist_mm, i64 cap_q) { return cap_q * cap_q + 2 * brake_q * max_of<i64>(0, dist_mm) * 65536; }
// An arc's cap, squared, in Q16 mm a tick: lat * r (mm^2/s^2) in those units.
i64 arc_cap_sq(i32 lat_acc, i32 radius_mm) { return static_cast<i64>(lat_acc) * max_of(radius_mm, 500) * 65536 / (kTicksPerSecond * kTicksPerSecond) * 65536; }

void arrive(World& w, u32 slot) {
    RoadVehicle& v = w.road_vehicles.at(slot);
    const u32 id = w.road_vehicles.id_at(slot);
    const RoadStep& h = v.path[v.head_idx];
    v.speed_q = 0;
    v.goal_idx = kNoId;
    if (h.move == kMoveDepotIn) {
        v.state = RoadState::InDepot;
        v.hold = true;
        const Depot* d = road_depot_at(w, h.tile, &v.depot);
        (void)d;
        v.depot_target = kNoId;
        v.path.clear();
        v.head_idx = 0;
        v.head_off = 0;
        world_event(w, EventType::RoadVehicleEnteredDepot, id, v.depot, 0, 0, 0, kModeRoad);
        return;
    }
    u32 sid = kNoId;
    const StationPart* p = part_at(w, h.tile, &sid);
    if (p == nullptr) return;
    v.at_stop = true;
    v.last_station = sid;
    v.stood = 0;
    v.state = RoadState::Loading;
    v.reason = WaitReason::Loading;
    if (h.move == kMoveBay) { // the place it takes in the bay
        bool used[2] = {false, false};
        for (u32 i = 0; i < w.road_vehicles.slot_count(); ++i) {
            if (i == slot || !w.road_vehicles.alive_at(i)) continue;
            const RoadVehicle& o = w.road_vehicles.at(i);
            if (o.state != RoadState::InDepot && !o.path.empty() && o.path[o.head_idx].tile == h.tile && o.path[o.head_idx].move == kMoveBay && o.slot < 2) used[o.slot] = true;
        }
        v.slot = used[0] ? 1 : 0;
    } else {
        v.slot = static_cast<u8>(h.exit == kEdgeN || h.exit == kEdgeE ? 0 : 1); // the kerb going north or east, then south or west
    }
    const Station* st = w.stations.get(sid);
    if (st != nullptr) {
        Town* town = w.towns.get(st->town);
        if (town != nullptr) town->visited = true;
    }
    world_event(w, EventType::RoadVehicleArrived, id, sid, 0, 0, 0, kModeRoad);
}

void depart(World& w, u32 slot) {
    RoadVehicle& v = w.road_vehicles.at(slot);
    const u32 id = w.road_vehicles.id_at(slot);
    v.at_stop = false;
    v.stood = 0;
    v.kerb_odo = !v.path.empty() && road_step_on_piece(v.path[v.head_idx]) ? v.odometer_mm : -1; // pulling out from the kerb
    world_event(w, EventType::RoadVehicleDeparted, id, v.last_station, 0, 0, 0, kModeRoad);
    const Line* line = w.lines.get(v.line);
    if (line != nullptr && !line->stops.empty()) v.next_stop = static_cast<u16>((v.next_stop + 1u) % line->stops.size());
    v.state = RoadState::Starting;
    plan_ahead(w, slot);
}

void trim_history(RoadVehicle& v) {
    i64 left = v.length_mm + kRoadHistoryMm; // its length and 32 m behind it (the screen eases lanes over that)
    u32 k = v.head_idx;
    left -= v.head_off;
    while (left > 0 && k > 0) {
        --k;
        left -= v.path[k].len;
    }
    if (k >= 2) { // keep one step behind the tail (the pose's curve)
        const u32 drop = k - 1;
        v.path.erase(v.path.begin(), v.path.begin() + drop);
        v.head_idx -= drop;
        if (v.goal_idx != kNoId) v.goal_idx -= drop;
    }
}

void maybe_break_down(World& w, u32 slot) {
    RoadVehicle& v = w.road_vehicles.at(slot);
    const TierRules* tier = w.tier_rules();
    u8 mode = tier != nullptr ? tier->breakdowns : 0;
    if (v.owner < kMaxCompanies && w.companies[v.owner].unlimited) mode = 0;
    if (mode == 0 || v.breakdown_stop != 0 || v.breakdown_slow != 0 || v.speed_q == 0) return;
    if ((w.tick + 41u * slot) % 300u != 0) return;
    const u32 chance = static_cast<u32>(1000 - train_reliability(w, v)) / 10;
    if (hash3(static_cast<u32>(w.seed) ^ 0x524F4144u, w.road_vehicles.id_at(slot), w.tick) % 1000u >= chance) return;
    v.breakdown_stop = mode >= 2 ? 300u : 0u; // 10 s on the verge
    v.breakdown_slow = 900u;
    world_event(w, EventType::RoadVehicleBrokeDown, w.road_vehicles.id_at(slot), 0, mode >= 2 ? 1u : 0u, 0, 0, kModeRoad);
}

// Is lane `lane` free beside it: nobody alongside or just behind (as far back as its path still reaches), and
// nobody within `ahead_mm` ahead going slower than it?
bool lane_free(const World& w, const RoadVehicle& v, u32 slot, const std::vector<Occ>& occ, u8 lane, i64 ahead_mm) {
    i32 lead_q = 0;
    u32 lead = kNoId;
    const i32 ahead = obstacle_ahead(w.map, v, slot, occ, &lead, &lead_q, lane, ahead_mm + 1000);
    if (ahead >= 0 && (ahead < 2 * kRoadMinGapMm || (ahead < ahead_mm && lead_q < v.speed_q))) return false;
    i64 left = v.length_mm + 12000; // alongside and 12 m behind its tail
    for (u32 k = v.head_idx + 1; k-- > 0 && left > 0;) {
        const RoadStep& s = v.path[k];
        if (!in_lanes(s.move) || s.len == 0) continue;
        const i32 hi = k == v.head_idx ? v.head_off : s.len;
        const i32 lo = static_cast<i32>(max_of<i64>(0, hi - left));
        left -= hi - lo;
        const i32 mid = s.len / 2;
        for (int h = 0; h < 2; ++h) {
            const i32 a = h == 0 ? lo : max_of(lo, mid) - mid, b = h == 0 ? min_of(hi, mid) : hi - mid;
            if (b <= a && !(h == 0 && lo < mid)) continue;
            const u64 key = lane_key(s.tile, h == 0 ? s.entry : s.exit, static_cast<u8>(h), lane);
            const i32 ua = a * 8000 / s.len, ub = b * 8000 / s.len;
            for (auto it = std::lower_bound(occ.begin(), occ.end(), Occ{key, -1, 0, 0}); it != occ.end() && it->key == key; ++it)
                if (it->slot != slot && it->a < ub && it->b > ua) return false;
        }
    }
    return true;
}

// On a motorway (docs/mechanics/14 8.5): out to the next lane when held up by a slower vehicle and it is free; back
// in when the lane inside is free well ahead; to the outer lane before it leaves the motorway. A change takes 3 s.
void change_lane(World& w, u32 slot, const std::vector<Occ>& occ, i32 ob, i32 lead_q, i64 vmax) {
    RoadVehicle& v = w.road_vehicles.at(slot);
    if (v.mlane_t > 0) --v.mlane_t;
    if (v.path.empty()) return;
    const RoadStep& hs = v.path[v.head_idx];
    const i32 gen = road_step_motorway(w.map, hs);
    if (gen < 0) { // off the motorway: no lanes
        v.mlane = 0;
        v.mlane_from = 0;
        v.mlane_t = 0;
        return;
    }
    if (v.mlane_t > 0) return;
    const i32 n = kMotorwayLanes[clamp_of(gen, 0, 3)];
    if (v.mlane >= n) v.mlane = static_cast<u8>(n - 1);
    // Leaving the motorway within 500 m (a slip road, its end)?
    bool leaving = false;
    i64 d = -v.head_off;
    for (u32 k = v.head_idx; k < v.path.size() && d < 500000 && !leaving; ++k) {
        leaving = road_step_motorway(w.map, v.path[k]) < 0;
        d += v.path[k].len;
    }
    const i64 cap_q = q_of_mm_s(min_of<i64>(vmax, road_speed_mm_s(make_road(kRoadMotorway, 0, gen))));
    i32 target = v.mlane;
    i64 need = 0;
    if (leaving) {
        if (v.mlane > 0) target = v.mlane - 1, need = 20000;
    } else if (ob >= 0 && ob < 100000 && static_cast<i64>(lead_q) * 100 < cap_q * 85 && v.mlane + 1 < n) {
        target = v.mlane + 1, need = 60000;
    } else if (v.mlane > 0 && (ob < 0 || ob > 150000)) {
        target = v.mlane - 1, need = 150000;
    }
    if (target == v.mlane || !lane_free(w, v, slot, occ, static_cast<u8>(target), need)) return;
    v.mlane_from = v.mlane;
    v.mlane = static_cast<u8>(target);
    v.mlane_t = kLaneChangeTicks;
}

void step_one(World& w, u32 slot, const std::vector<Occ>& occ, const std::vector<Box>& boxes, const std::vector<Wait>& waits) {
    RoadVehicle& v = w.road_vehicles.at(slot);
    const u32 id = w.road_vehicles.id_at(slot);
    v.last_move_q = 0;
    const VehicleType* vt = v.vehicles.empty() ? nullptr : &w.content->vehicles[v.vehicles[0]];
    if (vt == nullptr) return;
    if (v.state == RoadState::InDepot) {
        if (v.hold) return;
        Goal g;
        if (!current_goal(w, v, g)) {
            v.reason = WaitReason::NoLine;
            return;
        }
        if (v.retry_in > 0) {
            --v.retry_in;
            return;
        }
        const Depot* d = w.depots.get(v.depot);
        if (d == nullptr) return;
        u32 front = 0;
        if (!neighbour(w.map, d->tile, d->entry, front)) return;
        // (Nobody else is coming out of this door: road_vehicles_step lets only the first waiting try, when it is free.)
        bool busy = false;
        // Anybody on the tile in front, in any lane: wait before looking for a way.
        {
            const u64 k0 = static_cast<u64>(front) << 6, k1 = static_cast<u64>(front + 1) << 6;
            const auto it = std::lower_bound(occ.begin(), occ.end(), Occ{k0, -1, 0, 0});
            busy = it != occ.end() && it->key < k1;
        }
        if (busy) {
            v.reason = WaitReason::TrackOccupied;
            v.retry_in = 10;
            return;
        }
        v.path.clear();
        v.path.push_back(make_step(w, d->tile, d->entry, d->entry, kMoveDepotOut));
        v.head_idx = 0;
        v.head_off = 0;
        v.frac_q = 0;
        v.speed_q = 0;
        if (!plan_ahead(w, slot)) {
            v.path.clear();
            return;
        }
        // The lane it pulls into is clear, and so is the lane that runs into it there (traffic coming along).
        if (v.path.size() > 1 && v.path[1].tile == front) {
            const u8 out = v.path[1].exit;
            const u64 into = lane_key(front, out, 1);
            const u64 along = lane_key(front, static_cast<u8>((out + 2) & 3u), 0);
            const u64 k0 = static_cast<u64>(front) << 6, k1 = static_cast<u64>(front + 1) << 6;
            for (auto it = std::lower_bound(occ.begin(), occ.end(), Occ{k0, -1, 0, 0}); it != occ.end() && it->key < k1 && !busy; ++it)
                busy = it->key == into || it->key == along || ((it->key >> 1) & 3u) == d->entry;
        }
        if (busy) {
            v.path.clear();
            v.goal_idx = kNoId;
            v.reason = WaitReason::TrackOccupied;
            v.retry_in = 10;
            return;
        }
        v.state = RoadState::LeavingDepot;
        v.ever_left = true;
        world_event(w, EventType::RoadVehicleLeftDepot, id, v.depot, 0, 0, 0, kModeRoad);
        return;
    }
    if (v.at_stop) {
        ++v.stood;
        if (v.stood % kTicksPerSecond == 1) carrier_exchange(w, v, id, kModeRoad, v.next_stop);
        if ((v.stood >= kDwellMin && !v.loaded_last_step) || v.stood >= kDwellMax) depart(w, slot);
        return;
    }
    // Standing in a queue it looks again every fourth tick (a driver's moment to react; most of a jam's cost).
    if (v.state == RoadState::Queued && v.speed_q == 0 && ((w.tick + slot) & 3u) != 0) {
        v.last_move_q = 0;
        ++v.still;
        return;
    }
    maybe_break_down(w, slot);
    if (v.breakdown_stop > 0) {
        --v.breakdown_stop;
        v.speed_q = 0;
        v.state = RoadState::BrokenDown;
        v.reason = WaitReason::BrokenDown;
        return;
    }
    // Plans: none yet, or what it planned is gone.
    if (v.retry_in > 0) --v.retry_in;
    // (A way that a change of the roads cut is dropped there and then: road_vehicles_on_road_change.)
    if (v.goal_idx == kNoId && v.retry_in == 0) plan_ahead(w, slot);
    unpack_near(w, v);

    const i64 brake_q = q_of_mm_s(max_of(vt->brake_mm_s2, 500)) / kTicksPerSecond;
    const i32 lat = lat_acc_of(*vt);
    i64 vmax = vt->max_speed_mm_s > 0 ? vt->max_speed_mm_s : 13889;
    if (v.breakdown_slow > 0) {
        vmax /= 2;
        --v.breakdown_slow;
    }
    const i64 v_now = v.speed_q;
    i64 allow_s = q_of_mm_s(vmax) * q_of_mm_s(vmax); // squared until the end
    i64 hard = 1LL << 40; // never move further than this (mm)
    bool held_by_vehicle = false, held_by_crossing = false;
    // Caps of the steps ahead, the goal, the end of the plan, a full bay, a closed crossing.
    i64 dist = 0;
    // Its front standing on the line of traffic lights (a plan made while it waited starts with the junction's step at 0):
    // it stays until its arm shows green (night 5, docs/mechanics/14 section 9).
    if (v.head_idx < v.path.size() && v.head_off == 0 && v.still < kJamTicks && in_lanes(v.path[v.head_idx].move) && v.path[v.head_idx].bridge == 0 &&
        is_junction(w.map, v.path[v.head_idx].tile)) {
        const Map& lm = w.map;
        const RoadStep& hs = v.path[v.head_idx];
        const i32 jx = lm.tile_x(hs.tile), jy = lm.tile_y(hs.tile);
        if (road_junction_kind(lm, jx, jy) == RoadJunctionKind::Lights && road_lights_state(jx, jy, hs.entry, w.tick) != 2) {
            hard = 0;
            held_by_vehicle = true;
        }
    }
    for (u32 k = v.head_idx; k < v.path.size(); ++k) {
        const RoadStep& s = v.path[k];
        const i64 from = k == v.head_idx ? v.head_off : 0;
        if (k != v.head_idx) {
            if (dist > (v_now * v_now) / max_of<i64>(1, 2 * brake_q * 65536) + 16000) break;
            if (s.move == kMoveBay && v.goal_idx == k && place_taken(w, s.tile, s.entry, true, slot)) {
                hard = min_of(hard, dist);
                held_by_vehicle = true;
            }
            if (s.bridge == 0 && static_cast<const Map&>(w.map).tile_at(s.tile).track != 0 && crossing_closed(w, s.tile)) {
                hard = min_of(hard, dist - 500);
                held_by_crossing = true;
            }
            // Joining a motorway from a slip road's link: it gives way to whoever comes along the outer lane within
            // 50 m behind where it joins (docs/mechanics/14 8.8).
            if (k == v.head_idx + 1 && v.path[v.head_idx].move == kMoveLink && road_step_motorway(w.map, s) >= 0 && v.still < kJamTicks) {
                const Map& m = w.map;
                const u32 h = road_step_heading(s);
                bool busy = false;
                i32 tx = m.tile_x(s.tile), ty = m.tile_y(s.tile);
                for (int q = 0; q < 7 && !busy; ++q) { // its tile and six behind it, along the motorway
                    if (!m.has_tile(tx, ty)) break;
                    const u32 ti = m.tile_index(tx, ty);
                    for (const u64 key : {lane_key(ti, s.entry, 0, 0), lane_key(ti, s.exit, 1, 0)}) {
                        const auto it = std::lower_bound(occ.begin(), occ.end(), Occ{key, -1, 0, 0});
                        busy = busy || (it != occ.end() && it->key == key && it->slot != slot);
                    }
                    tx -= kHeadingHx[h] / ((h & 1) != 0 ? 1 : 2);
                    ty -= kHeadingHy[h] / ((h & 1) != 0 ? 1 : 2);
                }
                if (busy) {
                    hard = min_of(hard, dist);
                    held_by_vehicle = true;
                }
            }
            // A junction (the box rule, docs/mechanics/14 8.3): it waits at the line while another is in it on a
            // movement that crosses its own, while another waiting at a line for a crossing movement came first,
            // and while there is no room beyond the box for all of it.
            if (k == v.head_idx + 1 && in_lanes(s.move) && s.bridge == 0 && is_junction(w.map, s.tile)) {
                bool wait = false;
                const u16 road = static_cast<const Map&>(w.map).tile_at(s.tile).road;
                if (v.still < kJamTicks) {
                    for (auto it = std::lower_bound(boxes.begin(), boxes.end(), Box{s.tile, 0, 0, 0, 0}); it != boxes.end() && it->tile == s.tile && !wait; ++it)
                        wait = it->slot != slot && road_movements_conflict(road, s.entry, s.exit, it->entry, it->exit);
                    for (auto it = std::lower_bound(waits.begin(), waits.end(), Wait{s.tile, 0, 0, 0, 0}); it != waits.end() && it->tile == s.tile && !wait; ++it)
                        wait = it->slot != slot && road_movements_conflict(road, s.entry, s.exit, it->entry, it->exit) &&
                               (it->still > v.still || (it->still == v.still && it->slot < slot));
                }
                // Traffic lights (night 5, docs/mechanics/14 section 9): it waits at the line unless its arm shows green.
                if (!wait && v.still < kJamTicks) {
                    const Map& lm = w.map;
                    const i32 jx = lm.tile_x(s.tile), jy = lm.tile_y(s.tile);
                    if (road_junction_kind(lm, jx, jy) == RoadJunctionKind::Lights && road_lights_state(jx, jy, s.entry, w.tick) != 2) wait = true;
                }
                u32 lead = kNoId;
                const i32 ahead = obstacle_ahead(w.map, v, slot, occ, &lead);
                const i64 room = dist + s.len + v.length_mm + kRoadMinGapMm; // all of it clear of the box beyond it
                if (ahead >= 0 && ahead > dist && ahead < room && (v.goal_idx == kNoId || v.goal_idx > k)) wait = true;
                if (wait) {
                    hard = min_of(hard, dist);
                    held_by_vehicle = true;
                }
            }
        }
        allow_s = min_of(allow_s, allow_sq(brake_q, dist, q_of_mm_s(step_cap_mm_s(w, s))));
        if (s.rmin_mm > 0) { // its arcs, where they are
            i32 in_end = 0, out_start = 0;
            step_arcs(s, in_end, out_start);
            const i64 cap2 = arc_cap_sq(lat, s.rmin_mm);
            if (in_end > from) allow_s = min_of(allow_s, cap2 + 2 * brake_q * dist * 65536);
            if (out_start < s.len) allow_s = min_of(allow_s, cap2 + 2 * brake_q * (dist + max_of<i64>(0, out_start - from)) * 65536);
        }
        if (v.goal_idx == k) hard = min_of<i64>(hard, dist + v.goal_off - from);
        dist += s.len - from;
    }
    if ((v.goal_idx == kNoId || v.goal_idx >= v.path.size()) && v.later.empty()) hard = min_of(hard, dist); // the end of what it has planned
    u32 who = kNoId;
    i32 lead_q = 0;
    const i32 ob = obstacle_ahead(w.map, v, slot, occ, &who, &lead_q);
    change_lane(w, slot, occ, ob, lead_q, vmax);
    if (ob >= 0) {
        // Never closer than the gap; a stopped vehicle waits until the gap has grown (no creep and stop);
        // and it follows smoothly: it may go as fast as lets it stop behind the one ahead, that one going on.
        const i64 room = ob - kRoadMinGapMm - (v_now == 0 ? kRestartGapMm : 0);
        if (room < hard) {
            hard = max_of<i64>(0, room);
            held_by_vehicle = true;
        }
        allow_s = min_of(allow_s, allow_sq(brake_q, max_of<i64>(0, ob - kRoadMinGapMm), max_of<i64>(0, lead_q)));
    }
    hard = clamp_of<i64>(hard, 0, 1 << 20); // (a kilometre: the square root below stays in range)
    allow_s = min_of(allow_s, allow_sq(brake_q, hard, 0));
    const i64 allow = isqrt64(allow_s);
    // Power: the tractive effort, then the power at speed.
    const i64 v_mm_s = v_now * kTicksPerSecond / 65536;
    const i64 mass = max_of(vt->mass_kg, 500);
    const i64 a_mm_s2 = min_of<i64>(static_cast<i64>(max_of(vt->tractive_n, 1000)) * 1000 / mass, static_cast<i64>(vt->power_w) * 1000000 / (mass * max_of<i64>(v_mm_s, 2000)));
    const i64 acc_q = q_of_mm_s(max_of<i64>(a_mm_s2, 100)) / kTicksPerSecond;
    i64 v_new = min_of(v_now + acc_q, allow);
    v_new = max_of<i64>(v_new, 0);
    i64 total = v_new + v.frac_q;
    i64 move = total >> 16;
    if (move >= hard) {
        move = hard;
        total = move << 16;
        v_new = min_of(v_new, allow_q(brake_q, 0, 0));
        if (move == 0) v_new = 0;
    }
    v.frac_q = static_cast<u32>(total & 0xFFFF);
    v.speed_q = static_cast<i32>(v_new);
    v.last_move_q = static_cast<i32>(min_of<i64>(total, 0x7FFFFFFF) - static_cast<i64>(v.frac_q) + 0);
    v.last_move_q = static_cast<i32>(move << 16);
    v.odometer_mm += move;
    v.head_off += static_cast<i32>(move);
    while (v.head_idx + 1 < v.path.size() && v.head_off >= v.path[v.head_idx].len) {
        v.head_off -= v.path[v.head_idx].len;
        ++v.head_idx;
    }
    if (v.head_off > v.path[v.head_idx].len) v.head_off = v.path[v.head_idx].len;
    if (move > 0) v.still = 0;
    else if (!held_by_crossing) ++v.still;
    // Held up long away from its goal: another way, if there is a reasonable one (docs/mechanics/14 4.7).
    if (move == 0 && held_by_vehicle && v.still >= kReplanTicks && v.still < kReplanTicks + 4 && v.head_idx + 2 < v.path.size() && (v.goal_idx == kNoId || v.goal_idx > v.head_idx + 8))
        plan_ahead(w, slot, v.path[v.head_idx + 2].tile);
    if (v.state == RoadState::LeavingDepot && v.head_idx > 0) {
        v.state = RoadState::Driving;
        v.depot = kNoId;
    }
    if (v.state != RoadState::LeavingDepot) {
        if (move == 0 && held_by_crossing) v.state = RoadState::Crossing;
        else if (move == 0 && held_by_vehicle) v.state = RoadState::Queued;
        else if (move == 0 && v.reason == WaitReason::NoRoute) v.state = RoadState::NoRoute;
        else if (move == 0 && v.goal_idx == kNoId) v.state = RoadState::Idle;
        else if (v_new < v_now) v.state = RoadState::Braking;
        else if (v_new < q_of_mm_s(2500)) v.state = RoadState::Starting;
        else v.state = RoadState::Driving;
    }
    v.reason = v.state == RoadState::Queued ? WaitReason::TrackOccupied : (v.state == RoadState::NoRoute ? WaitReason::NoRoute : WaitReason::None);
    if (v.goal_idx == v.head_idx && v.head_off >= v.goal_off) arrive(w, slot);
    if (v.state != RoadState::InDepot) trim_history(v);
}

} // namespace roadveh_impl

void road_vehicles_step(World& w) {
    using namespace roadveh_impl;
    if (w.road_cache.curves_dirty) { // (the towns' growth since)
        w.map.rebuild_road_curves();
        w.road_cache.curves_dirty = false;
    }
    if (w.road_vehicles.slot_count() == 0) return;
    refresh_bridges(w);
    // Where everyone is at the start of the tick: who follows whom does not depend on the order.
    std::vector<Occ> occ;
    std::vector<Box> boxes;
    std::vector<Wait> waits;
    for (u32 i = 0; i < w.road_vehicles.slot_count(); ++i)
        if (w.road_vehicles.alive_at(i)) {
            register_vehicle(w.map, w.road_vehicles.at(i), i, occ);
            register_boxes(w, w.road_vehicles.at(i), i, boxes);
            register_wait(w, w.road_vehicles.at(i), i, waits);
        }
    std::sort(occ.begin(), occ.end());
    std::sort(boxes.begin(), boxes.end());
    std::sort(waits.begin(), waits.end());
    w.road_cache.states_at_tick = w.road_cache.states;
    // The stop places held, and per depot the doors in use and the first vehicle waiting to come out (in slot order:
    // the others wait their turn without looking for a way, which is what costs).
    auto& pl = w.road_cache.places;
    pl.clear();
    std::vector<u32> doors;              // depot tiles whose door a vehicle is coming out of
    std::vector<std::pair<u32, u32>> first; // (depot id, slot) of the first waiting at each
    for (u32 i = 0; i < w.road_vehicles.slot_count(); ++i) {
        if (!w.road_vehicles.alive_at(i)) continue;
        const RoadVehicle& v = w.road_vehicles.at(i);
        if (v.state == RoadState::InDepot) {
            if (!v.hold && (first.empty() || first.back().first != v.depot || true)) first.push_back({v.depot, i});
            continue;
        }
        if (v.path.empty()) continue;
        const RoadStep& h = v.path[v.head_idx];
        if (h.move == kMoveBay) pl.push_back({place_key(h.tile, 0, true), i});
        else if (v.at_stop) pl.push_back({place_key(h.tile, h.exit, false), i});
        if (v.head_idx <= 1 && v.path[0].move == kMoveDepotOut) doors.push_back(v.path[0].tile);
    }
    std::sort(pl.begin(), pl.end());
    std::sort(doors.begin(), doors.end());
    std::sort(first.begin(), first.end()); // by depot, then the lowest slot first
    w.road_cache.places_tick = w.tick;
    for (u32 i = 0; i < w.road_vehicles.slot_count(); ++i) {
        if (!w.road_vehicles.alive_at(i)) continue;
        const RoadVehicle& v = w.road_vehicles.at(i);
        if (v.state == RoadState::InDepot) {
            if (v.hold) continue;
            const auto it = std::lower_bound(first.begin(), first.end(), std::pair<u32, u32>{v.depot, 0u});
            const Depot* d = w.depots.get(v.depot);
            if (it == first.end() || it->second != i || (d != nullptr && std::binary_search(doors.begin(), doors.end(), d->tile))) {
                w.road_vehicles.at(i).reason = WaitReason::TrackOccupied; // its turn at the door comes
                continue;
            }
        }
        // Where it stands before and after its step: the places index follows it.
        const auto where = [&](const RoadVehicle& r) -> u64 {
            if (r.state == RoadState::InDepot || r.path.empty()) return ~0ull;
            const RoadStep& h = r.path[r.head_idx];
            return h.move == kMoveBay ? place_key(h.tile, 0, true) : (r.at_stop ? place_key(h.tile, h.exit, false) : ~0ull - 1);
        };
        const u64 before = where(v);
        step_one(w, i, occ, boxes, waits);
        if (!w.road_vehicles.alive_at(i)) continue;
        const u64 after = where(w.road_vehicles.at(i));
        if (after == before) continue;
        if (before < ~0ull - 1) {
            const auto it = std::lower_bound(pl.begin(), pl.end(), std::pair<u64, u32>{before, i});
            if (it != pl.end() && it->first == before && it->second == i) pl.erase(it);
        }
        if (after < ~0ull - 1) pl.insert(std::upper_bound(pl.begin(), pl.end(), std::pair<u64, u32>{after, i}), {after, i});
    }
}

void road_vehicles_on_road_change(World& w, bool only_added) {
    using namespace roadveh_impl;
    w.road_cache.nets_dirty = true;
    ++w.road_cache.road_changes;
    // A curve applies only while its staircase is all road: walk them again (a town's growth: at most once a tick,
    // the rest at the next tick's start).
    if (!w.map.road_curves.empty()) {
        if (w.defer_yards) { // a map being made: walked once at its end (region_impl::Gen::finish)
            w.road_cache.curves_dirty = true;
        } else if (!only_added || w.road_cache.curves_tick != w.tick) {
            w.map.rebuild_road_curves();
            w.road_cache.curves_tick = w.tick;
            w.road_cache.curves_dirty = false;
        } else {
            w.road_cache.curves_dirty = true;
        }
    }
    if (only_added) return; // nothing a vehicle drives on went (those with no way look again within 30 s)
    for (u32 i = 0; i < w.road_vehicles.slot_count(); ++i) {
        if (!w.road_vehicles.alive_at(i)) continue;
        RoadVehicle& v = w.road_vehicles.at(i);
        if (v.state == RoadState::InDepot || v.at_stop) continue;
        bool cut = false;
        for (u32 k = v.head_idx + 1; k < v.path.size() && !cut; ++k) cut = !step_valid(w, v.path[k]);
        for (std::size_t k = 0; k < v.later.size() && !cut; ++k) cut = !step_valid(w, unpack_step(w, v.later[k]));
        if (cut) {
            v.path.resize(v.head_idx + 1);
            v.later.clear();
            v.goal_idx = kNoId;
            v.retry_in = 0;
        }
        if (v.reason == WaitReason::NoRoute) v.retry_in = 0;
    }
}

void road_vehicles_close_month(World& w) {
    for (u32 i = 0; i < w.road_vehicles.slot_count(); ++i) {
        if (!w.road_vehicles.alive_at(i)) continue;
        RoadVehicle& v = w.road_vehicles.at(i);
        if (v.state != RoadState::InDepot && v.owner < kMaxCompanies && !w.companies[v.owner].unlimited) {
            i64 year = 0;
            for (const u16 t : v.vehicles) year += w.content->vehicles[t].running_cost;
            const i32 past = train_life_permille(w, v) - 1000;
            if (past > 0) {
                const VehicleType* e = train_engine(w, v);
                const i64 years_past = static_cast<i64>(past) * (e != nullptr ? e->life_years : 30) / 1000;
                year = year * (1000 + min_of<i64>(1000, 30 * years_past)) / 1000;
            }
            const TierRules* tr = w.tier_rules();
            const i64 cost = (tr != nullptr ? scale_permille(year, tr->running_permille) : year) / 12;
            Company& co = w.companies[v.owner];
            co.money -= cost;
            co.month.running += cost;
            co.total.running += cost;
            v.month.cost += cost;
            if (Line* line = w.lines.get(v.line)) line->month.cost += cost;
        }
        v.last_month = v.month;
        v.month = MoneyPair();
    }
}

} // namespace wb
