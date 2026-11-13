// mapgen: builds the Hollowbrook map for the M1 diorama (docs/m1-diorama.md)
// and writes content/maps/hollowbrook.wbmap.
//
//   mapgen [--out <file.wbmap>] [--content <dir>]
//
// The land is sculpted here from named features (hills, the river's course,
// the pond) with a little seeded noise; everything built on it goes through the
// simulation's own commands, so the map cannot contain anything the game rules
// forbid. The committed .wbmap is the source of truth: this tool records how it
// was made and lets it be changed deliberately.
//
// The place, in tiles (x east, y north, 64 x 64). The camera looks north-east,
// so the south-west is the foreground and the north-east the far distance.
//   river     in at the west edge (y 46), down through the meadows into the mill
//             pond (x 9..28, y 32..40), over the weir at x 29, then narrow and fast
//             past the village, a wide slow reach with an island (x 48, y 31), out east
//   railway   clockwise. Station on column 22 (y 12..24), an S-bend onto the
//             viaduct (column 25, y 31..40), a long diagonal up through a cutting to
//             row 52, the tunnel (x 38..46), down the east side with an S-bend along
//             the river, the low bridge (column 52, y 23..27), a long diagonal through
//             the ridge cutting, the south side with an S-bend (row 7 to row 4)
//   village   east of the station on a terrace 6 m over the pond: x 23..43, y 8..30
//   windmill  on a knoll west of the goods yard: tiles 13..14, 16..17
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "wb/mapfile.h"
#include "wb/present/terrain.h"
#include "wb/present/track_geom.h"
#include "wb/text.h"
#include "wb/turtle.h"
#include "wb/world.h"

using namespace wb;

namespace {

constexpr int kW = 64;
constexpr int kH = 64;
constexpr u64 kSeed = 19050512; // 12 May 1905
constexpr int kTerrace = 9;     // the station, the village, the land south of the valley
constexpr int kWater = 3;       // the river above the weir and the mill pond
constexpr int kWaterLow = 2;    // below the weir
constexpr int kPoolLevel = 7;   // the field pond in its hollow
constexpr double kWeirX = 29.0;

// ---- Small maths ---------------------------------------------------------------
double smooth(double t) {
    t = std::clamp(t, 0.0, 1.0);
    return t * t * (3 - 2 * t);
}
double hash01(int x, int y, int salt) { return (hash3(static_cast<u32>(x), static_cast<u32>(y), static_cast<u32>(salt)) & 0xFFFFFF) / 16777215.0; }
double vnoise(double x, double y, int salt) {
    const double fx = std::floor(x);
    const double fy = std::floor(y);
    const int ix = static_cast<int>(fx);
    const int iy = static_cast<int>(fy);
    const double u = smooth(x - fx);
    const double v = smooth(y - fy);
    return (hash01(ix, iy, salt) * (1 - u) + hash01(ix + 1, iy, salt) * u) * (1 - v) + (hash01(ix, iy + 1, salt) * (1 - u) + hash01(ix + 1, iy + 1, salt) * u) * v;
}
double fbm(double x, double y, int salt) { return (vnoise(x, y, salt) + 0.5 * vnoise(x * 2.1, y * 2.1, salt + 1) + 0.25 * vnoise(x * 4.3, y * 4.3, salt + 2)) / 1.75 - 0.5; }
double gauss(double d) { return std::exp(-d * d); }

// ---- Water ---------------------------------------------------------------------
// A water course is a line of points with a half width at each; a water body is a
// signed distance to its shore, in tiles (negative inside). Corner heights near the
// water follow from that distance, so the banks curve with the river, not the grid.
struct Reach {
    double x, y, half;
};
double d_course(const Reach* p, int n, double cx, double cy) {
    double best = 99.0;
    for (int i = 0; i + 1 < n; ++i) {
        const double dx = p[i + 1].x - p[i].x;
        const double dy = p[i + 1].y - p[i].y;
        const double t = std::clamp(((cx - p[i].x) * dx + (cy - p[i].y) * dy) / (dx * dx + dy * dy), 0.0, 1.0);
        best = std::min(best, std::hypot(cx - p[i].x - dx * t, cy - p[i].y - dy * t) - (p[i].half + (p[i + 1].half - p[i].half) * t));
    }
    return best;
}
double d_ellipse(double cx, double cy, double ex, double ey, double rx, double ry) { return (std::hypot((cx - ex) / rx, (cy - ey) / ry) - 1.0) * std::min(rx, ry); }

// Above the weir: the river comes in from the west in three bends, narrow and quick at the
// second, and opens into the mill pond; a reedy backwater runs off the pond's south-west corner.
const Reach kUpper[] = {{-4.0, 46.6, 1.2}, {2.5, 45.6, 1.1}, {6.6, 43.0, 0.75}, {8.4, 40.0, 1.0}, {6.9, 37.4, 1.5}, {9.6, 35.6, 1.7}, {13.0, 35.4, 2.2}};
const Reach kNeck[] = {{19.0, 36.0, 3.3}, {23.0, 36.0, 2.8}, {29.4, 36.0, 2.8}}; // under the viaduct, to the weir
const Reach kBackwater[] = {{12.6, 33.0, 1.0}, {10.2, 31.0, 0.75}, {9.0, 29.2, 0.5}};
// Below the weir: a narrow fast run past the village (8 m under the road bridge at x = 33),
// two bends, a wide slow reach with an island, then east under the railway and away.
const Reach kLower[] = {{29.0, 36.0, 2.6}, {30.6, 36.0, 1.0}, {32.0, 36.0, 0.5}, {34.6, 36.0, 0.5}, {36.2, 36.7, 0.9}, {38.6, 38.5, 1.0}, {42.0, 39.4, 1.1},
                        {45.6, 38.4, 1.2}, {48.0, 35.2, 1.6}, {48.4, 31.6, 2.5}, {48.7, 28.4, 1.9}, {50.4, 26.0, 1.2}, {53.0, 25.4, 1.1}, {57.0, 25.9, 1.0},
                        {61.0, 24.2, 1.2}, {68.0, 24.6, 1.3}};
constexpr int kLowerN = static_cast<int>(sizeof(kLower) / sizeof(kLower[0]));

double d_upper(double cx, double cy) {
    double d = std::min({d_course(kUpper, 7, cx, cy), d_course(kNeck, 3, cx, cy), d_course(kBackwater, 3, cx, cy), d_ellipse(cx, cy, 16.4, 36.1, 7.6, 4.3),
                         d_ellipse(cx, cy, 11.6, 34.0, 3.6, 2.3)});
    d = std::max(d, 1.25 - std::hypot(cx - 15.4, cy - 37.3)); // the island in the pond
    if (cx > kWeirX) d = std::max(d, cx - kWeirX);
    return d;
}
double d_lower(double cx, double cy) {
    double d = d_course(kLower, kLowerN, cx, cy);
    d = std::max(d, 1.0 - std::hypot(cx - 48.4, (cy - 31.4) * 0.8)); // the island in the slow reach
    if (cx < kWeirX) d = std::max(d, kWeirX - cx);
    return d;
}
double d_pool(double cx, double cy) { return std::hypot((cx - 7.4) * 0.85, (cy - 13.0) * 1.1) - 1.7; } // the field pond

// The height a corner must have because of water, or -1.
int water_corner(double cx, double cy) {
    const auto shape = [](double d, int level) { return d < -0.6 ? level - 2 : (d < 0.0 ? level - 1 : (d < 0.55 ? level + 1 : -1)); };
    if (cx == kWeirX && std::fabs(cy - 36.0) < 2.7) return kWater; // the crest of the weir
    int h = -1;
    for (const int v : {shape(d_upper(cx, cy), kWater), shape(d_lower(cx, cy), kWaterLow), shape(d_pool(cx, cy), kPoolLevel)})
        if (v >= 0 && (h < 0 || v < h)) h = v;
    return h;
}

// The water level a tile would have if it is wet (the caller checks that some corner is below it).
int water_level_near(int x, int y) {
    const double cx = x + 0.5;
    const double cy = y + 0.5;
    if (d_pool(cx, cy) < 0.5) return kPoolLevel;
    if (x >= static_cast<int>(kWeirX)) return d_lower(cx, cy) < 0.5 ? kWaterLow : 0;
    return d_upper(cx, cy) < 0.5 ? kWater : 0;
}

// ---- The natural land, in levels, at any corner (also beyond the map) ----------------
// Named features, south-west (the foreground) to north-east (the far distance).
double natural(double cx, double cy) {
    double h = kTerrace;
    // The valley side north of the river climbs to the wooded ridge.
    const double n = cy - 43.0;
    if (n > 0) h += 0.50 * n + 0.014 * n * n;
    if (h > 19.5) h = 19.5 + (h - 19.5) * 0.35;
    // The spur the tunnel goes under comes down from the ridge towards the river.
    h += 7.6 * gauss((cx - 42.0) / 4.4) * smooth((cy - 45.0) / 5.0);
    // The north-west hill above the pond wood, and the east hill the line runs under.
    h += 4.5 * smooth((15.0 - cx) / 12.0) * smooth((cy - 45.0) / 8.0);
    h += 4.0 * smooth((cx - 56.5) / 6.0) * smooth((cy - 29.0) / 7.0) * smooth((52.0 - cy) / 8.0);
    // The ridge in the south-east that the line cuts through: it runs north-west to south-east.
    {
        const double along = ((cx - 48.0) - (cy - 11.5)) * 0.7071;
        const double across = ((cx - 48.0) + (cy - 11.5)) * 0.7071;
        h += 4.6 * gauss(across / 2.6) * smooth((7.5 - std::fabs(along)) / 4.0);
    }
    // The mill knoll, the church's rise, the downs in the south-west corner, a low swell in the south.
    const double kr = std::hypot(cx - 14.0, cy - 17.0) / 5.6;
    if (kr < 1.0) h += 6.4 * (1 - kr * kr) * (1 - kr * kr);
    h += 2.4 * gauss(std::hypot(cx - 39.0, cy - 22.5) / 3.6);
    h += 3.4 * smooth((11.0 - cx) / 11.0) * smooth((8.0 - cy) / 8.0);
    h += 1.6 * gauss(std::hypot((cx - 38.0) / 7.0, (cy - 1.0) / 3.5));
    h -= 1.3 * gauss(std::hypot((cx - 12.0) / 6.0, (cy - 25.0) / 3.0)); // a fold between the knoll and the pond
    // Rolling noise: little on the terrace, more on the hills.
    const double amp = 0.55 + 1.9 * smooth((cy - 44.0) / 12.0);
    h += amp * 2.0 * fbm(cx / 9.0, cy / 9.0, 11) + 0.7 * fbm(cx / 3.7, cy / 3.7, 17);
    // The valley: a flood plain one level above the water, then a gentle rise to the terrace.
    const double du = d_upper(std::min(cx, kWeirX), cy);
    const double dl = d_lower(std::max(cx, kWeirX), cy);
    const double dr = std::max(0.0, std::min(du, dl));
    const double wl = du < dl ? kWater : kWaterLow;
    if (dr < 8.0) {
        const double plain = wl + 1.0 + std::max(0.0, dr - 1.8) * 0.55;
        h = std::min(h, plain + std::max(0.0, h - plain) * smooth(dr / 8.0));
    }
    // The hollow of the field pond.
    const double dp = std::max(0.0, d_pool(cx, cy));
    if (dp < 3.0) h = std::min(h, kPoolLevel + 1.0 + (h - kPoolLevel - 1.0) * smooth(dp / 3.0));
    return std::clamp(h, 1.0, 23.0);
}

// ---- Planning the railway before the land is shaped ----------------------------------
struct TrackTile {
    int x, y;
    Piece piece;
    u32 dir;
    int lv_in, lv_out;
    int layer; // kLayerSurface, kLayerBridge, kLayerTunnel
};

struct Route {
    Turtle t;
    int level;
    std::vector<TrackTile> tiles;
    void go(int n, int layer, int slope) {
        for (int i = 0; i < n; ++i) {
            TurtleStep s;
            if (!t.advance(s)) {
                std::fprintf(stderr, "mapgen: the route makes an impossible move\n");
                std::exit(1);
            }
            tiles.push_back({s.x, s.y, s.piece, s.dir, level, level + slope, layer});
            level += slope;
        }
    }
    void fwd(int n) { go(n, kLayerSurface, 0); }
    void up(int n) { go(n, kLayerSurface, 1); }
    void down(int n) { go(n, kLayerSurface, -1); }
    void bridge(int n) { go(n, kLayerBridge, 0); }
    void tunnel(int n) { go(n, kLayerTunnel, 0); }
    void left() { t.turn_left(); }
    void right() { t.turn_right(); }
};

struct Gen {
    World w;
    ContentPtr content;
    Rng rng;
    std::vector<int> fixed;  // per corner: a level something needs, or -1
    std::vector<int> height; // per corner
    std::vector<double> track_dist; // per metre cell: distance to the nearest track centre line
    std::vector<std::pair<double, double>> placed[kW][kH]; // free-standing things per tile: (x, y), radius kept in `radii`
    std::vector<double> radii[kW][kH];
    std::map<std::string, int> counts;
    int failures = 0;

    static std::size_t ci(int x, int y) { return static_cast<std::size_t>(y) * (kW + 1) + static_cast<std::size_t>(x); }
    void fix(int x, int y, int level) {
        if (x < 0 || y < 0 || x > kW || y > kH) return;
        int& f = fixed[ci(x, y)];
        if (f >= 0 && f != level) {
            std::fprintf(stderr, "mapgen: corner %d,%d is wanted at level %d and at level %d\n", x, y, f, level);
            ++failures;
        }
        f = level;
    }
    void fix_tile(int x, int y, int level) {
        fix(x, y, level);
        fix(x + 1, y, level);
        fix(x, y + 1, level);
        fix(x + 1, y + 1, level);
    }
    void fix_rect(int x0, int y0, int x1, int y1, int level) {
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x) fix_tile(x, y, level);
    }

    CmdResult run(const Command& c, const char* what) {
        const CmdResult r = w.execute(c);
        if (!r.ok()) {
            std::fprintf(stderr, "mapgen: %s: %s failed: %s (at %d,%d)\n", what, cmd_name(c.type), err_text(r.err), r.x, r.y);
            ++failures;
        }
        return r;
    }
    int type(const char* id) {
        const int t = content->find_object(id);
        if (t < 0) {
            std::fprintf(stderr, "mapgen: object id %s is not in the registry\n", id);
            std::exit(1);
        }
        return t;
    }
    u32 variant() { return rng.next_u32(); }
    // Crown radius of a tree (or the room any free-standing object needs), from the registry.
    double rad(const char* id) { return content->objects[static_cast<std::size_t>(type(id))].radius_dm / 10.0; }
    const char* hedge() { return rng.below(3) == 0 ? "hedge_8m_b" : "hedge_8m_a"; }

