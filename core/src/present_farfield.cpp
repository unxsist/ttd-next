// Far field and streaming queries (docs/core/api.md 21.5). Presentation only.
#include "wb/present/farfield.h"

#include <algorithm>

#include "wb/api.h"

namespace wb::present {

void ObjectChunks::bin(const Map& map, u32 slot) {
    if (!map.objects.alive_at(slot)) return;
    const MapObject& o = map.objects.at(slot);
    const i32 tx = clamp_of<i32>(o.x_mm / kTileMm, 0, w_ - 1), ty = clamp_of<i32>(o.y_mm / kTileMm, 0, h_ - 1);
    const std::size_t c = index(tx >> kMapChunkShift, ty >> kMapChunkShift);
    lists_[c].push_back(map.objects.id_at(slot));
    ++rev_[c];
    where_[slot] = static_cast<u32>(c) + 1u;
    id_[slot] = map.objects.id_at(slot);
    x_[slot] = o.x_mm;
    y_[slot] = o.y_mm;
}

void ObjectChunks::unbin(u32 slot) {
    if (slot >= where_.size() || where_[slot] == 0) return;
    std::vector<u32>& list = lists_[where_[slot] - 1u];
    for (std::size_t k = 0; k < list.size(); ++k)
        if (list[k] == id_[slot]) {
            list[k] = list.back();
            list.pop_back();
            break;
        }
    ++rev_[where_[slot] - 1u];
    where_[slot] = 0;
}

void ObjectChunks::update(const Map& map) {
    const u32 n = map.objects.slot_count();
    if (map.width() != w_ || map.height() != h_ || lists_.empty()) {
        w_ = map.width();
        h_ = map.height();
        cx_ = (w_ + kMapChunk - 1) / kMapChunk;
        cy_ = (h_ + kMapChunk - 1) / kMapChunk;
        lists_.assign(static_cast<std::size_t>(cx_) * static_cast<std::size_t>(cy_), {});
        rev_.assign(lists_.size(), 1);
        where_.assign(n, 0);
        id_.assign(n, 0);
        x_.assign(n, 0);
        y_.assign(n, 0);
        for (u32 s = 0; s < n; ++s) bin(map, s);
        seen_ = map.objects;
        return;
    }
    if (where_.size() < n) {
        where_.resize(n, 0);
        id_.resize(n, 0);
        x_.resize(n, 0);
        y_.resize(n, 0);
    }
    const u32 chunks = max_of(map.objects.chunk_count(), seen_.chunk_count());
    const u32 per = 1u << CowPool<MapObject>::kChunkShift;
    for (u32 c = 0; c < chunks; ++c) {
        if (map.objects.chunk_unchanged(seen_, c)) continue;
        const u32 s1 = min_of<u32>((c + 1) * per, static_cast<u32>(where_.size()));
        for (u32 s = c * per; s < s1; ++s) {
            const bool alive = s < n && map.objects.alive_at(s);
            if (!alive) {
                unbin(s);
                continue;
            }
            const MapObject& o = map.objects.at(s);
            if (where_[s] != 0 && id_[s] == map.objects.id_at(s) && x_[s] == o.x_mm && y_[s] == o.y_mm) continue; // as it was
            unbin(s);
            bin(map, s);
        }
    }
    seen_ = map.objects;
}

void summarize_chunk(const Map& map, i32 cx, i32 cy, ChunkSummary& out, const ObjectChunks* objects) {
    out = ChunkSummary();
    const i32 x0 = cx * kMapChunk, y0 = cy * kMapChunk;
    const i32 x1 = min_of(map.width(), x0 + kMapChunk), y1 = min_of(map.height(), y0 + kMapChunk);
    if (x0 >= x1 || y0 >= y1) return;
    u32 counts[static_cast<int>(Ground::Count)] = {};
    u32 kinds[256] = {};
    u32 water = 0, forest = 0, field = 0, built = 0, road = 0, track = 0, density = 0, tiles = 0;
    i32 lo = 1 << 30, hi = -(1 << 30);
    i64 sum = 0, corners = 0;
    for (i32 y = y0; y <= y1; ++y)
        for (i32 x = x0; x <= x1; ++x) {
            const i32 h = map.corner(x, y);
            lo = min_of(lo, h);
            hi = max_of(hi, h);
            sum += h;
            ++corners;
        }
    for (i32 y = y0; y < y1; ++y)
        for (i32 x = x0; x < x1; ++x) {
            const Tile& t = map.tile(x, y);
            ++tiles;
            if (t.ground < static_cast<u8>(Ground::Count)) ++counts[t.ground];
            const Ground g = static_cast<Ground>(t.ground);
            if (g == Ground::Water) ++water;
            if (g == Ground::ForestFloor || t.forest_density > 0) {
                ++forest;
                density += t.forest_density;
                ++kinds[t.forest_type];
            }
            if (g >= Ground::FieldCereal && g <= Ground::FieldPloughed) ++field;
            if ((t.flags & kTileBlocked) != 0) ++built;
            if (t.road != 0) ++road;
            if (t.track != 0 || t.guide != 0) ++track;
        }
    int best = 0;
    for (int k = 1; k < static_cast<int>(Ground::Count); ++k)
        if (counts[k] > counts[best]) best = k;
    const auto pm = [&](u32 v) { return static_cast<u16>(v * 1000 / tiles); };
    out.lowest = static_cast<i16>(lo);
    out.highest = static_cast<i16>(hi);
    out.mean = static_cast<i16>(sum / corners);
    out.cover = static_cast<u8>(best);
    out.water = pm(water);
    out.forest = pm(forest);
    out.field = pm(field);
    out.built = pm(built);
    out.road = pm(road);
    out.track = pm(track);
    out.forest_density = static_cast<u16>(forest > 0 ? density / forest : 0);
    out.forest_tiles = static_cast<u16>(forest);
    for (int k = 1; k < 256; ++k)
        if (kinds[k] > kinds[out.forest_type] || (out.forest_type == 0 && kinds[k] > 0)) out.forest_type = static_cast<u8>(k);
    out.objects = objects != nullptr && cx < objects->chunks_x() && cy < objects->chunks_y() ? static_cast<u32>(objects->in_chunk(cx, cy).size()) : 0;
}

void town_footprints(const MapSnapshot& snap, std::vector<TownFootprint>& out) {
    out.clear();
    const Map& map = snap.map;
    const Content& content = *snap.content;
    std::vector<std::pair<u32, std::size_t>> index; // town id -> out index
    for (const BuildingView& b : snap.buildings) {
        const MapObject* o = map.objects.get(b.object);
        if (o == nullptr || o->type >= content.objects.size()) continue;
        const ObjectType& t = content.objects[o->type];
        std::size_t k = out.size();
        for (const auto& e : index)
            if (e.first == b.town) k = e.second;
        if (k == out.size()) {
            TownFootprint f;
            f.town = b.town;
            f.x0 = f.y0 = 1 << 30;
            f.x1 = f.y1 = -(1 << 30);
            out.push_back(f);
            index.emplace_back(b.town, k);
        }
        TownFootprint& f = out[k];
        const i32 fw = (o->rot & 1) != 0 ? t.fp_h : t.fp_w, fh = (o->rot & 1) != 0 ? t.fp_w : t.fp_h;
        const i32 x0 = (o->x_mm - fw * kHalfTileMm) / kTileMm, y0 = (o->y_mm - fh * kHalfTileMm) / kTileMm;
        f.x0 = min_of(f.x0, x0);
        f.y0 = min_of(f.y0, y0);
        f.x1 = max_of(f.x1, x0 + max_of(fw, 1) - 1);
        f.y1 = max_of(f.y1, y0 + max_of(fh, 1) - 1);
        f.population += t.population;
        ++f.buildings;
        ++f.by_class[min_of<int>(t.height_class, 6)];
        f.tallest_m = max_of(f.tallest_m, t.height_m);
    }
    for (TownFootprint& f : out) {
        f.cx = (f.x0 + f.x1) / 2;
        f.cy = (f.y0 + f.y1) / 2;
        f.level = map.has_corner(f.cx, f.cy) ? map.corner(f.cx, f.cy) : 0;
    }
}

} // namespace wb::present
