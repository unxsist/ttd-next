#include "wb/mapfile.h"

#include <vector>

#include "sim_internal.h"
#include "wb/road.h"
#include "wb/text.h"

namespace wb {

namespace mapfile_impl {

const char* const kPieceNames[kPieceCount] = {"ns", "ew", "ne", "se", "sw", "nw"};
const char* const kLayerNames[4] = {"surface", "bridge", "tunnel", "guide"};

bool pieces_from(std::string_view s, i32& mask) {
    mask = 0;
    while (!s.empty()) {
        const std::size_t plus = s.find('+');
        const std::string_view name = s.substr(0, plus);
        bool found = false;
        for (int p = 0; p < kPieceCount; ++p) {
            if (name == kPieceNames[p]) {
                mask |= 1 << p;
                found = true;
            }
        }
        if (!found) return false;
        if (plus == std::string_view::npos) break;
        s.remove_prefix(plus + 1);
    }
    return mask != 0;
}

void append_pieces(std::string& out, u8 mask) {
    bool first = true;
    for (int p = 0; p < kPieceCount; ++p) {
        if ((mask & (1u << p)) == 0) continue;
        if (!first) out.push_back('+');
        out.append(kPieceNames[p]);
        first = false;
    }
}

bool axis_from(std::string_view s, i32& axis) {
    if (s == "ns") axis = kAxisNS;
    else if (s == "ew") axis = kAxisEW;
    else return false;
    return true;
}

int hex_digit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

const char* const kFormationNames[10] = {"none", "flat", "rise_n", "rise_e", "rise_s", "rise_w", "tilt_ne", "tilt_se", "tilt_sw", "tilt_nw"};
const char* const kEdgeNames[4] = {"s", "e", "n", "w"};
const char* const kPlotNames[kPlotKinds] = {"housing", "centre", "industry", "station_quarter", "park"};
const char* const kReserveNames[kReserveKinds] = {"ring_road", "growth", "station_quarter"};

// The formation track gets from the M1 commands: it lies on the land as it is.
bool land_formation_of(const Map& m, i32 x, i32 y, u8& formation, i32& level) {
    const TileSlope sl = m.slope(x, y);
    level = sl.low;
    switch (sl.kind) {
    case SlopeKind::Flat: formation = kFormFlat; return true;
    case SlopeKind::RampN: formation = kFormRiseN; return true;
    case SlopeKind::RampE: formation = kFormRiseE; return true;
    case SlopeKind::RampS: formation = kFormRiseS; return true;
    case SlopeKind::RampW: formation = kFormRiseW; return true;
    default: break;
    }
    formation = kFormFlat;
    return false;
}

enum class Section { None, Heights, Ground, GroundVar, Backdrop, BackdropCover };

struct Loader {
    World& w;
    std::string* err;
    int line_no = 0;

    bool fail(std::string_view message) const { return text_error(err, line_no, message); }

