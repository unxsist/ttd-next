// wb_headless: check the core's rules without the game. Makes a map from a seed, runs commands from a script, prints
// the map as text and writes a small PPM picture.
//
//   wb_headless [--seed N] [--size N | --w N --h N] [--towns 0|1] [--rivers 0|1] [--script file] [--text]
//               [--ppm file] [--ticks N]
//
// Script lines (# starts a comment; coordinates are tiles, or grid points for raise/lower):
//   raise x y [x y ...]          lower x y [x y ...]      (one drag: all points in one command)
//   track x y PIECE ex ey        untrack x y PIECE ex ey  (PIECE: WE SN SW SE NW NE)
//   bridge ax ay bx by           unbridge x y
//   tunnel x y                   untunnel x y
//   train x y PIECE [rev]        untrain id
//   undo   redo   tick N   set allow90 0|1
//   expect ok|refused [reason_key]     (checks the last command; a failed expect makes the exit code 1)
//   expect hash HEX | expect trains N
//   print   hash   trains   ppm file   save file   load file
//   heights x0 y0 x1 y1   (land adjusts: the point heights in a box, north row first)
//   look x0 y0 x1 y1      (land adjusts: kind, lowest corner and ^ sloped / f foundation per tile, north row first)
//   sites   (places where a bridge over water, a tunnel and a flat 6 x 6 block work on this map)
// world (night of 2026-11-22):
//   world towns|rivers|fields 0|1   (options for the next `seed` line)    seed N [w h]   (a new map with the options)
//   towns   (lists the towns)    worldsites   (a river bridge, a road to cross, a house, a river tile, a town station)
//   expect towns N | expect rivers N (river tiles at least N) | expect name station_id text...
//   expect fields N (field tiles, exactly) | expect field x y crop|none | expect fieldscleared N (last command)
//   expect crossing (the last command made a level crossing) | expect kind x y land|water|track|river|road|house|...
// 1b:
//   station ax ay bx by WE|SN    unstation ax ay bx by    depot x y W|E|S|N    undepot x y    rename id name...
//   buy depot tank|tender|coach|open|van    sell train [last]    clone train [depot]
//   start id   stop id   turn id   senddepot id
//   order id add station|depot target [before]   order id remove idx   order id skip [to]   order id nonstop idx 0|1
// 2a, the first chain (docs/rules/16-goods-and-stock.md, 17-research.md):
//   world camps 0|1 (or --camps 1)   sandbox on|off   works x y sawmill [turned]   unworks x y   buy depot log
//   order id fullload idx 0|1   select node   stock   works   goods station   cargo train   research   events
//   untilstock good N maxticks   untilnode node maxticks   untilload train N maxticks
//   chainsite (a log line from a camp to a sawmill)   linksite (two towns joined by track)
//   expect stock good N (at least N)   expect stockis good N (exactly)   expect cost good N (the last command's)
//   expect missing good (the last was refused for want of it)   expect lockedby node   expect node id open|waiting|selected
//   expect selected node   expect waiting station good N (at least)   expect load train N (at least, all wagons)
//   expect camps N (at least)   expect works N (exactly, all kinds)   expect sandbox 0|1   expect made works N (at least)
//   mark (the pace clock starts)   clock label (minutes since the mark, and the stock)   expect since MIN MAX (minutes)
//   chainsite [camp] (the next camp no station reaches yet, or that camp)
//   set stoponlyordered 0|1   set adjust 0|1 (land adjusts)
//   expect status id key | expect stops id N | expect orders id N | expect stations N | expect cur id N
//   expect depot id D (inside depot D; 0 on the map) | expect vehicles id N
//   until id status_key maxticks   (ticks until the train's status key is reached; fails if not within maxticks)
//   status   (every train: its status in plain words)   line   (sites1b: a place for two stations and a line)
// 1c (signals, docs/rules/14-signals.md):
//   signal x y PIECE KIND FACING     (KIND: block entry exit combo path oneway; FACING: fwd back both)
//   signals x y PIECE ex ey KIND FACING [every]   (the drag)    unsignal x y PIECE    unsignals x y PIECE ex ey
//   suggest x y   (prints the helper's suggestion)    placesuggested x y    hints    waits    crashes
//   set crashes 0|1   (0: 1b behaviour for old scripts: no crashes, no depot block rule)
//   expect signals N | expect crashes N (crashes so far) | expect wait id key|none | expect wrecked id 0|1
//   expect hints kind_key N | expect suggest x y layout_key N (N signals not yet there) | expect reserved id N
// Every command prints one line: what it did (ok or the reason) and the price.
#include "wb/testhooks.h"
#include "save_m11_fixture.h"  // 3: core/tests (writefixture)
#include "save_m14_fixture.h"  // 3b
#include "save_age2gate_fixture.h"  // 4a
#include "save_jam_fixture.h"  // 3d, s3d-core-c

#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "sites.h"
#include "chainsites.h"
#include "state.h"  // 1c: detail::set_crashes
#include "wb/wb.h"

// 2b: the process's peak memory, for the soak (declared by hand: windows.h is kept out of this file).
#ifdef _WIN32
extern "C" {
__declspec(dllimport) void* __stdcall GetCurrentProcess();
__declspec(dllimport) int __stdcall K32GetProcessMemoryInfo(void* process, void* counters, unsigned long size);
}
#endif

// s3d-core-b: served as the town deeds count it (docs/rules/28-demand.md, "Served"): on a demand map a station of the
// company serves the town, else passengers come to it (rule 19)
static bool deed_served(const wb::Sim& sim, const wb::TownGrowth& g) {
  return sim.map_options().demand ? !g.stations.empty() : g.passengers_in > 0;
}

namespace {
// Megabytes of memory the process has used at its peak (0: not known on this platform).
double peak_memory_mb() {
#ifdef _WIN32
  struct Counters {
    unsigned long cb = 0, page_faults = 0;
    size_t peak_working_set = 0, working_set = 0, quota_peak_paged = 0, quota_paged = 0, quota_peak_nonpaged = 0,
           quota_nonpaged = 0, pagefile = 0, peak_pagefile = 0;
  } c;
  c.cb = sizeof c;
  if (!K32GetProcessMemoryInfo(GetCurrentProcess(), &c, sizeof c)) return 0;
  return double(c.peak_working_set) / (1024.0 * 1024.0);
#else
  std::ifstream st("/proc/self/status");
  std::string key;
  while (st >> key) {
    if (key == "VmHWM:") {
      double kb = 0;
      st >> kb;
      return kb / 1024.0;
    }
  }
  return 0;
#endif
}

bool parse_piece(const std::string& s, wb::Piece& p) {
  static const char* names[6] = {"WE", "SN", "SW", "SE", "NW", "NE"};
  for (int i = 0; i < 6; ++i)
    if (s == names[i]) {
      p = wb::Piece(i);
      return true;
    }
  return false;
}

void print_map(const wb::Sim& sim) {
  const int w = sim.width(), h = sim.height();
  std::printf("heights (lowest corner, ~ water, , shore):\n");
  for (int y = h - 1; y >= 0; --y) {
    std::string row;
    for (int x = 0; x < w; ++x) {
      const wb::TileInfo ti = sim.tile({x, y});
      if (ti.kind == wb::TileKind::Water) row += '~';
      else if (ti.shore) row += ',';
      else row += "0123456789ABCDEF"[sim.shape({x, y}).base & 15];
    }
    std::printf("%3d %s\n", y, row.c_str());
  }
  std::printf("contents (- | / \\ track, + several, B bridge end, = under a bridge, T tunnel mouth, ^ woods, . trees):\n");
  for (int y = h - 1; y >= 0; --y) {
    std::string row;
    for (int x = 0; x < w; ++x) {
      const wb::TileInfo ti = sim.tile({x, y});
      char c = ' ';
      if (ti.kind == wb::TileKind::Water) c = '~';
      if (ti.trees >= 3) c = '^';
      else if (ti.trees) c = '.';
      if (ti.bridge_over[0] || ti.bridge_over[1]) c = '=';
      if (ti.pieces) {
        int n = 0;
        for (int p = 0; p < 6; ++p) n += (ti.pieces >> p) & 1;
        if (n > 1) c = '+';
        else if (ti.pieces & wb::piece_bit(wb::Piece::WE)) c = '-';
        else if (ti.pieces & wb::piece_bit(wb::Piece::SN)) c = '|';
        else if (ti.pieces & (wb::piece_bit(wb::Piece::SE) | wb::piece_bit(wb::Piece::NW))) c = '/';
        else c = '\\';
      }
      if (ti.kind == wb::TileKind::BridgeHead) c = 'B';
      if (ti.kind == wb::TileKind::TunnelMouth) c = 'T';
      row += c;
    }
    std::printf("%3d %s\n", y, row.c_str());
  }
}

void write_ppm(const wb::Sim& sim, const std::string& path) {
  constexpr int S = 8;  // pixels a tile
  const int w = sim.width(), h = sim.height(), W = w * S, H = h * S;
  std::vector<unsigned char> img(size_t(W) * H * 3, 0);
  auto put = [&](int px, int py, int r, int g, int b) {
    if (px < 0 || py < 0 || px >= W || py >= H) return;
    unsigned char* q = &img[(size_t(H - 1 - py) * W + px) * 3];  // y north is up
    q[0] = (unsigned char)r;
    q[1] = (unsigned char)g;
    q[2] = (unsigned char)b;
  };
  auto line = [&](float x0, float y0, float x1, float y1, int r, int g, int b) {
    for (int i = 0; i <= 32; ++i) {
      const float t = float(i) / 32.0f;
      put(int((x0 + (x1 - x0) * t) * S), int((y0 + (y1 - y0) * t) * S), r, g, b);
    }
  };
  for (int ty = 0; ty < h; ++ty)
    for (int tx = 0; tx < w; ++tx) {
      const wb::TileInfo ti = sim.tile({tx, ty});
      for (int py = 0; py < S; ++py)
        for (int px = 0; px < S; ++px) {
          // bilinear height for shading
          const float fx = (px + 0.5f) / S, fy = (py + 0.5f) / S;
          const float hsw = float(sim.corner_height({tx, ty}, wb::Corner::SW)), hse = float(sim.corner_height({tx, ty}, wb::Corner::SE));
          const float hnw = float(sim.corner_height({tx, ty}, wb::Corner::NW)), hne = float(sim.corner_height({tx, ty}, wb::Corner::NE));
          const float hgt = (hsw * (1 - fx) + hse * fx) * (1 - fy) + (hnw * (1 - fx) + hne * fx) * fy;
          const float slope = ((hse + hne) - (hsw + hnw)) * 0.5f - ((hnw + hne) - (hsw + hse)) * 0.5f;  // light from the NW
          int r, g, b;
          if (ti.kind == wb::TileKind::Water) {
            r = 52; g = 96; b = 140;
          } else if (ti.shore && hgt < 0.5f) {
            r = 196; g = 182; b = 132;
          } else {
            const float k = 0.7f + 0.05f * hgt - 0.12f * slope;
            r = int(96 * k); g = int(150 * k); b = int(70 * k);
          }
          if (ti.trees && ((px * 7 + py * 3 + tx + ty) % (6 - ti.trees)) == 0) { r = 34; g = 70; b = 30; }
          if (ti.rocks && ((px * 5 + py * 11 + tx * 3 + ty) % (7 - ti.rocks)) == 0) { r = 150; g = 146; b = 138; }
          if (ti.field.field) {  // fields: the crop's colour, rows along the block's axis, the boundaries
            static const int kc[6][3] = {{214, 178, 82}, {222, 204, 140}, {92, 140, 60}, {128, 92, 64}, {176, 180, 104}, {104, 160, 72}};
            const int* c = kc[int(ti.field.crop)];
            const int row = ti.field.rows_y ? px : py;
            const int dk = (row & 1) && ti.field.crop != wb::FieldCrop::Pasture ? 14 : 0;
            r = c[0] - dk; g = c[1] - dk; b = c[2] - dk;
            const int ex[4] = {px == 0, px == S - 1, py == 0, py == S - 1};
            for (int e = 0; e < 4; ++e) {
              if (!ex[e]) continue;
              switch (ti.field.edge[e]) {
                case wb::FieldEdge::Hedge: r = 40; g = 82; b = 36; break;
                case wb::FieldEdge::Fence: r = 120; g = 96; b = 70; break;
                case wb::FieldEdge::Wall: r = 160; g = 156; b = 146; break;
                case wb::FieldEdge::Gate: r = 240; g = 240; b = 230; break;
                default: break;
              }
            }
          }
          if (ti.kind == wb::TileKind::River) {
            // the water strip: the middle half of the tile, joined through the linked edges
            const wb::present::RiverView rv = wb::present::river_view(sim, {tx, ty});
            const bool mid = px >= S / 4 && px < S - S / 4 && py >= S / 4 && py < S - S / 4;
            const bool wl = px < S / 4 && py >= S / 4 && py < S - S / 4 && (rv.links & 1);
            const bool el = px >= S - S / 4 && py >= S / 4 && py < S - S / 4 && (rv.links & 2);
            const bool sl = py < S / 4 && px >= S / 4 && px < S - S / 4 && (rv.links & 4);
            const bool nl = py >= S - S / 4 && px >= S / 4 && px < S - S / 4 && (rv.links & 8);
            if (mid || wl || el || sl || nl) {
              r = 60; g = 120; b = 190;
              if (rv.rapid && ((px + py) & 1)) { r = 215; g = 230; b = 240; }
            } else {
              r = 150; g = 160; b = 96;  // the bank
            }
          }
          if (ti.kind == wb::TileKind::Station) { r = 200; g = 196; b = 186; }
          if (ti.kind == wb::TileKind::Depot) { r = 150; g = 90; b = 60; }
          if ((px == 0 || py == 0) && ti.kind != wb::TileKind::Water) { r = r * 9 / 10; g = g * 9 / 10; b = b * 9 / 10; }
          put(tx * S + px, ty * S + py, r < 0 ? 0 : r > 255 ? 255 : r, g < 0 ? 0 : g > 255 ? 255 : g, b < 0 ? 0 : b > 255 ? 255 : b);
        }
    }
  for (int ty = 0; ty < h; ++ty)
    for (int tx = 0; tx < w; ++tx)
      for (const wb::present::Part& p : wb::present::track_parts(sim, {tx, ty})) {
        if (p.kind == wb::present::PartKind::Buffer) {
          put(int(p.x * S), int(p.y * S), 200, 40, 40);
          continue;
        }
        const float a = p.yaw_deg / 57.2957795f;
        line(p.x, p.y, p.x + std::cos(a) * p.length, p.y + std::sin(a) * p.length, 30, 30, 30);
      }
  // world: roads, houses, town names' places
  for (int ty = 0; ty < h; ++ty)
    for (int tx = 0; tx < w; ++tx) {
      const wb::present::RoadView rv = wb::present::road_view(sim, {tx, ty});
      if (rv.valid) {
        const int cr = rv.town ? 120 : 170, cg = rv.town ? 112 : 150, cb = rv.town ? 104 : 110;
        for (int e = 0; e < 4; ++e) {
          if (!(rv.links & (1 << e))) continue;
          const float ex = e == 0 ? 0.0f : e == 1 ? 1.0f : 0.5f, ey = e == 2 ? 0.0f : e == 3 ? 1.0f : 0.5f;
          for (int k = -1; k <= 0; ++k) {
            const float o = float(k) / S;
            line(tx + 0.5f + (e >= 2 ? o : 0), ty + 0.5f + (e < 2 ? o : 0), tx + ex + (e >= 2 ? o : 0),
                 ty + ey + (e < 2 ? o : 0), cr, cg, cb);
          }
        }
        if (rv.crossing) put(tx * S + S / 2, ty * S + S / 2, 250, 250, 250);
      }
      const wb::present::HouseView hv = wb::present::house_view(sim, {tx, ty});
      if (hv.valid) {
        int r = 168, g = 84, b = 62;  // a tiled roof
        switch (hv.kind) {
          case wb::HouseKind::Cottage: r = 176; g = 128; b = 84; break;
          case wb::HouseKind::Terrace: r = 150; g = 70; b = 58; break;
          case wb::HouseKind::Shop: r = 120; g = 90; b = 110; break;
          case wb::HouseKind::Inn: r = 190; g = 150; b = 60; break;
          case wb::HouseKind::Farmhouse: r = 140; g = 110; b = 70; break;
          case wb::HouseKind::Church: r = 70; g = 70; b = 82; break;
          case wb::HouseKind::TownHall: r = 90; g = 60; b = 140; break;
          case wb::HouseKind::Square: r = 205; g = 200; b = 190; break;
        }
        r += (hv.variant % 5) * 6 - 12;
        g += (hv.variant % 3) * 6 - 6;
        // the building stands back from its road: a block in the half away from the facing edge, a garden in front
        const int f = int(hv.facing);
        for (int py = 1; py < S - 1; ++py)
          for (int px = 1; px < S - 1; ++px) {
            const bool front = (f == 0 && px < 2) || (f == 1 && px >= S - 2) || (f == 2 && py < 2) || (f == 3 && py >= S - 2);
            if (hv.kind != wb::HouseKind::Square && front) continue;
            put(tx * S + px, ty * S + py, r, g, b);
          }
        // the door side: a dark dot on the front
        const int dx = f == 0 ? 2 : f == 1 ? S - 3 : S / 2, dy = f == 2 ? 2 : f == 3 ? S - 3 : S / 2;
        if (hv.kind != wb::HouseKind::Square) put(tx * S + dx, ty * S + dy, 40, 30, 30);
      }
    }
  for (const wb::present::TownView& tv : wb::present::town_views(sim))
    for (int k = -3; k <= 3; ++k) {
      put(int(tv.label_x * S) + k, int(tv.label_y * S), 255, 255, 255);
      put(int(tv.label_x * S), int(tv.label_y * S) + k, 255, 255, 255);
    }
  for (const wb::Bridge& b : sim.bridges()) {
    line(b.a.x + 0.5f, b.a.y + 0.5f, b.b.x + 0.5f, b.b.y + 0.5f, 120, 70, 30);
  }
  for (const wb::Tunnel& t : sim.tunnels())
    for (wb::TileXY m : {t.a, t.b})
      for (int py = 2; py < S - 2; ++py)
        for (int px = 2; px < S - 2; ++px) put(m.x * S + px, m.y * S + py, 10, 10, 10);
  for (const wb::present::TrainView& tv : wb::present::train_views(sim))
    for (const wb::present::VehiclePose& v : tv.vehicles)
      for (int dy = -1; dy <= 1; ++dy)
        for (int dx = -1; dx <= 1; ++dx)
          put(int(v.x * S) + dx, int(v.y * S) + dy, v.kind == wb::present::VehicleKind::TankEngine ? 220 : 240,
              v.kind == wb::present::VehicleKind::TankEngine ? 30 : 200, 30);
  std::error_code ec;
  if (std::filesystem::path(path).has_parent_path()) std::filesystem::create_directories(std::filesystem::path(path).parent_path(), ec);
  std::ofstream f(path, std::ios::binary);
  f << "P6\n" << W << " " << H << "\n255\n";
  f.write(reinterpret_cast<const char*>(img.data()), std::streamsize(img.size()));
  std::printf("ppm %s (%dx%d)\n", path.c_str(), W, H);
}

// world: places on this map for the scripted player and the world scenario.
void world_sites(const wb::Sim& sim) {
  const int w = sim.width(), h = sim.height();
  int found_bridge = 0, found_cross = 0, found_house = 0, found_river = 0, found_station = 0;
  for (int y = 1; y < h - 1; ++y)
    for (int x = 1; x < w - 1; ++x) {
      const wb::TileXY t{x, y};
      const wb::TileInfo ti = sim.tile(t);
      if (found_river < 2 && ti.kind == wb::TileKind::River) {
        std::printf("river tile %d %d (out %d%s)\n", x, y, int(ti.river.out), ti.river.rapid ? ", a rapid" : "");
        ++found_river;
      }
      if (found_house < 2 && ti.kind == wb::TileKind::House) {
        std::printf("house tile %d %d (town %u)\n", x, y, ti.house.town);
        ++found_house;
      }
      if (found_cross < 3 && ti.kind == wb::TileKind::Road) {
        for (wb::Piece p : {wb::Piece::WE, wb::Piece::SN}) {
          const wb::Outcome o = sim.test(wb::BuildTrack{t, p, t});
          if (o.ok && !o.crossings_added.empty()) {
            std::printf("crossing %d %d %s\n", x, y, p == wb::Piece::WE ? "WE" : "SN");
            ++found_cross;
          }
        }
      }
      if (found_bridge < 2 && ti.kind == wb::TileKind::River) {
        for (int axis = 0; axis < 2 && found_bridge < 2; ++axis)
          for (int a = 1; a <= 3 && found_bridge < 2; ++a)
            for (int b = 1; b <= 3; ++b) {
              const wb::TileXY ta = axis == 0 ? wb::TileXY{x - a, y} : wb::TileXY{x, y - a};
              const wb::TileXY tb = axis == 0 ? wb::TileXY{x + b, y} : wb::TileXY{x, y + b};
              if (!sim.in_map(ta) || !sim.in_map(tb)) continue;
              const wb::Outcome o = sim.test(wb::BuildBridge{ta, tb});
              if (o.ok) {
                std::printf("river bridge %d %d %d %d\n", ta.x, ta.y, tb.x, tb.y);
                ++found_bridge;
                break;
              }
            }
      }
    }
  for (const wb::Town& tw : sim.towns()) {
    if (found_station >= 2) break;
    for (int r = 3; r <= 10 && found_station < 2; ++r)
      for (int k = -r; k <= r && found_station < 2; ++k)
        for (int axis = 0; axis < 2; ++axis) {
          const wb::TileXY a{tw.centre.x + k, tw.centre.y + r};
          const wb::TileXY b = axis == 0 ? wb::TileXY{a.x + 3, a.y} : wb::TileXY{a.x, a.y + 3};
          const wb::Outcome o = sim.test(wb::BuildStation{a, b, axis == 0 ? wb::Axis::X : wb::Axis::Y});
          if (o.ok && !o.stations_added.empty()) {
            std::printf("town station %d %d %d %d %s \"%s\"\n", a.x, a.y, b.x, b.y, axis == 0 ? "WE" : "SN",
                        o.stations_added[0].name.c_str());
            ++found_station;
            break;
          }
        }
  }
}

bool parse_kind(const std::string& s, wb::VehicleKind& k) {
  if (s == "tank") k = wb::VehicleKind::TankEngine;
  else if (s == "tender") k = wb::VehicleKind::TenderEngine;
  else if (s == "coach") k = wb::VehicleKind::Coach;
  else if (s == "open") k = wb::VehicleKind::OpenWagon;
  else if (s == "van") k = wb::VehicleKind::CoveredVan;
  else if (s == "log") k = wb::VehicleKind::LogWagon;  // 2a
  else if (s == "coal") k = wb::VehicleKind::CoalWagon;  // 2b
  else if (s == "ore") k = wb::VehicleKind::OreWagon;
  else if (s == "flat") k = wb::VehicleKind::FlatWagon;
  else if (s == "goods") k = wb::VehicleKind::GoodsEngine;
  else if (s == "clay") k = wb::VehicleKind::ClayWagon;  // 3
  else if (s == "express") k = wb::VehicleKind::ExpressEngine;
  else if (s == "heavy") k = wb::VehicleKind::HeavyEngine;
  else if (s == "wagtail") k = wb::VehicleKind::Wagtail;  // 4a
  else if (s == "swift") k = wb::VehicleKind::Swift;
  else if (s == "godwit") k = wb::VehicleKind::Godwit;
  else if (s == "tank_wagon" || s == "oilwagon" || s == "oil") k = wb::VehicleKind::TankWagon;
  else if (s == "hopper") k = wb::VehicleKind::CementHopper;
  else if (s == "expresstender") k = wb::VehicleKind::ExpressTender;
  else if (s == "heavytender") k = wb::VehicleKind::HeavyTender;
  else return false;
  return true;
}

bool parse_edge(const std::string& s, wb::Edge& e) {
  if (s == "W") e = wb::Edge::W;
  else if (s == "E") e = wb::Edge::E;
  else if (s == "S") e = wb::Edge::S;
  else if (s == "N") e = wb::Edge::N;
  else return false;
  return true;
}

void print_outcome(const char* what, const wb::Outcome& o) {
  std::printf("%-10s %s", what, o.ok ? "ok" : "refused");
  if (o.reason != wb::Reason::None) std::printf(" [%s] %s", wb::reason_key(o.reason), o.text());
  std::printf(" | price %lld", (long long)o.price.total());
  if (!o.pieces_added.empty()) std::printf(" +%zu pieces", o.pieces_added.size());
  if (!o.pieces_removed.empty()) std::printf(" -%zu pieces", o.pieces_removed.size());
  if (!o.pieces_refused.empty()) std::printf(" %zu not built", o.pieces_refused.size());
  if (!o.points_moved.empty()) std::printf(" %zu points moved", o.points_moved.size());
  if (!o.trees_cleared.empty()) std::printf(" %zu tiles of trees", o.trees_cleared.size());
  if (!o.bridges_added.empty()) std::printf(" bridge %u deck %d", o.bridges_added[0].id, o.bridges_added[0].deck);
  if (!o.tunnels_added.empty())
    std::printf(" tunnel %u (%d,%d)-(%d,%d) level %d", o.tunnels_added[0].id, o.tunnels_added[0].a.x, o.tunnels_added[0].a.y,
                o.tunnels_added[0].b.x, o.tunnels_added[0].b.y, o.tunnels_added[0].level);
  if (!o.trains_added.empty()) std::printf(" train %u", o.trains_added[0]);
  if (!o.platforms_added.empty()) std::printf(" +%zu platforms", o.platforms_added.size());
  if (!o.platforms_removed.empty()) std::printf(" -%zu platforms", o.platforms_removed.size());
  if (!o.stations_added.empty()) std::printf(" new station %u \"%s\"", o.stations_added[0].id, o.stations_added[0].name.c_str());
  if (!o.stations_removed.empty()) std::printf(" station %u gone", o.stations_removed[0].id);
  if (o.station) std::printf(" station %u", o.station);
  if (!o.depots_added.empty()) std::printf(" depot %u", o.depots_added[0].id);
  if (o.train) std::printf(" (train %u)", o.train);
  if (!o.crossings_added.empty()) std::printf(" +%zu level crossing", o.crossings_added.size());
  if (!o.crossings_removed.empty()) std::printf(" -%zu level crossing", o.crossings_removed.size());
  if (!o.rocks_cleared.empty()) std::printf(" %zu tiles of rocks", o.rocks_cleared.size());
  if (!o.fields_cleared.empty()) std::printf(" %zu tiles of field", o.fields_cleared.size());
  if (!o.tiles_refused.empty()) std::printf(" %zu tiles refused, first (%d,%d)", o.tiles_refused.size(), o.tiles_refused[0].x, o.tiles_refused[0].y);
  // 2a: goods
  for (const wb::GoodAmount& a : o.cost) std::printf(" | costs %lld %s", (long long)a.amount, wb::good_key(a.good));
  for (const wb::GoodShort& m : o.missing)
    std::printf(" | needs %lld %s, you have %lld", (long long)m.need, wb::good_key(m.good), (long long)m.have);
  if (o.locked_by) std::printf(" | locked by node %u", o.locked_by);
  if (!o.works_added.empty()) std::printf(" works %u (%d,%d) %dx%d", o.works_added[0].id, o.works_added[0].tile.x, o.works_added[0].tile.y, o.works_added[0].w, o.works_added[0].h);
  if (!o.works_removed.empty()) std::printf(" works %u gone", o.works_removed[0].id);
  std::printf("\n");
}

}  // namespace

