// wb::present: track parts, train views, bridge and tunnel views (docs/rules/03-track-shapes.md). Floats only here.
#include "wb/present.h"

#include <algorithm>
#include <cmath>

#include "state.h"

namespace wb::present {

using namespace wb::detail;

namespace {

constexpr float kDiag = 0.70710678f;
constexpr float kHalf = 0.25f;                 // a half joint's share of line
constexpr float kR45 = 0.60355339f;            // 0.25 / tan(22.5 deg)
constexpr float kR90 = 0.25f;                  // 0.25 / tan(45 deg)
constexpr float kDeg = 57.29577951f;
constexpr float kPi = 3.14159265f;

struct V2 {
  float x, y;
};

V2 edge_mid(TileXY t, Edge e) {
  switch (e) {
    case Edge::W: return {float(t.x), float(t.y) + 0.5f};
    case Edge::E: return {float(t.x) + 1.0f, float(t.y) + 0.5f};
    case Edge::S: return {float(t.x) + 0.5f, float(t.y)};
    default: return {float(t.x) + 0.5f, float(t.y) + 1.0f};
  }
}

V2 dir_vec(int d8) {
  const float a = float(d8 & 7) * (kPi / 4.0f);
  return {std::cos(a), std::sin(a)};
}

float pitch_of(float z0, float z1, float len) {
  if (len <= 0) return 0;
  return std::atan2((z1 - z0) * kLevelM, len * kTileM) * kDeg;
}

PartKind half_kind(int turn) {
  switch (turn & 7) {
    case 1: return PartKind::H45L;
    case 7: return PartKind::H45R;
    case 2: return PartKind::H90L;
    case 6: return PartKind::H90R;
    default: return PartKind::H0;
  }
}

}  // namespace

void track_parts(const Sim& sim, TileXY t, std::vector<Part>& out) {
  const State& s = sim.state();
  if (!s.in_map(t)) return;
  const TileData& d = s.td(t);
  std::vector<Seg> conts;
  for (int pi = 0; pi < kPieceCount; ++pi) {
    const Piece p = Piece(pi);
    if (!has_piece(d.pieces, p)) continue;
    const Edge ea = piece_from(p), eb = piece_to(p);
    const V2 a = edge_mid(t, ea);
    const float len = is_straight(p) ? 1.0f : kDiag;
    const int hf = int(piece_heading(p));
    const V2 dv = dir_vec(hf);
    int ha, hb;
    piece_heights(s, t, p, ha, hb);
    auto z_at = [&](float along) { return float(ha) + float(hb - ha) * along / len; };
    auto at = [&](float along) { return V2{a.x + dv.x * along, a.y + dv.y * along}; };
    // core
    {
      Part c;
      c.kind = is_straight(p) ? PartKind::CoreStraight : PartKind::CoreDiag;
      c.piece = p;
      const V2 o = at(kHalf);
      c.x = o.x;
      c.y = o.y;
      c.z0 = z_at(kHalf);
      c.z1 = z_at(len - kHalf);
      c.yaw_deg = float(hf) * 45.0f;
      c.length = len - 2 * kHalf;
      c.pitch_deg = pitch_of(c.z0, c.z1, c.length);
      out.push_back(c);
    }
    // the two ends
    for (int end = 0; end < 2; ++end) {
      const bool fwd = end == 1;
      const Edge e = fwd ? eb : ea;
      const int out_heading = fwd ? hf : ((hf + 4) & 7);
      const float core_end = fwd ? len - kHalf : kHalf;
      const V2 o = at(core_end);
      Part hj;
      hj.piece = p;
      hj.x = o.x;
      hj.y = o.y;
      hj.z0 = z_at(core_end);
      hj.z1 = float(fwd ? hb : ha);
      hj.yaw_deg = float(out_heading) * 45.0f;
      hj.length = kHalf;
      hj.pitch_deg = pitch_of(hj.z0, hj.z1, kHalf);
      if (!edge_joins(s, t, e)) {  // into a bridge span or a tunnel: straight on, no buffer
        hj.kind = PartKind::H0;
        out.push_back(hj);
        continue;
      }
      conts.clear();
      continuations(s, t, e, Dir8(out_heading), conts);
      if (conts.empty()) {
        hj.kind = PartKind::H0;
        out.push_back(hj);
        Part b;
        b.kind = PartKind::Buffer;
        b.piece = p;
        const V2 m = edge_mid(t, e);
        b.x = m.x;
        b.y = m.y;
        b.z0 = b.z1 = hj.z1;
        b.yaw_deg = hj.yaw_deg;
        out.push_back(b);
        continue;
      }
      PartKind done[5];
      int ndone = 0;
      for (const Seg& g : conts) {
        const PartKind k = half_kind(int(seg_heading(s, g)) - out_heading);
        if (std::find(done, done + ndone, k) != done + ndone) continue;
        done[ndone++] = k;
        hj.kind = k;
        out.push_back(hj);
      }
    }
  }
}

std::vector<Part> track_parts(const Sim& sim, TileXY tile) {
  std::vector<Part> r;
  track_parts(sim, tile, r);
  return r;
}

// ---- trains ----

namespace {

// The rounded line through a list of steps, measured by true length.
struct Line {
  struct Step {
    V2 p;        // start point
    int h = 0;   // heading (Dir8)
    float len = 0;
    float z0 = 0, z1 = 0;
    int turn_in = 0, turn_out = 0;  // signed eighths at the joints before and after (0 at the ends)
  };
  // a region of the unrounded line with its rounded length
  struct Region {
    int step;
    float s0, s1;  // along the step, unrounded
    float r0, rlen;  // rounded start (cumulative) and length
    int kind;  // 0 straight, 1 end half of a joint (arc from the step's own end), 2 start half (arc from the previous)
  };
  std::vector<Step> steps;
  std::vector<Region> regions;
  float total = 0;

