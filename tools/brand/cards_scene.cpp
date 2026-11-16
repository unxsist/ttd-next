// cards_scene: one save per era with every build-bar item built once, on clear ground near the map's largest
// town, for the build cards' pictures (the working notes, "Build cards"). The player's own commands, planned
// first; nothing runs afterwards (the game runs the world on from the save). Beside the save, a shot list: one
// line per item, "<item id> <year_from> <x m> <y m> <dist m> <bearing>", which tools/brand/cards_script.py turns
// into an interface script (camera on each item, a still each).
//
//   cards_scene --map content/maps/marlvale.wbmap --year 1935 --from 1918 --out cards_1935.wbsave --shots cards_1935.txt
//
// Item ids are the build bar's (UWbUiSubsystem::ApplyReal, WbUiGame.cpp): track, station, depot, signals, upgrade,
// guideway, road, road.stop, road.bay, road.depot, water.canal, water.lock, water.quay, water.shipyard,
// air.airport, land, remove.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "wb/air.h"
#include "wb/command.h"
#include "wb/content.h"
#include "wb/mapfile.h"
#include "wb/region.h"
#include "wb/road.h"
#include "wb/station.h"
#include "wb/text.h"
#include "wb/tool.h"
#include "wb/water.h"
#include "wb/world.h"

using namespace wb;

namespace {

const char* option(int argc, char** argv, const char* name) {
    for (int i = 1; i + 1 < argc; ++i)
        if (std::strcmp(argv[i], name) == 0) return argv[i + 1];
    return nullptr;
}

struct Shot {
    std::string item;
    int year_from = 0;
    double x = 0, y = 0, dist = 0, bearing = 45, pitch = 42;
};

World* g_w = nullptr;
std::vector<u8> g_claim; // tiles taken by an item and its frame
std::vector<u8> g_busy;  // tiles with a building, structure or prop standing on them (allotment sheds do not block)
std::vector<Shot> g_shots;
i32 g_cx = 0, g_cy = 0;

bool claimed(i32 x, i32 y) { return g_claim[size_t(y) * g_w->map.width() + x] != 0; }
void claim(i32 x0, i32 y0, i32 x1, i32 y1, i32 margin) {
    for (i32 y = y0 - margin; y <= y1 + margin; ++y)
        for (i32 x = x0 - margin; x <= x1 + margin; ++x)
            if (g_w->map.has_tile(x, y)) g_claim[size_t(y) * g_w->map.width() + x] = 1;
}

// Clear, nearly level land: no track, road, water, station, depot, building or wood, and the corners within
// `spread` levels of each other.
bool clear(i32 x0, i32 y0, i32 x1, i32 y1, i32 spread = 1, bool allow_trees = false) {
    const Map& m = g_w->map;
    if (!m.has_tile(x0, y0) || !m.has_tile(x1, y1)) return false;
    i32 lo = 1000, hi = -1000;
    for (i32 y = y0; y <= y1; ++y)
        for (i32 x = x0; x <= x1; ++x) {
            if (claimed(x, y) || g_busy[size_t(y) * m.width() + x]) return false;
            const Tile& t = m.tile(x, y);
            if (t.track || t.road || t.station || t.depot || t.bridge || t.tunnel || (t.flags & kTileBlocked)) return false;
            if (water_class(m, x, y) != kWaterNone) return false;
            if (!allow_trees && t.forest_density > 0) return false;
            // open country only: allotments, gardens, parks, orchards and yards carry objects a build would stand among
            const Ground g = static_cast<Ground>(t.ground);
            const bool open = g == Ground::Grass || g == Ground::Meadow || g == Ground::Pasture || g == Ground::FieldCereal || g == Ground::FieldRapeseed
                || g == Ground::FieldRoots || g == Ground::FieldPloughed || g == Ground::FieldMaize || g == Ground::Heath || g == Ground::Scrub;
            if (!allow_trees && !open) return false;
        }
    for (i32 y = y0; y <= y1 + 1; ++y)
        for (i32 x = x0; x <= x1 + 1; ++x) {
            lo = std::min(lo, m.corner(x, y));
            hi = std::max(hi, m.corner(x, y));
        }
    return hi - lo <= spread;
}

// Plan, and build when the plan is clean; `id` gets what was built.
bool build(const Command& c, const char* what, u32* id = nullptr, bool quiet = false) {
    const Plan p = g_w->plan(c);
    if (!p.ok() || (p.items.empty() && p.cost == 0)) {
        if (!quiet && !p.problems.empty()) std::printf("  %s: refused (%d at %d,%d)\n", what, int(p.problems[0].code), p.problems[0].x, p.problems[0].y);
        return false;
    }
    const CmdResult r = g_w->execute(c);
    if (id != nullptr) *id = r.id;
    if (!r.ok()) { std::printf("  %s: failed on execute\n", what); return false; }
    return true;
}

void shoot(const char* item, int year_from, double tx, double ty, double extent_m, double bearing = 45, double pitch = 42) {
    Shot s;
    s.item = item; s.year_from = year_from;
    s.x = tx * 8.0; s.y = ty * 8.0;
    // fov 15 degrees across a 16:10 frame: the item's extent fills about 60 % of the width
    s.dist = std::max(70.0, extent_m / (0.6 * 0.2633));
    s.bearing = bearing;
    s.pitch = pitch;
    g_shots.push_back(s);
    std::printf("  %s (%d): at %.0f,%.0f m, %.0f m away\n", item, year_from, s.x, s.y, s.dist);
}

// Tiles in rings round the town centre, nearest first, from radius r0.
template <class F> bool around(i32 r0, i32 r1, F&& f) {
    for (i32 r = r0; r <= r1; ++r)
        for (i32 y = g_cy - r; y <= g_cy + r; ++y)
            for (i32 x = g_cx - r; x <= g_cx + r; ++x) {
                if (std::max(std::abs(x - g_cx), std::abs(y - g_cy)) != r) continue;
                if (f(x, y)) return true;
            }
    return false;
}

tool::Node west_node(i32 x, i32 y) { return tool::Node{2 * x, 2 * y + 1}; }

bool track_row(i32 x0, i32 x1, i32 y, const char* what) {
    tool::DragOptions o;
    return build(tool::drag_track(g_w->map, *g_w->content, west_node(x0, y), west_node(x1 + 1, y), o), what, nullptr, true);
}

} // namespace

