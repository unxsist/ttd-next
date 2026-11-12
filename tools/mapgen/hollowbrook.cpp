// mapgen: builds the Hollowbrook map for the M1 diorama (docs/m1-diorama.md)
// and writes content/maps/hollowbrook.wbmap.
//
//   mapgen [--out <file.wbmap>] [--content <dir>]
//
// The land is sculpted here (seeded noise plus explicit features); everything
// built on it goes through the simulation's own commands, so the map cannot
// contain anything the game rules forbid. The committed .wbmap is the source of
// truth: this tool records how it was made and lets it be changed deliberately.
//
// Layout, in tiles (x east, y north, 64 x 64):
//   railway loop   south side row 10 (station, x 30..43), east side column 56
//                  (viaduct y 28..36), north side row 52 (tunnel x 40..48),
//                  west side column 16 (river bridge y 31..35)
//   river          enters west at y 31, pond x 41..59 / y 29..37, weir at x 60
//   village        x 24..46, y 12..28, market square x 33..38 / y 17..20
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
constexpr int kValley = 5;      // level of the valley floor
constexpr int kWater = 3;       // river and pond
constexpr int kWaterLow = 2;    // below the weir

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

// ---- Water ---------------------------------------------------------------------
// Each water body is a signed distance to its shore, in tiles (negative inside).
// Corner heights near the water follow from that distance, so the banks curve
// with the river instead of following the tile grid.
double river_y(double x) {
    const double y = 33.1 + 2.0 * std::sin((x - 16.5) / 6.5) + 0.4 * std::sin(x / 2.9 + 2.0);
    // At Bridge Street (x = 36.5) the stream is pulled onto the corner row y = 34, so that
    // the one-arch road bridge stands exactly over it.
    const double pull = std::exp(-((x - 36.5) / 2.4) * ((x - 36.5) / 2.4));
    return y + (34.0 - y) * pull;
}

double d_river(double cx, double cy) {
    if (cx > 47.0) return 99.0;
    // 22 m wide; 16 m where the railway bridge crosses, 8 m under the road bridge.
    const double half = 1.4 - 0.4 * std::exp(-((cx - 16.5) / 2.5) * ((cx - 16.5) / 2.5)) - 0.9 * std::exp(-((cx - 36.5) / 2.0) * ((cx - 36.5) / 2.0));
    return std::fabs(cy - river_y(cx)) - half;
}
double d_pond(double cx, double cy) {
    const double e = (std::hypot((cx - 48.5) / 8.0, (cy - 33.2) / 4.0) - 1.0) * 4.0;
    const double neck = std::max(std::fabs(cx - 56.0) - 4.0, std::fabs(cy - 32.5) - 2.4); // under the viaduct, down to the weir at x = 60
    return std::min(e, neck);
}
double d_lower(double cx, double cy) { return std::max(60.0 - cx, std::fabs(cy - 32.5) - 1.7); } // below the weir
double d_pool(double cx, double cy) { return std::hypot((cx - 9.6) * 0.8, (cy - 4.4) * 1.15) - 1.9; } // the willow pool

// The height a corner must have because of water, or -1.
int water_corner(double cx, double cy) {
    const auto shape = [](double d, int level) { return d < -0.6 ? level - 2 : (d < 0.0 ? level - 1 : (d < 0.55 ? level + 1 : -1)); };
    if (cx == 60.0 && std::fabs(cy - 32.5) < 1.7) return kWater; // the crest of the weir
    int h = -1;
    const int upper = shape(std::min(d_river(cx, cy), d_pond(cx, cy)), kWater);
    const int lower = cx >= 60.0 ? shape(d_lower(cx, cy), kWaterLow) : -1;
    const int pool = shape(d_pool(cx, cy), kValley - 1);
    for (const int v : {upper, lower, pool})
        if (v >= 0 && (h < 0 || v < h)) h = v;
    return h;
}

// The water level a tile would have if it is wet (the caller checks that some corner is below it).
int water_level_near(int x, int y) {
    const double cx = x + 0.5;
    const double cy = y + 0.5;
    if (d_pool(cx, cy) < 0.5) return kValley - 1;
    if (x >= 60) return d_lower(cx, cy) < 0.5 ? kWaterLow : 0;
    return std::min(d_river(cx, cy), d_pond(cx, cy)) < 0.5 ? kWater : 0;
}