  static float arc_half_len(int turn) {
    const int a = turn < 0 ? -turn : turn;
    if (a == 1) return kR45 * (kPi / 8.0f);
    if (a == 2) return kR90 * (kPi / 4.0f);
    return kHalf;
  }

  void build() {
    for (size_t i = 0; i < steps.size(); ++i) {
      if (i + 1 < steps.size()) {
        int t = (steps[i + 1].h - steps[i].h) & 7;
        if (t > 4) t -= 8;
        if (t < -2 || t > 2) t = 0;  // cannot happen on joined track
        steps[i].turn_out = t;
        steps[i + 1].turn_in = t;
      }
    }
    regions.clear();
    float r = 0;
    for (size_t i = 0; i < steps.size(); ++i) {
      const Step& st = steps[i];
      const float a = st.turn_in ? kHalf : 0.0f;
      const float b = st.turn_out ? st.len - kHalf : st.len;
      if (st.turn_in) {
        const float l = arc_half_len(st.turn_in);
        regions.push_back({int(i), 0.0f, kHalf, r, l, 2});
        r += l;
      }
      if (b > a) {
        regions.push_back({int(i), a, b, r, b - a, 0});
        r += b - a;
      }
      if (st.turn_out) {
        const float l = arc_half_len(st.turn_out);
        regions.push_back({int(i), st.len - kHalf, st.len, r, l, 1});
        r += l;
      }
    }
    total = r;
  }

  float rounded_of(int step, float along) const {
    for (const Region& g : regions)
      if (g.step == step && along >= g.s0 && along <= g.s1) {
        const float f = g.s1 > g.s0 ? (along - g.s0) / (g.s1 - g.s0) : 0.0f;
        return g.r0 + f * g.rlen;
      }
    // outside: clamp to the step's ends
    for (const Region& g : regions)
      if (g.step == step) return g.r0;
    return 0;
  }

