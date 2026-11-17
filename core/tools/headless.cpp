// wb_headless: runs the simulation without any graphics.
//
//   wb_headless run <map.wbmap> [ticks] [--content dir]     load a map, run it, print hash and timing
//   wb_headless replay <file.wbreplay> [--content dir] [--map file.wbmap] [--bless]
//                                                           check a replay's hashes, or rewrite them
//   wb_headless hash <map.wbmap>                            print the state hash of a freshly loaded map
//   wb_headless towns <map.wbmap> [--to year] [--pace ticks-per-year] [--every years] [--save file]
//                     [--advance [--service per-mille] [--then years]]
//                                                           the county without the player: its towns
//                                                           decade by decade (docs/core/api.md 17.5)
//   wb_headless joins <file.wbsave> --at x,y [--radius m] [--most n] [--content dir]
//                                                           examples of every kind of road and track join near a point
//   wb_headless tiles <file.wbsave> --box x0,y0,x1,y1    track, big curves' tiles, forest and town buildings in a box
//   wb_headless depots <file.wbsave> [--seconds s] [--content dir]   every train sent to a depot: which is in one soonest
//   wb_headless water <file.wbsave> [--content dir]         a saved game's waterways: locks, quays, shipyards and
//                                                           every ship with the water it floats on (map metres)
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "wb/command.h"
#include "wb/api.h"
#include "wb/mapfile.h"
#include "wb/replay.h"
#include "wb/road.h"
#include "wb/track.h"
#include "wb/track_curve.h"
#include "wb/text.h"
#include "wb/water.h"
#include "wb/world.h"