    void ground(int x0, int y0, int x1, int y1, Ground g, int var = 0) {
        run(cmd::set_ground(std::clamp(x0, 0, kW - 1), std::clamp(y0, 0, kH - 1), std::clamp(x1, 0, kW - 1), std::clamp(y1, 0, kH - 1), static_cast<i32>(g), var), "ground");
    }
    Ground ground_at(int x, int y) const { return static_cast<Ground>(w.map.tile(x, y).ground); }
    bool soft(int x, int y) const { // open land: nothing built, not water, not a road
        if (!w.map.has_tile(x, y)) return false;
        const Tile& t = w.map.tile(x, y);
        if (t.track != 0 || t.station != 0 || t.bridge != 0 || (t.flags & kTileBlocked) != 0) return false;
        const Ground g = static_cast<Ground>(t.ground);
        return g != Ground::Water && g != Ground::RoadCobble && g != Ground::LaneDirt && g != Ground::Paving && g != Ground::Gravel;
    }

    // A building by the tile of its south-west corner.
    bool building(const char* id, int tx, int ty, int rot) {
        const ObjectType& t = content->objects[static_cast<std::size_t>(type(id))];
        const int fw = (rot & 1) != 0 ? t.fp_h : t.fp_w;
        const int fh = (rot & 1) != 0 ? t.fp_w : t.fp_h;
        const CmdResult r = run(cmd::place_object(type(id), tx * kTileMm + fw * kHalfTileMm, ty * kTileMm + fh * kHalfTileMm, rot, static_cast<i32>(variant())), id);
        if (r.ok()) ++counts[id];
        return r.ok();
    }

    double tdist(double x, double y) const {
        const int ix = static_cast<int>(x);
        const int iy = static_cast<int>(y);
        if (ix < 0 || iy < 0 || ix >= kW * 8 || iy >= kH * 8) return 99.0;
        return track_dist[static_cast<std::size_t>(iy) * (kW * 8) + static_cast<std::size_t>(ix)];
    }

    static bool is_road(Ground gr) { return gr == Ground::RoadCobble || gr == Ground::LaneDirt; }
    static bool is_hard(Ground gr) { return gr == Ground::RoadCobble || gr == Ground::LaneDirt || gr == Ground::Paving || gr == Ground::Gravel; }

    // Distance from a point to the nearest road surface, yard, building or water (metres).
    // Roads and lanes are ribbons through the middle of their tiles; `water` picks water instead.
    double hard_dist(double x, double y, bool water) const {
        const int tx = static_cast<int>(x / 8);
        const int ty = static_cast<int>(y / 8);
        double best = 99.0;
        for (int ny = ty - 2; ny <= ty + 2; ++ny) {
            for (int nx = tx - 2; nx <= tx + 2; ++nx) {
                if (!w.map.has_tile(nx, ny)) continue;
                const Tile& o = w.map.tile(nx, ny);
                const Ground gr = static_cast<Ground>(o.ground);
                const double dx = std::max({nx * 8.0 - x, 0.0, x - (nx + 1) * 8.0});
                const double dy = std::max({ny * 8.0 - y, 0.0, y - (ny + 1) * 8.0});
                if (water) {
                    if (gr == Ground::Water) best = std::min(best, std::hypot(dx, dy));
                    continue;
                }
                if ((o.flags & kTileBlocked) != 0 || gr == Ground::Paving || gr == Ground::Gravel) {
                    best = std::min(best, std::hypot(dx, dy));
                } else if (is_road(gr)) {
                    const double half = gr == Ground::RoadCobble ? 2.7 : 1.8;
                    const double lx = x - (nx + 0.5) * 8.0;
                    const double ly = y - (ny + 0.5) * 8.0;
                    double d = std::hypot(lx, ly);
                    for (int e = 0; e < 4; ++e) {
                        const int ax = nx + kEdgeDx[e];
                        const int ay = ny + kEdgeDy[e];
                        if (w.map.has_tile(ax, ay) && !is_hard(static_cast<Ground>(w.map.tile(ax, ay).ground))) continue;
                        const double along = std::clamp(lx * kEdgeDx[e] + ly * kEdgeDy[e], 0.0, 4.0);
                        d = std::min(d, std::hypot(lx - along * kEdgeDx[e], ly - along * kEdgeDy[e]));
                    }
                    best = std::min(best, std::max(0.0, d - half));
                }
            }
        }
        return best;
    }

    // Distance from a point to the nearest tile a building stands on (metres).
    double built_dist(double x, double y) const {
        const int tx = static_cast<int>(x / 8);
        const int ty = static_cast<int>(y / 8);
        double best = 99.0;
        for (int ny = ty - 2; ny <= ty + 2; ++ny)
            for (int nx = tx - 2; nx <= tx + 2; ++nx) {
                if (!w.map.has_tile(nx, ny) || (w.map.tile(nx, ny).flags & kTileBlocked) == 0) continue;
                // Buildings stand about a metre inside their plot.
                const double dx = std::max({nx * 8.0 + 0.9 - x, 0.0, x - (nx + 1) * 8.0 + 0.9});
                const double dy = std::max({ny * 8.0 + 0.9 - y, 0.0, y - (ny + 1) * 8.0 + 0.9});
                best = std::min(best, std::hypot(dx, dy));
            }
        return best;
    }

    bool room(double x, double y, double r, double overlap) const {
        const int tx = static_cast<int>(x / 8);
        const int ty = static_cast<int>(y / 8);
        for (int ny = std::max(0, ty - 2); ny <= std::min(kH - 1, ty + 2); ++ny)
            for (int nx = std::max(0, tx - 2); nx <= std::min(kW - 1, tx + 2); ++nx)
                for (std::size_t k = 0; k < placed[nx][ny].size(); ++k)
                    if (std::hypot(placed[nx][ny][k].first - x, placed[nx][ny][k].second - y) < (r + radii[nx][ny][k]) * overlap) return false;
        return true;
    }

    bool place(const char* id, double x, double y, double r, int rot) {
        const int rr = rot >= 0 ? rot : static_cast<int>(rng.below(4));
        const CmdResult res = w.execute(cmd::place_object(type(id), static_cast<i32>(std::lround(x * 1000)), static_cast<i32>(std::lround(y * 1000)), rr, static_cast<i32>(variant())));
        if (!res.ok()) return false;
        const int tx = static_cast<int>(x / 8);
        const int ty = static_cast<int>(y / 8);
        placed[tx][ty].push_back({x, y});
        radii[tx][ty].push_back(r);
        ++counts[id];
        return true;
    }

    // Something that grows or stands on open land (a tree, a bush, an animal): it keeps
    // clear of the track, of roads, yards and buildings, of water and of what is there
    // already. `overlap` below 1 lets crowns in a wood interlock.
    bool thing(const char* id, double x, double y, double r, int rot = -1, double overlap = 1.0, double track_clear = 3.6) {
        if (x < 1.0 || y < 1.0 || x > kW * 8 - 1.0 || y > kH * 8 - 1.0) return false;
        const Tile& t = w.map.tile(static_cast<int>(x / 8), static_cast<int>(y / 8));
        if (static_cast<Ground>(t.ground) == Ground::Water || (t.flags & kTileBlocked) != 0) return false;
        if (tdist(x, y) < r * 0.8 + track_clear) return false;
        if (hard_dist(x, y, false) < r * 0.75 + 0.4) return false;
        if (built_dist(x, y) < rad(id) + 0.5) return false; // no crown over a roof
        if (hard_dist(x, y, true) < std::min(r * 0.4, 1.6)) return false;
        if (!room(x, y, r, overlap)) return false;
        return place(id, x, y, r, rot);
    }
    // Something on the water (reeds, a boat, a duck, the weir).
    bool afloat(const char* id, double x, double y, double r, int rot = -1) {
        if (x < 1.0 || y < 1.0 || x > kW * 8 - 1.0 || y > kH * 8 - 1.0) return false;
        if (static_cast<Ground>(w.map.tile(static_cast<int>(x / 8), static_cast<int>(y / 8)).ground) != Ground::Water) return false;
        if (!room(x, y, r, 1.0)) return false;
        return place(id, x, y, r, rot);
    }
    // Something put exactly where it is wanted (station furniture, market stalls).
    void put(const char* id, double x, double y, int rot, double r = 0.4) {
        if (!place(id, x, y, r, rot)) {
            std::fprintf(stderr, "mapgen: could not put %s at %.1f, %.1f\n", id, x, y);
            ++failures;
        }
    }

    // Hedges (or fences, walls) along tile edges, only where open land lies on both sides.
    std::map<std::pair<int, int>, bool> edge_used;
    void edge_object(const char* id, int hx, int hy) { // hx, hy in half tiles; one of them odd
        if (edge_used.count({hx, hy}) != 0) return;
        const bool along_x = (hx & 1) != 0;
        const int tx = along_x ? (hx - 1) / 2 : hx / 2;
        const int ty = along_x ? hy / 2 : (hy - 1) / 2;
        const bool a = along_x ? soft(tx, ty - 1) : soft(tx - 1, ty);
        const bool b = soft(tx, ty);
        if (!a || !b) return;
        if (tdist(hx * 4.0, hy * 4.0) < 5.5) return;
        if (!w.execute(cmd::place_object(type(id), hx * kHalfTileMm, hy * kHalfTileMm, along_x ? 0 : 1, static_cast<i32>(variant()))).ok()) return;
        edge_used[{hx, hy}] = std::strncmp(id, "hedge", 5) == 0; // true for hedges: trees grow in them
        ++counts[id];
    }
    void fence_rect(const char* id, int x0, int y0, int x1, int y1) { // round a block of tiles
        for (int x = x0; x <= x1; ++x) {
            edge_object(id, x * 2 + 1, y0 * 2);
            edge_object(id, x * 2 + 1, (y1 + 1) * 2);
        }
        for (int y = y0; y <= y1; ++y) {
            edge_object(id, x0 * 2, y * 2 + 1);
            edge_object(id, (x1 + 1) * 2, y * 2 + 1);
        }
    }

