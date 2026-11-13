// simview: renders a map (and its trains) to PNG, top-down or from the game camera's side.
//
//   simview <map.wbmap> [options]
//     --content <dir>       game content directory (default: content next to the map's parent, or ./content)
//     --out <file.png>      output file (default simview.png); with --frames and no --sheet, a
//                           pattern such as out/frame_%04d.png
//     --view x0 y0 x1 y1    rectangle to show, in metres (default: the whole map)
//     --margin <m>          extra land shown round the whole-map view
//     --ppm <n>             pixels per metre (default 2)
//     --ss <n>              supersampling per axis (default 2)
//     --ticks <n>           run the simulation this long before the first frame
//     --frames <n>          number of frames (default 1)
//     --every <n>           ticks between frames (default 30)
//     --sheet <cols>        put all frames into one image, this many per row
//     --follow <metres>     keep the view centred on the first train, this many metres wide
//     --oblique             the game camera's view (north-east, 40 degrees down) instead of top-down;
//                           with --view, a closer look at that rectangle of the map
//     --grid                draw the tile grid
//     --no-contours         leave out the contour lines
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "render.h"
#include "wb/text.h"

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: simview <map.wbmap> [--out f.png] [--view x0 y0 x1 y1] [--ppm n] [--ticks n] [--frames n --every n --sheet cols] [--follow m] [--grid]\n");
        return 2;
    }
    const std::string map_path = argv[1];
    std::string content_dir;
    std::string out = "simview.png";
    simview::ViewOptions view;
    int ticks = 0;
    int frames = 1;
    int every = 30;
    int sheet = 0;
    double follow = 0;
    bool oblique = false;
    for (int i = 2; i < argc; ++i) {
        const std::string a = argv[i];
        const auto num = [&](int k) { return i + k < argc ? std::atof(argv[i + k]) : 0.0; };
        if (a == "--content" && i + 1 < argc) content_dir = argv[++i];
        else if (a == "--out" && i + 1 < argc) out = argv[++i];
        else if (a == "--view" && i + 4 < argc) {
            view.x0 = num(1);
            view.y0 = num(2);
            view.x1 = num(3);
            view.y1 = num(4);
            i += 4;
        } else if (a == "--margin") view.margin_m = num(1), ++i;
        else if (a == "--ppm") view.ppm = num(1), ++i;
        else if (a == "--ss") view.ss = static_cast<int>(num(1)), ++i;
        else if (a == "--ticks") ticks = static_cast<int>(num(1)), ++i;
        else if (a == "--frames") frames = static_cast<int>(num(1)), ++i;
        else if (a == "--every") every = static_cast<int>(num(1)), ++i;
        else if (a == "--sheet") sheet = static_cast<int>(num(1)), ++i;
        else if (a == "--follow") follow = num(1), ++i;
        else if (a == "--oblique") oblique = true;
        else if (a == "--grid") view.grid = true;
        else if (a == "--no-contours") view.contours = false;
        else {
            std::fprintf(stderr, "unknown option %s\n", a.c_str());
            return 2;
        }
    }
    if (content_dir.empty()) {
        // content/maps/x.wbmap -> content
        const std::size_t slash = map_path.find_last_of('/');
        content_dir = slash == std::string::npos ? ".." : map_path.substr(0, slash) + "/..";
    }
    std::string err;
    const wb::ContentPtr content = wb::load_content_dir(content_dir.c_str(), &err);
    if (content == nullptr) {
        std::fprintf(stderr, "%s\n", err.c_str());
        return 1;
    }
    std::string text;
    if (!wb::read_file(map_path.c_str(), text)) {
        std::fprintf(stderr, "cannot read %s\n", map_path.c_str());
        return 1;
    }
    wb::Sim sim(content);
    if (!sim.load_map(text, &err)) {
        std::fprintf(stderr, "%s: %s\n", map_path.c_str(), err.c_str());
        return 1;
    }
    if (ticks > 0) sim.step(ticks);

    if (oblique) {
        simview::Image img;
        simview::render_oblique(*sim.snapshot(), view, img);
        if (!simview::write_png(out.c_str(), img)) {
            std::fprintf(stderr, "cannot write %s\n", out.c_str());
            return 1;
        }
        std::printf("wrote %s (%d x %d), oblique, at tick %u\n", out.c_str(), img.w, img.h, sim.snapshot()->tick);
        return 0;
    }

    simview::Renderer renderer;
    std::vector<simview::Image> shots;
    bool scene_ready = false;
    for (int f = 0; f < frames; ++f) {
        if (f > 0) sim.step(every);
        const std::shared_ptr<const wb::Snapshot> snap = sim.snapshot();
        if (follow > 0 && !snap->trains.empty()) {
            wb::present::RailSample head;
            wb::present::pose_point(snap->map->map, snap->trains[0], 1.0, snap->trains[0].length_mm / 2000.0, head);
            view.x0 = head.pos.x - follow / 2;
            view.x1 = head.pos.x + follow / 2;
            view.y0 = head.pos.y - follow * 0.3;
            view.y1 = head.pos.y + follow * 0.3;
            scene_ready = false;
        }
        if (!scene_ready) {
            renderer.set_scene(*snap, view);
            scene_ready = true;
        }
        simview::Image img;
        renderer.frame(*snap, 1.0, img);
        if (sheet > 0) {
            shots.push_back(std::move(img));
        } else {
            char name[1024];
            if (frames > 1) std::snprintf(name, sizeof(name), out.c_str(), f);
            else std::snprintf(name, sizeof(name), "%s", out.c_str());
            if (!simview::write_png(name, img)) {
                std::fprintf(stderr, "cannot write %s\n", name);
                return 1;
            }
            if (frames == 1) std::printf("wrote %s (%d x %d) at tick %u\n", name, img.w, img.h, snap->tick);
        }
    }
    if (sheet > 0) {
        simview::Image all;
        simview::make_sheet(shots, sheet, all);
        if (!simview::write_png(out.c_str(), all)) {
            std::fprintf(stderr, "cannot write %s\n", out.c_str());
            return 1;
        }
        std::printf("wrote %s (%d x %d): %d frames, %d ticks apart\n", out.c_str(), all.w, all.h, frames, every);
    } else if (frames > 1) {
        std::printf("wrote %d frames, %d ticks apart\n", frames, every);
    }
    return 0;
}
