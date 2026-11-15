// Water: classes of water, canals and locks (docs/mechanics/15-water.md, docs/core/api.md 22).
// Building commands plan first, like the railway's (build.cpp), and keep an undo record.
#include <algorithm>

#include "sim_internal.h"
#include "water_internal.h"
#include "wb/water.h"

namespace wb {

// From build.cpp (namespace build_impl): the shared parts of every building command.
namespace build_impl {
void problem(Plan& p, Err code, i32 x, i32 y, i32 item, i32 n1, i32 n2);
void finish_money(const World& w, const Command& c, Plan& plan);
void book_construction(World& w, u8 company, i64 cost);
void keep_undo(World& w, UndoRecord& rec, const Command& c, i64 money);
void clear_loose_objects(World& w, std::vector<u32> tiles, UndoRecord* rec);
} // namespace build_impl

// ---- Classes ------------------------------------------------------------------------------

i32 water_depth(const Map& m, i32 x, i32 y) {
    if (!m.has_tile(x, y)) return 0;
    const Tile& t = m.tile(x, y);
    if (!is_water(t)) return 0;
    const u8 k = water_work(t);
    if (k == kWorkCanal || k == kWorkLock) return kCanalDepth;
    const i32 lo = min_of(min_of(m.corner(x, y), m.corner(x + 1, y)), min_of(m.corner(x + 1, y + 1), m.corner(x, y + 1)));
    return max_of(0, t.water_level - lo);
}

bool water_open(const Map& m, i32 x, i32 y) {
    if (!m.has_tile(x, y)) return false;
    const Tile& t = m.tile(x, y);
    if (!is_water(t)) return false;
    const u8 k = water_work(t);
    if (k == kWorkCanal || k == kWorkLock) return true;
    int wet = 0;
    wet += m.corner(x, y) < t.water_level ? 1 : 0;
    wet += m.corner(x + 1, y) < t.water_level ? 1 : 0;
    wet += m.corner(x + 1, y + 1) < t.water_level ? 1 : 0;
    wet += m.corner(x, y + 1) < t.water_level ? 1 : 0;
    return wet >= 2;
}

u8 water_class(const Map& m, i32 x, i32 y) {
    if (!m.has_tile(x, y)) return kWaterNone;
    const Tile& t = m.tile(x, y);
    if (!is_water(t)) return kWaterNone;
    const u8 k = water_work(t);
    if (k == kWorkCanal || k == kWorkLock) return kWaterCanal;
    if (!water_open(m, x, y)) return kWaterNone;
    const i32 d = water_depth(m, x, y);
    return d >= 3 ? kWaterSea : (d >= 2 ? kWaterRiver : (d >= 1 ? kWaterCanal : kWaterNone));
}

// ---- Locks ----------------------------------------------------------------------------------

i32 lock_index_at(const World& w, i32 x, i32 y) {
    for (std::size_t i = 0; i < w.locks.size(); ++i) {
        const Lock& l = w.locks[i];
        const i32 dx = kEdgeDx[l.up];
        const i32 dy = kEdgeDy[l.up];
        const i32 k = dx != 0 ? (x - l.x) * dx : (y - l.y) * dy;
        if (k < 0 || k >= l.length) continue;
        if (l.x + k * dx == x && l.y + k * dy == y) return static_cast<i32>(i);
    }
    return -1;
}

i32 lock_chamber_mm(const Lock& l, u32 tick) {
    const i32 lo = l.low * kLevelMm;
    const i32 hi = (l.low + l.rise) * kLevelMm;
    switch (l.phase) {
    case LockPhase::RestLow: return lo;
    case LockPhase::RestHigh: return hi;
    case LockPhase::Filling:
    case LockPhase::Emptying: {
        const u32 span = l.phase_to > l.phase_from ? l.phase_to - l.phase_from : 1u;
        const u32 done = min_of(tick > l.phase_from ? tick - l.phase_from : 0u, span);
        const i64 f = static_cast<i64>(done) * (hi - lo) / span;
        return l.phase == LockPhase::Filling ? lo + static_cast<i32>(f) : hi - static_cast<i32>(f);
    }
    case LockPhase::Closing: return l.heading == 1 ? lo : hi;   // closing to fill: still low
    case LockPhase::Opening: return l.heading == 1 ? hi : lo;
    }
    return lo;
}

namespace water_impl {

using build_impl::problem;

bool lock_tiles_ok(const Map& m, const Lock& l) {
    for (i32 k = 0; k < l.length; ++k) {
        const i32 x = l.x + k * kEdgeDx[l.up];
        const i32 y = l.y + k * kEdgeDy[l.up];
        if (!m.has_tile(x, y)) return false;
        const Tile& t = m.tile(x, y);
        if (water_work(t) != kWorkLock || water_work_edge(t) != l.up || t.water_level != l.low) return false;
    }
    return true;
}

// The water level of an open water or canal tile a lock may join, or kNoWater.
i32 joinable_level(const Map& m, i32 x, i32 y) {
    if (!m.has_tile(x, y)) return kNoWater;
    const Tile& t = m.tile(x, y);
    if (!is_water(t) || water_work(t) == kWorkLock) return kNoWater;
    if (water_class(m, x, y) == kWaterNone) return kNoWater;
    return t.water_level;
}

} // namespace water_impl

// After tiles changed (a build, a removal, an undo): drop the locks whose tiles are gone, and make
// a lock record for every row of lock tiles that has none (an undone removal).
void water_sync_locks(World& w, const std::vector<u32>& changed) {
    using namespace water_impl;
    Map& m = w.map;
    for (std::size_t i = w.locks.size(); i-- > 0;)
        if (!lock_tiles_ok(m, w.locks[i])) w.locks.erase(w.locks.begin() + static_cast<std::ptrdiff_t>(i));
    for (const u32 ti : changed) {
        const i32 x = m.tile_x(ti);
        const i32 y = m.tile_y(ti);
        const Tile& t = m.tile_at(ti);
        if (water_work(t) != kWorkLock || lock_index_at(w, x, y) >= 0) continue;
        const u8 up = static_cast<u8>(water_work_edge(t));
        const i32 dx = kEdgeDx[up];
        const i32 dy = kEdgeDy[up];
        i32 lx = x, ly = y; // back to the low end
        while (m.has_tile(lx - dx, ly - dy) && water_work(m.tile(lx - dx, ly - dy)) == kWorkLock && water_work_edge(m.tile(lx - dx, ly - dy)) == up) {
            lx -= dx;
            ly -= dy;
        }
        i32 n = 0;
        while (m.has_tile(lx + n * dx, ly + n * dy) && water_work(m.tile(lx + n * dx, ly + n * dy)) == kWorkLock && water_work_edge(m.tile(lx + n * dx, ly + n * dy)) == up) ++n;
        Lock l;
        l.id = m.tile_index(lx, ly);
        l.owner = t.owner == 0xFF ? 0 : t.owner;
        l.x = static_cast<i16>(lx);
        l.y = static_cast<i16>(ly);
        l.up = up;
        l.length = static_cast<u8>(min_of(n, 255));
        l.low = t.water_level;
        const i32 hi = joinable_level(m, lx + n * dx, ly + n * dy);
        l.rise = static_cast<u8>(hi != kNoWater && hi > l.low ? hi - l.low : 1);
        l.phase = LockPhase::RestLow;
        l.idle_since = w.tick;
        auto at = std::lower_bound(w.locks.begin(), w.locks.end(), l.id, [](const Lock& a, u32 id) { return a.id < id; });
        w.locks.insert(at, l);
    }
}

namespace water_impl {

// What may not be built over: track, roads, stations, depots, buildings.
Err tile_taken(const Tile& t) {
    if (t.track != 0 || t.tunnel != kAxisNone || t.guide != 0) return Err::TrackInTheWay;
    if (t.station != 0 || t.depot != 0) return Err::StationInTheWay;
    if (t.road != 0) return Err::RoadInTheWay;
    if ((t.flags & kTileBlocked) != 0) return Err::ObjectInTheWay;
    return Err::Ok;
}

i32 corner_at(const Map& m, i32 x, i32 y, int k) { // 0 SW, 1 SE, 2 NE, 3 NW
    return m.corner(x + ((k == 1 || k == 2) ? 1 : 0), y + (k >= 2 ? 1 : 0));
}

// ---- BuildCanal ----
// Two forms: a0 = the level and ext = (x, y) pairs (one reach); or a1 = 1 and ext = (x, y, info)
// triples, info = level | lock << 8 | up edge << 9 | rise << 11, where the waterway climbs or falls
// through locks of three tiles (wb::tool::drag_waterway).
void plan_canal(const World& w, const Command& c, Plan& plan, std::vector<std::pair<u32, Tile>>& out) {
    const Map& m = w.map;
    const std::size_t stride = c.a[1] == 1 ? 3 : 2;
    const std::size_t n = c.ext.size() / stride;
    if (n == 0 || (stride == 2 && (c.a[0] < 0 || c.a[0] > kMaxHeight - 1))) {
        problem(plan, Err::BadArgument, -1, -1, -1, 0, 0);
        return;
    }
    const auto tx_ = [&](std::size_t i) { return c.ext[stride * i]; };
    const auto ty_ = [&](std::size_t i) { return c.ext[stride * i + 1]; };
    const auto info_ = [&](std::size_t i) { return stride == 3 ? c.ext[stride * i + 2] : c.a[0]; };
    i64 locks_cost = 0;
    for (std::size_t i = 0; i < n; ++i) {
        const i32 x = tx_(i);
        const i32 y = ty_(i);
        const i32 info = info_(i);
        const i32 level = info & 0xFF;
        const bool is_lock = stride == 3 && ((info >> 8) & 1) != 0;
        const i32 up = (info >> 9) & 3;
        const i32 rise = (info >> 11) & 7;
        PlanItem it;
        it.what = is_lock ? PlanWhat::Lock : PlanWhat::Canal;
        it.x = x;
        it.y = y;
        it.level = static_cast<i8>(level);
        if (is_lock) {
            it.piece = static_cast<u8>(up);
            it.rail = static_cast<u8>(rise);
        }
        plan.items.push_back(it);
        const i32 item = static_cast<i32>(plan.items.size()) - 1;
        if (!m.has_tile(x, y) || level < 1 || level >= kMaxHeight) {
            problem(plan, m.has_tile(x, y) ? Err::BadArgument : Err::OutOfMap, x, y, item, 0, 0);
            continue;
        }
        bool dup = false;
        for (const auto& o : out) dup = dup || o.first == m.tile_index(x, y);
        if (dup) {
            plan.items[static_cast<std::size_t>(item)].action = PlanAction::Keep;
            continue;
        }
        const Tile& t = m.tile(x, y);
        if (!is_lock && is_water(t) && (water_work(t) == kWorkCanal || water_work(t) == kWorkLock || water_open(m, x, y))) {
            // Already water a ship can use: kept when it is at the canal's level.
            plan.items[static_cast<std::size_t>(item)].action = PlanAction::Keep;
            if (water_work(t) != kWorkLock && t.water_level != level) problem(plan, Err::WaterLevelDiffers, x, y, item, t.water_level, level);
            continue;
        }
        if (is_lock && water_work(t) == kWorkLock) {
            problem(plan, Err::AlreadyBuilt, x, y, item, 0, 0);
            continue;
        }
        const Err taken = tile_taken(t);
        if (taken != Err::Ok) {
            problem(plan, taken, x, y, item, 0, 0);
            continue;
        }
        const i32 top = is_lock ? level + rise : level;
        if (deck_level(t) != kNoWater && deck_level(t) < top + 3) {
            problem(plan, Err::NoClearance, x, y, item, 0, 0);
            continue;
        }
        if (ship_on_tile(w, x, y)) {
            problem(plan, Err::ShipInTheWay, x, y, item, 0, 0);
            continue;
        }
        i64 earth = 0;
        i32 worst_hi = 0, worst_lo = 0;
        for (int k = 0; k < 4; ++k) {
            const i32 cz = corner_at(m, x, y, k);
            const i32 d = cz - (top + 1); // land minus copings (a lock's: the high water's)
            plan.items[static_cast<std::size_t>(item)].d[k] = static_cast<i8>(clamp_of(d, -127, 127));
            if (is_lock) {
                if (d > 0) earth += d;
                worst_hi = max_of(worst_hi, d);
                worst_lo = max_of(worst_lo, (level - 2) - cz);
            } else {
                earth += abs_of(d);
                worst_hi = max_of(worst_hi, d);
                worst_lo = max_of(worst_lo, -d);
            }
        }
        if (worst_hi > kCanalCutReach) problem(plan, Err::CanalLandTooHigh, x, y, item, worst_hi, kCanalCutReach);
        else if (!is_lock && worst_lo > kCanalBankReach) problem(plan, Err::CanalLandTooLow, x, y, item, worst_lo, kCanalBankReach);
        else if (is_lock && worst_lo > 0) problem(plan, Err::CanalLandTooLow, x, y, item, worst_lo + 2, 2);
        const i64 cost = (is_lock ? balance::kLockTile : balance::kCanalTile) + earth * balance::kEarthUnit;
        plan.items[static_cast<std::size_t>(item)].cost = static_cast<i32>(cost);
        plan.cost += cost;
        plan.cost_track += is_lock ? balance::kLockTile : balance::kCanalTile;
        plan.cost_earth += earth * balance::kEarthUnit;
        if (is_lock && (i == 0 || ((info_(i - 1) >> 8) & 1) == 0)) locks_cost += balance::kLockBase + balance::kLockPerMetre * rise; // a lock's first tile
        // The towpath: on the left looking along the drag, unless water is there.
        const i32 nx = i + 1 < n ? tx_(i + 1) : x;
        const i32 ny = i + 1 < n ? ty_(i + 1) : y;
        const i32 px = i > 0 ? tx_(i - 1) : x;
        const i32 py = i > 0 ? ty_(i - 1) : y;
        i32 hx = nx - x, hy = ny - y;
        if (hx == 0 && hy == 0) {
            hx = x - px;
            hy = y - py;
        }
        int left = kEdgeN; // heading east (or a single tile): north
        if (hx < 0) left = kEdgeS;
        else if (hy > 0) left = kEdgeW;
        else if (hy < 0) left = kEdgeE;
        if (m.has_tile(x + kEdgeDx[left], y + kEdgeDy[left]) && is_water(m.tile(x + kEdgeDx[left], y + kEdgeDy[left]))) left = (left + 2) & 3;
        Tile nt = t;
        nt.ground = static_cast<u8>(Ground::Water);
        nt.water_level = static_cast<i8>(level);
        nt.ground_var = is_lock ? water_var(kWorkLock, up, 0) : water_var(kWorkCanal, left, 0);
        nt.owner = c.company;
        nt.forest_type = 0;
        nt.forest_density = 0;
        out.emplace_back(m.tile_index(x, y), nt);
    }
    plan.cost += locks_cost;
    plan.cost_track += locks_cost;
    // Each lock of the waterway: three tiles in a row along their up edge, water at its low level
    // before it and at its high level beyond it (in this command or already there).
    if (stride == 3)
        for (std::size_t i = 0; i < n; ++i) {
            const i32 info = info_(i);
            if (((info >> 8) & 1) == 0 || (i > 0 && ((info_(i - 1) >> 8) & 1) != 0)) continue;
            const i32 up = (info >> 9) & 3, rise = (info >> 11) & 7, low = info & 0xFF;
            const i32 dx = kEdgeDx[up], dy = kEdgeDy[up];
            bool row = i + 2 < n;
            for (std::size_t k = 1; row && k < 3; ++k)
                row = tx_(i + k) == tx_(i) + static_cast<i32>(k) * dx && ty_(i + k) == ty_(i) + static_cast<i32>(k) * dy && ((info_(i + k) >> 8) & 1) != 0;
            if (!row) {
                problem(plan, Err::NotStraight, tx_(i), ty_(i), static_cast<i32>(i), 0, 0);
                continue;
            }
            if (rise < 1 || rise > kLockMaxRise) problem(plan, Err::LockRiseTooHigh, tx_(i), ty_(i), static_cast<i32>(i), rise, kLockMaxRise);
            // The water at each end: a tile of this command, else the map.
            const auto level_at = [&](i32 qx, i32 qy) -> i32 {
                for (std::size_t q = 0; q < n; ++q)
                    if (tx_(q) == qx && ty_(q) == qy) return ((info_(q) >> 8) & 1) != 0 ? kNoWater : (info_(q) & 0xFF);
                return joinable_level(m, qx, qy);
            };
            if (level_at(tx_(i) - dx, ty_(i) - dy) != low) problem(plan, Err::LockNoWaterBelow, tx_(i) - dx, ty_(i) - dy, static_cast<i32>(i), 0, 0);
            if (level_at(tx_(i) + 3 * dx, ty_(i) + 3 * dy) != low + rise) problem(plan, Err::LockNoWaterAbove, tx_(i) + 3 * dx, ty_(i) + 3 * dy, static_cast<i32>(i), 0, 0);
        }
}

// ---- RemoveCanal ----
void plan_remove_canal(const World& w, const Command& c, Plan& plan, std::vector<std::pair<u32, Tile>>& out) {
    const Map& m = w.map;
    const i32 x0 = min_of(c.a[0], c.a[2]), x1 = max_of(c.a[0], c.a[2]);
    const i32 y0 = min_of(c.a[1], c.a[3]), y1 = max_of(c.a[1], c.a[3]);
    if (!m.has_tile(x0, y0) || !m.has_tile(x1, y1) || (x1 - x0 + 1) * (y1 - y0 + 1) > 4096) {
        problem(plan, Err::OutOfMap, x0, y0, -1, 0, 0);
        return;
    }
    for (i32 y = y0; y <= y1; ++y)
        for (i32 x = x0; x <= x1; ++x) {
            const Tile& t = m.tile(x, y);
            if (water_work(t) != kWorkCanal) continue;
            PlanItem it;
            it.what = PlanWhat::Canal;
            it.action = PlanAction::Remove;
            it.x = x;
            it.y = y;
            it.level = t.water_level;
            plan.items.push_back(it);
            const i32 item = static_cast<i32>(plan.items.size()) - 1;
            if (t.owner != c.company) {
                problem(plan, Err::NotOwner, x, y, item, 0, 0);
                continue;
            }
            if (ship_on_tile(w, x, y)) {
                problem(plan, Err::ShipInTheWay, x, y, item, 0, 0);
                continue;
            }
            const i64 back = -(balance::kCanalTile * balance::kSalvagePercent / 100);
            plan.items[static_cast<std::size_t>(item)].cost = static_cast<i32>(back);
            plan.cost += back;
            plan.cost_track += back;
            Tile nt = t;
            nt.ground = static_cast<u8>(Ground::Meadow);
            nt.water_level = kNoWater;
            nt.ground_var = 0;
            nt.owner = 0xFF;
            out.emplace_back(m.tile_index(x, y), nt);
        }
    if (plan.items.empty()) problem(plan, Err::NothingThere, x0, y0, -1, 0, 0);
}

// ---- BuildLock ----
void plan_lock(const World& w, const Command& c, Plan& plan, std::vector<std::pair<u32, Tile>>& out) {
    const Map& m = w.map;
    const i32 x = c.a[0], y = c.a[1], up = c.a[2], len = c.a[3];
    if (up < 0 || up > 3 || len < kLockMinTiles || len > kLockMaxTiles) {
        problem(plan, Err::BadArgument, x, y, -1, 0, 0);
        return;
    }
    const i32 dx = kEdgeDx[up], dy = kEdgeDy[up];
    const i32 low = joinable_level(m, x - dx, y - dy);
    const i32 high = joinable_level(m, x + len * dx, y + len * dy);
    if (low == kNoWater) problem(plan, Err::LockNoWaterBelow, x - dx, y - dy, -1, 0, 0);
    if (high == kNoWater) problem(plan, Err::LockNoWaterAbove, x + len * dx, y + len * dy, -1, 0, 0);
    const i32 rise = (low != kNoWater && high != kNoWater) ? high - low : 1;
    if (rise <= 0) problem(plan, Err::LockRiseNone, x, y, -1, rise, 0);
    else if (rise > kLockMaxRise) problem(plan, Err::LockRiseTooHigh, x, y, -1, rise, kLockMaxRise);
    const i32 lo = low != kNoWater ? low : (high != kNoWater ? high - 1 : 0);
    const i32 hi = lo + max_of(rise, 1);
    i64 earth = 0;
    for (i32 k = 0; k < len; ++k) {
        const i32 tx = x + k * dx, ty = y + k * dy;
        PlanItem it;
        it.what = PlanWhat::Lock;
        it.x = tx;
        it.y = ty;
        it.piece = static_cast<u8>(up);
        it.level = static_cast<i8>(lo);
        it.rail = static_cast<u8>(max_of(rise, 0));
        plan.items.push_back(it);
        const i32 item = static_cast<i32>(plan.items.size()) - 1;
        if (!m.has_tile(tx, ty)) {
            problem(plan, Err::OutOfMap, tx, ty, item, 0, 0);
            continue;
        }
        const Tile& t = m.tile(tx, ty);
        if (water_work(t) == kWorkLock) {
            problem(plan, Err::AlreadyBuilt, tx, ty, item, 0, 0);
            continue;
        }
        const Err taken = tile_taken(t);
        if (taken != Err::Ok) {
            problem(plan, taken, tx, ty, item, 0, 0);
            continue;
        }
        if (deck_level(t) != kNoWater && deck_level(t) < hi + 3) {
            problem(plan, Err::NoClearance, tx, ty, item, 0, 0);
            continue;
        }
        if (ship_on_tile(w, tx, ty)) {
            problem(plan, Err::ShipInTheWay, tx, ty, item, 0, 0);
            continue;
        }
        i32 worst_hi = 0, worst_lo = 0;
        for (int q = 0; q < 4; ++q) {
            const i32 cz = corner_at(m, tx, ty, q);
            const i32 d = cz - (hi + 1);
            plan.items[static_cast<std::size_t>(item)].d[q] = static_cast<i8>(clamp_of(d, -127, 127));
            if (d > 0) earth += d;
            worst_hi = max_of(worst_hi, d);
            worst_lo = max_of(worst_lo, (lo - 2) - cz);
        }
        if (worst_hi > kCanalCutReach) problem(plan, Err::CanalLandTooHigh, tx, ty, item, worst_hi, kCanalCutReach);
        else if (worst_lo > 0) problem(plan, Err::CanalLandTooLow, tx, ty, item, worst_lo + 2, 2);
        Tile nt = t;
        nt.ground = static_cast<u8>(Ground::Water);
        nt.water_level = static_cast<i8>(lo);
        nt.ground_var = water_var(kWorkLock, up, 0);
        nt.owner = c.company;
        nt.forest_type = 0;
        nt.forest_density = 0;
        out.emplace_back(m.tile_index(tx, ty), nt);
    }
    const i64 structure = balance::kLockBase + balance::kLockPerMetre * max_of(rise, 0) + balance::kLockTile * len;
    plan.cost += structure + earth * balance::kEarthUnit;
    plan.cost_track += structure;
    plan.cost_earth += earth * balance::kEarthUnit;
    if (!plan.items.empty()) plan.items[0].cost = static_cast<i32>(structure + earth * balance::kEarthUnit);
    plan.id = m.has_tile(x, y) ? m.tile_index(x, y) : kNoId;
}

// ---- RemoveLock ----
void plan_remove_lock(const World& w, const Command& c, Plan& plan, std::vector<std::pair<u32, Tile>>& out) {
    const Map& m = w.map;
    const u32 id = static_cast<u32>(c.a[0]);
    const Lock* lk = nullptr;
    for (const Lock& l : w.locks) lk = l.id == id ? &l : lk;
    if (lk == nullptr) {
        problem(plan, Err::NoSuchEntity, -1, -1, -1, 0, 0);
        return;
    }
    if (lk->owner != c.company) problem(plan, Err::NotOwner, lk->x, lk->y, -1, 0, 0);
    if (lk->ship != kNoId && lk->phase != LockPhase::RestLow && lk->phase != LockPhase::RestHigh) problem(plan, Err::ShipInTheWay, lk->x, lk->y, -1, 0, 0);
    for (i32 k = 0; k < lk->length; ++k) {
        const i32 tx = lk->x + k * kEdgeDx[lk->up], ty = lk->y + k * kEdgeDy[lk->up];
        PlanItem it;
        it.what = PlanWhat::Lock;
        it.action = PlanAction::Remove;
        it.x = tx;
        it.y = ty;
        it.piece = lk->up;
        it.level = lk->low;
        it.rail = lk->rise;
        plan.items.push_back(it);
        if (ship_on_tile(w, tx, ty)) problem(plan, Err::ShipInTheWay, tx, ty, static_cast<i32>(plan.items.size()) - 1, 0, 0);
        Tile nt = m.tile(tx, ty);
        nt.ground = static_cast<u8>(Ground::Meadow);
        nt.water_level = kNoWater;
        nt.ground_var = 0;
        nt.owner = 0xFF;
        out.emplace_back(m.tile_index(tx, ty), nt);
    }
    const i64 back = -((balance::kLockBase + balance::kLockTile * lk->length) * balance::kSalvagePercent / 100);
    plan.cost += back;
    plan.cost_track += back;
}

} // namespace water_impl

void clear_edges_across(World& w, const std::vector<u32>& tiles, i32 margin, UndoRecord& rec) {
    if (tiles.empty()) return;
    Map& m = w.map;
    std::vector<u32> grown; // the tiles and the margin round them
    for (const u32 ti : tiles)
        for (i32 dy = -margin; dy <= margin; ++dy)
            for (i32 dx = -margin; dx <= margin; ++dx)
                if (m.has_tile(m.tile_x(ti) + dx, m.tile_y(ti) + dy)) grown.push_back(m.tile_index(m.tile_x(ti) + dx, m.tile_y(ti) + dy));
    std::sort(grown.begin(), grown.end());
    grown.erase(std::unique(grown.begin(), grown.end()), grown.end());
    // sin of a whole number of degrees, 0..90, times 1024 (Bhaskara's approximation).
    const auto sin_deg = [](i32 d) { return static_cast<i32>(static_cast<i64>(4096) * d * (180 - d) / (40500 - d * (180 - d))); };
    for (u32 i = 0; i < m.objects.slot_count(); ++i) {
        if (!m.objects.alive_at(i)) continue;
        const MapObject o = m.objects.at(i);
        if ((w.content->objects[o.type].flags & kObjEdge) == 0) continue;
        // Its direction: east-west at rotation 0, turned counter-clockwise by rot and fine.
        const i32 deg = (o.rot & 3) * 90 + o.fine * 90 / 64;
        const i32 q = (deg / 90) & 3, r = deg % 90;
        i32 c = sin_deg(90 - r), s = sin_deg(r); // cos, sin of the part within the quarter (x 1024)
        for (i32 k = 0; k < q; ++k) {
            const i32 t = c;
            c = -s;
            s = t;
        }
        bool hit = false;
        for (i32 step = -4; step <= 4 && !hit; ++step) { // nine points along its 8 m
            const i32 x = o.x_mm + c * step * 1000 / 1024, y = o.y_mm + s * step * 1000 / 1024;
            const i32 tx = x / kTileMm, ty = y / kTileMm;
            hit = x >= 0 && y >= 0 && m.has_tile(tx, ty) && std::binary_search(grown.begin(), grown.end(), m.tile_index(tx, ty));
        }
        if (!hit) continue;
        UndoObject gone;
        gone.id = m.objects.id_at(i);
        gone.object = o;
        rec.objects.push_back(gone);
        m.objects.destroy(m.objects.id_at(i));
    }
}

namespace water_impl {

void apply_tiles(World& w, const std::vector<std::pair<u32, Tile>>& tiles, UndoRecord& rec, bool clear) {
    std::vector<u32> built;
    for (const auto& ch : tiles) {
        UndoTile ut;
        ut.index = ch.first;
        ut.before = w.map.tile_at(ch.first);
        rec.tiles.push_back(ut);
        w.map.tile_at(ch.first) = ch.second;
        built.push_back(ch.first);
    }
    if (clear) {
        build_impl::clear_loose_objects(w, built, &rec);
        clear_edges_across(w, built, 0, rec);
        // The towpath kept clear: the trees of the land beside it (their crowns would stand on the path) and any
        // loose object within 3 m beyond the path's edge go too.
        {
            Map& m = w.map;
            struct Strip {
                i32 x0, y0, x1, y1; // mm
            };
            std::vector<Strip> strips;
            for (const auto& ch : tiles) {
                const Tile& t = m.tile_at(ch.first);
                if (water_work(t) != kWorkCanal) continue;
                const Edge e = water_work_edge(t);
                const i32 x = m.tile_x(ch.first), y = m.tile_y(ch.first);
                const i32 nx = x + kEdgeDx[e], ny = y + kEdgeDy[e];
                if (m.has_tile(nx, ny) && !is_water(m.tile(nx, ny)) && m.tile(nx, ny).forest_density != 0) {
                    UndoTile ut;
                    ut.index = m.tile_index(nx, ny);
                    ut.before = m.tile(nx, ny);
                    rec.tiles.push_back(ut);
                    m.tile(nx, ny).forest_density = 0;
                    m.tile(nx, ny).forest_type = 0;
                }
                const i32 ex = e == kEdgeE ? (x + 1) * kTileMm : (e == kEdgeW ? x * kTileMm : -1), ey = e == kEdgeN ? (y + 1) * kTileMm : (e == kEdgeS ? y * kTileMm : -1);
                if (ex >= 0) strips.push_back(Strip{ex - 3000, y * kTileMm, ex + 3000, (y + 1) * kTileMm});
                else strips.push_back(Strip{x * kTileMm, ey - 3000, (x + 1) * kTileMm, ey + 3000});
            }
            if (!strips.empty())
                for (u32 i = 0; i < m.objects.slot_count(); ++i) {
                    if (!m.objects.alive_at(i)) continue;
                    const MapObject& o = m.objects.at(i);
                    if ((w.content->objects[o.type].flags & (kObjBlocks | kObjOnWater | kObjEdge)) != 0) continue;
                    bool on = false;
                    for (const Strip& sp : strips) on = on || (o.x_mm >= sp.x0 && o.x_mm <= sp.x1 && o.y_mm >= sp.y0 && o.y_mm <= sp.y1);
                    if (!on) continue;
                    UndoObject gone;
                    gone.id = m.objects.id_at(i);
                    gone.object = o;
                    rec.objects.push_back(gone);
                    m.objects.destroy(m.objects.id_at(i));
                }
        }
        // What stands in the water there goes too: reeds, lilies, a weir's bay where a lock takes it.
        std::vector<u32> sorted = built;
        std::sort(sorted.begin(), sorted.end());
        Map& m = w.map;
        for (u32 i = 0; i < m.objects.slot_count(); ++i) {
            if (!m.objects.alive_at(i)) continue;
            const MapObject& o = m.objects.at(i);
            const u8 of = w.content->objects[o.type].flags;
            if ((of & kObjOnWater) == 0 || (of & kObjBlocks) != 0) continue;
            const i32 tx = min_of(o.x_mm / kTileMm, m.width() - 1);
            const i32 ty = min_of(o.y_mm / kTileMm, m.height() - 1);
            if (!std::binary_search(sorted.begin(), sorted.end(), m.tile_index(tx, ty))) continue;
            UndoObject gone;
            gone.id = m.objects.id_at(i);
            gone.object = o;
            rec.objects.push_back(gone);
            m.objects.destroy(m.objects.id_at(i));
        }
    }
    for (UndoTile& ut : rec.tiles) ut.after = w.map.tile_at(ut.index);
    water_sync_locks(w, built);
    w.graph_dirty = true;
    ++w.track_revision;
    ++w.land_revision;
    world_event(w, EventType::LandChanged, 0, 0);
}

} // namespace water_impl

bool water_handles(CmdType t) {
    switch (t) {
    case CmdType::BuildCanal:
    case CmdType::RemoveCanal:
    case CmdType::BuildLock:
    case CmdType::RemoveLock:
    case CmdType::BuildQuay:
    case CmdType::RemoveQuay:
    case CmdType::BuildShipyard:
    case CmdType::RemoveShipyard:
    case CmdType::BuyShip:
    case CmdType::SellShip:
    case CmdType::ShipSetLine:
    case CmdType::ShipToDepot: return true;
    default: break;
    }
    return false;
}

Plan water_command(World& w, const Command& c, bool exec) {
    using namespace water_impl;
    Plan plan;
    std::vector<std::pair<u32, Tile>> tiles;
    bool clear = false;
    switch (c.type) {
    case CmdType::BuildCanal:
        plan_canal(w, c, plan, tiles);
        clear = true;
        break;
    case CmdType::RemoveCanal: plan_remove_canal(w, c, plan, tiles); break;
    case CmdType::BuildLock:
        plan_lock(w, c, plan, tiles);
        clear = true;
        break;
    case CmdType::RemoveLock: plan_remove_lock(w, c, plan, tiles); break;
    default: return ship_command(w, c, exec);
    }
    build_impl::finish_money(w, c, plan);
    if (exec && plan.ok() && !tiles.empty()) {
        UndoRecord rec;
        apply_tiles(w, tiles, rec, clear);
        build_impl::book_construction(w, c.company, plan.cost);
        build_impl::keep_undo(w, rec, c, plan.cost);
    }
    return plan;
}

// ---- Tools ------------------------------------------------------------------------------------

std::vector<std::pair<i32, i32>> find_ports(const Map& m) {
    std::vector<std::pair<i32, i32>> out;
    for (i32 x = m.width() / 2; x + 1 < m.width(); ++x) {
        i32 run = 0;
        for (i32 y = 0; y < m.height(); ++y) {
            const bool ok = !is_water(m.tile(x, y)) && water_class(m, x + 1, y) == kWaterSea && water_depth(m, x + 1, y) >= 3 &&
                            m.tile_high(x, y) <= m.tile(x + 1, y).water_level + kQuayMaxHeight;
            run = ok ? run + 1 : 0;
            if (run == 6) out.emplace_back(x, y - 5);
        }
    }
    std::sort(out.begin(), out.end(), [](const std::pair<i32, i32>& a, const std::pair<i32, i32>& b) { return a.second != b.second ? a.second < b.second : a.first < b.first; });
    return out;
}

namespace tool {

Command drag_canal(const Map& m, const Content& /*content*/, i32 x0, i32 y0, i32 x1, i32 y1, bool bend_late) {
    using namespace water_impl;
    Command c;
    c.type = CmdType::BuildCanal;
    if (!m.has_tile(x0, y0) || !m.has_tile(x1, y1)) return c;
    // The tiles: along x then y (or y then x with bend_late).
    const auto push = [&](i32 x, i32 y) {
        c.ext.push_back(x);
        c.ext.push_back(y);
    };
    i32 x = x0, y = y0;
    push(x, y);
    const auto run_x = [&] {
        while (x != x1) {
            x += x1 > x ? 1 : -1;
            push(x, y);
        }
    };
    const auto run_y = [&] {
        while (y != y1) {
            y += y1 > y ? 1 : -1;
            push(x, y);
        }
    };
    if (bend_late) {
        run_y();
        run_x();
    } else {
        run_x();
        run_y();
    }
    // The level: the water it starts from (the first tile, or open water or a canal beside it),
    // else the copings at the first tile's lowest corner.
    i32 level = kNoWater;
    if (joinable_level(m, x0, y0) != kNoWater) level = joinable_level(m, x0, y0);
    for (int e = 0; e < 4 && level == kNoWater; ++e) level = joinable_level(m, x0 + kEdgeDx[e], y0 + kEdgeDy[e]);
    if (level == kNoWater) {
        i32 lo = kMaxHeight;
        for (int k = 0; k < 4; ++k) lo = min_of(lo, corner_at(m, x0, y0, k));
        level = max_of(0, lo - 1);
    }
    c.a[0] = level;
    return c;
}

// A waterway: a canal from (x0, y0) to (x1, y1) that keeps to the land, climbing or falling through
// a lock of three tiles wherever the land leaves the canal's reach (BuildCanal with a1 = 1).
Command drag_waterway(const Map& m, const Content& content, i32 x0, i32 y0, i32 x1, i32 y1, bool bend_late) {
    using namespace water_impl;
    const Command simple = drag_canal(m, content, x0, y0, x1, y1, bend_late);
    Command c;
    c.type = CmdType::BuildCanal;
    c.a[0] = simple.a[0];
    c.a[1] = 1;
    const std::size_t n = simple.ext.size() / 2;
    if (n == 0) return c;
    const auto tx = [&](std::size_t i) { return simple.ext[2 * i]; };
    const auto ty = [&](std::size_t i) { return simple.ext[2 * i + 1]; };
    const auto fits = [&](std::size_t i, i32 level) {
        if (level < 1 || !m.has_tile(tx(i), ty(i))) return false;
        for (int k = 0; k < 4; ++k) {
            const i32 cz = corner_at(m, tx(i), ty(i), k);
            if (cz < level + 1 - kCanalBankReach || cz > level + 1 + kCanalCutReach) return false;
        }
        return true;
    };
    const auto edge_of = [](i32 dx, i32 dy) { return dx > 0 ? kEdgeE : (dx < 0 ? kEdgeW : (dy > 0 ? kEdgeN : kEdgeS)); };
    const auto push = [&](std::size_t i, i32 info) {
        c.ext.push_back(tx(i));
        c.ext.push_back(ty(i));
        c.ext.push_back(info);
    };
    i32 level = simple.a[0];
    for (std::size_t i = 0; i < n;) {
        const Tile* t = m.has_tile(tx(i), ty(i)) ? &m.tile(tx(i), ty(i)) : nullptr;
        const bool water_here = t != nullptr && is_water(*t) && water_class(m, tx(i), ty(i)) != kWaterNone;
        if (water_here || fits(i, level) || i + 3 >= n) {
            push(i, level);
            ++i;
            continue;
        }
        // The land leaves the canal's reach: a lock on this tile and the next two, straight on.
        const i32 dx = tx(i + 1) - tx(i), dy = ty(i + 1) - ty(i);
        const bool straight = tx(i + 2) - tx(i + 1) == dx && ty(i + 2) - ty(i + 1) == dy && (i == 0 || (tx(i) - tx(i - 1) == dx && ty(i) - ty(i - 1) == dy));
        i32 hi_corner = 0, lo_corner = kMaxHeight;
        for (int k = 0; k < 4; ++k) {
            hi_corner = max_of(hi_corner, corner_at(m, tx(i), ty(i), k));
            lo_corner = min_of(lo_corner, corner_at(m, tx(i), ty(i), k));
        }
        const bool climb = hi_corner > level + 1 + kCanalCutReach;
        i32 rise = 0;
        for (i32 r = 1; r <= kLockMaxRise && rise == 0; ++r)
            if (fits(i + 3, climb ? level + r : level - r)) rise = r;
        if (!straight || rise == 0) { // no lock fits here: the plan says why at this tile
            push(i, level);
            ++i;
            continue;
        }
        const i32 dir = edge_of(dx, dy);
        if (climb) {
            for (std::size_t k = 0; k < 3; ++k) push(i + k, level | 1 << 8 | dir << 9 | rise << 11);
            level += rise;
        } else { // falling: the lock's low end is its far tile, its high end faces back the way the canal came
            const i32 low = level - rise;
            for (std::size_t k = 3; k-- > 0;) push(i + k, low | 1 << 8 | ((dir + 2) & 3) << 9 | rise << 11);
            level = low;
        }
        i += 3;
    }
    return c;
}

Command lock(i32 x, i32 y, i32 up, i32 length) { return cmd::make(CmdType::BuildLock, x, y, up, length); }

Command suggest_lock(const Map& m, i32 px, i32 py) {
    using namespace water_impl;
    Command best;
    i64 best_score = -1;
    for (i32 r = 0; r <= 2; ++r)
        for (i32 oy = -r; oy <= r; ++oy)
            for (i32 ox = -r; ox <= r; ++ox) {
                if (max_of(abs_of(ox), abs_of(oy)) != r) continue;
                const i32 x = px + ox, y = py + oy;
                for (i32 up = 0; up < 4; ++up)
                    for (i32 len = kLockMaxTiles; len >= kLockMinTiles; --len)
                        for (i32 k = 0; k < len; ++k) {
                            const i32 lx = x - k * kEdgeDx[up], ly = y - k * kEdgeDy[up];
                            const i32 low = joinable_level(m, lx - kEdgeDx[up], ly - kEdgeDy[up]);
                            const i32 high = joinable_level(m, lx + len * kEdgeDx[up], ly + len * kEdgeDy[up]);
                            if (low == kNoWater || high == kNoWater || high - low < 1 || high - low > kLockMaxRise) continue;
                            bool ok = true;
                            i32 land = 0;
                            for (i32 q = 0; q < len && ok; ++q) {
                                const i32 tx = lx + q * kEdgeDx[up], ty = ly + q * kEdgeDy[up];
                                if (!m.has_tile(tx, ty)) {
                                    ok = false;
                                    break;
                                }
                                const Tile& t = m.tile(tx, ty);
                                ok = tile_taken(t) == Err::Ok && water_work(t) != kWorkLock;
                                for (int qq = 0; qq < 4 && ok; ++qq) {
                                    const i32 cz = corner_at(m, tx, ty, qq);
                                    ok = cz - (high + 1) <= kCanalCutReach && cz >= low - 2;
                                }
                                land += is_water(t) ? 0 : 1;
                            }
                            if (!ok) continue;
                            const i64 score = static_cast<i64>(len) * 1000 - r * 100 + land; // long enough for the barges, near the pointer
                            if (score > best_score) {
                                best_score = score;
                                best = lock(lx, ly, up, len);
                            }
                        }
            }
    if (best.type == CmdType::BuildLock) return best;
    // None fits: a lock at the pointer along the way to the nearest water, so that its plan says why.
    i32 up = kEdgeN;
    for (i32 r = 1; r <= 8; ++r)
        for (i32 e = 0; e < 4; ++e)
            if (joinable_level(m, px + r * kEdgeDx[e], py + r * kEdgeDy[e]) != kNoWater) {
                up = (e + 2) & 3; // the water found lies below: the lock climbs away from it
                r = 9;
                break;
            }
    return lock(px, py, up, kLockMinTiles);
}

} // namespace tool

} // namespace wb