    // A field: ground, then a hedge round it. Tiles that are not open land are left alone.
    void field(int x0, int y0, int x1, int y1, Ground g, int rows, int stage, int tone, const char* boundary = nullptr) {
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x)
                if (soft(x, y) && tdist(x * 8.0 + 4, y * 8.0 + 4) > 7.0) ground(x, y, x, y, g, rows | (stage << 2) | (tone << 4));
        fence_rect(boundary != nullptr ? boundary : hedge(), x0, y0, x1, y1);
    }

    // ---- Free placement with a free rotation -----------------------------------------
    // yaw: degrees counter-clockwise seen from above; at 0 the asset's front faces south.
    bool place_yaw(const char* id, double x, double y, double yaw, double r) {
        double a = std::fmod(yaw, 360.0);
        if (a < 0) a += 360.0;
        const int steps = static_cast<int>(std::lround(a * 64.0 / 90.0)) & 255;
        const CmdResult res = w.execute(cmd::place_object(type(id), static_cast<i32>(std::lround(x * 1000)), static_cast<i32>(std::lround(y * 1000)), steps >> 6, static_cast<i32>(variant()), steps & 63));
        if (!res.ok()) return false;
        const int tx = std::clamp(static_cast<int>(x / 8), 0, kW - 1);
        const int ty = std::clamp(static_cast<int>(y / 8), 0, kH - 1);
        placed[tx][ty].push_back({x, y});
        radii[tx][ty].push_back(r);
        ++counts[id];
        return true;
    }
    // Put exactly here, facing this way; it is a mistake in the generator if it cannot be.
    void set(const char* id, double x, double y, double yaw, double r = 0.35) {
        if (!place_yaw(id, x, y, yaw, r)) {
            std::fprintf(stderr, "mapgen: could not set %s at %.1f, %.1f\n", id, x, y);
            ++failures;
        }
    }
    // The same, but only on open land clear of the track (for things scattered by rule).
    bool strew(const char* id, double x, double y, double yaw, double r, double track_clear = 3.2) {
        if (x < 1.0 || y < 1.0 || x > kW * 8 - 1.0 || y > kH * 8 - 1.0) return false;
        const Tile& t = w.map.tile(static_cast<int>(x / 8), static_cast<int>(y / 8));
        if (static_cast<Ground>(t.ground) == Ground::Water || (t.flags & kTileBlocked) != 0) return false;
        if (tdist(x, y) < track_clear || !room(x, y, r, 1.0)) return false;
        return place_yaw(id, x, y, yaw, r);
    }
    // Someone at the water's edge: on the nearest dry spot to (x, y), facing the water.
    void ashore(const char* id, double x, double y) {
        for (double r = 0.0; r < 14.0; r += 0.5)
            for (int k = 0; k < 16; ++k) {
                const double px = x + r * std::cos(k * 0.3927);
                const double py = y + r * std::sin(k * 0.3927);
                if (px < 1 || py < 1 || px > kW * 8 - 1 || py > kH * 8 - 1) continue;
                if (hard_dist(px, py, true) < 0.5 || !room(px, py, 0.4, 1.0)) continue;
                if (place_yaw(id, px, py, r > 0 ? std::atan2(x - px, -(y - py)) * 180.0 / 3.14159265358979 : any_yaw(), 0.4)) return;
            }
        std::fprintf(stderr, "mapgen: no dry ground for %s near %.1f, %.1f\n", id, x, y);
        ++failures;
    }
    double any_yaw() { return rng.below(360); }
    // A point given in an object's own frame (x to its right... front is -y), in the world.
    static void local(double ox, double oy, double yaw, double lx, double ly, double& wx, double& wy) {
        const double a = yaw * 3.14159265358979 / 180.0;
        wx = ox + lx * std::cos(a) - ly * std::sin(a);
        wy = oy + lx * std::sin(a) + ly * std::cos(a);
    }
    const char* someone() {
        static const char* const k[] = {"person_man_a", "person_man_b", "person_man_c", "person_woman_a", "person_woman_b", "person_woman_c"};
        return k[rng.below(6)];
    }
    // A knot of people standing about, mostly turned towards (fx, fy).
    void people(double cx, double cy, double sx, double sy, int n, double fx, double fy, bool children = false) {
        for (int tries = 0, made = 0; tries < n * 30 && made < n; ++tries) {
            const double x = cx + (rng.below(2001) / 1000.0 - 1.0) * sx;
            const double y = cy + (rng.below(2001) / 1000.0 - 1.0) * sy;
            if (!room(x, y, 0.45, 1.0)) continue;
            // Facing: yaw 0 looks south; towards (dx, dy) is atan2(dx, -dy).
            const double face = std::atan2(fx - x, -(fy - y)) * 180.0 / 3.14159265358979 + (static_cast<int>(rng.below(90)) - 45);
            const char* id = children && rng.below(3) != 0 ? "person_child_a" : someone();
            if (place_yaw(id, x, y, rng.below(5) == 0 ? any_yaw() : face, 0.45)) ++made;
        }
    }
    // A cart with its horse in the shafts and the carter standing by. hitch: metres ahead of the origin.
    void cart(const char* id, double x, double y, double yaw, double hitch, bool horse = true) {
        set(id, x, y, yaw, 1.6);
        double hx = 0;
        double hy = 0;
        if (horse) {
            local(x, y, yaw, 0.0, -hitch, hx, hy);
            set("animal_horse_a", hx, hy, yaw, 1.2);
        }
        local(x, y, yaw, 1.5, -hitch + 0.6, hx, hy);
        set(rng.below(2) != 0 ? "person_man_b" : "person_man_c", hx, hy, yaw + 100.0, 0.4);
    }
    // A bench with people sitting on it (the seats are 0.45 m either side of the middle).
    void bench(double x, double y, double yaw, int sitters) {
        set("prop_life_bench_a", x, y, yaw, 0.9);
        const double seats[2] = {-0.45, 0.45};
        for (int k = 0; k < sitters && k < 2; ++k) {
            double sx = 0;
            double sy = 0;
            local(x, y, yaw, seats[k], 0.018, sx, sy);
            place_yaw(k == 0 ? "person_seated_a" : "person_seated_b", sx, sy, yaw, 0.1);
        }
    }

    // A road or lane along a chain of tiles (each leg runs along one axis).
    void path(Ground gr, std::initializer_list<std::pair<int, int>> pts) {
        const std::pair<int, int>* prev = nullptr;
        for (const std::pair<int, int>& p : pts) {
            if (prev != nullptr) {
                for (int y = std::min(prev->second, p.second); y <= std::max(prev->second, p.second); ++y)
                    for (int x = std::min(prev->first, p.first); x <= std::max(prev->first, p.first); ++x)
                        if (w.map.has_tile(x, y) && ground_at(x, y) != Ground::Water && (w.map.tile(x, y).flags & kTileBlocked) == 0) ground(x, y, x, y, gr);
            }
            prev = &p;
        }
    }

    // ---- Fields ------------------------------------------------------------------------
    // Every parcel has a number; where two numbers meet there is a boundary of some kind.
    int fid[kW][kH] = {};
    int parcels = 0;
    std::map<int, const char*> enclosed; // parcels that are fenced or walled all round (stock)
    int parcel(int x0, int y0, int x1, int y1, Ground gr, int rows, int stage) {
        const int id = ++parcels;
        const int tone = static_cast<int>(rng.below(16));
        for (int y = std::max(0, y0); y <= std::min(kH - 1, y1); ++y)
            for (int x = std::max(0, x0); x <= std::min(kW - 1, x1); ++x) {
                if (!soft(x, y) || tdist(x * 8.0 + 4, y * 8.0 + 4) < 6.6) continue;
                const Ground was = ground_at(x, y);
                if (fid[x][y] == 0 && was != Ground::Grass && was != Ground::Meadow) continue; // woods, gardens, gravel bars stay
                ground(x, y, x, y, gr, rows | (stage << 2) | (tone << 4));
                fid[x][y] = id;
            }
        return id;
    }
    // A furlong: a block of strips side by side, as the open fields were divided. along_y:
    // the strips run north-south. Strips differ in width and stop short at ragged ends.
    void furlong(int x0, int y0, int x1, int y1, bool along_y, int wmin, int wmax) {
        static const Ground kCrops[] = {Ground::FieldCereal, Ground::FieldCereal, Ground::FieldCereal, Ground::FieldRapeseed, Ground::FieldRoots, Ground::FieldRoots,
                                        Ground::FieldPloughed, Ground::FieldPloughed, Ground::Pasture, Ground::Meadow, Ground::Meadow, Ground::FieldCereal};
        Ground last = Ground::Count;
        for (int at = along_y ? x0 : y0; at <= (along_y ? x1 : y1);) {
            const int wd = wmin + static_cast<int>(rng.below(static_cast<u32>(wmax - wmin + 1)));
            Ground crop = kCrops[rng.below(12)];
            if (crop == last) crop = kCrops[rng.below(12)];
            last = crop;
            const int trim_a = rng.below(4) == 0 ? 1 + static_cast<int>(rng.below(2)) : 0;
            const int trim_b = rng.below(4) == 0 ? 1 + static_cast<int>(rng.below(2)) : 0;
            const int stage = crop == Ground::FieldCereal ? static_cast<int>(rng.below(3)) : 0;
            const int rows = rng.below(6) == 0 ? (along_y ? 0 : 1) : (along_y ? 1 : 0); // now and then ploughed across
            const int hi = std::min(at + wd - 1, along_y ? x1 : y1);
            if (along_y) parcel(at, y0 + trim_a, hi, y1 - trim_b, crop, rows, stage);
            else parcel(x0 + trim_a, at, x1 - trim_b, hi, crop, rows, stage);
            at += wd;
        }
    }
    // Hedges, fences, walls, or nothing but a change of crop, wherever two parcels meet.
    void boundaries() {
        for (int hy = 1; hy < kH * 2; ++hy) {
            for (int hx = 1; hx < kW * 2; ++hx) {
                if (((hx ^ hy) & 1) == 0) continue;
                const bool along_x = (hx & 1) != 0;
                const int tx = along_x ? (hx - 1) / 2 : hx / 2;
                const int ty = along_x ? hy / 2 : (hy - 1) / 2;
                const int ax = along_x ? tx : tx - 1;
                const int ay = along_x ? ty - 1 : ty;
                if (!w.map.has_tile(ax, ay) || !w.map.has_tile(tx, ty)) continue;
                const int a = fid[ax][ay];
                const int b = fid[tx][ty];
                if (a == b) continue;
                const int lo = std::min(a, b);
                const int hi = std::max(a, b);
                const char* id = nullptr;
                const auto ea = enclosed.find(a);
                const auto eb = enclosed.find(b);
                const double pick = hash01(lo, hi, 77);
                if (ea != enclosed.end()) id = ea->second;
                else if (eb != enclosed.end()) id = eb->second;
                else if (lo == 0) id = pick < 0.5 ? "hedge_8m_a" : (pick < 0.62 ? "prop_rail_fence_8m" : nullptr); // a field against open grass
                else id = pick < 0.34 ? "hedge_8m_a" : (pick < 0.5 ? "hedge_8m_b" : (pick < 0.62 ? "prop_rail_fence_8m" : (pick < 0.71 ? "prop_village_wall_stone_8m" : nullptr)));
                if (id == nullptr) continue;
                const double gap = hash01(hx, hy, 78);
                if (gap < 0.09) continue; // a gap where the hedge has died or a cart goes through
                if (gap < 0.13 && std::strncmp(id, "hedge", 5) == 0) id = "hedge_gap_8m"; // a field gate
                edge_object(id, hx, hy);
            }
        }
    }
};

} // namespace

// A building by the tile of its south-west corner. rot: 0 front faces south, 1 east, 2 north, 3 west.
struct Bld {
    const char* id;
    int x, y, rot;
};
const Bld kBuildings[] = {
    // The railway.
    {"station_building_a", 23, 18, 3}, // front to platform 1
    {"signal_box_a", 23, 10, 3},       // by the level crossing, looking down the yard
    {"water_tower_a", 23, 26, 0},
    {"coal_stage_a", 17, 16, 1},       // faces the back siding
    {"prop_rail_hut", 32, 53, 0},      // platelayers' hut in the cutting before the tunnel
    {"prop_rail_hut", 53, 30, 3},      // and by the river bridge
    // The market square: an L of paving with an arm to the east and a nook to the north.
    {"inn_a", 28, 20, 0},
    {"shop_a", 32, 19, 0},
    {"shop_b", 33, 19, 0},
    {"house_corner_a", 27, 19, 1},
    {"shop_b", 27, 17, 1},
    {"house_terrace_a", 27, 16, 1},
    {"shop_a", 28, 15, 2},
    {"house_terrace_a", 30, 15, 2},
    {"shop_b", 31, 15, 2},
    {"house_corner_a", 32, 16, 2},
    {"house_terrace_b", 33, 16, 2},
    // High Street, east to the church.
    {"house_timber_a", 34, 17, 2},
    {"house_terrace_a", 34, 19, 0},
    {"house_terrace_b", 35, 19, 0},
    {"school_a", 35, 17, 2},
    {"house_cottage_b", 36, 17, 2},
    {"smithy_a", 37, 18, 2},
    {"house_cottage_a", 38, 18, 2},
    {"church_a", 38, 21, 0},           // on its rise, in a walled yard
    {"house_villa_a", 41, 20, 0},      // the vicarage
    // Station Road, the forecourt and Railway Terrace.
    {"house_terrace_a", 26, 19, 0},
    {"house_terrace_b", 26, 17, 2},
    {"shop_a", 24, 20, 0},
    {"house_terrace_a", 25, 20, 0},
    {"house_terrace_a", 24, 16, 3},
    {"house_terrace_b", 24, 15, 3},
    {"house_terrace_a", 24, 14, 3},
    {"house_terrace_b", 24, 13, 3},
    // Pond Lane, a dead end behind the inn.
    {"house_villa_a", 28, 21, 3},
    {"house_cottage_a", 26, 21, 1},
    // Bridge Street, down to the river.
    {"house_terrace_a", 30, 21, 1},
    {"house_terrace_b", 30, 22, 1},
    {"house_cottage_a", 30, 23, 1},
    {"shop_b", 32, 21, 3},
    {"house_timber_a", 32, 22, 3},
    {"house_cottage_c", 33, 23, 3},
    {"house_cottage_b", 31, 24, 1},
    {"house_cottage_c", 31, 26, 1},
    {"house_cottage_a", 32, 28, 1},
    {"house_timber_a", 30, 32, 2},     // the mill house by the weir (the wheel has no asset yet)
    // South Street and West Lane.
    {"house_terrace_b", 28, 14, 1},
    {"house_cottage_a", 28, 12, 2},
    {"house_terrace_a", 30, 14, 3},
    {"house_cottage_b", 30, 13, 3},
    {"house_cottage_c", 31, 11, 3},
    {"house_cottage_a", 29, 10, 1},
    {"house_timber_a", 31, 9, 3},
    {"house_villa_a", 27, 10, 3},
    {"house_cottage_b", 25, 12, 1},
    // Church Farm: the farm the village grew round.
    {"farmhouse_a", 33, 13, 0},
    {"barn_a", 35, 12, 0},
    {"shed_cart_a", 34, 11, 2},
    // Meadow Farm, in the south-west.
    {"farmhouse_a", 8, 8, 0},
    {"barn_a", 6, 8, 0},
    {"shed_cart_a", 5, 7, 1},
    {"shed_cart_a", 7, 6, 2},
    // Home Farm, north of the river.
    {"farmhouse_a", 37, 44, 0},
    {"barn_a", 40, 44, 0},
    {"shed_cart_a", 36, 44, 0},
    {"shed_cart_a", 38, 42, 2},
    // The windmill on its knoll, sails to the west: into the afternoon sun.
    {"windmill_tower_a", 13, 16, 3},
};

