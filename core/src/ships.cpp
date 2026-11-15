// Ships: quays, shipyards, buying, routing over water, movement, locks at work, berthing
// (docs/mechanics/15-water.md 4.3 to 4.6, docs/core/api.md 22).
#include <algorithm>

#include "sim_internal.h"
#include "water_internal.h"
#include "wb/water.h"

namespace wb {

namespace build_impl {
void problem(Plan& p, Err code, i32 x, i32 y, i32 item, i32 n1, i32 n2);
void finish_money(const World& w, const Command& c, Plan& plan);
void book_construction(World& w, u8 company, i64 cost);
void keep_undo(World& w, UndoRecord& rec, const Command& c, i64 money);
void clear_loose_objects(World& w, std::vector<u32> tiles, UndoRecord* rec);
} // namespace build_impl

namespace ships_impl {

using build_impl::problem;

constexpr i32 kCanalSpeedMmS = 2222;   // 8 km/h on canals and in locks
constexpr i32 kChamberSpeedMmS = 1000; // into a lock's chamber
constexpr i32 kAccelMmS2 = 100;        // 0.1 m/s^2
constexpr i32 kBrakeMmS2 = 200;
constexpr i32 kBerthGapMm = 300;
constexpr u32 kRetryTicks = 5 * kTicksPerSecond;
constexpr u32 kMinDwell = 5 * kTicksPerSecond;
constexpr u32 kMaxDwell = 180 * kTicksPerSecond;
constexpr u32 kTurnTicksHalf = 12 * kTicksPerSecond;     // half a turn, a small ship
constexpr u32 kTurnTicksHalfLong = 30 * kTicksPerSecond; // a ship over 60 m

i64 isqrt64(i64 v) {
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

// The direction of (dx, dy) in 65536ths of a turn, counter-clockwise from east (whole numbers:
// atan by a polynomial, at most about 0.03 degrees off).
u16 angle_of(i64 dx, i64 dy) {
    if (dx == 0 && dy == 0) return 0;
    const i64 ax = abs_of(dx), ay = abs_of(dy);
    const bool swap = ay > ax;
    const i64 num = swap ? ax : ay, den = swap ? ay : ax;
    const i64 t = num * 65536 / den; // tan in Q16, 0..65536
    // atan(t) in 65536ths of a turn: t * 8192 + 0.2447 t (1 - t) * 10430 + 0.0663 t (1 - t^2)... simple form:
    // atan(t) ~ pi/4 t + 0.273 t (1 - t) (radians), times 65536 / (2 pi).
    const i64 a = (t * 8192 >> 16) + ((t * (65536 - t) >> 16) * 2848 >> 16);
    i64 ang = swap ? 16384 - a : a; // first octant pair
    if (dx < 0) ang = 32768 - ang;
    if (dy < 0) ang = 65536 - ang;
    return static_cast<u16>(ang & 0xFFFF);
}

i32 angle_diff(u16 to, u16 from) { return static_cast<i16>(static_cast<u16>(to - from)); } // -32768..32767

const VehicleType* ship_type(const World& w, const Ship& s) {
    return s.vehicles.empty() || s.vehicles[0] >= w.content->vehicles.size() ? nullptr : &w.content->vehicles[s.vehicles[0]];
}

i32 tile_of_mm(i32 mm) { return mm >= 0 ? mm / kTileMm : -1; }

// ---- What water a ship may use --------------------------------------------------------------

struct Hull {
    i32 length_mm = 20000;
    i32 beam_mm = 4000;
    u8 waters = kWaterCanal;
};

Hull hull_of(const VehicleType* vt) {
    Hull h;
    if (vt == nullptr) return h;
    h.length_mm = max_of(vt->length_mm, 1000);
    h.beam_mm = max_of(vt->beam_mm, 1000);
    h.waters = vt->waters == 0 ? static_cast<u8>(kWaterCanal) : vt->waters;
    return h;
}

// Room under a bridge for this ship (a canal boat needs 2 m over the water, anything bigger 7 m).
bool clears_deck(const Tile& t, const Hull& h) {
    const i32 deck = deck_level(t);
    return deck == kNoWater || deck - t.water_level >= (h.waters > kWaterCanal || h.beam_mm > kCanalBeamMm ? kAirDraftShip : kAirDraftCanal);
}

bool tile_takes(const World& w, const Hull& h, i32 x, i32 y) {
    const Map& m = w.map;
    const u8 cls = water_class(m, x, y);
    if (cls == kWaterNone) return false;
    const Tile& t = m.tile(x, y);
    if (!clears_deck(t, h)) return false;
    const u8 k = water_work(t);
    if (k == kWorkCanal || k == kWorkLock) {
        if (h.beam_mm > kCanalBeamMm || h.waters > kWaterCanal) return false;
        if (k == kWorkLock) {
            const i32 li = lock_index_at(w, x, y);
            if (li < 0) return false;
            if (h.length_mm > w.locks[static_cast<std::size_t>(li)].length * kTileMm - 2000) return false;
        }
        return true;
    }
    return cls >= h.waters;
}

// May a ship go from tile a to its neighbour b (dx, dy in -1..1)?
bool step_ok(const World& w, const Hull& h, i32 ax, i32 ay, i32 bx, i32 by) {
    const Map& m = w.map;
    if (!m.has_tile(bx, by) || !tile_takes(w, h, bx, by)) return false;
    const Tile& a = m.tile(ax, ay);
    const Tile& b = m.tile(bx, by);
    const bool al = water_work(a) == kWorkLock, bl = water_work(b) == kWorkLock;
    const i32 dx = bx - ax, dy = by - ay;
    if (dx != 0 && dy != 0) { // a diagonal: open water on both sides, no lock, one level
        if (al || bl) return false;
        if (!tile_takes(w, h, ax + dx, ay) || !tile_takes(w, h, ax, ay + dy)) return false;
        if (water_work(m.tile(ax + dx, ay)) == kWorkLock || water_work(m.tile(ax, ay + dy)) == kWorkLock) return false;
        return a.water_level == b.water_level && m.tile(ax + dx, ay).water_level == a.water_level && m.tile(ax, ay + dy).water_level == a.water_level;
    }
    if (!al && !bl) return a.water_level == b.water_level;
    // Into, through or out of a lock: only along its axis, at the level of the end it is entered by.
    const i32 li = lock_index_at(w, al ? ax : bx, al ? ay : by);
    if (li < 0) return false;
    const Lock& l = w.locks[static_cast<std::size_t>(li)];
    const bool along = (dx == kEdgeDx[l.up] && dy == kEdgeDy[l.up]) || (dx == -kEdgeDx[l.up] && dy == -kEdgeDy[l.up]);
    if (!along) return false;
    if (al && bl) return lock_index_at(w, bx, by) == li;
    const i32 outside_level = al ? b.water_level : a.water_level;
    const i32 ox = al ? bx : ax, oy = al ? by : ay;
    const bool low_end = ox == l.x - kEdgeDx[l.up] && oy == l.y - kEdgeDy[l.up];
    const bool high_end = ox == l.x + l.length * kEdgeDx[l.up] && oy == l.y + l.length * kEdgeDy[l.up];
    if (low_end) return outside_level == l.low;
    if (high_end) return outside_level == l.low + l.rise;
    return false;
}

// ---- The search -----------------------------------------------------------------------------

struct SearchNode {
    i64 g = 0;
    u32 parent = kNoId;
    bool closed = false;
};

// The search's nodes by tile: a flat table with open addressing (lookups only, never iterated, so its
// order cannot leak into the result). Grows by doubling; a reference holds until the next new key.
class NodeTable {
public:
    NodeTable() { reset(1u << 12); }
    SearchNode& operator[](u32 key) {
        if ((used_ + 1) * 4 > keys_.size() * 3) grow();
        u32 i = slot(key);
        if (keys_[i] == kNoId) {
            keys_[i] = key;
            vals_[i] = SearchNode();
            ++used_;
        }
        return vals_[i];
    }

private:
    std::vector<u32> keys_;
    std::vector<SearchNode> vals_;
    u32 used_ = 0;
    void reset(std::size_t n) {
        keys_.assign(n, kNoId);
        vals_.assign(n, SearchNode());
        used_ = 0;
    }
    u32 slot(u32 key) const {
        const u32 mask = static_cast<u32>(keys_.size() - 1);
        u32 i = (key * 2654435761u) & mask;
        while (keys_[i] != kNoId && keys_[i] != key) i = (i + 1) & mask;
        return i;
    }
    void grow() {
        std::vector<u32> keys = std::move(keys_);
        std::vector<SearchNode> vals = std::move(vals_);
        reset(keys.size() * 2);
        for (std::size_t k = 0; k < keys.size(); ++k) {
            if (keys[k] == kNoId) continue;
            const u32 i = slot(keys[k]);
            keys_[i] = keys[k];
            vals_[i] = vals[k];
            ++used_;
        }
    }
};

// The cheapest way over the water from tile `start` to any tile of `goals` (sorted tile indices).
// Returns false when there is none; `tiles` from start to the goal reached.
bool search(const World& w, const Hull& h, u32 start, const std::vector<u32>& goals, std::vector<u32>& tiles, i32* why_x = nullptr, i32* why_y = nullptr) {
    const Map& m = w.map;
    tiles.clear();
    if (goals.empty()) return false;
    i32 gx0 = m.width(), gy0 = m.height(), gx1 = -1, gy1 = -1;
    for (const u32 g : goals) {
        gx0 = min_of(gx0, m.tile_x(g));
        gy0 = min_of(gy0, m.tile_y(g));
        gx1 = max_of(gx1, m.tile_x(g));
        gy1 = max_of(gy1, m.tile_y(g));
    }
    const auto heur = [&](i32 x, i32 y) -> i64 {
        const i64 dx = x < gx0 ? gx0 - x : (x > gx1 ? x - gx1 : 0);
        const i64 dy = y < gy0 ? gy0 - y : (y > gy1 ? y - gy1 : 0);
        const i64 lo = min_of(dx, dy), hi = max_of(dx, dy);
        return (hi - lo) * kStraightMm + lo * 11313;
    };
    NodeTable nodes;
    std::vector<std::pair<i64, u32>> open; // (f, tile), a min-heap by f then tile
    const auto cmp = [](const std::pair<i64, u32>& a, const std::pair<i64, u32>& b) { return a.first != b.first ? a.first > b.first : a.second > b.second; };
    nodes[start].g = 0;
    open.emplace_back(heur(m.tile_x(start), m.tile_y(start)), start);
    u32 found = kNoId;
    u32 expanded = 0;
    while (!open.empty() && expanded < 600000) {
        std::pop_heap(open.begin(), open.end(), cmp);
        const u32 cur = open.back().second;
        open.pop_back();
        SearchNode& cn = nodes[cur];
        if (cn.closed) continue;
        cn.closed = true;
        ++expanded;
        if (std::binary_search(goals.begin(), goals.end(), cur)) {
            found = cur;
            break;
        }
        const i32 x = m.tile_x(cur), y = m.tile_y(cur);
        const i64 g = cn.g;
        const u32 par = cn.parent;
        for (i32 dy = -1; dy <= 1; ++dy)
            for (i32 dx = -1; dx <= 1; ++dx) {
                if (dx == 0 && dy == 0) continue;
                if (!step_ok(w, h, x, y, x + dx, y + dy)) continue;
                const u32 nt = m.tile_index(x + dx, y + dy);
                i64 cost = (dx != 0 && dy != 0) ? 11314 : kStraightMm;
                const Tile& t = m.tile(x + dx, y + dy);
                if (water_work(t) == kWorkCanal) cost = cost * 3 / 2;
                if (water_work(t) == kWorkLock && water_work(m.tile(x, y)) != kWorkLock) {
                    const i32 li = lock_index_at(w, x + dx, y + dy);
                    const i32 rise = li >= 0 ? w.locks[static_cast<std::size_t>(li)].rise : 1;
                    cost += static_cast<i64>(rise * 8 + 24) * 2000; // its cycle, in metres it could have sailed
                }
                if (par != kNoId) { // a turn costs a little
                    const i32 pdx = x - m.tile_x(par), pdy = y - m.tile_y(par);
                    if (pdx != dx || pdy != dy) cost += 1500;
                }
                SearchNode& nn = nodes[nt];
                if (nn.closed) continue;
                if (nn.parent != kNoId || nt == start) {
                    if (g + cost >= nn.g) continue;
                }
                nn.g = g + cost;
                nn.parent = cur;
                open.emplace_back(nn.g + heur(x + dx, y + dy), nt);
                std::push_heap(open.begin(), open.end(), cmp);
            }
    }
    if (found == kNoId) {
        if (why_x != nullptr) *why_x = m.tile_x(start);
        if (why_y != nullptr) *why_y = m.tile_y(start);
        return false;
    }
    for (u32 t = found; t != kNoId; t = nodes[t].parent) {
        tiles.push_back(t);
        if (t == start) break;
    }
    std::reverse(tiles.begin(), tiles.end());
    return true;
}

// ---- Quays and berths -------------------------------------------------------------------------

// The water tiles in front of a quay part.
void quay_front(const StationPart& p, std::vector<std::pair<i32, i32>>& out) {
    out.clear();
    for (i32 y = p.y0; y < p.y0 + p.h; ++y)
        for (i32 x = p.x0; x < p.x0 + p.w; ++x) out.emplace_back(x + kEdgeDx[p.rot & 3], y + kEdgeDy[p.rot & 3]);
}

i32 quay_length_mm(const StationPart& p) { return (p.w + p.h - 1) * kTileMm; }

// Where a ship of this beam lies alongside a quay part, `off` mm along it from its first tile's end
// (its middle there), and its heading along the quay.
void berth_point(const StationPart& p, i32 beam_mm, i32 off, i32& x, i32& y, u16& heading) {
    const u8 r = p.rot & 3;
    i32 ex = (p.x0 * kTileMm + (p.x0 + p.w) * kTileMm) / 2;
    i32 ey = (p.y0 * kTileMm + (p.y0 + p.h) * kTileMm) / 2;
    if (r == kEdgeS || r == kEdgeN) ex = p.x0 * kTileMm + off;
    else ey = p.y0 * kTileMm + off;
    const i32 out = kHalfTileMm + kBerthGapMm + beam_mm / 2 - kHalfTileMm; // from the edge into the water
    if (r == kEdgeS) ey = p.y0 * kTileMm - out;
    if (r == kEdgeN) ey = (p.y0 + p.h) * kTileMm + out;
    if (r == kEdgeW) ex = p.x0 * kTileMm - out;
    if (r == kEdgeE) ex = (p.x0 + p.w) * kTileMm + out;
    x = ex;
    y = ey;
    heading = (r == kEdgeS || r == kEdgeN) ? 0 : 16384;
}

// A place alongside the quay for a ship this long: the offset of its middle (mm along the quay), the
// first from the quay's start that no other boat lying there or coming in holds (2 m apart), `prefer`
// when that is free; -1 when the quay is full. A ship longer than the quay lies across its middle.
i32 free_berth(const World& w, u32 station, u8 part, i32 len, u32 me, i32 prefer, bool planned = false) {
    const Station* st = w.stations.get(station);
    if (st == nullptr || part >= st->parts.size()) return -1;
    const i32 lq = quay_length_mm(st->parts[part]);
    const auto free_at = [&](i32 off) {
        for (u32 i = 0; i < w.ships.slot_count(); ++i) {
            if (!w.ships.alive_at(i) || w.ships.id_at(i) == me) continue;
            const Ship& o = w.ships.at(i);
            if (o.quay_station != station || o.quay_part != part || (!o.berth_claimed && !planned)) continue; // (planning: the boats heading there too)
            const VehicleType* vt = ship_type(w, o);
            const i32 olen = vt != nullptr ? vt->length_mm : kTileMm;
            if (abs_of(off - o.berth_off) < (len + olen) / 2 + 2000) return false;
        }
        return true;
    };
    if (len >= lq) return free_at(lq / 2) ? lq / 2 : -1;
    if (prefer >= len / 2 && prefer <= lq - len / 2 && free_at(prefer)) return prefer;
    for (i32 off = len / 2; off <= lq - len / 2; off += 500)
        if (free_at(off)) return off;
    return -1;
}

// A ship gives up what it holds ahead (a lock it called, a place at a quay) when its plans change.
void release_claims(World& w, Ship& s, u32 me) {
    if (s.state == ShipState::InLock) return; // a ship in the chamber goes out first
    for (Lock& l : w.locks)
        if (l.ship == me) l.ship = kNoId;
    s.lock_wait = kNoId;
    if (s.state != ShipState::Berthed) s.berth_claimed = false;
}

bool quay_held_by_other(const World& w, u32 station, u8 part, u32 me) {
    for (u32 i = 0; i < w.ships.slot_count(); ++i) {
        if (!w.ships.alive_at(i) || w.ships.id_at(i) == me) continue;
        const Ship& s = w.ships.at(i);
        if (s.quay_station == station && s.quay_part == part && s.berth_claimed) return true; // alongside, or coming in to it
    }
    return false;
}

} // namespace ships_impl

bool ship_on_tile(const World& w, i32 x, i32 y) {
    for (u32 i = 0; i < w.ships.slot_count(); ++i) {
        if (!w.ships.alive_at(i)) continue;
        const Ship& s = w.ships.at(i);
        if (s.state == ShipState::InDepot || s.route.empty()) continue;
        const ShipPoint& a = s.route[min_of<std::size_t>(s.seg, s.route.size() - 1)];
        const ShipPoint& b = s.route[min_of<std::size_t>(s.seg + 1, s.route.size() - 1)];
        for (const ShipPoint* p : {&a, &b})
            if (abs_of(ships_impl::tile_of_mm(p->x) - x) <= 1 && abs_of(ships_impl::tile_of_mm(p->y) - y) <= 1) return true;
    }
    return false;
}

namespace ships_impl {

// ---- Planning a leg -----------------------------------------------------------------------

// The ship's position now.
void ship_pos(const Ship& s, i32& x, i32& y) {
    if (s.route.empty()) {
        x = y = 0;
        return;
    }
    if (s.seg + 1 >= s.route.size()) {
        x = s.route.back().x;
        y = s.route.back().y;
        return;
    }
    const ShipPoint& a = s.route[s.seg];
    const ShipPoint& b = s.route[s.seg + 1];
    const i64 len = isqrt64(static_cast<i64>(b.x - a.x) * (b.x - a.x) + static_cast<i64>(b.y - a.y) * (b.y - a.y));
    if (len <= 0) {
        x = a.x;
        y = a.y;
        return;
    }
    x = a.x + static_cast<i32>(static_cast<i64>(b.x - a.x) * s.seg_off / len);
    y = a.y + static_cast<i32>(static_cast<i64>(b.y - a.y) * s.seg_off / len);
}

i32 seg_len(const ShipPoint& a, const ShipPoint& b) {
    return static_cast<i32>(isqrt64(static_cast<i64>(b.x - a.x) * (b.x - a.x) + static_cast<i64>(b.y - a.y) * (b.y - a.y)));
}

const Depot* water_depot(const World& w, u32 id) {
    const Depot* d = w.depots.get(id);
    return d != nullptr && d->mode == kModeWater ? d : nullptr;
}

// The leg's points from the tiles found: corners, a lock's wait and chamber, the end.
void points_from_tiles(const World& w, const std::vector<u32>& tiles, i32 sx, i32 sy, std::vector<ShipPoint>& pts) {
    const Map& m = w.map;
    pts.clear();
    ShipPoint st;
    st.x = sx;
    st.y = sy;
    st.kind = kPointStart;
    pts.push_back(st);
    const auto centre = [&](u32 t, u8 kind) {
        ShipPoint p;
        p.x = m.tile_x(t) * kTileMm + kHalfTileMm;
        p.y = m.tile_y(t) * kTileMm + kHalfTileMm;
        p.kind = kind;
        return p;
    };
    for (std::size_t i = 1; i < tiles.size(); ++i) {
        const u32 t = tiles[i];
        const bool lock_here = water_work(m.tile_at(t)) == kWorkLock;
        const bool lock_before = water_work(m.tile_at(tiles[i - 1])) == kWorkLock;
        if (lock_here && !lock_before) {
            const i32 li = lock_index_at(w, m.tile_x(t), m.tile_y(t));
            const Lock& l = w.locks[static_cast<std::size_t>(li)];
            ShipPoint wait = centre(tiles[i - 1], kPointLockWait);
            wait.lock = l.id;
            if (i - 1 == 0) { // it starts at the gate: wait where it is
                pts[0].kind = kPointLockWait;
                pts[0].lock = l.id;
            } else {
                pts.push_back(wait);
            }
            ShipPoint ch;
            ch.kind = kPointChamber;
            ch.lock = l.id;
            ch.x = (l.x * kTileMm + kHalfTileMm + (l.x + (l.length - 1) * kEdgeDx[l.up]) * kTileMm + kHalfTileMm) / 2;
            ch.y = (l.y * kTileMm + kHalfTileMm + (l.y + (l.length - 1) * kEdgeDy[l.up]) * kTileMm + kHalfTileMm) / 2;
            pts.push_back(ch);
            continue;
        }
        if (lock_here) continue;
        if (lock_before) { // out of the lock: the first tile beyond it
            pts.push_back(centre(t, kPointWay));
            continue;
        }
        if (i + 1 < tiles.size()) {
            const i32 dx0 = m.tile_x(t) - m.tile_x(tiles[i - 1]), dy0 = m.tile_y(t) - m.tile_y(tiles[i - 1]);
            const i32 dx1 = m.tile_x(tiles[i + 1]) - m.tile_x(t), dy1 = m.tile_y(tiles[i + 1]) - m.tile_y(t);
            if (dx0 != dx1 || dy0 != dy1) pts.push_back(centre(t, kPointCorner));
        } else {
            pts.push_back(centre(t, kPointCorner)); // the last tile's middle, then the end point
        }
    }
}

// Plans the ship's next leg from where it is. Returns false (and the ship stands NoRoute) when
// no water leads there.
bool plan_leg(World& w, u32 index) {
    using namespace ships_impl;
    const Map& m = w.map;
    Ship& s = w.ships.at(index);
    const u32 me = w.ships.id_at(index);
    const Hull h = hull_of(ship_type(w, s));
    i32 sx = 0, sy = 0;
    u32 start = 0;
    const Depot* yard = water_depot(w, s.depot);
    if (s.state == ShipState::InDepot) {
        if (yard == nullptr) return false;
        const i32 fx = m.tile_x(yard->tile) + kEdgeDx[yard->entry & 3], fy = m.tile_y(yard->tile) + kEdgeDy[yard->entry & 3];
        if (!m.has_tile(fx, fy)) return false;
        start = m.tile_index(fx, fy);
        sx = m.tile_x(yard->tile) * kTileMm + kHalfTileMm;
        sy = m.tile_y(yard->tile) * kTileMm + kHalfTileMm;
    } else {
        ship_pos(s, sx, sy);
        start = m.tile_index(clamp_of(tile_of_mm(sx), 0, m.width() - 1), clamp_of(tile_of_mm(sy), 0, m.height() - 1));
        // A ship in a lock's chamber, or off a quay's front, plans from the tile it is over.
    }
    std::vector<u32> goals;
    // Where to: the shipyard it is sent to, or its line's next stop.
    struct Goal {
        u32 tile;
        i32 part; // quay part index, or -1 for the shipyard
    };
    std::vector<Goal> goal_list;
    u32 station = kNoId;
    const Depot* target = water_depot(w, s.depot_target);
    if (target != nullptr) {
        const i32 fx = m.tile_x(target->tile) + kEdgeDx[target->entry & 3], fy = m.tile_y(target->tile) + kEdgeDy[target->entry & 3];
        if (m.has_tile(fx, fy)) goal_list.push_back({m.tile_index(fx, fy), -1});
    } else {
        const Line* line = w.lines.get(s.line);
        if (line == nullptr || line->stops.size() < 2) return false;
        if (s.next_stop >= line->stops.size()) s.next_stop = 0;
        station = line->stops[s.next_stop].station;
        const Station* st = w.stations.get(station);
        if (st == nullptr) return false;
        std::vector<std::pair<i32, i32>> front;
        for (std::size_t p = 0; p < st->parts.size(); ++p) {
            if (st->parts[p].kind != kPartQuay) continue;
            quay_front(st->parts[p], front);
            for (const auto& f : front)
                if (m.has_tile(f.first, f.second) && tile_takes(w, h, f.first, f.second)) goal_list.push_back({m.tile_index(f.first, f.second), static_cast<i32>(p)});
        }
    }
    for (const Goal& g : goal_list) goals.push_back(g.tile);
    std::sort(goals.begin(), goals.end());
    goals.erase(std::unique(goals.begin(), goals.end()), goals.end());
    std::vector<u32> tiles;
    if (!search(w, h, start, goals, tiles)) return false;
    std::vector<ShipPoint> pts;
    points_from_tiles(w, tiles, sx, sy, pts);
    if (s.state == ShipState::InDepot) { // down the slipway to the middle of the water in front, then on
        ShipPoint front;
        front.x = m.tile_x(start) * kTileMm + kHalfTileMm;
        front.y = m.tile_y(start) * kTileMm + kHalfTileMm;
        front.kind = kPointWay;
        pts.insert(pts.begin() + 1, front);
    }
    const u32 end = tiles.back();
    ShipPoint last;
    if (target != nullptr) {
        last.x = m.tile_x(target->tile) * kTileMm + kHalfTileMm;
        last.y = m.tile_y(target->tile) * kTileMm + kHalfTileMm;
        last.kind = kPointDepot;
    } else {
        // The quay part reached: free ones first among those whose front holds the tile.
        i32 part = -1;
        for (const Goal& g : goal_list)
            if (g.tile == end && (part < 0 || (free_berth(w, station, static_cast<u8>(part), h.length_mm, me, -1) < 0 && free_berth(w, station, static_cast<u8>(g.part), h.length_mm, me, -1) >= 0))) part = g.part;
        const Station* st = w.stations.get(station);
        u16 hd = 0;
        i32 off = free_berth(w, station, static_cast<u8>(part), h.length_mm, me, -1, true);
        if (off < 0) off = free_berth(w, station, static_cast<u8>(part), h.length_mm, me, -1);
        if (off < 0) off = min_of(h.length_mm, quay_length_mm(st->parts[static_cast<std::size_t>(part)])) / 2; // full: it will hold off for this place
        s.berth_off = off;
        berth_point(st->parts[static_cast<std::size_t>(part)], h.beam_mm, off, last.x, last.y, hd);
        last.kind = kPointBerth;
        s.quay_station = station;
        s.quay_part = static_cast<u8>(part);
    }
    pts.push_back(last);
    // Drop points that coincide with the one before.
    std::vector<ShipPoint> clean;
    for (const ShipPoint& p : pts) {
        if (!clean.empty() && clean.back().x == p.x && clean.back().y == p.y) {
            if (p.kind != kPointCorner && p.kind != kPointWay) clean.back() = p;
            continue;
        }
        clean.push_back(p);
    }
    if (clean.size() < 2) { // already there
        ShipPoint same = clean.back();
        clean.insert(clean.begin(), same);
        clean.front().kind = kPointStart;
    }
    s.route = std::move(clean);
    s.seg = 0;
    s.seg_off = 0;
    s.frac_q = 0;
    return true;
}

// ---- Locks at work ----------------------------------------------------------------------------

Lock* find_lock(World& w, u32 id) {
    for (Lock& l : w.locks)
        if (l.id == id) return &l;
    return nullptr;
}

void lock_begin(World& w, Lock& l, LockPhase phase, u32 ticks) {
    l.phase = phase;
    l.phase_from = w.tick;
    l.phase_to = w.tick + ticks;
    world_event(w, EventType::LockCycle, l.id, static_cast<u32>(phase), l.ship);
    w.events.back().mode = kModeWater;
}

// Sets the lock working towards the high (1) or low (0) level, from rest.
void lock_go(World& w, Lock& l, u8 high) {
    if ((l.phase == LockPhase::RestHigh && high == 1) || (l.phase == LockPhase::RestLow && high == 0)) return;
    if (l.phase != LockPhase::RestHigh && l.phase != LockPhase::RestLow) return;
    l.heading = high;
    lock_begin(w, l, LockPhase::Closing, kLockGateTicks);
}

void locks_step(World& w) {
    for (Lock& l : w.locks) {
        if (l.phase == LockPhase::RestLow || l.phase == LockPhase::RestHigh) continue;
        if (w.tick < l.phase_to) continue;
        switch (l.phase) {
        case LockPhase::Closing: lock_begin(w, l, l.heading == 1 ? LockPhase::Filling : LockPhase::Emptying, static_cast<u32>(max_of<i32>(l.rise, 1)) * kLockMetreTicks); break;
        case LockPhase::Filling:
        case LockPhase::Emptying: lock_begin(w, l, LockPhase::Opening, kLockGateTicks); break;
        case LockPhase::Opening:
            l.phase = l.heading == 1 ? LockPhase::RestHigh : LockPhase::RestLow;
            l.phase_from = l.phase_to = w.tick;
            l.idle_since = w.tick;
            break;
        default: break;
        }
    }
}

// ---- Movement ------------------------------------------------------------------------------

// The water level under a point (a lock's chamber as it is now), mm.
i32 water_mm_at(const World& w, i32 x, i32 y) {
    const Map& m = w.map;
    const i32 tx = clamp_of(tile_of_mm(x), 0, m.width() - 1), ty = clamp_of(tile_of_mm(y), 0, m.height() - 1);
    const Tile& t = m.tile(tx, ty);
    if (water_work(t) == kWorkLock) {
        const i32 li = lock_index_at(w, tx, ty);
        if (li >= 0) return lock_chamber_mm(w.locks[static_cast<std::size_t>(li)], w.tick);
    }
    return is_water(t) ? t.water_level * kLevelMm : 0;
}

void start_turn(Ship& s, u16 to, ShipState after, const Hull& h) {
    const i32 d = angle_diff(to, s.heading);
    if (abs_of(d) < 200) { // about a degree: no turn to make
        s.heading = to;
        s.state = after;
        return;
    }
    s.turn_from = s.heading;
    s.turn_by = d;
    const u32 half = h.length_mm > 60000 ? kTurnTicksHalfLong : kTurnTicksHalf;
    s.turn_total = max_of<u32>(kTicksPerSecond, static_cast<u32>(static_cast<i64>(half) * abs_of(d) / 32768));
    s.turn_left = s.turn_total;
    s.after_turn = after;
    s.state = ShipState::Turning;
}

void set_off(World& w, u32 index) {
    Ship& s = w.ships.at(index);
    const Hull h = hull_of(ship_type(w, s));
    if (s.route.size() < 2) return;
    const ShipPoint& a = s.route[0];
    const ShipPoint& b = s.route[1];
    start_turn(s, angle_of(b.x - a.x, b.y - a.y), ShipState::UnderWay, h);
}

void leave_berth(World& w, u32 index) {
    Ship& s = w.ships.at(index);
    const u32 id = w.ships.id_at(index);
    world_event(w, EventType::ShipDeparted, id, s.last_station);
    w.events.back().mode = kModeWater;
    world_event(w, EventType::ShipHorn, id, 0);
    w.events.back().mode = kModeWater;
    s.quay_station = kNoId;
    s.berth_claimed = false;
    s.stood = 0;
    if (const Line* line = w.lines.get(s.line); line != nullptr && !line->stops.empty()) s.next_stop = static_cast<u16>((s.next_stop + 1) % line->stops.size());
}

void arrive(World& w, u32 index) {
    Ship& s = w.ships.at(index);
    const u32 id = w.ships.id_at(index);
    const ShipPoint& end = s.route.back();
    const Hull h = hull_of(ship_type(w, s));
    s.speed_q = 0;
    if (end.kind == kPointDepot) {
        s.state = ShipState::InDepot;
        s.depot = s.depot_target;
        s.depot_target = kNoId;
        s.hold = true;
        s.route.clear();
        world_event(w, EventType::ShipEnteredDepot, id, s.depot);
        w.events.back().mode = kModeWater;
        return;
    }
    s.last_station = s.quay_station;
    s.stood = 0;
    s.loaded_last_step = true;
    world_event(w, EventType::ShipArrived, id, s.last_station);
    w.events.back().mode = kModeWater;
    // Alongside: turn to lie parallel to the quay, the nearer way.
    const Station* st = w.stations.get(s.quay_station);
    u16 along = s.heading;
    if (st != nullptr && s.quay_part < st->parts.size()) {
        i32 bx = 0, by = 0;
        berth_point(st->parts[s.quay_part], h.beam_mm, s.berth_off, bx, by, along);
        if (abs_of(angle_diff(along, s.heading)) > 16384) along = static_cast<u16>(along + 32768);
    }
    start_turn(s, along, ShipState::Berthed, h);
    if (const Station* stn = w.stations.get(s.last_station); stn != nullptr) ship_called_at(w, index, s.last_station);
}

// The distance from the ship to where it must stop next (mm), or -1 when nothing ahead stops it
// before the leg's end; `point` gets that point's index.
i64 stop_distance(World& w, u32 index, u32& point, i64& hold_short) {
    Ship& s = w.ships.at(index);
    const u32 me = w.ships.id_at(index);
    const Hull h = hull_of(ship_type(w, s));
    hold_short = 0;
    i64 d = -static_cast<i64>(s.seg_off);
    for (u32 k = s.seg; k + 1 < s.route.size(); ++k) {
        d += seg_len(s.route[k], s.route[k + 1]);
        const ShipPoint& p = s.route[k + 1];
        if (p.kind == kPointLockWait) {
            Lock* l = find_lock(w, p.lock);
            if (l == nullptr) continue;
            // Which way through: the chamber point follows; from the low end it rises.
            const bool rising = k + 2 < s.route.size() && water_mm_at(w, p.x, p.y) == l->low * kLevelMm;
            const LockPhase ready = rising ? LockPhase::RestLow : LockPhase::RestHigh;
            if (l->ship == kNoId && d < 3 * kTileMm + h.length_mm) l->ship = me; // it calls at the lock
            if (l->ship == me && l->phase == ready) continue;                     // the gates are open for it
            if (l->ship == me && (l->phase == LockPhase::RestLow || l->phase == LockPhase::RestHigh)) lock_go(w, *l, rising ? 0 : 1);
            point = k + 1;
            hold_short = h.length_mm / 2 > kHalfTileMm ? h.length_mm / 2 - kHalfTileMm : 0;
            s.lock_wait = l->id;
            return d;
        }
        if (p.kind == kPointChamber || p.kind == kPointDepot) {
            point = k + 1;
            return d;
        }
        if (p.kind == kPointBerth) {
            point = k + 1;
            // The quay is its own once no other ship lies there or comes in to it (the first to ask, in
            // ship order, has it); until then it holds off.
            if (!s.berth_claimed) {
                const i32 off = free_berth(w, s.quay_station, s.quay_part, h.length_mm, me, s.berth_off);
                const Station* st = w.stations.get(s.quay_station);
                if (off == s.berth_off) {
                    s.berth_claimed = true;
                } else if (off >= 0 && st != nullptr && s.quay_part < st->parts.size() && s.seg + 3 < s.route.size()) {
                    // Its place was taken: another along the same quay (changed while still two stretches off).
                    u16 hd = 0;
                    berth_point(st->parts[s.quay_part], h.beam_mm, off, s.route.back().x, s.route.back().y, hd);
                    s.berth_off = off;
                    s.berth_claimed = true;
                    d = -static_cast<i64>(s.seg_off);
                    for (u32 q = s.seg; q + 1 < s.route.size(); ++q) d += seg_len(s.route[q], s.route[q + 1]);
                } else {
                    hold_short = h.length_mm + kTileMm;
                }
            }
            return d;
        }
    }
    point = static_cast<u32>(s.route.size() - 1);
    return d;
}

void move(World& w, u32 index) {
    Ship& s = w.ships.at(index);
    const VehicleType* vt = ship_type(w, s);
    u32 point = 0;
    i64 hold = 0;
    const i64 dist = stop_distance(w, index, point, hold);
    const i64 room = max_of<i64>(0, dist - hold);
    // The speed it may have: its own, a canal's, a chamber's, and what lets it stop in `room`.
    i64 vmax = vt != nullptr && vt->max_speed_mm_s > 0 ? vt->max_speed_mm_s : 2000;
    i32 px = 0, py = 0;
    ship_pos(s, px, py);
    const Map& m = w.map;
    const Tile& under = m.tile(clamp_of(tile_of_mm(px), 0, m.width() - 1), clamp_of(tile_of_mm(py), 0, m.height() - 1));
    if (water_work(under) == kWorkCanal || water_work(under) == kWorkLock) vmax = min_of<i64>(vmax, kCanalSpeedMmS);
    if (s.route[point].kind == kPointChamber && dist < 2 * kTileMm) vmax = min_of<i64>(vmax, kChamberSpeedMmS);
    const i64 vstop = isqrt64(2 * kBrakeMmS2 * room);
    const i64 want = min_of(vmax, vstop);
    // Speeds in Q16 mm per tick; a mm/s^2 is a * 65536 / 900 of that per tick.
    i64 vq = s.speed_q;
    const i64 want_q = want * 65536 / kTicksPerSecond;
    if (vq < want_q) vq = min_of(want_q, vq + static_cast<i64>(kAccelMmS2) * 65536 / (kTicksPerSecond * kTicksPerSecond));
    else vq = max_of(want_q, vq - static_cast<i64>(kBrakeMmS2) * 2 * 65536 / (kTicksPerSecond * kTicksPerSecond)); // (a hard stop beats overrunning)
    if (room == 0) vq = 0;
    // Advance, never past the stop.
    i64 step_q = vq + static_cast<i64>(s.frac_q);
    i64 adv = step_q >> 16;
    if (adv > room) {
        adv = room;
        step_q = adv << 16;
        vq = min_of<i64>(vq, adv << 16);
    }
    s.frac_q = static_cast<u32>(step_q - (adv << 16));
    s.speed_q = static_cast<i32>(vq);
    s.last_move_q = static_cast<i32>(adv << 16);
    s.odometer_mm += adv;
    i64 left = adv;
    while (left > 0 && s.seg + 1 < s.route.size()) {
        const i32 len = seg_len(s.route[s.seg], s.route[s.seg + 1]);
        if (s.seg_off + left < len) {
            s.seg_off += static_cast<i32>(left);
            left = 0;
            break;
        }
        left -= len - s.seg_off;
        ++s.seg;
        s.seg_off = 0;
    }
    // The heading: along the stretch it is on.
    if (s.seg + 1 < s.route.size()) {
        const ShipPoint& a = s.route[s.seg];
        const ShipPoint& b = s.route[s.seg + 1];
        if (a.x != b.x || a.y != b.y) s.heading = angle_of(b.x - a.x, b.y - a.y);
    }
    s.state = (room == 0) ? (s.lock_wait != kNoId && s.route[point].kind == kPointLockWait ? ShipState::WaitingLock
                                                                                            : (hold > 0 && s.route[point].kind == kPointBerth ? ShipState::WaitingBerth : ShipState::Slowing))
                          : (want < vmax ? ShipState::Slowing : ShipState::UnderWay); // braking for a stop ahead, or under way
    // Reached the stop?
    if (dist - adv <= 0 && hold == 0) {
        const ShipPoint& p = s.route[point];
        s.seg = point;
        s.seg_off = 0;
        if (point + 1 < s.route.size() && s.seg + 1 >= s.route.size()) s.seg = point;
        if (p.kind == kPointChamber) {
            Lock* l = find_lock(w, p.lock);
            s.speed_q = 0;
            s.state = ShipState::InLock;
            if (l != nullptr) {
                l->ship = w.ships.id_at(index);
                lock_go(w, *l, l->phase == LockPhase::RestLow ? 1 : 0);
            }
            return;
        }
        if (point + 1 >= s.route.size()) arrive(w, index);
    }
}

} // namespace ships_impl

// One tick of a ship.
void ship_step(World& w, u32 index) {
    using namespace ships_impl;
    Ship& s = w.ships.at(index);
    const u32 id = w.ships.id_at(index);
    s.z_prev_mm = s.z_mm;
    s.last_move_q = 0;
    if (s.retry_in > 0) --s.retry_in;
    switch (s.state) {
    case ShipState::InDepot: {
        s.speed_q = 0;
        if (s.hold && s.depot_target == kNoId) {
            s.reason = WaitReason::Stopped;
            return;
        }
        const Line* line = w.lines.get(s.line);
        if (line == nullptr || line->stops.size() < 2) {
            s.reason = WaitReason::NoLine;
            return;
        }
        if (s.retry_in > 0) return;
        if (!plan_leg(w, index)) {
            s.reason = WaitReason::NoRoute;
            s.retry_in = kRetryTicks;
            return;
        }
        s.hold = false;
        s.reason = WaitReason::None;
        s.ever_left = true;
        const Depot* d = w.depots.get(s.depot);
        const u16 out = d != nullptr ? angle_of(kEdgeDx[d->entry & 3], kEdgeDy[d->entry & 3]) : 0;
        s.heading = out;
        s.state = ShipState::Leaving;
        s.z_mm = s.z_prev_mm = water_mm_at(w, s.route[1].x, s.route[1].y); // the water it slides onto
        world_event(w, EventType::ShipLeftDepot, id, s.depot);
        w.events.back().mode = kModeWater;
        return;
    }
    case ShipState::Leaving: {
        // Down the slipway onto the water at a walking pace, then away.
        if (s.route.size() >= 2 && s.seg == 0) {
            const i32 len = seg_len(s.route[0], s.route[1]);
            const i32 step = 1000 / kTicksPerSecond + 1;
            s.speed_q = step << 16;
            s.last_move_q = step << 16;
            s.seg_off += step;
            if (s.seg_off >= len) {
                s.seg = 1;
                s.seg_off -= len; // the rest of this tick's move, on the next stretch
                s.speed_q = 0;
                // Turn towards the way on.
                if (s.route.size() >= 3) start_turn(s, angle_of(s.route[2].x - s.route[1].x, s.route[2].y - s.route[1].y), ShipState::UnderWay, hull_of(ship_type(w, s)));
                else s.state = ShipState::UnderWay;
            }
        } else {
            s.state = ShipState::UnderWay;
        }
        break;
    }
    case ShipState::Turning:
        if (s.turn_left > 0) --s.turn_left;
        s.heading = static_cast<u16>(s.turn_from + static_cast<i32>(static_cast<i64>(s.turn_by) * (s.turn_total - s.turn_left) / max_of<u32>(s.turn_total, 1)));
        if (s.turn_left == 0) {
            s.heading = static_cast<u16>(s.turn_from + s.turn_by);
            s.state = s.after_turn;
        }
        if (s.after_turn == ShipState::Berthed) { // turning alongside while the cargo moves
            ++s.stood;
            if (s.stood % kTicksPerSecond == 0) ship_exchange(w, index);
        }
        break;
    case ShipState::Berthed: {
        ++s.stood;
        if (s.stood % kTicksPerSecond == 0) ship_exchange(w, index);
        const bool done = s.stood >= kMinDwell && !s.loaded_last_step;
        if (!done && s.stood < kMaxDwell && s.depot_target == kNoId) break;
        leave_berth(w, index);
        if (!plan_leg(w, index)) {
            s.state = ShipState::NoRoute;
            s.reason = WaitReason::NoRoute;
            s.retry_in = kRetryTicks;
            world_event(w, EventType::ShipLost, id, kNoId);
            w.events.back().mode = kModeWater;
            break;
        }
        set_off(w, index);
        break;
    }
    case ShipState::InLock: {
        Lock* l = s.route.empty() ? nullptr : find_lock(w, s.route[s.seg].lock);
        if (l == nullptr) {
            s.state = ShipState::UnderWay;
            break;
        }
        const bool at_rest = l->phase == LockPhase::RestLow || l->phase == LockPhase::RestHigh;
        if (at_rest && l->ship == id && l->phase_from < w.tick) {
            // The far gates are open: out it goes, and the lock is free for the next.
            l->ship = kNoId;
            s.lock_wait = kNoId;
            s.state = ShipState::UnderWay;
            world_event(w, EventType::ShipHorn, id, 0);
            w.events.back().mode = kModeWater;
        }
        break;
    }
    case ShipState::NoRoute:
    case ShipState::Idle: {
        const Line* line = w.lines.get(s.line);
        if ((line == nullptr || line->stops.size() < 2) && s.depot_target == kNoId) {
            s.state = ShipState::Idle;
            s.reason = WaitReason::NoLine;
            break;
        }
        if (s.retry_in > 0) break;
        if (plan_leg(w, index)) {
            s.reason = WaitReason::None;
            set_off(w, index);
        } else {
            s.state = ShipState::NoRoute;
            s.reason = WaitReason::NoRoute;
            s.retry_in = kRetryTicks;
        }
        break;
    }
    default:
        if (s.route.size() < 2) {
            s.state = ShipState::NoRoute;
            break;
        }
        move(w, index);
        break;
    }
    if (s.state != ShipState::InDepot && !s.route.empty()) {
        i32 x = 0, y = 0;
        ship_pos(s, x, y);
        const i32 z = water_mm_at(w, x, y);
        if (z != 0) s.z_mm = z; // (on a slipway, over land: the water it came from or goes to)
        if (s.state == ShipState::InLock && s.lock_wait != kNoId) {
            if (Lock* l = find_lock(w, s.lock_wait)) s.z_mm = lock_chamber_mm(*l, w.tick);
        }
    }
}

namespace ships_impl {

// Is the rest of the ship's leg still water it may use (a canal or lock taken away, a quay gone)?
bool route_still_good(const World& w, const Ship& s) {
    const Map& m = w.map;
    if (s.route.size() < 2) return true;
    if (s.route.back().kind == kPointBerth && s.quay_station == kNoId) return false; // its quay was taken away
    const Hull h = hull_of(ship_type(w, s));
    i32 px = 0, py = 0;
    ship_pos(s, px, py);
    for (u32 k = s.seg; k + 1 < s.route.size(); ++k) {
        const ShipPoint& b = s.route[k + 1];
        const i32 ax = k == s.seg ? px : s.route[k].x, ay = k == s.seg ? py : s.route[k].y;
        const i32 len = static_cast<i32>(isqrt64(static_cast<i64>(b.x - ax) * (b.x - ax) + static_cast<i64>(b.y - ay) * (b.y - ay)));
        for (i32 d = 0; d <= len; d += kHalfTileMm) {
            const i32 x = ax + static_cast<i32>(static_cast<i64>(b.x - ax) * d / max_of(len, 1));
            const i32 y = ay + static_cast<i32>(static_cast<i64>(b.y - ay) * d / max_of(len, 1));
            const i32 tx = tile_of_mm(x), ty = tile_of_mm(y);
            if (!m.has_tile(tx, ty)) return false;
            if (b.kind == kPointDepot && k + 2 == s.route.size() && m.tile(tx, ty).depot != 0) continue; // up the slipway
            if (s.state == ShipState::Leaving && k == 0) continue;
            if (!is_water(m.tile(tx, ty))) return false;
            if (water_work(m.tile(tx, ty)) == kWorkLock && lock_index_at(w, tx, ty) < 0) return false;
            if (!clears_deck(m.tile(tx, ty), h)) return false;
        }
        if ((b.kind == kPointLockWait || b.kind == kPointChamber) && find_lock(const_cast<World&>(w), b.lock) == nullptr) return false;
    }
    return true;
}

} // namespace ships_impl

void ships_step(World& w) {
    using namespace ships_impl;
    locks_step(w);
    if (w.ships_checked_revision != w.land_revision) { // the water changed: every boat looks at its way again
        w.ships_checked_revision = w.land_revision;
        for (u32 i = 0; i < w.ships.slot_count(); ++i) {
            if (!w.ships.alive_at(i)) continue;
            Ship& s = w.ships.at(i);
            const bool moving = s.state == ShipState::UnderWay || s.state == ShipState::Slowing || s.state == ShipState::WaitingLock || s.state == ShipState::WaitingBerth;
            if (!moving || route_still_good(w, s)) continue;
            if (s.lock_wait != kNoId)
                if (Lock* l = find_lock(w, s.lock_wait); l != nullptr && l->ship == w.ships.id_at(i)) l->ship = kNoId;
            s.lock_wait = kNoId;
            s.berth_claimed = false;
            s.quay_station = kNoId;
            s.speed_q = 0;
            s.state = ShipState::NoRoute; // it finds its way again from where it is, next tick
            s.retry_in = 0;
        }
    }
    for (u32 i = 0; i < w.ships.slot_count(); ++i)
        if (w.ships.alive_at(i)) ship_step(w, i);
}

} // namespace wb

// ---- Exchange at a quay, arrival ------------------------------------------------------------
namespace wb {

void ship_called_at(World& w, u32 index, u32 station_id) {
    Station* st = w.stations.get(station_id);
    if (st == nullptr) return;
    Town* town = w.towns.get(st->town);
    if (town != nullptr && !town->visited) {
        town->visited = true;
        world_event(w, EventType::FirstTrainAtTown, w.ships.id_at(index), station_id, st->town);
        w.events.back().mode = kModeWater;
    }
}

void ship_exchange(World& w, u32 index) {
    Ship& s = w.ships.at(index);
    carrier_exchange(w, s, w.ships.id_at(index), kModeWater, s.next_stop);
}

// ---- Quays and shipyards (building commands) -----------------------------------------------------

namespace ships_impl {

struct QuayPlan {
    std::vector<std::pair<u32, Tile>> tiles;
    StationPart part;
    u32 station = kNoId; // join this one; kNoId: a new station
};

// The station a new part at this rectangle joins: arg -1 the company's nearest within
// kStationJoinTiles, -2 a new one, an id that station (within kStationJoinFarTiles).
u32 join_station(const World& w, u8 company, i32 x0, i32 y0, i32 x1, i32 y1, i32 arg, Err& why) {
    why = Err::Ok;
    if (arg == -2) return kNoId;
    const Map& m = w.map;
    const auto dist_to = [&](const Station& st) {
        i32 best = 1 << 20;
        const auto rect = [&](i32 ax, i32 ay, i32 bx, i32 by) {
            const i32 dx = ax > x1 ? ax - x1 : (x0 > bx ? x0 - bx : 0);
            const i32 dy = ay > y1 ? ay - y1 : (y0 > by ? y0 - by : 0);
            best = min_of(best, max_of(dx, dy));
        };
        for (const u32 t : st.tiles) rect(m.tile_x(t), m.tile_y(t), m.tile_x(t), m.tile_y(t));
        for (const StationPart& p : st.parts) rect(p.x0, p.y0, p.x0 + p.w - 1, p.y0 + p.h - 1);
        return best;
    };
    if (arg >= 0) {
        const Station* st = w.stations.get(static_cast<u32>(arg));
        if (st == nullptr) why = Err::NoSuchEntity;
        else if (st->owner != company) why = Err::NotOwner;
        else if (dist_to(*st) > kStationJoinFarTiles) why = Err::TooMany;
        return why == Err::Ok ? static_cast<u32>(arg) : kNoId;
    }
    u32 best = kNoId;
    i32 best_d = kStationJoinTiles + 1;
    for (u32 i = 0; i < w.stations.slot_count(); ++i) {
        if (!w.stations.alive_at(i) || w.stations.at(i).owner != company) continue;
        const i32 d = dist_to(w.stations.at(i));
        if (d < best_d) {
            best_d = d;
            best = w.stations.id_at(i);
        }
    }
    return best;
}

// A tile at the water's edge: land or a shore that is not open water, nothing built on it, its
// front towards open water no more than kQuayMaxHeight below it.
void check_edge_tile(const World& w, Plan& plan, i32 item, i32 x, i32 y, i32 rot) {
    const Map& m = w.map;
    if (!m.has_tile(x, y)) {
        problem(plan, Err::OutOfMap, x, y, item, 0, 0);
        return;
    }
    const Tile& t = m.tile(x, y);
    const Err taken = water_impl::tile_taken(t);
    if (taken != Err::Ok) {
        problem(plan, taken, x, y, item, 0, 0);
        return;
    }
    if (is_water(t) && (water_work(t) != kWorkNone && water_work(t) != kWorkSea)) {
        problem(plan, Err::WaterInTheWay, x, y, item, 0, 0);
        return;
    }
    if (is_water(t) && water_open(m, x, y)) {
        problem(plan, Err::WaterInTheWay, x, y, item, 0, 0);
        return;
    }
    const i32 fx = x + kEdgeDx[rot], fy = y + kEdgeDy[rot];
    if (!m.has_tile(fx, fy) || water_class(m, fx, fy) == kWaterNone || water_work(m.tile(fx, fy)) == kWorkLock) {
        problem(plan, Err::QuayNoWater, fx, fy, item, 0, 0);
        return;
    }
    i32 top = 0;
    for (int k = 0; k < 4; ++k) top = max_of(top, water_impl::corner_at(m, x, y, k));
    const i32 over = top - m.tile(fx, fy).water_level;
    if (over > kQuayMaxHeight) problem(plan, Err::QuayTooHigh, x, y, item, over, kQuayMaxHeight);
}

void plan_quay(const World& w, const Command& c, Plan& plan, QuayPlan& qp) {
    const Map& m = w.map;
    const i32 x = c.a[0], y = c.a[1], rot = c.a[2], len = c.a[3];
    if (rot < 0 || rot > 3 || len < 1 || len > kQuayMaxTiles) {
        problem(plan, Err::BadArgument, x, y, -1, 0, 0);
        return;
    }
    const bool along_x = rot == kEdgeS || rot == kEdgeN;
    for (i32 k = 0; k < len; ++k) {
        const i32 tx = along_x ? x + k : x, ty = along_x ? y : y + k;
        PlanItem it;
        it.what = PlanWhat::Quay;
        it.x = tx;
        it.y = ty;
        it.piece = static_cast<u8>(rot);
        it.cost = static_cast<i32>(balance::kQuayTile);
        plan.items.push_back(it);
        const i32 item = static_cast<i32>(plan.items.size()) - 1;
        check_edge_tile(w, plan, item, tx, ty, rot);
        plan.cost += balance::kQuayTile;
        plan.cost_track += balance::kQuayTile;
        if (!m.has_tile(tx, ty)) continue;
        Tile nt = m.tile(tx, ty);
        nt.ground = static_cast<u8>(Ground::Paving);
        nt.water_level = kNoWater;
        nt.ground_var = 0;
        nt.owner = c.company;
        nt.forest_type = 0;
        nt.forest_density = 0;
        qp.tiles.emplace_back(m.tile_index(tx, ty), nt);
    }
    qp.part.kind = kPartQuay;
    qp.part.x0 = static_cast<i16>(x);
    qp.part.y0 = static_cast<i16>(y);
    qp.part.w = static_cast<u8>(along_x ? len : 1);
    qp.part.h = static_cast<u8>(along_x ? 1 : len);
    qp.part.rot = static_cast<u8>(rot);
    qp.part.built_year = static_cast<i16>(w.cal.year);
    Err why = Err::Ok;
    qp.station = join_station(w, c.company, x, y, x + qp.part.w - 1, y + qp.part.h - 1, c.a[4], why);
    if (why != Err::Ok) problem(plan, why, x, y, -1, 0, 0);
    if (qp.station == kNoId && w.stations.slot_count() >= 65534) problem(plan, Err::TooMany, x, y, -1, 0, 0);
    plan.id = qp.station;
}

void plan_shipyard(const World& w, const Command& c, Plan& plan, std::vector<std::pair<u32, Tile>>& tiles) {
    const Map& m = w.map;
    const i32 x = c.a[0], y = c.a[1], rot = c.a[2];
    if (rot < 0 || rot > 3) {
        problem(plan, Err::BadArgument, x, y, -1, 0, 0);
        return;
    }
    PlanItem it;
    it.what = PlanWhat::Shipyard;
    it.x = x;
    it.y = y;
    it.piece = static_cast<u8>(rot);
    it.cost = static_cast<i32>(balance::kShipyard);
    plan.items.push_back(it);
    check_edge_tile(w, plan, 0, x, y, rot);
    plan.cost += balance::kShipyard;
    plan.cost_track += balance::kShipyard;
    if (w.depots.slot_count() >= 65534) problem(plan, Err::TooMany, x, y, -1, 0, 0);
    if (!m.has_tile(x, y)) return;
    Tile nt = m.tile(x, y);
    nt.ground = static_cast<u8>(Ground::Paving);
    nt.water_level = kNoWater;
    nt.ground_var = 0;
    nt.owner = c.company;
    nt.forest_type = 0;
    nt.forest_density = 0;
    tiles.emplace_back(m.tile_index(x, y), nt);
}

void plan_remove_quay(const World& w, const Command& c, Plan& plan, std::vector<std::pair<u32, Tile>>& tiles) {
    const Map& m = w.map;
    const i32 x0 = min_of(c.a[0], c.a[2]), x1 = max_of(c.a[0], c.a[2]);
    const i32 y0 = min_of(c.a[1], c.a[3]), y1 = max_of(c.a[1], c.a[3]);
    if (!m.has_tile(x0, y0) || !m.has_tile(x1, y1)) {
        problem(plan, Err::OutOfMap, x0, y0, -1, 0, 0);
        return;
    }
    for (u32 i = 0; i < w.stations.slot_count(); ++i) {
        if (!w.stations.alive_at(i)) continue;
        const Station& st = w.stations.at(i);
        for (std::size_t p = 0; p < st.parts.size(); ++p) {
            const StationPart& part = st.parts[p];
            if (part.kind != kPartQuay) continue;
            if (part.x0 > x1 || part.y0 > y1 || part.x0 + part.w - 1 < x0 || part.y0 + part.h - 1 < y0) continue;
            if (st.owner != c.company) problem(plan, Err::NotOwner, part.x0, part.y0, -1, 0, 0);
            if (quay_held_by_other(w, w.stations.id_at(i), static_cast<u8>(p), kNoId)) problem(plan, Err::ShipInTheWay, part.x0, part.y0, -1, 0, 0);
            for (i32 y = part.y0; y < part.y0 + part.h; ++y)
                for (i32 x = part.x0; x < part.x0 + part.w; ++x) {
                    PlanItem it;
                    it.what = PlanWhat::Quay;
                    it.action = PlanAction::Remove;
                    it.x = x;
                    it.y = y;
                    it.piece = part.rot;
                    plan.items.push_back(it);
                    Tile nt = m.tile(x, y);
                    nt.ground = static_cast<u8>(Ground::Grass);
                    nt.station = 0;
                    nt.owner = 0xFF;
                    tiles.emplace_back(m.tile_index(x, y), nt);
                    const i64 back = -(balance::kQuayTile * balance::kSalvagePercent / 100);
                    plan.cost += back;
                    plan.cost_track += back;
                }
        }
    }
    if (plan.items.empty()) problem(plan, Err::NothingThere, x0, y0, -1, 0, 0);
}

} // namespace ships_impl
} // namespace wb

namespace wb {

// Quay parts whose tiles have gone (an undo, a removal): out of their stations.
void water_sync_parts(World& w) {
    const Map& m = w.map;
    for (u32 i = 0; i < w.stations.slot_count(); ++i) {
        if (!w.stations.alive_at(i)) continue;
        Station& st = w.stations.at(i);
        for (std::size_t p = st.parts.size(); p-- > 0;) {
            const StationPart& part = st.parts[p];
            if (part.kind != kPartQuay) continue;
            bool whole = true;
            for (i32 y = part.y0; y < part.y0 + part.h && whole; ++y)
                for (i32 x = part.x0; x < part.x0 + part.w && whole; ++x) whole = m.has_tile(x, y) && m.tile(x, y).station == i + 1;
            if (whole) continue;
            st.parts.erase(st.parts.begin() + static_cast<std::ptrdiff_t>(p));
            for (u32 k = 0; k < w.ships.slot_count(); ++k) { // a ship that held it, or a later part, moves its hold
                if (!w.ships.alive_at(k)) continue;
                Ship& s = w.ships.at(k);
                if (s.quay_station != w.stations.id_at(i)) continue;
                if (s.quay_part == p) s.quay_station = kNoId;
                else if (s.quay_part > p) --s.quay_part;
            }
        }
    }
}

namespace ships_impl {

Station& make_station(World& w, u8 company, u32 ref_tile, u32& id) {
    Station st;
    st.owner = company;
    st.ref_tile = ref_tile;
    st.town = town_nearest(w, w.map.tile_x(ref_tile), w.map.tile_y(ref_tile));
    for (StationCargo& sc : st.cargo) sc.rating = tier_rating_start(w);
    u32 same_town = 0;
    for (u32 i = 0; i < w.stations.slot_count(); ++i)
        if (w.stations.alive_at(i) && w.stations.at(i).town == st.town && st.town != kNoId) ++same_town;
    const Town* town = w.towns.get(st.town);
    std::string name = town != nullptr ? town->name + " Quay" : std::string("Quay");
    if (same_town > 0) name += " " + std::to_string(same_town + 1);
    st.name = name;
    id = w.stations.create(st);
    return *w.stations.get(id);
}

// Applies building tiles with an undo record (quays and shipyards).
void apply_edge_tiles(World& w, const std::vector<std::pair<u32, Tile>>& tiles, UndoRecord& rec) {
    std::vector<u32> built;
    for (const auto& ch : tiles) {
        UndoTile ut;
        ut.index = ch.first;
        ut.before = w.map.tile_at(ch.first);
        rec.tiles.push_back(ut);
        w.map.tile_at(ch.first) = ch.second;
        built.push_back(ch.first);
    }
    build_impl::clear_loose_objects(w, built, &rec);
    clear_edges_across(w, built, 1, rec); // and the boundaries on and round it
    for (UndoTile& ut : rec.tiles) ut.after = w.map.tile_at(ut.index);
    w.graph_dirty = true;
    ++w.track_revision;
    ++w.land_revision;
    ++w.meta_revision;
    world_event(w, EventType::TrackChanged, 0, 0);
}

i64 ship_value(const World& w, const Ship& s) {
    // As a train's: what it cost until it has left the yard, then falling to a tenth over its life.
    if (!s.ever_left) return s.price_paid;
    const VehicleType* vt = ship_type(w, s);
    const i64 life = vt != nullptr ? vt->life_years : 30;
    const i64 age_q16 = max_of<i64>(0, (static_cast<i64>(w.cal.year - s.built_year) << 16) + static_cast<i64>(w.cal.year_q16()) - static_cast<i64>(s.built_q16));
    const i64 frac = min_of<i64>(age_q16 / max_of<i64>(life, 1), 65536); // Q16 of its life
    return s.price_paid - s.price_paid * 9 / 10 * frac / 65536;
}

} // namespace ships_impl

i64 ship_value_of(const World& w, const Ship& s) { return ships_impl::ship_value(w, s); }

Plan ship_command(World& w, const Command& c, bool exec) {
    using namespace ships_impl;
    Plan plan;
    const Map& m = w.map;
    Company& co = w.companies[c.company];
    switch (c.type) {
    case CmdType::BuildQuay: {
        QuayPlan qp;
        plan_quay(w, c, plan, qp);
        build_impl::finish_money(w, c, plan);
        if (!exec || !plan.ok()) return plan;
        UndoRecord rec;
        u32 id = qp.station;
        if (id == kNoId) {
            make_station(w, c.company, qp.tiles.empty() ? 0 : qp.tiles[0].first, id);
            rec.station = id;
        }
        std::vector<std::pair<u32, Tile>> tiles = qp.tiles;
        for (auto& t : tiles) t.second.station = static_cast<u16>(pool_index(id) + 1);
        apply_edge_tiles(w, tiles, rec);
        w.stations.get(id)->parts.push_back(qp.part);
        build_impl::book_construction(w, c.company, plan.cost);
        build_impl::keep_undo(w, rec, c, plan.cost);
        station_update_acceptance(w, pool_index(id));
        plan.id = id;
        return plan;
    }
    case CmdType::RemoveQuay: {
        std::vector<std::pair<u32, Tile>> tiles;
        plan_remove_quay(w, c, plan, tiles);
        build_impl::finish_money(w, c, plan);
        if (!exec || !plan.ok()) return plan;
        UndoRecord rec;
        apply_edge_tiles(w, tiles, rec);
        water_sync_parts(w);
        for (u32 i = 0; i < w.stations.slot_count(); ++i) // a station left with nothing goes
            if (w.stations.alive_at(i) && w.stations.at(i).tiles.empty() && w.stations.at(i).parts.empty()) w.stations.destroy(w.stations.id_at(i));
        build_impl::book_construction(w, c.company, plan.cost);
        build_impl::keep_undo(w, rec, c, plan.cost);
        return plan;
    }
    case CmdType::BuildShipyard: {
        std::vector<std::pair<u32, Tile>> tiles;
        plan_shipyard(w, c, plan, tiles);
        build_impl::finish_money(w, c, plan);
        if (!exec || !plan.ok()) return plan;
        Depot d;
        d.owner = c.company;
        d.tile = tiles[0].first;
        d.entry = static_cast<u8>(c.a[2]);
        d.mode = kModeWater;
        const u32 town = town_nearest(w, c.a[0], c.a[1]);
        d.name = (w.towns.get(town) != nullptr ? w.towns.get(town)->name + " " : std::string()) + "Shipyard";
        const u32 id = w.depots.create(d);
        tiles[0].second.depot = static_cast<u16>(pool_index(id) + 1);
        UndoRecord rec;
        rec.depot = id;
        apply_edge_tiles(w, tiles, rec);
        build_impl::book_construction(w, c.company, plan.cost);
        build_impl::keep_undo(w, rec, c, plan.cost);
        plan.id = id;
        return plan;
    }
    case CmdType::RemoveShipyard: {
        const Depot* d = water_depot(w, static_cast<u32>(c.a[0]));
        if (d == nullptr) {
            problem(plan, Err::NotAShipyard, -1, -1, -1, 0, 0);
            return plan;
        }
        const i32 x = m.tile_x(d->tile), y = m.tile_y(d->tile);
        if (d->owner != c.company) problem(plan, Err::NotOwner, x, y, -1, 0, 0);
        for (u32 i = 0; i < w.ships.slot_count(); ++i)
            if (w.ships.alive_at(i) && w.ships.at(i).depot == static_cast<u32>(c.a[0]) && (w.ships.at(i).state == ShipState::InDepot || w.ships.at(i).state == ShipState::Leaving))
                problem(plan, Err::ShipInTheWay, x, y, -1, 0, 0);
        PlanItem it;
        it.what = PlanWhat::Shipyard;
        it.action = PlanAction::Remove;
        it.x = x;
        it.y = y;
        it.piece = d->entry;
        plan.items.push_back(it);
        const i64 back = -(balance::kShipyard * balance::kSalvagePercent / 100);
        plan.cost = back;
        plan.cost_track = back;
        build_impl::finish_money(w, c, plan);
        if (!exec || !plan.ok()) return plan;
        Tile nt = m.tile(x, y);
        nt.depot = 0;
        nt.ground = static_cast<u8>(Ground::Grass);
        nt.owner = 0xFF;
        UndoRecord rec;
        apply_edge_tiles(w, {{d->tile, nt}}, rec);
        for (u32 i = 0; i < w.ships.slot_count(); ++i)
            if (w.ships.alive_at(i) && w.ships.at(i).depot == static_cast<u32>(c.a[0])) w.ships.at(i).depot = kNoId;
        w.depots.destroy(static_cast<u32>(c.a[0]));
        build_impl::book_construction(w, c.company, plan.cost);
        return plan;
    }
    case CmdType::BuyShip: {
        Line* line = w.lines.get(static_cast<u32>(c.a[0]));
        const Depot* d = water_depot(w, static_cast<u32>(c.a[1]));
        if (line == nullptr) {
            problem(plan, Err::NoSuchEntity, -1, -1, -1, 0, 0);
            return plan;
        }
        if (d == nullptr) {
            problem(plan, Err::NotAShipyard, -1, -1, -1, 0, 0);
            return plan;
        }
        if (line->owner != c.company || d->owner != c.company) problem(plan, Err::NotOwner, -1, -1, -1, 0, 0);
        if (line->consist.size() != 1 || line->mode != kModeWater) {
            problem(plan, Err::NoConsist, -1, -1, -1, 0, 0);
            return plan;
        }
        const VehicleType& vt = w.content->vehicles[line->consist[0]];
        if (!vt.on_sale(w.cal.year)) problem(plan, Err::NotOnSale, -1, -1, -1, vt.year_from > w.cal.year ? vt.year_from : 0, 0);
        const i64 price = tier_price(w, vt.price);
        plan.cost = price;
        plan.cost_vehicles = price;
        plan.info[0] = vt.capacity;
        plan.info[1] = vt.cargo;
        plan.info[2] = vt.length_mm;
        // Can it reach the line's quays from the yard? (The first stop it can reach is where it goes.)
        {
            const Hull h = hull_of(&vt);
            const i32 fx = m.tile_x(d->tile) + kEdgeDx[d->entry & 3], fy = m.tile_y(d->tile) + kEdgeDy[d->entry & 3];
            bool any = false, too_big = false;
            for (const LineStop& stop : line->stops) {
                const Station* st = w.stations.get(stop.station);
                if (st == nullptr) continue;
                std::vector<u32> goals;
                std::vector<std::pair<i32, i32>> front;
                for (const StationPart& p : st->parts) {
                    if (p.kind != kPartQuay) continue;
                    quay_front(p, front);
                    for (const auto& f : front)
                        if (m.has_tile(f.first, f.second)) {
                            if (tile_takes(w, h, f.first, f.second)) goals.push_back(m.tile_index(f.first, f.second));
                            else if (water_class(m, f.first, f.second) != kWaterNone) too_big = true;
                        }
                }
                std::sort(goals.begin(), goals.end());
                std::vector<u32> tiles;
                if (m.has_tile(fx, fy) && search(w, h, m.tile_index(fx, fy), goals, tiles)) any = true;
            }
            if (!any && !line->stops.empty()) {
                if (too_big) problem(plan, Err::ShipTooBig, m.tile_x(d->tile), m.tile_y(d->tile), -1, vt.length_mm / 1000, vt.beam_mm / 1000);
                else problem(plan, Err::NoWaterRoute, m.tile_x(d->tile), m.tile_y(d->tile), -1, 0, 0);
            }
        }
        plan.available = co.unlimited ? (static_cast<i64>(1) << 60) : co.money;
        if (!co.unlimited && plan.cost > co.money) problem(plan, Err::NotEnoughMoney, -1, -1, -1, static_cast<i32>(min_of<i64>(plan.cost, 0x7FFFFFFF)), static_cast<i32>(clamp_of<i64>(co.money, 0, 0x7FFFFFFF)));
        if (!exec || !plan.ok()) return plan;
        Ship s;
        s.owner = c.company;
        s.line = static_cast<u32>(c.a[0]);
        s.vehicles.push_back(line->consist[0]);
        s.depot = static_cast<u32>(c.a[1]);
        s.state = ShipState::InDepot;
        s.built_year = w.cal.year;
        s.built_q16 = w.cal.year_q16();
        s.built_tick = w.tick;
        s.price_paid = price;
        s.heading = angle_of(kEdgeDx[d->entry & 3], kEdgeDy[d->entry & 3]);
        const u32 id = w.ships.create(s);
        if (!co.unlimited) {
            co.money -= price;
            co.month.vehicles += price;
            co.total.vehicles += price;
        }
        // Its stops collect its cargo from now on.
        if (vt.cargo >= 0)
            for (const LineStop& stop : line->stops)
                if (Station* st = w.stations.get(stop.station)) st->cargo[vt.cargo].active = true;
        world_event(w, EventType::ShipBought, id, static_cast<u32>(c.a[1]), 0, 0, price);
        w.events.back().mode = kModeWater;
        plan.id = id;
        return plan;
    }
    case CmdType::SellShip: {
        Ship* s = w.ships.get(static_cast<u32>(c.a[0]));
        if (s == nullptr) {
            problem(plan, Err::NoSuchEntity, -1, -1, -1, 0, 0);
            return plan;
        }
        if (s->owner != c.company) problem(plan, Err::NotOwner, -1, -1, -1, 0, 0);
        if (s->state != ShipState::InDepot) problem(plan, Err::TrainNotReady, -1, -1, -1, 0, 0);
        const i64 value = ship_value(w, *s);
        plan.cost = -value;
        plan.cost_vehicles = -value;
        if (!exec || !plan.ok()) return plan;
        if (!co.unlimited) {
            co.money += value;
            co.month.vehicles -= value;
            co.total.vehicles -= value;
        }
        world_event(w, EventType::ShipSold, static_cast<u32>(c.a[0]), 0, 0, 0, value);
        w.events.back().mode = kModeWater;
        w.ships.destroy(static_cast<u32>(c.a[0]));
        return plan;
    }
    case CmdType::ShipSetLine: {
        Ship* s = w.ships.get(static_cast<u32>(c.a[0]));
        if (s == nullptr) {
            problem(plan, Err::NoSuchEntity, -1, -1, -1, 0, 0);
            return plan;
        }
        if (s->owner != c.company) problem(plan, Err::NotOwner, -1, -1, -1, 0, 0);
        const Line* line = c.a[1] >= 0 ? w.lines.get(static_cast<u32>(c.a[1])) : nullptr;
        if (c.a[1] >= 0 && (line == nullptr || line->mode != kModeWater)) problem(plan, Err::ModeMismatch, -1, -1, -1, 0, 0);
        if (!exec || !plan.ok()) return plan;
        s->line = c.a[1] >= 0 ? static_cast<u32>(c.a[1]) : kNoId;
        s->next_stop = 0;
        s->depot_target = kNoId;
        s->hold = false;
        s->retry_in = 0;
        if (s->state != ShipState::InDepot && s->state != ShipState::Berthed && s->state != ShipState::InLock) {
            release_claims(w, *s, static_cast<u32>(c.a[0]));
            s->quay_station = kNoId;
            s->state = ShipState::NoRoute; // it looks for its way at once
        }
        return plan;
    }
    case CmdType::ShipToDepot: {
        Ship* s = w.ships.get(static_cast<u32>(c.a[0]));
        if (s == nullptr) {
            problem(plan, Err::NoSuchEntity, -1, -1, -1, 0, 0);
            return plan;
        }
        if (s->owner != c.company) problem(plan, Err::NotOwner, -1, -1, -1, 0, 0);
        u32 depot = c.a[1] >= 0 ? static_cast<u32>(c.a[1]) : kNoId;
        if (depot == kNoId) { // the company's nearest shipyard, by straight distance
            i32 sx = 0, sy = 0;
            ship_pos(*s, sx, sy);
            i64 best = static_cast<i64>(1) << 60;
            for (u32 i = 0; i < w.depots.slot_count(); ++i) {
                if (!w.depots.alive_at(i)) continue;
                const Depot& d = w.depots.at(i);
                if (d.mode != kModeWater || d.owner != c.company) continue;
                const i64 dx = m.tile_x(d.tile) * kTileMm - sx, dy = m.tile_y(d.tile) * kTileMm - sy;
                if (dx * dx + dy * dy < best) {
                    best = dx * dx + dy * dy;
                    depot = w.depots.id_at(i);
                }
            }
        }
        if (water_depot(w, depot) == nullptr) problem(plan, Err::NotAShipyard, -1, -1, -1, 0, 0);
        if (!exec || !plan.ok()) return plan;
        s->depot_target = depot;
        s->hold = false;
        if (s->state == ShipState::InDepot) {
            if (s->depot == depot) {
                s->depot_target = kNoId;
                s->hold = true;
            }
        } else if (s->state != ShipState::Berthed && s->state != ShipState::InLock) {
            release_claims(w, *s, static_cast<u32>(c.a[0]));
            s->quay_station = kNoId;
            s->state = ShipState::NoRoute;
            s->retry_in = 0;
        }
        return plan;
    }
    default: break;
    }
    problem(plan, Err::UnknownCommand, -1, -1, -1, 0, 0);
    return plan;
}

// ---- The month: running costs -----------------------------------------------------------------

void ships_close_month(World& w) {
    for (u32 i = 0; i < w.ships.slot_count(); ++i) {
        if (!w.ships.alive_at(i)) continue;
        Ship& s = w.ships.at(i);
        const VehicleType* vt = ships_impl::ship_type(w, s);
        if (vt != nullptr && s.state != ShipState::InDepot && s.owner < kMaxCompanies && !w.companies[s.owner].unlimited) {
            const TierRules* tr = w.tier_rules();
            i64 year = vt->running_cost;
            const i32 past = train_life_permille(w, s) - 1000; // an old boat costs more to keep going, as an old train does
            if (past > 0) year = year * (1000 + min_of<i64>(1000, 30 * (static_cast<i64>(past) * vt->life_years / 1000))) / 1000;
            const i64 cost = (tr != nullptr ? scale_permille(year, tr->running_permille) : year) / 12;
            Company& co = w.companies[s.owner];
            co.money -= cost;
            co.month.running += cost;
            co.total.running += cost;
            s.month.cost += cost;
            if (Line* line = w.lines.get(s.line)) line->month.cost += cost;
        }
        s.last_month = s.month;
        s.month = MoneyPair();
    }
}

} // namespace wb