  // Point and heading (radians) at rounded distance r; beyond the ends the line runs on straight.
  void at(float r, float& x, float& y, float& z, float& yaw) const {
    if (regions.empty()) {
      x = y = z = yaw = 0;
      return;
    }
    if (r < 0) {
      const Step& st = steps.front();
      const V2 dv = dir_vec(st.h);
      x = st.p.x + dv.x * r;
      y = st.p.y + dv.y * r;
      z = st.z0;
      yaw = float(st.h) * (kPi / 4.0f);
      return;
    }
    if (r > total) {
      const Step& st = steps.back();
      const V2 dv = dir_vec(st.h);
      const float over = r - total;
      x = st.p.x + dv.x * (st.len + over);
      y = st.p.y + dv.y * (st.len + over);
      z = st.z1;
      yaw = float(st.h) * (kPi / 4.0f);
      return;
    }
    size_t k = 0;
    while (k + 1 < regions.size() && regions[k].r0 + regions[k].rlen < r) ++k;
    const Region& g = regions[k];
    const Step& st = steps[size_t(g.step)];
    const float f = g.rlen > 0 ? std::clamp((r - g.r0) / g.rlen, 0.0f, 1.0f) : 0.0f;
    const float along = g.s0 + f * (g.s1 - g.s0);
    z = st.z0 + (st.z1 - st.z0) * (st.len > 0 ? along / st.len : 0.0f);
    if (g.kind == 0) {
      const V2 dv = dir_vec(st.h);
      x = st.p.x + dv.x * along;
      y = st.p.y + dv.y * along;
      yaw = float(st.h) * (kPi / 4.0f);
      return;
    }
    // an arc: defined from the end of the step before the joint
    const Step& from = g.kind == 1 ? st : steps[size_t(g.step - 1)];
    const int turn = g.kind == 1 ? st.turn_out : st.turn_in;
    const float rad = (turn == 1 || turn == -1) ? kR45 : kR90;
    const float theta = float(turn < 0 ? -turn : turn) * (kPi / 4.0f);
    const float u = g.kind == 1 ? 0.5f * f : 0.5f + 0.5f * f;  // share of the whole arc
    const float phi = u * theta;
    const float sg = turn > 0 ? 1.0f : -1.0f;
    const V2 dv = dir_vec(from.h);
    const V2 nv{-dv.y, dv.x};
    const V2 q{from.p.x + dv.x * (from.len - kHalf), from.p.y + dv.y * (from.len - kHalf)};
    x = q.x + rad * std::sin(phi) * dv.x + sg * rad * (1.0f - std::cos(phi)) * nv.x;
    y = q.y + rad * std::sin(phi) * dv.y + sg * rad * (1.0f - std::cos(phi)) * nv.y;
    yaw = float(from.h) * (kPi / 4.0f) + sg * phi;
  }
};

Line::Step make_step(const State& s, const Seg& g) {
  Line::Step st;
  st.h = int(seg_heading(s, g));
  int z0, z1;
  seg_heights(s, g, z0, z1);
  st.z0 = float(z0);
  st.z1 = float(z1);
  st.len = float(seg_len(g)) / float(kTrackUnit);
  if (g.worm == 2) {
    // the inside of a depot, behind its back wall: going in it starts at the back wall, coming out it ends there
    const Edge back = g.rev ? opposite(Edge(g.edge)) : Edge(g.edge);
    const V2 m = edge_mid({g.x, g.y}, back);
    if (!g.rev) {
      st.p = m;
    } else {
      const V2 dv = dir_vec(st.h);
      st.p = {m.x - dv.x * st.len, m.y - dv.y * st.len};
    }
  } else if (g.worm) {
    st.p = edge_mid({g.x, g.y}, Edge(g.edge));
  } else {
    const Piece p = Piece(g.piece);
    st.p = edge_mid({g.x, g.y}, g.rev ? piece_to(p) : piece_from(p));
  }
  return st;
}

LineStep line_step(const State& s, const Seg& g) {
  LineStep ls;
  ls.tile = {g.x, g.y};
  ls.piece = Piece(g.piece);
  ls.reverse = g.rev != 0;
  ls.wormhole = g.worm != 0;
  ls.depot_inside = g.worm == 2;
  ls.tiles = g.tiles;
  int z0, z1;
  seg_heights(s, g, z0, z1);
  ls.z0 = float(z0);
  ls.z1 = float(z1);
  return ls;
}

}  // namespace

TrainView train_view(const Sim& sim, uint32_t id, float alpha) {
  TrainView v;
  v.id = id;
  const State& s = sim.state();
  const Train* tr = s.find_train(id);
  if (!tr || tr->path.empty()) return v;
  Line line;
  for (const Seg& g : tr->path) line.steps.push_back(make_step(s, g));
  for (const Seg& g : tr->ahead) line.steps.push_back(make_step(s, g));
  line.build();
  for (const Seg& g : tr->path) v.line.push_back(line_step(s, g));
  v.head_offset = float(tr->head_off) / float(kTrackUnit);
  v.speed_tiles_per_s = float(tr->speed) * float(kTicksPerSecond) / float(kTrackUnit);
  // the head, moved on by alpha of a tick along the line (through the route ahead)
  int step = int(tr->path.size()) - 1;
  float along = v.head_offset;
  if (tr->wait == 0) {
    along += std::clamp(alpha, 0.0f, 1.0f) * float(tr->speed) / float(kTrackUnit);
    while (along > line.steps[size_t(step)].len && step + 1 < int(line.steps.size())) {
      along -= line.steps[size_t(step)].len;
      ++step;
    }
    along = std::min(along, line.steps[size_t(step)].len);
  }
  const float head_r = line.rounded_of(step, along);
  // the depot doors on the line, if the train drives into or out of a depot
  float door_r = 0;
  int door_side = 0;  // +1: going in (vehicles past the door are inside), -1: coming out (vehicles before it are)
  {
    const size_t n = tr->path.size() + tr->ahead.size();
    for (size_t k = 0; k < n; ++k) {
      const Seg& g = k < tr->path.size() ? tr->path[k] : tr->ahead[k - tr->path.size()];
      if (g.worm) continue;
      const TileData& d = s.td({g.x, g.y});
      if (d.structure != Structure::Depot) continue;
      const Depot* dp = s.find_depot(d.structure_id);
      if (!dp) continue;
      const Edge out = g.rev ? piece_from(Piece(g.piece)) : piece_to(Piece(g.piece));
      v.depot = dp->id;
      if (out == opposite(dp->exit)) {
        door_side = 1;
        door_r = line.rounded_of(int(k), 0.0f);
      } else {
        door_side = -1;
        door_r = line.rounded_of(int(k), line.steps[k].len);
      }
      break;
    }
  }
  const float travelled = float(tr->travelled % (4096u * uint32_t(kTrackUnit))) / float(kTrackUnit) +
                          (tr->wait == 0 ? std::clamp(alpha, 0.0f, 1.0f) * float(tr->speed) / float(kTrackUnit) : 0.0f);
  constexpr float kVehicle = 0.5f, kBogie = 0.17f;
  for (int k = 0; k < int(tr->vehicles.size()); ++k) {
    const float mid = head_r - kVehicle * 0.5f - kVehicle * float(k);
    float fx, fy, fz, fyaw, rx, ry, rz, ryaw;
    line.at(mid + kBogie, fx, fy, fz, fyaw);
    line.at(mid - kBogie, rx, ry, rz, ryaw);
    VehiclePose vp;
    vp.kind = VehicleKind(tr->vehicles[size_t(k)]);
    vp.x = 0.5f * (fx + rx);
    vp.y = 0.5f * (fy + ry);
    vp.z = 0.5f * (fz + rz);
    vp.yaw_deg = std::atan2(fy - ry, fx - rx) * kDeg;
    const float dist = std::sqrt((fx - rx) * (fx - rx) + (fy - ry) * (fy - ry));
    vp.pitch_deg = pitch_of(rz, fz, dist);
    vp.in_depot = (door_side > 0 && mid > door_r) || (door_side < 0 && mid < door_r);
    vp.travelled = travelled;
    v.vehicles.push_back(vp);
  }
  return v;
}

std::vector<TrainView> train_views(const Sim& sim, float alpha) {
  std::vector<TrainView> r;
  for (const Train& tr : sim.state().trains)
    if (!tr.path.empty()) r.push_back(train_view(sim, tr.id, alpha));
  return r;
}

// ---- bridges and tunnels ----

BridgeView bridge_view(const Sim& sim, const Bridge& b) {
  const State& s = sim.state();
  BridgeView v;
  v.id = b.id;
  v.axis = b.axis;
  v.deck_z = float(b.deck);
  const bool x = b.axis == Axis::X;
  v.heads[0].tile = b.a;
  v.heads[0].ramp = b.ramp_a;
  v.heads[0].toward_span = x ? Dir8::E : Dir8::N;
  v.heads[0].z_outer = float(s.in_map(b.a) ? s.eh(b.a, x ? Edge::W : Edge::S) : 0);
  v.heads[1].tile = b.b;
  v.heads[1].ramp = b.ramp_b;
  v.heads[1].toward_span = x ? Dir8::W : Dir8::S;
  v.heads[1].z_outer = float(s.in_map(b.b) ? s.eh(b.b, x ? Edge::E : Edge::N) : 0);
  const int dx = x ? 1 : 0, dy = 1 - dx;
  for (TileXY t{b.a.x + dx, b.a.y + dy}; s.in_map(t) && t != b.b; t = {t.x + dx, t.y + dy}) {
    BridgeSpanView sv;
    sv.tile = t;
    const TileShape sh = shape_of(s, t);
    sv.ground_low = float(sh.base);
    sv.ground_high = float(sh.base + (sh.steep ? 2 : sh.raised ? 1 : 0));
    sv.water = s.is_water(t);
    v.span.push_back(sv);
  }
  return v;
}

TunnelView tunnel_view(const Sim& sim, const Tunnel& t) {
  (void)sim;
  TunnelView v;
  v.id = t.id;
  v.axis = t.axis;
  const bool x = t.axis == Axis::X;
  v.portals[0] = {t.a, x ? Dir8::W : Dir8::S, float(t.level)};
  v.portals[1] = {t.b, x ? Dir8::E : Dir8::N, float(t.level)};
  v.length = (x ? t.b.x - t.a.x : t.b.y - t.a.y) + 1;
  return v;
}

// ---- stations and depots (1b) ----

PlatformView platform_view(const Sim& sim, TileXY tile) {
  const State& s = sim.state();
  PlatformView v;
  v.tile = tile;
  if (!s.in_map(tile)) return v;
  const TileData& d = s.td(tile);
  if (d.structure != Structure::Station) return v;
  v.station = d.structure_id;
  v.axis = has_piece(d.pieces, Piece::WE) ? Axis::X : Axis::Y;
  const Piece p = axis_piece(v.axis);
  v.z = float(s.eh(tile, piece_from(p)));
  v.foundation = tile_needs_foundation(s, tile, d.pieces);
  auto same = [&](TileXY t) {
    if (!s.in_map(t)) return false;
    const TileData& e = s.td(t);
    return e.structure == Structure::Station && e.structure_id == v.station && e.pieces == d.pieces;
  };
  const bool x = v.axis == Axis::X;
  const Edge eb = x ? Edge::W : Edge::S, ef = x ? Edge::E : Edge::N;
  v.end_back = !same(across(tile, eb));
  v.end_front = !same(across(tile, ef));
  v.side_lo = same(across(tile, x ? Edge::S : Edge::W));
  v.side_hi = same(across(tile, x ? Edge::N : Edge::E));
  for (TileXY t = across(tile, eb); same(t); t = across(t, eb)) ++v.pos;
  v.length = v.pos + 1;
  for (TileXY t = across(tile, ef); same(t); t = across(t, ef)) ++v.length;
  auto it = s.station_tiles.find(v.station);
  if (it != s.station_tiles.end() && !it->second.empty()) {
    int lo = 1 << 30, hi = -(1 << 30);
    for (uint32_t i : it->second) {
      const TileXY t = s.txy(i);
      lo = std::min(lo, x ? t.y : t.x);
      hi = std::max(hi, x ? t.y : t.x);
    }
    v.row = (x ? tile.y : tile.x) - lo;
    v.rows = hi - lo + 1;
  }
  return v;
}

StationView station_view(const Sim& sim, uint32_t id) {
  const State& s = sim.state();
  StationView v;
  v.id = id;
  const Station* st = s.find_station(id);
  if (!st) return v;
  v.name = st->name;
  auto it = s.station_tiles.find(id);
  if (it == s.station_tiles.end() || it->second.empty()) return v;
  v.lo = v.hi = s.txy(it->second.front());
  for (uint32_t i : it->second) {
    const TileXY t = s.txy(i);
    v.lo = {std::min(v.lo.x, t.x), std::min(v.lo.y, t.y)};
    v.hi = {std::max(v.hi.x, t.x), std::max(v.hi.y, t.y)};
    v.tiles.push_back(platform_view(sim, t));
    v.sign_z = std::max(v.sign_z, v.tiles.back().z);
  }
  v.sign_x = 0.5f * float(v.lo.x + v.hi.x + 1);
  v.sign_y = 0.5f * float(v.lo.y + v.hi.y + 1);
  return v;
}

std::vector<StationView> station_views(const Sim& sim) {
  std::vector<StationView> r;
  for (const Station& st : sim.stations()) r.push_back(station_view(sim, st.id));
  return r;
}

DepotView depot_view(const Sim& sim, const Depot& d) {
  const State& s = sim.state();
  DepotView v;
  v.id = d.id;
  v.tile = d.tile;
  v.exit = d.exit;
  switch (d.exit) {
    case Edge::E: v.yaw_deg = 0; break;
    case Edge::N: v.yaw_deg = 90; break;
    case Edge::W: v.yaw_deg = 180; break;
    default: v.yaw_deg = 270; break;
  }
  if (!s.in_map(d.tile)) return v;
  v.z = float(s.eh(d.tile, d.exit));
  v.foundation = tile_needs_foundation(s, d.tile, s.td(d.tile).pieces);
  for (const Train& tr : s.trains) v.trains_inside += tr.depot == d.id ? 1 : 0;
  return v;
}

Fold land_fold(const Sim& sim, TileXY tile) {
  const State& s = sim.state();
  if (!s.in_map(tile)) return Fold::SW_NE;
  const int sw = s.ch(tile, Corner::SW), se = s.ch(tile, Corner::SE), nw = s.ch(tile, Corner::NW),
            ne = s.ch(tile, Corner::NE);
  const bool d1 = sw == ne, d2 = se == nw;
  if (d1 && !d2) return Fold::SW_NE;
  if (d2 && !d1) return Fold::SE_NW;
  return (se + nw > sw + ne) ? Fold::SE_NW : Fold::SW_NE;
}

}  // namespace wb::present