void describe_map(const wb::Sim& sim, unsigned long long seed, long long make_ms) {
  int water = 0, trees = 0, top = 0, river = 0, rocks = 0, roads = 0, houses = 0, springs = 0, rapids = 0, fields = 0;
  for (int y = 0; y < sim.height(); ++y)
    for (int x = 0; x < sim.width(); ++x) {
      const wb::TileInfo ti = sim.tile({x, y});
      water += ti.kind == wb::TileKind::Water;
      trees += ti.trees > 0;
      top = std::max(top, int(sim.shape({x, y}).base));
      river += ti.river.river;
      springs += ti.river.spring;
      rapids += ti.river.rapid;
      rocks += ti.rocks > 0;
      roads += ti.road.sides != 0;
      houses += ti.house.house;
      fields += ti.field.field;
    }
  std::printf("map seed %llu %dx%d: water %d%%, tiles with trees %d%%, highest level %d, hash %016llx\n", seed,
              sim.width(), sim.height(), water * 100 / (sim.width() * sim.height()),
              trees * 100 / (sim.width() * sim.height()), top, (unsigned long long)sim.state_hash());
  const wb::MapOptions& o = sim.map_options();
  if (o.towns || o.rivers)
    std::printf("world: %d rivers (%d river tiles, %d rapids), %d rock tiles, %zu towns, %d road tiles, %d houses; "
                "made in %lld ms\n",
                springs, river, rapids, rocks, sim.towns().size(), roads, houses, make_ms);
  if (o.fields) std::printf("fields: %d field tiles\n", fields);
}

// n5-sharp: how smoothly the drawn trains move. Loads a save, steps it as the game does at FPS frames a second and
// SPEED (the tick debt, alpha = the debt in ticks), and measures every vehicle's drawn middle frame by frame: its step
// along the way should change only slowly (acceleration), and a vehicle's distance to the one ahead only on curves.
//   wb_headless --smooth SAVE FRAMES SPEED [FPS]
static int smooth_run(const std::string& file, int frames, int speed, double fps) {
  std::ifstream in(file, std::ios::binary);
  std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  wb::Sim sim;
  if (bytes.empty() || !sim.load(bytes)) {
    std::fprintf(stderr, "cannot load %s\n", file.c_str());
    return 2;
  }
  std::printf("smooth: %s, %d frames at %.0f fps, speed %d, tick %llu\n", file.c_str(), frames, fps, speed,
              (unsigned long long)sim.state().tick);
  struct P { float x, y, z, yaw; };
  std::map<uint32_t, std::vector<std::vector<P>>> pos;  // train -> frame -> vehicle
  std::vector<int> steps_at;
  std::vector<float> alpha_at;
  double debt = 0;
  for (int f = 0; f < frames; ++f) {
    debt += (1.0 / fps) * speed;
    int n = 0;
    while (debt >= 1.0 / 30.0 && n < 16) { sim.step(); debt -= 1.0 / 30.0; ++n; }
    const float alpha = float(std::clamp(debt * 30.0, 0.0, 1.0));
    steps_at.push_back(n);
    alpha_at.push_back(alpha);
    for (const wb::present::TrainView& v : wb::present::train_views(sim, alpha)) {
      auto& fr = pos[v.id];
      fr.resize(size_t(frames));
      for (const auto& vp : v.vehicles) fr[size_t(f)].push_back({vp.x, vp.y, vp.z, vp.yaw_deg});
    }
  }
  const double cm = 1600.0;  // a tile in cm
  for (auto& [id, fr] : pos) {
    size_t nv = 0;
    for (auto& a : fr) nv = std::max(nv, a.size());
    std::printf("train %u: %zu vehicles\n", id, nv);
    std::printf("  the engine every second:");
    for (int f = 0; f < frames; f += int(fps))
      if (!fr[size_t(f)].empty()) std::printf(" %d:%.2f,%.2f,%.1f", f / int(fps), fr[size_t(f)][0].x, fr[size_t(f)][0].y, fr[size_t(f)][0].z);
    std::printf("\n");
    for (size_t j = 0; j < nv; ++j) {
      // the step a frame and its change; the gap to the vehicle ahead and its change
      double sum_step = 0, max_jerk = 0, max_gapd = 0, max_lat = 0;
      int n_step = 0, n_jerk = 0, worst_f = -1, worst_g = -1;
      std::vector<double> jerks;
      for (int f = 2; f < frames; ++f) {
        const auto &a = fr[size_t(f - 2)], &b = fr[size_t(f - 1)], &c = fr[size_t(f)];
        if (a.size() <= j || b.size() <= j || c.size() <= j) continue;
        const double s1 = std::hypot(b[j].x - a[j].x, b[j].y - a[j].y), s2 = std::hypot(c[j].x - b[j].x, c[j].y - b[j].y);
        // the second difference (a straight run at a steady speed: 0)
        const double ddx = c[j].x - 2 * b[j].x + a[j].x, ddy = c[j].y - 2 * b[j].y + a[j].y, ddz = c[j].z - 2 * b[j].z + a[j].z;
        const double dd = std::sqrt(ddx * ddx + ddy * ddy + ddz * ddz * (5.0 / 16.0) * (5.0 / 16.0)) * cm;
        sum_step += s2 * cm;
        ++n_step;
        jerks.push_back(dd);
        (void)s1;
        if (dd > max_jerk) { max_jerk = dd; worst_f = f; }
        if (j > 0) {
          const double g1 = std::hypot(b[j].x - b[j - 1].x, b[j].y - b[j - 1].y), g2 = std::hypot(c[j].x - c[j - 1].x, c[j].y - c[j - 1].y);
          const double gd = std::fabs(g2 - g1) * cm;
          if (gd > max_gapd) { max_gapd = gd; worst_g = f; }
        }
        // sideways: the step's turn against the last step
        const double cr = std::fabs((b[j].x - a[j].x) * (c[j].y - b[j].y) - (b[j].y - a[j].y) * (c[j].x - b[j].x)) * cm * cm;
        if (s1 > 0 && s2 > 0) max_lat = std::max(max_lat, cr / (s1 * cm));
      }
      std::sort(jerks.begin(), jerks.end());
      const double p99 = jerks.empty() ? 0 : jerks[size_t(double(jerks.size() - 1) * 0.99)];
      const double p50 = jerks.empty() ? 0 : jerks[jerks.size() / 2];
      for (double d : jerks) n_jerk += d > 1.0 ? 1 : 0;
      std::printf("  v%zu: step %.2f cm/frame, 2nd diff cm: median %.3f p99 %.3f max %.3f (frame %d, ticks %d, alpha %.2f); "
                  "frames over 1 cm %d; gap change max %.3f cm (frame %d); sideways max %.3f cm\n",
                  j, n_step ? sum_step / n_step : 0, p50, p99, max_jerk, worst_f, worst_f >= 0 ? steps_at[size_t(worst_f)] : 0,
                  worst_f >= 0 ? alpha_at[size_t(worst_f)] : 0.f, n_jerk, max_gapd, worst_g, max_lat);
    }
    // the worst frames of the whole train, with where it is
    std::printf("  frames with any vehicle's level (xy) 2nd diff over 0.5 cm:");
    int shown = 0;
    for (int f = 2; f < frames && shown < 40; ++f) {
      double m = 0; size_t mj = 0;
      for (size_t j = 0; j < nv; ++j) {
        const auto &a = fr[size_t(f - 2)], &b = fr[size_t(f - 1)], &c = fr[size_t(f)];
        if (a.size() <= j || b.size() <= j || c.size() <= j) continue;
        const double dd = std::hypot(c[j].x - 2 * b[j].x + a[j].x, c[j].y - 2 * b[j].y + a[j].y) * cm;
        if (dd > m) { m = dd; mj = j; }
      }
      if (m > 0.5) { std::printf(" %d(v%zu %.1f @%.2f,%.2f)", f, mj, m, fr[size_t(f)][mj].x, fr[size_t(f)][mj].y); ++shown; }
    }
    std::printf("\n");
  }
  return 0;
}