    bool run(const Command& c, u32* id = nullptr) {
        // What a map contains was not paid for by anyone: its building is free and unbooked.
        Company& co = w.companies[c.company < kMaxCompanies ? c.company : 0];
        const bool limited = !co.unlimited;
        co.unlimited = true;
        const CmdResult r = w.execute(c);
        if (limited) co.unlimited = false;
        if (!r.ok()) {
            std::string msg = cmd_name(c.type);
            msg += ": ";
            msg += err_text(r.err);
            if (r.x >= 0) {
                msg += " at ";
                append_int(msg, r.x);
                msg += ",";
                append_int(msg, r.y);
            }
            return fail(msg);
        }
        if (id != nullptr) *id = r.id;
        return true;
    }
};

} // namespace mapfile_impl

bool map_load_text(World& world, ContentPtr content, std::string_view text, std::string* err) {
    using namespace mapfile_impl;
    Loader ld{world, err};
    if (content == nullptr) return ld.fail("no content loaded");
    TextScanner sc(text);
    TextLine ln;
    if (!sc.next(ln) || !ln.is("wbmap") || ln[1] != "1") return text_error(err, 1, "not a wbmap version 1 file");

    bool sized = false;
    bool have_heights = false;
    std::vector<u32> town_ids; // in the order of the town lines: plan lines name them by number
    i64 map_money[kMaxCompanies];
    for (i64& m : map_money) m = -1;
    Section section = Section::None;
    i32 row = 0;
    i32 rows_wanted = 0;
    i32 width = 0;
    i32 height = 0;
    std::vector<u32> station_ids;
    std::vector<bool> station_built;
    std::vector<std::string> station_names;
    std::vector<u32> line_ids;
    Map& m = world.map;

    std::vector<TrackItem> guide_batch; // consecutive guide lines go as one command (spans are judged whole) ...
    std::vector<TrackCurve> guide_curves; // ... with the guideway's curves, written just before them
    const auto flush_guide = [&]() {
        if (guide_batch.empty() && guide_curves.empty()) return true;
        const bool ok = ld.run(cmd::lay_track(guide_batch, guide_curves));
        guide_batch.clear();
        guide_curves.clear();
        return ok;
    };
    while (sc.next(ln)) {
        ld.line_no = ln.line_no;
        const std::string_view k = ln[0];
        if (k != "guide" && k != "curve" && !flush_guide()) return false;
        if (k == "curve") {
            // curve surface|guide hx hy heading left|right radius_mm: a big curve (docs/core/api.md 8.1)
            TrackCurve cv;
            i32 heading = -1;
            i32 radius = 0;
            i32 layer = -1;
            for (int i = 0; i < 4; ++i)
                if (ln[1] == kLayerNames[i]) layer = i;
            if ((layer != kLayerSurface && layer != kLayerGuide) || !parse_i32(ln[2], cv.hx) || !parse_i32(ln[3], cv.hy) || !parse_i32(ln[4], heading) || heading < 0 || heading > 7 ||
                (ln[5] != "left" && ln[5] != "right") || !parse_i32(ln[6], radius))
                return ld.fail("curve needs: surface|guide hx hy heading left|right radius_mm");
            cv.layer = static_cast<u8>(layer);
            cv.heading = static_cast<u8>(heading);
            cv.turn = static_cast<i8>(ln[5] == "right" ? 1 : -1);
            cv.radius_mm = radius;
            if (layer == kLayerGuide) guide_curves.push_back(cv); // laid with the guideway's lines that follow
            else if (!ld.run(cmd::lay_track({}, {cv}))) return false;
            continue;
        }
        if (k == "guide") {
            // guide x y pieces formation level [pylon]: an elevated guideway (docs/core/api.md 17.8)
            i32 x = 0;
            i32 y = 0;
            i32 mask = 0;
            i32 formation = 0;
            for (int i = 1; i < 10; ++i)
                if (ln[4] == kFormationNames[i]) formation = i;
            std::string_view level_text = ln[5];
            if (level_text.size() > 2 && level_text.substr(level_text.size() - 2) == ".5") {
                formation |= kFormHalf;
                level_text.remove_suffix(2);
            }
            i32 level = 0;
            if (!parse_i32(ln[1], x) || !parse_i32(ln[2], y) || !pieces_from(ln[3], mask) || (formation & kFormKindMask) == 0 || !parse_i32(level_text, level))
                return ld.fail("guide needs: x y pieces formation level [pylon]");
            const bool pylon = ln.size() > 6 && ln[6] == "pylon";
            bool first = true;
            for (int p = 0; p < kPieceCount; ++p) {
                if ((mask & (1 << p)) == 0) continue;
                TrackItem it;
                it.x = x;
                it.y = y;
                it.layer = kLayerGuide;
                it.piece = static_cast<u8>(p);
                it.formation = static_cast<u8>(formation);
                it.level = static_cast<i8>(level);
                it.bridge_kind = pylon && first ? 1 : 0;
                it.rail = kRailMaglev;
                guide_batch.push_back(it);
                first = false;
            }
            continue;
        }
        if (k == "r") {
            if (section == Section::None || row >= rows_wanted) return ld.fail("unexpected data row");
            const i32 y_tile = rows_wanted - 1 - row; // rows are written north first
            switch (section) {
            case Section::Heights: {
                if (static_cast<i32>(ln.size()) != width + 2) return ld.fail("wrong number of heights in row");
                for (i32 x = 0; x <= width; ++x) {
                    i32 v = 0;
                    if (!parse_i32(ln[static_cast<std::size_t>(x) + 1], v) || v < 0 || v > kMaxHeight) return ld.fail("bad height");
                    m.set_corner(x, y_tile, v);
                }
                break;
            }
            case Section::Ground: {
                const std::string_view s = ln[1];
                if (static_cast<i32>(s.size()) != width) return ld.fail("wrong number of ground codes in row");
                for (i32 x = 0; x < width; ++x) {
                    Ground g = Ground::Grass;
                    if (!ground_from_code(s[static_cast<std::size_t>(x)], g) || g == Ground::Water)
                        return ld.fail("unknown ground code (water is given with 'water' lines)");
                    m.tile(x, y_tile).ground = static_cast<u8>(g);
                }
                break;
            }
            case Section::GroundVar: {
                const std::string_view s = ln[1];
                if (static_cast<i32>(s.size()) != width * 2) return ld.fail("wrong number of ground variants in row");
                for (i32 x = 0; x < width; ++x) {
                    const int hi = hex_digit(s[static_cast<std::size_t>(x) * 2]);
                    const int lo = hex_digit(s[static_cast<std::size_t>(x) * 2 + 1]);
                    if (hi < 0 || lo < 0) return ld.fail("bad ground variant");
                    m.tile(x, y_tile).ground_var = static_cast<u8>(hi * 16 + lo);
                }
                break;
            }
            case Section::Backdrop: {
                if (static_cast<i32>(ln.size()) != m.backdrop.w + 1) return ld.fail("wrong number of backdrop heights in row");
                for (i32 x = 0; x < m.backdrop.w; ++x) {
                    i32 v = 0;
                    if (!parse_i32(ln[static_cast<std::size_t>(x) + 1], v) || v < -30000 || v > 30000) return ld.fail("bad backdrop height");
                    m.backdrop.height_dm[static_cast<std::size_t>(y_tile) * static_cast<std::size_t>(m.backdrop.w) + static_cast<std::size_t>(x)] = static_cast<i16>(v);
                }
                break;
            }
            case Section::BackdropCover: {
                const std::string_view s = ln[1];
                if (static_cast<i32>(s.size()) != m.backdrop.w) return ld.fail("wrong number of backdrop cover codes in row");
                for (i32 x = 0; x < m.backdrop.w; ++x) {
                    Ground g = Ground::Grass;
                    if (!ground_from_code(s[static_cast<std::size_t>(x)], g)) return ld.fail("unknown ground code");
                    m.backdrop.cover[static_cast<std::size_t>(y_tile) * static_cast<std::size_t>(m.backdrop.w) + static_cast<std::size_t>(x)] = static_cast<u8>(g);
                }
                break;
            }
            default: break;
            }
            ++row;
            if (row == rows_wanted && section == Section::Heights) {
                i32 bx = 0;
                i32 by = 0;
                if (!m.heights_valid(&bx, &by)) {
                    std::string msg = "heights break the slope rule at corner ";
                    append_int(msg, bx);
                    msg += ",";
                    append_int(msg, by);
                    return ld.fail(msg);
                }
                have_heights = true;
            }
            continue;
        }
        if (section != Section::None && row != rows_wanted) return ld.fail("data rows missing before this line");
        section = Section::None;

        if (k == "size") {
            if (sized) return ld.fail("size given twice");
            if (!parse_i32(ln[1], width) || !parse_i32(ln[2], height) || width < 1 || height < 1 || width > kMaxMapSize || height > kMaxMapSize)
                return ld.fail("bad size");
            const std::string keep_name = m.name;
            const u64 keep_seed = world.seed;
            world.init(content, width, height, 0, keep_seed);
            m.name = keep_name;
            sized = true;
        } else if (k == "name") {
            m.name = std::string(ln[1]);
        } else if (k == "seed") {
            i64 v = 0;
            if (!parse_i64(ln[1], v) || v < 0) return ld.fail("bad seed");
            world.seed = static_cast<u64>(v);
            world.rng.seed(world.seed);
        } else if (k == "end") {
            break;
        } else if (!sized) {
            return ld.fail("'size' must come first");
        } else if (k == "calendar") {
            i32 year = 0;
            i32 day = 0;
            i32 pace = 0;
            if (!parse_i32(ln[1], year) || !parse_i32(ln[2], day) || !parse_i32(ln[3], pace) || pace == 0) return ld.fail("calendar needs: year day ticks-per-year [frozen]");
            if (!ld.run(cmd::set_calendar_pace(pace)) || !ld.run(cmd::set_calendar_date(year, day))) return false;
            if (ln[4] == "frozen" && !ld.run(cmd::set_calendar_pace(0))) return false;
        } else if (k == "company") {
            i32 idx = 0;
            i64 money = 0;
            if (!parse_i32(ln[1], idx) || idx < 0 || idx >= kMaxCompanies || !parse_i64(ln[3], money)) return ld.fail("company needs: index \"name\" money unlimited|limited");
            Company& c = world.companies[idx];
            c.active = true;
            c.name = std::string(ln[2]);
            c.money = money;
            c.unlimited = ln[4] == "unlimited";
            map_money[idx] = money;
        } else if (k == "heights") {
            section = Section::Heights;
            row = 0;
            rows_wanted = height + 1;
        } else if (k == "ground") {
            section = Section::Ground;
            row = 0;
            rows_wanted = height;
        } else if (k == "groundvar") {
            section = Section::GroundVar;
            row = 0;
            rows_wanted = height;
        } else if (k == "backdrop") {
            Backdrop& b = m.backdrop;
            if (!parse_i32(ln[1], b.cell_mm) || !parse_i32(ln[2], b.origin_x_mm) || !parse_i32(ln[3], b.origin_y_mm) || !parse_i32(ln[4], b.w) ||
                !parse_i32(ln[5], b.h) || b.cell_mm < 1000 || b.w < 2 || b.h < 2 || b.w > 4096 || b.h > 4096)
                return ld.fail("backdrop needs: cell-mm origin-x-mm origin-y-mm width height");
            const std::size_t n = static_cast<std::size_t>(b.w) * static_cast<std::size_t>(b.h);
            b.height_dm.assign(n, 0);
            b.cover.assign(n, 0);
            section = Section::Backdrop;
            row = 0;
            rows_wanted = b.h;
        } else if (k == "backdropcover") {
            if (m.backdrop.cell_mm == 0) return ld.fail("backdropcover before backdrop");
            section = Section::BackdropCover;
            row = 0;
            rows_wanted = m.backdrop.h;
        } else if (!have_heights) {
            return ld.fail("'heights' must come before the rest of the map");
        } else if (k == "water" || k == "forest" || k == "bridge" || k == "tunnel") {
            i32 a[5] = {0, 0, 0, 0, 0};
            const std::size_t nums = k == "forest" ? 4 : 5;
            for (std::size_t i = 0; i < nums; ++i)
                if (!parse_i32(ln[i + 1], a[i])) return ld.fail("bad number");
            if (k == "water") {
                if (!ld.run(cmd::set_water(a[0], a[1], a[2], a[3], a[4]))) return false;
                if (ln.size() > 6 && ln[6] == "sea") // the sea (wb/water.h kWorkSea)
                    for (i32 y = a[1]; y <= a[3]; ++y)
                        for (i32 x = a[0]; x <= a[2]; ++x) m.tile(x, y).ground_var = static_cast<u8>((m.tile(x, y).ground_var & 0xF0u) | 3u);
            } else if (k == "forest") {
                const int type = content->find_object(ln[5]);
                i32 density = 0;
                if (type < 0 || !parse_i32(ln[6], density)) return ld.fail("forest needs: x0 y0 x1 y1 tree-id density");
                if (!ld.run(cmd::set_forest(a[0], a[1], a[2], a[3], type, density))) return false;
            } else {
                i32 axis = 0;
                if (ln.size() > 6 && !axis_from(ln[6], axis)) return ld.fail("bad axis");
                if (!ld.run(k == "bridge" ? cmd::build_bridge(a[0], a[1], a[2], a[3], a[4], axis) : cmd::build_tunnel(a[0], a[1], a[2], a[3], a[4], axis)))
                    return false;
                if (k == "bridge" && ln.size() > 7) {
                    const int kind = content->find_bridge(ln[7]);
                    if (kind < 0) return ld.fail("unknown bridge kind");
                    for (i32 y = min_of(a[1], a[3]); y <= max_of(a[1], a[3]); ++y)
                        for (i32 x = min_of(a[0], a[2]); x <= max_of(a[0], a[2]); ++x) world.map.tile(x, y).bridge_kind = static_cast<u8>(kind);
                }
            }
        } else if (k == "object") {
            const int type = content->find_object(ln[1]);
            i32 x = 0;
            i32 y = 0;
            i32 rot = 0;
            u32 variant = 0;
            if (type < 0) return ld.fail("unknown object id");
            // rotation: quarter turns, or "q+f" with f sixty-fourths of a quarter turn more.
            i32 fine = 0;
            const std::string_view turn = ln[4];
            const std::size_t plus = turn.find('+');
            const bool turn_ok = plus == std::string_view::npos ? parse_i32(turn, rot) : (parse_i32(turn.substr(0, plus), rot) && parse_i32(turn.substr(plus + 1), fine));
            if (!parse_i32(ln[2], x) || !parse_i32(ln[3], y) || !turn_ok || !parse_u32(ln[5], variant)) return ld.fail("object needs: id x-mm y-mm rotation variant [built]");
            u32 placed = kNoId;
            if (!ld.run(cmd::place_object(type, x, y, rot, static_cast<i32>(variant), fine), &placed)) return false;
            if (ln.size() > 6) { // a town's building: the year it was built
                i32 built = 0;
                if (!parse_i32(ln[6], built) || built < 1000 || built > 9999) return ld.fail("object: the year it was built must be a year");
                // Whose it is: the town number after the year (a town that has spread far), else the nearest town.
                if (ln.size() > 7) {
                    i32 n = 0;
                    if (!parse_i32(ln[7], n) || n < 1 || n > static_cast<i32>(town_ids.size())) return ld.fail("object refers to an unknown town number");
                    const u32 owner = town_ids[static_cast<std::size_t>(n - 1)];
                    for (u32 s = 0; s < world.towns.slot_count(); ++s) // not the nearest town's, if it took it
                        if (world.towns.alive_at(s) && world.towns.id_at(s) != owner) {
                            Town& other = world.towns.at(s);
                            for (std::size_t hk = 0; hk < other.houses.size(); ++hk)
                                if (other.houses[hk].object == placed) {
                                    other.population -= other.houses[hk].population;
                                    other.houses.erase(other.houses.begin() + static_cast<std::ptrdiff_t>(hk));
                                    break;
                                }
                        }
                    Town* t = world.towns.get(owner);
                    const MapObject* o = world.map.objects.get(placed);
                    bool has = false;
                    for (const House& had : t->houses) has = has || had.object == placed;
                    if (!has && o != nullptr) {
                        House h;
                        h.object = placed;
                        h.tile = world.map.tile_index(min_of(o->x_mm / kTileMm, world.map.width() - 1), min_of(o->y_mm / kTileMm, world.map.height() - 1));
                        h.population = content->objects[o->type].population;
                        std::size_t pos = t->houses.size();
                        while (pos > 0 && t->houses[pos - 1].object > placed) --pos;
                        t->houses.insert(t->houses.begin() + static_cast<std::ptrdiff_t>(pos), h);
                        t->population += h.population;
                    }
                }
                for (u32 s = 0; s < world.towns.slot_count(); ++s)
                    if (world.towns.alive_at(s))
                        for (House& h : world.towns.at(s).houses)
                            if (h.object == placed) h.built = static_cast<i16>(built);
            }
        } else if (k == "track") {
            i32 x = 0;
            i32 y = 0;
            i32 mask = 0;
            if (!parse_i32(ln[1], x) || !parse_i32(ln[2], y) || !pieces_from(ln[3], mask)) return ld.fail("track needs: x y pieces (ns, ew, ne, se, sw, nw joined by +) [formation level]");
            if (ln.size() > 4) {
                // On a formation of its own (a bank or a cutting): the land does not say where the track lies.
                i32 formation = 0;
                i32 level = 0;
                for (int i = 1; i < 10; ++i)
                    if (ln[4] == kFormationNames[i]) formation = i;
                // The level is in metres; a diagonal's may end in .5.
                std::string_view level_text = ln[5];
                if (level_text.size() > 2 && level_text.substr(level_text.size() - 2) == ".5") {
                    formation |= kFormHalf;
                    level_text.remove_suffix(2);
                }
                if ((formation & kFormKindMask) == 0 || !parse_i32(level_text, level)) return ld.fail("track formation must be flat, rise_n/e/s/w or tilt_ne/se/sw/nw, then its level");
                std::vector<TrackItem> items;
                for (int p = 0; p < kPieceCount; ++p) {
                    if ((mask & (1 << p)) == 0) continue;
                    TrackItem it;
                    it.x = x;
                    it.y = y;
                    it.piece = static_cast<u8>(p);
                    it.formation = static_cast<u8>(formation);
                    it.level = static_cast<i8>(level);
                    items.push_back(it);
                }
                if (!ld.run(cmd::lay_track(items))) return false;
            } else if (!ld.run(cmd::build_track(x, y, mask))) {
                return false;
            }
        } else if (k == "rail") {
            i32 x = 0;
            i32 y = 0;
            i32 kinds[3] = {0, 0, 0};
            if (!parse_i32(ln[1], x) || !parse_i32(ln[2], y) || !parse_i32(ln[3], kinds[0]) || !parse_i32(ln[4], kinds[1]) || !parse_i32(ln[5], kinds[2]))
                return ld.fail("rail needs: x y surface-kind deck-kind bore-kind (0 plain 1 electric 2 high-speed 3 maglev)");
            std::vector<RailItem> items;
            for (u8 layer = 0; layer < 3; ++layer) {
                if (kinds[layer] == 0) continue;
                RailItem it;
                it.x = x;
                it.y = y;
                it.layer = layer;
                it.kind = static_cast<u8>(kinds[layer] & 3);
                items.push_back(it);
            }
            if (!items.empty() && !ld.run(cmd::set_rail(items))) return false;
        } else if (k == "signal") {
            i32 x = 0;
            i32 y = 0;
            i32 layer = -1;
            i32 piece = -1;
            for (int i = 0; i < 4; ++i)
                if (ln[3] == kLayerNames[i]) layer = i;
            for (int i = 0; i < kPieceCount; ++i)
                if (ln[4] == kPieceNames[i]) piece = i;
            const int directions = ln[5] == "fwd" ? 1 : (ln[5] == "rev" ? 2 : (ln[5] == "both" ? 3 : 0));
            if (!parse_i32(ln[1], x) || !parse_i32(ln[2], y) || layer < 0 || piece < 0 || directions == 0) return ld.fail("signal needs: x y surface|bridge|tunnel|guide piece fwd|rev|both");
            if (!ld.run(cmd::place_signal(x, y, layer, piece, directions))) return false;
        } else if (k == "industry") {
            const int type = content->find_industry(ln[1]);
            i32 x = 0;
            i32 y = 0;
            if (type < 0 || !parse_i32(ln[2], x) || !parse_i32(ln[3], y)) return ld.fail("industry needs: type-id x y (a known type, its south-west tile)");
            if (!ld.run(cmd::place_industry(type, x, y))) return false;
        } else if (k == "rules") {
            if (ln[1] == "tier") {
                const int tier = content->find_tier(ln[2]);
                if (tier < 0) return ld.fail("rules tier needs a known tier id");
                if (!ld.run(cmd::set_tier(tier))) return false;
                continue;
            }
            if (ln[1] == "destinations" || ln[1] == "anywhere") { // docs/core/api.md 19.1
                if (!ld.run(cmd::set_demand(ln[1] == "destinations" ? kDemandDestinations : kDemandAnywhere))) return false;
                continue;
            }
            if (ln[1] != "station_blocks" && ln[1] != "free") return ld.fail("rules must be station_blocks, free, destinations, anywhere or tier <id>");
            if (!ld.run(cmd::set_rules(ln[1] == "station_blocks" ? 1 : 0))) return false;
        } else if (k == "road") {
            i32 a[5] = {0, 0, 0, 0, 0};
            for (int i = 0; i < 5; ++i)
                if (!parse_i32(ln[static_cast<std::size_t>(i) + 1], a[i])) return ld.fail("road needs: x y class edges surface");
            if (!ld.run(cmd::set_road(a[0], a[1], a[2], a[3], a[4]))) return false;
        } else if (k == "roadcurve") {
            // roadcurve hx hy heading left|right radius_mm: a big road curve (docs/core/api.md 24.2)
            i32 hx = 0, hy = 0, heading = -1, radius = 0;
            if (!parse_i32(ln[1], hx) || !parse_i32(ln[2], hy) || !parse_i32(ln[3], heading) || heading < 0 || heading > 7 || (ln[4] != "left" && ln[4] != "right") ||
                !parse_i32(ln[5], radius))
                return ld.fail("roadcurve needs: hx hy heading left|right radius_mm");
            if (!ld.run(cmd::set_road_curve(hx, hy, heading, ln[4] == "right" ? 1 : -1, radius))) return false;
        } else if (k == "plan" && ln[1] == "motorway") {
            // plan motorway <year> <gen|-1> <x y (mm) ...> [interchange <hx hy> ...]: the road authority lays it that year (docs/core/api.md 24.6)
            i32 year = 0, gen = -1;
            if (!parse_i32(ln[2], year) || !parse_i32(ln[3], gen)) return ld.fail("plan motorway needs: year gen x0 y0 x1 y1 ... [interchange hx hy ...]");
            std::vector<std::pair<i32, i32>> pts, ics;
            bool ic = false;
            for (std::size_t i = 4; i < ln.size();) {
                if (ln[i] == "interchange") {
                    ic = true;
                    ++i;
                    continue;
                }
                i32 a = 0, b = 0;
                if (!parse_i32(ln[i], a) || !parse_i32(ln[i + 1], b)) return ld.fail("plan motorway: points come in pairs");
                (ic ? ics : pts).push_back({a, b});
                i += 2;
            }
            if (!ld.run(cmd::plan_motorway(year, gen, pts, ics))) return false;
        } else if (k == "plan") {
            i32 n = 0;
            if (!parse_i32(ln[2], n) || n < 1 || n > static_cast<i32>(town_ids.size())) return ld.fail("plan refers to an unknown town number");
            const u32 town = town_ids[static_cast<std::size_t>(n - 1)];
            i32 a[5] = {0, 0, 0, 0, 0};
            for (int i = 0; i < 5; ++i)
                if (!parse_i32(ln[static_cast<std::size_t>(i) + 3], a[i]) && !(ln[1] != "road" && i == 4)) return ld.fail("plan road needs: town# x y class edges opens-at-population");
            if (ln[1] == "road") { // x y class edges opens-at-population
                if (!ld.run(cmd::plan_road(town, a[0], a[1], a[2], a[3], a[4]))) return false;
            } else if (ln[1] == "block" || ln[1] == "reserve") {
                const bool block = ln[1] == "block";
                i32 kind = -1;
                for (int i = 0; i < (block ? static_cast<int>(kPlotKinds) : static_cast<int>(kReserveKinds)); ++i)
                    if (ln[7] == (block ? kPlotNames[i] : kReserveNames[i])) kind = i;
                if (kind < 0) return ld.fail(block ? "plan block kind: housing, centre, industry, station_quarter or park" : "plan reserve: ring_road, growth or station_quarter");
                if (!ld.run(block ? cmd::plan_block(town, a[0], a[1], a[2], a[3], kind) : cmd::plan_reserve(town, a[0], a[1], a[2], a[3], kind))) return false;
            } else {
                return ld.fail("plan must be road, block or reserve");
            }
        } else if (k == "town") {
            i32 x = 0;
            i32 y = 0;
            if (!parse_i32(ln[2], x) || !parse_i32(ln[3], y)) return ld.fail("town needs: \"name\" centre-x centre-y");
            u32 id = kNoId;
            if (!ld.run(cmd::create_town(x, y, ln[1]), &id)) return false;
            town_ids.push_back(id);
        } else if (k == "depot") {
            i32 x = 0;
            i32 y = 0;
            i32 level = 0;
            i32 entry = -1;
            for (int i = 0; i < 4; ++i)
                if (ln[3] == kEdgeNames[i]) entry = i;
            if (!parse_i32(ln[1], x) || !parse_i32(ln[2], y) || entry < 0 || !parse_i32(ln[4], level)) return ld.fail("depot needs: x y s|e|n|w level [\"name\"]");
            u32 id = kNoId;
            const i32 rail = ln.size() > 6 && ln[6] == "maglev" ? kRailMaglev : kRailPlain; // a guideway's depot
            if (!ld.run(cmd::build_depot(x, y, static_cast<Edge>(entry), level, rail), &id)) return false;
            if (ln.size() > 5 && !ld.run(cmd::set_name(5, id, ln[5]))) return false;
        } else if (k == "stationref") {
            i32 n = 0;
            i32 x = 0;
            i32 y = 0;
            if (!parse_i32(ln[1], n) || n < 1 || n > static_cast<i32>(station_ids.size()) || !station_built[static_cast<std::size_t>(n - 1)]) return ld.fail("stationref refers to an unknown station number");
            if (!parse_i32(ln[2], x) || !parse_i32(ln[3], y) || !world.map.has_tile(x, y)) return ld.fail("stationref needs: station x y");
            Station* st = world.stations.get(station_ids[static_cast<std::size_t>(n - 1)]);
            if (st == nullptr || world.map.tile(x, y).station != pool_index(station_ids[static_cast<std::size_t>(n - 1)]) + 1) return ld.fail("stationref names a tile that is not the station's");
            st->ref_tile = world.map.tile_index(x, y);
        } else if (k == "consist") {
            i32 n = 0;
            if (!parse_i32(ln[1], n) || n < 1 || n > static_cast<i32>(line_ids.size())) return ld.fail("consist refers to an unknown line number");
            std::vector<i32> types;
            for (std::size_t i = 2; i < ln.size(); ++i) {
                const int vt = content->find_vehicle(ln[i]);
                if (vt < 0) return ld.fail("unknown vehicle id");
                types.push_back(vt);
            }
            if (!ld.run(cmd::line_set_consist(line_ids[static_cast<std::size_t>(n - 1)], types))) return false;
        } else if (k == "station") {
            station_ids.push_back(kNoId);
            station_built.push_back(false);
            station_names.emplace_back(ln[1]);
        } else if (k == "platform") {
            i32 n = 0;
            i32 x = 0;
            i32 y = 0;
            i32 axis = 0;
            i32 length = 0;
            if (!parse_i32(ln[1], n) || n < 1 || n > static_cast<i32>(station_ids.size())) return ld.fail("platform refers to an unknown station number");
            if (!parse_i32(ln[2], x) || !parse_i32(ln[3], y) || !axis_from(ln[4], axis) || !parse_i32(ln[5], length)) return ld.fail("platform needs: station x y ns|ew length none|a|b|ab");
            i32 sides = 0;
            const std::string_view sd = ln[6];
            if (sd == "a") sides = kTilePlatformA;
            else if (sd == "b") sides = kTilePlatformB;
            else if (sd == "ab") sides = kTilePlatformA | kTilePlatformB;
            else if (sd != "none") return ld.fail("platform sides must be none, a, b or ab");
            const std::size_t si = static_cast<std::size_t>(n - 1);
            u32 id = kNoId;
            // Along track on a bank or in a cutting the platform takes the track's level.
            bool on_land = true;
            for (i32 i = 0; i < length && on_land; ++i) {
                const i32 tx = x + (axis == kAxisEW ? i : 0);
                const i32 ty = y + (axis == kAxisNS ? i : 0);
                if (!world.map.has_tile(tx, ty)) break;
                const Tile& t = world.map.tile(tx, ty);
                u8 formation = kFormFlat;
                i32 level = 0;
                const bool even = land_formation_of(world.map, tx, ty, formation, level);
                on_land = t.formation == kFormNone ? even : (even && t.formation == formation && t.formation_level == level);
            }
            if (ln.size() > 8 && ln[7] == "guide") { // up on an elevated guideway, at its level
                i32 up = 0;
                if (!parse_i32(ln[8], up)) return ld.fail("platform ... guide needs the guideway's level");
                if (!ld.run(cmd::build_platform(x, y, static_cast<Axis>(axis), length, up, station_ids[si], kLayerGuide), &id)) return false;
                for (i32 i = 0; i < length; ++i) {
                    Tile& t = world.map.tile(x + (axis == kAxisEW ? i : 0), y + (axis == kAxisNS ? i : 0));
                    t.flags = static_cast<u8>((t.flags & ~(kTilePlatformA | kTilePlatformB)) | sides);
                }
            } else if (on_land) {
                if (!ld.run(cmd::build_station(x, y, axis, length, sides, station_ids[si]), &id)) return false;
            } else {
                const Tile& t0 = world.map.tile(x, y);
                if (!ld.run(cmd::build_platform(x, y, static_cast<Axis>(axis), length, t0.formation_level, station_ids[si]), &id)) return false;
                for (i32 i = 0; i < length; ++i) {
                    Tile& t = world.map.tile(x + (axis == kAxisEW ? i : 0), y + (axis == kAxisNS ? i : 0));
                    t.flags = static_cast<u8>((t.flags & ~(kTilePlatformA | kTilePlatformB)) | sides);
                }
            }
            if (!station_built[si]) {
                station_ids[si] = id;
                station_built[si] = true;
                if (!station_names[si].empty() && !ld.run(cmd::set_name(1, id, station_names[si]))) return false;
            }
        } else if (k == "line") {
            u32 id = kNoId;
            i32 speed = 0;
            if (!parse_i32(ln[2], speed)) return ld.fail("line needs: \"name\" speed-limit-mm/s");
            if (!ld.run(cmd::create_line(), &id)) return false;
            if (!ld.run(cmd::set_name(2, id, ln[1])) || !ld.run(cmd::line_set_speed(id, speed))) return false;
            line_ids.push_back(id);
        } else if (k == "stop") {
            i32 n = 0;
            i32 s = 0;
            i32 platform = 0;
            i32 dwell = 0;
            if (!parse_i32(ln[1], n) || n < 1 || n > static_cast<i32>(line_ids.size())) return ld.fail("stop refers to an unknown line number");
            if (!parse_i32(ln[2], s) || s < 1 || s > static_cast<i32>(station_ids.size()) || !station_built[static_cast<std::size_t>(s - 1)]) return ld.fail("stop refers to an unknown station number");
            if (!parse_i32(ln[3], platform) || !parse_i32(ln[4], dwell)) return ld.fail("stop needs: line station platform dwell-ticks");
            if (!ld.run(cmd::line_add_stop(line_ids[static_cast<std::size_t>(n - 1)], station_ids[static_cast<std::size_t>(s - 1)], platform, dwell))) return false;
        } else if (k == "train") {
            i32 n = 0;
            i32 x = 0;
            i32 y = 0;
            i32 off = 0;
            i32 layer = -1;
            i32 piece = -1;
            if (!parse_i32(ln[1], n) || n < 0 || n > static_cast<i32>(line_ids.size())) return ld.fail("train refers to an unknown line number");
            if (!parse_i32(ln[2], x) || !parse_i32(ln[3], y) || !parse_i32(ln[7], off)) return ld.fail("train needs: line x y layer piece fwd|rev offset-mm vehicles...");
            for (int i = 0; i < 4; ++i)
                if (ln[4] == kLayerNames[i]) layer = i;
            for (int i = 0; i < kPieceCount; ++i)
                if (ln[5] == kPieceNames[i]) piece = i;
            if (layer < 0 || piece < 0 || (ln[6] != "fwd" && ln[6] != "rev")) return ld.fail("bad train position");
            u32 id = kNoId;
            if (!ld.run(cmd::create_train(n == 0 ? kNoId : line_ids[static_cast<std::size_t>(n - 1)]), &id)) return false;
            if (ln.size() < 9) return ld.fail("train has no vehicles");
            for (std::size_t i = 8; i < ln.size(); ++i) {
                const int vt = content->find_vehicle(ln[i]);
                if (vt < 0) return ld.fail("unknown vehicle id");
                if (!ld.run(cmd::train_add_vehicle(id, vt))) return false;
            }
            if (!ld.run(cmd::place_train(id, x, y, layer, piece, ln[6] == "rev" ? 1 : 0, off))) return false;
        } else {
            return ld.fail("unknown keyword");
        }
    }
    if (!flush_guide()) return false;
    if (section != Section::None && row != rows_wanted) return ld.fail("data rows missing at the end of the file");
    if (!sized || !have_heights) return text_error(err, 0, "map has no size or no heights");
    town_yards_all(world); // the ground between the towns' buildings (derived from them: not in the file)
    demand_refresh_tables(world); // where their people would go: the demand overlay from the first tick
    world.events.clear();
    for (int i = 0; i < kMaxCompanies; ++i) // the map's own money stands (a 'rules tier' line does not replace it)
        if (map_money[i] >= 0) world.companies[i].money = map_money[i];
    world.undo.clear(); // what a map contains is where the game starts: nothing to take back
    world.undo_seq = 0;
    return true;
}

void map_save_text(const World& world, std::string& out) {
    using namespace mapfile_impl;
    const Map& m = world.map;
    const i32 w = m.width();
    const i32 h = m.height();
    out.clear();
    out += "wbmap 1\n";
    out += "# Waybill map. Format: docs/core/formats.md. Rows of every grid run north to south.\n";
    out += "name ";
    append_quoted(out, m.name);
    out += "\nseed ";
    append_int(out, static_cast<i64>(world.seed));
    out += "\nsize ";
    append_int(out, w);
    out += " ";
    append_int(out, h);
    out += "\ncalendar ";
    append_int(out, world.cal.year);
    out += " ";
    append_int(out, world.cal.day_of_year());
    out += " ";
    append_int(out, world.cal.den);
    if (world.cal.frozen) out += " frozen";
    out += "\n";
    for (int i = 0; i < kMaxCompanies; ++i) {
        const Company& c = world.companies[i];
        if (!c.active) continue;
        out += "company ";
        append_int(out, i);
        out += " ";
        append_quoted(out, c.name);
        out += " ";
        append_int(out, c.money);
        out += c.unlimited ? " unlimited\n" : " limited\n";
    }

    out += "\n# Corner heights in levels (1 level = 1 m): ";
    append_int(out, h + 1);
    out += " rows of ";
    append_int(out, w + 1);
    out += ".\nheights\n";
    for (i32 y = h; y >= 0; --y) {
        out += "r";
        for (i32 x = 0; x <= w; ++x) {
            out += " ";
            append_int(out, m.corner(x, y));
        }
        out += "\n";
    }

    out += "\n# Ground per tile:";
    bool ground_used[static_cast<int>(Ground::Count)] = {};
    for (u32 i = 0; i < m.tile_count(); ++i)
        if (m.tile_at(i).ground < static_cast<u8>(Ground::Count)) ground_used[m.tile_at(i).ground] = true;
    for (int g = 0; g < static_cast<int>(Ground::Count); ++g) {
        if (static_cast<Ground>(g) == Ground::Water) continue;
        if (g > static_cast<int>(Ground::Garden) && !ground_used[g]) continue; // (the kinds of api.md 23.2 only when used: older maps keep their text)
        out += " ";
        out.push_back(ground_code(static_cast<Ground>(g)));
        out += "=";
        out += ground_name(static_cast<Ground>(g));
    }
    out += ". Water tiles show what lies under the water.\nground\n";
    bool any_var = false;
    for (i32 y = h - 1; y >= 0; --y) {
        out += "r ";
        for (i32 x = 0; x < w; ++x) {
            const Tile& t = m.tile(x, y);
            const Ground g = static_cast<Ground>(t.ground);
            out.push_back(g == Ground::Water ? ground_code(Ground::Sand) : ground_code(g));
            any_var = any_var || t.ground_var != 0;
        }
        out += "\n";
    }
    if (any_var) {
        out += "\n# Ground variant per tile, two hex digits: bits 0-1 row direction, 2-3 growth stage, 4-7 tone.\ngroundvar\n";
        static const char digits[] = "0123456789abcdef";
        for (i32 y = h - 1; y >= 0; --y) {
            out += "r ";
            for (i32 x = 0; x < w; ++x) {
                const u8 v = m.tile(x, y).ground_var;
                out.push_back(digits[v >> 4]);
                out.push_back(digits[v & 15]);
            }
            out += "\n";
        }
    }

    out += "\n# water x0 y0 x1 y1 level\n";
    for (i32 y = 0; y < h; ++y) {
        for (i32 x = 0; x < w; ++x) {
            const Tile& t = m.tile(x, y);
            if (t.ground != static_cast<u8>(Ground::Water)) continue;
            i32 x1 = x;
            const bool sea = (t.ground_var & 3u) == 3u; // the sea (wb/water.h kWorkSea): " sea" after the level
            while (x1 + 1 < w && m.tile(x1 + 1, y).ground == static_cast<u8>(Ground::Water) && m.tile(x1 + 1, y).water_level == t.water_level &&
                   ((m.tile(x1 + 1, y).ground_var & 3u) == 3u) == sea)
                ++x1;
            out += "water ";
            append_int(out, x);
            out += " ";
            append_int(out, y);
            out += " ";
            append_int(out, x1);
            out += " ";
            append_int(out, y);
            out += " ";
            append_int(out, t.water_level);
            if (sea) out += " sea";
            out += "\n";
            x = x1;
        }
    }
    bool forest_header = false;
    for (i32 y = 0; y < h; ++y) {
        for (i32 x = 0; x < w; ++x) {
            const Tile& t = m.tile(x, y);
            if (t.forest_type == 0) continue;
            i32 x1 = x;
            while (x1 + 1 < w && m.tile(x1 + 1, y).forest_type == t.forest_type && m.tile(x1 + 1, y).forest_density == t.forest_density) ++x1;
            if (!forest_header) out += "\n# forest x0 y0 x1 y1 tree-id density(0-255)\n";
            forest_header = true;
            out += "forest ";
            append_int(out, x);
            out += " ";
            append_int(out, y);
            out += " ";
            append_int(out, x1);
            out += " ";
            append_int(out, y);
            out += " ";
            out += world.content->objects[t.forest_type - 1u].id;
            out += " ";
            append_int(out, t.forest_density);
            out += "\n";
            x = x1;
        }
    }

    if (world.signalling != 0) out += "\n# With no signals the track from one station to the next is one block.\nrules station_blocks\n";
    if (world.demand_rule == kDemandDestinations) out += "# People and goods go to particular places and change between lines.\nrules destinations\n";
    if (world.tier != 0xFF && world.content->default_tier != world.tier) {
        out += "rules tier ";
        out += world.content->tiers[world.tier].id;
        out += "\n";
    }

    bool road_header = false;
    for (i32 y = 0; y < h; ++y) {
        for (i32 x = 0; x < w; ++x) {
            const Tile& t = m.tile(x, y);
            if (t.road == 0) continue;
            if (!road_header) out += "\n# road x y class edges surface   (class 1 lane 2 street 3 main 4 arterial; edges S1 E2 N4 W8; surface 0 earth 1 gravel 2 setts 3 tarmac 4 marked)\n";
            road_header = true;
            out += "road ";
            append_int(out, x);
            out += " ";
            append_int(out, y);
            out += " ";
            append_int(out, road_class(t.road));
            out += " ";
            append_int(out, road_edges(t.road));
            out += " ";
            append_int(out, road_surface(t.road));
            out += "\n";
        }
    }
    for (std::size_t i = 0; i < world.motorway_plans.size(); ++i) {
        const MotorwayPlan& p = world.motorway_plans[i];
        if (p.state != 0) continue; // a laid one is on the map
        if (i == 0) out += "\n# plan motorway year gen x y ... [interchange hx hy ...]   (the road authority lays it that year)\n";
        out += "plan motorway ";
        append_int(out, p.opens);
        out += " ";
        append_int(out, p.gen);
        for (const auto& q : p.points) {
            out += " ";
            append_int(out, q.first);
            out += " ";
            append_int(out, q.second);
        }
        if (!p.interchanges.empty()) out += " interchange";
        for (const auto& q : p.interchanges) {
            out += " ";
            append_int(out, q.first);
            out += " ";
            append_int(out, q.second);
        }
        out += "\n";
    }
    for (std::size_t i = 0; i < m.road_curves.size(); ++i) {
        const TrackCurve& cv = m.road_curves[i];
        if (i == 0) out += "\n# roadcurve hx hy heading left|right radius_mm   (a big road curve: its corner node, the heading in)\n";
        out += "roadcurve ";
        append_int(out, cv.hx);
        out += " ";
        append_int(out, cv.hy);
        out += " ";
        append_int(out, cv.heading);
        out += cv.turn > 0 ? " right " : " left ";
        append_int(out, cv.radius_mm);
        out += "\n";
    }

    out += "\n# track x y pieces\n";
    for (i32 y = 0; y < h; ++y) {
        for (i32 x = 0; x < w; ++x) {
            const Tile& t = m.tile(x, y);
            if (t.track == 0 || t.depot != 0) continue;
            out += "track ";
            append_int(out, x);
            out += " ";
            append_int(out, y);
            out += " ";
            append_pieces(out, t.track);
            u8 formation = kFormFlat;
            i32 level = 0;
            if (!land_formation_of(m, x, y, formation, level) || formation != t.formation || level != t.formation_level) {
                out += " ";
                out += kFormationNames[form_kind(t.formation) < 10 ? form_kind(t.formation) : 0];
                out += " ";
                append_int(out, t.formation_level);
                if ((t.formation & kFormHalf) != 0) out += ".5";
            }
            out += "\n";
        }
    }
    bool depot_header = false;
    for (u32 i = 0; i < world.depots.slot_count(); ++i) {
        if (!world.depots.alive_at(i)) continue;
        const Depot& d = world.depots.at(i);
        if (!depot_header) out += "\n# depot x y s|e|n|w level \"name\" [maglev]   (the side its track leaves by; maglev: a guideway's)\n";
        depot_header = true;
        out += "depot ";
        append_int(out, m.tile_x(d.tile));
        out += " ";
        append_int(out, m.tile_y(d.tile));
        out += " ";
        out += kEdgeNames[d.entry & 3];
        out += " ";
        append_int(out, m.tile_at(d.tile).formation_level);
        out += " ";
        append_quoted(out, d.name);
        if (rail_of(m.tile_at(d.tile), kLayerSurface) == kRailMaglev) out += " maglev";
        out += "\n";
    }
    for (int pass = 0; pass < 2; ++pass) {
        // Maximal rows of bridge (pass 0) or tunnel (pass 1) tiles with one axis and level.
        for (i32 y = 0; y < h; ++y) {
            for (i32 x = 0; x < w; ++x) {
                const Tile& t = m.tile(x, y);
                const u8 axis = pass == 0 ? t.bridge : t.tunnel;
                const i8 level = pass == 0 ? t.bridge_level : t.tunnel_level;
                if (axis == kAxisNone) continue;
                const i32 dx = axis == kAxisEW ? 1 : 0;
                const i32 dy = axis == kAxisNS ? 1 : 0;
                const auto same = [&](i32 tx, i32 ty) {
                    if (!m.has_tile(tx, ty)) return false;
                    const Tile& o = m.tile(tx, ty);
                    return pass == 0 ? (o.bridge == axis && o.bridge_level == level && o.bridge_kind == t.bridge_kind) : (o.tunnel == axis && o.tunnel_level == level);
                };
                if (same(x - dx, y - dy)) continue;
                i32 n = 1;
                while (same(x + dx * n, y + dy * n)) ++n;
                out += pass == 0 ? "bridge " : "tunnel ";
                append_int(out, x);
                out += " ";
                append_int(out, y);
                out += " ";
                append_int(out, x + dx * (n - 1));
                out += " ";
                append_int(out, y + dy * (n - 1));
                out += " ";
                append_int(out, level);
                out += axis == kAxisNS ? " ns" : " ew";
                if (pass == 0 && t.bridge_kind != 0 && t.bridge_kind < world.content->bridges.size()) {
                    out += " ";
                    out += world.content->bridges[t.bridge_kind].id;
                }
                out += "\n";
            }
        }
    }

    bool rail_header = false;
    for (i32 y = 0; y < h; ++y) {
        for (i32 x = 0; x < w; ++x) {
            const Tile& t = m.tile(x, y);
            if ((t.rail & 0x3F) == 0 || (t.depot != 0 && rail_of(t, kLayerSurface) == kRailMaglev && (t.rail & 0x3C) == 0)) continue; // (a guideway's kind is its own; a maglev depot says so)
            if (!rail_header) out += "\n# rail x y surface deck bore   (track kinds: 0 plain, 1 electrified, 2 high-speed, 3 maglev guideway)\n";
            rail_header = true;
            out += "rail ";
            for (const i64 v : {static_cast<i64>(x), static_cast<i64>(y), static_cast<i64>(rail_of(t, 0)), static_cast<i64>(rail_of(t, 1)), static_cast<i64>(rail_of(t, 2))}) {
                append_int(out, v);
                out += " ";
            }
            out.back() = '\n';
        }
    }
    bool signal_header = false;
    for (i32 y = 0; y < h; ++y) {
        for (i32 x = 0; x < w; ++x) {
            const Tile& t = m.tile(x, y);
            if (t.signals == 0 && t.guide_signals == 0) continue;
            for (int slot = 0; slot < 8; ++slot) { // Tile::signals (surface, deck, bore); the guideway's come after it
                const u32 bits = (t.signals >> (2 * slot)) & 3u;
                if (bits == 0) continue;
                if (!signal_header) out += "\n# signal x y layer piece fwd|rev|both   (fwd faces trains that run south to north, or west to east)\n";
                signal_header = true;
                const int layer = slot < 6 ? 0 : (slot == 6 ? 1 : (slot == 7 ? 2 : 3));
                const Piece piece = slot < 6 ? static_cast<Piece>(slot) : (slot >= 8 ? static_cast<Piece>(slot - 8) : axis_piece(slot == 6 ? t.bridge : t.tunnel));
                out += "signal ";
                append_int(out, x);
                out += " ";
                append_int(out, y);
                out += " ";
                out += kLayerNames[layer];
                out += " ";
                out += kPieceNames[piece];
                out += bits == 1 ? " fwd\n" : (bits == 2 ? " rev\n" : " both\n");
            }
        }
    }

    out += "\n# station \"name\", then its tracks: platform station-number x y ns|ew length sides\n";
    out += "# (sides: a = platform on the west or south side of the track, b = east or north side)\n";
    std::vector<i32> station_number(world.stations.slot_count(), 0);
    i32 next_station = 0;
    for (u32 i = 0; i < world.stations.slot_count(); ++i) {
        if (!world.stations.alive_at(i)) continue;
        const Station& st = world.stations.at(i);
        station_number[i] = ++next_station;
        out += "station ";
        append_quoted(out, st.name);
        out += "\n";
        std::vector<PlatformRun> runs;
        world.station_runs(st, runs);
        for (const PlatformRun& run : runs) {
            const i32 dx = run.axis == kAxisEW ? 1 : 0;
            const i32 dy = run.axis == kAxisNS ? 1 : 0;
            const i32 x0 = m.tile_x(run.first_tile);
            const i32 y0 = m.tile_y(run.first_tile);
            i32 start = 0;
            while (start < run.tiles) {
                const u8 sides = static_cast<u8>(m.tile(x0 + dx * start, y0 + dy * start).flags & (kTilePlatformA | kTilePlatformB));
                i32 n = 1;
                while (start + n < run.tiles && (m.tile(x0 + dx * (start + n), y0 + dy * (start + n)).flags & (kTilePlatformA | kTilePlatformB)) == sides) ++n;
                out += "platform ";
                append_int(out, station_number[i]);
                out += " ";
                append_int(out, x0 + dx * start);
                out += " ";
                append_int(out, y0 + dy * start);
                out += run.axis == kAxisNS ? " ns " : " ew ";
                append_int(out, n);
                out += sides == 0 ? " none" : (sides == kTilePlatformA ? " a" : (sides == kTilePlatformB ? " b" : " ab"));
                if (run.layer == kLayerGuide) { // up on the guideway
                    out += " guide ";
                    append_int(out, m.tile(x0 + dx * start, y0 + dy * start).guide_level);
                }
                out += "\n";
                start += n;
            }
        }
        if (!runs.empty() && st.ref_tile != runs[0].first_tile) { // where distances are measured from
            out += "stationref ";
            append_int(out, station_number[i]);
            out += " ";
            append_int(out, m.tile_x(st.ref_tile));
            out += " ";
            append_int(out, m.tile_y(st.ref_tile));
            out += "\n";
        }
    }

    // Big curves (before the guideway, whose lines lay its curves with it).
    for (std::size_t i = 0; i < m.curves.size(); ++i) {
        const TrackCurve& cv = m.curves[i];
        if (i == 0) out += "\n# curve surface|guide hx hy heading left|right radius_mm   (a big curve: its corner node, the heading in)\n";
        out += "curve ";
        out += kLayerNames[cv.layer & 3];
        out += " ";
        append_int(out, cv.hx);
        out += " ";
        append_int(out, cv.hy);
        out += " ";
        append_int(out, cv.heading);
        out += cv.turn > 0 ? " right " : " left ";
        append_int(out, cv.radius_mm);
        out += "\n";
    }

    // The elevated guideway (after the stations that carry it), then its signals.
    bool guide_header = false;
    for (i32 y = 0; y < h; ++y) {
        for (i32 x = 0; x < w; ++x) {
            const Tile& t = m.tile(x, y);
            if (t.guide == 0 || t.station != 0) continue;
            if (!guide_header) out += "\n# guide x y pieces formation level [pylon]   (an elevated guideway; pylon: one stands on this tile)\n";
            guide_header = true;
            out += "guide ";
            append_int(out, x);
            out += " ";
            append_int(out, y);
            out += " ";
            append_pieces(out, t.guide);
            out += " ";
            out += kFormationNames[form_kind(t.guide_form) < 10 ? form_kind(t.guide_form) : 0];
            out += " ";
            append_int(out, t.guide_level);
            if ((t.guide_form & kFormHalf) != 0) out += ".5";
            if ((t.flags & kTilePylon) != 0) out += " pylon";
            out += "\n";
        }
    }
    for (i32 y = 0; y < h; ++y) {
        for (i32 x = 0; x < w; ++x) {
            const Tile& t = m.tile(x, y);
            for (int p = 0; p < kPieceCount && t.guide_signals != 0; ++p) {
                const u32 bits = (t.guide_signals >> (2 * p)) & 3u;
                if (bits == 0) continue;
                out += "signal ";
                append_int(out, x);
                out += " ";
                append_int(out, y);
                out += " guide ";
                out += kPieceNames[p];
                out += bits == 1 ? " fwd\n" : (bits == 2 ? " rev\n" : " both\n");
            }
        }
    }

    out += "\n# line \"name\" speed-limit-mm/s, then: stop line-number station-number platform dwell-ticks\n";
    std::vector<i32> line_number(world.lines.slot_count(), 0);
    i32 next_line = 0;
    for (u32 i = 0; i < world.lines.slot_count(); ++i) {
        if (!world.lines.alive_at(i)) continue;
        const Line& l = world.lines.at(i);
        line_number[i] = ++next_line;
        out += "line ";
        append_quoted(out, l.name);
        out += " ";
        append_int(out, l.speed_limit_mm_s);
        out += "\n";
        for (const LineStop& s : l.stops) {
            if (!world.stations.valid(s.station)) continue;
            out += "stop ";
            append_int(out, line_number[i]);
            out += " ";
            append_int(out, station_number[pool_index(s.station)]);
            out += " ";
            append_int(out, s.platform);
            out += " ";
            append_int(out, s.dwell_ticks);
            out += "\n";
        }
        if (!l.consist.empty()) {
            out += "consist ";
            append_int(out, line_number[i]);
            for (const u16 v : l.consist) {
                out += " ";
                out += world.content->vehicles[v].id;
            }
            out += "\n";
        }
    }

    out += "\n# train line-number x y layer piece fwd|rev head-offset-mm vehicles (front first)\n";
    for (u32 i = 0; i < world.trains.slot_count(); ++i) {
        if (!world.trains.alive_at(i)) continue;
        const Train& t = world.trains.at(i);
        if (t.state == TrainState::Limbo || t.path.empty()) continue;
        const PieceRef head = t.path[t.head_idx].ref;
        out += "train ";
        append_int(out, world.lines.valid(t.line) ? line_number[pool_index(t.line)] : 0);
        out += " ";
        append_int(out, m.tile_x(ref_tile(head)));
        out += " ";
        append_int(out, m.tile_y(ref_tile(head)));
        out += " ";
        out += kLayerNames[ref_layer(head)];
        out += " ";
        out += kPieceNames[ref_piece(head)];
        out += ref_dir(head) != 0 ? " rev " : " fwd ";
        append_int(out, t.head_off);
        for (const u16 v : t.vehicles) {
            out += " ";
            out += world.content->vehicles[v].id;
        }
        out += "\n";
    }

    bool town_header = false;
    for (u32 i = 0; i < world.towns.slot_count(); ++i) {
        if (!world.towns.alive_at(i)) continue;
        const Town& town = world.towns.at(i);
        if (!town_header) out += "\n# town \"name\" centre-x centre-y   (before the objects: a house joins the nearest town)\n";
        town_header = true;
        out += "town ";
        append_quoted(out, town.name);
        out += " ";
        append_int(out, town.cx);
        out += " ";
        append_int(out, town.cy);
        out += "\n";
    }
    i32 town_number = 0;
    for (u32 i = 0; i < world.towns.slot_count(); ++i) {
        if (!world.towns.alive_at(i)) continue;
        const Town& town = world.towns.at(i);
        ++town_number;
        if (town.plan_roads.empty() && town.plan_blocks.empty() && town.plan_reserves.empty()) continue;
        out += "\n# plan road town# x y class edges opens-at-population | plan block|reserve town# x0 y0 x1 y1 kind\n";
        for (const PlanRoad& p : town.plan_roads) {
            out += "plan road ";
            for (const i64 v : {static_cast<i64>(town_number), static_cast<i64>(p.x), static_cast<i64>(p.y), static_cast<i64>(road_class(p.road)), static_cast<i64>(road_edges(p.road)),
                                static_cast<i64>(p.opens_at)}) {
                append_int(out, v);
                out += " ";
            }
            out.back() = '\n';
        }
        for (int list = 0; list < 2; ++list) {
            for (const PlanArea& a : list == 0 ? town.plan_blocks : town.plan_reserves) {
                out += list == 0 ? "plan block " : "plan reserve ";
                for (const i64 v : {static_cast<i64>(town_number), static_cast<i64>(a.x0), static_cast<i64>(a.y0), static_cast<i64>(a.x1), static_cast<i64>(a.y1)}) {
                    append_int(out, v);
                    out += " ";
                }
                out += list == 0 ? kPlotNames[a.kind < kPlotKinds ? a.kind : 0] : kReserveNames[a.kind < kReserveKinds ? a.kind : 0];
                out += "\n";
            }
        }
    }

    bool industry_header = false;
    for (u32 i = 0; i < world.industries.slot_count(); ++i) {
        if (!world.industries.alive_at(i)) continue;
        const Industry& ind = world.industries.at(i);
        if (!industry_header) out += "\n# industry type-id x y   (its south-west tile; after the towns, so that it takes the nearest one's name)\n";
        industry_header = true;
        out += "industry ";
        out += world.content->industries[ind.type].id;
        out += " ";
        append_int(out, ind.x);
        out += " ";
        append_int(out, ind.y);
        out += "\n";
    }

    // (A town's building may carry two more numbers: the year it went up, and its town's number
    // when that is not the nearest town; docs/core/formats.md. The comment stays as it was, so
    // that maps saved before are unchanged.)
    out += "\n# object id x-mm y-mm rotation variant   (rotation: quarter turns, or q+f with f 64ths of a quarter turn more)\n";
    std::vector<i16> built_of(m.objects.slot_count(), 0);
    std::vector<i32> town_of(m.objects.slot_count(), 0);
    i32 town_n = 0;
    for (u32 s = 0; s < world.towns.slot_count(); ++s) {
        if (!world.towns.alive_at(s)) continue;
        ++town_n;
        for (const House& house : world.towns.at(s).houses) {
            if (m.objects.get(house.object) == nullptr) continue;
            built_of[pool_index(house.object)] = house.built;
            town_of[pool_index(house.object)] = town_n;
        }
    }
    for (u32 i = 0; i < m.objects.slot_count(); ++i) {
        if (!m.objects.alive_at(i)) continue;
        const MapObject& o = m.objects.at(i);
        out += "object ";
        out += world.content->objects[o.type].id;
        out += " ";
        append_int(out, o.x_mm);
        out += " ";
        append_int(out, o.y_mm);
        out += " ";
        append_int(out, o.rot);
        if (o.fine != 0) {
            out += "+";
            append_int(out, o.fine);
        }
        out += " ";
        append_int(out, o.variant);
        if (built_of[i] != 0) { // a town's building: its year, and the town when it is not the nearest within reach
            out += " ";
            append_int(out, built_of[i]);
            const i32 tx = min_of(o.x_mm / kTileMm, m.width() - 1);
            const i32 ty = min_of(o.y_mm / kTileMm, m.height() - 1);
            const u32 nearest = town_nearest(world, tx, ty);
            i32 nearest_n = 0;
            i32 n = 0;
            for (u32 s = 0; s < world.towns.slot_count(); ++s) {
                if (!world.towns.alive_at(s)) continue;
                ++n;
                if (world.towns.id_at(s) == nearest) nearest_n = n;
            }
            if (nearest_n != town_of[i]) {
                out += " ";
                append_int(out, town_of[i]);
            }
        }
        out += "\n";
    }

    const Backdrop& b = m.backdrop;
    if (b.cell_mm > 0) {
        out += "\n# Scenery beyond the map edge: heights in decimetres on a coarse grid.\n";
        out += "# backdrop cell-mm origin-x-mm origin-y-mm width height\nbackdrop ";
        append_int(out, b.cell_mm);
        out += " ";
        append_int(out, b.origin_x_mm);
        out += " ";
        append_int(out, b.origin_y_mm);
        out += " ";
        append_int(out, b.w);
        out += " ";
        append_int(out, b.h);
        out += "\n";
        for (i32 y = b.h - 1; y >= 0; --y) {
            out += "r";
            for (i32 x = 0; x < b.w; ++x) {
                out += " ";
                append_int(out, b.height_dm[static_cast<std::size_t>(y) * static_cast<std::size_t>(b.w) + static_cast<std::size_t>(x)]);
            }
            out += "\n";
        }
        out += "backdropcover\n";
        for (i32 y = b.h - 1; y >= 0; --y) {
            out += "r ";
            for (i32 x = 0; x < b.w; ++x)
                out.push_back(ground_code(static_cast<Ground>(b.cover[static_cast<std::size_t>(y) * static_cast<std::size_t>(b.w) + static_cast<std::size_t>(x)])));
            out += "\n";
        }
    }
    out += "end\n";
}

} // namespace wb