// ---- The natural land, in levels, at any corner (also beyond the map) ----------------
double natural(double cx, double cy) {
    double h = kValley;
    const double n = cy - 37.0;
    if (n > 0) h += 0.40 * n + 0.012 * n * n; // the land rises to the north
    if (h > 21.0) h = 21.0 + (h - 21.0) * 0.25;
    h += 3.2 * smooth((15.0 - cx) / 15.0) * smooth((cy - 36.0) / 12.0);  // higher in the north-west
    h += 1.8 * smooth((12.0 - cx) / 12.0) * smooth((9.0 - cy) / 9.0);    // a low rise in the south-west
    h += 1.4 * smooth((cx - 58.0) / 8.0) * smooth((26.0 - cy) / 10.0);   // and east of the line
    h += 2.0 * smooth((3.0 - cy) / 12.0);                                // the valley closes gently to the south
    // The mill knoll.
    const double kr = std::hypot(cx - 8.5, cy - 44.0) / 6.0;
    if (kr < 1.0) h += 6.5 * (1 - kr * kr) * (1 - kr * kr);
    // The spur the tunnel goes under, in the north-east.
    const double spur = std::exp(-((cx - 44.0) / 5.4) * ((cx - 44.0) / 5.4));
    h += 6.5 * spur * smooth((cy - 44.5) / 5.0);
    // Rolling noise: none in the village, little on the valley floor, more on the hills.
    const double core = smooth((cx - 17.0) / 4.0) * smooth((56.0 - cx) / 4.0) * smooth((cy - 3.0) / 3.0) * smooth((29.0 - cy) / 3.0);
    const double amp = (0.9 + 2.2 * smooth((cy - 40.0) / 14.0)) * (1.0 - core);
    h += amp * 2.0 * fbm(cx / 9.0, cy / 9.0, 11);
    // The river valley: the land dips towards the water.
    const double far_x = std::clamp(cx, -200.0, 59.0);
    const double dr = std::max(0.0, std::min({d_river(far_x, cy), d_pond(cx, cy), d_lower(std::max(cx, 60.0), cy)}));
    // A flood plain one level above the water, then a gentle rise.
    if (dr < 7.0) h = std::min(h, kWater + 1.0 + std::max(0.0, dr - 2.2) * 0.55 + std::max(0.0, h - kValley) * smooth(dr / 7.0));
    if (h > 19.0) h = 19.0 + (h - 19.0) * 0.4; // the hills top out at about 22
    return std::max(h, 1.0);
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
};

} // namespace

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
    // The loop, counter-clockwise from the west end of the south side.
    Route loop;
    loop.t = Turtle::at(22, 10, kEdgeW, 2);
    loop.level = kValley;
    loop.fwd(31);    // south side, row 10: tiles 22..52 (the station is 30..43)
    loop.left();
    loop.fwd(7);     // south-east corner
    loop.left();
    loop.fwd(6);     // east side, column 56, northwards from y = 14
    loop.up(4);      // up to the viaduct: level 9
    loop.fwd(4);
    loop.bridge(9);  // the viaduct, y 28..36
    loop.fwd(4);
    loop.up(1);
    loop.fwd(1);
    loop.up(1);
    loop.fwd(1);
    loop.up(1);      // level 12
    loop.fwd(2);
    loop.left();
    loop.fwd(9);     // north-east corner
    loop.left();
    loop.fwd(3);     // north side, row 52, westwards from x = 51: the cutting
    loop.tunnel(9);  // under the spur, x 48..40
    loop.fwd(19);
    loop.left();
    loop.fwd(9);     // north-west corner
    loop.left();
    loop.fwd(1);     // west side, column 16, southwards from y = 47
    loop.down(2);
    loop.fwd(1);
    loop.down(3);    // level 7
    loop.fwd(5);
    loop.bridge(5);  // the river bridge, y 35..31
    loop.fwd(3);
    loop.down(2);    // level 5
    loop.fwd(10);
    loop.left();
    loop.fwd(11);    // south-west corner
    loop.left();
    if (loop.t.hx != 44 || loop.t.hy != 21 || loop.t.heading != 2 || loop.level != kValley) {
        std::fprintf(stderr, "mapgen: the loop does not close (ends at %d,%d heading %u level %d)\n", loop.t.hx, loop.t.hy, loop.t.heading, loop.level);
        return 1;
    }
    // Platform 2: leaves the main line in tile 26, runs along row 9, rejoins in tile 47.
    Route p2;
    p2.t = Turtle::at(26, 10, kEdgeW, 2);
    p2.level = kValley;
    p2.right();
    p2.fwd(2);
    p2.left();
    p2.fwd(20); // row 9, tiles 27..46
    p2.left();
    p2.fwd(2);
    // The through siding: leaves platform 2's track in tile 28, runs along row 8, rejoins in tile 45.
    Route siding;
    siding.t = Turtle::at(28, 9, kEdgeW, 2);
    siding.level = kValley;
    siding.right();
    siding.fwd(2);
    siding.left();
    siding.fwd(16); // row 8, tiles 29..44
    siding.left();
    siding.fwd(2);

    // ---- 2. What the land must do --------------------------------------------------
    for (const Route* r : {&loop, &p2, &siding}) {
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
    // Water: the bed, and a bank one level above the water (unless the railway already decided).
    for (int y = 0; y <= kH; ++y)
        for (int x = 0; x <= kW; ++x) {
            const int h = water_corner(x, y);
            if (h >= 0 && g.fixed[Gen::ci(x, y)] < 0) g.fix(x, y, h);
        }
    // Level ground for the station, the village, the yards and the farms.
    g.fix_rect(27, 5, 47, 11, kValley);   // station and goods yard
    g.fix_rect(24, 12, 46, 26, kValley);  // the village
    g.fix_rect(48, 4, 48, 18, kValley);   // the lane to the level crossing
    g.fix_rect(40, 42, 45, 45, 8);        // Home Farm, north of the river
    g.fix_rect(5, 15, 10, 20, 6);         // Meadow Farm, in the west
    g.fix_rect(8, 43, 9, 44, 16);         // the top of the mill knoll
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
    // The tunnel needs the hill over it.
    for (const TrackTile& t : loop.tiles) {
        if (t.layer != kLayerTunnel) continue;
        for (int dy = 0; dy <= 1; ++dy)
            for (int dx = 0; dx <= 1; ++dx)
                if (g.height[Gen::ci(t.x + dx, t.y + dy)] < t.lv_in) {
                    std::fprintf(stderr, "mapgen: the land dips below the tunnel at %d,%d\n", t.x, t.y);
                    ++g.failures;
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
    for (const Route* r : {&loop, &p2, &siding}) {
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
    // One station: the through siding (track 1), platform 2 and platform 1 on the main line (track 3).
    const u32 station = g.run(cmd::build_station(30, 8, kAxisEW, 14, 0), "station").id;
    g.run(cmd::build_station(30, 9, kAxisEW, 14, kTilePlatformA, station), "station");
    g.run(cmd::build_station(30, 10, kAxisEW, 14, kTilePlatformB, station), "station");
    g.run(cmd::set_name(1, station, "Hollowbrook"), "name");

    // How far every point is from the nearest track: nothing is planted in the way.
    {
        present::Terrain terrain;
        terrain.build(g.w.map);
        present::TrackGeometry geo;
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

    // ---- 6. Ground: woods, meadows, roads ---------------------------------------------
    const auto wooded = [&](double cx, double cy) {
        const double h = natural(cx, cy);
        const double edge = 1.6 * fbm(cx / 7.0, cy / 7.0, 40) + 0.9 * fbm(cx / 2.6, cy / 2.6, 44);
        if (cy > 47.0 && h > 15.2 + 3.0 * edge) return true;                                 // the northern hills and the spur
        if (cx < 15.0 && cy > 46.5 && (cx - 8.5) * 0.25 + (56.0 - cy) * 0.28 < 1.9 + edge) return true; // the north-west wood
        return false;
    };
    for (int y = 0; y < kH; ++y) {
        for (int x = 0; x < kW; ++x) {
            if (g.ground_at(x, y) == Ground::Water) continue;
            const double cx = x + 0.5;
            const double cy = y + 0.5;
            Ground gr = Ground::Grass;
            if (wooded(cx, cy)) gr = Ground::ForestFloor;
            else if (std::min({d_river(std::min(cx, 46.9), cy), d_pond(cx, cy), d_lower(std::max(cx, 60.0), cy)}) < 2.4) gr = Ground::Meadow; // water meadows
            else if (cy > 36.0 && fbm(cx / 6.0, cy / 6.0, 41) > 0.17) gr = Ground::Meadow;
            if (gr != Ground::Grass) g.ground(x, y, x, y, gr, 0);
        }
    }
    g.ground(30, 8, 43, 10, Ground::Gravel);         // the station's tracks
    g.ground(31, 6, 41, 7, Ground::Gravel);          // the goods yard
    g.ground(30, 11, 43, 11, Ground::Paving);        // behind platform 1
    g.ground(34, 12, 38, 12, Ground::Paving);        // the station forecourt
    g.ground(36, 13, 36, 16, Ground::RoadCobble);    // Station Road
    g.ground(33, 17, 38, 20, Ground::Paving);        // the market square
    g.ground(25, 18, 32, 18, Ground::RoadCobble);    // West Street
    g.ground(39, 18, 47, 18, Ground::RoadCobble);    // East Street
    g.ground(42, 19, 42, 21, Ground::RoadCobble);    // Church Lane
    g.ground(48, 5, 48, 18, Ground::RoadCobble);     // Crossing Lane, over the line at tile 48
    g.ground(28, 5, 63, 5, Ground::RoadCobble);      // the poplar road, east to the edge of the map
    g.ground(10, 18, 24, 18, Ground::LaneDirt);      // west out of the village, over the line, to Meadow Farm
    g.ground(30, 19, 30, 24, Ground::LaneDirt);      // Back Lane
    g.ground(31, 24, 35, 24, Ground::LaneDirt);
    g.ground(9, 38, 9, 42, Ground::LaneDirt);        // down the knoll from the mill ...
    g.ground(9, 37, 35, 37, Ground::LaneDirt);       // ... along the north bank, over the line, to the bridge lane
    g.ground(37, 43, 40, 43, Ground::LaneDirt);      // to Home Farm
    g.ground(41, 43, 45, 43, Ground::Gravel);        // its yard
    g.ground(6, 18, 9, 18, Ground::Gravel);          // Meadow Farm's yard
    // Bridge Street runs north from the square to the stone bridge; beyond it a lane goes on through the fields.
    {
        int y0 = 99;
        int y1 = -1;
        for (int y = 27; y <= 38; ++y)
            if (g.ground_at(36, y) == Ground::Water) {
                y0 = std::min(y0, y);
                y1 = std::max(y1, y);
            }
        if (y1 - y0 == 1) {
            g.building("bridge_road_stone_a", 36, y0, 0);
        } else {
            std::fprintf(stderr, "mapgen: the river is %d tiles wide at Bridge Street (y %d..%d), the bridge needs 2\n", y1 - y0 + 1, y0, y1);
            ++g.failures;
        }
        g.ground(36, 21, 36, y0 - 1, Ground::RoadCobble);
        g.ground(36, y1 + 1, 36, 46, Ground::LaneDirt);
    }

    // ---- 7. The station ---------------------------------------------------------------
    g.building("station_building_a", 35, 11, 0);  // front to the platform, back to the forecourt
    g.building("signal_box_a", 28, 11, 0);        // looks out over the west end of the station
    g.building("water_tower_a", 45, 11, 0);
    g.building("coal_stage_a", 38, 7, 2);         // faces the siding
    g.put("goods_shed_a", 31 * 8.0, 68.0, 1, 3.0);  // the siding runs through it (tiles 30 and 31)
    g.put("footbridge_a", 41 * 8.0 + 4.0, 80.0, 1, 1.0); // across platform tracks 1 and 2, east of the building
    g.put("prop_rail_water_crane", 43 * 8.0 + 5.5, 87.0, 3);
    g.put("prop_rail_water_crane", 43 * 8.0 + 5.5, 73.0, 1);
    for (int k = 0; k < 7; ++k) {
        g.put("prop_life_lamp_gas_a", 30 * 8.0 + 8.0 + k * 16.0, 87.4, 0, 0.3);
        g.put("prop_life_lamp_gas_a", 30 * 8.0 + 8.0 + k * 16.0, 72.6, 0, 0.3);
    }
    for (const double x : {262.0, 270.5, 318.0}) g.put("prop_life_bench_a", x, 87.6, 0);
    for (const double x : {266.0, 310.0}) g.put("prop_life_bench_a", x, 72.4, 2);
    g.put("prop_life_luggage_trolley", 300.5, 87.2, 1);
    g.put("prop_life_trunks", 276.5, 87.0, 1);
    g.put("prop_life_trunks", 298.0, 72.8, 0);
    g.put("prop_life_milk_churns", 322.5, 87.3, 0);
    // Semaphores: a starter at the departure end of each track, a home signal on the approach.
    g.put("prop_rail_signal_semaphore_a", 44 * 8.0 + 2.0, 86.9, 1);
    g.put("prop_rail_signal_semaphore_a", 44 * 8.0 + 2.0, 69.1, 1);
    g.put("prop_rail_signal_semaphore_a", 45 * 8.0 - 2.0, 61.1, 1);
    g.put("prop_rail_signal_semaphore_a", 23 * 8.0, 86.9, 1);
    for (const double x : {266.0, 270.0}) g.put("prop_life_crates", x, 61.2, 0, 0.8);
    g.put("prop_life_sacks", 274.5, 61.0, 0, 0.8);
    g.put("prop_life_barrels", 262.0, 60.8, 0, 0.8);
    g.put("prop_life_wagon_delivery", 286.0, 53.0, 1, 1.6);
    g.put("prop_life_cart_hay", 318.0, 53.0, 3, 1.6);
    g.put("prop_life_wagon_delivery", 314.0, 99.5, 0, 1.6);
    g.put("prop_life_postbox", 292.5, 97.2, 0, 0.3);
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
    crossing(48, 10, true);
    crossing(16, 18, false);
    crossing(16, 37, false);

    // ---- 8. The village ---------------------------------------------------------------
    const char* const kCottages[] = {"house_cottage_a", "house_cottage_b", "house_cottage_c", "house_timber_a"};
    const char* const kTerraces[] = {"house_terrace_a", "house_terrace_b", "shop_a", "shop_b"};
    const auto cottage = [&](int tx, int ty, int rot) { return g.building(kCottages[g.rng.below(4)], tx, ty, rot); };
    const auto terrace = [&](int tx, int ty, int rot) { return g.building(kTerraces[g.rng.below(4)], tx, ty, rot); };
    for (int y = 13; y <= 15; ++y) { // Station Road: terraces and shops facing each other
        terrace(35, y, 1);
        terrace(37, y, 3);
    }
    g.building("inn_a", 33, 21, 0); // the inn looks south across the square
    terrace(35, 21, 0);
    g.building("shop_a", 37, 21, 0);
    g.building("house_corner_a", 38, 21, 0);
    g.building("house_corner_a", 33, 16, 2); // the south side of the square
    g.building("shop_b", 34, 16, 2);
    terrace(35, 16, 2);
    g.building("shop_a", 37, 16, 2);
    terrace(38, 16, 2);
    for (const int y : {17, 19}) terrace(32, y, 1); // its west and east sides
    for (const int y : {17, 19}) terrace(39, y, 3);
    g.building("school_a", 27, 19, 0); // West Street
    cottage(28, 19, 0);
    cottage(26, 17, 2);
    cottage(28, 17, 2);
    cottage(31, 17, 2);
    g.building("smithy_a", 43, 19, 0); // East Street
    cottage(40, 19, 0);
    cottage(41, 17, 2);
    cottage(44, 17, 2);
    g.building("house_villa_a", 45, 19, 0);
    g.building("church_a", 41, 22, 0); // at the head of Church Lane
    cottage(35, 22, 1); // Bridge Street
    g.building("house_villa_a", 37, 22, 3);
    cottage(35, 26, 1);
    cottage(37, 26, 3);
    cottage(29, 21, 1); // Back Lane
    cottage(31, 22, 3);
    cottage(32, 25, 0);
    cottage(34, 23, 2);
    {
        // The water mill stands on the river bank by the bridge.
        int bank = 0;
        for (int y = 27; y <= 33; ++y)
            if (g.ground_at(37, y) != Ground::Water && g.w.map.tile_flat(37, y)) bank = y;
        if (bank == 0 || !g.building("house_watermill_a", 37, bank, 2)) {
            std::fprintf(stderr, "mapgen: no level bank for the water mill\n");
            ++g.failures;
        }
    }
    // Gardens: the plots beside and behind the houses, fenced.
    for (int y = 12; y <= 27; ++y)
        for (int x = 24; x <= 47; ++x) {
            if (!g.soft(x, y) || g.ground_at(x, y) != Ground::Grass) continue;
            int houses = 0;
            for (int e = 0; e < 4; ++e) {
                const int nx = x + kEdgeDx[e];
                const int ny = y + kEdgeDy[e];
                if (g.w.map.has_tile(nx, ny) && (g.w.map.tile(nx, ny).flags & kTileBlocked) != 0) ++houses;
            }
            if (houses > 0) g.ground(x, y, x, y, Ground::Garden, static_cast<int>(g.rng.below(16)) << 4);
        }
    for (int y = 12; y <= 27; ++y)
        for (int x = 24; x <= 47; ++x) {
            if (g.ground_at(x, y) != Ground::Garden) continue;
            for (int e = 0; e < 4; ++e) { // a fence or a hedge where a garden meets open land
                const int nx = x + kEdgeDx[e];
                const int ny = y + kEdgeDy[e];
                if (!g.soft(nx, ny) || g.ground_at(nx, ny) == Ground::Garden) continue;
                g.edge_object((x + y) % 3 == 0 ? "hedge_8m_a" : "prop_village_fence_picket_8m", x * 2 + 1 + kEdgeDx[e], y * 2 + 1 + kEdgeDy[e]);
            }
        }
    g.fence_rect("prop_village_wall_stone_8m", 40, 22, 43, 25); // the churchyard wall
    g.put("prop_life_well", 288.0, 152.0, 0, 1.6);
    const double stalls[5][3] = {{279.0, 145.5, 2}, {297.0, 145.5, 2}, {279.0, 158.5, 0}, {297.0, 158.5, 0}, {288.0, 163.5, 0}};
    for (int k = 0; k < 5; ++k)
        g.put((k & 1) != 0 ? "prop_village_market_stall_a" : "prop_village_market_stall_b", stalls[k][0], stalls[k][1], static_cast<int>(stalls[k][2]), 2.2);
    g.put("prop_life_handcart", 303.5, 152.0, 0, 1.0);
    g.put("prop_life_barrels", 279.5, 166.6, 0, 0.8); // outside the inn
    g.put("prop_life_signpost", 291.0, 131.0, 0, 0.3);
    // Lime trees at the corners of the square, clear of the houses round it.
    for (const auto& st : {std::pair<double, double>{270.6, 142.6}, {305.4, 142.6}, {270.6, 161.4}, {305.4, 161.4}})
        g.put(g.rng.below(2) != 0 ? "tree_lime_a" : "tree_lime_b", st.first, st.second, -1, 3.2);
    g.put("prop_life_clothesline", 254.0, 174.0, 0, 1.2);
    g.put("prop_life_clothesline", 330.0, 124.0, 1, 1.2);
    g.put("prop_life_woodpile", 226.0, 131.5, 0, 0.8);

    // ---- 9. Farms and the mill ------------------------------------------------------------
    // Home Farm, north of the river: house, barn and cart sheds round a yard.
    g.building("farmhouse_a", 41, 44, 0);
    g.building("barn_a", 43, 44, 0);
    g.building("shed_cart_a", 45, 44, 0);
    g.building("shed_cart_a", 42, 42, 2);
    for (const auto& st : {std::pair<double, double>{355.0, 339.0}, {361.5, 340.5}, {349.5, 340.0}}) g.put("haystack_a", st.first, st.second, 0, 2.3);
    g.put("prop_life_cart_hay", 334.0, 349.0, 1, 1.6);
    g.put("prop_life_plough", 366.0, 349.5, 0, 0.8);
    g.put("prop_life_beehives", 331.0, 363.5, 0, 0.8);
    g.put("prop_life_water_trough", 317.0, 354.0, 0, 0.8);
    // Meadow Farm, in the west, at the end of the lane.
    g.building("farmhouse_a", 7, 19, 0);
    g.building("barn_a", 8, 16, 2);
    g.building("shed_cart_a", 6, 17, 2);
    for (const auto& st : {std::pair<double, double>{76.0, 123.0}, {81.5, 126.5}}) g.put("haystack_a", st.first, st.second, 0, 2.3);
    g.put("prop_life_woodpile", 52.0, 157.0, 0, 0.8);
    g.put("prop_life_water_trough", 86.0, 190.0, 0, 0.8);
    g.building("windmill_tower_a", 8, 43, 0); // on the knoll; its sails face south over the valley
    g.put("prop_life_sacks", 77.0, 340.5, 0, 0.6);

    // ---- 10. Fields, hedges, the orchard ---------------------------------------------------
    // rows: 0 east-west, 1 north-south. stage: 1 young green, 2 ripe gold. tone 0..15.
    // Inside the loop, north of the river.
    g.field(18, 38, 21, 42, Ground::Pasture, 0, 0, 3);
    g.field(22, 38, 29, 43, Ground::Meadow, 0, 0, 0);          // the orchard (trees below)
    g.field(30, 38, 35, 41, Ground::FieldRapeseed, 1, 0, 6);
    g.field(37, 38, 42, 41, Ground::FieldCereal, 0, 1, 4);
    g.field(18, 43, 21, 46, Ground::FieldRoots, 1, 0, 8);
    g.field(22, 44, 29, 46, Ground::FieldCereal, 1, 2, 9);
    g.field(30, 42, 35, 46, Ground::FieldPloughed, 0, 0, 5);
    g.field(37, 44, 39, 46, Ground::Pasture, 0, 0, 10);
    g.field(46, 39, 54, 41, Ground::Pasture, 0, 0, 0);
    g.field(46, 42, 54, 46, Ground::FieldRapeseed, 0, 0, 2);
    g.field(21, 47, 27, 50, Ground::Meadow, 0, 0, 0);
    g.field(28, 47, 35, 50, Ground::FieldCereal, 0, 1, 12);
    g.field(37, 47, 44, 49, Ground::FieldRoots, 0, 0, 3);
    // Inside the loop, round the village.
    g.field(18, 20, 23, 27, Ground::FieldCereal, 1, 1, 11);
    g.field(24, 21, 28, 27, Ground::Pasture, 0, 0, 12);
    g.field(19, 13, 23, 17, Ground::FieldRoots, 0, 0, 6);
    g.field(44, 21, 46, 27, Ground::Pasture, 0, 0, 3);
    g.field(47, 20, 54, 27, Ground::FieldPloughed, 1, 0, 9);
    g.field(49, 13, 53, 17, Ground::FieldCereal, 0, 2, 4);
    g.field(24, 12, 33, 15, Ground::FieldCereal, 0, 1, 7);
    g.field(39, 12, 46, 15, Ground::Meadow, 0, 0, 0);
    // West of the line: the cow meadow, Meadow Farm's fields, the mill's field.
    g.field(1, 20, 14, 29, Ground::Meadow, 0, 0, 0);
    g.field(1, 8, 6, 14, Ground::FieldCereal, 0, 2, 13);
    g.field(7, 8, 14, 13, Ground::FieldPloughed, 1, 0, 2);
    g.field(11, 15, 14, 17, Ground::Pasture, 0, 0, 0);
    g.field(1, 38, 5, 42, Ground::FieldCereal, 1, 1, 6);
    g.field(11, 38, 14, 41, Ground::Pasture, 0, 0, 4, "prop_village_fence_picket_8m");
    // South of the line and the poplar road.
    g.field(1, 0, 6, 2, Ground::FieldRapeseed, 0, 0, 10);
    g.field(14, 0, 27, 3, Ground::FieldCereal, 0, 1, 2);
    g.field(29, 0, 46, 3, Ground::FieldPloughed, 0, 0, 12);
    g.field(49, 0, 62, 3, Ground::FieldCereal, 1, 2, 5);
    g.field(50, 7, 62, 9, Ground::Pasture, 0, 0, 2);
    g.field(17, 6, 26, 8, Ground::Meadow, 0, 0, 0);
    // East of the line.
    g.field(58, 11, 62, 19, Ground::FieldRoots, 1, 0, 1);
    g.field(58, 20, 62, 27, Ground::FieldCereal, 0, 1, 14);
    g.field(58, 38, 62, 44, Ground::FieldRapeseed, 1, 0, 8);
    g.field(58, 45, 62, 48, Ground::Pasture, 0, 0, 5);

    // The orchard: apple trees in staggered rows.
    for (int row = 0; row < 9; ++row)
        for (int col = 0; col < 12; ++col) {
            const double x = 22 * 8.0 + 3.6 + col * 5.4 + ((row & 1) != 0 ? 2.7 : 0.0) + (static_cast<int>(g.rng.below(100)) - 50) / 80.0;
            const double y = 38 * 8.0 + 3.6 + row * 5.2 + (static_cast<int>(g.rng.below(100)) - 50) / 80.0;
            if (x < 30 * 8.0 - 2.6 && y < 44 * 8.0 - 2.6) g.thing(g.rng.below(3) == 0 ? "tree_apple_b" : "tree_apple_a", x, y, 2.3, -1, 0.9);
        }
    g.put("prop_life_scarecrow", 262.0, 386.0, 0, 0.4); // in the ploughed field beside it

    // ---- 11. Trees ----------------------------------------------------------------------
    const auto tree = [&](const char* id, double x, double y, double overlap, double track_clear = 6.0) { return g.thing(id, x, y, g.rad(id), -1, overlap, track_clear); };
    // Poplars along the road.
    for (double x = 49 * 8.0 + 6.0; x < kW * 8.0 - 2; x += 11.0) {
        tree("tree_poplar_a", x, 5 * 8.0 + 4.0 + 5.2, 1.0, 5.0);
        tree("tree_poplar_b", x + 5.5, 5 * 8.0 + 4.0 - 5.2, 1.0, 5.0);
    }
    for (double x = 42 * 8.0 + 4.0; x < 47 * 8.0; x += 11.0) tree("tree_poplar_a", x, 5 * 8.0 + 4.0 - 5.2, 1.0);
    for (double y = 6 * 8.0; y < 9 * 8.0; y += 10.0) tree("tree_poplar_b", 48 * 8.0 + 4.0 + 5.2, y, 1.0);
    // Willows and bushes on the banks, reeds and lily pads at the water's edge.
    for (int y = 1; y < kH - 1; ++y) {
        for (int x = 1; x < kW - 1; ++x) {
            const bool wet = g.ground_at(x, y) == Ground::Water;
            bool other = false;
            for (int e = 0; e < 4; ++e) other = other || (g.ground_at(x + kEdgeDx[e], y + kEdgeDy[e]) == Ground::Water) != wet;
            if (!other) continue;
            const double pick = hash01(x, y, 70);
            const double px = x * 8.0 + 1.0 + 6.0 * hash01(x, y, 71);
            const double py = y * 8.0 + 1.0 + 6.0 * hash01(x, y, 72);
            if (wet) {
                if (pick < 0.34 && (x >= 38 || pick < 0.12))
                    for (int k = 0; k < 4; ++k) g.afloat("reeds_clump_a", px + 2.4 * (hash01(x + k, y, 81) - 0.5), py + 2.4 * (hash01(x, y + k, 82) - 0.5), 0.5);
                else if (pick > 0.93 && x >= 40) g.afloat("lily_pads_a", px, py, 0.8);
            } else if (pick < 0.24) {
                tree(pick < 0.12 ? "tree_willow_a" : "tree_willow_b", px, py, 0.6, 9.0);
            } else if (pick < 0.40) {
                g.thing(pick < 0.32 ? "bush_a" : "bush_c", px, py, 1.3);
            }
        }
    }
    // A jetty with a rowing boat on the village side of the pond, a punt out on the water, ducks.
    g.afloat("prop_life_jetty", 43 * 8.0 + 4.0, 30 * 8.0 + 1.5, 1.0, 2);
    g.afloat("prop_life_rowboat", 43 * 8.0 + 6.6, 30 * 8.0 + 2.5, 1.2, 0);
    g.afloat("prop_life_punt", 50 * 8.0 + 3.0, 34 * 8.0, 2.2, 1);
    for (const auto& d : {std::pair<double, double>{372.0, 266.0}, {374.5, 267.5}, {377.0, 265.0}, {410.0, 276.0}, {412.5, 274.5}, {428.0, 262.0}}) g.afloat("animal_duck_a", d.first, d.second, 0.3);
    for (int y = 29; y <= 35; ++y)
        if (g.ground_at(59, y) == Ground::Water && g.ground_at(60, y) == Ground::Water) g.afloat("weir_a", 60 * 8.0, y * 8.0 + 4.0, 0.2, 0);

    // The woods: conifers on the high ground, with birch and pine at the edges and on the spur.
    for (double y = 2.0; y < kH * 8.0 - 2.0; y += 5.2) {
        for (double x = 2.0; x < kW * 8.0 - 2.0; x += 5.2) {
            const int tx = static_cast<int>(x / 8);
            const int ty = static_cast<int>(y / 8);
            if (g.ground_at(tx, ty) != Ground::ForestFloor) continue;
            const int kx = static_cast<int>(x * 10);
            const int ky = static_cast<int>(y * 10);
            const double jx = x + (hash01(kx, ky, 50) - 0.5) * 4.0;
            const double jy = y + (hash01(kx, ky, 51) - 0.5) * 4.0;
            const double pick = hash01(kx, ky, 52);
            if (fbm(x / 26.0, y / 26.0, 53) + 0.25 * pick < -0.13) continue; // glades
            int edge = 0; // how much open land is next to this tile
            for (int e = 0; e < 4; ++e) edge += g.w.map.has_tile(tx + kEdgeDx[e], ty + kEdgeDy[e]) && g.ground_at(tx + kEdgeDx[e], ty + kEdgeDy[e]) != Ground::ForestFloor ? 1 : 0;
            const bool light = edge > 0 || (x > 300.0 && fbm(x / 30.0, y / 30.0, 54) > 0.05);
            if (light && pick < 0.3) tree(pick < 0.15 ? "tree_birch_a" : "tree_birch_b", jx, jy, 0.8, 5.5);
            else if (light && pick < 0.55) tree("tree_pine_a", jx, jy, 0.56, 5.5);
            else tree(pick < 0.7 ? "tree_spruce_a" : (pick < 0.85 ? "tree_spruce_b" : "tree_spruce_c"), jx, jy, 0.56, 5.5);
        }
    }
    // Broadleaf copses in the valley.
    struct Copse {
        double x, y, r;
        int n;
    };
    const Copse copses[] = {
        {104.0, 300.0, 22.0, 9},  // the north bank by the river bridge, west of the line
        {426.0, 116.0, 20.0, 8},  // inside the south-east curve
        {492.0, 224.0, 22.0, 9},  // east of the viaduct, south bank
        {494.0, 296.0, 22.0, 9},  // east of the viaduct, north bank
        {432.0, 310.0, 15.0, 5},  // the north shore of the pond
        {166.0, 236.0, 15.0, 5},  // between the village and the west line
        {52.0, 52.0, 20.0, 8},    // by the willow pool
        {150.0, 388.0, 15.0, 5},  // the north-west corner, inside the loop
        {88.0, 252.0, 13.0, 4},   // the river bank in the cow meadow
        {478.0, 404.0, 18.0, 7},  // the north-east corner, outside the loop
    };
    const char* const kBroad[] = {"tree_oak_a", "tree_oak_b", "tree_oak_c", "tree_beech_a", "tree_lime_a", "tree_birch_a", "tree_birch_b"};
    for (const Copse& c : copses) {
        int made = 0;
        for (int tries = 0; tries < c.n * 40 && made < c.n; ++tries) {
            const double a = g.rng.below(6283) / 1000.0;
            const double d = c.r * std::sqrt(g.rng.below(1000) / 1000.0);
            if (tree(kBroad[g.rng.below(7)], c.x + std::cos(a) * d, c.y + std::sin(a) * d, 0.55)) ++made;
        }
    }
    // Trees in the village, then single trees in the hedgerows and out in the fields.
    tree("tree_birch_b", 347.5, 204.0, 1.0); // in the churchyard
    tree("tree_birch_a", 325.0, 201.0, 1.0);
    tree("tree_lime_b", 232.0, 185.0, 0.8);
    tree("tree_beech_a", 372.0, 130.0, 0.6);
    for (int tries = 0, made = 0; tries < 2500 && made < 40; ++tries) {
        const int hx = static_cast<int>(g.rng.below(kW * 2 - 4)) + 2;
        const int hy = static_cast<int>(g.rng.below(kH * 2 - 4)) + 2;
        const auto found = g.edge_used.find({hx, hy});
        if (found == g.edge_used.end() || !found->second) continue; // only where a hedge runs
        if (hx > 46 && hx < 96 && hy > 22 && hy < 58) continue;     // not in the village
        const char* id = kBroad[g.rng.below(5)];
        const double off = (g.rng.below(2) != 0 ? 1.0 : -1.0) * 0.5;
        const bool along_x = (hx & 1) != 0;
        if (g.thing(id, hx * 4.0 + (along_x ? 0.0 : off), hy * 4.0 + (along_x ? off : 0.0), g.rad(id) * 0.7, -1, 1.5, 9.0)) ++made;
    }
    for (int tries = 0, made = 0; tries < 800 && made < 12; ++tries) {
        const double x = 8.0 + g.rng.below(kW * 8 - 16);
        const double y = 8.0 + g.rng.below(kH * 8 - 16);
        const Ground gr = g.ground_at(static_cast<int>(x / 8), static_cast<int>(y / 8));
        if (gr != Ground::Meadow && gr != Ground::Pasture && gr != Ground::Grass) continue;
        if (y < 28 * 8.0 && x > 24 * 8.0 && x < 47 * 8.0) continue; // not in the village
        if (tree(kBroad[g.rng.below(4)], x, y, 1.6, 11.0)) ++made;
    }
    // Bushes on the railway banks.
    for (int tries = 0, made = 0; tries < 900 && made < 46; ++tries) {
        const double x = 8.0 + g.rng.below(kW * 8 - 16);
        const double y = 8.0 + g.rng.below(kH * 8 - 16);
        const double d = g.tdist(x, y);
        if (d < 6.0 || d > 10.5) continue;
        if (y < 30 * 8.0 && x > 24 * 8.0 && x < 48 * 8.0) continue;
        const u32 k = g.rng.below(3);
        if (g.thing(k == 0 ? "bush_a" : (k == 1 ? "bush_b" : "bush_c"), x, y, 1.3, -1, 1.0, 4.6)) ++made;
    }
    // Telegraph poles along the line, on the outside of the loop, every 48 m of plain track.
    {
        present::Terrain terrain;
        terrain.build(g.w.map);
        present::TrackGeometry geo;
        present::build_track_geometry(g.w.map, &terrain, present::GeometryOptions(), geo);
        for (const present::CentreLine& line : geo.lines) {
            if (line.kind != present::LineKind::Trunk || line.samples.back().dist < 150.0) continue;
            double next = 20.0;
            for (const present::RailSample& sm : line.samples) {
                if (sm.dist < next) continue;
                next = sm.dist + 48.0;
                if (sm.layer != kLayerSurface) continue;
                // The outside is the side away from the middle of the map.
                double nx = -sm.tangent.y;
                double ny = sm.tangent.x;
                if (nx * (sm.pos.x - 256.0) + ny * (sm.pos.y - 256.0) < 0) {
                    nx = -nx;
                    ny = -ny;
                }
                const double px = sm.pos.x + nx * 4.4;
                const double py = sm.pos.y + ny * 4.4;
                if (px < 2 || py < 2 || px > kW * 8 - 2 || py > kH * 8 - 2) continue;
                const Tile& tile = g.w.map.tile(static_cast<int>(px / 8), static_cast<int>(py / 8));
                if (tile.station != 0 || tile.track != 0 || (tile.flags & kTileBlocked) != 0 || static_cast<Ground>(tile.ground) == Ground::Water) continue;
                if (Gen::is_hard(static_cast<Ground>(tile.ground)) || !g.room(px, py, 0.6, 1.0)) continue;
                g.place("prop_rail_telegraph_pole", px, py, 0.5, std::fabs(sm.tangent.x) > std::fabs(sm.tangent.y) ? 0 : 1);
            }
        }
    }

    // ---- 12. Life: where the animals start ---------------------------------------------
    const auto herd = [&](const char* const* ids, int kinds, double cx, double cy, double spread, int n) {
        for (int tries = 0, made = 0; tries < n * 30 && made < n; ++tries) {
            const double x = cx + (g.rng.below(2000) / 1000.0 - 1.0) * spread;
            const double y = cy + (g.rng.below(2000) / 1000.0 - 1.0) * spread * 0.6;
            if (g.thing(ids[g.rng.below(static_cast<u32>(kinds))], x, y, 1.5, -1, 1.0, 8.0)) ++made;
        }
    };
    const char* const kCows[] = {"animal_cow_a", "animal_cow_a_brown", "animal_cow_b", "animal_cow_b_brown", "animal_cow_c"};
    const char* const kSheep[] = {"animal_sheep_a", "animal_sheep_b"};
    const char* const kHorses[] = {"animal_horse_a"};
    herd(kCows, 5, 58.0, 198.0, 30.0, 9);   // the cow meadow in the west
    herd(kCows, 5, 304.0, 362.0, 9.0, 4);   // Home Farm's paddock
    herd(kSheep, 2, 158.0, 322.0, 12.0, 9); // sheep by the orchard
    herd(kSheep, 2, 100.0, 318.0, 10.0, 6); // and below the mill
    herd(kHorses, 1, 370.0, 196.0, 8.0, 2); // two horses in the paddock behind the church

    // ---- 13. Lines and trains ----------------------------------------------------------
    const u32 express_line = g.run(cmd::create_line(), "line").id;
    g.run(cmd::set_name(2, express_line, "Valley Circle"), "name");
    g.run(cmd::line_add_stop(express_line, station, 3, 25 * kTicksPerSecond), "stop");
    const u32 goods_line = g.run(cmd::create_line(), "line").id;
    g.run(cmd::set_name(2, goods_line, "Valley Goods"), "name");
    g.run(cmd::line_add_stop(goods_line, station, 1, 40 * kTicksPerSecond), "stop");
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
        g.run(cmd::place_train(id, tx, ty, kLayerSurface, kPieceEW, 0, off), "place train");
        return id;
    };
    // The express, centred on platform 1 (112 m of platform, 84.1 m of train).
    make_train(express_line, {"loco_express_a", "tender_a", "coach_a", "coach_a", "coach_a", "coach_a", "coach_brake_a"}, 42, 10, 2050);
    // The goods, waiting in the siding (51 m of train).
    make_train(goods_line, {"loco_tank_a", "wagon_coal_a", "wagon_coal_a", "wagon_coal_a", "wagon_coal_a", "wagon_coal_a", "wagon_van_a", "wagon_brake_a"}, 40, 8, 1500);

    // ---- 14. The land beyond the edge --------------------------------------------------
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
                // Near the map: the same land, carried on. Further out it gives way to the
                // broad shape of the country: the valley running east and west, hills to the
                // north, low downs to the south.
                const double outside = std::max({-cx, cx - 64.0, -cy, cy - 64.0, 0.0});
                const double near_land = natural(std::clamp(cx, -6.0, 70.0), std::clamp(cy, -6.0, 70.0));
                const double country = 5.0 + 15.0 * smooth((cy - 36.0) / 70.0) + 6.0 * smooth((20.0 - cy) / 120.0) + 9.0 * fbm(cx / 45.0, cy / 45.0, 90) +
                                       3.0 * fbm(cx / 14.0, cy / 14.0, 91);
                double h = near_land + (country - near_land) * smooth(outside / 36.0);
                const double valley = std::fabs(cy - 33.5);
                const bool river = valley < 2.2 && (cx < 0.0 || cx > 64.0);
                if ((cx < 0.0 || cx > 64.0) && valley < 12.0) h = std::min(h, 2.6 + valley * 0.5);
                Ground cover = Ground::Grass;
                const double woods = fbm(cx / 22.0, cy / 22.0, 95);
                const double crops = fbm(cx / 9.0, cy / 9.0, 96);
                if (river) cover = Ground::Water;
                else if (h > 17.0 || woods > 0.14) cover = Ground::ForestFloor;
                else if (crops > 0.12) cover = Ground::FieldCereal;
                else if (crops < -0.16) cover = Ground::FieldPloughed;
                else if (crops > 0.02) cover = Ground::Pasture;
                b.height_dm[static_cast<std::size_t>(j) * 57 + static_cast<std::size_t>(i)] = static_cast<i16>(std::lround(std::max(h, 1.5) * 10.0));
                b.cover[static_cast<std::size_t>(j) * 57 + static_cast<std::size_t>(i)] = static_cast<u8>(cover);
            }
        }
    }

    if (g.failures != 0) {
        std::fprintf(stderr, "mapgen: %d problems; nothing written\n", g.failures);
        return 1;
    }

    // ---- 15. Write it, and prove the file gives back the same world ------------------------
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
    std::printf("  %-26s %4d\ntrack pieces: %d (loop: %zu)\n", "total", total, pieces, loop.tiles.size());
    return 0;
}
