// Smooth terrain: a continuous surface with continuous normals through the
// map's corner heights, for rendering a subdivided mesh without facets.
// See docs/core/api.md, "Terrain".
#pragma once

#include <vector>

#include "wb/map.h"
#include "wb/present/vec.h"

namespace wb::present {

class Terrain {
public:
    // Reads everything it needs from the map; the Terrain does not refer to the map afterwards.
    void build(const Map& map);
    // Brings a terrain built from `older` (an earlier snapshot's map) up to `now`, working out only
    // the parts round the chunks that changed (Map::chunk_unchanged); the result is exactly what
    // build(now) gives. Returns whether anything changed (false: the same surface as before).
    bool update(const Map& now, const Map& older);
    // Works the surface out again round one map chunk (cx, cy) only (Map::chunks_x/y), from `now`: a caller that
    // knows which chunks changed (and spreads them over time) calls this for each, and the result is then exactly
    // what build(now) gives. False (nothing done) when `now` is not the size or backdrop this terrain was built for.
    bool refresh_chunk(const Map& now, int cx, int cy);
    // The same surface to the bit (for tests).
    bool same_surface(const Terrain& other) const;

    double width_m() const { return w_ * kTileM; }
    double depth_m() const { return h_ * kTileM; }

    // Height of the ground in metres at any point, also beyond the map edge
    // (there it blends into the map's backdrop over about 100 m).
    // Where a tunnel runs close under the surface the ground is cut open down
    // to the track (the approach to the portal).
    double height(double x, double y) const;
    // The same surface without the tunnel approach cuts.
    double natural_height(double x, double y) const;
    // Unit normal of height().
    Vec3 normal(double x, double y) const;

    // Fills a regular grid: nx * ny heights (and normals, 3 floats each, when
    // `normals` is not null), row by row from (x0, y0) with `step` metres between samples.
    void sample_grid(double x0, double y0, double step, int nx, int ny, float* heights, float* normals) const;

    // True when every point of tile (x, y) is exactly at its corner level (level land).
    bool tile_is_level(int x, int y) const;

private:
    void compute(const Map& map, int wx0, int wy0, int wx1, int wy1);
    double patch(double x, double y) const;
    double backdrop(double x, double y) const;
    std::size_t ci(int x, int y) const { return static_cast<std::size_t>(y) * static_cast<std::size_t>(w_ + 1) + static_cast<std::size_t>(x); }

    int w_ = 0;
    int h_ = 0;
    // Kept as floats (micrometres at these heights): 12 bytes a corner, not 24 (a 4,096 map: 200 MB
    // instead of 400; docs/core/api.md 21.5).
    std::vector<float> z_;  // smoothed corner heights, metres
    std::vector<float> gx_; // corner gradients, metres per metre
    std::vector<float> gy_;
    std::vector<u8> tunnel_axis_; // per tile
    std::vector<i8> tunnel_level_;
    Backdrop backdrop_;
};

// The free height a tunnel bore needs above the track base. Where the natural
// ground is lower than this above a tunnel, Terrain::height() cuts it open.
constexpr double kTunnelBoreM = 6.0;

} // namespace wb::present
