// Command validation and execution. Every command is one function that first
// checks everything and prices the work, and only then, when `exec` is set,
// changes the world. Validation and execution therefore cannot disagree.
#include <algorithm>
#include "wb/command.h"

#include <string>
#include <vector>

#include "air_internal.h"
#include "sim_internal.h"
#include "wb/balance.h"

namespace wb {

namespace command_impl {

constexpr i64 kCostTerraformCorner = 60;
constexpr i64 kCostTrackStraight = 120;
constexpr i64 kCostTrackDiagonal = 90;
constexpr i64 kCostTrackRemove = 20;
constexpr i64 kCostBridgeTile = 700;
constexpr i64 kCostBridgePerLevel = 90;
constexpr i64 kCostTunnelTile = 1100;
constexpr i64 kCostStationTile = 350;
constexpr i64 kCostStructureRemove = 100;
constexpr i32 kClearanceLevels = 6; // free height a train needs under a bridge or over a tunnel
constexpr i32 kTunnelWaterCover = 3;
constexpr std::size_t kMaxLineStops = 64;
constexpr std::size_t kMaxTrainVehicles = 64;

CmdResult fail(Err e, i32 x = -1, i32 y = -1) {
    CmdResult r;
    r.err = e;
    r.x = x;
    r.y = y;
    return r;
}

CmdResult done(i64 cost = 0, u32 id = kNoId) {
    CmdResult r;
    r.cost = cost;
    r.id = id;
    return r;
}

struct Rect {
    i32 x0, y0, x1, y1;
};

bool rect_from(const Map& m, const Command& c, Rect& r) {
    r.x0 = min_of(c.a[0], c.a[2]);
    r.x1 = max_of(c.a[0], c.a[2]);
    r.y0 = min_of(c.a[1], c.a[3]);
    r.y1 = max_of(c.a[1], c.a[3]);
    return m.has_tile(r.x0, r.y0) && m.has_tile(r.x1, r.y1);
}

// A straight row of tiles; reports its axis. A single tile takes its axis from a5.
bool row_from(const Map& m, const Command& c, Rect& r, u8& axis) {
    if (!rect_from(m, c, r)) return false;
    if (r.x0 == r.x1 && r.y0 != r.y1) axis = kAxisNS;
    else if (r.y0 == r.y1 && r.x0 != r.x1) axis = kAxisEW;
    else if (r.x0 == r.x1 && r.y0 == r.y1 && (c.a[5] == kAxisNS || c.a[5] == kAxisEW)) axis = static_cast<u8>(c.a[5]);
    else axis = kAxisNone;
    return true;
}

void land_changed(World& w) {
    ++w.land_revision;
    world_event(w, EventType::LandChanged, 0, 0);
}

void track_changed(World& w) {
    w.graph_dirty = true;
    ++w.track_revision;
    trains_on_track_change(w);
    world_event(w, EventType::TrackChanged, 0, 0);
}

bool any_piece_reserved(const World& w, u32 ti, Layer layer, u8 mask) {
    for (int p = 0; p < kPieceCount; ++p) {
        if ((mask & (1u << p)) == 0) continue;
        if (w.res.holder(make_ref(ti, layer, static_cast<Piece>(p), 0)) != kNoId) return true;
    }
    return false;
}

// ---- Land ------------------------------------------------------------------

CmdResult do_terraform(World& w, const Command& c, bool exec) {
    Map& m = w.map;
    const i32 cx = c.a[0];
    const i32 cy = c.a[1];
    const i32 delta = c.a[2];
    if (!m.has_corner(cx, cy)) return fail(Err::OutOfMap, cx, cy);
    if (delta != 1 && delta != -1) return fail(Err::BadArgument);
    const i32 target = m.corner(cx, cy) + delta;
    if (target < 0 || target > kMaxHeight) return fail(Err::HeightLimit, cx, cy);

    struct Change {
        i32 x, y, h;
    };
    std::vector<Change> changes;
    const auto height_of = [&](i32 x, i32 y) {
        for (const Change& ch : changes)
            if (ch.x == x && ch.y == y) return ch.h;
        return m.corner(x, y);
    };
    // Neighbours follow so that no tile edge gets steeper than kMaxCornerStep.
    changes.push_back({cx, cy, target});
    for (std::size_t i = 0; i < changes.size(); ++i) {
        const Change cur = changes[i];
        for (int e = 0; e < 4; ++e) {
            const i32 nx = cur.x + kEdgeDx[e];
            const i32 ny = cur.y + kEdgeDy[e];
            if (!m.has_corner(nx, ny)) continue;
            const i32 nh = height_of(nx, ny);
            if (delta > 0 && nh < cur.h - kMaxCornerStep) changes.push_back({nx, ny, cur.h - kMaxCornerStep});
            else if (delta < 0 && nh > cur.h + kMaxCornerStep) changes.push_back({nx, ny, cur.h + kMaxCornerStep});
        }
    }
    for (const Change& ch : changes) {
        for (i32 ty = ch.y - 1; ty <= ch.y; ++ty) {
            for (i32 tx = ch.x - 1; tx <= ch.x; ++tx) {
                if (!m.has_tile(tx, ty)) continue;
                const Tile& t = m.tile(tx, ty);
                if (t.track != 0 || t.station != 0) return fail(Err::TrackInTheWay, tx, ty);
                if ((t.flags & kTileBlocked) != 0) return fail(Err::ObjectInTheWay, tx, ty);
                const i32 h0 = height_of(tx, ty);
                const i32 h1 = height_of(tx + 1, ty);
                const i32 h2 = height_of(tx + 1, ty + 1);
                const i32 h3 = height_of(tx, ty + 1);
                const i32 lo = min_of(min_of(h0, h1), min_of(h2, h3));
                const i32 hi = max_of(max_of(h0, h1), max_of(h2, h3));
                if (t.bridge != kAxisNone && hi > t.bridge_level) return fail(Err::NoClearance, tx, ty);
                if (t.tunnel != kAxisNone && lo < t.tunnel_level) return fail(Err::NoCover, tx, ty);
                if (t.ground == static_cast<u8>(Ground::Water) && lo >= t.water_level)
                    return fail(Err::WaterInTheWay, tx, ty);
            }
        }
    }
    const i64 cost = kCostTerraformCorner * static_cast<i64>(changes.size());
    if (!exec) return done(cost);
    for (const Change& ch : changes) m.set_corner(ch.x, ch.y, ch.h);
    land_changed(w);
    return done(cost);
}

CmdResult do_set_ground(World& w, const Command& c, bool exec) {
    Map& m = w.map;
    Rect r{};
    if (!rect_from(m, c, r)) return fail(Err::OutOfMap);
    const i32 g = c.a[4];
    if (g < 0 || g >= static_cast<i32>(Ground::Count) || g == static_cast<i32>(Ground::Water)) return fail(Err::BadArgument);
    if (c.a[5] < 0 || c.a[5] > 255) return fail(Err::BadArgument);
    if (!exec) return done();
    for (i32 y = r.y0; y <= r.y1; ++y) {
        for (i32 x = r.x0; x <= r.x1; ++x) {
            Tile& t = m.tile(x, y);
            t.ground = static_cast<u8>(g);
            t.ground_var = static_cast<u8>(c.a[5]);
            t.water_level = kNoWater;
        }
    }
    land_changed(w);
    return done();
}

CmdResult do_set_water(World& w, const Command& c, bool exec) {
    Map& m = w.map;
    Rect r{};
    if (!rect_from(m, c, r)) return fail(Err::OutOfMap);
    const i32 level = c.a[4];
    if (level < 1 || level > kMaxHeight) return fail(Err::BadArgument);
    for (i32 y = r.y0; y <= r.y1; ++y) {
        for (i32 x = r.x0; x <= r.x1; ++x) {
            const Tile& t = m.tile(x, y);
            if (t.track != 0 || t.station != 0) return fail(Err::TrackInTheWay, x, y);
            if ((t.flags & kTileBlocked) != 0) return fail(Err::ObjectInTheWay, x, y);
            if (m.tile_low(x, y) >= level) return fail(Err::NeedsFlatLand, x, y); // nothing here is below the water
            if (t.bridge != kAxisNone && t.bridge_level <= level) return fail(Err::NoClearance, x, y);
            if (t.tunnel != kAxisNone && m.tile_low(x, y) - t.tunnel_level < kTunnelWaterCover)
                return fail(Err::NoCover, x, y);
        }
    }
    if (!exec) return done();
    for (i32 y = r.y0; y <= r.y1; ++y) {
        for (i32 x = r.x0; x <= r.x1; ++x) {
            Tile& t = m.tile(x, y);
            t.ground = static_cast<u8>(Ground::Water);
            t.ground_var = 0;
            t.water_level = static_cast<i8>(level);
            t.forest_type = 0;
            t.forest_density = 0;
        }
    }
    land_changed(w);
    return done();
}

CmdResult do_set_forest(World& w, const Command& c, bool exec) {
    Map& m = w.map;
    Rect r{};
    if (!rect_from(m, c, r)) return fail(Err::OutOfMap);
    const i32 type = c.a[4];
    const i32 density = c.a[5];
    if (type < -1 || density < 0 || density > 255) return fail(Err::BadArgument);
    if (type >= 0) {
        if (w.content == nullptr || type >= static_cast<i32>(w.content->objects.size()) || type >= 255)
            return fail(Err::UnknownType);
        if (w.content->objects[static_cast<std::size_t>(type)].category != ObjCategory::Nature)
            return fail(Err::UnknownType);
    }
    if (!exec) return done();
    for (i32 y = r.y0; y <= r.y1; ++y) {
        for (i32 x = r.x0; x <= r.x1; ++x) {
            Tile& t = m.tile(x, y);
            if (t.ground == static_cast<u8>(Ground::Water)) continue;
            t.forest_type = (type < 0 || density == 0) ? static_cast<u8>(0) : static_cast<u8>(type + 1);
            t.forest_density = (type < 0) ? static_cast<u8>(0) : static_cast<u8>(density);
        }
    }
    land_changed(w);
    return done();
}

// Tile rectangle covered by a blocking object.
bool object_footprint(const Map& m, const ObjectType& type, i32 x_mm, i32 y_mm, i32 rot, Rect& r) {
    const i32 fw = (rot & 1) != 0 ? type.fp_h : type.fp_w;
    const i32 fh = (rot & 1) != 0 ? type.fp_w : type.fp_h;
    const i32 ox = x_mm - fw * kHalfTileMm;
    const i32 oy = y_mm - fh * kHalfTileMm;
    if (ox < 0 || oy < 0 || ox % kTileMm != 0 || oy % kTileMm != 0) return false;
    r.x0 = ox / kTileMm;
    r.y0 = oy / kTileMm;
    r.x1 = r.x0 + fw - 1;
    r.y1 = r.y0 + fh - 1;
    return m.has_tile(r.x1, r.y1);
}

CmdResult do_place_object(World& w, const Command& c, bool exec) {
    Map& m = w.map;
    const i32 type_idx = c.a[0];
    const i32 x_mm = c.a[1];
    const i32 y_mm = c.a[2];
    const i32 rot = c.a[3];
    if (w.content == nullptr || type_idx < 0 || type_idx >= static_cast<i32>(w.content->objects.size()))
        return fail(Err::UnknownType);
    const ObjectType& type = w.content->objects[static_cast<std::size_t>(type_idx)];
    const i32 fine = c.a[5];
    if (rot < 0 || rot > 3 || fine < 0 || fine > 63) return fail(Err::BadArgument);
    // Only footprints follow the grid; everything else stands anywhere and turns freely.
    // (A square footprint may turn finely too: its tiles are the same at any angle. The towns face a
    // diagonal street with houses turned 45 degrees.)
    if (fine != 0 && (type.flags & kObjBlocks) != 0 && type.fp_w != type.fp_h) return fail(Err::NotAligned);
    if (x_mm < 0 || y_mm < 0 || x_mm > m.width() * kTileMm || y_mm > m.height() * kTileMm) return fail(Err::OutOfMap);
    const bool on_water = (type.flags & kObjOnWater) != 0;
    Rect fp{};
    if ((type.flags & kObjBlocks) != 0) {
        if (!object_footprint(m, type, x_mm, y_mm, rot, fp)) return fail(Err::NotAligned);
        // A building stands on a foundation: the land under it may be up to 2 m out of level.
        i32 lo = kMaxHeight;
        i32 hi = 0;
        for (i32 y = fp.y0; y <= fp.y1 + 1; ++y)
            for (i32 x = fp.x0; x <= fp.x1 + 1; ++x) {
                lo = min_of(lo, m.corner(x, y));
                hi = max_of(hi, m.corner(x, y));
            }
        for (i32 y = fp.y0; y <= fp.y1; ++y) {
            for (i32 x = fp.x0; x <= fp.x1; ++x) {
                const Tile& t = m.tile(x, y);
                if ((t.flags & kTileBlocked) != 0) return fail(Err::ObjectInTheWay, x, y);
                if (t.track != 0 || t.station != 0) return fail(Err::TrackInTheWay, x, y);
                if (t.road != 0) return fail(Err::RoadInTheWay, x, y);
                const bool wet = t.ground == static_cast<u8>(Ground::Water);
                if (wet && !on_water) return fail(Err::WaterInTheWay, x, y);
                if (!wet && hi - lo > balance::kFoundationMax) return fail(Err::NeedsFlatLand, x, y);
                if (t.bridge != kAxisNone && t.bridge_level - m.tile_high(x, y) < type.height_m + 1)
                    return fail(Err::NoClearance, x, y);
                if (t.guide != 0 && (t.guide_level * kLevelMm - balance::kGuideBeamMm) / kLevelMm - m.tile_high(x, y) < type.height_m + balance::kGuideOverBuildingM)
                    return fail(Err::NoClearance, x, y); // under an elevated guideway
            }
        }
    } else if ((type.flags & kObjEdge) != 0) {
        // A length of hedge, fence or wall: 8 m, centred on its position, running east-west
        // at rotation 0 and turned from there. Real boundaries are not drawn on the tile
        // grid, so it may lie anywhere at any angle. It blocks nothing.
    } else {
        const i32 tx = min_of(x_mm / kTileMm, m.width() - 1);
        const i32 ty = min_of(y_mm / kTileMm, m.height() - 1);
        if (m.tile(tx, ty).ground == static_cast<u8>(Ground::Water) && !on_water) return fail(Err::WaterInTheWay, tx, ty);
    }
    if (!exec) return done();
    MapObject o;
    o.type = static_cast<u16>(type_idx);
    o.rot = static_cast<u8>(rot);
    o.fine = static_cast<u8>(fine);
    o.x_mm = x_mm;
    o.y_mm = y_mm;
    o.variant = static_cast<u32>(c.a[4]);
    const u32 id = m.objects.create(o);
    if ((type.flags & kObjBlocks) != 0) {
        for (i32 y = fp.y0; y <= fp.y1; ++y)
            for (i32 x = fp.x0; x <= fp.x1; ++x) m.tile(x, y).flags = static_cast<u8>(m.tile(x, y).flags | kTileBlocked);
    }
    town_adopt_object(w, id);
    if ((type.flags & kObjBlocks) != 0 && !w.defer_yards) town_yards_in(w, fp.x0, fp.y0, fp.x1, fp.y1); // the ground round a building
    land_changed(w);
    return done(0, id);
}

CmdResult do_remove_object(World& w, const Command& c, bool exec) {
    Map& m = w.map;
    const u32 id = static_cast<u32>(c.a[0]);
    const MapObject* o = m.objects.get(id);
    if (o == nullptr) return fail(Err::NoSuchEntity);
    if (!exec) return done();
    const ObjectType& type = w.content->objects[o->type];
    Rect fp{};
    if ((type.flags & kObjBlocks) != 0 && object_footprint(m, type, o->x_mm, o->y_mm, o->rot, fp)) {
        for (i32 y = fp.y0; y <= fp.y1; ++y)
            for (i32 x = fp.x0; x <= fp.x1; ++x)
                m.tile(x, y).flags = static_cast<u8>(m.tile(x, y).flags & ~kTileBlocked);
    }
    town_drop_object(w, id);
    m.objects.destroy(id);
    if ((type.flags & kObjBlocks) != 0 && fp.x1 >= fp.x0) town_yards_in(w, fp.x0, fp.y0, fp.x1, fp.y1);
    land_changed(w);
    return done();
}

// ---- Track -----------------------------------------------------------------

// Can this set of surface pieces lie on tile (x, y)? Checks land, not ownership.
Err track_fits(const Map& m, i32 x, i32 y, u8 pieces) {
    const Tile& t = m.tile(x, y);
    if ((t.flags & kTileBlocked) != 0) return Err::ObjectInTheWay;
    if (t.ground == static_cast<u8>(Ground::Water)) return Err::WaterInTheWay;
    const TileSlope s = m.slope(x, y);
    switch (s.kind) {
    case SlopeKind::Flat: break;
    case SlopeKind::RampN:
    case SlopeKind::RampS:
        if (pieces != piece_bit(kPieceNS)) return Err::SlopeNotAllowed;
        break;
    case SlopeKind::RampE:
    case SlopeKind::RampW:
        if (pieces != piece_bit(kPieceEW)) return Err::SlopeNotAllowed;
        break;
    default: return Err::SlopeNotAllowed;
    }
    if (t.bridge != kAxisNone && t.bridge_level - s.high < kClearanceLevels) return Err::NoClearance;
    if (t.tunnel != kAxisNone && s.low - t.tunnel_level < kClearanceLevels) return Err::NoCover;
    return Err::Ok;
}

// The formation of track laid by the M1 commands: it lies on the land as it is.
void land_formation(const Map& m, i32 x, i32 y, u8& formation, i32& level) {
    const TileSlope s = m.slope(x, y);
    level = s.low;
    switch (s.kind) {
    case SlopeKind::RampN: formation = kFormRiseN; break;
    case SlopeKind::RampE: formation = kFormRiseE; break;
    case SlopeKind::RampS: formation = kFormRiseS; break;
    case SlopeKind::RampW: formation = kFormRiseW; break;
    default: formation = kFormFlat; break;
    }
}

i64 track_cost(u8 pieces) {
    i64 cost = 0;
    for (int p = 0; p < kPieceCount; ++p)
        if ((pieces & (1u << p)) != 0) cost += piece_is_straight(static_cast<Piece>(p)) ? kCostTrackStraight : kCostTrackDiagonal;
    return cost;
}

CmdResult do_build_track(World& w, const Command& c, bool exec) {
    Map& m = w.map;
    const i32 x = c.a[0];
    const i32 y = c.a[1];
    if (!m.has_tile(x, y)) return fail(Err::OutOfMap, x, y);
    if (c.a[2] < 1 || c.a[2] > 63) return fail(Err::BadArgument);
    const u8 mask = static_cast<u8>(c.a[2]);
    Tile& t = m.tile(x, y);
    const u8 fresh = static_cast<u8>(mask & ~t.track);
    if (fresh == 0) return fail(Err::AlreadyBuilt, x, y);
    if (t.station != 0) return fail(Err::StationInTheWay, x, y);
    if (t.track != 0 && t.owner != c.company) return fail(Err::NotOwner, x, y);
    const Err fit = track_fits(m, x, y, static_cast<u8>(t.track | mask));
    if (fit != Err::Ok) return fail(fit, x, y);
    if (t.depot != 0) return fail(Err::TrackInTheWay, x, y);
    if (!road_track_compatible(t.road, static_cast<u8>(t.track | mask))) return fail(Err::RoadInTheWay, x, y);
    u8 formation = kFormFlat;
    i32 level = 0;
    land_formation(m, x, y, formation, level);
    if (t.formation != kFormNone && (t.formation != formation || t.formation_level != level)) return fail(Err::FormationDiffers, x, y);
    const i64 cost = track_cost(fresh);
    if (!exec) return done(cost);
    t.track = static_cast<u8>(t.track | mask);
    t.owner = c.company;
    t.formation = formation;
    t.formation_level = static_cast<i8>(level);
    for (int p = 0; p < kPieceCount; ++p) // no signal stays on what has become a junction
        if (surface_piece_in_conflict(t.track, static_cast<Piece>(p))) t.signals = static_cast<u16>(t.signals & ~(3u << (2 * p)));
    track_changed(w);
    return done(cost);
}

CmdResult do_remove_track(World& w, const Command& c, bool exec) {
    Map& m = w.map;
    const i32 x = c.a[0];
    const i32 y = c.a[1];
    if (!m.has_tile(x, y)) return fail(Err::OutOfMap, x, y);
    if (c.a[2] < 1 || c.a[2] > 63) return fail(Err::BadArgument);
    Tile& t = m.tile(x, y);
    const u8 gone = static_cast<u8>(c.a[2] & t.track);
    if (gone == 0) return fail(Err::NothingThere, x, y);
    if (t.owner != c.company) return fail(Err::NotOwner, x, y);
    if (t.station != 0 || t.depot != 0) return fail(Err::StationInTheWay, x, y);
    if (any_piece_reserved(w, m.tile_index(x, y), kLayerSurface, gone)) return fail(Err::TrainInTheWay, x, y);
    i64 cost = 0;
    for (int p = 0; p < kPieceCount; ++p)
        if ((gone & (1u << p)) != 0) cost += kCostTrackRemove;
    if (!exec) return done(cost);
    t.track = static_cast<u8>(t.track & ~gone);
    for (int p = 0; p < kPieceCount; ++p)
        if ((gone & (1u << p)) != 0) t.signals = static_cast<u16>(t.signals & ~(3u << (2 * p)));
    if (t.track == 0) {
        t.formation = kFormNone;
        t.formation_level = 0;
    }
    if (t.track == 0 && t.bridge == kAxisNone && t.tunnel == kAxisNone) t.owner = 0xFF;
    track_changed(w);
    return done(cost);
}

CmdResult do_build_bridge(World& w, const Command& c, bool exec) {
    Map& m = w.map;
    Rect r{};
    u8 axis = kAxisNone;
    if (!row_from(m, c, r, axis)) return fail(Err::OutOfMap);
    if (axis == kAxisNone) return fail(Err::NotStraight);
    const i32 level = c.a[4];
    if (level < 1 || level > kMaxHeight) return fail(Err::HeightLimit);
    i64 cost = 0;
    for (i32 y = r.y0; y <= r.y1; ++y) {
        for (i32 x = r.x0; x <= r.x1; ++x) {
            const Tile& t = m.tile(x, y);
            if (t.bridge != kAxisNone) return fail(Err::AlreadyBuilt, x, y);
            const TileSlope s = m.slope(x, y);
            if (s.high > level) return fail(Err::NoClearance, x, y); // the land rises above the deck
            const bool occupied = t.track != 0 || t.station != 0 || (t.flags & kTileBlocked) != 0;
            if (occupied && level - s.high < kClearanceLevels) return fail(Err::NoClearance, x, y);
            if (t.ground == static_cast<u8>(Ground::Water) && level <= t.water_level) return fail(Err::NoClearance, x, y);
            cost += kCostBridgeTile + kCostBridgePerLevel * (level - s.low);
        }
    }
    if (!exec) return done(cost);
    for (i32 y = r.y0; y <= r.y1; ++y) {
        for (i32 x = r.x0; x <= r.x1; ++x) {
            Tile& t = m.tile(x, y);
            t.bridge = axis;
            t.bridge_level = static_cast<i8>(level);
            if (t.track == 0) t.owner = c.company;
        }
    }
    track_changed(w);
    return done(cost);
}

CmdResult do_build_tunnel(World& w, const Command& c, bool exec) {
    Map& m = w.map;
    Rect r{};
    u8 axis = kAxisNone;
    if (!row_from(m, c, r, axis)) return fail(Err::OutOfMap);
    if (axis == kAxisNone) return fail(Err::NotStraight);
    const i32 level = c.a[4];
    if (level < 0 || level > kMaxHeight) return fail(Err::HeightLimit);
    i64 cost = 0;
    for (i32 y = r.y0; y <= r.y1; ++y) {
        for (i32 x = r.x0; x <= r.x1; ++x) {
            const Tile& t = m.tile(x, y);
            if (t.tunnel != kAxisNone) return fail(Err::AlreadyBuilt, x, y);
            const TileSlope s = m.slope(x, y);
            // The land may not dip below the track, and some of it must be above.
            if (s.low < level || s.high <= level) return fail(Err::NoCover, x, y);
            const bool occupied = t.track != 0 || t.station != 0 || (t.flags & kTileBlocked) != 0;
            if (occupied && s.low - level < kClearanceLevels) return fail(Err::NoCover, x, y);
            if (t.ground == static_cast<u8>(Ground::Water) && s.low - level < kTunnelWaterCover)
                return fail(Err::WaterInTheWay, x, y);
            cost += kCostTunnelTile;
        }
    }
    if (!exec) return done(cost);
    for (i32 y = r.y0; y <= r.y1; ++y) {
        for (i32 x = r.x0; x <= r.x1; ++x) {
            Tile& t = m.tile(x, y);
            t.tunnel = axis;
            t.tunnel_level = static_cast<i8>(level);
            if (t.track == 0 && t.bridge == kAxisNone) t.owner = c.company;
        }
    }
    track_changed(w);
    return done(cost);
}

CmdResult do_remove_structure(World& w, const Command& c, bool exec, Layer layer) {
    Map& m = w.map;
    Rect r{};
    if (!rect_from(m, c, r)) return fail(Err::OutOfMap);
    i64 cost = 0;
    for (i32 y = r.y0; y <= r.y1; ++y) {
        for (i32 x = r.x0; x <= r.x1; ++x) {
            const Tile& t = m.tile(x, y);
            const u8 axis = layer == kLayerBridge ? t.bridge : t.tunnel;
            if (axis == kAxisNone) return fail(Err::NothingThere, x, y);
            if (any_piece_reserved(w, m.tile_index(x, y), layer, piece_bit(axis_piece(axis)))) return fail(Err::TrainInTheWay, x, y);
            cost += kCostStructureRemove;
        }
    }
    if (!exec) return done(cost);
    for (i32 y = r.y0; y <= r.y1; ++y) {
        for (i32 x = r.x0; x <= r.x1; ++x) {
            Tile& t = m.tile(x, y);
            if (layer == kLayerBridge) t.bridge = kAxisNone;
            else t.tunnel = kAxisNone;
            t.signals = static_cast<u16>(t.signals & ~(3u << (2 * (layer == kLayerBridge ? 6 : 7))));
            if (t.track == 0 && t.bridge == kAxisNone && t.tunnel == kAxisNone) t.owner = 0xFF;
        }
    }
    track_changed(w);
    return done(cost);
}

CmdResult do_build_station(World& w, const Command& c, bool exec) {
    Map& m = w.map;
    const i32 x0 = c.a[0];
    const i32 y0 = c.a[1];
    const i32 axis = c.a[2];
    const i32 length = c.a[3];
    const i32 platforms = c.a[4];
    const u32 station_id = static_cast<u32>(c.a[5]);
    if (axis != kAxisNS && axis != kAxisEW) return fail(Err::BadArgument);
    if (length < 1 || length > 64) return fail(Err::BadArgument);
    if ((platforms & ~(kTilePlatformA | kTilePlatformB)) != 0) return fail(Err::BadArgument);
    const i32 dx = axis == kAxisEW ? 1 : 0;
    const i32 dy = axis == kAxisNS ? 1 : 0;
    if (!m.has_tile(x0, y0) || !m.has_tile(x0 + dx * (length - 1), y0 + dy * (length - 1))) return fail(Err::OutOfMap);
    if (station_id != kNoId) {
        const Station* st = w.stations.get(station_id);
        if (st == nullptr) return fail(Err::NoSuchEntity);
        if (st->owner != c.company) return fail(Err::NotOwner);
    } else if (w.stations.slot_count() >= 65534) {
        return fail(Err::TooMany);
    }
    const u8 want = piece_bit(axis_piece(static_cast<u8>(axis)));
    i64 cost = 0;
    for (i32 i = 0; i < length; ++i) {
        const i32 x = x0 + dx * i;
        const i32 y = y0 + dy * i;
        const Tile& t = m.tile(x, y);
        if (t.station != 0) return fail(Err::StationInTheWay, x, y);
        if (!m.tile_flat(x, y)) return fail(Err::NeedsFlatLand, x, y);
        if (t.depot != 0) return fail(Err::TrackInTheWay, x, y);
        if (t.formation != kFormNone && (t.formation != kFormFlat || t.formation_level != m.corner(x, y))) return fail(Err::FormationDiffers, x, y);
        if (t.track == 0) {
            const Err fit = track_fits(m, x, y, want); // the station lays its own track
            if (fit != Err::Ok) return fail(fit, x, y);
            cost += kCostTrackStraight;
        } else {
            if (t.track != want) return fail(Err::TrackInTheWay, x, y);
            if (t.owner != c.company) return fail(Err::NotOwner, x, y);
        }
        cost += kCostStationTile;
    }
    if (!exec) return done(cost);
    u32 id = station_id;
    if (id == kNoId) {
        Station st;
        st.owner = c.company;
        st.ref_tile = m.tile_index(x0, y0);
        st.town = town_nearest(w, x0, y0);
        for (StationCargo& sc : st.cargo) sc.rating = tier_rating_start(w);
        id = w.stations.create(st);
        Station* created = w.stations.get(id);
        created->name = "Station ";
        std::string& nm = created->name;
        u32 number = pool_index(id) + 1;
        std::string digits;
        do {
            digits.insert(digits.begin(), static_cast<char>('0' + number % 10));
            number /= 10;
        } while (number != 0);
        nm += digits;
    }
    Station* st = w.stations.get(id);
    for (i32 i = 0; i < length; ++i) {
        const i32 x = x0 + dx * i;
        const i32 y = y0 + dy * i;
        Tile& t = m.tile(x, y);
        t.track = want;
        t.owner = c.company;
        t.formation = kFormFlat;
        t.formation_level = static_cast<i8>(m.corner(x, y));
        t.station = static_cast<u16>(pool_index(id) + 1);
        t.flags = static_cast<u8>((t.flags & ~(kTilePlatformA | kTilePlatformB)) | platforms);
        const u32 ti = m.tile_index(x, y);
        std::size_t pos = 0;
        while (pos < st->tiles.size() && st->tiles[pos] < ti) ++pos;
        st->tiles.insert(st->tiles.begin() + static_cast<std::ptrdiff_t>(pos), ti);
    }
    track_changed(w);
    return done(cost, id);
}

CmdResult do_remove_station(World& w, const Command& c, bool exec) {
    Map& m = w.map;
    Rect r{};
    if (!rect_from(m, c, r)) return fail(Err::OutOfMap);
    bool any = false;
    for (i32 y = r.y0; y <= r.y1; ++y) {
        for (i32 x = r.x0; x <= r.x1; ++x) {
            const Tile& t = m.tile(x, y);
            if (t.station == 0) continue;
            if (t.owner != c.company) return fail(Err::NotOwner, x, y);
            if (any_piece_reserved(w, m.tile_index(x, y), static_cast<Layer>(platform_layer(t)), platform_pieces(t))) return fail(Err::TrainInTheWay, x, y); // (an elevated station: its guideway)
            any = true;
        }
    }
    if (!any) return fail(Err::NothingThere);
    if (!exec) return done();
    for (i32 y = r.y0; y <= r.y1; ++y) {
        for (i32 x = r.x0; x <= r.x1; ++x) {
            Tile& t = m.tile(x, y);
            if (t.station == 0) continue;
            const u32 slot = static_cast<u32>(t.station - 1);
            const u32 ti = m.tile_index(x, y);
            if (w.stations.alive_at(slot)) { // only platform tiles: a station's other parts have their own commands
                const Station& sp = w.stations.at(slot);
                if (std::find(sp.tiles.begin(), sp.tiles.end(), ti) == sp.tiles.end()) continue;
            }
            t.station = 0;
            t.flags = static_cast<u8>(t.flags & ~(kTilePlatformA | kTilePlatformB));
            if (!w.stations.alive_at(slot)) continue;
            Station& st = w.stations.at(slot);
            for (std::size_t k = 0; k < st.tiles.size(); ++k) {
                if (st.tiles[k] == ti) {
                    st.tiles.erase(st.tiles.begin() + static_cast<std::ptrdiff_t>(k));
                    break;
                }
            }
            if (st.tiles.empty() && st.parts.empty()) w.stations.destroy(w.stations.id_at(slot));
            else if (st.ref_tile == ti) st.ref_tile = !st.tiles.empty() ? st.tiles[0] : m.tile_index(st.parts[0].x0, st.parts[0].y0);
        }
    }
    track_changed(w);
    return done();
}

// ---- Lines and trains --------------------------------------------------------

void reset_trains_of_line(World& w, u32 line_id, bool detach) {
    for (u32 i = 0; i < w.trains.slot_count(); ++i) {
        if (!w.trains.alive_at(i)) continue;
        Train& t = w.trains.at(i);
        if (t.line != line_id) continue;
        if (detach) t.line = kNoId;
        train_reset_route(w, i);
        t.next_stop = 0;
    }
}

CmdResult do_line(World& w, const Command& c, bool exec) {
    if (exec) ++w.meta_revision;
    if (c.type == CmdType::CreateLine) {
        if (w.lines.slot_count() >= 65534) return fail(Err::TooMany);
        if (!exec) return done();
        Line l;
        l.owner = c.company;
        l.name = "Line";
        return done(0, w.lines.create(l));
    }
    const u32 id = static_cast<u32>(c.a[0]);
    Line* line = w.lines.get(id);
    if (line == nullptr) return fail(Err::NoSuchEntity);
    if (line->owner != c.company) return fail(Err::NotOwner);
    switch (c.type) {
    case CmdType::DeleteLine:
        if (!exec) return done();
        reset_trains_of_line(w, id, true);
        w.lines.destroy(id);
        return done();
    case CmdType::LineAddStop: {
        const u32 station = static_cast<u32>(c.a[1]);
        if (w.stations.get(station) == nullptr) return fail(Err::NoSuchEntity);
        if (c.a[2] < 0 || c.a[2] > 64) return fail(Err::BadArgument);
        if (c.a[3] < 0 || c.a[3] > 3600 * kTicksPerSecond) return fail(Err::BadArgument);
        if (line->stops.size() >= kMaxLineStops) return fail(Err::TooMany);
        if (!exec) return done();
        LineStop s;
        s.station = station;
        s.platform = static_cast<u16>(c.a[2]);
        s.dwell_ticks = static_cast<u32>(c.a[3]);
        line->stops.push_back(s);
        reset_trains_of_line(w, id, false);
        return done();
    }
    case CmdType::LineClearStops:
        if (!exec) return done();
        line->stops.clear();
        reset_trains_of_line(w, id, false);
        return done();
    case CmdType::LineSetSpeed:
        if (c.a[1] < 0 || c.a[1] > 150000) return fail(Err::BadArgument);
        if (!exec) return done();
        line->speed_limit_mm_s = c.a[1];
        return done();
    case CmdType::LineSetConsist: {
        if (c.ext.size() > kMaxTrainVehicles) return fail(Err::TooMany);
        for (const i32 v : c.ext)
            if (w.content == nullptr || v < 0 || v >= static_cast<i32>(w.content->vehicles.size())) return fail(Err::UnknownType);
        // One mode for the whole consist; a road, water or air line's consist is one vehicle (docs/core/api.md 20.1).
        const u8 mode = c.ext.empty() ? line->mode : w.content->vehicles[static_cast<std::size_t>(c.ext[0])].mode;
        for (const i32 v : c.ext)
            if (w.content->vehicles[static_cast<std::size_t>(v)].mode != mode) return fail(Err::ModeMismatch);
        if (mode != kModeRail && c.ext.size() > 1) return fail(Err::TooMany);
        if (mode != line->mode) { // no vehicle of the old mode may still run it
            const u32 lid = static_cast<u32>(c.a[0]);
            for (u32 i = 0; i < w.trains.slot_count(); ++i)
                if (w.trains.alive_at(i) && w.trains.at(i).line == lid) return fail(Err::ModeMismatch);
            for (u32 i = 0; i < w.road_vehicles.slot_count(); ++i)
                if (w.road_vehicles.alive_at(i) && w.road_vehicles.at(i).line == lid) return fail(Err::ModeMismatch);
        }
        if (!exec) return done();
        line->consist.clear();
        for (const i32 v : c.ext) line->consist.push_back(static_cast<u16>(v));
        line->mode = mode;
        return done();
    }
    default: break;
    }
    return fail(Err::UnknownCommand);
}

CmdResult do_place_train(World& w, const Command& c, bool exec) {
    Map& m = w.map;
    const u32 id = static_cast<u32>(c.a[0]);
    Train* t = w.trains.get(id);
    if (t == nullptr) return fail(Err::NoSuchEntity);
    if (t->owner != c.company) return fail(Err::NotOwner);
    if (t->state != TrainState::Limbo || t->vehicles.empty()) return fail(Err::TrainNotReady);
    const i32 x = c.a[1];
    const i32 y = c.a[2];
    const i32 where = c.a[3];
    const i32 off = c.a[4];
    if (!m.has_tile(x, y)) return fail(Err::OutOfMap, x, y);
    const i32 layer = (where >> 4) & 3;
    const i32 piece = (where >> 1) & 7;
    if (where < 0 || where > 0x3F || layer > kLayerGuide || piece >= kPieceCount) return fail(Err::BadArgument);
    const PieceRef head = make_ref(m.tile_index(x, y), static_cast<Layer>(layer), static_cast<Piece>(piece), static_cast<u32>(where & 1));
    if (!piece_present(m, head)) return fail(Err::NothingThere, x, y);
    if (off < 0 || off > ref_base_len(head)) return fail(Err::BadArgument);

    // Lay the train out backwards from its head, straight on where the track gives a choice.
    const i64 length = t->spec.length_mm;
    const i64 want = length + 64000;
    std::vector<PieceRef> back;
    back.push_back(head);
    i64 have = off;
    PieceRef cur = head;
    while (have < want && back.size() < 4096) {
        RefList preds;
        successors(m, ref_reverse(cur), preds);
        if (preds.n == 0) break;
        PieceRef pick = preds.v[0];
        for (int i = 0; i < preds.n; ++i) {
            if (ref_heading(preds.v[i]) == ref_heading(ref_reverse(cur))) {
                pick = preds.v[i];
                break;
            }
            if (preds.v[i] < pick) pick = preds.v[i];
        }
        const PieceRef prev = ref_reverse(pick);
        if (ref_key(prev) == ref_key(head)) break; // a loop shorter than the train
        back.push_back(prev);
        have += ref_base_len(prev);
        cur = prev;
    }
    std::vector<PathStep> steps(back.size());
    for (std::size_t i = 0; i < back.size(); ++i) steps[i].ref = back[back.size() - 1 - i];
    finish_path_steps(m, steps, 0, 0);
    const u32 head_idx = static_cast<u32>(steps.size() - 1);
    const i32 head_off = min_of(off, static_cast<i32>(steps[head_idx].len));
    i64 behind = head_off;
    u32 tail_idx = head_idx;
    while (behind < length && tail_idx > 0) {
        --tail_idx;
        behind += steps[tail_idx].len;
    }
    if (behind < length) return fail(Err::TrackTooShort, x, y);

    const u32 index = pool_index(id);
    u32 taken = tail_idx;
    bool free_track = true;
    for (; taken <= head_idx; ++taken) {
        if (!w.res.try_reserve(steps[taken].ref, index)) {
            free_track = false;
            break;
        }
    }
    if (!free_track || !exec) {
        for (u32 k = tail_idx; k < taken; ++k) w.res.release(steps[k].ref, index);
        return free_track ? done() : fail(Err::TrainInTheWay, x, y);
    }
    t->path = std::move(steps);
    t->head_idx = head_idx;
    t->head_off = head_off;
    t->frac_q = 0;
    t->speed_q = 0;
    t->last_move_q = 0;
    t->tail_idx = tail_idx;
    t->res_idx = head_idx;
    t->leg_count = 0;
    t->next_stop = 0;
    t->dwell_left = 0;
    t->retry_in = 0;
    t->last_station = kNoId;
    t->state = TrainState::Idle;
    train_on_placed(w, index);
    return done();
}

CmdResult do_train(World& w, const Command& c, bool exec) {
    if (c.type == CmdType::CreateTrain) {
        const u32 line = static_cast<u32>(c.a[0]);
        if (line != kNoId) {
            const Line* l = w.lines.get(line);
            if (l == nullptr) return fail(Err::NoSuchEntity);
            if (l->owner != c.company) return fail(Err::NotOwner);
        }
        if (w.trains.slot_count() >= 1000000) return fail(Err::TooMany);
        if (!exec) return done();
        Train t;
        t.owner = c.company;
        t.line = line;
        t.built_year = w.cal.year;
        t.built_q16 = w.cal.year_q16();
        return done(0, w.trains.create(std::move(t)));
    }
    if (c.type == CmdType::PlaceTrain) return do_place_train(w, c, exec);
    const u32 id = static_cast<u32>(c.a[0]);
    Train* t = w.trains.get(id);
    if (t == nullptr) return fail(Err::NoSuchEntity);
    if (t->owner != c.company) return fail(Err::NotOwner);
    switch (c.type) {
    case CmdType::TrainAddVehicle:
        if (t->state != TrainState::Limbo) return fail(Err::TrainNotReady);
        if (w.content == nullptr || c.a[1] < 0 || c.a[1] >= static_cast<i32>(w.content->vehicles.size()))
            return fail(Err::UnknownType);
        if (t->vehicles.size() >= kMaxTrainVehicles) return fail(Err::TooMany);
        if (!exec) return done();
        t->vehicles.push_back(static_cast<u16>(c.a[1]));
        t->vflags.push_back(0);
        t->spec = w.make_spec(t->vehicles);
        return done();
    case CmdType::RemoveTrain:
        if (!exec) return done();
        train_release_all(w, pool_index(id));
        w.trains.destroy(id);
        return done();
    case CmdType::TrainSetLine: {
        const u32 line = static_cast<u32>(c.a[1]);
        if (line != kNoId) {
            const Line* l = w.lines.get(line);
            if (l == nullptr) return fail(Err::NoSuchEntity);
            if (l->owner != c.company) return fail(Err::NotOwner);
        }
        if (!exec) return done();
        // Its new line from the next of its stops it can reach; a trip to a depot is called off,
        // and a train standing in a depot goes out on it.
        t->line = line;
        if (t->state != TrainState::Limbo) train_reset_route(w, pool_index(id));
        t->next_stop = 0;
        t->depot_target = kNoId;
        t->hold = false;
        t->retry_in = 0;
        t->turned = false;
        // Standing at one of the new line's stations, it goes on to the stop after it.
        const Line* nl = w.lines.get(line);
        if (nl != nullptr && t->at_stop && (t->state == TrainState::Dwelling || t->state == TrainState::Turning)) {
            for (std::size_t k = 0; k < nl->stops.size(); ++k) {
                if (nl->stops[k].station != t->last_station) continue;
                t->next_stop = static_cast<u16>((k + 1) % nl->stops.size());
                break;
            }
        }
        // Out on the line, it gives back what it holds beyond where it can stop and plans afresh.
        if (w.signalling != 0 && !t->at_stop && t->state != TrainState::Limbo && t->state != TrainState::InDepot) train_trim_authority(w, pool_index(id), 0);
        ++w.meta_revision;
        return done();
    }
    case CmdType::SendToDepot: {
        if (t->state == TrainState::Limbo || t->state == TrainState::InDepot) return fail(Err::TrainNotReady);
        if (t->path.empty()) return fail(Err::TrainNotReady);
        const u32 index = pool_index(id);
        // Ahead: from the first piece of what it holds that it can still stop short of
        // (spec 04 4.7: what lies beyond is given back), or back the way it came, after turning round.
        const u32 first = train_braking_step(w, index);
        const u32 last = min_of<u32>(t->res_idx, static_cast<u32>(t->path.size() - 1));
        u32 tail = t->head_idx;
        for (i64 behind = t->head_off; tail > 0 && behind < t->spec.length_mm; --tail) behind += t->path[tail - 1].len;
        const PieceRef back = ref_reverse(t->path[tail].ref);
        u32 keep_at = last;
        const auto reach = [&](u32 depot, u32& from) {
            i64 best = -1;
            for (u32 k = first; k <= last && best < 0; ++k) {
                best = route_cost_to_depot(w, index, t->path[k].ref, depot);
                from = k;
            }
            const i64 turning = route_cost_to_depot(w, index, back, depot);
            if (turning >= 0 && (best < 0 || turning + balance::kReverseCostMm < best)) {
                best = turning + balance::kReverseCostMm;
                from = last;
            }
            return best;
        };
        u32 depot = static_cast<u32>(c.a[1]);
        if (depot != kNoId) {
            const Depot* d = w.depots.get(depot);
            if (d == nullptr) return fail(Err::NoSuchEntity);
            if (d->owner != c.company) return fail(Err::NotOwner);
            if (reach(depot, keep_at) < 0) return fail(Err::NotConnected, w.map.tile_x(d->tile), w.map.tile_y(d->tile));
        } else {
            i64 best = -1;
            for (u32 i = 0; i < w.depots.slot_count(); ++i) {
                if (!w.depots.alive_at(i) || w.depots.at(i).owner != c.company) continue;
                u32 from = last;
                const i64 cost = reach(w.depots.id_at(i), from);
                if (cost >= 0 && (best < 0 || cost < best)) {
                    best = cost;
                    depot = w.depots.id_at(i);
                    keep_at = from;
                }
            }
            if (depot == kNoId) return fail(Err::NotConnected);
        }
        if (!exec) return done(0, depot);
        train_reset_route(w, index);
        if (w.signalling != 0 && !t->at_stop) train_trim_authority(w, index, keep_at);
        t->depot_target = depot;
        t->retry_in = 0;
        t->turned = false;
        if (t->state == TrainState::Dwelling) { // it leaves without waiting for more passengers
            t->auto_dwell = false;
            t->dwell_left = min_of<u32>(t->dwell_left, 46);
        }
        ++w.meta_revision;
        return done(0, depot);
    }
    case CmdType::SendBack: {
        u32 station = kNoId;
        if (!train_send_back(w, pool_index(id), false, &station)) return fail(Err::NotConnected);
        if (!exec) return done();
        train_send_back(w, pool_index(id), true, &station);
        world_event(w, EventType::TrainSentBack, id, station, 0);
        return done();
    }
    case CmdType::TurnTrain: {
        // Turning round (docs/mechanics/03): standing, it changes ends now; running, it brakes to a stand first.
        const u32 index = pool_index(id);
        if (t->state == TrainState::Limbo || t->state == TrainState::InDepot || t->state == TrainState::Crashed || t->path.empty()) return fail(Err::CannotTurn);
        if (t->state == TrainState::Turning || t->emerging || t->turn_asked) return fail(Err::CannotTurn);
        PieceRef against = 0;
        if (!train_may_turn(w, index, &against)) return fail(Err::OneWayBehind, w.map.tile_x(ref_tile(against)), w.map.tile_y(ref_tile(against)));
        if (!exec) return done();
        if (t->speed_q == 0) {
            train_turn_round(w, index);
        } else {
            train_reset_route(w, index);
            train_trim_authority(w, index, 0); // what it holds beyond where it can stop goes back
            t->leg_count = 0;
            t->turn_asked = true;
        }
        ++w.meta_revision;
        return done();
    }
    case CmdType::Recall: {
        if (t->state == TrainState::Limbo || t->state == TrainState::InDepot) return fail(Err::TrainNotReady);
        const u32 depot = train_nearest_depot(w, pool_index(id));
        if (depot == kNoId) return fail(Err::NotConnected);
        const TierRules* tr = w.tier_rules();
        const i64 fee = tr != nullptr ? train_value(w, *t) * tr->recall_fee_permille / 1000 : 0;
        if (!exec) return done(fee);
        train_recall(w, pool_index(id), depot);
        world_event(w, EventType::TrainRecalled, id, depot, 0, 0, fee);
        return done(fee);
    }
    case CmdType::SellTrain: {
        if (t->state != TrainState::InDepot && t->state != TrainState::Limbo) return fail(Err::TrainNotReady);
        const i64 value = train_value(w, *t);
        if (!exec) return done(-value);
        world_event(w, EventType::TrainSold, id, 0, 0, 0, value);
        train_release_all(w, pool_index(id));
        w.trains.destroy(id);
        ++w.meta_revision;
        return done(-value);
    }
    default: break;
    }
    return fail(Err::UnknownCommand);
}

// A train of the line's consist, standing in a depot until its way out is clear.
CmdResult do_buy_train(World& w, const Command& c, bool exec) {
    const u32 line_id = static_cast<u32>(c.a[0]);
    const u32 depot_id = static_cast<u32>(c.a[1]);
    const Line* line = w.lines.get(line_id);
    const Depot* depot = w.depots.get(depot_id);
    if (line == nullptr || depot == nullptr) return fail(Err::NoSuchEntity);
    if (line->owner != c.company || depot->owner != c.company) return fail(Err::NotOwner);
    const i32 dx = w.map.tile_x(depot->tile);
    const i32 dy = w.map.tile_y(depot->tile);
    if (line->consist.empty()) return fail(Err::NoConsist, dx, dy);
    if (line->stops.size() < 2) return fail(Err::LineIncomplete, dx, dy);
    if (w.trains.slot_count() >= 1000000) return fail(Err::TooMany);
    const TrainSpec spec = w.make_spec(line->consist);
    if (spec.power_w <= 0) return fail(Err::NoPower, dx, dy);
    for (const u16 v : line->consist)
        if (!w.content->vehicles[v].on_sale(w.cal.year)) return fail(Err::NotOnSale, dx, dy);
    i64 price = 0;
    for (const u16 v : line->consist) price += w.content->vehicles[v].price;
    price = tier_price(w, price);
    if (!exec) return done(price);
    Train t;
    t.owner = c.company;
    t.line = line_id;
    t.vehicles = line->consist;
    t.vflags.assign(t.vehicles.size(), 0);
    t.spec = spec;
    t.state = TrainState::InDepot;
    t.depot = depot_id;
    t.reason = WaitReason::TrackOccupied;
    t.price_paid = price;
    t.built_tick = w.tick;
    t.built_year = w.cal.year;
    t.built_q16 = w.cal.year_q16();
    const u32 id = w.trains.create(std::move(t));
    // The timetable is posted: people and mail for this train start to gather at its stations.
    for (const LineStop& stop : line->stops) {
        Station* st = w.stations.get(stop.station);
        if (st == nullptr) continue;
        for (const u16 v : line->consist) {
            const VehicleType& vt = w.content->vehicles[v];
            if (vt.cargo < 0 || vt.cargo >= kMaxCargo || vt.capacity <= 0) continue;
            StationCargo& sc = st->cargo[vt.cargo];
            if (!sc.active) sc.served_tick = w.tick;
            sc.active = true;
        }
    }
    world_event(w, EventType::TrainBought, id, depot_id, 0, 0, price);
    ++w.meta_revision;
    return done(price, id);
}

// ---- World -----------------------------------------------------------------

CmdResult do_world(World& w, const Command& c, bool exec) {
    switch (c.type) {
    case CmdType::SetCalendarPace: {
        const i32 tpy = c.a[0];
        if (tpy != 0 && (tpy < 300 || tpy > 100000000)) return fail(Err::BadArgument);
        if (!exec) return done();
        if (tpy == 0) {
            w.cal.frozen = true;
        } else {
            w.cal.num = static_cast<u32>((static_cast<u64>(w.cal.num) * static_cast<u64>(tpy)) / w.cal.den);
            w.cal.den = static_cast<u32>(tpy);
            if (w.cal.num >= w.cal.den) w.cal.num = w.cal.den - 1;
            w.cal.frozen = false;
        }
        return done();
    }
    case CmdType::SetCalendarDate: {
        if (c.a[0] < 1 || c.a[0] > 9999 || c.a[1] < 0 || c.a[1] >= kDaysPerYear) return fail(Err::BadArgument);
        if (!exec) return done();
        w.cal.year = c.a[0];
        // The first tick of that day: the smallest num whose day_of_year() is a1.
        const u64 num = (static_cast<u64>(c.a[1]) * w.cal.den + static_cast<u64>(kDaysPerYear) - 1) / static_cast<u64>(kDaysPerYear);
        w.cal.num = static_cast<u32>(min_of<u64>(num, w.cal.den - 1));
        return done();
    }
    case CmdType::SetName: {
        if (exec) ++w.meta_revision;
        const u32 id = static_cast<u32>(c.a[1]);
        std::size_t n = 0;
        while (n < sizeof(c.text) && c.text[n] != 0) ++n;
        const std::string name(c.text, n);
        switch (c.a[0]) {
        case 0:
            if (exec) w.map.name = name;
            return done();
        case 1: {
            Station* s = w.stations.get(id);
            if (s == nullptr) return fail(Err::NoSuchEntity);
            if (s->owner != c.company) return fail(Err::NotOwner);
            if (exec) s->name = name;
            return done();
        }
        case 2: {
            Line* l = w.lines.get(id);
            if (l == nullptr) return fail(Err::NoSuchEntity);
            if (l->owner != c.company) return fail(Err::NotOwner);
            if (exec) l->name = name;
            return done();
        }
        case 3:
            if (exec) w.companies[c.company].name = name;
            return done();
        case 4: {
            Town* town = w.towns.get(id);
            if (town == nullptr) return fail(Err::NoSuchEntity);
            if (exec) town->name = name;
            return done();
        }
        case 5: {
            Depot* d = w.depots.get(id);
            if (d == nullptr) return fail(Err::NoSuchEntity);
            if (d->owner != c.company) return fail(Err::NotOwner);
            if (exec) d->name = name;
            return done();
        }
        default: break;
        }
        return fail(Err::BadArgument);
    }
    default: break;
    }
    return fail(Err::UnknownCommand);
}

CmdResult dispatch(World& w, const Command& c, bool exec) {
    switch (c.type) {
    case CmdType::Nop: return done();
    case CmdType::Terraform: return do_terraform(w, c, exec);
    case CmdType::SetGround: return do_set_ground(w, c, exec);
    case CmdType::SetWater: return do_set_water(w, c, exec);
    case CmdType::SetForest: return do_set_forest(w, c, exec);
    case CmdType::PlaceObject: return do_place_object(w, c, exec);
    case CmdType::RemoveObject: return do_remove_object(w, c, exec);
    case CmdType::BuildTrack: return do_build_track(w, c, exec);
    case CmdType::RemoveTrack: return do_remove_track(w, c, exec);
    case CmdType::BuildBridge: return do_build_bridge(w, c, exec);
    case CmdType::RemoveBridge: return do_remove_structure(w, c, exec, kLayerBridge);
    case CmdType::BuildTunnel: return do_build_tunnel(w, c, exec);
    case CmdType::RemoveTunnel: return do_remove_structure(w, c, exec, kLayerTunnel);
    case CmdType::BuildStation: return do_build_station(w, c, exec);
    case CmdType::RemoveStation: return do_remove_station(w, c, exec);
    case CmdType::CreateLine:
    case CmdType::DeleteLine:
    case CmdType::LineAddStop:
    case CmdType::LineClearStops:
    case CmdType::LineSetSpeed: return do_line(w, c, exec);
    case CmdType::CreateTrain:
    case CmdType::TrainAddVehicle:
    case CmdType::PlaceTrain:
    case CmdType::RemoveTrain:
    case CmdType::TrainSetLine:
    case CmdType::SendToDepot:
    case CmdType::SendBack:
    case CmdType::Recall:
    case CmdType::TurnTrain:
    case CmdType::SellTrain: return do_train(w, c, exec);
    case CmdType::SetCalendarPace:
    case CmdType::SetCalendarDate:
    case CmdType::SetName: return do_world(w, c, exec);
    case CmdType::SetDemand: {
        if (c.a[0] != kDemandAnywhere && c.a[0] != kDemandDestinations) return fail(Err::BadArgument);
        if (exec) demand_set_rule(w, static_cast<u8>(c.a[0]));
        return done();
    }
    case CmdType::LineSetConsist: return do_line(w, c, exec);
    case CmdType::BuyTrain: return do_buy_train(w, c, exec);
    default: break; // the building commands of slice 1 never come here: see command_apply
    }
    return fail(Err::UnknownCommand);
}

struct NameEntry {
    CmdType type;
    const char* name;
};
constexpr NameEntry kCmdNames[] = {
    {CmdType::Nop, "nop"},
    {CmdType::Terraform, "terraform"},
    {CmdType::SetGround, "set_ground"},
    {CmdType::SetWater, "set_water"},
    {CmdType::SetForest, "set_forest"},
    {CmdType::PlaceObject, "place_object"},
    {CmdType::RemoveObject, "remove_object"},
    {CmdType::BuildTrack, "build_track"},
    {CmdType::RemoveTrack, "remove_track"},
    {CmdType::BuildBridge, "build_bridge"},
    {CmdType::RemoveBridge, "remove_bridge"},
    {CmdType::BuildTunnel, "build_tunnel"},
    {CmdType::RemoveTunnel, "remove_tunnel"},
    {CmdType::BuildStation, "build_station"},
    {CmdType::RemoveStation, "remove_station"},
    {CmdType::CreateLine, "create_line"},
    {CmdType::DeleteLine, "delete_line"},
    {CmdType::LineAddStop, "line_add_stop"},
    {CmdType::LineClearStops, "line_clear_stops"},
    {CmdType::LineSetSpeed, "line_set_speed"},
    {CmdType::CreateTrain, "create_train"},
    {CmdType::TrainAddVehicle, "train_add_vehicle"},
    {CmdType::PlaceTrain, "place_train"},
    {CmdType::RemoveTrain, "remove_train"},
    {CmdType::TrainSetLine, "train_set_line"},
    {CmdType::SetCalendarPace, "set_calendar_pace"},
    {CmdType::SetCalendarDate, "set_calendar_date"},
    {CmdType::SetName, "set_name"},
    {CmdType::LayTrack, "lay_track"},
    {CmdType::LiftTrack, "lift_track"},
    {CmdType::BuildPlatform, "build_platform"},
    {CmdType::BuildDepot, "build_depot"},
    {CmdType::RemoveDepot, "remove_depot"},
    {CmdType::CreateTown, "create_town"},
    {CmdType::LineSetConsist, "line_set_consist"},
    {CmdType::BuyTrain, "buy_train"},
    {CmdType::SetRules, "set_rules"},
    {CmdType::SetSignals, "set_signals"},
    {CmdType::ShapeLand, "shape_land"},
    {CmdType::Undo, "undo"},
    {CmdType::SendToDepot, "send_to_depot"},
    {CmdType::SellTrain, "sell_train"},
    {CmdType::PlaceIndustry, "place_industry"},
    {CmdType::SetTier, "set_tier"},
    {CmdType::SendBack, "send_back"},
    {CmdType::SetRoad, "set_road"},
    {CmdType::SetRail, "set_rail"},
    {CmdType::PlanRoad, "plan_road"},
    {CmdType::PlanBlock, "plan_block"},
    {CmdType::PlanReserve, "plan_reserve"},
    {CmdType::Recall, "recall"},
    {CmdType::TurnTrain, "turn_train"},
    {CmdType::BuildAirport, "build_airport"},
    {CmdType::RemoveAirport, "remove_airport"},
    {CmdType::BuyAircraft, "buy_aircraft"},
    {CmdType::SellAircraft, "sell_aircraft"},
    {CmdType::AircraftToHangar, "aircraft_to_hangar"},
    {CmdType::AircraftSetLine, "aircraft_set_line"},
    {CmdType::BuildRoad, "build_road"},
    {CmdType::SetRoadCurve, "set_road_curve"},
    {CmdType::RemoveRoadBridge, "remove_road_bridge"},
    {CmdType::PlanMotorway, "plan_motorway"},
    {CmdType::BuildInterchange, "build_interchange"},
    {CmdType::RemoveRoad, "remove_road"},
    {CmdType::BuildRoadStop, "build_road_stop"},
    {CmdType::RemoveRoadStop, "remove_road_stop"},
    {CmdType::BuildRoadDepot, "build_road_depot"},
    {CmdType::BuyRoadVehicle, "buy_road_vehicle"},
    {CmdType::SellRoadVehicle, "sell_road_vehicle"},
    {CmdType::RoadVehicleSetLine, "road_vehicle_set_line"},
    {CmdType::RoadVehicleToDepot, "road_vehicle_to_depot"},
    {CmdType::SetDemand, "set_demand"},
    {CmdType::BuildCanal, "build_canal"},
    {CmdType::RemoveCanal, "remove_canal"},
    {CmdType::BuildLock, "build_lock"},
    {CmdType::RemoveLock, "remove_lock"},
    {CmdType::BuildQuay, "build_quay"},
    {CmdType::RemoveQuay, "remove_quay"},
    {CmdType::BuildShipyard, "build_shipyard"},
    {CmdType::RemoveShipyard, "remove_shipyard"},
    {CmdType::BuyShip, "buy_ship"},
    {CmdType::SellShip, "sell_ship"},
    {CmdType::ShipSetLine, "ship_set_line"},
    {CmdType::ShipToDepot, "ship_to_depot"},
};

} // namespace command_impl

CmdResult command_apply(World& w, const Command& c, bool exec) {
    if (c.company >= kMaxCompanies || !w.companies[c.company].active) return command_impl::fail(Err::BadArgument);
    if (c.world != w.map.world) return command_impl::fail(Err::OutOfMap); // there is one world today
    if (build_handles(c.type) || air_handles(c.type)) {
        // These plan first; the result is the plan in short.
        const Plan plan = air_handles(c.type) ? air_command(w, c, exec) : build_command(w, c, exec);
        CmdResult r;
        r.cost = plan.cost;
        r.id = plan.id;
        if (!plan.ok()) {
            r.err = plan.problems[0].code;
            r.x = plan.problems[0].x;
            r.y = plan.problems[0].y;
        }
        return r;
    }
    CmdResult r = command_impl::dispatch(w, c, false);
    if (!r.ok()) return r;
    const bool priced_inside = c.type == CmdType::BuyTrain || c.type == CmdType::SellTrain || c.type == CmdType::Recall;
    if (!priced_inside) r.cost = tier_price(w, r.cost);
    Company& co = w.companies[c.company];
    if (!co.unlimited && r.cost > co.money) {
        r.err = Err::NotEnoughMoney;
        return r;
    }
    if (!exec) return r;
    r = command_impl::dispatch(w, c, true);
    if (!priced_inside) r.cost = tier_price(w, r.cost);
    if (r.ok() && !co.unlimited) {
        co.money -= r.cost;
        Books& month = co.month;
        Books& total = co.total;
        if (c.type == CmdType::BuyTrain || c.type == CmdType::SellTrain || c.type == CmdType::Recall) {
            month.vehicles += r.cost;
            total.vehicles += r.cost;
        } else {
            month.construction += r.cost;
            total.construction += r.cost;
        }
    }
    return r;
}

const char* err_text(Err e) {
    switch (e) {
    case Err::Ok: return "ok";
    case Err::UnknownCommand: return "unknown command";
    case Err::BadArgument: return "bad argument";
    case Err::OutOfMap: return "outside the map";
    case Err::NeedsFlatLand: return "the land is not right for this (it must be level, or partly under water for water)";
    case Err::SlopeNotAllowed: return "track needs level land, or a one-level ramp along a straight";
    case Err::HeightLimit: return "height limit reached";
    case Err::ObjectInTheWay: return "something is built here";
    case Err::TrackInTheWay: return "track is in the way";
    case Err::WaterInTheWay: return "water is in the way";
    case Err::StationInTheWay: return "a station is in the way";
    case Err::TrainInTheWay: return "a train is in the way";
    case Err::AlreadyBuilt: return "already built";
    case Err::NothingThere: return "nothing to act on here";
    case Err::NotOwner: return "this belongs to another company";
    case Err::NoClearance: return "not enough room underneath";
    case Err::NoCover: return "not enough ground over the tunnel";
    case Err::NotAligned: return "not aligned to the grid";
    case Err::NotStraight: return "must be a straight row of tiles";
    case Err::UnknownType: return "unknown type";
    case Err::NoSuchEntity: return "no such thing";
    case Err::NotEnoughMoney: return "not enough money";
    case Err::TrackTooShort: return "the track behind is too short for the train";
    case Err::TrainNotReady: return "the train is not in the right state for this";
    case Err::TooMany: return "too many";
    case Err::GroundTooLow: return "the ground is too far below the track for an embankment";
    case Err::GroundTooHigh: return "the ground is too far above the track for a cutting";
    case Err::GroundUneven: return "the ground changes too sharply here for a bank, a bridge or a tunnel mouth";
    case Err::NeedsLevelTrack: return "this needs level track, and the track here is climbing";
    case Err::FormationDiffers: return "this tile is already built on at another level";
    case Err::BridgeTooHigh: return "this kind of bridge cannot stand that tall";
    case Err::BridgeNeedsStraight: return "track must run straight on from a bridge, for its abutment";
    case Err::BankInWater: return "a bank must stand a metre clear of the water";
    case Err::NoConsist: return "the line has no train design yet";
    case Err::NoPower: return "the train has no engine";
    case Err::NotConnected: return "no track leads there";
    case Err::LineIncomplete: return "a line needs at least two stops";
    case Err::SignalOnJunction: return "a signal cannot stand on a turnout or a crossing";
    case Err::NothingToUndo: return "there is nothing to undo";
    case Err::UndoChanged: return "this cannot be undone: something was changed here afterwards";
    case Err::LineCallsHere: return "a line still calls at this station";
    case Err::NotOnSale: return "that model is not on sale this year";
    case Err::RailKindDiffers: return "a guideway and ordinary track cannot share a tile";
    case Err::SpanTooLong: return "the guideway needs a pylon closer";
    case Err::NoPylonHere: return "a pylon cannot stand here";
    case Err::CurveTooTight: return "the curve is too tight";
    case Err::CurveOffTrack: return "the track does not follow the curve";
    case Err::CurveInTheWay: return "a curve is in the way";
    case Err::RoadInTheWay: return "a road is in the way";
    case Err::ModeMismatch: return "these vehicles do not run on this line";
    case Err::NotARoad: return "a stop stands on a straight road";
    case Err::RoadJunction: return "a stop cannot stand on a junction, a bend or a dead end";
    case Err::NoRoadAccess: return "it must open onto a road";
    case Err::NoStopForCargo: return "a station on this line has no stop for this vehicle";
    case Err::TooSteep: return "too steep for a road";
    case Err::RoadNotOwned: return "this road is not yours to remove";
    case Err::VehicleInTheWay: return "a vehicle stands there";
    case Err::CanalLandTooHigh: return "the land is too high for the canal";
    case Err::CanalLandTooLow: return "the land is too low for the canal";
    case Err::WaterLevelDiffers: return "the water here is at another level";
    case Err::LockNoWaterBelow: return "no water at the lock's low end";
    case Err::LockNoWaterAbove: return "no water at the lock's high end";
    case Err::LockRiseTooHigh: return "a lock rises 4 m at most";
    case Err::LockRiseNone: return "the water is not higher at the lock's high end";
    case Err::QuayNoWater: return "a quay needs open water in front";
    case Err::QuayTooHigh: return "the quay would stand too high over the water";
    case Err::ShipTooBig: return "the ship is too big for a canal or lock on the way";
    case Err::ShipTooDeep: return "the ship needs deeper water";
    case Err::NoWaterRoute: return "no water leads there";
    case Err::ShipInTheWay: return "a ship is in the way";
    case Err::NotAShipyard: return "ships are bought at a shipyard";
    case Err::NotImplemented: return "not implemented yet";
    case Err::AirportTooSteep: return "the land is too steep for an airport here";
    case Err::TownRefusesNoise: return "the town refuses an airport this close: too noisy";
    case Err::RunwayTooShort: return "the runway is too short for that aircraft";
    case Err::AirportsTooClose: return "the airports are too close together";
    case Err::AircraftUsingIt: return "an aircraft is using it";
    case Err::NotAnAirport: return "that station has no airport";
    case Err::ClimbTooSteep: return "the ends are further apart in height than the track can climb between them";
    case Err::PlatformNotStraight: return "platforms run north-south or east-west";
    case Err::PlatformOnCurve: return "a curve runs here: platforms stand on straight track";
    case Err::KinkTooClose: return "two kinks too close together";
    case Err::RoadNeedsBridge: return "no room to bridge the road";
    case Err::CannotTurn: return "the train cannot turn round now: it is in a depot, a wreck, or already changing ends";
    case Err::OneWayBehind: return "a signal behind the train lets trains pass one way only";
    case Err::MotorwayInTheWay: return "a motorway is in the way: cross it on a bridge";
    case Err::MotorwayJunction: return "a motorway has no junctions or sharp bends: join it at an interchange, bend it on a wide curve";
    case Err::RoadSquare: return "the roads would meet in a paved square";
    case Err::RoadJunctionsTouch: return "two junctions would touch";
    case Err::RoadJunctionBend: return "a junction's arm must run straight on for a tile";
    default: break;
    }
    return "?";
}

namespace cmd {

namespace {
Command pack_items(CmdType type, const std::vector<TrackItem>& items) {
    Command c = make(type);
    c.ext.reserve(items.size() * 4);
    for (const TrackItem& it : items) {
        c.ext.push_back(it.x);
        c.ext.push_back(it.y);
        c.ext.push_back(static_cast<i32>(it.layer) | (static_cast<i32>(it.piece) << 4) | (static_cast<i32>(it.formation) << 8) | (static_cast<i32>(it.rail & 3) << 16) |
                        (it.relay ? (1 << 20) : 0));
        c.ext.push_back((static_cast<i32>(it.level) & 0xFF) | (static_cast<i32>(it.bridge_kind) << 8) | (static_cast<i32>(it.signals & 3) << 16));
    }
    return c;
}
} // namespace

Command lay_track(const std::vector<TrackItem>& items, const std::vector<TrackCurve>& curves) {
    Command c = pack_items(CmdType::LayTrack, items);
    c.a[0] = static_cast<i32>(curves.size());
    for (const TrackCurve& cv : curves) {
        c.ext.push_back(static_cast<i32>(cv.layer) | (static_cast<i32>(cv.heading) << 4) | ((cv.turn > 0 ? 1 : 0) << 8));
        c.ext.push_back(cv.hx);
        c.ext.push_back(cv.hy);
        c.ext.push_back(cv.radius_mm);
    }
    return c;
}
Command lift_track(const std::vector<TrackItem>& items) { return pack_items(CmdType::LiftTrack, items); }

Command build_platform_relaying(i32 x, i32 y, i32 axis, i32 length, i32 level, u32 station, const std::vector<TrackItem>& relay) {
    Command c = pack_items(CmdType::BuildPlatform, relay);
    c.a[0] = x;
    c.a[1] = y;
    c.a[2] = axis;
    c.a[3] = length;
    c.a[4] = level;
    c.a[5] = static_cast<i32>(station);
    return c;
}

Command set_rail(const std::vector<RailItem>& items) {
    Command c = make(CmdType::SetRail);
    for (const RailItem& it : items) {
        c.ext.push_back(it.x);
        c.ext.push_back(it.y);
        c.ext.push_back(static_cast<i32>(it.layer) | (static_cast<i32>(it.kind & 3) << 4));
    }
    return c;
}

Command set_signals(const std::vector<SignalItem>& items) {
    Command c = make(CmdType::SetSignals);
    c.ext.reserve(items.size() * 3);
    for (const SignalItem& it : items) {
        c.ext.push_back(it.x);
        c.ext.push_back(it.y);
        c.ext.push_back(static_cast<i32>(it.layer) | (static_cast<i32>(it.piece) << 4) | (static_cast<i32>(it.directions & 3) << 8));
    }
    return c;
}

} // namespace cmd

namespace {
std::size_t curve_count(const Command& c) {
    if (c.type != CmdType::LayTrack || c.a[0] <= 0) return 0;
    return min_of(static_cast<std::size_t>(c.a[0]), c.ext.size() / 4);
}
} // namespace

void track_curves_of(const Command& c, std::vector<TrackCurve>& out) {
    out.clear();
    const std::size_t n = curve_count(c);
    for (std::size_t i = c.ext.size() - 4 * n; i + 3 < c.ext.size(); i += 4) {
        TrackCurve cv;
        cv.layer = static_cast<u8>(c.ext[i] & 0xF);
        cv.heading = static_cast<u8>((c.ext[i] >> 4) & 7);
        cv.turn = static_cast<i8>(((c.ext[i] >> 8) & 1) != 0 ? 1 : -1);
        cv.hx = c.ext[i + 1];
        cv.hy = c.ext[i + 2];
        cv.radius_mm = c.ext[i + 3];
        out.push_back(cv);
    }
}

void track_items_of(const Command& c, std::vector<TrackItem>& out) {
    out.clear();
    const std::size_t end = c.ext.size() - 4 * curve_count(c);
    for (std::size_t i = 0; i + 3 < end; i += 4) {
        TrackItem it;
        it.x = c.ext[i];
        it.y = c.ext[i + 1];
        it.layer = static_cast<u8>(c.ext[i + 2] & 0xF);
        it.piece = static_cast<u8>((c.ext[i + 2] >> 4) & 0xF);
        it.formation = static_cast<u8>((c.ext[i + 2] >> 8) & 0xFF);
        it.level = static_cast<i8>(static_cast<u8>(c.ext[i + 3] & 0xFF));
        it.bridge_kind = static_cast<u8>((c.ext[i + 3] >> 8) & 0xFF);
        it.signals = static_cast<u8>((c.ext[i + 3] >> 16) & 3);
        it.rail = static_cast<u8>((c.ext[i + 2] >> 16) & 3);
        it.relay = ((c.ext[i + 2] >> 20) & 1) != 0;
        out.push_back(it);
    }
}

void rail_items_of(const Command& c, std::vector<RailItem>& out) {
    out.clear();
    for (std::size_t i = 0; i + 2 < c.ext.size(); i += 3) {
        RailItem it;
        it.x = c.ext[i];
        it.y = c.ext[i + 1];
        it.layer = static_cast<u8>(c.ext[i + 2] & 0xF);
        it.kind = static_cast<u8>((c.ext[i + 2] >> 4) & 3);
        out.push_back(it);
    }
}

void signal_items_of(const Command& c, std::vector<SignalItem>& out) {
    out.clear();
    for (std::size_t i = 0; i + 2 < c.ext.size(); i += 3) {
        SignalItem it;
        it.x = c.ext[i];
        it.y = c.ext[i + 1];
        it.layer = static_cast<u8>(c.ext[i + 2] & 0xF);
        it.piece = static_cast<u8>((c.ext[i + 2] >> 4) & 0xF);
        it.directions = static_cast<u8>((c.ext[i + 2] >> 8) & 3);
        out.push_back(it);
    }
}

const char* cmd_name(CmdType t) {
    for (const command_impl::NameEntry& e : command_impl::kCmdNames)
        if (e.type == t) return e.name;
    return "?";
}

bool cmd_from_name(std::string_view name, CmdType& out) {
    for (const command_impl::NameEntry& e : command_impl::kCmdNames) {
        if (name == e.name) {
            out = e.type;
            return true;
        }
    }
    return false;
}

} // namespace wb
