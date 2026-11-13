// simview: a top-down (and oblique) software renderer for the simulation, for checking maps
// and motion without Unreal. Not part of the game. Floating point throughout.
#pragma once

#include <string>
#include <vector>

#include "wb/api.h"
#include "wb/present/terrain.h"
#include "wb/present/track_geom.h"

namespace simview {

struct Image {
    int w = 0;
    int h = 0;
    std::vector<unsigned char> rgb; // w * h * 3, top row first
};

struct ViewOptions {
    double x0 = 0, y0 = 0, x1 = 0, y1 = 0; // view rectangle in metres; all zero = the whole map
    double ppm = 2.0;                      // output pixels per metre
    int ss = 2;                            // supersampling per axis
    bool grid = false;                     // draw the tile grid
    bool contours = true;                  // faint contour lines every 2 m
    double margin_m = 0;                   // extra land shown round the whole-map view
};

class Renderer {
public:
    // Renders everything that does not move (land, water, track, objects) for the
    // given snapshot. Call again when the map changes.
    void set_scene(const wb::Snapshot& snap, const ViewOptions& view);
    // Adds the trains at interpolation fraction alpha and writes the final image.
    void frame(const wb::Snapshot& snap, double alpha, Image& out) const;

    int out_w() const { return out_w_; }
    int out_h() const { return out_h_; }

private:
    struct Canvas;
    ViewOptions view_;
    int out_w_ = 0;
    int out_h_ = 0;
    int cw_ = 0; // canvas (supersampled) size
    int ch_ = 0;
    std::vector<unsigned char> bg_;
};

// The map and its trains as the game camera sees them: looking north-east along the grid
// diagonal, 40 degrees down, orthographic, everything as simple solids at true size. `view`
// may name a rectangle of the map (metres) to look at more closely.
void render_oblique(const wb::Snapshot& snap, const ViewOptions& view, Image& out);

bool write_png(const char* path, const Image& img);
// Tiles images (all the same size) into one sheet with `cols` columns.
void make_sheet(const std::vector<Image>& frames, int cols, Image& out);

} // namespace simview