int main(int argc, char** argv) {
  std::setvbuf(stdout, nullptr, _IONBF, 0);  // nothing lost when a run crashes
  unsigned long long seed = 1;
  int w = 128, h = 128, ticks = 0;
  std::string script, ppm;
  bool text = false;
  wb::MapOptions opts;
  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i];
    auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : ""; };
    if (a == "--smooth") {  // n5-sharp
      const std::string f = next();
      const int fr = std::atoi(next().c_str()), sp = std::atoi(next().c_str());
      const double fps = i + 1 < argc ? std::atof(argv[i + 1]) : 60.0;
      return smooth_run(f, fr, sp, fps > 0 ? fps : 60.0);
    }
    if (a == "--seed") seed = std::strtoull(next().c_str(), nullptr, 10);
    else if (a == "--size") w = h = std::atoi(next().c_str());
    else if (a == "--w") w = std::atoi(next().c_str());
    else if (a == "--h") h = std::atoi(next().c_str());
    else if (a == "--script") script = next();
    else if (a == "--ppm") ppm = next();
    else if (a == "--ticks") ticks = std::atoi(next().c_str());
    else if (a == "--text") text = true;
    else if (a == "--towns") opts.towns = std::atoi(next().c_str()) != 0;
    else if (a == "--rivers") opts.rivers = std::atoi(next().c_str()) != 0;
    else if (a == "--fields") opts.fields = std::atoi(next().c_str()) != 0;
    else if (a == "--camps") opts.camps = std::atoi(next().c_str()) != 0;  // 2a
    else if (a == "--mines") opts.mines = std::atoi(next().c_str()) != 0;  // 2b: the first age
    else if (a == "--works") opts.works = std::atoi(next().c_str()) != 0;  // 3b: works on the map
    else if (a == "--demand") opts.demand = std::atoi(next().c_str()) != 0;  // 3d: towns ask
    else {
      std::fprintf(stderr, "unknown argument %s\n", a.c_str());
      return 2;
    }
  }
  wb::Sim sim;
  const auto t_make = std::chrono::steady_clock::now();
  sim.new_game(seed, w, h, opts);
  const long long make_ms =
      (long long)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t_make).count();
  describe_map(sim, seed, make_ms);
  int failed = 0;
  if (!script.empty()) {
    // 3: `include <path>` (relative to the including script) pastes another script's lines in place
    std::string script_text;
    std::function<bool(const std::filesystem::path&, int)> read_script = [&](const std::filesystem::path& p, int depth) {
      std::ifstream f(p);
      if (!f || depth > 4) return false;
      std::string l;
      while (std::getline(f, l)) {
        std::istringstream ls(l);
        std::string w, inc;
        if (ls >> w && w == "include" && ls >> inc) {
          if (!read_script(p.parent_path() / inc, depth + 1)) {
            std::fprintf(stderr, "cannot read %s\n", (p.parent_path() / inc).string().c_str());
            return false;
          }
          continue;
        }
        script_text += l;
        script_text += '\n';
      }
      return true;
    };
    if (!read_script(script, 0)) {
      std::fprintf(stderr, "cannot read %s\n", script.c_str());
      return 2;
    }
    std::istringstream in(script_text);
    std::string ln;
    wb::Outcome last;
    struct WatchStats {
      int32_t max_wait = 0;
      uint32_t max_wait_train = 0;
      uint64_t max_wait_tick = 0;
      wb::TileXY max_wait_tile;
      uint32_t deadlocks = 0, crashes = 0, lost = 0, least_stops = 0;
    } watch;
    int lineno = 0;
    uint64_t mark_tick = 0;  // 2a: `mark` and `clock`
    // 3: when the player last built or bought something (a change in the count of stations, depots, works, bridges,
    // tunnels, trains, vehicles or track pieces after a script line): `expect idle <minutes>`
    std::vector<uint64_t> built_ticks;
    uint64_t built_sig = 0;
    auto build_sig = [&]() {
      uint64_t pieces = 0;
      for (int y = 0; y < sim.height(); ++y)
        for (int x = 0; x < sim.width(); ++x) pieces += uint64_t(std::popcount(unsigned(sim.tile({x, y}).pieces)));
      uint64_t veh = 0;
      for (const wb::TrainInfo& ti : sim.trains()) veh += ti.vehicles.size();
      return pieces * 1000003ull + veh * 10007ull + sim.stations().size() * 101ull + sim.depots().size() * 13ull +
             wb::works(sim).size() * 7ull + sim.bridges().size() * 3ull + sim.trains().size();
    };
    // 4a: a train's trouble as the game tells it (rule 21, FWbTrainTrouble): no route; goods aboard (or that it loads)
    // that no other station of its orders takes, while a works that takes them may be placed now; nothing to carry.
    // Returns "" when it has none.
    // strict: coal counts as taken only where a works or a town uses it (the game builds before s4a-core-d, whose
    // stations did not list coal as taken everywhere; the saves for the game are written to that stricter rule)
    auto trouble_in = [&](const wb::Sim& sm, const wb::TrainInfo& ti, bool strict = false) -> std::string {
      if (ti.vehicles.empty() || !wb::is_engine(ti.vehicles[0])) return "";
      std::vector<uint32_t> st;
      for (const wb::Order& o : sm.orders(ti.id))
        if (o.kind == wb::OrderKind::Station && o.target && std::find(st.begin(), st.end(), o.target) == st.end())
          st.push_back(o.target);
      if (st.size() < 2) return "no route";
      if (ti.lost) return "lost: no track leads to its next station";  // s4a-core-f
      const std::vector<wb::WorksKind> placeable = wb::placeable_works(sm);
      auto placeable_takes = [&](wb::Good g) {
        for (wb::WorksKind k : placeable)
          for (const wb::GoodAmount& a : wb::works_kind_info(k).takes)
            if (a.good == g) return true;
        return false;
      };
      auto town_of = [&](uint32_t s) { return wb::station_people(sm, s).town; };
      auto taker = [&](wb::Good g, uint32_t from) {
        for (uint32_t s : st) {
          if (s == from) continue;
          const wb::StationGoods sg = wb::station_goods(sm, s);
          if (std::find(sg.takes.begin(), sg.takes.end(), g) == sg.takes.end()) continue;
          // s4a-core-f: coal set down at a plain station is fuel for the stock (rule 18, `takes` of s4a-core-d): no
          // stricter reading here (the s4a-core-d cleaner sold the first age's coal line for it)
          (void)strict;
          if (g == wb::Good::Passengers && from && town_of(from) && town_of(from) == town_of(s)) continue;
          return true;
        }
        return false;
      };
      std::vector<wb::Good> carries;
      for (wb::VehicleKind k : ti.vehicles) {
        wb::Good g;
        int32_t cap = 0;
        if (wb::vehicle_carries(sm, k, g, cap) && cap > 0 && std::find(carries.begin(), carries.end(), g) == carries.end())
          carries.push_back(g);
      }
      int64_t aboard = 0;
      for (const wb::VehicleLoad& v : wb::train_cargo(sm, ti.id).vehicles) {
        if (!v.carries || v.amount <= 0) continue;
        aboard += v.amount;
        if (!taker(v.good, v.from) && placeable_takes(v.good))
          return std::string("nowhere to unload ") + wb::good_key(v.good) + " (aboard, from station " + std::to_string(v.from) + ")";
      }
      for (uint32_t s : st)
        for (wb::Good g : wb::station_goods(sm, s).gives)
          if (std::find(carries.begin(), carries.end(), g) != carries.end() && !taker(g, s) && !taker(g, 0) &&
              placeable_takes(g))
            return std::string("nowhere to unload ") + wb::good_key(g) + " (given at station " + std::to_string(s) + ")";
      if (!aboard) {
        bool fits = false, gives = false;
        for (uint32_t s : st)
          for (wb::Good g : wb::station_goods(sm, s).gives) {
            gives = true;
            fits = fits || std::find(carries.begin(), carries.end(), g) != carries.end();
          }
        if (gives && !fits) return "nothing to load";
      }
      return "";
    };
    auto trouble_of = [&](const wb::TrainInfo& ti) { return trouble_in(sim, ti); };
    // 4a (s4a-core-f): the save cleaner cures a train in trouble as a player would. A train that carries coal is never
    // sold (it feeds the engines). One with nowhere to unload is sent to a station that takes what it carries, the
    // nearest first (tried on a copy: two game minutes on it must not be lost or in trouble); only failing that, sold.
    auto cure_one = [&](wb::Sim& sm, const wb::TrainInfo& ti, const char* who) {
      const std::string tr = trouble_in(sm, ti, true);
      if (tr.empty()) return;
      std::vector<wb::Good> carries;
      for (wb::VehicleKind k : ti.vehicles) {
        wb::Good g;
        int32_t cap = 0;
        if (wb::vehicle_carries(sm, k, g, cap) && cap > 0 && std::find(carries.begin(), carries.end(), g) == carries.end())
          carries.push_back(g);
      }
      if (std::find(carries.begin(), carries.end(), wb::Good::Coal) != carries.end()) {
        std::printf("%s: train %u kept at tick %llu: it carries coal, the fuel (%s)\n", who, ti.id,
                    (unsigned long long)sm.tick(), tr.c_str());
        return;
      }
      const std::vector<wb::Order> ords = sm.orders(ti.id);
      int bad = -1;  // the station order whose station gives nothing it carries (the end it cannot unload at)
      std::vector<uint32_t> in_orders;
      for (size_t i = 0; i < ords.size(); ++i) {
        if (ords[i].kind != wb::OrderKind::Station || !ords[i].target) continue;
        in_orders.push_back(ords[i].target);
        bool gives = false;
        for (wb::Good g : wb::station_goods(sm, ords[i].target).gives)
          gives = gives || std::find(carries.begin(), carries.end(), g) != carries.end();
        if (!gives) bad = int(i);
      }
      if (bad >= 0) {
        std::vector<std::pair<int, uint32_t>> cands;
        for (const wb::Station& st : sm.stations()) {
          if (std::find(in_orders.begin(), in_orders.end(), st.id) != in_orders.end()) continue;
          const wb::StationGoods sg = wb::station_goods(sm, st.id);
          bool takes = false;
          for (wb::Good g : carries)
            takes = takes || (g != wb::Good::Passengers && std::find(sg.takes.begin(), sg.takes.end(), g) != sg.takes.end());
          if (!takes) continue;
          const auto it = sm.state().station_tiles.find(st.id);
          if (it == sm.state().station_tiles.end() || it->second.empty()) continue;
          const wb::TileXY t = sm.state().txy(it->second.front());
          cands.push_back({std::max(std::abs(t.x - ti.head_tile.x), std::abs(t.y - ti.head_tile.y)), st.id});
        }
        std::sort(cands.begin(), cands.end());
        if (cands.size() > 6) cands.resize(6);
        for (const auto& [d, cand] : cands) {
          (void)d;
          wb::Sim cp;
          if (!cp.load(sm.save())) break;
          if (!cp.exec(wb::AddOrder{ti.id, bad, wb::OrderKind::Station, cand}).ok) continue;
          if (!cp.exec(wb::RemoveOrder{ti.id, bad + 1}).ok) continue;
          for (int k = 0; k < 3600; ++k) cp.step();
          bool good = false;
          for (const wb::TrainInfo& t2 : cp.trains())
            if (t2.id == ti.id) good = !t2.lost && trouble_in(cp, t2, true).empty();
          if (!good) continue;
          sm.exec(wb::AddOrder{ti.id, bad, wb::OrderKind::Station, cand});
          sm.exec(wb::RemoveOrder{ti.id, bad + 1});
          std::printf("%s: train %u sent to station %u at tick %llu instead of %u (%s)\n", who, ti.id, cand,
                      (unsigned long long)sm.tick(), ords[size_t(bad)].target, tr.c_str());
          return;
        }
      }
      std::printf("%s: train %u sold at tick %llu (%s)\n", who, ti.id, (unsigned long long)sm.tick(), tr.c_str());
      sm.exec(wb::RemoveTrain{ti.id});
    };
    // 4a (s4a-core-f): a ready save or the fixture, played on with no input: through its gate when it stands before one
    // (`gate`), then thirty game minutes. No fuel runs dry, no train crawls, no good in play that the stock holds runs
    // out (ends the thirty minutes at nothing). Prints the numbers (start, lowest, end); returns the failures.
    auto play_check = [&](const std::vector<uint8_t>& bytes, uint32_t gate) -> int {
      wb::Sim c;
      if (!c.load(bytes)) {
        std::printf("playcheck: the save does not load\n");
        return 1;
      }
      const unsigned long long t0 = c.tick();
      std::vector<int64_t> start(size_t(wb::kGoodCount), -1), lo(size_t(wb::kGoodCount), -1), end(size_t(wb::kGoodCount), -1);
      int fails = 0, crawl_max = 0;
      bool coal_out = false, diesel_out = false;
      unsigned long long gate_tick = 0;
      auto sample = [&]() {
        for (const wb::StripChip& ch : wb::stock_strip(c)) {
          if (ch.locked_by) continue;
          const size_t g = size_t(ch.good);
          if (start[g] < 0) start[g] = lo[g] = ch.amount;
          lo[g] = std::min(lo[g], int64_t(ch.amount));
          end[g] = ch.amount;
        }
        const wb::FuelView fc = wb::fuel(c);
        coal_out = coal_out || fc.out;
        int crawling = fc.crawling;
        if (wb::age_number(c) >= 3) {
          const wb::FuelView fd = wb::fuel(c, wb::Fuel::Diesel);
          diesel_out = diesel_out || fd.out;
          crawling += fd.crawling;
        }
        crawl_max = std::max(crawl_max, crawling);
      };
      sample();
      if (gate) {
        for (int k = 0; k < 30 * 60 * 120; ++k) {
          wb::NodeView nv;
          if (wb::research_node(c, gate, nv) && nv.state == wb::NodeState::Open) break;
          c.step();
          if (k % 30 == 0) sample();
        }
        wb::NodeView nv;
        if (!wb::research_node(c, gate, nv) || nv.state != wb::NodeState::Open) {
          std::printf("playcheck: its gate (node %u) did not open in two game hours\n", gate);
          ++fails;
        }
        gate_tick = c.tick();
      }
      for (int k = 0; k < 30 * 60 * 30; ++k) {
        c.step();
        if (k % 30 == 0) sample();
      }
      sample();
      std::printf("playcheck: from tick %llu", t0);
      if (gate) std::printf(", its gate (node %u) at tick %llu", gate, gate_tick);
      std::printf(", 30 game minutes on to tick %llu: fuel %s, %d trains crawling at most |", (unsigned long long)c.tick(),
                  coal_out || diesel_out ? (coal_out ? "COAL RAN DRY" : "DIESEL RAN DRY") : "never dry", crawl_max);
      for (int g = 0; g < wb::kGoodCount; ++g) {
        if (start[size_t(g)] < 0) continue;
        // run out: it had some and ends with none (a dip to nothing on the way is printed: towns take timber and bricks
        // from the stock as it comes, by design)
        const bool short_ = start[size_t(g)] > 0 && end[size_t(g)] <= 0;
        std::printf(" %s %lld min %lld end %lld%s", wb::good_key(wb::Good(g)), (long long)start[size_t(g)],
                    (long long)lo[size_t(g)], (long long)end[size_t(g)], short_ ? " RAN OUT" : "");
        if (short_) ++fails;
      }
      std::printf("\n");
      if (coal_out || diesel_out) ++fails;
      if (crawl_max > 0) ++fails;
      return fails;
    };
    uint32_t line_a = 0, line_b = 0, line_depot = 0;  // 2b: the stations and depot of the last `routebuild`
    struct LineRec {
      uint32_t a = 0, b = 0, depot = 0, train = 0;
    };
    std::vector<LineRec> lines;  // every line routebuild made (`useline <n or name>` picks one again)
    std::map<std::string, int> line_names;
    bool use_paths = false;      // `paths on`: routebuild may lay a way of any shape where an L does not fit
    bool route_ok = true;        // 3: the last routebuild found and built its line (`ifnone`, `ifroute`)
    bool routed_now = false, routed_before = false;  // 3d: `ifnew`: the script line before built a line
    int cur_line = -1;
    wb::TileXY focus{-1, -1};    // where "nearest" anchors measure from (`home`, `focus x y`; else the first line's end)
    std::map<unsigned, bool> handled;  // nodes whose `on <node>` block is done
    bool soft_pending = false;         // `try`: the line's failures are forgotten at the next line
    int soft_failed = 0;
    // round 2: what the script's waits observe as the game runs: the stock at the tick each node opens, and the most
    // of each strip good ever held (`nodetimes` prints them)
    struct NodeSeen {
      uint64_t tick = 0;
      std::vector<wb::StripChip> strip;
    };
    std::map<unsigned, NodeSeen> node_seen;
    std::map<int, std::pair<long long, uint64_t>> peak;  // good -> (most held, the tick)
    uint64_t observed_rev = ~0ull, observed_stock = ~0ull;
    auto observe = [&]() {
      if (wb::stock_revision(sim) != observed_stock) {
        observed_stock = wb::stock_revision(sim);
        for (const wb::StripChip& c : wb::stock_strip(sim)) {
          auto& pk = peak[int(c.good)];
          if (c.amount > pk.first) pk = {(long long)c.amount, sim.tick()};
        }
      }
      if (wb::research_revision(sim) == observed_rev) return;
      observed_rev = wb::research_revision(sim);
      for (const wb::NodeView& n : wb::research_nodes(sim))
        if (n.state == wb::NodeState::Open && !node_seen.count(n.id)) node_seen[n.id] = {sim.tick(), wb::stock_strip(sim)};
    };
    // 3: `stopat <node>`: the moment that node opens (in any wait), the script skips to its next `resume` line (the
    // second age's model starts at the turn, not when the first age's script has finished its waits)
    struct Interrupt {};
    unsigned stop_node = 0;
    bool skipping = false;
    // 4a: `stopat2 <node>` ... `resume2`: the same one level up (age3-pace.txt stops age2-pace.txt at its gate while
    // age2-pace.txt uses stopat itself)
    unsigned stop_node2 = 0;
    bool skipping2 = false;
    // 3b: `savering <every> <keep>`: keep the last <keep> saves, one every <every> ticks; `writering <path>` writes the
    // oldest (the ready saves: a game a few minutes before a node, as M11's fixture was made)
    uint64_t ring_every = 0;
    size_t ring_keep = 0;
    unsigned ring_node = 0;  // the ring stops the moment this node opens (0: never)
    bool ring_cure = false;  // 4a: `cure`: before each save the ring keeps, every train in trouble is sold (as a player)
    std::deque<std::vector<uint8_t>> ring;
    // 3d: the pace model's ask measures (`set askwatch 1` from the mark; `asksreport` prints them). Once a game minute:
    // is there something to decide? Two or more open asks of served towns to compare, or an open ask of a served town
    // no train brings to (serve it now or not). The invitation alone is not counted.
    bool ask_watch = false;
    long long ask_minutes = 0, ask_decide = 0, ask_two = 0, ask_longest = 0, ask_run = 0, ask_run_from = 0,
              ask_longest_from = 0, ask_choices = 0, ask_picks = 0;
    std::map<uint32_t, bool> hemmed_seen;  // s3d-core-b
    auto ask_sample = [&]() {
      if (!ask_watch || sim.tick() <= mark_tick || sim.tick() % 1800 != 0) return;
      int served = 0, free_ = 0;
      for (const wb::AskView& a : wb::asks(sim)) {
        if (a.invitation) continue;
        ++served;
        if (a.trains.empty()) ++free_;
      }
      ++ask_minutes;
      // s3d-core-b: a town hemmed in or free again (TownHemmedIn, TownFreed), as the player hears of it
      for (const wb::TownGrowth& g : wb::town_growths(sim)) {
        bool& was = hemmed_seen[g.id];
        if (g.hemmed_in == was) continue;
        was = g.hemmed_in;
        std::printf("askwatch %5.1f min: town %u %s at %u houses (%s)\n", double(sim.tick() - mark_tick) / 1800.0, g.id,
                    g.hemmed_in ? "hemmed in" : "free again", g.houses,
                    g.stations.empty() ? "no station" : "served");
      }
      const bool d = served >= 2 || free_ >= 1;
      if (served >= 2) ++ask_two;
      if (d) {
        ++ask_decide;
        ask_run = 0;
      } else {
        if (!ask_run) ask_run_from = (long long)((sim.tick() - mark_tick) / 1800);
        if (++ask_run > ask_longest) ask_longest = ask_run, ask_longest_from = ask_run_from;
      }
    };
    auto tick1 = [&]() {
      sim.step();
      ask_sample();
      if (ring_every && ring_node) {
        wb::NodeView rv;
        if (wb::research_node(sim, ring_node, rv) && rv.state == wb::NodeState::Open) ring_every = 0;
      }
      // the cure keeps its own minute whatever the ring's spacing (s4a-core-g: a finer ring plays the same game)
      if (ring_every && ring_cure && sim.tick() % 1800 == 0)
        for (const wb::TrainInfo& ti : sim.trains()) cure_one(sim, ti, "savering cure");
      if (ring_every && sim.tick() % ring_every == 0) {
        ring.push_back(sim.save());
        while (ring.size() > ring_keep) ring.pop_front();
      }
      observe();
      if (stop_node2 && !skipping2) {
        wb::NodeView nv;
        if (wb::research_node(sim, stop_node2, nv) && nv.state == wb::NodeState::Open) {
          skipping2 = true;
          throw Interrupt{};
        }
      }
      if (stop_node && !skipping && !skipping2) {
        wb::NodeView nv;
        if (wb::research_node(sim, stop_node, nv) && nv.state == wb::NodeState::Open) {
          skipping = true;
          throw Interrupt{};
        }
      }
    };
    while (std::getline(in, ln)) {
      ++lineno;
      if (const size_t hp = ln.find('#'); hp != std::string::npos) ln.resize(hp);
      std::istringstream ss(ln);
      std::string op;
      if (!(ss >> op)) continue;
      if (skipping2) {
        if (op == "resume2") {
          skipping2 = skipping = false;
          stop_node2 = stop_node = 0;
          std::printf("resume2 at tick %llu\n", (unsigned long long)sim.tick());
        }
        continue;
      }
      if (op == "stopat2") {
        ss >> stop_node2;
        continue;
      }
      if (op == "resume2") {
        stop_node2 = 0;
        continue;
      }
      if (skipping) {
        if (op == "resume") {
          skipping = false;
          stop_node = 0;
          std::printf("resume at tick %llu\n", (unsigned long long)sim.tick());
        }
        continue;
      }
      if (op == "stopat") {
        ss >> stop_node;
        continue;
      }
      if (op == "resume") {  // reached without the node opening: nothing to skip
        stop_node = 0;
        continue;
      }
      routed_before = routed_now;  // 3d: `ifnew` (only the line just before counts)
      routed_now = false;
      try {
      if (soft_pending) {  // the line before was a `try`: its failure does not count
        failed = soft_failed;
        soft_pending = false;
      }
      // 2b: `on <node> <line>`: the line runs only once that node is open and its block is not done yet; `on <node>
      // done` ends the block. With `untilany` a script answers the nodes in whatever order a map opens them.
      if (op == "on") {
        unsigned n = 0;
        ss >> n;
        wb::NodeView nv;
        const bool open = wb::research_node(sim, n, nv) && nv.state == wb::NodeState::Open;
        std::string rest;
        std::getline(ss, rest);
        if (!open || handled.count(n)) continue;
        std::istringstream probe(rest);
        std::string first;
        probe >> first;
        if (first == "done") {
          handled[n] = true;
          continue;
        }
        ss.clear();
        ss.str(rest);
        if (!(ss >> op)) continue;
      }
      // `ifnocoal <line>`: only when an ironworks has a station but no train with coal wagons calls at any station
      // that reaches it. `try <line>`: the line may fail without failing the script.
      // 3b: a works of `kind` with a station that no train with coal wagons calls at (ifnocoal: ironworks;
      // ifnocoalsteel: steelworks), and the `N<kind>` anchor below
      auto coal_starved = [&](const wb::WorksView& iw) {
        if (iw.stations.empty()) return false;
        for (const wb::TrainInfo& ti : sim.trains()) {
          bool wagon = false;
          for (wb::VehicleKind vk : ti.vehicles) wagon = wagon || vk == wb::VehicleKind::CoalWagon;
          if (!wagon) continue;
          for (const wb::Order& o : sim.orders(ti.id))
            if (o.kind == wb::OrderKind::Station &&
                std::find(iw.stations.begin(), iw.stations.end(), o.target) != iw.stations.end())
              return false;
        }
        return true;
      };
      for (int pass = 0; pass < 5 && (op == "ifnocoal" || op == "try" || op == "iftrainless" || op == "iflow" ||
                                      op == "ifdraining" || op == "ifnone" || op == "ifroute" || op == "ifnocoalsteel" ||
                                      op == "ifunnamed" || op == "ifnamed" || op == "ifstock" || op == "iflack" ||
                                      op == "ifaskfree" || op == "ifnew" || op == "ifnocity");
           ++pass) {
        if (op == "ifnone" || op == "ifroute") {  // 3: only when the last routebuild found nothing / built its line
          if ((op == "ifnone") == route_ok) {
            op.clear();
            break;
          }
        } else if (op == "iflow") {  // only while the coal chip warns
          if (!wb::fuel(sim).low) {
            op.clear();
            break;
          }
        } else if (op == "ifdraining") {
          // round 3: only while the engines in steam burn more a minute than the coal trains brought a minute over
          // the last five (the player sees his coal go down), or the chip warns
          const wb::FuelView fv = wb::fuel(sim);
          if (!(fv.low || fv.burn_per_minute * 5 > fv.loaded_recent)) {
            op.clear();
            break;
          }
        } else if (op == "iftrainless") {  // only when the current line has no train (a `try linetrain` could not be paid)
          if (cur_line < 0 || (lines[size_t(cur_line)].train && sim.train(lines[size_t(cur_line)].train).id)) {
            op.clear();
            break;
          }
        } else if (op == "ifstock" || op == "iflack") {  // 4a: ifstock|iflack <good> <n> <line>: the stock has n or more|less
          std::string gk;
          long long n = 0;
          ss >> gk >> n;
          long long have = 0;
          for (int q = 0; q < wb::kGoodCount; ++q)
            if (gk == wb::good_key(wb::Good(q))) have = wb::stock(sim, wb::Good(q));
          if ((op == "ifstock") != (have >= n)) {
            op.clear();
            break;
          }
        } else if (op == "ifnew") {  // 3d: only when the script line just before built a line (routebuild)
          if (!routed_before) {
            op.clear();
            break;
          }
          routed_now = true;  // a chain of ifnew lines follows one routebuild
        } else if (op == "ifaskfree") {
          // 3d: ifaskfree <good>|any <line>: only when an open ask of that good no train brings to stands (the
          // invitation too); the model's pick among two or more is counted as a choice (asksreport)
          std::string gk;
          ss >> gk;
          int n = 0;
          for (const wb::AskView& a : wb::asks(sim))
            if (a.trains.empty() && (gk == "any" || gk == wb::good_key(a.good))) ++n;
          if (!n) {
            op.clear();
            break;
          }
          ++ask_picks;
          if (n >= 2) ++ask_choices;
        } else if (op == "ifunnamed" || op == "ifnamed") {  // 4a: if(un)named <line name> <line>: no line / a line has that name
          std::string nm;
          ss >> nm;
          if ((op == "ifunnamed") == (line_names.count(nm) != 0)) {
            op.clear();
            break;
          }
        } else if (op == "ifnocoalsteel") {
          bool dry = false;
          for (const wb::WorksView& iw : wb::works(sim))
            dry = dry || (iw.kind == wb::WorksKind::Steelworks && coal_starved(iw));
          if (!dry) {
            op.clear();
            break;
          }
        } else if (op == "ifnocity") {  // 3d: while no served town is a city (the gate's "a served city"; s3d-core-b:
          bool city = false;            // on a demand map a station serves it, else passengers come to it)
          for (const wb::TownGrowth& g : wb::town_growths(sim))
            city = city || (deed_served(sim, g) && g.houses >= uint32_t(wb::kCityHouses));
          if (city) {
            op.clear();
            break;
          }
        } else if (op == "ifnocoal") {
          bool dry = false;
          for (const wb::WorksView& iw : wb::works(sim)) {
            if (iw.kind != wb::WorksKind::Ironworks || iw.stations.empty() || iw.quiet) continue;  // 3b: fed ones only
            bool coal = false;
            for (const wb::TrainInfo& ti : sim.trains()) {
              bool wagon = false;
              for (wb::VehicleKind vk : ti.vehicles) wagon = wagon || vk == wb::VehicleKind::CoalWagon;
              if (!wagon) continue;
              for (const wb::Order& o : sim.orders(ti.id))
                coal = coal || (o.kind == wb::OrderKind::Station &&
                                std::find(iw.stations.begin(), iw.stations.end(), o.target) != iw.stations.end());
            }
            dry = dry || !coal;
          }
          if (!dry) {
            op.clear();
            break;
          }
        } else {
          soft_pending = true;
          soft_failed = failed;
        }
        if (!(ss >> op)) op.clear();
      }
      if (op.empty()) continue;
      struct NoteBuild {  // after the line: did it build or buy anything?
        std::function<void()> f;
        ~NoteBuild() { f(); }
      } note_build{[&]() {
        const uint64_t sig = build_sig();
        if (sig != built_sig) {
          built_sig = sig;
          built_ticks.push_back(sim.tick());
        }
      }};
      auto run = [&](const wb::Command& c) {
        const wb::Outcome t = sim.test(c);
        last = sim.exec(c);
        bool same_cost = t.cost.size() == last.cost.size() && t.missing.size() == last.missing.size() &&
                         t.locked_by == last.locked_by;
        for (size_t k = 0; same_cost && k < t.cost.size(); ++k) same_cost = t.cost[k] == last.cost[k];
        if (t.ok != last.ok || t.reason != last.reason || t.price.total() != last.price.total() || !same_cost)
          std::printf("line %d: TEST AND EXEC DISAGREE\n", lineno), ++failed;
        print_outcome(op.c_str(), last);
      };
      std::string ps;
      wb::Piece pc;
      if (op == "raise" || op == "lower") {
        wb::Terraform t;
        t.dir = op == "raise" ? 1 : -1;
        int x, y;
        while (ss >> x >> y) t.points.push_back({x, y});
        run(t);
      } else if (op == "track" || op == "untrack") {
        int x, y, ex, ey;
        ss >> x >> y >> ps >> ex >> ey;
        if (!parse_piece(ps, pc)) { std::printf("line %d: bad piece %s\n", lineno, ps.c_str()); ++failed; continue; }
        if (op == "track") run(wb::BuildTrack{{x, y}, pc, {ex, ey}});
        else run(wb::RemoveTrack{{x, y}, pc, {ex, ey}});
      } else if (op == "bridge") {
        int ax, ay, bx, by;
        std::string kind;
        ss >> ax >> ay >> bx >> by >> kind;  // 3: "viaduct" for a brick viaduct
        run(wb::BuildBridge{{ax, ay}, {bx, by}, kind == "viaduct" ? wb::BridgeKind::Viaduct
                                                 : kind == "concrete" ? wb::BridgeKind::Concrete : wb::BridgeKind::Girder});
      } else if (op == "writefixture") {  // 3: writefixture m11 <path>: the M11 save of core/tests/save_m11_fixture.h
        std::string which, f;
        ss >> which >> f;
        std::vector<uint8_t> b;
        auto nib = [](char c) { return uint8_t(c <= '9' ? c - '0' : c - 'a' + 10); };
        auto unhex = [&](const char* const* lines, size_t count) {
          for (size_t k = 0; k < count; ++k)
            for (size_t i = 0; lines[k][i] && lines[k][i + 1]; i += 2)
              b.push_back(uint8_t(nib(lines[k][i]) << 4 | nib(lines[k][i + 1])));
        };
        size_t want = 0;  // 3b: m14a, m14b (core/tests/save_m14_fixture.h)
        if (which == "m11") unhex(wbt::kSaveM11Hex, std::size(wbt::kSaveM11Hex)), want = wbt::kSaveM11Size;
        if (which == "m14a") unhex(wbt::kSaveM14AHex, std::size(wbt::kSaveM14AHex)), want = wbt::kSaveM14ASize;
        if (which == "m14b") unhex(wbt::kSaveM14BHex, std::size(wbt::kSaveM14BHex)), want = wbt::kSaveM14BSize;
        if (which == "age2gate") unhex(wbt::kSaveAge2GateHex, std::size(wbt::kSaveAge2GateHex)), want = wbt::kSaveAge2GateSize;
        if (which == "jam") unhex(wbt::kSaveJamHex, std::size(wbt::kSaveJamHex)), want = wbt::kSaveJamSize;  // s3d-core-c
        std::ofstream o(f, std::ios::binary);
        o.write(reinterpret_cast<const char*>(b.data()), std::streamsize(b.size()));
        o.close();
        if (!want || !o || b.size() != want) {
          std::printf("line %d: writefixture %s %s FAILED\n", lineno, which.c_str(), f.c_str());
          ++failed;
        } else {
          std::printf("wrote the %s fixture: %zu bytes\n", which.c_str(), b.size());
        }
      } else if (op == "savering") {
        unsigned long long every = 0, keep = 0;
        ss >> every >> keep;
        std::string rest;
        ring_node = 0;
        ring_cure = false;
        while (ss >> rest) {
          if (rest == "cure") ring_cure = true;
          else ring_node = unsigned(std::atoi(rest.c_str()));
        }
        ring_every = every;
        ring_keep = size_t(keep);
        ring.clear();
      } else if (op == "writering") {  // writering <path> [gate <node>]: a save the ring keeps
        // s4a-core-f: the oldest save of the ring that has no train in trouble and passes the play-on check (through its
        // gate when it stands before one, then thirty game minutes); none: the oldest is written and the line fails
        std::string f, gw;
        unsigned gate_arg = 0;
        ss >> f >> gw >> gate_arg;
        if (gw != "gate") gate_arg = 0;
        if (ring.empty()) {
          std::printf("line %d: writering: the ring is empty\n", lineno);
          ++failed;
          continue;
        }
        size_t pick = ring.size();
        int pick_fails = 0;
        for (size_t r = 0; r < ring.size() && pick == ring.size(); ++r) {
          wb::Sim probe;
          if (!probe.load(ring[r])) continue;
          int fails = 0;
          for (const wb::TrainInfo& ti : probe.trains()) {  // 4a: never a train in trouble (rule 21)
            const std::string tr = trouble_in(probe, ti, true);
            if (tr.empty()) continue;
            std::printf("writering: the save at tick %llu: train %u in trouble: %s\n", (unsigned long long)probe.tick(),
                        ti.id, tr.c_str());
            ++fails;
          }
          uint32_t gate = gate_arg;
          wb::NodeView gv;
          if (ring_node && wb::research_node(probe, ring_node, gv) && gv.gate && gv.state != wb::NodeState::Open)
            gate = ring_node;
          fails += play_check(ring[r], gate);
          if (!fails) pick = r;
          else if (r == 0) pick_fails = fails;
        }
        const bool passed = pick < ring.size();
        if (!passed) pick = 0;
        wb::Sim probe;
        const bool ok = probe.load(ring[pick]);
        std::ofstream o(f, std::ios::binary);
        o.write(reinterpret_cast<const char*>(ring[pick].data()), std::streamsize(ring[pick].size()));
        o.close();
        std::printf("writering: %zu bytes at tick %llu, save %zu of %zu kept (%s)\n", ring[pick].size(),
                    (unsigned long long)probe.tick(), pick + 1, ring.size(), ok && o && passed ? "ok" : "FAILED");
        if (!ok || !o) ++failed;
        if (!passed) {
          std::printf("line %d: writering: no save of the ring passes the checks (the oldest failed %d)\n", lineno,
                      pick_fails);
          failed += std::max(1, pick_fails);
        }
      } else if (op == "grant") {  // 3: the test hook (testhooks.h): grant <good> <n>
        std::string gs;
        long long n = 0;
        ss >> gs >> n;
        for (int q = 0; q < wb::kGoodCount; ++q)
          if (gs == wb::good_key(wb::Good(q))) wb::testhook::grant_stock(sim, wb::Good(q), n);
      } else if (op == "opennode") {  // 3: the test hook: opennode <id>
        unsigned n = 0;
        ss >> n;
        if (!wb::testhook::open_node(sim, n)) {
          std::printf("line %d: opennode %u refused\n", lineno, n);
          ++failed;
        }
      } else if (op == "unbridge") {
        int x, y;
        ss >> x >> y;
        run(wb::RemoveBridge{{x, y}});
      } else if (op == "tunnel") {
        int x, y;
        ss >> x >> y;
        run(wb::BuildTunnel{{x, y}});
      } else if (op == "untunnel") {
        int x, y;
        ss >> x >> y;
        run(wb::RemoveTunnel{{x, y}});
      } else if (op == "train") {
        int x, y;
        std::string rev;
        ss >> x >> y >> ps >> rev;
        if (!parse_piece(ps, pc)) { std::printf("line %d: bad piece %s\n", lineno, ps.c_str()); ++failed; continue; }
        run(wb::PlaceTrain{{x, y}, pc, rev == "rev"});
      } else if (op == "untrain") {
        unsigned id = 0;
        ss >> id;
        run(wb::RemoveTrain{id});
      } else if (op == "undo") {
        run(wb::Undo{});
      } else if (op == "redo") {
        run(wb::Redo{});
      } else if (op == "tick") {
        int n = 1;
        ss >> n;
        for (int k = 0; k < n; ++k) tick1();
      } else if (op == "set") {
        std::string key;
        int v = 0;
        ss >> key >> v;
        wb::Settings st = sim.settings();
        if (key == "allow90") st.allow_90 = v != 0;
        if (key == "stoponlyordered") st.stop_only_where_ordered = v != 0;
        if (key == "adjust") st.adjust_land = v != 0;  // land adjusts
        if (key == "askwatch") {  // 3d: the ask measures (asksreport), once a game minute after the mark
          ask_watch = v != 0;
          continue;
        }
        if (key == "crashes") {  // 1c: not a game setting (tests and old scripts only)
          wb::detail::set_crashes(sim, v != 0);
          std::printf("set crashes %d\n", v);
          continue;
        }
        run(wb::SetSettings{st});
      } else if (op == "signal" || op == "signals" || op == "unsignal" || op == "unsignals") {
        // 1c
        int x, y, ex = 0, ey = 0, every = 4;
        std::string ks, fs;
        ss >> x >> y >> ps;
        if (op == "signals" || op == "unsignals") ss >> ex >> ey;
        if (op == "signal" || op == "signals") ss >> ks >> fs;
        if (op == "signals") ss >> every;
        if (!parse_piece(ps, pc)) { std::printf("line %d: bad piece %s\n", lineno, ps.c_str()); ++failed; continue; }
        static const char* kinds[6] = {"block", "entry", "exit", "combo", "path", "oneway"};
        wb::SignalKind k = wb::SignalKind::Path;
        for (int i = 0; i < 6; ++i)
          if (ks == kinds[i]) k = wb::SignalKind(i);
        const wb::SignalFacing f = fs == "back" ? wb::SignalFacing::Backward : fs == "both" ? wb::SignalFacing::Both
                                                                                              : wb::SignalFacing::Forward;
        if (op == "signal") run(wb::BuildSignal{{x, y}, pc, k, f});
        else if (op == "signals") run(wb::BuildSignals{{x, y}, pc, {ex, ey}, k, f, every});
        else if (op == "unsignal") run(wb::RemoveSignal{{x, y}, pc});
        else run(wb::RemoveSignals{{x, y}, pc, {ex, ey}});
        if (op == "signals")
          for (const wb::SignalAt& a : last.signals_added)
            std::printf("  signal %d %d %s %s %d\n", a.tile.x, a.tile.y, wb::signal_kind_key(a.kind),
                        ps.c_str(), int(a.facing));
      } else if (op == "suggest" || op == "placesuggested") {
        int x, y;
        ss >> x >> y;
        if (op == "placesuggested") {
          run(wb::PlaceSuggested{{x, y}});
          continue;
        }
        const wb::Suggestion sg = wb::suggest_signals(sim, {x, y});
        std::printf("suggest %d %d: %s (%s)\n", x, y, wb::layout_key(sg.layout), sg.text());
        static const char* pn[6] = {"WE", "SN", "SW", "SE", "NW", "NE"};
        for (const wb::SuggestedSignal& g : sg.signals)
          std::printf("  %s %d %d %s %s%s: %s\n", wb::signal_kind_key(g.signal.kind), g.signal.tile.x, g.signal.tile.y,
                      pn[uint8_t(g.signal.piece)], g.signal.facing == wb::SignalFacing::Backward ? "back" : "fwd",
                      g.exists ? " (there)" : "", wb::suggest_why_text(g.why));
        for (const wb::SignalAt& r : sg.remove)
          std::printf("  remove %d %d %s\n", r.tile.x, r.tile.y, pn[uint8_t(r.piece)]);
        // 2b: the passing place it would build, or what is in its way
        for (const wb::SuggestedPiece& q : sg.platforms) std::printf("  platform %d %d %s\n", q.tile.x, q.tile.y, pn[uint8_t(q.piece)]);
        for (const wb::SuggestedPiece& q : sg.track) std::printf("  track %d %d %s\n", q.tile.x, q.tile.y, pn[uint8_t(q.piece)]);
        if (sg.layout == wb::Layout::SingleLine) std::printf("  in the way at %d %d\n", sg.blocked_at.x, sg.blocked_at.y);
      } else if (op == "watch") {
        // 1c: run N ticks and watch the railway: the longest a train stood at a signal or in a depot, deadlocks, lost
        // trains, crashes, stops (the demo railway's proof)
        long long n = 0;
        ss >> n;
        const uint32_t crashes0 = sim.state().next_crash;
        std::map<uint32_t, uint32_t> stops0;
        for (const wb::TrainInfo& ti : sim.trains()) stops0[ti.id] = ti.stops;
        watch = WatchStats{};
        for (long long k = 0; k < n; ++k) {
          tick1();
          for (const wb::detail::Train& tr : sim.state().trains) {
            if (tr.sig_wait > watch.max_wait) {
              watch.max_wait = tr.sig_wait;
              watch.max_wait_train = tr.id;
              watch.max_wait_tick = sim.tick();
              watch.max_wait_tile = {tr.wait_seg.x, tr.wait_seg.y};
            }
            if (tr.lost && !watch.lost) {
              watch.lost = tr.id;
              std::printf("  watch: train %u lost at tick %llu\n", tr.id, (unsigned long long)sim.tick());
            }
          }
          if (k % 30 == 0)
            for (const wb::Hint& hn : wb::hints(sim))
              if (hn.kind == wb::HintKind::Deadlock && !watch.deadlocks++)
                std::printf("  watch: deadlock at tick %llu: %s\n", (unsigned long long)sim.tick(), wb::hint_text(sim, hn).c_str());
        }
        watch.crashes = sim.state().next_crash - crashes0;
        uint32_t least = ~0u;
        for (const wb::TrainInfo& ti : sim.trains()) {
          const uint32_t d = ti.stops - stops0[ti.id];
          least = std::min(least, d);
          std::printf("  watch: train %u: %u stops (%s)\n", ti.id, d, sim.train_status_text(ti.id).c_str());
        }
        watch.least_stops = least == ~0u ? 0 : least;
        std::printf("watch %lld ticks: longest wait %d ticks (train %u at %d %d, tick %llu), %u deadlock checks hit, "
                    "%u crashes, lost %u, fewest stops %u\n",
                    n, watch.max_wait, watch.max_wait_train, watch.max_wait_tile.x, watch.max_wait_tile.y,
                    (unsigned long long)watch.max_wait_tick, watch.deadlocks, watch.crashes, watch.lost, watch.least_stops);
      } else if (op == "sigs") {  // 1c: the signals in a box (x0 y0 x1 y1)
        int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
        ss >> x0 >> y0 >> x1 >> y1;
        static const char* pn[6] = {"WE", "SN", "SW", "SE", "NW", "NE"};
        static const char* fn[4] = {"?", "fwd", "back", "both"};
        for (const wb::SignalAt& a : wb::signals(sim))
          if (a.tile.x >= x0 && a.tile.x <= x1 && a.tile.y >= y0 && a.tile.y <= y1)
            std::printf("  sig %d %d %s %s %s\n", a.tile.x, a.tile.y, pn[uint8_t(a.piece)], wb::signal_kind_key(a.kind),
                        fn[uint8_t(a.facing) & 3]);
      } else if (op == "hints") {
        for (const wb::Hint& hn : wb::hints(sim))
          std::printf("hint %s at %d %d: %s%s\n", wb::hint_key(hn.kind), hn.tile.x, hn.tile.y,
                      wb::hint_text(sim, hn).c_str(), hn.fix ? " [fix]" : "");
      } else if (op == "waits") {
        for (const wb::TrainInfo& ti : sim.trains()) {
          const std::string wt = wb::train_wait_text(sim, ti.id);
          std::printf("train %u: %s\n", ti.id, wt.empty() ? sim.train_status_text(ti.id).c_str() : wt.c_str());
        }
      } else if (op == "crashes") {
        for (const wb::CrashInfo& c : wb::crashes(sim))
          std::printf("crash %u at %d %d: %s (cleared in %d ticks)\n", c.id, c.tile.x, c.tile.y,
                      wb::crash_text(sim, c).c_str(), c.clear_in);
      } else if (op == "station" || op == "unstation") {
        int ax, ay, bx, by;
        std::string ax_s;
        ss >> ax >> ay >> bx >> by >> ax_s;
        if (op == "station") run(wb::BuildStation{{ax, ay}, {bx, by}, ax_s == "SN" ? wb::Axis::Y : wb::Axis::X});
        else run(wb::RemoveStation{{ax, ay}, {bx, by}});
      } else if (op == "depot" || op == "undepot") {
        int x, y;
        std::string es;
        ss >> x >> y >> es;
        wb::Edge e = wb::Edge::E;
        if (op == "depot" && !parse_edge(es, e)) { std::printf("line %d: bad edge %s\n", lineno, es.c_str()); ++failed; continue; }
        if (op == "depot") run(wb::BuildDepot{{x, y}, e});
        else run(wb::RemoveDepot{{x, y}});
      } else if (op == "rename") {
        unsigned id = 0;
        ss >> id;
        std::string name;
        std::getline(ss, name);
        run(wb::RenameStation{id, name});
      } else if (op == "buy") {
        unsigned dep = 0;
        std::string ks;
        ss >> dep >> ks;
        wb::VehicleKind k;
        if (!parse_kind(ks, k)) { std::printf("line %d: bad vehicle %s\n", lineno, ks.c_str()); ++failed; continue; }
        run(wb::BuyVehicle{dep, k});
      } else if (op == "sell") {
        unsigned id = 0;
        std::string last_s;
        ss >> id >> last_s;
        run(wb::SellVehicle{id, last_s == "last"});
      } else if (op == "clone") {
        unsigned id = 0, dep = 0;
        ss >> id >> dep;
        run(wb::CloneTrain{id, dep});
      } else if (op == "start" || op == "stop") {
        unsigned id = 0;
        ss >> id;
        run(wb::StartStopTrain{id, op == "stop"});
      } else if (op == "turn") {
        unsigned id = 0;
        ss >> id;
        run(wb::TurnRound{id});
      } else if (op == "senddepot") {
        unsigned id = 0;
        ss >> id;
        run(wb::SendToDepot{id});
      } else if (op == "order") {
        unsigned id = 0;
        std::string what;
        ss >> id >> what;
        if (what == "add") {
          std::string ks;
          unsigned target = 0;
          int before = -1;
          ss >> ks >> target;
          if (!(ss >> before)) before = -1;
          run(wb::AddOrder{id, before, ks == "depot" ? wb::OrderKind::Depot : wb::OrderKind::Station, target});
        } else if (what == "remove") {
          int idx = 0;
          ss >> idx;
          run(wb::RemoveOrder{id, idx});
        } else if (what == "skip") {
          int to = -1;
          if (!(ss >> to)) to = -1;
          run(wb::SkipOrder{id, to});
        } else if (what == "nonstop") {
          int idx = 0, v = 1;
          ss >> idx >> v;
          run(wb::SetOrderNonStop{id, idx, v != 0});
        } else if (what == "fullload") {  // 2a
          int idx = 0, v = 1;
          ss >> idx >> v;
          run(wb::SetOrderFullLoad{id, idx, v != 0});
        } else {
          std::printf("line %d: bad order command %s\n", lineno, what.c_str());
          ++failed;
        }
      } else if (op == "until") {
        unsigned id = 0;
        std::string key;
        int maxt = 0, n = 0;
        ss >> id >> key >> maxt;
        while (n < maxt && key != wb::train_status_key(sim.train_status(id).key)) {
          tick1();
          ++n;
        }
        const bool good = key == wb::train_status_key(sim.train_status(id).key);
        std::printf("until      train %u %s after %d ticks: %s\n", id, good ? "reached" : "NOT REACHED", n,
                    sim.train_status_text(id).c_str());
        if (!good) ++failed;
      } else if (op == "status") {
        for (const wb::TrainInfo& ti : sim.trains())
          std::printf("train %u: %s (%zu vehicles, %d orders, current %d, stops %u, speed %.2f tiles/s, head %d %d)\n",
                      ti.id, sim.train_status_text(ti.id).c_str(), ti.vehicles.size(), ti.order_count,
                      ti.current_order, ti.stops, double(ti.speed) * wb::kTicksPerSecond / wb::kTrackUnit,
                      ti.head_tile.x, ti.head_tile.y);
      } else if (op == "line") {
        const wbsites::LineSite ls = wbsites::line_site(sim, 24);
        if (ls.y < 0) std::printf("line: no site\n");
        else std::printf("line y %d from x %d to x %d (stations of 4 at both ends), depot at %d %d exit %s\n", ls.y, ls.x0,
                         ls.x1, ls.x0 + 6, ls.y + ls.depot_dy, ls.depot_dy > 0 ? "S" : "N");
      } else if (op == "expect") {
        std::string what, arg;
        ss >> what >> arg;
        bool good = true;
        if (what == "ok") good = last.ok;
        else if (what == "refused") good = !last.ok && (arg.empty() || arg == wb::reason_key(last.reason));
        else if (what == "hash") good = std::strtoull(arg.c_str(), nullptr, 16) == sim.state_hash();
        else if (what == "trains") good = int(sim.trains().size()) == std::atoi(arg.c_str());
        else if (what == "stations") good = int(sim.stations().size()) == std::atoi(arg.c_str());
        else if (what == "towns") good = int(sim.towns().size()) == std::atoi(arg.c_str());
        else if (what == "crossing") good = last.ok && !last.crossings_added.empty();
        // 2a: the first chain
        else if (what == "stock" || what == "stockis" || what == "cost" || what == "missing") {
          wb::Good g = wb::Good::Logs;
          bool known = false;
          for (int k = 0; k < wb::kGoodCount; ++k)
            if (arg == wb::good_key(wb::Good(k))) g = wb::Good(k), known = true;
          std::string arg2;
          ss >> arg2;
          const long long v = std::atoll(arg2.c_str());
          if (!known) good = false;
          else if (what == "stock") good = wb::stock(sim, g) >= v;
          else if (what == "stockis") good = wb::stock(sim, g) == v;
          else if (what == "cost") {
            long long c = 0;
            for (const wb::GoodAmount& a : last.cost)
              if (a.good == g) c = a.amount;
            good = c == v;
          } else {
            good = !last.ok && last.reason == wb::Reason::NotEnoughGoods;
            bool has = false;
            for (const wb::GoodShort& m : last.missing) has = has || m.good == g;
            good = good && has;
          }
          if (!good) std::printf("  (stock %s %lld)\n", arg.c_str(), known ? (long long)wb::stock(sim, g) : -1LL);
        } else if (what == "lockedby") {
          good = !last.ok && last.reason == wb::Reason::Locked && last.locked_by == unsigned(std::atoi(arg.c_str()));
        } else if (what == "node") {
          std::string arg2;
          ss >> arg2;
          wb::NodeView nv;
          good = wb::research_node(sim, unsigned(std::atoi(arg.c_str())), nv);
          const char* names[4] = {"later", "waiting", "selected", "open"};
          good = good && arg2 == names[uint8_t(nv.state)];
          if (!good) std::printf("  (node %s is %s)\n", arg.c_str(), names[uint8_t(nv.state) & 3]);
        } else if (what == "selected") {
          good = wb::selected_node(sim) == unsigned(std::atoi(arg.c_str()));
        } else if (what == "waiting") {
          std::string gs, ns;
          ss >> gs >> ns;
          long long have = 0;
          for (const wb::GoodAmount& a : wb::station_goods(sim, unsigned(std::atoi(arg.c_str()))).waiting)
            if (gs == wb::good_key(a.good)) have = a.amount;
          good = have >= std::atoll(ns.c_str());
          if (!good) std::printf("  (%lld %s waiting)\n", have, gs.c_str());
        } else if (what == "load") {
          std::string ns;
          ss >> ns;
          long long n = 0;
          for (const wb::VehicleLoad& v : wb::train_cargo(sim, unsigned(std::atoi(arg.c_str()))).vehicles) n += v.amount;
          good = n >= std::atoll(ns.c_str());
          if (!good) std::printf("  (train %s holds %lld)\n", arg.c_str(), n);
        } else if (what == "camps" || what == "works") {
          long long camps = 0, all = 0;
          for (const wb::WorksView& wv : wb::works(sim)) {
            ++all;
            camps += wv.kind == wb::WorksKind::Camp ? 1 : 0;
          }
          good = what == "camps" ? camps >= std::atoll(arg.c_str()) : all == std::atoll(arg.c_str());
          if (!good) std::printf("  (%lld camps, %lld works)\n", camps, all);
        } else if (what == "since") {  // 2a: expect since MIN_MINUTES MAX_MINUTES (since `mark`, normal speed)
          std::string arg2;
          ss >> arg2;
          const double m = double(sim.tick() - mark_tick) / (30.0 * 60.0);
          good = m >= std::atof(arg.c_str()) && m <= std::atof(arg2.c_str());
          if (!good) std::printf("  (%.1f minutes since the mark)\n", m);
        } else if (what == "sandbox") {
          good = wb::sandbox(sim) == (std::atoi(arg.c_str()) != 0);
        } else if (what == "crawl") {  // 2b: expect crawl <train> 0|1
          std::string v2;
          ss >> v2;
          good = wb::train_fuel(sim, unsigned(std::atoi(arg.c_str()))).crawling == (std::atoi(v2.c_str()) != 0);
        } else if (what == "burnt") {  // expect burnt <train> <at least>
          std::string v2;
          ss >> v2;
          const long long b2 = (long long)wb::train_fuel(sim, unsigned(std::atoi(arg.c_str()))).burnt;
          good = b2 >= std::atoll(v2.c_str());
          if (!good) std::printf("  (train %s burnt %lld)\n", arg.c_str(), b2);
        } else if (what == "totalmade") {  // expect totalmade <good> <at least> (made, loaded or carried in all)
          std::string v2;
          ss >> v2;
          long long have = -1;
          for (int q = 0; q < wb::kGoodCount; ++q)
            if (arg == wb::good_key(wb::Good(q))) have = (long long)wb::age_totals(sim).made[q];
          good = have >= std::atoll(v2.c_str());
          if (!good) std::printf("  (%lld %s in all)\n", have, arg.c_str());
        } else if (what == "houses") {  // expect houses <town, 0: the largest> <at least>
          std::string v2;
          ss >> v2;
          const unsigned id = unsigned(std::atoi(arg.c_str()));
          long long have = 0;
          for (const wb::Town& tw : sim.towns())
            if (!id || tw.id == id) have = std::max<long long>(have, tw.houses);
          good = have >= std::atoll(v2.c_str());
          if (!good) std::printf("  (%lld houses)\n", have);
        } else if (what == "nodeat") {  // round 2: expect nodeat <node> <min minutes> <max minutes> after the mark
          std::string lo, hi;
          ss >> lo >> hi;
          const unsigned id = unsigned(std::atoi(arg.c_str()));
          const double m = node_seen.count(id) ? double(node_seen[id].tick - std::min(node_seen[id].tick, mark_tick)) / 1800.0 : -1;
          good = m >= std::atof(lo.c_str()) && m <= std::atof(hi.c_str());
          if (!good) std::printf("  (node %u opened at %.1f minutes)\n", id, m);
        } else if (what == "most") {  // expect most <good> <at most this much ever held>
          std::string v2;
          ss >> v2;
          long long have = -1;
          for (int q = 0; q < wb::kGoodCount; ++q)
            if (arg == wb::good_key(wb::Good(q)) && peak.count(q)) have = peak[q].first;
          good = have >= 0 && have <= std::atoll(v2.c_str());
          if (!good) std::printf("  (most %s held: %lld)\n", arg.c_str(), have);
        } else if (what == "coallow") {  // round 2: expect coallow 0|1 (the chip's warning)
          good = wb::fuel(sim).low == (std::atoi(arg.c_str()) != 0);
          if (!good) std::printf("  (coal %lld, %d a minute)\n", (long long)wb::fuel(sim).coal, wb::fuel(sim).burn_per_minute);
        } else if (what == "crawling") {  // expect crawling <at least this many trains>
          good = wb::fuel(sim).crawling >= std::atoi(arg.c_str());
        } else if (what == "ageclosed") {
          good = wb::age_closed(sim) == (std::atoi(arg.c_str()) != 0);
        } else if (what == "notroubles") {  // 4a: no train in trouble (the ready saves and fixtures are written so; strict)
          good = true;
          for (const wb::TrainInfo& ti : sim.trains()) {
            const std::string tr = trouble_in(sim, ti, true);
            if (!tr.empty()) {
              std::printf("  (train %u: %s)\n", ti.id, tr.c_str());
              good = false;
            }
          }
        } else if (what == "idle") {
          // 3: expect idle <minutes>: from the mark to the present age's gate opening (or now), no stretch longer than
          // this without building or buying anything
          uint64_t end = sim.tick();
          for (const auto& [nid, seen] : node_seen) {
            wb::NodeView nv;
            // 4a: the first gate after the mark (the second age's gate now turns into the third age)
            if (wb::research_node(sim, nid, nv) && nv.gate && seen.tick > mark_tick)
              end = std::min(end, seen.tick);
          }
          uint64_t prev = mark_tick, worst = 0, at = mark_tick;
          for (uint64_t t : built_ticks) {
            if (t <= mark_tick || t > end) continue;
            if (t - prev > worst) worst = t - prev, at = prev;
            prev = t;
          }
          if (end - prev > worst) worst = end - prev, at = prev;
          const double m = double(worst) / 1800.0;
          std::printf("  (the longest stretch without building: %.1f minutes, from minute %.1f)\n", m,
                      double(at - mark_tick) / 1800.0);
          good = m <= std::atof(arg.c_str());
        } else if (what == "asksmet") {  // 3d: expect asksmet <at least>
          good = wb::asks_met(sim) >= std::atoll(arg.c_str());
          if (!good) std::printf("  (asks met %lld)\n", (long long)wb::asks_met(sim));
        } else if (what == "age") {  // 3: expect age <n> (the age turns on the tick its gate opens)
          good = wb::age_number(sim) == std::atoi(arg.c_str());
        } else if (what == "asleep") {  // expect asleep <works> 0|1
          std::string v2;
          ss >> v2;
          wb::WorksView wv;
          good = wb::works_view(sim, unsigned(std::atoi(arg.c_str())), wv) &&
                 (wv.locked_by != 0) == (std::atoi(v2.c_str()) != 0);
        } else if (what == "made") {
          std::string ns;
          ss >> ns;
          wb::WorksView wv;
          good = wb::works_view(sim, unsigned(std::atoi(arg.c_str())), wv) && wv.made >= std::atoll(ns.c_str());
          if (!good) std::printf("  (works %s made %lld)\n", arg.c_str(), (long long)wv.made);
        }
        else if (what == "foundation") {  // land adjusts: expect foundation x y 0|1
          int fx = 0, fy = 0, fv = 0;
          std::istringstream as(arg);
          as >> fx;
          ss >> fy >> fv;
          good = sim.tile({fx, fy}).foundation == (fv != 0);
        }
        // the last `watch`: expect watch maxwait N | deadlocks N | crashes N | lost N | minstops N
        else if (what == "watch") {
          std::string arg2;
          ss >> arg2;
          const long long v = std::atoll(arg2.c_str());
          if (arg == "maxwait") good = watch.max_wait <= v;
          else if (arg == "deadlocks") good = watch.deadlocks <= v;
          else if (arg == "crashes") good = watch.crashes <= v;
          else if (arg == "lost") good = (watch.lost != 0) == (v != 0);
          else if (arg == "minstops") good = watch.least_stops >= v;
          else good = false;
        }
        // 1c
        else if (what == "signals") {
          good = int(wb::signals(sim).size()) == std::atoi(arg.c_str());
          if (!good) std::printf("  (%zu signals)\n", wb::signals(sim).size());
        } else if (what == "crashes") {
          good = int(sim.state().next_crash) - 1 == std::atoi(arg.c_str());
          if (!good) std::printf("  (%u crashes)\n", sim.state().next_crash - 1);
        } else if (what == "wait" || what == "wrecked" || what == "reserved") {
          std::string arg2;
          ss >> arg2;
          const unsigned id = unsigned(std::atoi(arg.c_str()));
          if (what == "wait") {
            const wb::TrainWait tw = wb::train_wait(sim, id);
            good = arg2 == (tw.kind == wb::TrainWaitKind::None ? "none" : wb::train_wait_key(tw.kind));
            if (!good) std::printf("  (train %u: %s)\n", id, wb::train_wait_text(sim, id).c_str());
          } else if (what == "wrecked") {
            good = wb::train_wrecked(sim, id) == (std::atoi(arg2.c_str()) != 0);
          } else {
            good = int(wb::train_reservation(sim, id).size()) == std::atoi(arg2.c_str());
            if (!good) std::printf("  (%zu reserved)\n", wb::train_reservation(sim, id).size());
          }
        } else if (what == "hints") {
          std::string arg2;
          ss >> arg2;
          int n = 0;
          for (const wb::Hint& hn : wb::hints(sim)) n += arg == wb::hint_key(hn.kind) ? 1 : 0;
          good = n == std::atoi(arg2.c_str());
          if (!good) std::printf("  (%d %s hints)\n", n, arg.c_str());
        } else if (what == "builds") {  // 2b: expect builds x y <platform tiles> <track pieces>
          std::string ys, a2, a3;
          ss >> ys >> a2 >> a3;
          const wb::Suggestion sg = wb::suggest_signals(sim, {std::atoi(arg.c_str()), std::atoi(ys.c_str())});
          good = sg.known && int(sg.platforms.size()) == std::atoi(a2.c_str()) && int(sg.track.size()) == std::atoi(a3.c_str());
          if (!good)
            std::printf("  (suggestion %s, %zu platform tiles, %zu track pieces)\n", wb::layout_key(sg.layout),
                        sg.platforms.size(), sg.track.size());
        } else if (what == "suggest") {
          std::string ys, lk, ns;
          ss >> ys >> lk >> ns;
          const wb::Suggestion sg = wb::suggest_signals(sim, {std::atoi(arg.c_str()), std::atoi(ys.c_str())});
          int n = 0;
          for (const wb::SuggestedSignal& g : sg.signals) n += g.exists ? 0 : 1;
          good = lk == wb::layout_key(sg.layout) && n == std::atoi(ns.c_str());
          if (!good) std::printf("  (suggestion %s with %d new signals)\n", wb::layout_key(sg.layout), n);
        }
        else if (what == "fields") {
          int n = 0;
          for (int y = 0; y < sim.height(); ++y)
            for (int x = 0; x < sim.width(); ++x) n += sim.tile({x, y}).field.field;
          good = n == std::atoi(arg.c_str());
          if (!good) std::printf("  (%d field tiles)\n", n);
        } else if (what == "field") {
          int fx = std::atoi(arg.c_str()), fy = 0;
          std::string crop;
          ss >> fy >> crop;
          const wb::FieldInfo fi = sim.tile({fx, fy}).field;
          good = crop == (fi.field ? wb::field_crop_key(fi.crop) : "none");
          if (!good) std::printf("  (field %s)\n", fi.field ? wb::field_crop_key(fi.crop) : "none");
        } else if (what == "fieldscleared") {
          good = int(last.fields_cleared.size()) == std::atoi(arg.c_str());
          if (!good) std::printf("  (%zu fields cleared)\n", last.fields_cleared.size());
        }
        else if (what == "rivers") {
          int n = 0;
          for (int y = 0; y < sim.height(); ++y)
            for (int x = 0; x < sim.width(); ++x) n += sim.tile({x, y}).river.river;
          good = n >= std::atoi(arg.c_str());
        } else if (what == "name") {
          std::string rest;
          std::getline(ss, rest);
          while (!rest.empty() && (rest.front() == ' ' || rest.front() == '"')) rest.erase(rest.begin());
          while (!rest.empty() && (rest.back() == ' ' || rest.back() == '"' || rest.back() == '\r')) rest.pop_back();
          const wb::Station* st = sim.station(unsigned(std::atoi(arg.c_str())));
          good = st && st->name == rest;
          if (!good) std::printf("  station name is \"%s\"\n", st ? st->name.c_str() : "?");
        } else if (what == "kind") {
          std::string ys, k;
          ss >> ys >> k;
          const wb::TileKind tk = sim.tile({std::atoi(arg.c_str()), std::atoi(ys.c_str())}).kind;
          const char* names[] = {"land", "water", "track", "bridgehead", "tunnelmouth", "station",
                                 "depot", "river", "road", "house", "works"};
          good = uint8_t(tk) < 11 && k == names[uint8_t(tk)];
          if (!good) std::printf("  tile kind is %s\n", uint8_t(tk) < 11 ? names[uint8_t(tk)] : "?");
        } else {
          std::string arg2;
          ss >> arg2;
          const unsigned id = unsigned(std::atoi(arg.c_str()));
          const wb::TrainInfo ti = sim.train(id);
          if (what == "status") good = arg2 == wb::train_status_key(sim.train_status(id).key);
          else if (what == "stops") good = int(ti.stops) == std::atoi(arg2.c_str());
          else if (what == "orders") good = ti.order_count == std::atoi(arg2.c_str());
          else if (what == "cur") good = ti.current_order == std::atoi(arg2.c_str());
          else if (what == "depot") good = int(ti.depot) == std::atoi(arg2.c_str());
          else if (what == "vehicles") good = int(ti.vehicles.size()) == std::atoi(arg2.c_str());
          else good = false;
          if (!good) std::printf("  (train %u: %s)\n", id, sim.train_status_text(id).c_str());
        }
        if (!good) {
          std::printf("line %d: EXPECT %s %s FAILED\n", lineno, what.c_str(), arg.c_str());
          ++failed;
        }
      } else if (op == "sites") {
        for (const wbsites::BridgeSite& b : wbsites::bridge_sites(sim, 12, 10))
          std::printf("bridge %d %d %d %d   (%d water tiles under it)\n", b.a.x, b.a.y, b.b.x, b.b.y, b.water_tiles);
        for (const wbsites::TunnelSite& t : wbsites::tunnel_sites(sim, 4, 10))
          std::printf("tunnel %d %d   (to %d %d, %d tiles)\n", t.entrance.x, t.entrance.y, t.exit.x, t.exit.y, t.length);
        const wb::TileXY fb = wbsites::flat_block(sim, 6, 6);
        std::printf("flat 6x6 block from tile %d %d at level %d\n", fb.x, fb.y, fb.x >= 0 ? sim.point_height({fb.x, fb.y}) : -1);
      } else if (op == "heights") {  // land adjusts: the point heights in a box, north row first
        int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
        ss >> x0 >> y0 >> x1 >> y1;
        for (int y = std::min(y1, sim.height()); y >= std::max(0, y0); --y) {
          std::printf("  y %3d:", y);
          for (int x = std::max(0, x0); x <= std::min(x1, sim.width()); ++x) std::printf(" %d", sim.point_height({x, y}));
          std::printf("\n");
        }
      } else if (op == "look") {  // land adjusts: what is on the tiles in a box (kind, lowest corner, f: foundation)
        int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
        ss >> x0 >> y0 >> x1 >> y1;
        std::printf("  x from %d:", x0);
        for (int x = x0; x <= x1; ++x) std::printf(" %3d", x);
        std::printf("\n");
        for (int y = std::min(y1, sim.height() - 1); y >= std::max(0, y0); --y) {
          std::printf("  y %3d:   ", y);
          for (int x = std::max(0, x0); x <= std::min(x1, sim.width() - 1); ++x) {
            const wb::TileInfo ti = sim.tile({x, y});
            const char* k = ".~TBTSDrRH";
            char c = k[std::min<int>(int(ti.kind), 9)];
            if (ti.kind == wb::TileKind::Track) c = (ti.pieces & 3) ? '-' : '/';
            if (ti.kind == wb::TileKind::TunnelMouth) c = 'M';
            const char tail = ti.foundation ? 'f' : (sim.shape({x, y}).raised ? '^' : ' ');
            if (ti.pieces) std::printf("  %02X%c", unsigned(ti.pieces), tail);  // track: the piece mask (bit = Piece)
            else std::printf("  %c%X%c", c, sim.shape({x, y}).base & 15, tail);
          }
          std::printf("\n");
        }
      } else if (op == "print") {
        print_map(sim);
      } else if (op == "hash") {
        std::printf("hash %016llx at tick %llu\n", (unsigned long long)sim.state_hash(), (unsigned long long)sim.tick());
      } else if (op == "trains") {
        for (const wb::present::TrainView& tv : wb::present::train_views(sim)) {
          if (tv.vehicles.empty()) continue;
          const wb::TrainInfo* ti = nullptr;
          const std::vector<wb::TrainInfo> all = sim.trains();
          for (const wb::TrainInfo& t : all)
            if (t.id == tv.id) ti = &t;
          std::printf("train %u head (%.2f, %.2f, z %.2f) yaw %.0f speed %.2f tiles/s%s\n", tv.id, tv.vehicles[0].x,
                      tv.vehicles[0].y, tv.vehicles[0].z, tv.vehicles[0].yaw_deg, tv.speed_tiles_per_s,
                      ti && ti->waiting ? " (turning round)" : "");
        }
      } else if (op == "world") {
        std::string what;
        int v = 0;
        ss >> what >> v;
        if (what == "towns") opts.towns = v != 0;
        else if (what == "rivers") opts.rivers = v != 0;
        else if (what == "fields") opts.fields = v != 0;
        else if (what == "camps") opts.camps = v != 0;  // 2a
        else if (what == "mines") opts.mines = v != 0;  // 2b
        else if (what == "works") opts.works = v != 0;  // 3b
        else if (what == "demand") opts.demand = v != 0;  // 3d
        else { std::printf("line %d: world towns|rivers|fields|camps|mines|works|demand 0|1\n", lineno); ++failed; }
      } else if (op == "seed") {
        unsigned long long sd = 1;
        int nw = 0, nh = 0;
        ss >> sd;
        if (!(ss >> nw >> nh)) nw = nh = 0;
        if (nw > 0) { w = nw; h = nh; }
        seed = sd;
        const auto t0 = std::chrono::steady_clock::now();
        sim.new_game(seed, w, h, opts);
        describe_map(sim, seed,
                     (long long)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count());
      } else if (op == "towns") {
        for (const wb::Town& tw : sim.towns())
          std::printf("town %u \"%s\" %s centre %d %d, %u houses, box %d %d - %d %d\n", tw.id, tw.name.c_str(),
                      wb::town_tier_key(tw.size), tw.centre.x, tw.centre.y, tw.houses, tw.lo.x, tw.lo.y, tw.hi.x,
                      tw.hi.y);
        if (wb::age_number(sim) >= 3)  // 4a: the third age's houses, its terraces and its flats (rule 26)
          for (const wb::Town& tw : sim.towns()) {
            int h3 = 0, t3 = 0, fl = 0;
            for (int y = tw.lo.y; y <= tw.hi.y; ++y)
              for (int x = tw.lo.x; x <= tw.hi.x; ++x) {
                const wb::TileInfo t = sim.tile({x, y});
                if (t.kind != wb::TileKind::House || t.house.town != tw.id || t.house.site || t.house.age != 3) continue;
                ++h3;
                t3 += t.house.kind == wb::HouseKind::Terrace ? 1 : 0;
                fl += t.house.flats ? 1 : 0;
              }
            if (h3) std::printf("  town %u third age: %d houses, %d terraces, %d flats\n", tw.id, h3, t3, fl);
          }
        if (wb::age_rules(sim))  // 2b: growth
          for (const wb::TownGrowth& g : wb::town_growths(sim)) {
            std::printf("  town %u growth %d/%d (recent %d), passengers in %lld out %lld, built %u%s%s, stations", g.id,
                        g.growth, g.growth_need, g.growth_recent, (long long)g.passengers_in,
                        (long long)g.passengers_out, g.built, g.blocked ? ", blocked" : "",
                        g.sites.empty() ? "" : ", a building site");
            if (g.hemmed_in) std::printf(" [hemmed in]");  // s3d-core-b
            for (uint32_t st : g.stations) std::printf(" %u", st);
            for (const wb::TownWant& tw2 : g.wants)
              std::printf("; %s %lld%s", wb::good_key(tw2.good), (long long)tw2.delivered, tw2.wanted ? " (wanted)" : "");
            std::printf("\n");
          }
      } else if (op == "mark") {  // 2a: the pace model's clock starts here
        mark_tick = sim.tick();
        std::printf("mark at tick %llu\n", (unsigned long long)mark_tick);
      } else if (op == "clock") {
        std::string label;
        std::getline(ss, label);
        const unsigned long long dt = sim.tick() - mark_tick;
        std::printf("clock %5.1f min (%llu ticks) after mark:%s | stock", double(dt) / (30.0 * 60.0), dt, label.c_str());
        for (const wb::GoodAmount& a : wb::stock(sim)) std::printf(" %lld %s", (long long)a.amount, wb::good_key(a.good));
        std::printf("\n");
      } else if (op == "sandbox") {  // 2a
        std::string v;
        ss >> v;
        run(wb::SetSandbox{v != "off" && v != "0"});
      } else if (op == "sidewhy") {
        unsigned id = 0;
        ss >> id;
        std::printf("%s", wb::detail::station_side_why(sim.state(), id).c_str());
      } else if (op == "sides") {  // 4a (s4a-core-e): each works' side for a plain station (the focus pairs facing)
        const wb::detail::State& st = sim.state();
        const wb::TurnFocus f = wb::turn_focus(sim);
        int bad = 0;
        for (const wb::detail::WorksData& wk : st.works) {
          uint32_t other = 0;
          if (wk.id == f.works) other = f.source;
          if (wk.id == f.source) other = f.works;
          if (wb::age_number(sim) < 2 && wk.id == st.start_camp) other = st.start_works;
          if (wb::age_number(sim) < 2 && wk.id == st.start_works) other = st.start_camp;
          wb::TileXY to{};
          if (const wb::detail::WorksData* o = st.find_works(other))
            to = {o->tile.x + o->w() / 2, o->tile.y + o->h() / 2};
          const wb::StationSide sd = wb::works_station_side(sim, wk.id, other ? &to : nullptr);
          if (!sd.ok) ++bad;
          std::printf("side: works %u %s at %d %d%s: %s", wk.id, wb::works_kind_info(wb::WorksKind(wk.kind)).key, wk.tile.x,
                      wk.tile.y, other ? " (facing its pair)" : "", sd.ok ? "ok" : "NONE");
          if (sd.ok) std::printf(" %d %d - %d %d %s", sd.a.x, sd.a.y, sd.b.x, sd.b.y, sd.axis == wb::Axis::X ? "x" : "y");
          std::printf("\n");
        }
        std::printf("sides: %d without, %u dressed by the map maker\n", bad, st.sides_dressed);
      } else if (op == "works" || op == "unworks") {
        int x = 0, y = 0;
        if (op == "works" && !(ss >> x >> y)) {  // a bare `works`: list them
          for (const wb::WorksView& wv : wb::works(sim)) {
            std::printf("works %u %s at %d %d (%dx%d, level %d): in", wv.id, wb::works_kind_info(wv.kind).key, wv.tile.x,
                        wv.tile.y, wv.w, wv.h, wv.level);
            for (const wb::GoodAmount& a : wv.input) std::printf(" %lld %s", (long long)a.amount, wb::good_key(a.good));
            std::printf(", pile");
            for (const wb::GoodAmount& a : wv.output) std::printf(" %lld %s", (long long)a.amount, wb::good_key(a.good));
            std::printf(", made %lld%s, stations", (long long)wv.made, wv.working ? " (working)" : "");
            for (uint32_t st : wv.stations) std::printf(" %u", st);
            if (wv.locked_by) std::printf(", asleep until node %u", wv.locked_by);
            if (!wv.founded && !wb::works_kind_info(wv.kind).source) std::printf(", of the map (age %d)", int(wv.placed_age));
            if (wv.quiet) std::printf(", quiet");
            if (wv.served) std::printf(", served");
            for (wb::Good g : wv.lacks) std::printf(", lacks %s", wb::good_key(g));
            if (wv.stall != wb::Stall::None) std::printf(" [%s]", wb::stall_key(wv.stall));
            std::printf("\n");
          }
          continue;
        }
        if (op == "unworks") {
          ss >> x >> y;
          run(wb::RemoveWorks{{x, y}});
        } else {
          std::string kind, turned;
          ss >> kind >> turned;
          wb::WorksKind wk = wb::WorksKind::Sawmill;
          for (int q = 0; q < wb::kWorksKindCount; ++q)
            if (kind == wb::works_kind_info(wb::WorksKind(q)).key) wk = wb::WorksKind(q);
          run(wb::BuildWorks{{x, y}, wk, turned == "turned"});
        }
      } else if (op == "select") {
        unsigned n = 0;
        ss >> n;
        run(wb::SelectNode{n});
      } else if (op == "asksreport") {  // 3d: the ask measures since `set askwatch 1`
        std::printf("asksreport: %lld minutes; something to decide in %lld; two or more open asks in %lld; the longest "
                    "stretch with nothing to decide %lld minutes (from minute %lld); the model served an ask %lld times, "
                    "%lld of them choosing among two or more; asks met %lld\n",
                    ask_minutes, ask_decide, ask_two, ask_longest, ask_longest_from, ask_picks, ask_choices,
                    (long long)wb::asks_met(sim));
      } else if (op == "asks") {  // 3d: the open asks, each town's room
        std::printf("asks met %lld (this age %lld), askable:", (long long)wb::asks_met(sim),
                    (long long)wb::asks_met_this_age(sim));
        for (wb::Good g : wb::askable_goods(sim)) std::printf(" %s", wb::good_key(g));
        std::printf("\n");
        for (const wb::AskView& a : wb::asks(sim)) {
          wb::TownGrowth tg;
          wb::town_growth(sim, a.town, tg);
          std::printf("  ask %u \"%s\" #%u: %d of %d %s, +%d houses%s%s; houses %u room %u, %zu station(s), %zu train(s)\n",
                      a.town, tg.name.c_str(), a.number, a.come, a.amount, wb::good_key(a.good), a.gift,
                      a.invitation ? " (invitation)" : "", a.waits ? " WAITS" : "", tg.houses, tg.room,
                      a.stations.size(), a.trains.size());
        }
      } else if (op == "stock") {
        std::printf("stock:");
        for (const wb::GoodAmount& a : wb::stock(sim)) std::printf(" %lld %s", (long long)a.amount, wb::good_key(a.good));
        std::printf("\n");
      } else if (op == "goods") {
        unsigned st = 0;
        ss >> st;
        const wb::StationGoods g = wb::station_goods(sim, st);
        std::printf("station %u: waiting", st);
        for (const wb::GoodAmount& a : g.waiting) std::printf(" %lld %s", (long long)a.amount, wb::good_key(a.good));
        std::printf("; reaches");
        for (uint32_t wid : g.reaches) std::printf(" %u", wid);
        std::printf("; gives");
        for (wb::Good x : g.gives) std::printf(" %s", wb::good_key(x));
        std::printf("; takes");
        for (wb::Good x : g.takes) std::printf(" %s", wb::good_key(x));
        std::printf("\n");
      } else if (op == "follow") {  // 4a: follow <train> <ticks> <every>: its speed, tile, slope, state, fuel, load
        unsigned id = 0;
        long long n = 0, every = 30;
        ss >> id >> n >> every;
        if (every < 1) every = 1;
        for (long long k = 0; k <= n; ++k) {
          if (k % every == 0 || k == n) {
            const std::vector<wb::TrainInfo> all = sim.trains();
            const wb::TrainInfo* ti = nullptr;
            for (const wb::TrainInfo& t : all)
              if (t.id == id) ti = &t;
            if (!ti) { std::printf("follow: train %u gone\n", id); break; }
            const wb::TileXY ht = ti->head_tile;
            const wb::TrainFuel tf = wb::train_fuel(sim, id);
            int load = 0;
            for (const wb::VehicleLoad& v : wb::train_cargo(sim, id).vehicles) load += v.amount;
            const long long kmh = (long long)ti->speed * 36 * 16 * 30 / (wb::kTrackUnit * 10LL);
            std::printf("follow %llu: train %u at %d %d (corners %d %d %d %d) %lld km/h (top %d, %d kW, %d t) %s st %u%s%s%s "
                        "load %d, order %d\n",
                        (unsigned long long)sim.tick(), id, ht.x, ht.y, sim.corner_height(ht, wb::Corner(0)),
                        sim.corner_height(ht, wb::Corner(1)), sim.corner_height(ht, wb::Corner(2)),
                        sim.corner_height(ht, wb::Corner(3)), kmh, ti->top_speed_kmh, ti->power_kw, ti->weight_t,
                        wb::train_status_key(ti->status.key), ti->status.station, ti->standing ? " standing" : "",
                        tf.crawling ? " CRAWLING" : "", ti->lost ? " LOST" : "", load, ti->current_order);
          }
          if (k < n) tick1();
        }
      } else if (op == "cargo") {
        unsigned id = 0;
        ss >> id;
        const wb::TrainCargo c = wb::train_cargo(sim, id);
        std::printf("train %u:", id);
        for (const wb::VehicleLoad& v : c.vehicles)
          if (v.carries) std::printf(" %d/%d %s", v.amount, v.capacity, wb::good_key(v.good));
        std::printf("%s%s%s\n", c.unloading ? " (unloading)" : "", c.loading ? " (loading)" : "",
                    c.waiting_full_load ? " (waiting for a full load)" : "");
      } else if (op == "research") {
        const char* names[4] = {"later", "waiting", "selected", "open"};
        for (const wb::NodeView& n : wb::research_nodes(sim)) {
          std::printf("node %u %s: %s", n.id, n.key, names[uint8_t(n.state) & 3]);
          for (const wb::DeedView& d : n.deeds)
            std::printf(" | %s%s%s %lld/%lld%s", wb::deed_key(d.kind), d.kind == wb::DeedKind::Made ? " " : "",
                        d.kind == wb::DeedKind::Made ? wb::good_key(d.good) : "", (long long)d.progress,
                        (long long)d.target, d.done ? " done" : "");
          std::printf("\n");
        }
      } else if (op == "events") {
        for (const wb::ChainEvent& e : wb::chain_events(sim, 0))
          std::printf("event %llu at tick %llu: kind %d good %s station %u works %u node %u train %u\n",
                      (unsigned long long)e.seq, (unsigned long long)e.tick, int(e.kind), wb::good_key(e.good),
                      e.station, e.works, e.node, e.train);
      } else if (op == "untilstock" || op == "untilnode" || op == "untilload") {
        std::string a1;
        long long n = 0;
        int maxt = 0, k = 0;
        ss >> a1;
        if (op != "untilnode") ss >> n;
        ss >> maxt;
        wb::Good g = wb::Good::Logs;
        for (int q = 0; q < wb::kGoodCount; ++q)
          if (a1 == wb::good_key(wb::Good(q))) g = wb::Good(q);
        auto reached = [&]() {
          if (op == "untilstock") return wb::stock(sim, g) >= n;
          if (op == "untilnode") {
            wb::NodeView nv;
            return wb::research_node(sim, unsigned(std::atoi(a1.c_str())), nv) && nv.state == wb::NodeState::Open;
          }
          long long have = 0;
          for (const wb::VehicleLoad& v : wb::train_cargo(sim, unsigned(std::atoi(a1.c_str()))).vehicles) have += v.amount;
          return have >= n;
        };
        while (k < maxt && !reached()) {
          tick1();
          ++k;
        }
        const bool ok = reached();
        std::printf("%-10s %s %lld %s after %d ticks\n", op.c_str(), a1.c_str(), n, ok ? "reached" : "NOT REACHED", k);
        if (!ok) ++failed;
      } else if (op == "fuel") {  // 2b: the coal, the engines, each burning train; 4a: diesel too
        const wb::FuelView f = wb::fuel(sim);
        std::printf("fuel: coal %lld, engines %d, crawling %d, burnt recently %d, loaded recently %d, minutes left %d%s%s\n",
                    (long long)f.coal, f.engines, f.crawling, f.burnt_recent, f.loaded_recent, f.minutes_left,
                    f.low ? ", low" : "", f.out ? ", out" : "");
        if (wb::age_number(sim) >= 3) {
          const wb::FuelView d = wb::fuel(sim, wb::Fuel::Diesel);
          std::printf("fuel: diesel %lld, engines %d, crawling %d, burnt recently %d, made recently %d, minutes left %d%s%s\n",
                      (long long)d.stock, d.engines, d.crawling, d.burnt_recent, d.loaded_recent, d.minutes_left,
                      d.low ? ", low" : "", d.out ? ", out" : "");
        }
        for (const wb::TrainInfo& ti : sim.trains()) {
          const wb::TrainFuel tf = wb::train_fuel(sim, ti.id);
          if (tf.burns)
            std::printf("  train %u: %d %s a minute%s, burnt %lld%s\n", ti.id, tf.per_minute, wb::good_key(tf.good),
                        tf.in_steam ? "" : " (not in steam)", (long long)tf.burnt, tf.crawling ? ", crawling" : "");
        }
      } else if (op == "townpoints") {  // 2b, probing only (not a rule): townpoints <town, 0: all> <points>
        unsigned id = 0;
        int pts = 0;
        ss >> id >> pts;
        wb::detail::State& rs = const_cast<wb::detail::State&>(sim.state());
        for (const wb::Town& tw : sim.towns())
          if (!id || tw.id == id) wb::detail::town_points(rs, tw.id, pts);
      } else if (op == "people") {  // 2b: people <station>
        unsigned st = 0;
        ss >> st;
        const wb::StationPeople pp = wb::station_people(sim, st);
        std::printf("station %u: town %u, %d houses in reach, %d passengers a minute, %d waiting (cap %d)\n", st,
                    pp.town, pp.houses, pp.per_minute, pp.waiting, pp.cap);
      } else if (op == "strip") {  // 2b: the stock strip
        std::printf("strip:");
        for (const wb::StripChip& c : wb::stock_strip(sim))
          std::printf(" %lld %s%s%s", (long long)c.amount, wb::good_key(c.good), c.locked_by ? " (locked)" : "",
                      c.low ? " (low)" : "");
        std::printf("\n");
      } else if (op == "untilmade" || op == "untilhouses") {
        // 2b: untilmade good N maxticks (made, loaded or carried since the game began);
        //     untilhouses town N maxticks (town 0: the largest)
        std::string a1;
        long long n = 0;
        int maxt = 0, k = 0;
        ss >> a1 >> n >> maxt;
        wb::Good g = wb::Good::Logs;
        for (int q = 0; q < wb::kGoodCount; ++q)
          if (a1 == wb::good_key(wb::Good(q))) g = wb::Good(q);
        auto reached = [&]() {
          if (op == "untilmade") return wb::age_totals(sim).made[size_t(g)] >= n;
          const unsigned id = unsigned(std::atoi(a1.c_str()));
          for (const wb::Town& tw : sim.towns())
            if ((!id || tw.id == id) && (long long)tw.houses >= n) return true;
          return false;
        };
        while (k < maxt && !reached()) {
          tick1();
          ++k;
        }
        const bool ok = reached();
        std::printf("%-10s %s %lld %s after %d ticks\n", op.c_str(), a1.c_str(), n, ok ? "reached" : "NOT REACHED", k);
        if (!ok) ++failed;
      } else if (op == "chainsite") {
        unsigned only = 0;
        ss >> only;
        const wbsites::ChainSite c = wbsites::chain_site(sim, only);
        if (!c.found) std::printf("chainsite: none\n");
        else {
          std::printf("chainsite: camp %u, line on row %d, camp station at x %d, mill station at x %d, depot %d %d\n",
                      c.camp, c.y, c.camp_station_x, c.mill_station_x, c.depot.x, c.depot.y);
          for (const std::string& l : c.lines) std::printf("  %s\n", l.c_str());
        }
      } else if (op == "feedsite") {  // 2a: feedsite camp works (a camp joined to an existing works)
        unsigned cid = 0, wid = 0;
        ss >> cid >> wid;
        const wbsites::LinkSite l = wbsites::feed_site(sim, cid, wid);
        if (!l.found) std::printf("feedsite: none\n");
        else {
          std::printf("feedsite: camp %u to works %u, stations at %d %d and %d %d, depot %d %d\n", cid, wid,
                      l.station_a.x, l.station_a.y, l.station_b.x, l.station_b.y, l.depot.x, l.depot.y);
          for (const std::string& x : l.lines) std::printf("  %s\n", x.c_str());
        }
      } else if (op == "linksite") {
        const wbsites::LinkSite l = wbsites::link_site(sim);
        if (!l.found) std::printf("linksite: none\n");
        else {
          std::printf("linksite: towns %u and %u, stations at %d %d and %d %d, depot %d %d\n", l.town_a, l.town_b,
                      l.station_a.x, l.station_a.y, l.station_b.x, l.station_b.y, l.depot.x, l.depot.y);
          for (const std::string& x : l.lines) std::printf("  %s\n", x.c_str());
        }
      } else if (op == "route") {  // 2b: route <anchor> <anchor> (w<works>, t<town>:<min houses>, p<x>,<y>)
        std::string sa, sb;
        ss >> sa >> sb;
        wbsites::Anchor A, B;
        if (!wbsites::parse_anchor(sa, A) || !wbsites::parse_anchor(sb, B)) {
          std::printf("line %d: route w<id>|t<id>:<min>|p<x>,<y> twice\n", lineno);
          ++failed;
          continue;
        }
        std::string fit_s, fit_kind;
        int fit = -1;
        if (ss >> fit_s >> fit_kind)  // route A B fit <works kind>: room for that works by station B
          for (int q = 0; q < wb::kWorksKindCount; ++q)
            if (fit_kind == wb::works_kind_info(wb::WorksKind(q)).key) fit = q;
        const wbsites::LinkSite l = wbsites::route_site(sim, A, B, fit);
        if (!l.found) std::printf("route %s %s: none\n", sa.c_str(), sb.c_str());
        else {
          std::printf("route %s %s: stations at %d %d and %d %d, depot %d %d\n", sa.c_str(), sb.c_str(), l.station_a.x,
                      l.station_a.y, l.station_b.x, l.station_b.y, l.depot.x, l.depot.y);
          for (const std::string& x : l.lines) std::printf("  %s\n", x.c_str());
        }
      } else if (op == "home") {
        // 2b: home: where a player would start: the camp with towns, another camp, a pit and a mine nearest (the sum
        // of the distances to its two nearest towns and its nearest other camp, pit and mine). Sets the focus that
        // "nearest" anchors measure from.
        const std::vector<wb::WorksView> all = wb::works(sim);
        long best = -1;
        if (const uint32_t sc = wb::start_camp(sim)) {  // 3b: a works map: the core's start camp (rule 25)
          wb::WorksView cv;
          if (wb::works_view(sim, sc, cv)) best = 0, focus = cv.tile;
        }
        for (const wb::WorksView& c : all) {
          if (best == 0) break;
          if (c.kind != wb::WorksKind::Camp) continue;
          auto dist = [&](wb::TileXY t) { return long(std::max(std::abs(t.x - c.tile.x), std::abs(t.y - c.tile.y))); };
          std::vector<long> towns;
          for (const wb::Town& tw : sim.towns()) towns.push_back(dist(tw.centre));
          std::sort(towns.begin(), towns.end());
          long score = (towns.size() > 0 ? towns[0] : 60) + (towns.size() > 1 ? towns[1] : 60);
          for (wb::WorksKind k : {wb::WorksKind::Camp, wb::WorksKind::CoalPit, wb::WorksKind::OreMine}) {
            long near = 200;
            for (const wb::WorksView& o : all)
              if (o.kind == k && o.id != c.id) near = std::min(near, dist(o.tile));
            score += near;
          }
          // not in a corner of the map: a start needs room on every side
          const int edge = std::min({c.tile.x, c.tile.y, sim.width() - 1 - c.tile.x, sim.height() - 1 - c.tile.y});
          if (edge < 24) score += 2 * (24 - edge);
          if (best < 0 || score < best) best = score, focus = c.tile;
        }
        std::printf("home: camp at %d %d\n", focus.x, focus.y);
      } else if (op == "focus") {
        ss >> focus.x >> focus.y;
      } else if (op == "fuelwatch") {  // s4a-core-h: fuelwatch <ticks>: play on; fails if the fuel runs dry or a train crawls
        long long n = 0;
        ss >> n;
        const wb::FuelView f0 = wb::fuel(sim);
        long long lo = f0.coal, made0 = 0;
        for (const wb::GoodAmount& a : wb::stock(sim)) (void)a;
        bool dry = false;
        int crawl = 0;
        for (long long k = 0; k < n; ++k) {
          tick1();
          if (k % 30) continue;
          const wb::FuelView f = wb::fuel(sim);
          lo = std::min(lo, (long long)f.coal);
          dry = dry || f.out;
          int c = f.crawling;
          if (wb::age_number(sim) >= 3) {
            const wb::FuelView fd = wb::fuel(sim, wb::Fuel::Diesel);
            dry = dry || fd.out;
            c += fd.crawling;
          }
          crawl = std::max(crawl, c);
        }
        (void)made0;
        const wb::FuelView f1 = wb::fuel(sim);
        std::printf("fuelwatch: %lld ticks to tick %llu: coal %lld, lowest %lld, end %lld, engines %d, burnt recently %d, "
                    "loaded recently %d%s, %d trains crawling at most\n", n, (unsigned long long)sim.tick(),
                    (long long)f0.coal, lo, (long long)f1.coal, f1.engines, f1.burnt_recent, f1.loaded_recent,
                    dry ? ", RAN DRY" : ", never dry", crawl);
        if (dry || crawl) {
          std::printf("line %d: fuelwatch failed\n", lineno);
          ++failed;
        }
      } else if (op == "curetroubles") {  // 4a: cure every train in trouble as a player would (s4a-core-f: cure_one)
        for (const wb::TrainInfo& ti : sim.trains()) cure_one(sim, ti, "curetroubles");
      } else if (op == "playcheck") {  // 4a (s4a-core-f): playcheck <save> [<gate node>]
        std::string f;
        unsigned gate = 0;
        ss >> f >> gate;
        std::ifstream i2(f, std::ios::binary);
        const std::vector<uint8_t> b((std::istreambuf_iterator<char>(i2)), std::istreambuf_iterator<char>());
        failed += play_check(b, gate);
      } else if (op == "troubles") {  // 4a: every train in trouble (rule 21), as the game tells it
        int n = 0;
        for (const wb::TrainInfo& ti : sim.trains()) {
          const std::string tr = trouble_of(ti);
          if (tr.empty()) continue;
          ++n;
          std::string orders;
          for (const wb::Order& o : sim.orders(ti.id)) orders += " " + std::to_string(o.target);
          std::printf("trouble: train %u: %s (orders%s)\n", ti.id, tr.c_str(), orders.c_str());
        }
        std::printf("troubles: %d\n", n);
      } else if (op == "focusturn") {  // 4a: the focus on the turn's focus works (turn_focus)
        const wb::TurnFocus tf = wb::turn_focus(sim);
        wb::WorksView fv;
        if (tf.works && wb::works_view(sim, tf.works, fv)) focus = {fv.tile.x + fv.w / 2, fv.tile.y + fv.h / 2};
        std::printf("focus %d %d\n", focus.x, focus.y);
      } else if (op == "focusline") {  // 3b: the focus on the current line's second station (its works' end)
        if (line_b && !sim.station_tiles(line_b).empty()) focus = sim.station_tiles(line_b).front();
        std::printf("focus %d %d\n", focus.x, focus.y);
      } else if (op == "focusworks") {  // 3: focusworks <kind>: the focus on the busiest works of that kind
        std::string kind;
        ss >> kind;
        long long best = -1;
        for (const wb::WorksView& wv : wb::works(sim))  // (none made yet: the first by id, a pass's first)
          if (kind == wb::works_kind_info(wv.kind).key && (long long)wv.made > best)
            best = (long long)wv.made, focus = {wv.tile.x + wv.w / 2, wv.tile.y + wv.h / 2};
        std::printf("focus %d %d\n", focus.x, focus.y);
      } else if (op == "nodetimes") {
        // round 2: each open node's minute after the mark with the strip's stock at that tick, and the most of each
        // good ever held (with its minute)
        std::vector<std::pair<uint64_t, unsigned>> order;
        for (const auto& [id, seen] : node_seen) order.push_back({seen.tick, id});
        std::sort(order.begin(), order.end());
        for (const auto& [tk, id] : order) {
          wb::NodeView nv;
          wb::research_node(sim, id, nv);
          std::printf("node %5.1f min %-28s |", double(tk - std::min(tk, mark_tick)) / 1800.0, nv.name);
          for (const wb::StripChip& c : node_seen[id].strip) std::printf(" %lld %s", (long long)c.amount, wb::good_key(c.good));
          std::printf("\n");
        }
        for (const auto& [g, pk] : peak)
          std::printf("most %s held: %lld at %.1f min\n", wb::good_key(wb::Good(g)), pk.first,
                      double(pk.second - std::min(pk.second, mark_tick)) / 1800.0);
      } else if (op == "untilany") {  // 2b: untilany <maxticks> <node>...: until one of them is open and not done yet
        int maxt = 0, k2 = 0;
        ss >> maxt;
        std::vector<unsigned> ids;
        unsigned id = 0;
        while (ss >> id) ids.push_back(id);
        auto any = [&]() {
          for (unsigned n : ids) {
            wb::NodeView nv;
            if (!handled.count(n) && wb::research_node(sim, n, nv) && nv.state == wb::NodeState::Open) return true;
          }
          return false;
        };
        // every listed node handled already (two opened within one block's steps): nothing to wait for
        bool left = false;
        for (unsigned n : ids) left = left || !handled.count(n);
        while (left && k2 < maxt && !any()) {
          tick1();
          ++k2;
        }
        if (left && !any()) {
          std::printf("untilany NOT REACHED after %d ticks\n", k2);
          ++failed;
        }
      } else if (op == "paths") {  // round 2: paths on|off
        std::string v;
        ss >> v;
        use_paths = v != "off" && v != "0";
      } else if (op == "linestop" || op == "linestart") {
        // round 2: linestop <name> / linestart <name>: that line's train is stopped or started (nothing when there is
        // no such line): a player holding back the timber for a town while he saves for something
        std::string name;
        ss >> name;
        if (line_names.count(name)) {
          const uint32_t tid = lines[size_t(line_names[name] - 1)].train;
          if (tid && sim.train(tid).id) sim.exec(wb::StartStopTrain{tid, op == "linestop"});
        }
      } else if (op == "nameline") {  // round 2: nameline <name>: the current line gets a name for `useline`
        std::string name;
        ss >> name;
        if (cur_line >= 0 && line_depot) line_names[name] = cur_line + 1;  // not after a routebuild that found nothing
      } else if (op == "useline") {  // 2b: useline <n or name>: that line built by routebuild becomes the current one
        std::string which;
        ss >> which;
        int n = line_names.count(which) ? line_names[which] : std::atoi(which.c_str());
        if (n < 1 || n > int(lines.size())) {
          std::printf("line %d: there is no line %d\n", lineno, n);
          ++failed;
          continue;
        }
        cur_line = n - 1;
        line_a = lines[size_t(cur_line)].a, line_b = lines[size_t(cur_line)].b, line_depot = lines[size_t(cur_line)].depot;
      } else if (op == "routebuild") {
        // 2b: routebuild <anchor> <anchor> [fit <works kind>]: find a line between two anchors and build it; it becomes
        // the current line. Anchors: w<works id>, t<town id>:<min houses in reach>, p<x>,<y>, and by nearness to the
        // focus: c (the nearest camp no station reaches; c2 the second nearest), k (coal pit), m (ore mine),
        // T<n>:<min> (the n-th nearest town), W<kind> (the nearest works of that kind), a<tiles> (a place about that
        // far from the first anchor, towards the focus first). Alternatives for the second anchor: `Wsawmill|a16`.
        // `fit <kind>`: room for that works by the second station (only for a place; it is not built).
        std::string sa, sb, fit_s, fit_kind;
        ss >> sa >> sb;
        int fit = -1;
        if (ss >> fit_s >> fit_kind)
          for (int q = 0; q < wb::kWorksKindCount; ++q)
            if (fit_kind == wb::works_kind_info(wb::WorksKind(q)).key) fit = q;
        // 3b: the R anchor reads the current line (the last one built; a failed routebuild does not change it)
        const uint32_t was_a = cur_line >= 0 ? lines[size_t(cur_line)].a : 0, was_b = cur_line >= 0 ? lines[size_t(cur_line)].b : 0;
        line_a = line_b = line_depot = 0;
        auto cheb = [](wb::TileXY a, wb::TileXY b) { return std::max(std::abs(a.x - b.x), std::abs(a.y - b.y)); };
        auto centre = [&](const wbsites::Anchor& a) {
          wb::TileXY t{a.x, a.y};
          wb::WorksView wv;
          if (a.kind == 'w' && wb::works_view(sim, a.id, wv)) t = {wv.tile.x + wv.w / 2, wv.tile.y + wv.h / 2};
          if (a.kind == 't' && sim.town(a.id)) t = sim.town(a.id)->centre;
          return t;
        };
        // the candidates a spec stands for, nearest the reference first
        auto resolve = [&](const std::string& spec, wb::TileXY ref, bool& ok) {
          std::vector<wbsites::Anchor> out;
          ok = true;
          if (spec.empty()) {
            ok = false;
            return out;
          }
          const char k = spec[0];
          if (k == 'R' || k == 'Z' || k == 'F' || k == 'N') {
            // 3b (works on the map): R<kind> the works of that kind a station of the current line reaches; Z<kind> the
            // quiet ones (nobody has fed them); F<kind>[:n] the fed ones (n: the n-th nearest only); nearest first
            const size_t colon = spec.find(':');
            const std::string key = spec.substr(1, colon == std::string::npos ? std::string::npos : colon - 1);
            const int nth = colon == std::string::npos ? 0 : std::atoi(spec.c_str() + colon + 1);
            std::vector<std::pair<int, uint32_t>> v;
            for (const wb::WorksView& w : wb::works(sim)) {
              if (key != wb::works_kind_info(w.kind).key) continue;
              bool in = false;
              if (k == 'R')
                for (uint32_t st : w.stations) in = in || (st && (st == was_a || st == was_b));
              if (k == 'Z') in = w.quiet;
              if (k == 'F') in = !w.quiet;
              if (k == 'N') in = coal_starved(w);  // a station, and no coal train calls there
              if (in) v.push_back({cheb(w.tile, ref), w.id});
            }
            std::sort(v.begin(), v.end());
            for (size_t q = 0; q < v.size(); ++q) {
              if (nth && q + 1 != size_t(nth)) continue;
              wbsites::Anchor a;
              a.kind = 'w';
              a.id = v[q].second;
              out.push_back(a);
            }
          } else if (k == 'c' || k == 'k' || k == 'm' || k == 'W' || k == 'y' || k == 'K' || k == 'o' || k == 'Y' ||
                     k == 'M') {
            // 3d: M, the nearest ore mine whether a station reaches it or not (as K)
            // 4a: o, the nearest oil well no station reaches  // 3: y, the nearest clay pit no station reaches
            // 3b: K, the nearest coal pit whether a station reaches it or not (a works map: sources share)
            wb::WorksKind kind = k == 'c' ? wb::WorksKind::Camp : k == 'o' ? wb::WorksKind::OilWell
                                 : k == 'Y' ? wb::WorksKind::ClayPit  // 4a: Y, the nearest clay pit, station or not
                                 : (k == 'k' || k == 'K') ? wb::WorksKind::CoalPit
                                 : k == 'y' ? wb::WorksKind::ClayPit : wb::WorksKind::OreMine;
            const size_t hash_at = spec.find(':');  // W<kind>:<n>: the n-th nearest works of that kind only
            const std::string wkey = spec.substr(1, hash_at == std::string::npos ? std::string::npos : hash_at - 1);
            if (k == 'W')
              for (int q = 0; q < wb::kWorksKindCount; ++q)
                if (wkey == wb::works_kind_info(wb::WorksKind(q)).key) kind = wb::WorksKind(q);
            std::vector<std::pair<int, uint32_t>> v;
            const bool newest = k == 'W' && spec == "Wlast";  // the works placed last
            for (const wb::WorksView& w : wb::works(sim)) {
              if (newest) {
                if (!wb::works_kind_info(w.kind).source) v.assign(1, {0, w.id});
                continue;
              }
              if (w.kind == kind && (k == 'W' || k == 'K' || k == 'Y' || k == 'M' || w.stations.empty()))
                v.push_back({cheb(w.tile, ref), w.id});
            }
            std::sort(v.begin(), v.end());
            const int nth = k == 'W' && hash_at != std::string::npos ? std::atoi(spec.c_str() + hash_at + 1) : 0;
            const int skip = k == 'W' ? std::max(0, nth - 1) : std::max(0, std::atoi(spec.c_str() + 1) - 1);
            for (size_t q = size_t(skip); q < v.size() && (!nth || q == size_t(skip)); ++q) {
              wbsites::Anchor a;
              a.kind = 'w';
              a.id = v[q].second;
              out.push_back(a);
            }
          } else if (k == 'T') {
            std::vector<std::pair<int, uint32_t>> v;  // towns are counted from the focus, whichever anchor this is
            const wb::TileXY home = focus.x >= 0 ? focus : ref;
            for (const wb::Town& tw : sim.towns()) v.push_back({cheb(tw.centre, home), tw.id});
            std::sort(v.begin(), v.end());
            const int n = std::max(1, std::atoi(spec.c_str() + 1));
            const size_t colon = spec.find(':');
            const int min = colon == std::string::npos ? 1 : std::atoi(spec.c_str() + colon + 1);
            if (size_t(n) <= v.size())
              for (int m = min; m >= 1; --m) {  // fewer houses in reach if it must be, one at a time
                wbsites::Anchor a;
                a.kind = 't';
                a.id = v[size_t(n) - 1].second;
                a.min = m;
                a.x = 1;  // one of a ladder of levels (see the pairing below)
                out.push_back(a);
              }
          } else if (k == 'Q') {
            // 3: Q<kind>: a works of that kind that has made something and no train takes from (no wagon for its good
            // calls at a station that reaches it), the busiest first
            std::vector<std::pair<long long, uint32_t>> v;
            const std::string key = spec.substr(1);
            for (const wb::WorksView& w : wb::works(sim)) {
              if (key != wb::works_kind_info(w.kind).key || w.output.empty()) continue;
              // no train with a wagon for what it makes calls at a station that reaches it
              bool taken = false;
              for (const wb::TrainInfo& ti : sim.trains()) {
                bool wagon = false;
                for (wb::VehicleKind vk : ti.vehicles) {
                  wb::Good g;
                  int32_t cap = 0;
                  wagon = wagon || (wb::vehicle_carries(sim, vk, g, cap) && g == w.output[0].good);
                }
                if (!wagon) continue;
                for (const wb::Order& o : sim.orders(ti.id))
                  taken = taken || (o.kind == wb::OrderKind::Station &&
                                    std::find(w.stations.begin(), w.stations.end(), o.target) != w.stations.end());
              }
              if (!taken) v.push_back({-(long long)w.made, w.id});
            }
            std::sort(v.begin(), v.end());
            for (const auto& [score, id] : v) {
              (void)score;
              wbsites::Anchor a;
              a.kind = 'w';
              a.id = id;
              out.push_back(a);
            }
          } else if (k == 'P' || k == 'L') {
            // 3: P<kind>: the works of that kind that has made most (the busiest); L<good>: the works that lacks that
            // good now (an ironworks or steelworks short of it), nearest first
            std::vector<std::pair<long long, uint32_t>> v;
            const size_t kc = spec.find(':');  // L<good>:<kind>: only works of that kind
            const std::string key = spec.substr(1, kc == std::string::npos ? std::string::npos : kc - 1);
            const std::string only = kc == std::string::npos ? "" : spec.substr(kc + 1);
            for (const wb::WorksView& w : wb::works(sim)) {
              if (k == 'P' && key == wb::works_kind_info(w.kind).key) v.push_back({-(long long)w.made, w.id});
              if (k == 'L' && (only.empty() || only == wb::works_kind_info(w.kind).key))
                for (wb::Good g : w.lacks)
                  if (key == wb::good_key(g)) v.push_back({cheb(w.tile, ref), w.id});
            }
            std::sort(v.begin(), v.end());
            if (k == 'P' && v.size() > 1) v.resize(1);  // the busiest alone (a quiet one is never what is meant)
            for (const auto& [score, id] : v) {
              (void)score;
              wbsites::Anchor a;
              a.kind = 'w';
              a.id = id;
              out.push_back(a);
            }
          } else if (k == 'G' || k == 'U' || k == 'S' || k == 'V' || k == 'H' || k == 'X') {
            // 3: towns by service: G:<min> the largest served town that is not a city (then the next), U:<min> the
            // towns no passenger has reached yet, S:<min> the served towns; U and S nearest the reference first
            std::vector<std::pair<long long, uint32_t>> v;
            for (const wb::TownGrowth& g : wb::town_growths(sim)) {
              const bool served = g.passengers_in > 0;
              const wb::Town* t = sim.town(g.id);
              if (!t) continue;
              if (k == 'G' && served && g.houses < wb::kCityHouses) v.push_back({-(long long)g.houses, g.id});
              // 4a: H, the largest served town under Modern towns' size
              if (k == 'H' && served && g.houses < uint32_t(wb::kDeedModernHouses)) v.push_back({-(long long)g.houses, g.id});
              if (k == 'U' && !served && g.stations.empty()) v.push_back({cheb(t->centre, ref), g.id});
              if (k == 'S' && served) v.push_back({cheb(t->centre, ref), g.id});
              if (k == 'V' && !served) v.push_back({cheb(t->centre, ref), g.id});  // 3b: U, station or not
              if (k == 'X' && !served) v.push_back({-(long long)g.houses, g.id});  // 3d: X, V the biggest first
            }
            std::sort(v.begin(), v.end());
            const size_t colon = spec.find(':');
            const int min = colon == std::string::npos ? 1 : std::atoi(spec.c_str() + colon + 1);
            for (const auto& [score, id] : v) {
              (void)score;
              for (int m = min; m >= 1; --m) {
                wbsites::Anchor a;
                a.kind = 't';
                a.id = id;
                a.min = m;
                out.push_back(a);
              }
            }
          } else if (k == 'A' || k == 'B') {
            // 3d: A[<good>]:<min>: the towns with an open ask (of that good) no train brings to yet: a served town's
            // first, then the invitation; the least still to come first, then the nearest the reference.
            // B[<good>]:<min>: the same towns, while no served town is a city (the gate's "a served city"; s3d-core-b:
            // on a demand map a town a station serves) the ones passengers come to first (a blocked or hemmed-in one
            // after the others), the biggest first (a player who wants a city for the gate); as A once one is
            const size_t colon = spec.find(':');
            // the towns passengers come to first (they grow on two counts: the quicker city), a blocked or hemmed-in
            // one (no plot, no street) after the others
            std::map<uint32_t, int64_t> pin;
            for (const wb::TownGrowth& g : wb::town_growths(sim))
              pin[g.id] = g.passengers_in <= 0 ? 0 : g.blocked || g.hemmed_in ? 1 : 2;
            bool city = false;  // s3d-core-b: served as the deed counts it (deed_served)
            for (const wb::TownGrowth& g : wb::town_growths(sim))
              city = city || (deed_served(sim, g) && g.houses >= uint32_t(wb::kCityHouses));
            const std::string gk = spec.substr(1, colon == std::string::npos ? std::string::npos : colon - 1);
            const int min = colon == std::string::npos ? 1 : std::atoi(spec.c_str() + colon + 1);
            std::vector<std::pair<std::pair<int, long long>, uint32_t>> v;
            for (const wb::AskView& a : wb::asks(sim)) {
              if (!a.trains.empty() || (!gk.empty() && gk != wb::good_key(a.good))) continue;
              const wb::Town* tw = sim.town(a.town);
              const long long big = k == 'B' && !city && tw
                                        ? ((2 - pin[a.town]) * 100000 + 100000 - (long long)tw->houses) * 100000
                                        : 0;
              v.push_back({{a.invitation ? 1 : 0, big + (long long)(a.amount - a.come) * 1000 + cheb(a.centre, ref)}, a.town});
            }
            std::sort(v.begin(), v.end());
            for (const auto& [score, id] : v) {
              (void)score;
              for (int m = min; m >= 1; --m) {
                wbsites::Anchor a;
                a.kind = 't';
                a.id = id;
                a.min = m;
                out.push_back(a);
              }
            }
          } else if (k == 'a') {
            wbsites::Anchor a;  // a marker: the places are worked out once the first anchor is known
            a.kind = 'a';
            a.min = std::max(6, std::atoi(spec.c_str() + 1));
            out.push_back(a);
          } else {
            wbsites::Anchor a;
            ok = wbsites::parse_anchor(spec, a);
            if (ok) out.push_back(a);
          }
          return out;
        };
        const wb::TileXY ref = focus.x >= 0 ? focus : wb::TileXY{sim.width() / 2, sim.height() / 2};
        bool ok_a = true;
        const std::vector<wbsites::Anchor> as = resolve(sa, ref, ok_a);
        std::vector<std::string> alts;  // the second anchor's alternatives, split at '|'
        for (size_t at = 0; at <= sb.size();) {
          const size_t bar = sb.find('|', at);
          alts.push_back(sb.substr(at, bar == std::string::npos ? std::string::npos : bar - at));
          if (bar == std::string::npos) break;
          at = bar + 1;
        }
        wbsites::LinkSite l;
        bool bad = !ok_a || as.empty();
        // an L of track first, for every candidate; a way of any shape only when no candidate has an L
        for (int pass = 0; pass < (use_paths ? 2 : 1) && !l.found && !bad; ++pass)
        for (size_t qa = 0; qa < as.size() && !l.found && !bad; ++qa) {
          const wb::TileXY ca = centre(as[qa]);
          for (const std::string& alt : alts) {
            bool ok_b = true;
            std::vector<wbsites::Anchor> bs = resolve(alt, ca, ok_b);
            if (!ok_b) {
              bad = true;
              break;
            }
            if (!bs.empty() && bs[0].kind == 'a') {  // places about that far from the first anchor, nearest the focus first
              const int d0 = bs[0].min;
              std::vector<std::pair<int, wb::TileXY>> pts;
              for (int d : {d0, d0 + 4, d0 - 4, d0 + 8})
                for (int dy = -1; dy <= 1; ++dy)
                  for (int dx = -1; dx <= 1; ++dx) {
                    if (!dx || !dy) continue;  // an L of track wants both a row and a column
                    const wb::TileXY pt{ca.x + dx * d, ca.y + dy * (d * 2 / 3)};
                    if (pt.x < 8 || pt.y < 8 || pt.x > sim.width() - 9 || pt.y > sim.height() - 9) continue;
                    pts.push_back({cheb(pt, ref) * 4 + int(pts.size()), pt});
                  }
              std::sort(pts.begin(), pts.end(), [](const auto& x, const auto& y) { return x.first < y.first; });
              bs.clear();
              for (const auto& pp : pts) {
                wbsites::Anchor a;
                a.kind = 'p';
                a.x = pp.second.x, a.y = pp.second.y;
                bs.push_back(a);
              }
            }
            for (size_t qb = 0; qb < bs.size() && !l.found; ++qb) {
              // two towns: both ends give way together (6 and 6 houses, then 5 and 5, ...), never one end alone
              if (as[qa].kind == 't' && bs[qb].kind == 't' && as[qa].x == 1 && bs[qb].x == 1 && as[qa].min != bs[qb].min)
                continue;
              if (as[qa].kind == 'w' && bs[qb].kind == 'w' && as[qa].id == bs[qb].id) continue;
              if (as[qa].kind == 't' && bs[qb].kind == 't' && as[qa].id == bs[qb].id) continue;
              // two towns come down their ladder together: at each level an L, then a way of any shape, before
              // settling for fewer houses in reach
              const bool ladder = as[qa].kind == 't' && bs[qb].kind == 't' && as[qa].x == 1 && bs[qb].x == 1;
              if (pass == 1) {  // round 2: no L of track fits anywhere: a way of any shape over open land
                if (!ladder) l = wbsites::path_site(sim, as[qa], bs[qb], bs[qb].kind == 'p' ? fit : -1);
                continue;
              }
              l = wbsites::route_site(sim, as[qa], bs[qb], bs[qb].kind == 'p' ? fit : -1);
              if (!l.found) {  // the other way round: a station along the column at the first anchor
                l = wbsites::route_site(sim, bs[qb], as[qa], -1);
                if (l.found && bs[qb].kind == 'p' && fit >= 0) {  // room for the works by what is now the first station
                  wb::Sim f = sim;
                  f.exec(wb::SetSandbox{true});
                  for (const wb::Command& c : l.commands) f.exec(c);
                  wb::TileXY wat;
                  bool wturned = false;
                  if (!wbsites::works_site(f, wb::WorksKind(fit), f.station_at(l.station_a), wat, wturned)) l.found = false;
                }
                if (l.found) std::swap(l.station_a, l.station_b);  // first anchor's station first, as asked
              }
              if (!l.found && ladder && use_paths) l = wbsites::path_site(sim, as[qa], bs[qb], -1);
            }
            if (l.found) break;
          }
        }
        if (bad) {
          std::printf("line %d: routebuild: bad anchor (w<id>, t<id>:<min>, p<x>,<y>, c, k, m, T<n>:<min>, W<kind>, a<tiles>)\n", lineno);
          ++failed;
          route_ok = false;  // 3: (also an anchor that stands for nothing now)
          continue;
        }
        if (!l.found) {
          std::printf("line %d: routebuild %s %s: NONE\n", lineno, sa.c_str(), sb.c_str());
          ++failed;
          route_ok = false;
          continue;
        }
        route_ok = true;
        routed_now = true;
        bool all = true;
        for (const wb::Command& c : l.commands) {
          if (std::holds_alternative<wb::BuildWorks>(c)) continue;  // `fit` only makes sure there is room
          all = sim.exec(c).ok && all;
        }
        line_a = sim.station_at(l.station_a);
        line_b = sim.station_at(l.station_b);
        line_depot = sim.depot_at(l.depot);
        lines.push_back({line_a, line_b, line_depot, 0});
        cur_line = int(lines.size()) - 1;
        if (focus.x < 0) focus = sim.station_tiles(line_b).empty() ? l.station_b : sim.station_tiles(line_b).front();
        std::printf("routebuild %s %s: line %zu, stations %u and %u, depot %u%s\n", sa.c_str(), sb.c_str(), lines.size(),
                    line_a, line_b, line_depot, all ? "" : " (NOT ALL BUILT)");
        for (const std::string& x : l.lines)
          if (x.rfind("works", 0) != 0) std::printf("  %s\n", x.c_str());
        if (!all || !line_a || !line_b || !line_depot) ++failed;
      } else if (op == "lineworks") {
        // 2b: lineworks <kind>: place a works of that kind within reach of the current line's second station (its
        // first when there is no room there)
        std::string kind;
        ss >> kind;
        wb::WorksKind wk = wb::WorksKind::Sawmill;
        for (int q = 0; q < wb::kWorksKindCount; ++q)
          if (kind == wb::works_kind_info(wb::WorksKind(q)).key) wk = wb::WorksKind(q);
        bool there = false;  // the line's second station reaches one already: nothing to do
        for (uint32_t wid : wb::station_goods(sim, line_b).reaches) {
          wb::WorksView wv;
          there = there || (wb::works_view(sim, wid, wv) && wv.kind == wk);
        }
        if (there) {
          std::printf("lineworks %s: station %u reaches one already\n", kind.c_str(), line_b);
          last = wb::Outcome{};
          last.ok = true;
          continue;
        }
        wb::TileXY at;
        bool turned = false;
        if (!line_b || !(wbsites::works_site(sim, wk, line_b, at, turned) || wbsites::works_site(sim, wk, line_a, at, turned))) {
          std::printf("line %d: lineworks %s: NO ROOM\n", lineno, kind.c_str());
          ++failed;
          continue;
        }
        run(wb::BuildWorks{at, wk, turned});
        if (!last.ok) ++failed;
      } else if (op == "linetrain" || op == "lineswap") {
        // 2b: linetrain <engine> <wagon> <count> [full] [<wagon> <count>]: a train on the current line, from its first
        // station (a full load there when `full`) to its second. lineswap: the line's train goes to the depot and is
        // sold first (the new one takes its place).
        std::string es, ws, word;
        int n = 0;
        ss >> es >> ws >> n;
        wb::VehicleKind ek, wk;
        if (!parse_kind(es, ek) || !parse_kind(ws, wk) || !line_depot) {
          std::printf("line %d: %s <engine> <wagon> <count> [full] after a routebuild\n", lineno, op.c_str());
          ++failed;
          continue;
        }
        if (op == "lineswap" && !sim.test(wb::BuyVehicle{line_depot, ek}).ok) {  // never sell what cannot be replaced
          std::printf("line %d: lineswap %s: the new engine cannot be bought (%s); the train stays\n", lineno, es.c_str(),
                      wb::reason_key(sim.test(wb::BuyVehicle{line_depot, ek}).reason));
          ++failed;
          continue;
        }
        if (op == "lineswap" && cur_line >= 0 && lines[size_t(cur_line)].train) {
          const uint32_t old = lines[size_t(cur_line)].train;
          sim.exec(wb::SendToDepot{old});
          int k2 = 0;
          while (k2 < 12000 && !sim.train(old).depot) {
            tick1();
            ++k2;
          }
          if (!sim.exec(wb::SellVehicle{old, false}).ok) {
            if (!sim.train(old).depot) sim.exec(wb::SendToDepot{old});  // 3: cancelled: it goes on with its orders
            std::printf("line %d: lineswap: train %u did not reach its depot\n", lineno, old);
            ++failed;
            continue;
          }
        }
        const wb::Outcome be = sim.exec(wb::BuyVehicle{line_depot, ek});
        bool ok = be.ok;
        if (!ok) std::printf("  (the engine: %s)\n", wb::reason_key(be.reason));
        const uint32_t tid = be.train;
        // 3: wagons that cannot be had (a train longer than its age allows) are left off; the train runs with the rest
        bool more = ok;
        for (int q = 0; q < n && more; ++q) more = sim.exec(wb::BuyVehicle{line_depot, wk}).ok;
        bool full = false, full2 = false;
        while (ok && ss >> word) {
          if (word == "full") {
            full = true;
            continue;
          }
          if (word == "full2") {  // 3: a full load at the second station (a line built from the works to its source)
            full2 = true;
            continue;
          }
          wb::VehicleKind k2;
          int n2 = 0;
          if (!parse_kind(word, k2) || !(ss >> n2)) break;
          for (int q = 0; q < n2 && more; ++q) more = sim.exec(wb::BuyVehicle{line_depot, k2}).ok;
        }
        ok = ok && sim.exec(wb::AddOrder{tid, -1, wb::OrderKind::Station, line_a}).ok;
        if (ok && full) ok = sim.exec(wb::SetOrderFullLoad{tid, 0, true}).ok;
        ok = ok && sim.exec(wb::AddOrder{tid, -1, wb::OrderKind::Station, line_b}).ok;
        if (ok && full2) ok = sim.exec(wb::SetOrderFullLoad{tid, 1, true}).ok;
        ok = ok && sim.exec(wb::StartStopTrain{tid, false}).ok;
        if (cur_line >= 0) lines[size_t(cur_line)].train = tid;
        std::printf("%s %s: train %u between stations %u and %u%s\n", op.c_str(), es.c_str(), tid, line_a, line_b,
                    ok ? "" : " FAILED");
        if (!ok) ++failed;
      } else if (op == "soak") {
        // 2b: soak <game hours> <save every N ticks>: two copies of the game run side by side; one is saved and loaded
        // back every N ticks, the other never. Their hashes must agree at every save (determinism through saving).
        // Reports the save's size, the trains, crashes, crawls, the time taken and the process's peak memory.
        double hours = 1;
        int every = 9000;
        ss >> hours >> every;
        if (every < 1) every = 9000;
        const uint64_t total = uint64_t(hours * 3600.0 * wb::kTicksPerSecond);
        wb::Sim ref = sim;
        size_t first = 0, largest = 0, last_size = 0;
        int saves = 0, mismatches = 0, load_failures = 0;
        uint64_t crawl_ticks = 0;
        int most_running = 0;
        const double mem0 = peak_memory_mb();
        const auto t0 = std::chrono::steady_clock::now();
        for (uint64_t k = 1; k <= total; ++k) {
          sim.step();
          ref.step();
          if (k % 30 == 0) {
            int running = 0;
            for (const wb::TrainInfo& ti : sim.trains()) {
              if (ti.crawling) ++crawl_ticks;
              if (ti.has_engine && !ti.depot && !ti.stopped) ++running;
            }
            most_running = std::max(most_running, running);
          }
          if (k % uint64_t(every) != 0) continue;
          const std::vector<uint8_t> bytes = sim.save();
          wb::Sim back;
          if (!back.load(bytes)) {
            ++load_failures;
            continue;
          }
          sim = back;  // play on from the loaded game
          ++saves;
          last_size = bytes.size();
          if (!first) first = bytes.size();
          largest = std::max(largest, bytes.size());
          if (sim.state_hash() != ref.state_hash()) {
            if (!mismatches)
              std::printf("soak: the loaded game differs from the unsaved one at tick %llu\n",
                          (unsigned long long)sim.tick());
            ++mismatches;
          }
        }
        const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        int trains = 0, lost = 0;
        for (const wb::TrainInfo& ti : sim.trains()) {
          trains += ti.has_engine ? 1 : 0;
          lost += ti.lost ? 1 : 0;
        }
        uint32_t houses = 0;
        for (const wb::Town& tw : sim.towns()) houses += tw.houses;
        const wb::AgeTotals at = wb::age_totals(sim);
        std::printf("soak: %.1f game hours (%llu ticks), %d trains (%d under way at most), %d saves loaded back, "
                    "%d mismatches, %d load failures\n",
                    hours, (unsigned long long)total, trains, most_running, saves, mismatches, load_failures);
        std::printf("soak: save size %zu bytes at first, %zu at the end, %zu at most; %u houses in all, %d of %d nodes "
                    "open, %lld coal burnt, train-seconds crawling %llu, lost trains %d, wrecks %zu\n",
                    first, last_size, largest, houses, at.nodes_open, at.nodes_total, (long long)at.coal_burnt,
                    (unsigned long long)crawl_ticks, lost, wb::crashes(sim).size());
        std::printf("soak: %.1f s for both games (%.0f game ticks a second each), peak memory %.1f MB (%.1f MB before)\n",
                    secs, secs > 0 ? double(total) / secs : 0.0, peak_memory_mb(), mem0);
        if (mismatches || load_failures) ++failed;
      } else if (op == "worksite") {  // 2b: worksite <kind> <station>: a place for a works within that station's reach
        std::string kind;
        unsigned st = 0;
        ss >> kind >> st;
        wb::WorksKind wk = wb::WorksKind::Sawmill;
        for (int q = 0; q < wb::kWorksKindCount; ++q)
          if (kind == wb::works_kind_info(wb::WorksKind(q)).key) wk = wb::WorksKind(q);
        wb::TileXY at;
        bool turned = false;
        if (!wbsites::works_site(sim, wk, st, at, turned)) std::printf("worksite %s %u: none\n", kind.c_str(), st);
        else std::printf("worksite: works %d %d %s%s\n", at.x, at.y, kind.c_str(), turned ? " turned" : "");
      } else if (op == "worldsites") {
        world_sites(sim);
      } else if (op == "ppm") {
        std::string f;
        ss >> f;
        write_ppm(sim, f);
      } else if (op == "save") {
        std::string f;
        ss >> f;
        const std::vector<uint8_t> b = sim.save();
        std::ofstream o(f, std::ios::binary);
        o.write(reinterpret_cast<const char*>(b.data()), std::streamsize(b.size()));
        o.close();
        if (!o) {  // 1c: say so (a missing folder used to pass silently)
          std::printf("line %d: save %s FAILED\n", lineno, f.c_str());
          ++failed;
        } else {
          std::printf("saved %zu bytes\n", b.size());
        }
      } else if (op == "load") {
        std::string f;
        ss >> f;
        std::ifstream i2(f, std::ios::binary);
        std::vector<uint8_t> b((std::istreambuf_iterator<char>(i2)), std::istreambuf_iterator<char>());
        std::printf("load %s\n", sim.load(b) ? "ok" : "FAILED");
      } else {
        std::printf("line %d: unknown command %s\n", lineno, op.c_str());
        ++failed;
      }
      } catch (const Interrupt&) {
        std::printf("stopat: node %u opened at tick %llu (line %d): on to the next resume\n", stop_node,
                    (unsigned long long)sim.tick(), lineno);
      }
    }
  }
  for (int k = 0; k < ticks; ++k) sim.step();
  if (text) print_map(sim);
  if (!ppm.empty()) write_ppm(sim, ppm);
  std::printf("final hash %016llx at tick %llu%s\n", (unsigned long long)sim.state_hash(),
              (unsigned long long)sim.tick(), failed ? " (FAILURES)" : "");
  return failed ? 1 : 0;
}