namespace {

std::string dir_of(const std::string& path) {
    const std::size_t slash = path.find_last_of('/');
    return slash == std::string::npos ? "." : path.substr(0, slash);
}

const char* option(int argc, char** argv, const char* name) {
    for (int i = 2; i + 1 < argc; ++i)
        if (std::strcmp(argv[i], name) == 0) return argv[i + 1];
    return nullptr;
}

bool flag(int argc, char** argv, const char* name) {
    for (int i = 2; i < argc; ++i)
        if (std::strcmp(argv[i], name) == 0) return true;
    return false;
}

void print_hash(const char* label, wb::u64 h) {
    std::string hex;
    wb::append_hex_u64(hex, h);
    std::printf("%s %s\n", label, hex.c_str());
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 3) {
        std::fprintf(stderr, "usage: wb_headless run|hash <map.wbmap> [ticks]   |   wb_headless replay <file.wbreplay> [--bless]\n");
        return 2;
    }
    const std::string mode = argv[1];
    const std::string file = argv[2];
    const char* content_opt = option(argc, argv, "--content");
    const std::string content_dir = content_opt != nullptr ? content_opt : dir_of(file) + "/..";
    std::string err;
    const wb::ContentPtr content = wb::load_content_dir(content_dir.c_str(), &err);
    if (content == nullptr) {
        std::fprintf(stderr, "%s\n", err.c_str());
        return 1;
    }
    std::string text;
    if (!wb::read_file(file.c_str(), text)) {
        std::fprintf(stderr, "cannot read %s\n", file.c_str());
        return 1;
    }
    if (mode == "joins") { // where roads and track meet other pieces: examples of every kind of join near a point
        wb::Sim sim(content);
        auto loaded_box = std::make_unique<wb::World>(); // a .wbmap (text) is read as a map (on the heap: a World is big)
        wb::World& loaded = *loaded_box;
        const wb::World* wp = nullptr;
        if (file.size() > 6 && file.compare(file.size() - 6, 6, ".wbmap") == 0) {
            if (!wb::map_load_text(loaded, content, text, &err)) {
                std::fprintf(stderr, "%s: %s\n", file.c_str(), err.c_str());
                return 1;
            }
            wp = &loaded;
        } else {
            if (!sim.load_state(reinterpret_cast<const wb::u8*>(text.data()), text.size(), &err)) {
                std::fprintf(stderr, "%s: %s\n", file.c_str(), err.c_str());
                return 1;
            }
            wp = &sim.world();
        }
        const wb::Map& m = wp->map;
        double cx = 0, cy = 0, r = 1500;
        if (const char* at = option(argc, argv, "--at"); at != nullptr) std::sscanf(at, "%lf,%lf", &cx, &cy);
        if (const char* rr = option(argc, argv, "--radius"); rr != nullptr) r = std::atof(rr);
        const int most = option(argc, argv, "--most") ? std::atoi(option(argc, argv, "--most")) : 10;
        struct Hit { double d; double x, y; std::string what; };
        std::vector<std::vector<Hit>> kinds(21);
        static const char* const names[21] = {"level crossing", "road bridge end", "tile road deck end", "dead end", "junction beside a chord",
                                              "junction on a slope", "road class/surface change", "road on a slope (corners differ)", "slip link end",
                                              "motorway", "rail bridge end", "tunnel portal", "station end", "points", "diamond crossing",
                                              "diagonal track meets straight", "track formation rising", "junction beside junction", "road curve", "track curve", "street broken by a gap (dead ends back to back)"};
        const auto add = [&](int k, double x, double y, const std::string& what) {
            const double d = std::hypot(x - cx, y - cy);
            if (d <= r) kinds[k].push_back({d, x, y, what});
        };
        const int x0 = std::max(1, static_cast<int>((cx - r) / 8)), x1 = std::min(m.width() - 2, static_cast<int>((cx + r) / 8));
        const int y0 = std::max(1, static_cast<int>((cy - r) / 8)), y1 = std::min(m.height() - 2, static_cast<int>((cy + r) / 8));
        const auto ends_of = [](wb::u8 track) { int n[4] = {0, 0, 0, 0}; for (int p = 0; p < wb::kPieceCount; ++p) if (track & (1u << p)) { ++n[wb::kPieceEndA[p]]; ++n[wb::kPieceEndB[p]]; } return n[0] > 1 || n[1] > 1 || n[2] > 1 || n[3] > 1; };
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x) {
                const wb::Tile& t = m.tile(x, y);
                const double mx = x * 8.0 + 4, my = y * 8.0 + 4;
                char b[160];
                const int cls = wb::road_class(t.road), arms = wb::road_arm_count(t.road);
                const bool sloped = m.tile_low(x, y) != m.tile_high(x, y);
                if (cls != 0 && t.track != 0) { std::snprintf(b, sizeof b, "road %x track %x", t.road, t.track); add(0, mx, my, b); }
                if (cls != 0 && (t.flags & wb::kTileRoadDeck) != 0)
                    for (int e = 0; e < 4; ++e) {
                        const wb::Tile& n = m.tile(x + wb::kEdgeDx[e], y + wb::kEdgeDy[e]);
                        if ((t.road & (1u << e)) && (n.flags & wb::kTileRoadDeck) == 0) { std::snprintf(b, sizeof b, "edge %d level %d", e, t.bridge_level); add(2, mx, my, b); }
                    }
                if (cls != 0 && arms == 1) {
                    const int e = wb::road_first_arm(t.road & 0xF);
                    std::snprintf(b, sizeof b, "cls %d arm %d ground %d yard %d", cls, e, t.ground, t.yard);
                    add(3, mx, my, b);
                    // Another dead end on the same line beyond a short gap, its road going on the other way: a street broken in two.
                    for (int k = 2; k <= 5; ++k) {
                        const int gx = x - wb::kEdgeDx[e] * k, gy = y - wb::kEdgeDy[e] * k;
                        if (!m.has_tile(gx, gy)) break;
                        const wb::u16 g = m.tile(gx, gy).road;
                        if (wb::road_class(g) == 0) continue;
                        if (wb::road_arm_count(g) == 1 && wb::road_first_arm(g & 0xF) == ((e + 2) & 3) && (gx > x || gy > y)) {
                            const wb::Tile& mid = m.tile(x - wb::kEdgeDx[e], y - wb::kEdgeDy[e]);
                            const int mx2 = x - wb::kEdgeDx[e], my2 = y - wb::kEdgeDy[e];
                            std::snprintf(b, sizeof b, "to (%d, %d), %d tiles between; next (%d, %d): water %d track %x station %d flags %x ground %d low %d high %d form %d owner %d",
                                          gx, gy, k - 1, mx2, my2, wb::is_water(mid) ? 1 : 0, mid.track, mid.station, mid.flags, mid.ground, m.tile_low(mx2, my2), m.tile_high(mx2, my2), mid.formation, mid.owner);
                            std::string plan;
                            for (wb::u32 ti = 0; ti < (*wp).towns.slot_count(); ++ti) {
                                if (!(*wp).towns.alive_at(ti)) continue;
                                for (const wb::PlanRoad& pr : (*wp).towns.at(ti).plan_roads)
                                    if (pr.x == mx2 && pr.y == my2) { char q[96]; std::snprintf(q, sizeof q, "; planned (town %u, opens at %u people, now %u)", ti, pr.opens_at, (*wp).towns.at(ti).population); plan = q; }
                            }
                            add(1 + 19, mx, my, b + plan);
                        }
                        break;
                    }
                }
                if (cls != 0 && arms >= 3) {
                    for (int e = 0; e < 4; ++e) {
                        if ((t.road & (1u << e)) == 0) continue;
                        const wb::u16 n = m.tile(x + wb::kEdgeDx[e], y + wb::kEdgeDy[e]).road;
                        const int ne = wb::road_edges(n);
                        if (wb::road_arm_count(n) == 2 && ne != 5 && ne != 10) { std::snprintf(b, sizeof b, "arm %d to a chord", e); add(4, mx, my, b); }
                        if (wb::road_arm_count(n) >= 3) { std::snprintf(b, sizeof b, "arm %d", e); add(17, mx, my, b); }
                    }
                    if (sloped) { std::snprintf(b, sizeof b, "low %d high %d", m.tile_low(x, y), m.tile_high(x, y)); add(5, mx, my, b); }
                }
                if (cls != 0 && arms == 2) {
                    for (int e = 0; e < 2; ++e) { // E and S neighbours only (each pair once)
                        const int ed = e == 0 ? 1 : 0;
                        if ((t.road & (1u << ed)) == 0) continue;
                        const wb::u16 n = m.tile(x + wb::kEdgeDx[ed], y + wb::kEdgeDy[ed]).road;
                        if (wb::road_class(n) != 0 && wb::road_arm_count(n) == 2 && (wb::road_class(n) != cls || wb::road_surface(n) != wb::road_surface(t.road))) {
                            std::snprintf(b, sizeof b, "%d/%d to %d/%d", cls, wb::road_surface(t.road), wb::road_class(n), wb::road_surface(n)); add(6, mx, my, b);
                        }
                    }
                    if (sloped) { std::snprintf(b, sizeof b, "edges %d low %d high %d", wb::road_edges(t.road), m.tile_low(x, y), m.tile_high(x, y)); add(7, mx, my, b); }
                }
                if (cls == 5) add(9, mx, my, "motorway");
                if (t.bridge != wb::kAxisNone)
                    for (int e = 0; e < 4; ++e) {
                        const wb::Tile& n = m.tile(x + wb::kEdgeDx[e], y + wb::kEdgeDy[e]);
                        if (n.bridge == wb::kAxisNone && (((t.bridge == wb::kAxisNS) && (e == 0 || e == 2)) || ((t.bridge == wb::kAxisEW) && (e == 1 || e == 3)))) { std::snprintf(b, sizeof b, "edge %d level %d", e, t.bridge_level); add(10, mx, my, b); }
                    }
                if (t.tunnel != wb::kAxisNone)
                    for (int e = 0; e < 4; ++e) {
                        const wb::Tile& n = m.tile(x + wb::kEdgeDx[e], y + wb::kEdgeDy[e]);
                        if (n.tunnel == wb::kAxisNone && (((t.tunnel == wb::kAxisNS) && (e == 0 || e == 2)) || ((t.tunnel == wb::kAxisEW) && (e == 1 || e == 3)))) { std::snprintf(b, sizeof b, "edge %d level %d", e, t.tunnel_level); add(11, mx, my, b); }
                    }
                if (t.station != 0 && t.track != 0)
                    for (int e = 0; e < 4; ++e) {
                        const wb::Tile& n = m.tile(x + wb::kEdgeDx[e], y + wb::kEdgeDy[e]);
                        if (n.station == 0 && n.track != 0) { std::snprintf(b, sizeof b, "edge %d", e); add(12, mx, my, b); }
                    }
                if (t.track != 0 && ends_of(t.track)) {
                    const bool diamond = (t.track & 3) == 3 || (t.track & 0x3C) == 0x3C || ((t.track & 0x0C) == 0x0C && false);
                    std::snprintf(b, sizeof b, "track %x", t.track);
                    add(diamond ? 14 : 13, mx, my, b);
                } else if (t.track == 3 || t.track == ((1 << 2) | (1 << 4)) || t.track == ((1 << 3) | (1 << 5))) { std::snprintf(b, sizeof b, "track %x", t.track); add(14, mx, my, b); }
                if (t.track != 0 && (t.track & 3) == 0)
                    for (int e = 0; e < 4; ++e) {
                        const wb::Tile& n = m.tile(x + wb::kEdgeDx[e], y + wb::kEdgeDy[e]);
                        bool mine = false;
                        for (int p = 0; p < wb::kPieceCount; ++p) if ((t.track & (1u << p)) && (wb::kPieceEndA[p] == e || wb::kPieceEndB[p] == e)) mine = true;
                        if (mine && (n.track & 3) != 0) { std::snprintf(b, sizeof b, "edge %d", e); add(15, mx, my, b); }
                    }
                if (t.track != 0 && sloped) { std::snprintf(b, sizeof b, "formation %d level %d low %d high %d", t.formation, t.formation_level, m.tile_low(x, y), m.tile_high(x, y)); add(16, mx, my, b); }
            }
        for (const wb::RoadBridge& rb : m.road_bridges) {
            char b[96];
            std::snprintf(b, sizeof b, "A heading %d pieces %d a %d b %d top %d", rb.heading, rb.pieces, rb.a_mm, rb.b_mm, rb.top_mm);
            add(1, rb.hx * 4.0, rb.hy * 4.0, b);
        }
        for (const wb::RoadLink& k : m.road_links) { char b[64]; std::snprintf(b, sizeof b, "A heading %d", k.heading); add(8, k.ax * 4.0, k.ay * 4.0, b); add(8, k.bx * 4.0, k.by * 4.0, "B"); }
        for (const wb::TrackCurve& c : m.road_curves) { char b[64]; std::snprintf(b, sizeof b, "radius %d", c.radius_mm); add(18, c.hx * 4.0, c.hy * 4.0, b); }
        for (const wb::TrackCurve& c : m.curves) { char b[64]; std::snprintf(b, sizeof b, "radius %d layer %d", c.radius_mm, c.layer); add(19, c.hx * 4.0, c.hy * 4.0, b); }
        std::printf("year %d, around (%.0f, %.0f) m within %.0f m\n", static_cast<int>((*wp).cal.year), cx, cy, r);
        if (const char* half = option(argc, argv, "--tiles"); half != nullptr) { // the tiles round the point, north at the top:
            // road: its arms (hex, S 1 E 2 N 4 W 8) and class; track pieces 't'; station 'S'; rail deck 'B'; tunnel 'U'; road deck 'D'
            const int h = std::atoi(half), tx = static_cast<int>(cx / 8), ty = static_cast<int>(cy / 8);
            std::printf("tiles x %d..%d (left to right), y %d..%d (top to bottom); each: road arms+class, then t/S/B/U/D or '.'\n", tx - h, tx + h, ty + h, ty - h);
            for (int y = ty + h; y >= ty - h; --y) {
                std::printf("%5d ", y);
                for (int x = tx - h; x <= tx + h; ++x) {
                    if (!m.has_tile(x, y)) { std::printf("    "); continue; }
                    const wb::Tile& t = m.tile(x, y);
                    const char k = t.bridge != wb::kAxisNone ? 'B' : t.tunnel != wb::kAxisNone ? 'U' : (t.flags & wb::kTileRoadDeck) ? 'D' : t.station ? 'S' : t.track ? 't' : '.';
                    if (wb::road_class(t.road) != 0) std::printf(" %X%d%c", wb::road_edges(t.road), wb::road_class(t.road), k);
                    else if (t.track != 0) std::printf(" %02X%c", t.track | ((t.flags & (wb::kTilePlatformA | wb::kTilePlatformB)) ? 0x80 : 0), k);   // track pieces (hex; +80 a platform)
                    else std::printf("  .%c", k);
                }
                std::printf("\n");
            }
        }
        for (int k = 0; k < 21; ++k) {
            std::sort(kinds[k].begin(), kinds[k].end(), [](const Hit& a, const Hit& b) { return a.d < b.d; });
            std::printf("== %s: %zu\n", names[k], kinds[k].size());
            for (std::size_t i = 0; i < kinds[k].size() && static_cast<int>(i) < most; ++i)
                std::printf("   (%.0f, %.0f) m, %.0f m away: %s\n", kinds[k][i].x, kinds[k][i].y, kinds[k][i].d, kinds[k][i].what.c_str());
        }
        return 0;
    }
    if (mode == "tiles") { // what stands on the track and under big curves (night 5): a map of a box, curves, houses
        wb::Sim sim(content);
        if (!sim.load_state(reinterpret_cast<const wb::u8*>(text.data()), text.size(), &err)) {
            std::fprintf(stderr, "%s: %s\n", file.c_str(), err.c_str());
            return 1;
        }
        const wb::World& w = sim.world();
        const wb::Map& m = w.map;
        int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
        if (const char* box = option(argc, argv, "--box"); box == nullptr || std::sscanf(box, "%d,%d,%d,%d", &x0, &y0, &x1, &y1) != 4) {
            std::fprintf(stderr, "tiles: --box x0,y0,x1,y1\n");
            return 2;
        }
        const auto house_rect = [&](const wb::MapObject& o, int& rx0, int& ry0, int& rx1, int& ry1) {
            const wb::ObjectType& ot = content->objects[o.type];
            const int fw = (o.rot & 1) != 0 ? ot.fp_h : ot.fp_w, fh = (o.rot & 1) != 0 ? ot.fp_w : ot.fp_h;
            if (fw <= 0 || fh <= 0) return false;
            rx0 = (o.x_mm - fw * wb::kHalfTileMm) / wb::kTileMm;
            ry0 = (o.y_mm - fh * wb::kHalfTileMm) / wb::kTileMm;
            rx1 = rx0 + fw - 1;
            ry1 = ry0 + fh - 1;
            return true;
        };
        std::printf("legend: # track, S station, D depot, B building, ! building under a curve's line, c under a curve's line, f forest, X forest on track or a curve\n");
        for (int y = y1; y >= y0; --y) {
            std::printf("%5d ", y);
            for (int x = x0; x <= x1; ++x) {
                if (!m.has_tile(x, y)) { std::printf(" "); continue; }
                const wb::Tile& t = m.tile(x, y);
                const bool under = m.under_curve(m.tile_index(x, y));
                char ch = '.';
                if (t.station != 0) ch = 'S';
                else if (t.depot != 0) ch = 'D';
                else if (t.track != 0) ch = '#';
                else if ((t.flags & wb::kTileBlocked) != 0) ch = under ? '!' : 'B';
                else if (under) ch = 'c';
                if (t.forest_type != 0) ch = (ch == '.' ? 'f' : 'X');
                std::printf("%c", ch);
            }
            std::printf("\n");
        }
        std::printf("      x from %d\n", x0);
        static const char* const kPieceName[6] = {"NS", "EW", "NE", "SE", "SW", "NW"};
        for (int y = y1; y >= y0; --y)
            for (int x = x0; x <= x1; ++x) {
                if (!m.has_tile(x, y) || m.tile(x, y).track == 0) continue;
                std::printf("track %d,%d:", x, y);
                for (int p = 0; p < 6; ++p)
                    if ((m.tile(x, y).track & (1u << p)) != 0) std::printf(" %s", kPieceName[p]);
                std::printf("\n");
            }
        for (std::size_t i = 0; i < m.curves.size(); ++i) {
            const wb::TrackCurve& c = m.curves[i];
            const wb::CurveInfo& ci = m.curve_info[i];
            const int cx = c.hx / 2, cy = c.hy / 2;
            if (cx < x0 - 300 || cx > x1 + 300 || cy < y0 - 300 || cy > y1 + 300) continue;
            std::vector<wb::u32> cover;
            wb::curve_cover(m, c, ci, cover);
            int bare = 0;
            for (const wb::u32 ti : cover) bare += m.tile_at(ti).track == 0 ? 1 : 0;
            std::printf("curve %zu: layer %d heading %d turn %d corner node %d,%d (tile %d,%d) radius %d m ok %d A %d,%d B %d,%d pieces %zu cover %zu (no piece on %d)\n", i, c.layer, c.heading, c.turn, c.hx,
                        c.hy, cx, cy, c.radius_mm / 1000, ci.ok ? 1 : 0, ci.ahx, ci.ahy, ci.bhx, ci.bhy, ci.pieces.size(), cover.size(), bare);
        }
        long on_track_forest = 0, on_curve_forest = 0, houses_on_curve = 0, houses_on_track = 0;
        for (wb::u32 ti = 0; ti < m.tile_count(); ++ti) {
            const wb::Tile& t = m.tile_at(ti);
            if (t.forest_type == 0) continue;
            if (t.track != 0 || t.station != 0 || t.depot != 0) ++on_track_forest;
            else if (m.under_curve(ti)) ++on_curve_forest;
        }
        for (wb::u32 s = 0; s < w.towns.slot_count(); ++s) {
            if (!w.towns.alive_at(s)) continue;
            const wb::Town& tn = w.towns.at(s);
            for (const wb::House& h : tn.houses) {
                const wb::MapObject* o = m.objects.get(h.object);
                int rx0 = 0, ry0 = 0, rx1 = 0, ry1 = 0;
                if (o == nullptr || !house_rect(*o, rx0, ry0, rx1, ry1)) continue;
                int under = 0, track = 0;
                for (int yy = ry0; yy <= ry1; ++yy)
                    for (int xx = rx0; xx <= rx1; ++xx) {
                        if (!m.has_tile(xx, yy)) continue;
                        under += m.under_curve(m.tile_index(xx, yy)) ? 1 : 0;
                        track += m.tile(xx, yy).track != 0 ? 1 : 0;
                    }
                houses_on_curve += under > 0 ? 1 : 0;
                houses_on_track += track > 0 ? 1 : 0;
                const bool in_box = rx1 >= x0 && rx0 <= x1 && ry1 >= y0 && ry0 <= y1;
                if (in_box || under > 0 || track > 0)
                    std::printf("house %u %s town %s tiles %d,%d..%d,%d under a curve %d on track %d people %u built %d\n", h.object, content->objects[o->type].id.c_str(), tn.name.c_str(), rx0, ry0,
                                rx1, ry1, under, track, static_cast<unsigned>(h.population), static_cast<int>(h.built));
            }
        }
        std::printf("whole map: %zu curves, %zu tiles under them; forest on %ld track tiles, on %ld curve tiles; %ld town buildings under a curve, %ld on track\n", m.curves.size(),
                    m.curve_cover_tiles.size(), on_track_forest, on_curve_forest, houses_on_curve, houses_on_track);
        return 0;
    }
    if (mode == "depots") { // trains (night 5): which train of a saved game reaches a depot soonest when sent to one (to film it going in)
        const char* most_opt = option(argc, argv, "--seconds");
        const int seconds = most_opt != nullptr ? std::atoi(most_opt) : 240;
        wb::Sim probe(content);
        if (!probe.load_state(reinterpret_cast<const wb::u8*>(text.data()), text.size(), &err)) {
            std::fprintf(stderr, "%s: %s\n", file.c_str(), err.c_str());
            return 1;
        }
        probe.step(1);
        const std::shared_ptr<const wb::Snapshot> first = probe.snapshot();
        for (std::size_t n = 0; n < first->trains.size(); ++n) {
            const wb::present::TrainView& tv = first->trains[n];
            if (tv.state == static_cast<wb::u8>(wb::TrainState::InDepot)) continue;
            wb::Sim sim(content);
            if (!sim.load_state(reinterpret_cast<const wb::u8*>(text.data()), text.size(), &err)) return 1;
            sim.step(1);
            sim.submit(wb::cmd::send_to_depot(tv.id));
            int in_at = -1;
            for (int t = 0; t < seconds * 30 && in_at < 0; t += 15) {
                sim.step(15);
                const wb::Train* tr = sim.world().trains.get(tv.id);
                if (tr != nullptr && tr->state == wb::TrainState::InDepot) in_at = t;
            }
            const wb::Train* tr = sim.world().trains.get(tv.id);
            std::printf("train index %zu (follow=%zu) id %u: %zu vehicles, %.0f m: %s", n, n + 1, tv.id, tv.vehicles.size(), tv.length_mm / 1000.0,
                        in_at >= 0 ? "in its depot after " : "not in a depot");
            if (in_at >= 0 && tr != nullptr) {
                const wb::Depot* d = sim.world().depots.get(tr->depot);
                std::printf("%.0f s, depot %s", in_at / 30.0, d != nullptr ? d->name.c_str() : "?");
                if (d != nullptr) {
                    const int w = sim.world().map.width();
                    std::printf(" at (%.0f, %.0f) m", (d->tile % w) * 8.0 + 4, (d->tile / w) * 8.0 + 4);
                }
            }
            std::printf("\n");
            std::fflush(stdout);
        }
        return 0;
    }
    if (mode == "water") {
        wb::Sim sim(content);
        if (!sim.load_state(reinterpret_cast<const wb::u8*>(text.data()), text.size(), &err)) {
            std::fprintf(stderr, "%s: %s\n", file.c_str(), err.c_str());
            return 1;
        }
        const wb::World& w = sim.world();
        const wb::Map& m = w.map;
        const auto where = [&](wb::i32 x, wb::i32 y) {
            if (!m.has_tile(x, y)) return std::string("off map");
            const wb::Tile& t = m.tile(x, y);
            char b[96];
            std::snprintf(b, sizeof b, "%s work %d class %d level %d", wb::is_water(t) ? "water" : "land", wb::water_work(t), wb::is_water(t) ? wb::water_class(m, x, y) : -1,
                          static_cast<int>(t.water_level));
            return std::string(b);
        };
        if (const char* box = option(argc, argv, "--tiles"); box != nullptr) { // x0,y0,x1,y1: a map of the tiles, north at the top
            int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
            if (std::sscanf(box, "%d,%d,%d,%d", &x0, &y0, &x1, &y1) == 4)
                for (int y = y1; y >= y0; --y) {
                    std::printf("%5d ", y);
                    for (int x = x0; x <= x1; ++x) {
                        if (!m.has_tile(x, y)) { std::printf(" "); continue; }
                        const wb::Tile& t = m.tile(x, y);
                        std::printf("%c", wb::is_water(t) ? (wb::water_work(t) == 0 ? '~' : 'w') : t.station ? 'Q' : t.depot ? 'Y' : t.road ? '=' : (t.flags & wb::kTileBlocked) ? '#' : '.');
                    }
                    std::printf("\n");
                }
        }
        std::printf("year %d, %zu locks\n", static_cast<int>(w.cal.year), w.locks.size());
        for (const wb::Lock& l : w.locks)
            std::printf("lock %u at tile (%d, %d) = (%.0f, %.0f) m: up %d, %d tiles, low %d, rise %d\n", l.id, l.x, l.y, l.x * 8.0 + 4, l.y * 8.0 + 4, l.up, l.length, l.low, l.rise);
        for (wb::u32 i = 0; i < w.stations.slot_count(); ++i) {
            if (!w.stations.alive_at(i)) continue;
            const wb::Station& st = w.stations.at(i);
            for (const wb::StationPart& p : st.parts) {
                if (p.kind != wb::kPartQuay) continue;
                static const int DX[4] = {0, 1, 0, -1}, DY[4] = {-1, 0, 1, 0};
                const int fx = p.x0 + DX[p.rot & 3], fy = p.y0 + DY[p.rot & 3];
                std::printf("quay %s: tiles (%d, %d) %dx%d = (%.0f, %.0f) m, faces %d; in front: %s\n", st.name.c_str(), p.x0, p.y0, p.w, p.h, p.x0 * 8.0 + 4, p.y0 * 8.0 + 4,
                            p.rot, where(fx, fy).c_str());
            }
        }
        for (wb::u32 i = 0; i < w.depots.slot_count(); ++i) {
            if (!w.depots.alive_at(i) || w.depots.at(i).mode != wb::kModeWater) continue;
            const wb::Depot& d = w.depots.at(i);
            const int x = static_cast<int>(d.tile % static_cast<wb::u32>(m.width())), y = static_cast<int>(d.tile / static_cast<wb::u32>(m.width()));
            std::printf("shipyard %s at (%.0f, %.0f) m, entry %d\n", d.name.c_str(), x * 8.0 + 4, y * 8.0 + 4, d.entry);
        }
        // Roads beside water whose lowest corner is at the water's level or below (the water's sheet reached over them).
        int low_roads = 0;
        for (wb::i32 y = 1; y + 1 < m.height(); ++y)
            for (wb::i32 x = 1; x + 1 < m.width(); ++x) {
                const wb::Tile& t = m.tile(x, y);
                if (t.road == 0 || wb::is_water(t)) continue;
                int level = -1000;
                for (int e = 0; e < 4; ++e) {
                    const wb::Tile& n = m.tile(x + wb::kEdgeDx[e], y + wb::kEdgeDy[e]);
                    if (wb::is_water(n)) level = std::max(level, static_cast<int>(n.water_level));
                }
                if (level == -1000) continue;
                int low = 1000;
                for (int c = 0; c < 4; ++c) low = std::min(low, static_cast<int>(m.corner(x + (c & 1), y + (c >> 1))));
                if (low > level) continue;
                if (++low_roads <= 40) std::printf("low road at (%.0f, %.0f) m: lowest corner %d, water %d\n", x * 8.0 + 4, y * 8.0 + 4, low, level);
            }
        std::printf("%d road tiles beside water at its level\n", low_roads);
        for (wb::u32 i = 0; i < w.ships.slot_count(); ++i) {
            if (!w.ships.alive_at(i)) continue;
            const wb::Ship& s = w.ships.at(i);
            if (s.route.empty()) { std::printf("ship %u: no route, state %d\n", i, static_cast<int>(s.state)); continue; }
            const wb::ShipPoint& p = s.route[std::min<std::size_t>(s.seg, s.route.size() - 1)];
            const int tx = p.x / 8000, ty = p.y / 8000;
            std::printf("ship %u %s: state %d near (%.0f, %.0f) m, z %.2f, on %s; heading %.0f deg, seg %u of %zu, speed %.2f m/s, berth part %d\n", i,
                        s.vehicles.empty() ? "?" : w.content->vehicles[s.vehicles[0]].id.c_str(), static_cast<int>(s.state), p.x / 1000.0, p.y / 1000.0, s.z_mm / 1000.0,
                        where(tx, ty).c_str(), s.heading * 360.0 / 65536.0, s.seg, s.route.size(), s.speed_q / 65536.0 * 30.0 / 1000.0, static_cast<int>(s.quay_part));
            if (flag(argc, argv, "--routes"))
                for (const wb::ShipPoint& q : s.route) std::printf("    point (%.1f, %.1f) kind %d\n", q.x / 1000.0, q.y / 1000.0, static_cast<int>(q.kind));
        }
        return 0;
    }
    if (mode == "run" || mode == "hash") {
        wb::World w;
        if (!wb::map_load_text(w, content, text, &err)) {
            std::fprintf(stderr, "%s: %s\n", file.c_str(), err.c_str());
            return 1;
        }
        print_hash("hash at tick 0:", w.hash());
        if (mode == "hash") return 0;
        const int ticks = argc > 3 && argv[3][0] != '-' ? std::atoi(argv[3]) : 9000;
        int arrivals = 0;
        wb::u32 last_arrival = 0;
        wb::u32 lap_ticks = 0;
        const auto t0 = std::chrono::steady_clock::now();
        for (int i = 0; i < ticks; ++i) {
            w.step();
            for (const wb::Event& e : w.events) {
                if (e.type != wb::EventType::TrainArrived || wb::pool_index(e.a) != 0) continue;
                if (arrivals > 0) lap_ticks = e.tick - last_arrival;
                last_arrival = e.tick;
                ++arrivals;
            }
            w.events.clear();
        }
        const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        std::printf("ran %d ticks (%.1f s of game time) in %.3f s: %.2f microseconds per tick, %.0f times real time\n", ticks, ticks / 30.0, seconds,
                    seconds * 1e6 / ticks, ticks / 30.0 / seconds);
        std::printf("trains: %u, arrivals of the first train: %d", w.trains.live_count(), arrivals);
        if (lap_ticks != 0) std::printf(", last lap %.1f s", lap_ticks / 30.0);
        std::printf("\n");
        // Positions do not depend on how the state is laid out in a save: use them to check
        // that a change to the save format did not change behaviour.
        for (wb::u32 i = 0; i < w.trains.slot_count(); ++i)
            if (w.trains.alive_at(i))
                std::printf("train %u: ran %lld mm, state %d, money %lld\n", i, static_cast<long long>(w.trains.at(i).odometer_mm),
                            static_cast<int>(w.trains.at(i).state), static_cast<long long>(w.companies[w.trains.at(i).owner].money));
        print_hash("hash at the end:", w.hash());
        return 0;
    }
    if (mode == "towns") {
        wb::World w;
        if (!wb::map_load_text(w, content, text, &err)) {
            std::fprintf(stderr, "%s: %s\n", file.c_str(), err.c_str());
            return 1;
        }
        const char* to_opt = option(argc, argv, "--to");
        const char* pace_opt = option(argc, argv, "--pace");
        const char* every_opt = option(argc, argv, "--every");
        const int to = to_opt != nullptr ? std::atoi(to_opt) : 2050;
        const int every = every_opt != nullptr ? std::atoi(every_opt) : 10;
        if (pace_opt != nullptr && !w.execute(wb::cmd::set_calendar_pace(std::atoi(pace_opt))).ok()) {
            std::fprintf(stderr, "bad pace\n");
            return 1;
        }
        const auto report = [&](double seconds, wb::u64 ticks) {
            std::printf("%d  tick %u  (%.2f microseconds a tick over the last stretch)\n", w.cal.year, w.tick, ticks > 0 ? seconds * 1e6 / static_cast<double>(ticks) : 0.0);
            for (wb::u32 s = 0; s < w.towns.slot_count(); ++s) {
                if (!w.towns.alive_at(s)) continue;
                const wb::Town& t = w.towns.at(s);
                int cls[7] = {};
                int eras[8] = {};
                for (const wb::House& h : t.houses) {
                    const wb::MapObject* o = w.map.objects.get(h.object);
                    if (o == nullptr) continue;
                    const wb::ObjectType& ot = content->objects[o->type];
                    ++cls[ot.height_class > 6 ? 0 : ot.height_class];
                    const int e = content->era_at(h.built);
                    ++eras[e < 0 ? 7 : (e > 6 ? 6 : e)];
                }
                std::printf("  %-16s %7u people (trend %6u, fortune %4d, target %6u)  %5u buildings  H0-6 %d/%d/%d/%d/%d/%d/%d  by era %d/%d/%d/%d  sites %u%s\n",
                            t.name.c_str(), t.population, wb::town_trend_population(w, t), t.fortune, t.target, static_cast<wb::u32>(t.houses.size()), cls[0],
                            cls[1], cls[2], cls[3], cls[4], cls[5], cls[6], eras[0], eras[1], eras[2], eras[3], static_cast<wb::u32>(t.sites.size()),
                            t.no_room ? "  NO ROOM" : "");
            }
            int surf[8] = {};
            for (wb::u32 i = 0; i < w.map.tile_count(); ++i)
                if (w.map.tile_at(i).road != 0) ++surf[wb::road_surface(w.map.tile_at(i).road)];
            std::printf("  roads: earth %d, gravel %d, setts %d, tarmac %d, marked %d;  objects %u\n", surf[0], surf[1], surf[2], surf[3], surf[4],
                        w.map.objects.live_count());
            std::fflush(stdout);
        };
        report(0, 0);
        if (flag(argc, argv, "--advance")) { // the start-year call (wb::advance_towns), as the county generator makes it
            const auto a0 = std::chrono::steady_clock::now();
            const char* service_opt = option(argc, argv, "--service");
            wb::advance_towns(w, to, service_opt != nullptr ? std::atoi(service_opt) : -1);
            std::printf("advance_towns to %d in %.2f s\n", to, std::chrono::duration<double>(std::chrono::steady_clock::now() - a0).count());
            report(0, 0);
            // What a big map costs: a copy of the map (the engine's snapshot makes one when the land
            // changes), a save, and the towns' ticks for a few more years at the pace.
            {
                const auto c0 = std::chrono::steady_clock::now();
                wb::Map copy = w.map;
                const double ms = std::chrono::duration<double>(std::chrono::steady_clock::now() - c0).count() * 1000.0;
                std::vector<wb::u8> save;
                w.save_snapshot(save);
                std::printf("map %dx%d: %u objects; a copy of the map %.1f ms; a save %zu bytes\n", w.map.width(), w.map.height(), copy.objects.live_count(), ms,
                            save.size());
            }
            if (const char* then = option(argc, argv, "--then"); then != nullptr) {
                const int until = w.cal.year + std::atoi(then);
                auto t1 = std::chrono::steady_clock::now();
                wb::u64 n = 0;
                wb::u32 revisions = w.land_revision;
                while (w.cal.year < until) {
                    w.step();
                    w.events.clear();
                    ++n;
                    if (w.cal.num == 0) {
                        const double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t1).count();
                        std::printf("  a year at the pace: %.2f microseconds a tick, %u land changes\n", sec * 1e6 / static_cast<double>(n), w.land_revision - revisions);
                        report(sec, n);
                        n = 0;
                        revisions = w.land_revision;
                        t1 = std::chrono::steady_clock::now();
                    }
                }
            }
            if (const char* out = option(argc, argv, "--save"); out != nullptr) {
                std::string mt;
                wb::map_save_text(w, mt);
                if (!wb::write_file(out, mt.data(), mt.size())) return 1;
            }
#ifdef __linux__
            std::string status;
            if (wb::read_file("/proc/self/status", status)) {
                const std::size_t at = status.find("VmHWM:");
                if (at != std::string::npos) std::printf("peak memory: %s\n", status.substr(at + 6, status.find('\n', at) - at - 6).c_str());
            }
#endif
            return 0;
        }
        int next = (w.cal.year / every + 1) * every;
        auto t0 = std::chrono::steady_clock::now();
        wb::u64 stretch = 0;
        const auto all0 = t0;
        while (w.cal.year < to || (w.cal.year == to && w.cal.num == 0 && false)) {
            w.step();
            w.events.clear();
            ++stretch;
            if (w.cal.year >= next) {
                const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
                report(s, stretch);
                next += every;
                stretch = 0;
                t0 = std::chrono::steady_clock::now();
            }
        }
        std::vector<wb::u8> save;
        w.save_snapshot(save);
        std::printf("done in %.1f s; a save is %zu bytes\n", std::chrono::duration<double>(std::chrono::steady_clock::now() - all0).count(), save.size());
        if (const char* out = option(argc, argv, "--save"); out != nullptr) {
            std::string mt;
            wb::map_save_text(w, mt);
            if (!wb::write_file(out, mt.data(), mt.size())) return 1;
        }
        return 0;
    }
    if (mode == "replay") {
        wb::Replay rp;
        if (!wb::replay_parse(text, rp, &err)) {
            std::fprintf(stderr, "%s: %s\n", file.c_str(), err.c_str());
            return 1;
        }
        std::string map_text;
        if (!rp.map_file.empty()) {
            const char* map_opt = option(argc, argv, "--map");
            const std::string map_path = map_opt != nullptr ? map_opt : dir_of(file) + "/" + rp.map_file;
            if (!wb::read_file(map_path.c_str(), map_text)) {
                std::fprintf(stderr, "cannot read %s\n", map_path.c_str());
                return 1;
            }
        }
        wb::World w;
        if (flag(argc, argv, "--bless")) {
            std::vector<wb::ReplayCheck> computed;
            if (!wb::replay_run(rp, content, map_text, w, &err, &computed)) {
                std::fprintf(stderr, "%s\n", err.c_str());
                return 1;
            }
            rp.checks = computed;
            wb::replay_write(rp, text);
            if (!wb::write_file(file.c_str(), text.data(), text.size())) return 1;
            std::printf("blessed %s (%zu hashes)\n", file.c_str(), computed.size());
            return 0;
        }
        if (!wb::replay_run(rp, content, map_text, w, &err)) {
            std::fprintf(stderr, "FAILED: %s\n", err.c_str());
            return 1;
        }
        std::printf("replay ok: %zu commands, %u ticks, %zu hashes matched\n", rp.commands.size(), rp.end_tick, rp.checks.size());
        return 0;
    }
    std::fprintf(stderr, "unknown mode %s\n", mode.c_str());
    return 2;
}