int main(int argc, char** argv) {
    std::string out_path = "content/maps/hollowbrook.wbmap";
    std::string content_dir = "content";
    for (int i = 1; i + 1 < argc; ++i) {
        if (std::strcmp(argv[i], "--out") == 0) out_path = argv[i + 1];
        if (std::strcmp(argv[i], "--content") == 0) content_dir = argv[i + 1];
    }
    std::string err;
    Gen g;
    g.content = load_content_dir(content_dir.c_str(), &err);
    if (g.content == nullptr) {
        std::fprintf(stderr, "mapgen: %s\n", err.c_str());
        return 1;
    }
    g.rng.seed(kSeed);
    g.fixed.assign((kW + 1) * (kH + 1), -1);
    g.height.assign((kW + 1) * (kH + 1), 0);

    // ---- 1. The railway, on paper -------------------------------------------------
    // The loop, clockwise from the level crossing south of the station.
    Route loop;
    loop.t = Turtle::at(22, 8, kEdgeS, 0);
    loop.level = kTerrace;
    loop.fwd(19);    // column 22 northwards, y 8..26: the crossing, the points, the platforms (y 12..24)
    loop.right();
    loop.fwd(6);     // the S-bend out of the station, on the embankment above the pond
    loop.left();
    loop.fwd(1);     // column 25, y 30
    loop.bridge(10); // the viaduct, y 31..40
    loop.fwd(2);
    loop.up(3);      // the climb up the north bank: level 12
    loop.fwd(1);     // y 46
    loop.right();
    loop.fwd(11);    // the long diagonal up through the cutting
    loop.right();
    loop.fwd(3);     // row 52 eastwards from x 31
    loop.up(2);      // level 14
    loop.fwd(2);
    loop.tunnel(9);  // under the spur, x 38..46
    loop.fwd(5);
    loop.right();
    loop.fwd(7);     // round to the south
    loop.right();
    loop.fwd(1);     // column 55 southwards from y 48
    loop.down(4);    // level 10
    loop.fwd(2);
    loop.right();
    loop.fwd(6);     // the S-bend down to the river
    loop.left();
    loop.fwd(1);     // column 52 southwards from y 38
    loop.down(4);    // level 6
    loop.fwd(6);     // along the river, on the flood plain
    loop.bridge(5);  // the low river bridge, y 27..23
    loop.fwd(2);     // the lane's level crossing is at y 21
    loop.up(3);      // level 9
    loop.fwd(2);
    loop.right();
    loop.fwd(17);    // the long diagonal through the ridge cutting
    loop.right();
    loop.fwd(8);     // row 7 westwards, x 43..36
    loop.left();
    loop.fwd(6);     // the S-bend of the south side
    loop.right();
    loop.fwd(7);     // row 4, x 32..26; South Street crosses at x 30
    loop.right();
    loop.fwd(7);     // round into the station
    loop.right();
    if (loop.t.hx != 45 || loop.t.hy != 16 || loop.t.heading != 0 || loop.level != kTerrace) {
        std::fprintf(stderr, "mapgen: the loop does not close (ends at %d,%d heading %u level %d)\n", loop.t.hx, loop.t.hy, loop.t.heading, loop.level);
        return 1;
    }
    const auto branch = [](int x, int y, std::initializer_list<int> moves) { // moves: +n forward, -1 turn left, -2 turn right
        Route r;
        r.t = Turtle::at(x, y, kEdgeS, 0);
        r.level = kTerrace;
        for (const int m : moves) {
            if (m == -1) r.left();
            else if (m == -2) r.right();
            else r.fwd(m);
        }
        return r;
    };
    const Route p2 = branch(22, 10, {-1, 2, -2, 15, -2, 2});      // platform 2: column 21, y 11..25; back into the main line in row 26
    const Route siding = branch(21, 11, {-1, 2, -2, 12, -2, 2});  // the goods loop: column 20, y 12..23; back into platform 2's track in row 24
    const Route yard_a = branch(20, 12, {-1, 2, -2, 8});          // the shed road: column 19, y 13..20
    const Route yard_b = branch(19, 13, {-1, 2, -2, 6});          // the coal road: column 18, y 14..19
    const Route headshunt = branch(20, 9, {3});                   // column 20, y 9..11
    const Route* const routes[] = {&loop, &p2, &siding, &yard_a, &yard_b, &headshunt};

    // ---- 2. What the land must do --------------------------------------------------
    for (const Route* r : routes) {
        for (const TrackTile& t : r->tiles) {
            if (t.layer != kLayerSurface) continue;
            const Edge in = t.dir != 0 ? kPieceEndB[t.piece] : kPieceEndA[t.piece];
            const Edge edges[2] = {in, opposite_edge(in)};
            const int levels[2] = {t.lv_in, t.lv_out};
            if (t.lv_in == t.lv_out) {
                g.fix_tile(t.x, t.y, t.lv_in);
                continue;
            }
            for (int k = 0; k < 2; ++k) {
                switch (edges[k]) {
                case kEdgeS: g.fix(t.x, t.y, levels[k]); g.fix(t.x + 1, t.y, levels[k]); break;
                case kEdgeN: g.fix(t.x, t.y + 1, levels[k]); g.fix(t.x + 1, t.y + 1, levels[k]); break;
                case kEdgeW: g.fix(t.x, t.y, levels[k]); g.fix(t.x, t.y + 1, levels[k]); break;
                default: g.fix(t.x + 1, t.y, levels[k]); g.fix(t.x + 1, t.y + 1, levels[k]); break;
                }
            }
        }
    }
    // The ford: a gravel shoal across the river with its top exactly at the water's surface.
    for (int y = 38; y <= 40; ++y)
        for (int x = 44; x <= 45; ++x) g.fix(x, y, kWaterLow);
    // Water: the bed, and a bank one level above the water (unless the railway already decided).
    for (int y = 0; y <= kH; ++y)
        for (int x = 0; x <= kW; ++x) {
            const int h = water_corner(x, y);
            if (h >= 0 && g.fixed[Gen::ci(x, y)] < 0) g.fix(x, y, h);
        }
    // Level ground where people built on it.
    g.fix_rect(17, 8, 23, 26, kTerrace);   // the station and the goods yard
    g.fix_rect(23, 9, 33, 22, kTerrace);   // the old middle of the village
    g.fix_rect(37, 20, 40, 24, 11);        // the churchyard
    g.fix_rect(5, 6, 9, 9, kTerrace);      // Meadow Farm
    g.fix_rect(36, 42, 40, 45, 7);         // Home Farm, on the valley side
    g.fix_rect(13, 16, 14, 17, 15);        // the top of the mill knoll
    g.fix_tile(30, 32, 4);                 // the mill house, just above the tail water
    // Every other building stands level at whatever height the land has there.
    for (const Bld& b : kBuildings) {
        const ObjectType& t = g.content->objects[static_cast<std::size_t>(g.type(b.id))];
        const int fw = (b.rot & 1) != 0 ? t.fp_h : t.fp_w;
        const int fh = (b.rot & 1) != 0 ? t.fp_w : t.fp_h;
        int level = -1;
        for (int y = b.y; y <= b.y + fh; ++y)
            for (int x = b.x; x <= b.x + fw; ++x)
                if (g.fixed[Gen::ci(x, y)] >= 0) level = std::max(level, g.fixed[Gen::ci(x, y)]);
        if (level < 0) level = static_cast<int>(std::lround(natural(b.x + fw / 2.0, b.y + fh / 2.0)));
        g.fix_rect(b.x, b.y, b.x + fw - 1, b.y + fh - 1, level);
    }
    // Fixed corners next to each other must already agree with the slope rule.
    for (int y = 0; y <= kH; ++y)
        for (int x = 0; x <= kW; ++x) {
            const int f = g.fixed[Gen::ci(x, y)];
            if (f < 0) continue;
            for (int e = 1; e <= 2; ++e) {
                const int nx = x + kEdgeDx[e];
                const int ny = y + kEdgeDy[e];
                if (nx > kW || ny > kH || g.fixed[Gen::ci(nx, ny)] < 0) continue;
                if (std::abs(g.fixed[Gen::ci(nx, ny)] - f) > kMaxCornerStep) {
                    std::fprintf(stderr, "mapgen: corners %d,%d (level %d) and %d,%d (level %d) are too far apart\n", x, y, f, nx, ny, g.fixed[Gen::ci(nx, ny)]);
                    ++g.failures;
                }
            }
        }

    // ---- 3. The land ---------------------------------------------------------------
    for (int y = 0; y <= kH; ++y)
        for (int x = 0; x <= kW; ++x) {
            const int f = g.fixed[Gen::ci(x, y)];
            g.height[Gen::ci(x, y)] = f >= 0 ? f : static_cast<int>(std::lround(natural(x, y)));
        }
    // Free corners give way until no edge is steeper than 3 levels (the rule allows 4).
    for (int pass = 0; pass < 200; ++pass) {
        bool changed = false;
        for (int y = 0; y <= kH; ++y) {
            for (int x = 0; x <= kW; ++x) {
                if (g.fixed[Gen::ci(x, y)] >= 0) continue;
                int lo = 0;
                int hi = kMaxHeight;
                for (int e = 0; e < 4; ++e) {
                    const int nx = x + kEdgeDx[e];
                    const int ny = y + kEdgeDy[e];
                    if (nx < 0 || ny < 0 || nx > kW || ny > kH) continue;
                    lo = std::max(lo, g.height[Gen::ci(nx, ny)] - 3);
                    hi = std::min(hi, g.height[Gen::ci(nx, ny)] + 3);
                }
                int& h = g.height[Gen::ci(x, y)];
                const int want = lo > hi ? (lo + hi) / 2 : std::clamp(h, lo, hi);
                if (want != h) {
                    h = want;
                    changed = true;
                }
            }
        }
        if (!changed) break;
    }
    // The tunnel needs the hill over it, and a bridge needs the land under it.
    for (const TrackTile& t : loop.tiles) {
        if (t.layer == kLayerSurface) continue;
        for (int dy = 0; dy <= 1; ++dy)
            for (int dx = 0; dx <= 1; ++dx) {
                const int h = g.height[Gen::ci(t.x + dx, t.y + dy)];
                if (t.layer == kLayerTunnel ? h < t.lv_in : h > t.lv_in) {
                    std::fprintf(stderr, "mapgen: the land is in the way of the %s at %d,%d (level %d, track %d)\n", t.layer == kLayerTunnel ? "tunnel" : "bridge", t.x, t.y, h, t.lv_in);
                    ++g.failures;
                }
            }
    }

    g.w.init(g.content, kW, kH, 0, kSeed);
    g.w.map.name = "Hollowbrook";
    g.w.companies[0].name = "Hollowbrook Valley Railway";
    for (int y = 0; y <= kH; ++y)
        for (int x = 0; x <= kW; ++x) g.w.map.set_corner(x, y, g.height[Gen::ci(x, y)]);
    int bx = 0;
    int by = 0;
    if (!g.w.map.heights_valid(&bx, &by)) {
        std::fprintf(stderr, "mapgen: the land breaks the slope rule at corner %d,%d\n", bx, by);
        return 1;
    }
    g.run(cmd::set_calendar_date(1905, 131), "calendar"); // 12 May

    // ---- 4. Water --------------------------------------------------------------------
    for (int y = 0; y < kH; ++y)
        for (int x = 0; x < kW; ++x) {
            const int lv = water_level_near(x, y);
            if (lv != 0 && g.w.map.tile_low(x, y) < lv) g.run(cmd::set_water(x, y, x, y, lv), "water");
        }

    // ---- 5. The railway, for real ------------------------------------------------------
    for (const Route* r : routes) {
        for (std::size_t i = 0; i < r->tiles.size(); ++i) {
            const TrackTile& t = r->tiles[i];
            if (t.layer == kLayerSurface) {
                const CmdResult res = g.w.execute(cmd::build_track(t.x, t.y, piece_bit(t.piece)));
                if (!res.ok() && res.err != Err::AlreadyBuilt) {
                    std::fprintf(stderr, "mapgen: track at %d,%d: %s\n", t.x, t.y, err_text(res.err));
                    ++g.failures;
                }
                continue;
            }
            std::size_t j = i;
            while (j + 1 < r->tiles.size() && r->tiles[j + 1].layer == t.layer) ++j;
            const TrackTile& e = r->tiles[j];
            g.run(t.layer == kLayerBridge ? cmd::build_bridge(t.x, t.y, e.x, e.y, t.lv_in) : cmd::build_tunnel(t.x, t.y, e.x, e.y, t.lv_in), "structure");
            i = j;
        }
    }
    // One station: the goods loop, platform 2 and platform 1 on the main line. Its tracks are
    // numbered in tile order, so look them up by their column (track_of, below).
    const u32 station = g.run(cmd::build_station(20, 14, kAxisNS, 10, 0), "station").id;
    g.run(cmd::build_station(21, 12, kAxisNS, 12, kTilePlatformA, station), "station"); // platform on the west side
    g.run(cmd::build_station(22, 12, kAxisNS, 13, kTilePlatformB, station), "station"); // platform on the east side, by the building
    g.run(cmd::set_name(1, station, "Hollowbrook"), "name");

    // How far every point is from the nearest track: nothing is planted in the way.
    present::Terrain terrain;
    terrain.build(g.w.map);
    present::TrackGeometry geo;
    {
        present::GeometryOptions opt;
        opt.straight_step_m = 1.0;
        opt.curve_step_m = 0.5;
        present::build_track_geometry(g.w.map, &terrain, opt, geo);
        g.track_dist.assign(static_cast<std::size_t>(kW * 8) * (kH * 8), 99.0);
        for (const present::CentreLine& line : geo.lines) {
            for (const present::RailSample& s : line.samples) {
                if (s.layer == kLayerTunnel && terrain.height(s.pos.x, s.pos.y) - s.pos.z > 2.0) continue; // under the hill
                for (int iy = static_cast<int>(s.pos.y) - 14; iy <= static_cast<int>(s.pos.y) + 14; ++iy) {
                    for (int ix = static_cast<int>(s.pos.x) - 14; ix <= static_cast<int>(s.pos.x) + 14; ++ix) {
                        if (ix < 0 || iy < 0 || ix >= kW * 8 || iy >= kH * 8) continue;
                        double& d = g.track_dist[static_cast<std::size_t>(iy) * (kW * 8) + static_cast<std::size_t>(ix)];
                        d = std::min(d, std::hypot(ix + 0.5 - s.pos.x, iy + 0.5 - s.pos.y));
                    }
                }
            }
        }
    }

    // ---- 6. Ground: woods, water meadows, gravel bars, roads ---------------------------
    // Woods have ragged edges: the outline is a few named shapes pushed about by noise.
    const auto wood_edge = [](double cx, double cy) { return 1.7 * fbm(cx / 6.0, cy / 6.0, 40) + 1.1 * fbm(cx / 2.3, cy / 2.3, 44); };
    const auto wooded = [&](double cx, double cy) {
        const double e = wood_edge(cx, cy);
        const double h = natural(cx, cy);
        if (cy > 49.0 && h > 16.9 + 2.6 * e + 3.2 * fbm(cx / 13.0, cy / 13.0, 46)) {           // the ridge and the spur, in stands
            if (std::hypot((cx - 17.5) / 5.2, (cy - 57.0) / 3.4) < 1.0 + 0.3 * e) return false;  // the high pasture, open to the sky
            if (std::hypot((cx - 31.0) / 3.4, (cy - 59.5) / 2.2) < 1.0 + 0.4 * e) return false;  // a clearing with a hay meadow
            if (std::fabs(cx - 51.5 - 0.25 * (cy - 55.0)) < 0.55 && cy > 54.0) return false;     // a ride up through the trees
            if (std::hypot((cx - 59.0) / 2.4, (cy - 57.0) / 1.8) < 1.0) return false;            // a felled patch
            return true;
        }
        if (d_ellipse(cx, cy, 13.5, 44.2, 6.8, 2.9) < 0.7 * e) return true;                      // Pond Wood, on the north shore
        if (d_ellipse(cx, cy, 4.0, 53.5, 5.5, 6.0) < 0.9 * e) return true;                       // the north-west hanger
        if (d_ellipse(cx, cy, 60.2, 38.5, 3.0, 4.6) < 0.8 * e) return true;                      // East Hill wood
        if (d_ellipse(cx, cy, 3.4, 22.6, 2.3, 3.4) < 0.6 * e) return true;                       // Cuckoo Copse, west
        if (d_ellipse(cx, cy, 56.6, 10.4, 2.2, 1.5) < 0.5 * e) return true;                      // a copse on the ridge end
        if (d_ellipse(cx, cy, 18.6, 2.3, 2.6, 1.4) < 0.5 * e) return true;                       // and one in the south
        return false;
    };
    for (int y = 0; y < kH; ++y) {
        for (int x = 0; x < kW; ++x) {
            if (g.ground_at(x, y) == Ground::Water || !g.soft(x, y)) continue;
            const double cx = x + 0.5;
            const double cy = y + 0.5;
            const double dw = std::min(d_upper(std::min(cx, kWeirX), cy), d_lower(std::max(cx, kWeirX), cy));
            Ground gr = Ground::Grass;
            if (wooded(cx, cy)) gr = Ground::ForestFloor;
            else if (dw < 2.6 + 1.2 * fbm(cx / 5.0, cy / 5.0, 43)) gr = Ground::Meadow; // water meadows
            else if (cy > 40.0 && fbm(cx / 6.0, cy / 6.0, 41) > 0.14) gr = Ground::Meadow;
            if (gr != Ground::Grass) g.ground(x, y, x, y, gr, static_cast<int>(g.rng.below(16)) << 4);
        }
    }
    // Shallow gravel on the inside of the bends, and at the ford.
    const auto gravel_bar = [&](double cx, double cy, double r) {
        for (int y = static_cast<int>(cy - r); y <= static_cast<int>(cy + r); ++y)
            for (int x = static_cast<int>(cx - r); x <= static_cast<int>(cx + r); ++x)
                if (g.w.map.has_tile(x, y) && g.soft(x, y) && std::hypot(x + 0.5 - cx, y + 0.5 - cy) < r && g.hard_dist(x * 8.0 + 4, y * 8.0 + 4, true) < 4.5) g.ground(x, y, x, y, Ground::Sand);
    };
    gravel_bar(6.0, 40.6, 1.8);   // inside the second bend of the upper river
    gravel_bar(8.6, 37.2, 1.6);
    gravel_bar(39.6, 37.0, 1.9);  // inside the bend below the village
    gravel_bar(46.4, 34.6, 2.0);  // the head of the slow reach
    gravel_bar(50.6, 28.4, 1.7);
    gravel_bar(44.5, 40.4, 1.5);  // the ford
    gravel_bar(44.5, 37.2, 1.5);

    g.ground(17, 12, 19, 21, Ground::Gravel);        // the goods yard
    g.ground(17, 9, 19, 11, Ground::Gravel);         // its entrance from the lane
    g.ground(20, 9, 22, 26, Ground::Gravel);         // the station's tracks
    g.ground(23, 11, 23, 25, Ground::Paving);        // behind platform 1
    g.ground(24, 17, 25, 19, Ground::Paving);        // the station forecourt
    g.ground(28, 16, 31, 19, Ground::Paving);        // the market square ...
    g.ground(32, 17, 33, 18, Ground::Paving);        // ... its arm to the east ...
    g.ground(30, 20, 31, 20, Ground::Paving);        // ... and the nook where Bridge Street leaves
    g.path(Ground::RoadCobble, {{26, 18}, {27, 18}});                                     // Station Road
    g.path(Ground::RoadCobble, {{34, 18}, {36, 18}, {36, 19}, {43, 19}});                 // High Street, with its dog-leg
    g.path(Ground::RoadCobble, {{37, 20}, {37, 21}});                                     // Church Lane
    g.path(Ground::RoadCobble, {{31, 21}, {31, 23}, {32, 23}, {32, 27}, {33, 27}, {33, 34}}); // Bridge Street
    g.path(Ground::RoadCobble, {{29, 15}, {29, 12}, {30, 12}, {30, 5}});                  // South Street
    g.path(Ground::RoadCobble, {{30, 4}, {30, 0}});                                       // over the line and away south, between the poplars
    g.path(Ground::RoadCobble, {{28, 13}, {26, 13}, {26, 8}, {21, 8}});                   // West Lane, down to the crossing
    g.path(Ground::RoadCobble, {{27, 20}, {27, 23}, {26, 23}});                           // Pond Lane
    g.path(Ground::LaneDirt, {{31, 12}, {33, 12}});                                       // into Church Farm
    g.ground(34, 12, 34, 13, Ground::Gravel);                                             // its yard
    g.path(Ground::LaneDirt, {{20, 8}, {9, 8}, {9, 7}});                                  // west past the mill to Meadow Farm
    g.ground(6, 7, 8, 7, Ground::Gravel);
    g.path(Ground::LaneDirt, {{16, 9}, {16, 12}, {15, 12}, {15, 15}});                    // up the knoll to the mill
    g.path(Ground::LaneDirt, {{12, 8}, {12, 11}, {11, 11}, {11, 14}, {9, 14}});           // to the field pond
    g.path(Ground::LaneDirt, {{32, 31}, {31, 31}, {31, 32}});                             // to the mill house
    g.path(Ground::LaneDirt, {{43, 20}, {43, 26}, {44, 26}, {44, 36}});                   // Ford Lane ...
    g.path(Ground::LaneDirt, {{44, 41}, {44, 43}, {41, 43}});                             // ... and up from the ford to Home Farm
    g.ground(36, 43, 40, 43, Ground::Gravel);                                             // Home Farm's yard
    g.ground(38, 44, 39, 44, Ground::Gravel);
    g.path(Ground::LaneDirt, {{43, 21}, {47, 21}, {47, 22}, {51, 22}, {51, 21}, {63, 21}}); // the east lane, over the line at (52, 21)
    // Bridge Street meets the stone bridge, and a lane goes on to Home Farm.
    {
        int y0 = 99;
        int y1 = -1;
        for (int y = 30; y <= 40; ++y)
            if (g.ground_at(33, y) == Ground::Water) {
                y0 = std::min(y0, y);
                y1 = std::max(y1, y);
            }
        if (y1 - y0 == 1) {
            g.building("bridge_road_stone_a", 33, y0, 0);
        } else {
            std::fprintf(stderr, "mapgen: the river is %d tiles wide at Bridge Street (y %d..%d), the bridge needs 2\n", y1 - y0 + 1, y0, y1);
            ++g.failures;
        }
        g.path(Ground::LaneDirt, {{33, y1 + 1}, {33, 43}, {35, 43}});
    }
    g.ground(44, 37, 44, 40, Ground::Sand); // the ford: a gravel shoal just at the surface

    // ---- 7. Buildings ------------------------------------------------------------------
    for (const Bld& b : kBuildings) g.building(b.id, b.x, b.y, b.rot);

    // ---- 8. The station and the goods yard --------------------------------------------
    // Track centres: goods loop x 164, platform 2 x 172, main line x 180 (metres). Platform 1
    // lies east of the main line (x 181.6..184), platform 2 west of its track (x 168..170.4).
    g.put("goods_shed_a", 156.0, 136.0, 0, 3.0);           // the shed road runs through it
    g.put("footbridge_a", 176.0, 172.0, 0, 1.0);           // across both platform tracks
    g.set("prop_rail_water_crane", 182.4, 203.0, 270);
    g.set("prop_rail_water_crane", 169.6, 195.0, 90);
    for (int k = 0; k < 6; ++k) {
        g.set("prop_life_lamp_gas_a", 183.3, 100.0 + k * 19.0, 0, 0.3);
        if (k < 5) g.set("prop_life_lamp_gas_a", 168.7, 104.0 + k * 20.0, 0, 0.3);
    }
    g.bench(183.4, 112.0, 270, 2);
    g.bench(183.4, 131.0, 270, 1);
    g.bench(183.4, 166.0, 270, 2);
    g.bench(168.6, 126.0, 90, 1);
    g.bench(168.6, 158.0, 90, 0);
    g.set("prop_life_luggage_trolley", 182.9, 140.5, 8);
    g.set("person_porter_a", 183.2, 142.2, 200);
    g.set("prop_life_trunks", 182.8, 121.0, 80);
    g.set("prop_life_trunks", 183.1, 176.5, 15);
    g.set("prop_life_trunks", 169.2, 141.0, 100);
    g.set("prop_life_milk_churns", 183.0, 189.0, 0);
    g.set("prop_life_milk_churns", 182.7, 191.2, 40);
    g.set("prop_life_crates", 183.2, 99.0, 20);
    g.set("person_stationmaster_a", 182.6, 150.0, 262);    // watching the train in from his door
    g.set("person_guard_a", 182.3, 118.0, 250);            // by where the brake coach stops
    g.people(182.9, 132.0, 0.8, 9.0, 7, 180.0, 132.0);     // the waiting crowd, facing the track
    g.people(182.9, 160.0, 0.8, 11.0, 8, 180.0, 160.0);
    g.people(182.9, 184.0, 0.8, 7.0, 4, 180.0, 184.0);
    g.people(169.3, 150.0, 0.8, 30.0, 5, 172.0, 150.0);    // a few on platform 2
    g.people(196.0, 148.0, 5.0, 8.0, 5, 188.0, 152.0);     // on the forecourt
    g.cart("prop_life_wagon_delivery", 200.5, 142.0, 185, 2.65);
    g.cart("prop_life_carriage", 196.5, 156.5, 5, 1.95, false);
    g.set("prop_life_postbox", 193.0, 161.2, 180, 0.3);
    g.set("prop_life_lamp_gas_a", 193.2, 137.0, 0, 0.3);
    g.set("prop_life_lamp_gas_a", 205.5, 159.0, 0, 0.3);
    // Semaphores: a starter at the north end of each track, a home signal on each approach.
    g.set("prop_rail_signal_semaphore_a", 182.5, 209.0, 0);
    g.set("prop_rail_signal_semaphore_a", 169.4, 201.0, 0);
    g.set("prop_rail_signal_semaphore_a", 161.4, 189.0, 0);
    g.set("prop_rail_signal_semaphore_a", 182.5, 58.0, 0);
    g.set("prop_rail_buffer_stop", 156.0, 167.4, 0);       // the ends of the two yard roads and the headshunt
    g.set("prop_rail_buffer_stop", 148.0, 159.4, 0);
    g.set("prop_rail_buffer_stop", 164.0, 72.6, 180);
    for (const auto& lv : {std::pair<double, double>{178.0, 82.0}, {170.0, 90.0}, {162.0, 98.0}, {154.0, 106.0}, {169.8, 196.0}, {178.2, 211.0}}) g.set("prop_rail_point_lever", lv.first, lv.second, 90, 0.3);
    // The yard: work in progress everywhere, clear of the rails.
    const double yard[][4] = { // x, y, yaw, kind (0 crates 1 barrels 2 sacks 3 churns 4 trolley 5 woodpile 6 handcart 7 wheelbarrow)
        {151.6, 124.0, 12, 0}, {152.4, 126.6, 80, 0}, {151.8, 129.4, 33, 2}, {152.2, 133.0, 0, 1}, {151.7, 139.0, 64, 0}, {152.3, 142.2, 10, 2}, {151.9, 146.5, 45, 3},
        {152.6, 150.0, 20, 4}, {144.0, 122.5, 8, 1}, {143.2, 126.0, 70, 1}, {142.8, 137.5, 30, 5}, {143.6, 146.0, 10, 0}, {143.0, 149.5, 55, 2}, {141.0, 153.5, 0, 5},
        {144.2, 156.0, 25, 6}, {139.5, 118.0, 300, 7}, {160.0, 104.0, 15, 0}, {159.6, 107.5, 50, 1}, {152.0, 112.0, 5, 2}, {140.0, 108.5, 70, 0}, {142.5, 101.0, 20, 3},
        {151.5, 158.0, 75, 0}, {152.6, 161.5, 15, 1}, {144.5, 163.5, 40, 2}, {139.0, 141.0, 85, 0}, {138.6, 144.2, 10, 0},
    };
    const char* const kYardKinds[] = {"prop_life_crates", "prop_life_barrels", "prop_life_sacks", "prop_life_milk_churns", "prop_life_luggage_trolley", "prop_life_woodpile", "prop_life_handcart", "prop_life_wheelbarrow"};
    for (const auto& y : yard) g.set(kYardKinds[static_cast<int>(y[3])], y[0], y[1], y[2], 0.8);
    g.cart("prop_life_wagon_delivery", 141.5, 92.0, 350, 2.65);  // loading at the yard gate
    g.cart("prop_life_cart_hay", 144.5, 113.0, 160, 2.55);
    g.cart("prop_life_wagon_delivery", 141.0, 131.5, 5, 2.65);   // coal being bagged at the stage
    g.people(151.5, 136.0, 1.2, 16.0, 5, 156.0, 136.0);          // men working the shed road
    g.people(141.5, 136.0, 2.0, 5.0, 3, 138.0, 132.0);
    g.set("person_man_a", 186.4, 78.0, 260);                      // the crossing keeper at his gate
    // Level crossings: a timber deck and four gates each.
    const auto crossing = [&](int tx, int ty, bool track_ew) {
        const double cx = tx * 8.0 + 4.0;
        const double cy = ty * 8.0 + 4.0;
        g.put("prop_rail_crossing_deck", cx, cy, track_ew ? 1 : 0, 0.5);
        for (const double side : {-1.0, 1.0}) {
            if (track_ew) { // the road runs north-south
                g.put("prop_rail_crossing_gate", cx - 3.0, cy + side * 3.6, 0, 0.3);
                g.put("prop_rail_crossing_gate", cx + 3.0, cy + side * 3.6, 2, 0.3);
            } else {
                g.put("prop_rail_crossing_gate", cx + side * 3.6, cy - 3.0, 1, 0.3);
                g.put("prop_rail_crossing_gate", cx + side * 3.6, cy + 3.0, 3, 0.3);
            }
        }
    };
    crossing(22, 8, false);  // West Lane, south of the station
    crossing(30, 4, true);   // South Street
    crossing(52, 21, false); // the east lane
    g.set("person_woman_b", 236.5, 41.5, 20);   // waiting at the South Street gates
    g.set("person_child_a", 237.4, 41.9, 350);
    g.set("person_man_c", 410.5, 174.5, 80);

    // ---- 9. The village ------------------------------------------------------------------
    // Gardens: the plots beside and behind the houses. Fences and hedges where they meet open land.
    for (int y = 5; y <= 33; ++y)
        for (int x = 23; x <= 44; ++x) {
            if (!g.soft(x, y) || g.ground_at(x, y) != Ground::Grass) continue;
            int houses = 0;
            for (int e = 0; e < 4; ++e) {
                const int nx = x + kEdgeDx[e];
                const int ny = y + kEdgeDy[e];
                if (g.w.map.has_tile(nx, ny) && (g.w.map.tile(nx, ny).flags & kTileBlocked) != 0) ++houses;
            }
            if (houses > 0) g.ground(x, y, x, y, Ground::Garden, static_cast<int>(g.rng.below(16)) << 4);
        }
    // A second row of plots behind some of the first: long back gardens.
    for (int y = 5; y <= 33; ++y)
        for (int x = 23; x <= 44; ++x) {
            if (!g.soft(x, y) || g.ground_at(x, y) != Ground::Grass || hash01(x, y, 30) > 0.45) continue;
            bool next = false;
            for (int e = 0; e < 4; ++e) next = next || (g.w.map.has_tile(x + kEdgeDx[e], y + kEdgeDy[e]) && g.ground_at(x + kEdgeDx[e], y + kEdgeDy[e]) == Ground::Garden && hash01(x + kEdgeDx[e], y + kEdgeDy[e], 31) < 0.7);
            if (next) g.ground(x, y, x, y, Ground::Garden, 0xF0); // marked: the far end of a long plot
        }
    for (int y = 5; y <= 33; ++y)
        for (int x = 23; x <= 44; ++x) {
            if (g.ground_at(x, y) != Ground::Garden) continue;
            for (int e = 0; e < 4; ++e) {
                const int nx = x + kEdgeDx[e];
                const int ny = y + kEdgeDy[e];
                if (!g.soft(nx, ny)) continue;
                const double pick = hash01(std::min(x, nx) * 64 + std::min(y, ny), e & 1, 32);
                const bool garden = g.ground_at(nx, ny) == Ground::Garden;
                if (garden && (pick > 0.45 || (e != 1 && e != 2))) continue; // between neighbours: sometimes a fence, never twice
                const char* id = garden ? (pick < 0.2 ? "hedge_8m_a" : "prop_village_fence_picket_8m") : (pick < 0.3 ? "hedge_8m_a" : (pick < 0.42 ? "prop_village_wall_brick_8m" : (pick < 0.9 ? "prop_village_fence_picket_8m" : nullptr)));
                if (id != nullptr) g.edge_object(id, x * 2 + 1 + kEdgeDx[e], y * 2 + 1 + kEdgeDy[e]);
            }
        }
    g.fence_rect("prop_village_wall_stone_8m", 37, 20, 40, 24); // the churchyard wall
    // What lies about in the gardens.
    {
        const char* const kGarden[] = {"prop_life_clothesline", "prop_life_woodpile", "prop_life_wheelbarrow", "prop_life_beehives", "prop_life_barrels", "log_pile_a", "bush_c", "bush_a", "tree_apple_a", "prop_life_water_trough"};
        for (int y = 5; y <= 33; ++y)
            for (int x = 23; x <= 44; ++x) {
                if (g.ground_at(x, y) != Ground::Garden) continue;
                const int n = hash01(x, y, 33) < 0.25 ? 0 : (hash01(x, y, 33) < 0.7 ? 1 : 2);
                for (int k = 0; k < n; ++k) {
                    const char* id = kGarden[g.rng.below(10)];
                    const double px = x * 8.0 + 1.6 + g.rng.below(48) / 10.0;
                    const double py = y * 8.0 + 1.6 + g.rng.below(48) / 10.0;
                    if (g.built_dist(px, py) < 1.2) continue;
                    if (std::strncmp(id, "tree", 4) == 0 || std::strncmp(id, "bush", 4) == 0) g.thing(id, px, py, 1.6);
                    else g.strew(id, px, py, g.any_yaw(), 1.3);
                }
            }
    }
    // The market: stalls set down anyhow, the well, lamps, and the people who came for it.
    g.set("prop_life_well", 243.0, 141.5, 20, 1.6);
    const double stalls[][3] = {{231.5, 135.0, 12}, {240.5, 131.2, 352}, {251.0, 137.5, 82}, {235.5, 150.5, 168}, {247.5, 153.0, 196}, {228.6, 144.5, 100}, {258.5, 141.5, 275}};
    for (int k = 0; k < 7; ++k) {
        g.set((k & 1) != 0 ? "prop_village_market_stall_a" : "prop_village_market_stall_b", stalls[k][0], stalls[k][1], stalls[k][2], 2.2);
        double sx = 0;
        double sy = 0;
        Gen::local(stalls[k][0], stalls[k][1], stalls[k][2], 0.3, 1.6, sx, sy); // the stallholder, behind the counter
        g.set(g.someone(), sx, sy, stalls[k][2], 0.4);
    }
    g.people(241.0, 142.0, 13.0, 10.0, 17, 243.0, 141.5);
    g.people(262.0, 141.0, 4.0, 3.0, 4, 258.5, 141.5);
    g.people(245.0, 164.0, 3.0, 1.5, 3, 245.0, 160.0);          // in the nook, by Bridge Street
    g.set("prop_life_handcart", 254.0, 148.5, 40);
    g.set("prop_life_crates", 233.5, 133.0, 30, 0.8);
    g.set("prop_life_sacks", 249.4, 151.0, 10, 0.8);
    g.set("prop_life_barrels", 229.0, 158.4, 0, 0.8);            // outside the inn
    g.set("prop_life_barrels", 231.4, 158.8, 50, 0.8);
    g.bench(236.5, 158.9, 0, 2);
    g.people(240.0, 157.8, 2.5, 0.8, 3, 236.0, 158.0);
    g.cart("prop_life_cart_hay", 226.5, 154.0, 200, 2.55);
    g.set("prop_life_signpost", 239.6, 126.2, 0, 0.3);
    for (const auto& lp : {std::pair<double, double>{225.2, 129.4}, {254.6, 129.6}, {225.4, 158.6}, {270.6, 149.6}, {262.0, 135.2}}) g.set("prop_life_lamp_gas_a", lp.first, lp.second, 0, 0.3);
    g.put(g.rng.below(2) != 0 ? "tree_lime_a" : "tree_lime_b", 252.5, 156.5, -1, 3.2); // one old lime, off centre
    // The school, the smithy, the church, the mill house.
    g.people(284.0, 146.8, 3.4, 1.4, 8, 284.0, 151.0, true);
    g.set("person_woman_c", 280.4, 145.6, 20);
    g.set("animal_horse_a", 299.5, 154.2, 80, 1.2);
    g.set("animal_horse_a", 303.6, 153.6, 110, 1.2);
    g.set("person_man_b", 301.4, 153.4, 30);
    g.set("prop_life_water_trough", 297.2, 153.0, 90, 0.8);
    g.set("prop_life_woodpile", 305.2, 151.6, 0, 0.8);
    g.people(311.0, 165.0, 3.0, 1.6, 4, 312.0, 168.0);
    g.cart("prop_life_wagon_delivery", 252.0, 262.0, 268, 2.65); // at the mill house, with sacks
    g.set("prop_life_sacks", 247.0, 259.2, 20, 0.8);
    g.set("prop_life_sacks", 245.5, 261.0, 70, 0.8);
    // People in the streets: in twos and threes, walking.
    const double walkers[][3] = {{212.0, 148.4, 265}, {213.2, 149.4, 270}, {252.5, 180.0, 5}, {284.0, 149.0, 95}, {296.0, 157.5, 275}, {236.8, 108.0, 182}, {235.8, 109.5, 178},
                                 {244.2, 70.0, 0}, {212.5, 100.0, 180}, {260.0, 212.0, 2}, {268.0, 250.0, 185}, {267.0, 251.4, 180}, {348.0, 180.0, 0}, {186.0, 68.5, 270},
                                 {126.0, 67.0, 95}, {96.0, 68.4, 268}, {121.8, 96.0, 10}, {356.0, 282.0, 180}, {268.5, 330.0, 5}, {420.0, 172.0, 270}};
    for (int k = 0; k < 20; ++k) {
        const bool man = g.rng.below(2) != 0;
        g.set(man ? "person_walk_man_a_1" : "person_walk_woman_a_1", walkers[k][0], walkers[k][1], walkers[k][2], 0.4);
    }
    g.cart("prop_life_cart_hay", 268.4, 300.0, 180, 2.55);       // coming down from Home Farm to the bridge
    g.cart("prop_life_wagon_delivery", 243.6, 22.0, 0, 2.65);    // on the poplar road, heading south

    // ---- 10. Farms and the mill ------------------------------------------------------------
    // Church Farm.
    g.set("haystack_a", 277.0, 85.0, 0, 2.3);
    g.set("haystack_a", 283.0, 83.0, 0, 2.3);
    g.cart("prop_life_cart_hay", 275.5, 101.0, 95, 2.55, false);
    g.set("prop_life_plough", 277.6, 107.5, 30, 0.8);
    g.set("prop_life_woodpile", 271.4, 103.4, 0, 0.8);
    g.set("prop_life_water_trough", 276.5, 96.6, 0, 0.8);
    g.set("person_man_a", 273.5, 99.5, 120);
    g.set("person_woman_a", 268.0, 101.2, 200);
    // Meadow Farm.
    g.set("haystack_a", 37.0, 50.5, 0, 2.3);
    g.set("haystack_a", 43.0, 47.0, 0, 2.3);
    g.set("haystack_a", 31.0, 46.0, 0, 2.3);
    g.cart("prop_life_cart_hay", 56.0, 59.5, 80, 2.55);
    g.set("prop_life_plough", 49.5, 62.5, 110, 0.8);
    g.set("prop_life_woodpile", 73.4, 66.5, 90, 0.8);
    g.set("log_pile_a", 78.5, 73.5, 15, 1.2);
    g.set("prop_life_water_trough", 62.0, 62.2, 0, 0.8);
    g.set("prop_life_milk_churns", 66.5, 62.6, 0, 0.6);
    g.set("prop_life_wheelbarrow", 52.5, 57.0, 200, 0.8);
    g.set("person_man_c", 60.0, 60.5, 250);
    g.set("person_woman_b", 67.5, 61.2, 170);
    g.set("person_child_a", 69.0, 59.8, 90);
    // Home Farm.
    g.set("haystack_a", 331.0, 366.0, 0, 2.3);
    g.set("haystack_a", 337.5, 368.5, 0, 2.3);
    g.cart("prop_life_cart_hay", 300.0, 347.5, 270, 2.55, false);
    g.set("prop_life_plough", 315.0, 350.5, 60, 0.8);
    g.set("prop_life_beehives", 291.0, 371.0, 0, 0.8);
    g.set("prop_life_water_trough", 309.0, 345.6, 0, 0.8);
    g.set("prop_life_woodpile", 302.6, 351.6, 90, 0.8);
    g.set("prop_life_milk_churns", 298.0, 351.0, 0, 0.6);
    g.set("log_pile_a", 318.0, 344.8, 100, 1.2);
    g.set("person_man_b", 304.0, 348.5, 60);
    g.set("person_woman_a", 296.5, 349.0, 140);
    // The windmill: the miller, a customer's cart, sacks at the door.
    g.set("prop_life_sacks", 121.4, 127.0, 0, 0.6);
    g.set("prop_life_sacks", 122.6, 129.0, 60, 0.6);
    g.cart("prop_life_cart_hay", 124.0, 121.0, 20, 2.55);
    g.set("person_man_a", 121.0, 124.6, 300);

    // ---- 11. Fields ----------------------------------------------------------------------
    // Furlongs of strips first, large and plain far from the village, narrow near it; then
    // the parcels with a story laid over them, which is where the odd corners come from.
    g.furlong(33, 0, 47, 5, true, 2, 4);     // south of the line
    g.furlong(11, 0, 28, 6, false, 2, 3);    // the south-west, across the slope
    g.furlong(0, 0, 9, 4, true, 3, 4);       // Meadow Farm's arable
    g.furlong(49, 0, 63, 13, false, 3, 5);   // the big fields of the south-east
    g.furlong(54, 14, 63, 19, true, 3, 4);
    g.furlong(36, 8, 47, 16, true, 1, 2);    // the old strips behind Church Farm
    g.furlong(32, 5, 35, 10, false, 1, 1);
    g.furlong(34, 20, 36, 23, true, 1, 1);   // allotment strips behind High Street
    g.furlong(44, 20, 50, 27, false, 2, 3);  // between Ford Lane and the river
    g.furlong(34, 25, 42, 33, true, 1, 2);   // the closes running down from the village to the river
    g.furlong(24, 24, 29, 30, false, 1, 2);  // and behind Pond Lane, above the pond
    g.furlong(0, 15, 10, 28, false, 2, 4);   // the west
    g.furlong(10, 9, 15, 14, true, 2, 3);
    g.furlong(25, 43, 36, 50, false, 2, 3);  // Home Farm's fields, across the valley side
    g.furlong(41, 41, 51, 48, true, 2, 3);
    g.furlong(14, 46, 23, 51, true, 2, 4);   // above Pond Wood
    g.furlong(56, 27, 63, 33, false, 2, 3);  // under East Hill
    g.furlong(55, 43, 63, 50, true, 3, 4);
    g.furlong(0, 30, 5, 41, false, 3, 4);    // the far west, by the river
    // The cow pasture between the knoll and the pond: railed, with a trough and a big oak.
    g.enclosed[g.parcel(12, 22, 20, 29, Ground::Pasture, 0, 0)] = "prop_rail_fence_8m";
    g.parcel(17, 28, 20, 30, Ground::Meadow, 0, 0);              // an L of hay meadow down to the water
    g.parcel(20, 29, 21, 31, Ground::Meadow, 0, 0);
    // The glebe: the church's pasture, walled, with the vicar's horses.
    g.enclosed[g.parcel(41, 22, 42, 25, Ground::Pasture, 0, 0)] = "prop_village_wall_stone_8m";
    // Sheep walks: East Hill, and the ridge the line cuts through.
    g.enclosed[g.parcel(56, 34, 63, 42, Ground::Pasture, 0, 0)] = "prop_village_wall_stone_8m";
    g.enclosed[g.parcel(46, 9, 51, 13, Ground::Pasture, 0, 0)] = "prop_village_wall_stone_8m";
    g.parcel(50, 13, 52, 15, Ground::Pasture, 0, 0);             // ... an odd corner of it the railway cut off
    g.enclosed[g.parcel(13, 54, 22, 59, Ground::Pasture, 0, 0)] = "prop_village_wall_stone_8m"; // the high pasture
    // Home Farm's paddock and the hay meadows on the flood plain.
    g.enclosed[g.parcel(34, 44, 35, 46, Ground::Pasture, 0, 0)] = "prop_rail_fence_8m";
    g.parcel(35, 38, 40, 41, Ground::Meadow, 0, 0);
    g.parcel(45, 41, 47, 43, Ground::Meadow, 0, 0);
    g.parcel(50, 29, 51, 35, Ground::Meadow, 0, 0);              // the strip between the river and the line
    // The orchard: an old irregular enclosure west of Home Farm (the trees come below).
    const auto in_orchard = [](double cx, double cy) { return d_ellipse(cx, cy, 30.4, 44.3, 3.4, 2.5) + 0.9 * fbm(cx / 2.4, cy / 2.4, 60) < 0.0; };
    {
        const int id = ++g.parcels;
        for (int y = 40; y <= 48; ++y)
            for (int x = 25; x <= 35; ++x)
                if (in_orchard(x + 0.5, y + 0.5) && g.soft(x, y) && g.tdist(x * 8.0 + 4, y * 8.0 + 4) > 6.6) {
                    g.ground(x, y, x, y, Ground::Meadow, static_cast<int>(g.rng.below(16)) << 4);
                    g.fid[x][y] = id;
                }
        g.enclosed[id] = "hedge_8m_b";
    }
    g.boundaries();
    // Haystacks in the hay meadows, a scarecrow in the roots, a ploughman at work.
    for (const auto& st : {std::pair<double, double>{150.0, 232.0}, {158.0, 238.5}, {166.5, 244.0}, {292.0, 316.0}, {300.5, 322.5}, {312.0, 312.0}, {366.0, 334.0}, {404.0, 252.0}, {407.5, 268.0}})
        g.strew("haystack_a", st.first, st.second, 0, 2.3);
    for (int tries = 0, made = 0; tries < 400 && made < 3; ++tries) {
        const int x = 2 + static_cast<int>(g.rng.below(kW - 4));
        const int y = 2 + static_cast<int>(g.rng.below(kH - 4));
        if (g.ground_at(x, y) == Ground::FieldRoots && g.strew("prop_life_scarecrow", x * 8.0 + 4, y * 8.0 + 4, g.any_yaw(), 0.5)) ++made;
    }
    for (int tries = 0, made = 0; tries < 600 && made < 2; ++tries) {
        const int x = 2 + static_cast<int>(g.rng.below(kW - 4));
        const int y = 2 + static_cast<int>(g.rng.below(kH - 4));
        if (g.ground_at(x, y) != Ground::FieldPloughed || g.ground_at(x, y + 1) != Ground::FieldPloughed) continue;
        const double px = x * 8.0 + 4;
        const double py = y * 8.0 + 6;
        if (!g.strew("prop_life_plough", px, py, 0, 0.8)) continue;
        g.strew("animal_horse_a", px, py - 2.6, 0, 1.2);
        g.strew("person_man_a", px + 0.2, py + 1.4, 0, 0.4);
        ++made;
    }
    for (const auto& hm : {std::pair<double, double>{154.0, 235.0}, {160.5, 241.0}, {296.5, 319.0}, {302.0, 315.5}}) g.strew(g.someone(), hm.first, hm.second, g.any_yaw(), 0.4); // haymakers

    // ---- 12. Trees --------------------------------------------------------------------------
    const auto tree = [&](const char* id, double x, double y, double overlap, double track_clear = 6.0) { return g.thing(id, x, y, g.rad(id), -1, overlap, track_clear); };
    // The poplar avenue along South Street, on both sides of the line.
    for (double y = 3.0; y < 72.0; y += 9.5) {
        if (y > 22.0 && y < 46.0) continue; // the railway
        tree("tree_poplar_a", 244.0 - 5.6, y + 1.5, 1.0, 5.0);
        tree("tree_poplar_b", 244.0 + 5.6, y - 1.5, 1.0, 5.0);
    }
    // The orchard: old trees in rows that have drifted, with gaps where some have died.
    for (int row = 0; row < 14; ++row)
        for (int col = 0; col < 18; ++col) {
            const double x = 25 * 8.0 + col * 5.6 + ((row & 1) != 0 ? 2.8 : 0.0) + (static_cast<int>(g.rng.below(100)) - 50) / 55.0;
            const double y = 40 * 8.0 + row * 5.3 + col * 0.35 + (static_cast<int>(g.rng.below(100)) - 50) / 55.0;
            if (!in_orchard(x / 8.0, y / 8.0) || g.rng.below(7) == 0) continue;
            g.thing(g.rng.below(3) == 0 ? "tree_apple_b" : "tree_apple_a", x, y, 2.3, -1, 0.9);
        }
    // Willows and bushes on the banks, reeds and lily pads at the water's edge: thick in the
    // backwater and round the pond, thin along the fast water.
    for (int y = 1; y < kH - 1; ++y) {
        for (int x = 1; x < kW - 1; ++x) {
            const bool wet = g.ground_at(x, y) == Ground::Water;
            bool other = false;
            for (int e = 0; e < 4; ++e) other = other || (g.ground_at(x + kEdgeDx[e], y + kEdgeDy[e]) == Ground::Water) != wet;
            if (!other) continue;
            const bool quiet = x < 24 || (x > 45 && x < 51) || d_pool(x + 0.5, y + 0.5) < 1.5; // the pond, the backwater, the slow reach
            const double lush = 0.5 + fbm(x / 5.0, y / 5.0, 73) + (quiet ? 0.25 : -0.1);
            const double pick = hash01(x, y, 70);
            const double px = x * 8.0 + 1.0 + 6.0 * hash01(x, y, 71);
            const double py = y * 8.0 + 1.0 + 6.0 * hash01(x, y, 72);
            if (wet) {
                if (pick < 0.55 * lush) {
                    const int n = 3 + static_cast<int>(hash01(x, y, 74) * 5);
                    for (int k = 0; k < n; ++k) g.afloat("reeds_clump_a", px + 3.2 * (hash01(x + k, y, 81) - 0.5), py + 3.2 * (hash01(x, y + k, 82) - 0.5), 0.5);
                } else if (pick > 0.9 && quiet) g.afloat("lily_pads_a", px, py, 0.8);
            } else if (pick < 0.30 * lush) {
                tree(pick < 0.15 * lush ? "tree_willow_a" : "tree_willow_b", px, py, 0.6, 9.0);
            } else if (pick < 0.55 * lush) {
                g.thing(pick < 0.42 * lush ? "bush_a" : "bush_c", px, py, 1.3);
            }
        }
    }
    tree("tree_willow_a", 123.5, 298.5, 0.6); // one willow on the island
    // On the water: a jetty with boats below the village, a punt out on the pond, ducks in flotillas.
    g.afloat("prop_life_jetty", 172.5, 261.5, 1.0, 2);
    g.afloat("prop_life_rowboat", 175.2, 263.4, 1.2, 0);
    g.afloat("prop_life_rowboat", 169.4, 264.0, 1.2, 1);
    g.place_yaw("prop_life_punt", 118.0, 284.0, 35, 2.2);
    g.place_yaw("prop_life_rowboat", 143.0, 303.0, 290, 1.2);
    for (const auto& d : {std::pair<double, double>{160.0, 268.0}, {162.4, 269.2}, {164.0, 266.6}, {165.6, 269.8}, {167.0, 267.4}, {98.0, 262.0}, {99.8, 263.4}, {101.5, 261.5},
                          {58.0, 103.0}, {59.6, 104.6}, {60.8, 102.2}, {57.0, 105.4}, {384.0, 248.0}, {386.2, 249.6}, {387.6, 246.8}, {389.0, 250.0}, {131.0, 270.0}, {133.0, 271.2}})
        g.place_yaw("animal_duck_a", d.first, d.second, g.any_yaw(), 0.3);
    g.ashore("person_man_c", 172.3, 258.6);  // at the jetty
    g.ashore("person_child_a", 174.6, 258.0);
    g.ashore("person_man_b", 72.0, 102.0);   // the fisherman at the field pond
    g.ashore("person_man_a", 404.0, 262.0);  // and one on the slow reach
    // The weir: a rough line of stone across the neck of the pond. Stepping stones at the ford.
    for (double y = 33.4 * 8.0; y < 38.7 * 8.0; y += 1.15)
        g.place_yaw(g.rng.below(3) == 0 ? "rock_b" : (g.rng.below(2) != 0 ? "rock_a" : "rock_c"), 232.0 + (g.rng.below(100) - 50) / 90.0, y, g.any_yaw(), 0.3);
    for (double y = 37.0 * 8.0 + 3.0; y < 41.0 * 8.0 - 3.0; y += 1.25) g.place_yaw(g.rng.below(2) != 0 ? "rock_a" : "rock_c", 352.9 + (g.rng.below(100) - 50) / 160.0, y, g.any_yaw(), 0.3);
    g.set("person_child_a", 353.6, 312.0, 0);  // a boy crossing on the stones
    // A few outcrops on the steep ground.
    for (const auto& rk : {std::pair<double, double>{392.0, 96.0}, {396.5, 99.0}, {470.0, 300.0}, {474.0, 297.0}, {96.0, 150.0}, {356.0, 428.0}, {360.5, 431.0}, {32.0, 420.0}})
        for (int k = 0; k < 4; ++k) g.strew(k == 0 ? "rock_b" : (k == 1 ? "rock_a" : "rock_c"), rk.first + g.rng.below(40) / 10.0, rk.second + g.rng.below(40) / 10.0, g.any_yaw(), 0.5);

    // The woods. Conifers on the high ground, broadleaf in the valley, in stands of one kind
    // that run into each other; close and dark in the middle, open with birch and scrub at the edge.
    const char* const kBroad[] = {"tree_oak_a", "tree_oak_b", "tree_oak_c", "tree_beech_a", "tree_lime_a", "tree_birch_a", "tree_birch_b"};
    for (double y = 2.0; y < kH * 8.0 - 2.0; y += 4.9) {
        for (double x = 2.0; x < kW * 8.0 - 2.0; x += 4.9) {
            const int tx = static_cast<int>(x / 8);
            const int ty = static_cast<int>(y / 8);
            if (g.ground_at(tx, ty) != Ground::ForestFloor) continue;
            const int kx = static_cast<int>(x * 10);
            const int ky = static_cast<int>(y * 10);
            const double jx = x + (hash01(kx, ky, 50) - 0.5) * 4.4;
            const double jy = y + (hash01(kx, ky, 51) - 0.5) * 4.4;
            const double pick = hash01(kx, ky, 52);
            int open = 0; // how much open land is next to this tile
            for (int e = 0; e < 4; ++e) open += g.w.map.has_tile(tx + kEdgeDx[e], ty + kEdgeDy[e]) && g.ground_at(tx + kEdgeDx[e], ty + kEdgeDy[e]) != Ground::ForestFloor ? 1 : 0;
            if (fbm(x / 22.0, y / 22.0, 53) + 0.3 * pick < -0.16) continue;      // glades
            if (open > 0 && pick > 0.62) {                                        // the ragged edge: gaps and scrub
                if (pick > 0.8) g.thing(pick > 0.9 ? "bush_a" : "bush_b", jx, jy, 1.3);
                continue;
            }
            const double high = smooth((natural(x / 8.0, y / 8.0) - 14.5) / 4.0); // conifers take over with height
            const double stand = fbm(x / 34.0, y / 34.0, 54);                     // which kind grows here
            const bool conifer = pick * 0.5 + hash01(kx, ky, 55) * 0.5 < high;
            const char* id = nullptr;
            if (conifer) {
                if (open > 0 && pick < 0.35) id = "tree_pine_a";
                else id = stand > 0.12 ? "tree_pine_a" : (stand > 0.0 ? "tree_spruce_c" : (stand > -0.1 ? "tree_spruce_b" : "tree_spruce_a"));
                if (hash01(kx, ky, 56) < 0.12) id = hash01(kx, ky, 57) < 0.5 ? "tree_spruce_b" : "tree_pine_a"; // strays
            } else {
                const double s2 = fbm(x / 20.0, y / 20.0, 58);
                id = open > 0 && pick < 0.3 ? (pick < 0.15 ? "tree_birch_a" : "tree_birch_b") : (s2 > 0.1 ? "tree_beech_a" : (s2 > -0.02 ? kBroad[g.rng.below(3)] : (s2 > -0.12 ? "tree_lime_a" : kBroad[g.rng.below(7)])));
            }
            tree(id, jx, jy, conifer ? (open > 0 ? 0.7 : 0.52) : 0.5, 5.5);
        }
    }
    // Copses and clumps in the open country, each with its own character.
    struct Copse {
        double x, y, r;
        int n;
        int kinds; // how many of kBroad to draw from (3: oaks only)
    };
    const Copse copses[] = {
        {205.0, 245.0, 13.0, 5, 7},  // on the embankment foot, between the station and the pond
        {96.0, 196.0, 12.0, 4, 3},   // oaks in the cow pasture: shade for the herd
        {352.0, 228.0, 10.0, 3, 5},  // behind the glebe
        {404.0, 300.0, 14.0, 5, 7},  // the bank of the slow reach
        {372.0, 388.0, 12.0, 4, 5},  // above Home Farm
        {300.0, 34.0, 9.0, 3, 5},    // south of the crossing
        {466.0, 206.0, 12.0, 4, 7},  // by the river bridge
        {38.0, 124.0, 14.0, 5, 7},   // round the field pond
        {196.0, 372.0, 12.0, 4, 5},  // the north bank at the viaduct's end
        {88.0, 300.0, 9.0, 3, 7},    // the head of the backwater
        {420.0, 60.0, 9.0, 3, 3},    // on the ridge
        {150.0, 30.0, 10.0, 3, 5},
    };
    for (const Copse& c : copses) {
        int made = 0;
        for (int tries = 0; tries < c.n * 40 && made < c.n; ++tries) {
            const double a = g.rng.below(6283) / 1000.0;
            const double d = c.r * std::sqrt(g.rng.below(1000) / 1000.0);
            if (tree(kBroad[g.rng.below(static_cast<u32>(c.kinds))], c.x + std::cos(a) * d, c.y + std::sin(a) * d, 0.55)) ++made;
        }
        for (int k = 0; k < c.n; ++k) g.thing(k % 2 != 0 ? "bush_a" : "bush_c", c.x + (g.rng.below(200) / 100.0 - 1.0) * (c.r + 3), c.y + (g.rng.below(200) / 100.0 - 1.0) * (c.r + 3), 1.3);
    }
    // A shelter belt of pines on the weather side of Meadow Farm.
    for (double y = 44.0; y < 84.0; y += 5.6) tree(g.rng.below(4) == 0 ? "tree_birch_b" : "tree_pine_a", 30.0 + g.rng.below(20) / 10.0, y, 0.7);
    // Old single trees: in the churchyard, on the forecourt, out in the fields.
    for (const auto& st : {std::pair<double, double>{300.5, 186.0}, {326.0, 172.5}, {199.5, 131.0}, {285.0, 124.0}, {226.0, 178.0}, {64.0, 232.0}, {396.0, 30.0}, {480.0, 60.0},
                           {326.0, 392.0}, {236.0, 404.0}, {458.0, 350.0}, {24.0, 300.0}, {120.0, 40.0}, {360.0, 140.0}, {500.0, 140.0}, {110.0, 108.0}})
        tree(kBroad[g.rng.below(5)], st.first, st.second, 1.0, 9.0);
    // Trees in the hedgerows.
    for (int tries = 0, made = 0; tries < 3000 && made < 46; ++tries) {
        const int hx = static_cast<int>(g.rng.below(kW * 2 - 4)) + 2;
        const int hy = static_cast<int>(g.rng.below(kH * 2 - 4)) + 2;
        const auto found = g.edge_used.find({hx, hy});
        if (found == g.edge_used.end() || !found->second) continue; // only where a hedge runs
        if (hx > 46 && hx < 88 && hy > 16 && hy < 60) continue;     // not in the village
        const char* id = kBroad[g.rng.below(5)];
        const double off = (g.rng.below(2) != 0 ? 1.0 : -1.0) * 0.5;
        const bool along_x = (hx & 1) != 0;
        if (g.thing(id, hx * 4.0 + (along_x ? 0.0 : off), hy * 4.0 + (along_x ? off : 0.0), g.rad(id) * 0.7, -1, 1.5, 9.0)) ++made;
    }
    // Scrub on the railway banks, thickest in the cuttings.
    for (int tries = 0, made = 0; tries < 1400 && made < 70; ++tries) {
        const double x = 8.0 + g.rng.below(kW * 8 - 16);
        const double y = 8.0 + g.rng.below(kH * 8 - 16);
        const double d = g.tdist(x, y);
        if (d < 5.6 || d > 11.0) continue;
        if (x > 17 * 8.0 && x < 24 * 8.0 && y < 28 * 8.0) continue; // not in the station
        const u32 k = g.rng.below(3);
        if (g.thing(k == 0 ? "bush_a" : (k == 1 ? "bush_b" : "bush_c"), x, y, 1.3, -1, 1.0, 4.6)) ++made;
    }
    // Telegraph poles along the main line, on the outside of the loop, every 48 m of plain track.
    for (const present::CentreLine& line : geo.lines) {
        if (line.kind != present::LineKind::Trunk || line.samples.back().dist < 60.0) continue;
        double next = 20.0;
        for (const present::RailSample& sm : line.samples) {
            if (sm.dist < next) continue;
            next = sm.dist + 48.0;
            if (sm.layer != kLayerSurface) continue;
            double nx = -sm.tangent.y; // the outside is the side away from the middle of the loop
            double ny = sm.tangent.x;
            if (nx * (sm.pos.x - 310.0) + ny * (sm.pos.y - 240.0) < 0) {
                nx = -nx;
                ny = -ny;
            }
            const double px = sm.pos.x + nx * 4.4;
            const double py = sm.pos.y + ny * 4.4;
            if (px < 2 || py < 2 || px > kW * 8 - 2 || py > kH * 8 - 2) continue;
            const Tile& tile = g.w.map.tile(static_cast<int>(px / 8), static_cast<int>(py / 8));
            if (tile.station != 0 || (tile.flags & kTileBlocked) != 0 || static_cast<Ground>(tile.ground) == Ground::Water) continue;
            if (Gen::is_hard(static_cast<Ground>(tile.ground)) || g.tdist(px, py) < 3.4 || !g.room(px, py, 0.6, 1.0)) continue;
            g.place_yaw("prop_rail_telegraph_pole", px, py, std::atan2(sm.tangent.y, sm.tangent.x) * 180.0 / 3.14159265358979 + 90.0, 0.5);
        }
    }

    // ---- 13. Animals: in herds, where they would be ------------------------------------------
    const auto herd = [&](const char* const* ids, int kinds, double cx, double cy, double sx, double sy, int n) {
        const double facing = g.any_yaw(); // a herd grazes more or less one way
        for (int tries = 0, made = 0; tries < n * 40 && made < n; ++tries) {
            const double x = cx + (g.rng.below(2001) / 1000.0 - 1.0) * sx;
            const double y = cy + (g.rng.below(2001) / 1000.0 - 1.0) * sy;
            if (g.hard_dist(x, y, false) < 2.0 || g.hard_dist(x, y, true) < 1.0) continue;
            if (g.strew(ids[g.rng.below(static_cast<u32>(kinds))], x, y, facing + (static_cast<int>(g.rng.below(120)) - 60), 1.5, 8.0)) ++made;
        }
    };
    const char* const kCows[] = {"animal_cow_a", "animal_cow_a_brown", "animal_cow_b", "animal_cow_b_brown", "animal_cow_c", "animal_cow_c_brown"};
    const char* const kSheep[] = {"animal_sheep_a", "animal_sheep_b"};
    const char* const kHorses[] = {"animal_horse_a"};
    g.strew("prop_life_water_trough", 150.0, 212.0, 10, 0.9);
    herd(kCows, 6, 148.0, 208.0, 7.0, 5.0, 6);    // crowding the trough
    herd(kCows, 6, 100.0, 198.0, 8.0, 6.0, 5);    // under the oaks
    herd(kCows, 6, 126.0, 226.0, 14.0, 5.0, 3);   // stragglers by the water
    herd(kCows, 6, 277.0, 362.0, 5.0, 8.0, 4);    // Home Farm's paddock
    herd(kSheep, 2, 462.0, 290.0, 9.0, 14.0, 12); // East Hill, below the wood
    herd(kSheep, 2, 492.0, 332.0, 8.0, 5.0, 5);
    herd(kSheep, 2, 374.0, 98.0, 7.0, 9.0, 9);    // the ridge
    herd(kSheep, 2, 140.0, 452.0, 22.0, 12.0, 14); // the high pasture
    herd(kCows, 6, 300.0, 232.0, 16.0, 9.0, 5);   // a few in the closes by the river
    herd(kSheep, 2, 30.0, 190.0, 10.0, 8.0, 6);   // the west meadow
    herd(kHorses, 1, 336.0, 190.0, 4.0, 9.0, 2);  // the glebe
    g.strew("person_man_c", 452.0, 300.0, 200, 0.4); // the shepherd
    g.strew("person_man_b", 142.0, 214.0, 80, 0.4);  // the cowman

    // ---- 14. Lines and trains ----------------------------------------------------------
    const u32 express_line = g.run(cmd::create_line(), "line").id;
    g.run(cmd::set_name(2, express_line, "Valley Circle"), "name");
    const auto track_of = [&](int column) { // the station track that runs up this column
        std::vector<PlatformRun> runs;
        g.w.station_runs(*g.w.stations.get(station), runs);
        for (std::size_t k = 0; k < runs.size(); ++k)
            if (g.w.map.tile_x(runs[k].first_tile) == column) return static_cast<i32>(k + 1);
        std::fprintf(stderr, "mapgen: no station track in column %d\n", column);
        ++g.failures;
        return 0;
    };
    g.run(cmd::line_add_stop(express_line, station, track_of(22), 25 * kTicksPerSecond), "stop");
    const u32 goods_line = g.run(cmd::create_line(), "line").id;
    g.run(cmd::set_name(2, goods_line, "Valley Goods"), "name");
    g.run(cmd::line_add_stop(goods_line, station, track_of(20), 40 * kTicksPerSecond), "stop");
    const auto make_train = [&](u32 line, std::initializer_list<const char*> consist, int tx, int ty, int off) {
        const u32 id = g.run(cmd::create_train(line), "train").id;
        for (const char* v : consist) {
            const int vt = g.content->find_vehicle(v);
            if (vt < 0) {
                std::fprintf(stderr, "mapgen: vehicle %s is not in the roster\n", v);
                std::exit(1);
            }
            g.run(cmd::train_add_vehicle(id, vt), "vehicle");
        }
        g.run(cmd::place_train(id, tx, ty, kLayerSurface, kPieceNS, 0, off), "place train");
        return id;
    };
    // The express, centred on platform 1 (104 m of platform from y = 96 m, 84.1 m of train), facing north.
    make_train(express_line, {"loco_express_a", "tender_a", "coach_a", "coach_a", "coach_a", "coach_a", "coach_brake_a"}, 22, 23, 6050);
    // The goods, waiting in the loop (80 m from y = 112 m, 51 m of train).
    make_train(goods_line, {"loco_tank_a", "wagon_coal_a", "wagon_coal_a", "wagon_coal_a", "wagon_coal_a", "wagon_coal_a", "wagon_van_a", "wagon_brake_a"}, 20, 22, 1500);

    // ---- 15. The land beyond the edge --------------------------------------------------
    // The same valley carried on: the river arriving from the west-north-west and leaving
    // east, the ridge along the north, rolling farmland to the south.
    {
        Backdrop& b = g.w.map.backdrop;
        b.cell_mm = 64000;
        b.origin_x_mm = -1536000;
        b.origin_y_mm = -1536000;
        b.w = 57;
        b.h = 57;
        b.height_dm.resize(57 * 57);
        b.cover.resize(57 * 57);
        for (int j = 0; j < 57; ++j) {
            for (int i = 0; i < 57; ++i) {
                const double cx = -192.0 + i * 8.0; // tile units
                const double cy = -192.0 + j * 8.0;
                const double outside = std::max({-cx, cx - 64.0, -cy, cy - 64.0, 0.0});
                const double near_land = natural(std::clamp(cx, -6.0, 70.0), std::clamp(cy, -6.0, 70.0));
                const double country = 9.0 + 13.0 * smooth((cy - 40.0) / 70.0) + 5.0 * smooth((10.0 - cy) / 120.0) + 9.0 * fbm(cx / 45.0, cy / 45.0, 90) + 3.0 * fbm(cx / 14.0, cy / 14.0, 91);
                double h = near_land + (country - near_land) * smooth(outside / 36.0);
                // The river's line beyond the map: it wanders, as it does inside.
                const double ry = cx < 0.0 ? 46.6 - cx * 0.10 + 5.0 * std::sin(cx / 17.0) : 24.6 + (cx - 64.0) * 0.05 + 5.0 * std::sin((cx - 64.0) / 19.0);
                const double valley = std::fabs(cy - ry);
                const bool beyond = cx < 0.0 || cx > 64.0;
                const bool river = beyond && valley < 2.4;
                if (beyond && valley < 14.0) h = std::min(h, (cx < 0.0 ? 2.8 : 1.8) + valley * 0.5);
                Ground cover = Ground::Grass;
                const double woods = fbm(cx / 22.0, cy / 22.0, 95);
                const double crops = fbm(cx / 9.0, cy / 9.0, 96);
                if (river) cover = Ground::Water;
                else if (h > 17.5 || woods > 0.15) cover = Ground::ForestFloor;
                else if (crops > 0.12) cover = Ground::FieldCereal;
                else if (crops < -0.16) cover = Ground::FieldPloughed;
                else if (crops > 0.02) cover = Ground::Pasture;
                else if (crops < -0.08) cover = Ground::FieldRapeseed;
                b.height_dm[static_cast<std::size_t>(j) * 57 + static_cast<std::size_t>(i)] = static_cast<i16>(std::lround(std::max(h, 1.5) * 10.0));
                b.cover[static_cast<std::size_t>(j) * 57 + static_cast<std::size_t>(i)] = static_cast<u8>(cover);
            }
        }
    }

    if (g.failures != 0) {
        std::fprintf(stderr, "mapgen: %d problems; nothing written\n", g.failures);
        return 1;
    }

    // ---- 16. Write it, and prove the file gives back the same world ------------------------
    std::string text;
    map_save_text(g.w, text);
    World check;
    if (!map_load_text(check, g.content, text, &err)) {
        std::fprintf(stderr, "mapgen: the written map does not load: %s\n", err.c_str());
        return 1;
    }
    if (check.hash() != g.w.hash()) {
        std::fprintf(stderr, "mapgen: the written map loads to a different world\n");
        return 1;
    }
    if (!write_file(out_path.c_str(), text.data(), text.size())) {
        std::fprintf(stderr, "mapgen: cannot write %s\n", out_path.c_str());
        return 1;
    }
    int total = 0;
    std::printf("wrote %s\nobjects:\n", out_path.c_str());
    for (const auto& kv : g.counts) {
        std::printf("  %-26s %4d\n", kv.first.c_str(), kv.second);
        total += kv.second;
    }
    int pieces = 0;
    for (u32 ti = 0; ti < g.w.map.tile_count(); ++ti) {
        const Tile& t = g.w.map.tile_at(ti);
        for (int p = 0; p < kPieceCount; ++p)
            if ((t.track & (1u << p)) != 0) ++pieces;
        if (t.bridge != 0) ++pieces;
        if (t.tunnel != 0) ++pieces;
    }
    std::printf("  %-26s %4d\ntrack pieces: %d (loop: %zu), parcels: %d\n", "total", total, pieces, loop.tiles.size(), g.parcels);

    // ---- 17. Run it: the lap, the speeds, and when the express is where ----------------------
    // (for docs/core/hollowbrook.md and the director's shot list)
    {
        struct Mark {
            int x, y;
            const char* what;
        };
        const Mark marks[] = {{22, 26, "leaves the platform end, into the S-bend"}, {25, 31, "onto the viaduct"}, {25, 40, "off the viaduct"}, {26, 47, "into the north cutting (the long diagonal)"},
                              {38, 52, "into the tunnel"}, {46, 52, "out of the tunnel"}, {55, 47, "down the east side"}, {52, 37, "along the river"}, {52, 27, "onto the river bridge"},
                              {52, 21, "over the east lane crossing"}, {48, 11, "in the ridge cutting"}, {43, 7, "onto the south side"}, {30, 4, "over the South Street crossing"},
                              {22, 8, "over the West Lane crossing"}};
        const Train& express = check.trains.at(0);
        u32 departed = 0;
        u32 arrived = 0;
        int laps = 0;
        i32 lo = 1 << 30;
        i32 hi = 0;
        u32 lap_min = 1u << 30;
        u32 lap_max = 0;
        std::size_t next_mark = 0;
        int goods_arrivals = 0;
        for (int i = 0; i < 30 * 60 * 15; ++i) {
            check.step();
            const i32 v = mm_s_from_speed_q(express.speed_q);
            const u32 tile = ref_tile(express.path[express.head_idx].ref);
            const int tx = check.map.tile_x(tile);
            const int ty = check.map.tile_y(tile);
            if (laps == 2 && next_mark < sizeof(marks) / sizeof(marks[0]) && tx == marks[next_mark].x && ty == marks[next_mark].y) {
                std::printf("  +%5.1f s  %-46s %4.0f km/h\n", (check.tick - departed) / 30.0, marks[next_mark].what, v * 3.6 / 1000.0);
                ++next_mark;
            }
            if (laps >= 1 && express.state != TrainState::Dwelling && express.state != TrainState::Starting && express.state != TrainState::Braking) {
                lo = std::min(lo, v);
                hi = std::max(hi, v);
            }
            for (const Event& e : check.events) {
                if (e.type == EventType::TrainDeparted && pool_index(e.a) == 0) {
                    departed = e.tick;
                    ++laps;
                    if (laps == 2) std::printf("the express, one lap from its departure:\n");
                }
                if (e.type == EventType::TrainArrived && pool_index(e.a) == 1) ++goods_arrivals;
                if (e.type == EventType::TrainArrived && pool_index(e.a) == 0) {
                    if (laps == 2) std::printf("  +%5.1f s  stops at platform 1\n", (e.tick - departed) / 30.0);
                    if (arrived != 0) {
                        lap_min = std::min(lap_min, e.tick - arrived);
                        lap_max = std::max(lap_max, e.tick - arrived);
                    }
                    arrived = e.tick;
                }
            }
            check.events.clear();
        }
        std::printf("in 15 minutes: %d express departures, %d goods arrivals; lap %.0f to %.0f s including the 25 s stop; running speed %.0f to %.0f km/h\n", laps, goods_arrivals,
                    lap_min / 30.0, lap_max / 30.0, lo * 3.6 / 1000.0, hi * 3.6 / 1000.0);
    }
    return 0;
}
