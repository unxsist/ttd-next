// wb_headless: check the core's rules without the game. Makes a map from a seed, runs commands from a script, prints
// the map as text and writes a small PPM picture.
//
//   wb_headless [--seed N] [--size N | --w N --h N] [--script file] [--text] [--ppm file] [--ticks N]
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
//   sites   (places where a bridge over water, a tunnel and a flat 6 x 6 block work on this map)
// 1b:
//   station ax ay bx by WE|SN    unstation ax ay bx by    depot x y W|E|S|N    undepot x y    rename id name...
//   buy depot tank|tender|coach|open|van    sell train [last]    clone train [depot]
//   start id   stop id   turn id   senddepot id
//   order id add station|depot target [before]   order id remove idx   order id skip [to]   order id nonstop idx 0|1
//   set stoponlyordered 0|1
//   expect status id key | expect stops id N | expect orders id N | expect stations N | expect cur id N
//   expect depot id D (inside depot D; 0 on the map) | expect vehicles id N
//   until id status_key maxticks   (ticks until the train's status key is reached; fails if not within maxticks)
//   status   (every train: its status in plain words)   line   (sites1b: a place for two stations and a line)
// Every command prints one line: what it did (ok or the reason) and the price.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>

#include "sites.h"
#include "wb/wb.h"

namespace {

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

bool parse_kind(const std::string& s, wb::VehicleKind& k) {
  if (s == "tank") k = wb::VehicleKind::TankEngine;
  else if (s == "tender") k = wb::VehicleKind::TenderEngine;
  else if (s == "coach") k = wb::VehicleKind::Coach;
  else if (s == "open") k = wb::VehicleKind::OpenWagon;
  else if (s == "van") k = wb::VehicleKind::CoveredVan;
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
  if (!o.tiles_refused.empty()) std::printf(" %zu tiles refused, first (%d,%d)", o.tiles_refused.size(), o.tiles_refused[0].x, o.tiles_refused[0].y);
  std::printf("\n");
}

}  // namespace

int main(int argc, char** argv) {
  unsigned long long seed = 1;
  int w = 128, h = 128, ticks = 0;
  std::string script, ppm;
  bool text = false;
  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i];
    auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : ""; };
    if (a == "--seed") seed = std::strtoull(next().c_str(), nullptr, 10);
    else if (a == "--size") w = h = std::atoi(next().c_str());
    else if (a == "--w") w = std::atoi(next().c_str());
    else if (a == "--h") h = std::atoi(next().c_str());
    else if (a == "--script") script = next();
    else if (a == "--ppm") ppm = next();
    else if (a == "--ticks") ticks = std::atoi(next().c_str());
    else if (a == "--text") text = true;
    else {
      std::fprintf(stderr, "unknown argument %s\n", a.c_str());
      return 2;
    }
  }
  wb::Sim sim;
  sim.new_game(seed, w, h);
  int water = 0, trees = 0, top = 0;
  for (int y = 0; y < sim.height(); ++y)
    for (int x = 0; x < sim.width(); ++x) {
      const wb::TileInfo ti = sim.tile({x, y});
      water += ti.kind == wb::TileKind::Water;
      trees += ti.trees > 0;
      top = std::max(top, int(sim.shape({x, y}).base));
    }
  std::printf("map seed %llu %dx%d: water %d%%, tiles with trees %d%%, highest level %d, hash %016llx\n", seed,
              sim.width(), sim.height(), water * 100 / (sim.width() * sim.height()),
              trees * 100 / (sim.width() * sim.height()), top, (unsigned long long)sim.state_hash());
  int failed = 0;
  if (!script.empty()) {
    std::ifstream in(script);
    if (!in) {
      std::fprintf(stderr, "cannot read %s\n", script.c_str());
      return 2;
    }
    std::string ln;
    wb::Outcome last;
    int lineno = 0;
    while (std::getline(in, ln)) {
      ++lineno;
      if (const size_t hp = ln.find('#'); hp != std::string::npos) ln.resize(hp);
      std::istringstream ss(ln);
      std::string op;
      if (!(ss >> op)) continue;
      auto run = [&](const wb::Command& c) {
        const wb::Outcome t = sim.test(c);
        last = sim.exec(c);
        if (t.ok != last.ok || t.reason != last.reason || t.price.total() != last.price.total())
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
        ss >> ax >> ay >> bx >> by;
        run(wb::BuildBridge{{ax, ay}, {bx, by}});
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
        for (int k = 0; k < n; ++k) sim.step();
      } else if (op == "set") {
        std::string key;
        int v = 0;
        ss >> key >> v;
        wb::Settings st = sim.settings();
        if (key == "allow90") st.allow_90 = v != 0;
        if (key == "stoponlyordered") st.stop_only_where_ordered = v != 0;
        run(wb::SetSettings{st});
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
          sim.step();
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
        else {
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
        std::printf("saved %zu bytes\n", b.size());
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
    }
  }
  for (int k = 0; k < ticks; ++k) sim.step();
  if (text) print_map(sim);
  if (!ppm.empty()) write_ppm(sim, ppm);
  std::printf("final hash %016llx at tick %llu%s\n", (unsigned long long)sim.state_hash(),
              (unsigned long long)sim.tick(), failed ? " (FAILURES)" : "");
  return failed ? 1 : 0;
}
