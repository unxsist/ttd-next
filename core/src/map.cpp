#include "wb/map.h"

namespace wb {

void Map::reset(i32 width, i32 height, i32 base_level) {
    w_ = width;
    h_ = height;
    wshift_ = -1;
    for (i32 b = 0; b < 31; ++b)
        if ((1 << b) == width) wshift_ = b;
    tcx_ = (width + kMapChunk - 1) / kMapChunk;
    tcy_ = (height + kMapChunk - 1) / kMapChunk;
    ccx_ = (width + 1 + kMapChunk - 1) / kMapChunk;
    ccy_ = (height + 1 + kMapChunk - 1) / kMapChunk;
    tile_chunks_.clear();
    corner_chunks_.clear();
    for (i32 i = 0; i < tcx_ * tcy_; ++i) tile_chunks_.push_back(std::make_shared<TileChunk>());
    CornerChunk flat;
    for (i8& c : flat.c) c = static_cast<i8>(base_level);
    for (i32 i = 0; i < ccx_ * ccy_; ++i) corner_chunks_.push_back(std::make_shared<CornerChunk>(flat));
    objects.clear();
    backdrop = Backdrop();
    curves.clear();
    curve_info.clear();
    curve_index.clear();
    curve_cover_tiles.clear();
    road_curves.clear();
    road_curve_info.clear();
    road_curve_index.clear();
    road_bridges.clear();
    road_bridge_ends.clear();
    road_links.clear();
    road_link_starts.clear();
}

bool Map::chunk_unchanged(const Map& older, i32 cx, i32 cy) const {
    if (older.w_ != w_ || older.h_ != h_ || cx < 0 || cy < 0 || cx >= tcx_ || cy >= tcy_) return false;
    if (tile_chunks_[static_cast<std::size_t>(cy * tcx_ + cx)] != older.tile_chunks_[static_cast<std::size_t>(cy * tcx_ + cx)]) return false;
    // Its corners: the corner chunk with the same number, and the next ones along each axis (the
    // chunk's far corners).
    for (i32 dy = 0; dy <= 1; ++dy)
        for (i32 dx = 0; dx <= 1; ++dx) {
            const i32 x = cx + dx;
            const i32 y = cy + dy;
            if (x >= ccx_ || y >= ccy_) continue;
            if (corner_chunks_[static_cast<std::size_t>(y * ccx_ + x)] != older.corner_chunks_[static_cast<std::size_t>(y * ccx_ + x)]) return false;
        }
    return true;
}

TileSlope Map::slope(i32 x, i32 y) const {
    const i32 sw = corner(x, y);
    const i32 se = corner(x + 1, y);
    const i32 ne = corner(x + 1, y + 1);
    const i32 nw = corner(x, y + 1);
    TileSlope s;
    s.low = static_cast<i8>(min_of(min_of(sw, se), min_of(ne, nw)));
    s.high = static_cast<i8>(max_of(max_of(sw, se), max_of(ne, nw)));
    if (s.low == s.high) s.kind = SlopeKind::Flat;
    else if (sw == se && nw == ne && nw == sw + 1) s.kind = SlopeKind::RampN;
    else if (sw == se && nw == ne && nw == sw - 1) s.kind = SlopeKind::RampS;
    else if (sw == nw && se == ne && se == sw + 1) s.kind = SlopeKind::RampE;
    else if (sw == nw && se == ne && se == sw - 1) s.kind = SlopeKind::RampW;
    else s.kind = SlopeKind::Uneven;
    return s;
}

bool Map::edge_level(i32 x, i32 y, Edge e, i32& level) const {
    i32 a = 0;
    i32 b = 0;
    switch (e) {
    case kEdgeS: a = corner(x, y); b = corner(x + 1, y); break;
    case kEdgeE: a = corner(x + 1, y); b = corner(x + 1, y + 1); break;
    case kEdgeN: a = corner(x, y + 1); b = corner(x + 1, y + 1); break;
    default: a = corner(x, y); b = corner(x, y + 1); break;
    }
    level = a;
    return a == b;
}

bool Map::heights_valid(i32* bad_x, i32* bad_y) const {
    for (i32 y = 0; y <= h_; ++y) {
        for (i32 x = 0; x <= w_; ++x) {
            const i32 c = corner(x, y);
            bool good = c >= 0 && c <= kMaxHeight;
            if (good && x < w_ && abs_of(corner(x + 1, y) - c) > kMaxCornerStep) good = false;
            if (good && y < h_ && abs_of(corner(x, y + 1) - c) > kMaxCornerStep) good = false;
            if (!good) {
                if (bad_x != nullptr) *bad_x = x;
                if (bad_y != nullptr) *bad_y = y;
                return false;
            }
        }
    }
    return true;
}

void tile_save(Writer& w, const Tile& t) {
    w.put_u8(t.ground);
    w.put_u8(t.ground_var);
    w.put_i8(t.water_level);
    w.put_u8(t.track);
    w.put_u8(t.flags);
    w.put_u8(t.bridge);
    w.put_i8(t.bridge_level);
    w.put_u8(t.tunnel);
    w.put_i8(t.tunnel_level);
    w.put_u8(t.owner);
    w.put_u16(t.station);
    w.put_u8(t.forest_type);
    w.put_u8(t.forest_density);
    w.put_u8(t.formation);
    w.put_i8(t.formation_level);
    w.put_u8(t.bridge_kind);
    w.put_u16(t.depot);
    w.put_u16(t.signals);
    w.put_u16(t.road);
    w.put_u8(t.rail);
    w.put_u8(t.guide);
    w.put_u8(t.guide_form);
    w.put_i8(t.guide_level);
    w.put_u16(t.guide_signals); // (not the yard: derived from the towns, set again after loading)
}

void tile_load(Reader& r, Tile& t) {
    t.ground = r.get_u8();
    t.ground_var = r.get_u8();
    t.water_level = r.get_i8();
    t.track = r.get_u8();
    t.flags = r.get_u8();
    t.bridge = r.get_u8();
    t.bridge_level = r.get_i8();
    t.tunnel = r.get_u8();
    t.tunnel_level = r.get_i8();
    t.owner = r.get_u8();
    t.station = r.get_u16();
    t.forest_type = r.get_u8();
    t.forest_density = r.get_u8();
    t.formation = r.get_u8();
    t.formation_level = r.get_i8();
    t.bridge_kind = r.get_u8();
    t.depot = r.get_u16();
    t.signals = r.get_u16();
    t.road = r.get_u16();
    t.rail = r.get_u8();
    t.guide = r.get_u8();
    t.guide_form = r.get_u8();
    t.guide_level = r.get_i8();
    t.guide_signals = r.get_u16();
}

bool tile_equal(const Tile& a, const Tile& b) {
    return a.ground == b.ground && a.ground_var == b.ground_var && a.water_level == b.water_level && a.track == b.track && a.flags == b.flags &&
           a.bridge == b.bridge && a.bridge_level == b.bridge_level && a.tunnel == b.tunnel && a.tunnel_level == b.tunnel_level && a.owner == b.owner &&
           a.station == b.station && a.forest_type == b.forest_type && a.forest_density == b.forest_density && a.formation == b.formation &&
           a.formation_level == b.formation_level && a.bridge_kind == b.bridge_kind && a.depot == b.depot && a.signals == b.signals && a.road == b.road && a.rail == b.rail &&
           a.guide == b.guide && a.guide_form == b.guide_form && a.guide_level == b.guide_level && a.guide_signals == b.guide_signals && a.hedge == b.hedge;
}

void Map::save(Writer& w) const {
    w.put_str(name);
    w.put_u8(world);
    w.put_i32(w_);
    w.put_i32(h_);
    std::vector<u8> row(static_cast<std::size_t>(w_ + 1));
    for (i32 y = 0; y <= h_; ++y) { // row by row, the bytes as they always were
        for (i32 x = 0; x <= w_; ++x) row[static_cast<std::size_t>(x)] = static_cast<u8>(corner(x, y));
        w.put_bytes(row.data(), row.size());
    }
    for (i32 y = 0; y < h_; ++y)
        for (i32 x = 0; x < w_; ++x) tile_save(w, tile(x, y));
    objects.save(w, [](Writer& ww, const MapObject& o) {
        ww.put_u16(o.type);
        ww.put_u8(static_cast<u8>(o.rot | (o.fine << 2))); // one byte: unchanged for fine == 0
        ww.put_i32(o.x_mm);
        ww.put_i32(o.y_mm);
        ww.put_u32(o.variant);
    });
    w.put_u32(static_cast<u32>(curves.size()));
    for (const TrackCurve& c : curves) {
        w.put_u8(c.layer);
        w.put_u8(c.heading);
        w.put_i8(c.turn);
        w.put_i32(c.hx);
        w.put_i32(c.hy);
        w.put_i32(c.radius_mm);
    }
    w.put_i32(backdrop.cell_mm);
    w.put_i32(backdrop.origin_x_mm);
    w.put_i32(backdrop.origin_y_mm);
    w.put_i32(backdrop.w);
    w.put_i32(backdrop.h);
    for (const i16 v : backdrop.height_dm) w.put_i16(v);
    w.put_bytes(backdrop.cover.data(), backdrop.cover.size());
}

bool Map::load(Reader& r) {
    name = r.get_str();
    world = r.get_u8();
    const i32 width = r.get_i32();
    const i32 height = r.get_i32();
    if (!r.ok() || width < 1 || height < 1 || width > kMaxMapSize || height > kMaxMapSize) {
        r.fail();
        return false;
    }
    reset(width, height, 0);
    std::vector<u8> row(static_cast<std::size_t>(width + 1));
    for (i32 y = 0; y <= h_; ++y) {
        r.get_bytes(row.data(), row.size());
        for (i32 x = 0; x <= w_; ++x) set_corner(x, y, static_cast<i8>(row[static_cast<std::size_t>(x)]));
    }
    if (r.remaining() < static_cast<std::size_t>(tile_count()) * 29) {
        r.fail();
        return false;
    }
    for (i32 y = 0; y < h_; ++y)
        for (i32 x = 0; x < w_; ++x) tile_load(r, tile(x, y));
    objects.load(r, [](Reader& rr, MapObject& o) {
        o.type = rr.get_u16();
        const u8 turn = rr.get_u8();
        o.rot = static_cast<u8>(turn & 3u);
        o.fine = static_cast<u8>(turn >> 2);
        o.x_mm = rr.get_i32();
        o.y_mm = rr.get_i32();
        o.variant = rr.get_u32();
    });
    curves.resize(r.get_count(15));
    for (TrackCurve& c : curves) {
        c.layer = r.get_u8();
        c.heading = r.get_u8();
        c.turn = r.get_i8();
        c.hx = r.get_i32();
        c.hy = r.get_i32();
        c.radius_mm = r.get_i32();
    }
    if (!r.ok()) return false;
    rebuild_curves();
    backdrop.cell_mm = r.get_i32();
    backdrop.origin_x_mm = r.get_i32();
    backdrop.origin_y_mm = r.get_i32();
    backdrop.w = r.get_i32();
    backdrop.h = r.get_i32();
    if (!r.ok() || backdrop.w < 0 || backdrop.h < 0 || backdrop.w > 4096 || backdrop.h > 4096) {
        r.fail();
        return false;
    }
    const std::size_t n = static_cast<std::size_t>(backdrop.w) * static_cast<std::size_t>(backdrop.h);
    if (r.remaining() < n * 3) {
        r.fail();
        return false;
    }
    backdrop.height_dm.resize(n);
    for (i16& v : backdrop.height_dm) v = r.get_i16();
    backdrop.cover.resize(n);
    r.get_bytes(backdrop.cover.data(), n);
    return r.ok();
}

namespace map_impl {
struct GroundInfo {
    const char* name;
    char code;
};
constexpr GroundInfo kGround[static_cast<int>(Ground::Count)] = {
    {"grass", 'g'},       {"meadow", 'm'},      {"pasture", 'p'},       {"field_cereal", 'c'},
    {"field_rapeseed", 'y'}, {"field_roots", 'r'}, {"field_ploughed", 'u'}, {"forest_floor", 'f'},
    {"rock", 'k'},        {"sand", 's'},        {"water", 'w'},         {"road_cobble", 'C'},
    {"lane_dirt", 'l'},   {"paving", 'P'},      {"gravel", 'v'},        {"garden", 'd'},
    {"heath", 'h'},       {"marsh", 'M'},       {"salt_marsh", 'S'},    {"shingle", 'i'},
    {"scrub", 'b'},       {"orchard", 'o'},     {"allotment", 'a'},     {"park", 'K'},
    {"field_maize", 'z'}, {"field_flax", 'x'},  {"field_bulbs", 'B'},   {"field_potato", 't'},
};
} // namespace map_impl

const char* ground_name(Ground g) {
    const int i = static_cast<int>(g);
    return i >= 0 && i < static_cast<int>(Ground::Count) ? map_impl::kGround[i].name : "?";
}

char ground_code(Ground g) {
    const int i = static_cast<int>(g);
    return i >= 0 && i < static_cast<int>(Ground::Count) ? map_impl::kGround[i].code : '?';
}

bool ground_from_code(char c, Ground& out) {
    for (int i = 0; i < static_cast<int>(Ground::Count); ++i) {
        if (map_impl::kGround[i].code == c) {
            out = static_cast<Ground>(i);
            return true;
        }
    }
    return false;
}

} // namespace wb