int main(int argc, char** argv) {
    const char* map_path = option(argc, argv, "--map");
    const char* out = option(argc, argv, "--out");
    const char* shots_path = option(argc, argv, "--shots");
    const char* content_dir = option(argc, argv, "--content");
    if (map_path == nullptr || out == nullptr || shots_path == nullptr || option(argc, argv, "--year") == nullptr) {
        std::printf("usage: cards_scene --map <file.wbmap> --year <y> --from <era year> --out <file.wbsave> --shots <file.txt>\n");
        return 2;
    }
    const i32 year = std::atoi(option(argc, argv, "--year"));
    const i32 from = option(argc, argv, "--from") ? std::atoi(option(argc, argv, "--from")) : year;
    std::string err, text;
    ContentPtr content = load_content_dir(content_dir != nullptr ? content_dir : "content", &err);
    World w;
    if (std::strncmp(map_path, "region:", 7) == 0) {
        // region:<size>:<seed>: the region generator's land, made in the card's year (the international airport needs
        // kilometres of open land)
        RegionParams rp;
        rp.size = std::atoi(map_path + 7);
        rp.seed = std::strtoull(std::strchr(map_path + 7, ':') ? std::strchr(map_path + 7, ':') + 1 : "3", nullptr, 10);
        rp.year = year;
        if (content == nullptr || !generate_region(rp, content, w, nullptr, &err)) { std::printf("region: %s\n", err.c_str()); return 1; }
    } else {
        if (content == nullptr || !read_file(map_path, text)) { std::printf("cannot load: %s\n", err.c_str()); return 1; }
        if (!map_load_text(w, content, text, &err)) { std::printf("map: %s\n", err.c_str()); return 1; }
    }
    g_w = &w;
    w.companies[0].unlimited = true;
    w.execute(cmd::set_calendar_date(year, 150));
    g_claim.assign(size_t(w.map.width()) * w.map.height(), 0);
    g_busy.assign(g_claim.size(), 0);
    for (u32 i = 0; i < w.map.objects.slot_count(); ++i) {
        if (!w.map.objects.alive_at(i)) continue;
        const MapObject& o = w.map.objects.at(i);
        const ObjectType& ot = w.content->objects[o.type];
        if ((ot.flags & kObjEdge) != 0 || ot.category == ObjCategory::Nature || ot.category == ObjCategory::Life) continue;
        const i32 tx = o.x_mm / 8000, ty = o.y_mm / 8000;
        if (w.map.has_tile(tx, ty)) g_busy[size_t(ty) * w.map.width() + tx] = 1;
    }
    // the largest town: the game's opening camera looks at it, and only near it are paths and wear drawn
    const Town* big = nullptr;
    for (u32 i = 0; i < w.towns.slot_count(); ++i)
        if (w.towns.alive_at(i) && (big == nullptr || w.towns.at(i).population > big->population)) big = &w.towns.at(i);
    if (big == nullptr) { std::printf("no town\n"); return 1; }
    g_cx = big->cx; g_cy = big->cy;
    std::printf("cards %d (era from %d): around %s at %d,%d, map %dx%d\n", year, from, big->name.c_str(), g_cx, g_cy, w.map.width(), w.map.height());
    // the town's own middle stays in every frame's background, not under a build
    claim(g_cx - 6, g_cy - 6, g_cx + 6, g_cy + 6, 0);
    int made = 0, missed = 0;
    auto note = [&](bool ok, const char* item) { if (ok) ++made; else { ++missed; std::printf("  %s: NO SITE\n", item); } };

    const bool only_air = option(argc, argv, "--only-air") != nullptr; // the airports alone (a bigger map)
    if (!only_air) {
    // ---- rail ----
    note(around(10, 90, [&](i32 x, i32 y) { // station: an island of two platform roads on a short line
        if (!clear(x, y - 1, x + 17, y + 2)) return false;
        if (!track_row(x, x + 17, y, "station track") ) return false;
        if (!track_row(x, x + 17, y + 1, "station track 2")) { w.execute(cmd::undo()); return false; }
        u32 st = kNoId;
        if (!build(tool::platform(w.map, x + 6, y, kAxisEW, 6), "platform", &st)) { w.execute(cmd::undo()); w.execute(cmd::undo()); return false; }
        build(tool::platform(w.map, x + 6, y + 1, kAxisEW, 6, st), "platform 2");
        claim(x, y - 1, x + 17, y + 2, 4);
        shoot("station", from, x + 9.0, y + 1.0, 50.0);
        return true;
    }), "station");
    note(around(10, 90, [&](i32 x, i32 y) { // depot: a shed at the end of a short line
        if (!clear(x, y, x + 9, y)) return false;
        if (!track_row(x + 1, x + 9, y, "depot track")) return false;
        if (!build(tool::depot(w.map, x, y, kEdgeE), "depot")) { w.execute(cmd::undo()); return false; }
        claim(x, y, x + 9, y, 4);
        shoot("depot", from, x + 2.0, y + 0.5, 30.0);
        return true;
    }), "depot");
    note(around(10, 90, [&](i32 x, i32 y) { // track: a line with a big curve
        if (!clear(x, y, x + 15, y + 8, 2)) return false;
        tool::DragOptions o;
        o.curve_radius_m = 0;
        if (!build(tool::drag_track(w.map, *w.content, west_node(x, y), tool::Node{2 * (x + 15), 2 * (y + 8) + 1}, o), "track", nullptr, true)) return false;
        claim(x, y, x + 15, y + 8, 3);
        shoot("track", from, x + 8.0, y + 4.5, 66.0);
        return true;
    }), "track");
    note(around(10, 90, [&](i32 x, i32 y) { // signals: a straight line with signals every four tiles
        if (!clear(x, y, x + 13, y)) return false;
        if (!track_row(x, x + 13, y, "signal track")) return false;
        if (!build(tool::signals_along(w.map, west_node(x, y), west_node(x + 14, y), 4, true), "signals")) { w.execute(cmd::undo()); return false; }
        claim(x, y, x + 13, y, 4);
        i32 sx = x + 7;
        for (i32 k = 3; k <= 10; ++k) if (w.map.tile(x + k, y).signals != 0) { sx = x + k; break; }
        shoot("signals", from, sx + 0.5, y + 0.5, 20.0);
        return true;
    }), "signals");
    note(around(10, 90, [&](i32 x, i32 y) { // upgrade: track wired for electric trains
        if (!clear(x, y, x + 13, y)) return false;
        if (!track_row(x, x + 13, y, "wired track")) return false;
        if (!build(tool::rail_along(w.map, west_node(x, y), west_node(x + 14, y), kRailElectric), "wires")) { w.execute(cmd::undo()); return false; }
        claim(x, y, x + 13, y, 4);
        shoot("upgrade", std::max(from, 1895), x + 7.0, y + 0.5, 24.0);
        return true;
    }), "upgrade");
    if (year >= 2008) {
        note(around(12, 120, [&](i32 x, i32 y) { // guideway: elevated maglev on pylons
            if (!clear(x, y, x + 21, y + 1, 3, true)) return false;
            tool::DragOptions o;
            o.rail = kRailMaglev; o.elevated = true;
            if (!build(tool::drag_track(w.map, *w.content, west_node(x, y), west_node(x + 22, y), o), "guideway", nullptr, true)) return false;
            claim(x, y, x + 21, y + 1, 4);
            shoot("guideway", 2008, x + 11.0, y + 0.5, 64.0);
            return true;
        }), "guideway");
    }
    // ---- road ----
    note(around(10, 90, [&](i32 x, i32 y) { // road: a main road with a bend
        if (!clear(x, y, x + 13, y + 7, 2)) return false;
        tool::RoadDragOptions o;
        o.cls = kRoadMain;
        if (!build(tool::drag_road(w.map, tool::Node{2 * x, 2 * y + 1}, tool::Node{2 * (x + 14), 2 * (y + 7) + 1}, o), "road", nullptr, true)) return false;
        claim(x, y, x + 13, y + 7, 3);
        shoot("road", from, x + 7.5, y + 2.0, 48.0);
        return true;
    }), "road");
    // the stops and the road depot in the town's streets: a straight street tile with clear land beside it
    auto street_site = [&](i32 x, i32 y, bool need_free_side, i32& fx, i32& fy) {
        const Map& m = w.map;
        if (!m.has_tile(x, y) || claimed(x, y)) return false;
        const Tile& t = m.tile(x, y);
        const u8 e = road_edges(t.road);
        if (road_class(t.road) < kRoadStreet || road_class(t.road) > kRoadMain || !(e == 5 || e == 10) || t.track || t.station) return false;
        for (i32 k = -2; k <= 2; ++k) { // straight for a few tiles each way
            const i32 ax = e == 5 ? x : x + k, ay = e == 5 ? y + k : y;
            if (!m.has_tile(ax, ay) || road_edges(m.tile(ax, ay).road) != e) return false;
        }
        if (!need_free_side) { fx = x; fy = y; return true; }
        for (int side : {1, -1}) {
            const i32 sx = e == 5 ? x + side : x, sy = e == 5 ? y : y + side;
            if (clear(sx, sy, sx, sy)) { fx = sx; fy = sy; return true; }
        }
        return false;
    };
    note(around(3, 60, [&](i32 x, i32 y) { // road.stop: a bus stop on the street
        i32 fx, fy;
        if (!street_site(x, y, false, fx, fy)) return false;
        if (!build(tool::road_stop(w.map, fx, fy, false), "bus stop", nullptr, true)) return false;
        claim(fx, fy, fx, fy, 3);
        shoot("road.stop", from, fx + 0.5, fy + 0.5, 17.0);
        return true;
    }), "road.stop");
    note(around(3, 60, [&](i32 x, i32 y) { // road.bay: a lorry bay beside the street
        i32 fx, fy;
        if (!street_site(x, y, true, fx, fy)) return false;
        if (!build(tool::road_stop(w.map, fx, fy, true), "lorry bay", nullptr, true)) return false;
        claim(fx, fy, fx, fy, 3);
        shoot("road.bay", from, fx + 0.5, fy + 0.5, 21.0);
        return true;
    }), "road.bay");
    note(around(3, 60, [&](i32 x, i32 y) { // road.depot: a garage opening onto the street
        i32 fx, fy;
        if (!street_site(x, y, true, fx, fy)) return false;
        if (!build(tool::road_depot(w.map, fx, fy), "road depot", nullptr, true)) return false;
        claim(fx, fy, fx, fy, 3);
        shoot("road.depot", from, fx + 0.5, fy + 0.5, 21.0);
        return true;
    }), "road.depot");
    // ---- water: the river nearest the town ----
    auto by_water = [&](i32 x, i32 y) { return w.map.has_tile(x, y) && water_class(w.map, x, y) == kWaterRiver && !claimed(x, y); };
    note(around(2, 160, [&](i32 x, i32 y) { // water.quay: a quay of four tiles on the river bank
        if (!by_water(x, y)) return false;
        for (i32 r = 0; r < 4; ++r) {
            const i32 lx = x - kEdgeDx[r], ly = y - kEdgeDy[r]; // the land tile whose front (edge r) is this water
            if (!w.map.has_tile(lx, ly) || claimed(lx, ly)) continue;
            if (build(cmd::build_quay(lx, ly, r, 4, -2), "quay", nullptr, true)) {
                claim(lx - 3, ly - 3, lx + 3, ly + 3, 2);
                shoot("water.quay", from, lx + 0.5 + (r == 0 || r == 2 ? 1.5 : 0.0), ly + 0.5 + (r == 1 || r == 3 ? 1.5 : 0.0), 32.0);
                return true;
            }
        }
        return false;
    }), "water.quay");
    note(around(2, 160, [&](i32 x, i32 y) { // water.shipyard
        if (!by_water(x, y)) return false;
        for (i32 dy = -2; dy <= 2; ++dy)
            for (i32 dx = -2; dx <= 2; ++dx)
                for (i32 r = 0; r < 4; ++r) {
                    if (claimed(x + dx, y + dy)) continue;
                    if (build(cmd::build_shipyard(x + dx, y + dy, r), "shipyard", nullptr, true)) {
                        claim(x + dx - 3, y + dy - 3, x + dx + 3, y + dy + 3, 2);
                        shoot("water.shipyard", from, x + dx + 0.5, y + dy + 0.5, 30.0);
                        return true;
                    }
                }
        return false;
    }), "water.shipyard");
    note(around(2, 160, [&](i32 x, i32 y) { // water.canal: off the river, straight across level land
        if (!by_water(x, y)) return false;
        for (i32 r = 0; r < 4; ++r) {
            const i32 dx = -kEdgeDx[r], dy = -kEdgeDy[r];
            const i32 x0 = x + dx, y0 = y + dy, x1 = x + dx * 10, y1 = y + dy * 10;
            if (!clear(std::min(x0, x1), std::min(y0, y1), std::max(x0, x1), std::max(y0, y1), 1, true)) continue;
            if (build(tool::drag_canal(w.map, *w.content, x0, y0, x1, y1), "canal", nullptr, true)) {
                claim(std::min(x0, x1), std::min(y0, y1), std::max(x0, x1), std::max(y0, y1), 3);
                shoot("water.canal", from, (x0 + x1) / 2.0 + 0.5, (y0 + y1) / 2.0 + 0.5, 56.0);
                return true;
            }
        }
        return false;
    }), "water.canal");
    note(around(2, 200, [&](i32 x, i32 y) { // water.lock: a canal off the river that climbs the land, its lock where it rises
        if (!by_water(x, y)) return false;
        for (i32 r = 0; r < 4; ++r) {
            const i32 dx = -kEdgeDx[r], dy = -kEdgeDy[r];
            const i32 x0 = x + dx, y0 = y + dy, x1 = x + dx * 14, y1 = y + dy * 14;
            if (!w.map.has_tile(x1, y1)) continue;
            bool free = true;
            for (i32 k = 1; k <= 14 && free; ++k) {
                const i32 tx = x + dx * k, ty = y + dy * k;
                const Tile& t = w.map.tile(tx, ty);
                free = !claimed(tx, ty) && !t.track && !t.road && !t.station && !t.depot && !(t.flags & kTileBlocked) && water_class(w.map, tx, ty) == kWaterNone;
            }
            if (!free) continue;
            const Command c = tool::drag_waterway(w.map, *w.content, x0, y0, x1, y1);
            const Plan p = w.plan(c);
            bool has_lock = false;
            for (const PlanItem& it : p.items) has_lock |= it.what == PlanWhat::Lock;
            if (!has_lock || !build(c, "waterway", nullptr, true)) continue;
            // the lock's tiles: the frame looks at the middle of the climb
            double lx = 0, ly = 0; int n = 0;
            for (const PlanItem& it : p.items) if (it.what == PlanWhat::Lock) { lx += it.x; ly += it.y; ++n; }
            claim(std::min(x0, x1), std::min(y0, y1), std::max(x0, x1), std::max(y0, y1), 3);
            shoot("water.lock", from, lx / n + 0.5, ly / n + 0.5, 36.0);
            return true;
        }
        return false;
    }), "water.lock");
    } // only_air
    const i32 air_spread = option(argc, argv, "--air-spread") ? std::atoi(option(argc, argv, "--air-spread")) : 2;
    // ---- air: the airports of this era (each its own card, from the layout's year) ----
    for (i32 a = 0; a < i32(w.content->airports.size()); ++a) {
        const AirportLayout& L = w.content->airports[size_t(a)];
        const char* want = option(argc, argv, "--airports"); // the layouts this era's save shows, by id, comma-separated
        if (L.year_from > year || want == nullptr || std::strstr(want, L.id.c_str()) == nullptr) continue;
        i32 rot = 0, wd = L.w, ht = L.h;
        note(around(16, std::max(w.map.width(), w.map.height()) / (only_air ? 2 : 1), [&](i32 x, i32 y) {
            for (rot = 0; rot < 2; ++rot) {
                airport_extent(L, rot, wd, ht);
                if (!clear(x, y, x + wd - 1, y + ht - 1, air_spread, true)) continue;
                if (build(cmd::build_airport(x, y, rot, a, -2), "airport", nullptr, true)) break;
            }
            if (rot == 2) return false;
            claim(x, y, x + wd - 1, y + ht - 1, 4);
            // framed on the hangar and the buildings by it, with a stretch of the runway (the whole of a big airport
            // is kilometres across: a speck on a card)
            double fx = x + wd / 2.0, fy = y + ht / 2.0;
            if (!L.objects.empty()) {
                double sx = 0, sy = 0; int n = 0;
                for (const AirportObject& o : L.objects) {
                    if (o.asset.find("terminal") == std::string::npos && o.asset.find("shed") == std::string::npos) continue;   // the terminal (the airfield: its shed)
                    i32 mx = 0, my = 0;
                    airport_to_map(L, rot, o.x, o.y, mx, my);
                    sx += x + mx + 0.5; sy += y + my + 0.5; ++n;
                }
                if (n > 0) { fx = sx / n; fy = sy / n; }
            }
            std::printf("  %s: %dx%d tiles at %d,%d\n", L.id.c_str(), wd, ht, x, y);
            shoot("air.airport", L.year_from, fx, fy, L.year_from < 1950 ? 90.0 : 120.0);
            return true;
        }), L.id.c_str());
    }
    if (!only_air) {
    // ---- in every mode ----
    note(around(10, 90, [&](i32 x, i32 y) { // land: a raised platform of land with its slopes
        if (!clear(x, y, x + 15, y + 15, 1)) return false;
        for (i32 k = 0; k < 6; ++k)   // a knoll twenty-four metres high, four metres a tile on its slopes
            for (i32 twice = 0; twice < 4; ++twice)
                for (i32 cy = y + 2 + k; cy <= y + 14 - k; ++cy)
                    for (i32 cx = x + 2 + k; cx <= x + 14 - k; ++cx) build(cmd::shape_land(cx, cy, 1, 0), "land", nullptr, k > 0 || twice > 0 || cy > y + 2);
        std::printf("  land: corner %d,%d at %d, the foot at %d\n", x + 8, y + 8, w.map.corner(x + 8, y + 8), w.map.corner(x, y));
        claim(x, y, x + 15, y + 15, 3);
        shoot("land", from, x + 8.0, y + 8.0, 110.0, 45, 24);
        return true;
    }), "land");
    note(around(28, 120, [&](i32 x, i32 y) { // remove: a line with a stretch taken up (buffer stops face across the gap)
        if (!clear(x, y, x + 15, y)) return false;
        if (!track_row(x, x + 15, y, "track to remove")) return false;
        tool::DragOptions o;
        if (!build(tool::drag_remove(w.map, west_node(x + 7, y), west_node(x + 9, y), o), "remove")) { w.execute(cmd::undo()); return false; }
        { std::string row; for (i32 k = 0; k < 16; ++k) row += w.map.tile(x + k, y).track ? '=' : '.'; std::printf("  remove: row %s at %d,%d\n", row.c_str(), x, y); }
        claim(x, y, x + 15, y, 4);
        shoot("remove", from, x + 8.0, y + 0.5, 26.0);
        return true;
    }), "remove");

    } // only_air
    std::vector<u8> bytes;
    w.save_snapshot(bytes);
    if (!write_file(out, bytes.data(), bytes.size())) { std::printf("cannot write %s\n", out); return 1; }
    std::string s;
    for (const Shot& sh : g_shots) {
        char line[256];
        std::snprintf(line, sizeof line, "%s %d %.1f %.1f %.1f %.1f %.1f\n", sh.item.c_str(), sh.year_from, sh.x, sh.y, sh.dist, sh.bearing, sh.pitch);
        s += line;
    }
    write_file(shots_path, s.data(), s.size());
    std::printf("wrote %s (%zu bytes) and %s: %d items, %d without a site\n", out, bytes.size(), shots_path, made, missed);
    return missed == 0 ? 0 : 3;
}