namespace wb {

// ---- Saving (the optional block 'WATR' at the end of the state: docs/core/api.md 20.1) ----------

namespace {

void ship_save(Writer& wr, const Ship& s) {
    wr.put_u8(s.owner);
    wr.put_u32(s.line);
    wr.put_u32(static_cast<u32>(s.vehicles.size()));
    for (const u16 v : s.vehicles) wr.put_u16(v);
    wr.put_u32(static_cast<u32>(s.cargo.size()));
    for (const CargoLoad& c : s.cargo) {
        wr.put_u8(c.vehicle);
        wr.put_u8(c.cargo);
        wr.put_u16(c.amount);
        wr.put_u32(c.origin_station);
        wr.put_u32(c.origin_tile);
        wr.put_u32(c.loaded_tick);
    }
    wr.put_u32(s.last_station);
    wr.put_u32(s.depot);
    wr.put_u8(static_cast<u8>(s.reason));
    wr.put_bool(s.loaded_last_step);
    wr.put_i32(s.built_year);
    wr.put_u32(s.built_q16);
    wr.put_bool(s.ever_left);
    wr.put_i64(s.price_paid);
    wr.put_u32(s.built_tick);
    wr.put_i64(s.month.income);
    wr.put_i64(s.month.cost);
    wr.put_i64(s.last_month.income);
    wr.put_i64(s.last_month.cost);
    wr.put_i64(s.income_total);
    wr.put_u8(static_cast<u8>(s.state));
    wr.put_u32(static_cast<u32>(s.route.size()));
    for (const ShipPoint& p : s.route) {
        wr.put_i32(p.x);
        wr.put_i32(p.y);
        wr.put_u8(p.kind);
        wr.put_u32(p.lock);
    }
    wr.put_u32(s.seg);
    wr.put_i32(s.seg_off);
    wr.put_u32(s.frac_q);
    wr.put_i32(s.speed_q);
    wr.put_i32(s.last_move_q);
    wr.put_i64(s.odometer_mm);
    wr.put_u16(s.next_stop);
    wr.put_u32(s.quay_station);
    wr.put_u8(s.quay_part);
    wr.put_bool(s.berth_claimed);
    wr.put_i32(s.berth_off);
    wr.put_u16(s.heading);
    wr.put_u16(s.turn_from);
    wr.put_i32(s.turn_by);
    wr.put_u32(s.turn_left);
    wr.put_u32(s.turn_total);
    wr.put_u8(static_cast<u8>(s.after_turn));
    wr.put_u32(s.stood);
    wr.put_u32(s.retry_in);
    wr.put_u32(s.depot_target);
    wr.put_bool(s.hold);
    wr.put_u32(s.lock_wait);
    wr.put_i32(s.z_mm);
    wr.put_i32(s.z_prev_mm);
}

bool ship_load(Reader& r, Ship& s, const std::vector<u16>& vehicle_map, u32 version) {
    bool bad = false;
    s.owner = r.get_u8();
    s.line = r.get_u32();
    s.vehicles.resize(r.get_count(2));
    for (u16& v : s.vehicles) {
        v = r.get_u16();
        if (v >= vehicle_map.size()) bad = true;
        else v = vehicle_map[v];
    }
    s.cargo.resize(r.get_count(16));
    for (CargoLoad& c : s.cargo) {
        c.vehicle = r.get_u8();
        c.cargo = r.get_u8();
        c.amount = r.get_u16();
        c.origin_station = r.get_u32();
        c.origin_tile = r.get_u32();
        c.loaded_tick = r.get_u32();
    }
    s.last_station = r.get_u32();
    s.depot = r.get_u32();
    s.reason = static_cast<WaitReason>(r.get_u8());
    s.loaded_last_step = r.get_bool();
    s.built_year = r.get_i32();
    s.built_q16 = r.get_u32();
    s.ever_left = r.get_bool();
    s.price_paid = r.get_i64();
    s.built_tick = r.get_u32();
    s.month.income = r.get_i64();
    s.month.cost = r.get_i64();
    s.last_month.income = r.get_i64();
    s.last_month.cost = r.get_i64();
    s.income_total = r.get_i64();
    s.state = static_cast<ShipState>(r.get_u8());
    s.route.resize(r.get_count(13));
    for (ShipPoint& p : s.route) {
        p.x = r.get_i32();
        p.y = r.get_i32();
        p.kind = r.get_u8();
        p.lock = r.get_u32();
    }
    s.seg = r.get_u32();
    s.seg_off = r.get_i32();
    s.frac_q = r.get_u32();
    s.speed_q = r.get_i32();
    s.last_move_q = r.get_i32();
    s.odometer_mm = r.get_i64();
    s.next_stop = r.get_u16();
    s.quay_station = r.get_u32();
    s.quay_part = r.get_u8();
    if (version >= 3) s.berth_claimed = r.get_bool();
    if (version >= 4) s.berth_off = r.get_i32();
    s.heading = r.get_u16();
    s.turn_from = r.get_u16();
    s.turn_by = r.get_i32();
    s.turn_left = r.get_u32();
    s.turn_total = r.get_u32();
    s.after_turn = static_cast<ShipState>(r.get_u8());
    s.stood = r.get_u32();
    s.retry_in = r.get_u32();
    s.depot_target = r.get_u32();
    s.hold = r.get_bool();
    s.lock_wait = r.get_u32();
    s.z_mm = r.get_i32();
    s.z_prev_mm = r.get_i32();
    if (static_cast<u8>(s.state) > 11 || (!s.route.empty() && s.seg >= s.route.size())) bad = true;
    return !bad;
}

} // namespace

void water_save_block(const World& w, std::vector<u8>& out) {
    out.clear();
    if (w.locks.empty() && w.ships.live_count() == 0) return;
    Writer wr(&out);
    wr.put_u32(4); // the block's own version (2: ships without berth_claimed, 3: without berth_off)
    wr.put_u32(static_cast<u32>(w.locks.size()));
    for (const Lock& l : w.locks) {
        wr.put_u32(l.id);
        wr.put_u8(l.owner);
        wr.put_i16(l.x);
        wr.put_i16(l.y);
        wr.put_u8(l.up);
        wr.put_u8(l.length);
        wr.put_i8(l.low);
        wr.put_u8(l.rise);
        wr.put_u8(static_cast<u8>(l.phase));
        wr.put_u8(l.heading);
        wr.put_u32(l.phase_from);
        wr.put_u32(l.phase_to);
        wr.put_u32(l.ship);
        wr.put_u32(l.idle_since);
    }
    // Ships, slot by slot (their ids stay what they were).
    w.ships.save(wr, ship_save);
}

bool water_load_block(World& w, const u8* data, std::size_t n, const std::vector<u16>& vehicle_map) {
    Reader r(data, n);
    const u32 version = r.get_u32();
    if (version < 1 || version > 4) return false;
    w.locks.resize(r.get_count(24));
    for (Lock& l : w.locks) {
        l.id = r.get_u32();
        l.owner = r.get_u8();
        l.x = r.get_i16();
        l.y = r.get_i16();
        l.up = r.get_u8();
        l.length = r.get_u8();
        l.low = r.get_i8();
        l.rise = r.get_u8();
        l.phase = static_cast<LockPhase>(r.get_u8());
        l.heading = r.get_u8();
        l.phase_from = r.get_u32();
        l.phase_to = r.get_u32();
        l.ship = r.get_u32();
        l.idle_since = r.get_u32();
        if (l.up > 3 || static_cast<u8>(l.phase) > 5) return false;
    }
    if (version >= 2) {
        bool bad = false;
        w.ships.load(r, [&](Reader& rr, Ship& s) { bad = !ship_load(rr, s, vehicle_map, version) || bad; });
        if (bad) return false;
    }
    return r.ok() && r.at_end();
}

} // namespace wb
