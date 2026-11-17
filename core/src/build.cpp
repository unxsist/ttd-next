// The building commands of slice 1: track on the formation model, platforms, depots, and the
// map-making commands that go with them. Each has one planner, which lists what would be
// built, prices it and collects every problem; executing applies the planner's result.
#include <algorithm>
#include <string>
#include <vector>

#include "build_rules.h"
#include "air_internal.h"
#include "water_internal.h"
#include "sim_internal.h"

namespace wb {

namespace build_impl {

using namespace balance;

// The map as it will be once the items planned so far are built.
struct Overlay {
    const Map& map;
    std::vector<std::pair<u32, Tile>> changed;

    const Tile& get(u32 ti) const {
        for (const auto& c : changed)
            if (c.first == ti) return c.second;
        return map.tile_at(ti);
    }
    Tile& edit(u32 ti) {
        for (auto& c : changed)
            if (c.first == ti) return c.second;
        changed.emplace_back(ti, map.tile_at(ti));
        return changed.back().second;
    }
};

void problem(Plan& p, Err code, i32 x, i32 y, i32 item, i32 n1 = 0, i32 n2 = 0) {
    PlanProblem pr;
    pr.code = code;
    pr.x = x;
    pr.y = y;
    pr.item = item;
    pr.n1 = n1;
    pr.n2 = n2;
    p.problems.push_back(pr);
    if (item >= 0 && item < static_cast<i32>(p.items.size())) p.items[static_cast<std::size_t>(item)].bad = true;
}

bool any_reserved(const World& w, u32 ti, Layer layer) {
    for (int p = 0; p < kPieceCount; ++p)
        if (w.res.holder(make_ref(ti, layer, static_cast<Piece>(p), 0)) != kNoId) return true;
    return false;
}

bool any_reserved_conflicting(const World& w, u32 ti, Layer layer, Piece piece) {
    for (int p = 0; p < kPieceCount; ++p)
        if ((p == piece || pieces_conflict(piece, static_cast<Piece>(p))) && w.res.holder(make_ref(ti, layer, static_cast<Piece>(p), 0)) != kNoId) return true;
    return false;
}

// Turnout and diamond surcharges for adding `piece` to a tile that has `mask`.
i64 junction_price(u8 mask, Piece piece) {
    i64 price = 0;
    for (int q = 0; q < kPieceCount; ++q) {
        if ((mask & (1u << q)) == 0 || q == piece) continue;
        const bool share = kPieceEndA[q] == kPieceEndA[piece] || kPieceEndA[q] == kPieceEndB[piece] || kPieceEndB[q] == kPieceEndA[piece] ||
                           kPieceEndB[q] == kPieceEndB[piece];
        if (share) price += kPriceTurnout;
        else if (piece_is_straight(static_cast<Piece>(q)) && piece_is_straight(piece)) price += kPriceDiamond;
    }
    return price;
}

// One surface piece on a tile, with its formation. Adds the item to the plan; on success
// changes the overlay. Returns the item's index.
i32 plan_surface_piece(const World& w, Overlay& ov, Plan& plan, u8 company, i32 x, i32 y, Piece piece, u8 formation, i32 level, PlanWhat what, u8 rail = kRailPlain,
                       bool relay = false) {
    const Map& m = w.map;
    PlanItem it;
    it.what = what;
    it.x = x;
    it.y = y;
    it.layer = kLayerSurface;
    it.piece = piece;
    it.formation = formation;
    it.level = static_cast<i8>(level);
    const i32 index = static_cast<i32>(plan.items.size());
    plan.items.push_back(it);
    PlanItem& item = plan.items.back();
    if (x < 1 || y < 1 || x >= m.width() - 1 || y >= m.height() - 1) { // the outermost ring stays free
        problem(plan, Err::OutOfMap, x, y, index);
        return index;
    }
    if (form_kind(formation) < kFormFlat || form_kind(formation) > kFormTiltNW || (formation & ~(kFormKindMask | kFormHalf)) != 0 || level < 0 || level > kMaxHeight ||
        piece >= kPieceCount) {
        problem(plan, Err::BadArgument, x, y, index);
        return index;
    }
    const u32 ti = m.tile_index(x, y);
    const Tile& t = ov.get(ti);
    if ((t.track & piece_bit(piece)) != 0 && t.formation == formation && t.formation_level == level) {
        item.action = PlanAction::Keep; // dragging over your own track is harmless
        return index;
    }
    // Relaying the company's own track on a new formation (docs/mechanics/19 4.5): every piece of the
    // tile lifted and laid again at the new level, the new earthworks paid for.
    if (relay && t.formation != kFormNone && (t.formation != formation || t.formation_level != level)) {
        if (t.owner != company) {
            problem(plan, Err::NotOwner, x, y, index);
            return index;
        }
        if (t.station != 0 || t.depot != 0) {
            problem(plan, Err::StationInTheWay, x, y, index);
            return index;
        }
        if (any_reserved(w, ti, kLayerSurface)) {
            problem(plan, Err::TrainInTheWay, x, y, index);
            return index;
        }
        const u8 after = static_cast<u8>(t.track | piece_bit(piece));
        if (!rules::formation_carries(formation, after)) {
            problem(plan, Err::NeedsLevelTrack, x, y, index);
            return index;
        }
        const rules::Fit fit = rules::fit_ground(m, x, y, formation, level);
        for (int k = 0; k < 4; ++k) item.d[k] = fit.d[k];
        if (fit.err != Err::Ok) {
            problem(plan, fit.err, x, y, index, fit.n1, fit.n2);
            return index;
        }
        if (t.bridge != kAxisNone && t.bridge_level * kLevelMm - formation_top_mm(formation, level) < kUnderRail * kLevelMm) {
            problem(plan, Err::NoClearance, x, y, index, t.bridge_level - level);
            return index;
        }
        if (t.tunnel != kAxisNone && level - t.tunnel_level < kBoreHeadroom) {
            problem(plan, Err::NoCover, x, y, index, level - t.tunnel_level, kBoreHeadroom);
            return index;
        }
        if (!level_crossing_ok(m, x, y, t.road, after, formation, level)) {
            problem(plan, Err::NeedsFlatLand, x, y, index);
            return index;
        }
        i64 relaid = 0;
        for (int p = 0; p < kPieceCount; ++p)
            if ((t.track & (1u << p)) != 0) relaid += rules::piece_price(static_cast<Piece>(p)) * kRelayPercent / 100;
        const bool adds = (t.track & piece_bit(piece)) == 0;
        const i64 added = adds ? rules::piece_price(piece) + junction_price(t.track, piece) : 0;
        const i64 price = relaid + added + fit.price;
        plan.cost_track += relaid + added;
        plan.cost_earth += fit.price;
        item.cost = static_cast<i32>(price);
        plan.cost += price;
        Tile& e = ov.edit(ti);
        e.track = after;
        e.formation = formation;
        e.formation_level = static_cast<i8>(level);
        for (int p = 0; p < kPieceCount; ++p)
            if (surface_piece_in_conflict(after, static_cast<Piece>(p))) e.signals = static_cast<u16>(e.signals & ~(3u << (2 * p)));
        return index;
    }
    if ((t.flags & kTileBlocked) != 0) {
        problem(plan, Err::ObjectInTheWay, x, y, index);
        return index;
    }
    if (t.depot != 0 || (t.station != 0 && what == PlanWhat::Track)) {
        problem(plan, t.depot != 0 ? Err::TrackInTheWay : Err::StationInTheWay, x, y, index);
        return index;
    }
    if (t.formation != kFormNone && t.owner != company) {
        problem(plan, Err::NotOwner, x, y, index);
        return index;
    }
    i64 price = rules::piece_price(piece);
    if (t.formation != kFormNone) {
        if (t.formation != formation || t.formation_level != level) {
            problem(plan, Err::FormationDiffers, x, y, index, t.formation_level);
            return index;
        }
    } else {
        const rules::Fit fit = rules::fit_ground(m, x, y, formation, level);
        for (int k = 0; k < 4; ++k) item.d[k] = fit.d[k];
        if (fit.err != Err::Ok) {
            problem(plan, fit.err, x, y, index, fit.n1, fit.n2);
            return index;
        }
        price += fit.price;
        plan.cost_earth += fit.price;
        if (t.bridge != kAxisNone && t.bridge_level * kLevelMm - formation_top_mm(formation, level) < kUnderRail * kLevelMm) {
            problem(plan, Err::NoClearance, x, y, index, t.bridge_level - level);
            return index;
        }
        const i32 under = rail_wired(rail_of(t, kLayerSurface)) ? kGuideOverWiresMm : kGuideOverMm; // (joining wired track: its wires)
        if (t.guide != 0 && t.guide_level * kLevelMm - kGuideBeamMm - formation_top_mm(formation, level) < under) { // under an elevated guideway
            problem(plan, Err::NoClearance, x, y, index, max_of(0, (t.guide_level * kLevelMm - kGuideBeamMm - formation_top_mm(formation, level)) / kLevelMm));
            return index;
        }
        if (t.tunnel != kAxisNone && level - t.tunnel_level < kBoreHeadroom) {
            problem(plan, Err::NoCover, x, y, index, level - t.tunnel_level);
            return index;
        }
    }
    const u8 after = static_cast<u8>(t.track | piece_bit(piece));
    if (t.track != 0 && (rail_of(t, kLayerSurface) == kRailMaglev) != (rail == kRailMaglev)) { // a guideway is a network of its own
        problem(plan, Err::RailKindDiffers, x, y, index);
        return index;
    }
    if (rail == kRailMaglev && (t.road != 0 || t.station != 0)) {
        problem(plan, t.road != 0 ? Err::RoadInTheWay : Err::StationInTheWay, x, y, index);
        return index;
    }
    if (!road_track_compatible(t.road, after)) { // a road crosses here: only straight track at right angles
        problem(plan, Err::RoadInTheWay, x, y, index);
        return index;
    }
    if (!level_crossing_ok(m, x, y, t.road, after, formation, level)) { // ... on flat ground, at its level
        problem(plan, Err::NeedsFlatLand, x, y, index);
        return index;
    }
    // A one-metre climb carries one straight piece along it and nothing else; a tilt the
    // diagonals that run its way; a half level diagonals only.
    if (!rules::formation_carries(formation, after)) {
        problem(plan, Err::NeedsLevelTrack, x, y, index);
        return index;
    }
    // Night 5: only a reserved piece the new one touches or crosses holds it up (a parallel diagonal on the same tile
    // takes nothing from the train that holds the other).
    if (any_reserved_conflicting(w, ti, kLayerSurface, piece)) {
        problem(plan, Err::TrainInTheWay, x, y, index);
        return index;
    }
    const i64 junction = junction_price(t.track, piece);
    const i64 guideway = rail == kRailMaglev ? rules::piece_price(piece) * (kPriceGuidewayFactor - 1) : 0;
    price += junction + guideway;
    plan.cost_track += rules::piece_price(piece) + junction + guideway;
    item.cost = static_cast<i32>(price);
    plan.cost += price;
    Tile& e = ov.edit(ti);
    if (t.track == 0) e.rail = with_rail(e.rail, kLayerSurface, rail); // new track on the tile: its kind (more track joins the tile's kind)
    e.track = after;
    e.formation = formation;
    e.formation_level = static_cast<i8>(level);
    e.owner = company;
    for (int p = 0; p < kPieceCount; ++p) // no signal stays on what has become a junction
        if (surface_piece_in_conflict(after, static_cast<Piece>(p))) e.signals = static_cast<u16>(e.signals & ~(3u << (2 * p)));
    return index;
}

void plan_deck_or_bore(const World& w, Overlay& ov, Plan& plan, u8 company, const TrackItem& in) {
    const Map& m = w.map;
    PlanItem it;
    it.x = in.x;
    it.y = in.y;
    it.layer = in.layer;
    it.piece = in.piece;
    it.level = in.level;
    it.bridge_kind = in.bridge_kind;
    const i32 index = static_cast<i32>(plan.items.size());
    plan.items.push_back(it);
    PlanItem& item = plan.items.back();
    const i32 x = in.x;
    const i32 y = in.y;
    if (x < 1 || y < 1 || x >= m.width() - 1 || y >= m.height() - 1) {
        problem(plan, Err::OutOfMap, x, y, index);
        return;
    }
    if (in.piece != kPieceNS && in.piece != kPieceEW) {
        problem(plan, Err::NeedsLevelTrack, x, y, index); // bridges and tunnels carry straight track only
        return;
    }
    const u8 axis = in.piece == kPieceNS ? kAxisNS : kAxisEW;
    const u32 ti = m.tile_index(x, y);
    const Tile& t = ov.get(ti);
    const bool deck = in.layer == kLayerBridge;
    const u8 have = deck ? t.bridge : t.tunnel;
    const i32 have_level = deck ? t.bridge_level : t.tunnel_level;
    if (have != kAxisNone) {
        if (have == axis && have_level == in.level) item.action = PlanAction::Keep;
        else problem(plan, Err::AlreadyBuilt, x, y, index, have_level);
        return;
    }
    if ((t.flags & kTileBlocked) != 0 && deck) {
        problem(plan, Err::ObjectInTheWay, x, y, index); // nothing is bridged over a building
        return;
    }
    if ((t.flags & kTileRoadDeck) != 0) {
        problem(plan, Err::RoadInTheWay, x, y, index); // a road bridge is here
        return;
    }
    i64 price = rules::piece_price(static_cast<Piece>(in.piece));
    plan.cost_track += price;
    if (deck) {
        const rules::Fit fit = rules::fit_deck(m, *w.content, x, y, in.level, in.bridge_kind);
        if (fit.err != Err::Ok) {
            problem(plan, fit.err, x, y, index, fit.n1, fit.n2);
            return;
        }
        if (t.formation != kFormNone) {
            const i32 top = (formation_top_mm(t.formation, t.formation_level) + kLevelMm - 1) / kLevelMm;
            if (in.level - top < kUnderRail) {
                problem(plan, Err::NoClearance, x, y, index, in.level - top, kUnderRail);
                return;
            }
        }
        price += fit.price;
        plan.cost_bridge += fit.price;
    } else {
        const rules::Fit fit = rules::fit_bore(m, x, y, in.level);
        if (fit.err != Err::Ok) {
            problem(plan, fit.err, x, y, index, fit.n1, fit.n2);
            return;
        }
        if (t.formation != kFormNone && t.formation_level - in.level < kBoreHeadroom) {
            problem(plan, Err::NoCover, x, y, index, t.formation_level - in.level, kBoreHeadroom);
            return;
        }
        // A mouth where the bore does not continue: one portal per open end.
        i64 structure = fit.price;
        const int dx = axis == kAxisEW ? 1 : 0;
        const int dy = axis == kAxisNS ? 1 : 0;
        for (const int s : {-1, 1}) {
            const Tile& n = ov.get(m.tile_index(x + dx * s, y + dy * s));
            if (n.tunnel == axis && n.tunnel_level == in.level) structure -= kTunnelPortal / 2; // it joins a bore that paid for a mouth here
            else structure += kTunnelPortal / 2;
        }
        price += max_of<i64>(structure, fit.price);
        plan.cost_tunnel += max_of<i64>(structure, fit.price);
    }
    item.cost = static_cast<i32>(price);
    plan.cost += price;
    Tile& e = ov.edit(ti);
    if (deck) {
        e.bridge = axis;
        e.bridge_level = in.level;
        e.bridge_kind = in.bridge_kind;
    } else {
        e.tunnel = axis;
        e.tunnel_level = in.level;
    }
    e.rail = with_rail(e.rail, in.layer, static_cast<u8>(in.rail & 3));
    if (e.formation == kFormNone) e.owner = company;
}

// Track must run straight on from each end of a bridge for the length of its abutment.
void check_abutments(const World& w, const Overlay& ov, Plan& plan) {
    const Map& m = w.map;
    for (const auto& ch : ov.changed) {
        const i32 x = m.tile_x(ch.first);
        const i32 y = m.tile_y(ch.first);
        // Every bridge end within two tiles of a changed tile, along either axis.
        for (const u8 axis : {static_cast<u8>(kAxisNS), static_cast<u8>(kAxisEW)}) {
            const int dx = axis == kAxisEW ? 1 : 0;
            const int dy = axis == kAxisNS ? 1 : 0;
            for (int k = -3; k <= 3; ++k) {
                const i32 bx = x + dx * k;
                const i32 by = y + dy * k;
                if (!m.has_tile(bx, by)) continue;
                const Tile& b = ov.get(m.tile_index(bx, by));
                if (b.bridge != axis) continue;
                const i32 reach = rules::abutment_tiles(*w.content, b.bridge_kind);
                for (const int s : {-1, 1}) {
                    if (!m.has_tile(bx + dx * s, by + dy * s)) continue;
                    const Tile& first = ov.get(m.tile_index(bx + dx * s, by + dy * s));
                    if (first.bridge == axis && first.bridge_level == b.bridge_level) continue; // not an end
                    for (i32 n = 1; n <= reach; ++n) {
                        const i32 ax = bx + dx * s * n;
                        const i32 ay = by + dy * s * n;
                        if (!m.has_tile(ax, ay)) break;
                        const Tile& a = ov.get(m.tile_index(ax, ay));
                        if (a.track == 0) break; // nothing joins the bridge here (yet)
                        if (a.track != piece_bit(axis_piece(axis))) {
                            bool known = false;
                            for (const PlanProblem& pr : plan.problems) known = known || (pr.code == Err::BridgeNeedsStraight && pr.x == ax && pr.y == ay);
                            if (!known) {
                                i32 item = -1;
                                for (std::size_t i = 0; i < plan.items.size(); ++i)
                                    if (plan.items[i].x == ax && plan.items[i].y == ay && plan.items[i].layer == kLayerSurface) item = static_cast<i32>(i);
                                problem(plan, Err::BridgeNeedsStraight, ax, ay, item, reach);
                            }
                        }
                    }
                }
            }
        }
    }
}

// Height in millimetres of the layer's piece of tile `t` that ends at edge e, or kNoEnd when none does.
constexpr i32 kNoEnd = -1000000;
i32 end_level(const Tile& t, int layer, Edge e) {
    if (layer == kLayerSurface) {
        for (int p = 0; p < kPieceCount; ++p)
            if ((t.track & (1u << p)) != 0 && (kPieceEndA[p] == e || kPieceEndB[p] == e)) return formation_edge_mm(t.formation, t.formation_level, e);
        return kNoEnd;
    }
    if (layer == kLayerGuide) {
        for (int p = 0; p < kPieceCount; ++p)
            if ((t.guide & (1u << p)) != 0 && (kPieceEndA[p] == e || kPieceEndB[p] == e)) return formation_edge_mm(t.guide_form, t.guide_level, e);
        return kNoEnd;
    }
    const u8 axis = layer == kLayerBridge ? t.bridge : t.tunnel;
    if (axis == kAxisNone) return kNoEnd;
    const Piece p = axis_piece(axis);
    if (kPieceEndA[p] != e && kPieceEndB[p] != e) return kNoEnd;
    return (layer == kLayerBridge ? t.bridge_level : t.tunnel_level) * kLevelMm;
}

// Rails that meet must meet at one level. Two pieces that end at the same point from either
// side are either joined (the same level) or one passes well clear of the other; anything
// in between is a step in the track.
void check_joints(const World& w, const Overlay& ov, Plan& plan) {
    const Map& m = w.map;
    for (const auto& ch : ov.changed) {
        const i32 x = m.tile_x(ch.first);
        const i32 y = m.tile_y(ch.first);
        for (int e = 0; e < 4; ++e) {
            const i32 nx = x + kEdgeDx[e];
            const i32 ny = y + kEdgeDy[e];
            if (!m.has_tile(nx, ny)) continue;
            const Tile& n = ov.get(m.tile_index(nx, ny));
            for (int la = 0; la < 4; ++la) {
                const i32 mine = end_level(ch.second, la, static_cast<Edge>(e));
                if (mine == kNoEnd) continue;
                bool joined = false;
                i32 step = 0;
                i32 other = 0;
                for (int lb = 0; lb < 4; ++lb) {
                    const i32 theirs = end_level(n, lb, opposite_edge(static_cast<Edge>(e)));
                    if (theirs == kNoEnd) continue;
                    if (theirs == mine) joined = true;
                    else if (abs_of(theirs - mine) < kUnderRail * kLevelMm && (step == 0 || abs_of(theirs - mine) < abs_of(step))) {
                        step = theirs - mine;
                        other = theirs;
                    }
                }
                if (joined || step == 0) continue;
                bool known = false;
                for (const PlanProblem& pr : plan.problems)
                    known = known || (pr.code == Err::FormationDiffers && ((pr.x == x && pr.y == y) || (pr.x == nx && pr.y == ny)));
                if (known) continue;
                i32 item = -1;
                for (std::size_t i = 0; i < plan.items.size(); ++i)
                    if (plan.items[i].x == x && plan.items[i].y == y && plan.items[i].layer == la) item = static_cast<i32>(i);
                problem(plan, Err::FormationDiffers, x, y, item, other / kLevelMm, mine / kLevelMm);
            }
        }
    }
}

// Night 5, the player's rules (docs/mechanics/02 "Night 5: deterministic building"): a line turns at most 45 degrees at
// a joint, and two kinks (45 degree joints not on a big curve) stand at least kKinkGap pieces apart, kKinkCorner when
// they turn the same way (two of them make a 90 degree corner). Checked for every run of straight-on pieces that has a
// new piece in it or at a kink at its ends, on the track as it stands after the command (the overlay).
constexpr i32 kKinkGap = 2;    // pieces between two kinks that turn opposite ways (a jog, a crossover between tracks)
constexpr i32 kKinkCorner = 4; // pieces between two kinks that turn the same way: two tiles of diagonal
void check_kinks(const World& w, const Overlay& ov, const std::vector<TrackItem>& items, const std::vector<TrackCurve>& curves, Plan& plan) {
    const Map& m = w.map;
    std::vector<u32> fresh; // (tile << 3 | piece) of the command's own surface pieces
    for (const TrackItem& it : items)
        if (it.layer == kLayerSurface && it.piece < kPieceCount && m.has_tile(it.x, it.y)) fresh.push_back(m.tile_index(it.x, it.y) << 3 | it.piece);
    std::sort(fresh.begin(), fresh.end());
    fresh.erase(std::unique(fresh.begin(), fresh.end()), fresh.end());
    if (fresh.empty()) return;
    std::vector<u32> curved; // the same for pieces on big curves (the command's and those there)
    for (const TrackCurve& cv : curves) {
        CurveInfo info;
        if (!curve_walk(m, cv, info)) continue;
        for (const u32 r : info.pieces) curved.push_back(ref_tile(r) << 3 | ref_piece(r));
    }
    std::sort(curved.begin(), curved.end());
    const auto key = [](PieceRef r) { return ref_tile(r) << 3 | static_cast<u32>(ref_piece(r)); };
    const auto is_fresh = [&](PieceRef r) { return std::binary_search(fresh.begin(), fresh.end(), key(r)); };
    const auto on_curve = [&](PieceRef r) { return std::binary_search(curved.begin(), curved.end(), key(r)) || curve_at(m, r) >= 0; };
    // The directed surface pieces that leave node (tile ti, edge e) into the tile beyond it.
    const auto beyond = [&](u32 ti, Edge e, std::vector<PieceRef>& out) {
        out.clear();
        const i32 nx = m.tile_x(ti) + kEdgeDx[e], ny = m.tile_y(ti) + kEdgeDy[e];
        if (!m.has_tile(nx, ny)) return;
        const u32 tj = m.tile_index(nx, ny);
        const u8 track = ov.get(tj).track;
        const Edge in = opposite_edge(e);
        for (int pc = 0; pc < kPieceCount; ++pc) {
            if ((track & (1u << pc)) == 0) continue;
            if (kPieceEndA[pc] == in) out.push_back(make_ref(tj, kLayerSurface, static_cast<Piece>(pc), 0));
            else if (kPieceEndB[pc] == in) out.push_back(make_ref(tj, kLayerSurface, static_cast<Piece>(pc), 1));
        }
    };
    std::vector<PieceRef> next;
    std::vector<u32> seen; // runs already judged: their first piece
    for (const u32 f : fresh) {
        for (u32 dir = 0; dir < 2; ++dir) {
            // Candidates: the new piece itself, and the pieces beyond its two ends (their runs may end at a new kink).
            std::vector<PieceRef> cands{make_ref(f >> 3, kLayerSurface, static_cast<Piece>(f & 7u), dir)};
            beyond(f >> 3, ref_exit_edge(cands[0]), next);
            for (const PieceRef r : next) cands.push_back(r);
            for (const PieceRef c0 : cands) {
                if (on_curve(c0)) continue;
                const u32 h = ref_heading(c0);
                // The run: straight on backwards and forwards (a unique straight-on piece each way), at most 8 pieces.
                PieceRef first = c0, last = c0;
                i32 len = 1;
                bool involved = is_fresh(c0);
                for (int g = 0; g < 8; ++g) {
                    beyond(ref_tile(first), ref_entry_edge(first), next); // pieces beyond the run's start, directed away from it
                    PieceRef back = 0;
                    int n = 0;
                    for (const PieceRef r : next) if (ref_heading(ref_reverse(r)) == h) { back = ref_reverse(r); ++n; }
                    if (n != 1 || on_curve(back)) break;
                    first = back; ++len; involved = involved || is_fresh(back);
                }
                for (int g = 0; g < 8; ++g) {
                    beyond(ref_tile(last), ref_exit_edge(last), next);
                    PieceRef on = 0;
                    int n = 0;
                    for (const PieceRef r : next) if (ref_heading(r) == h) { on = r; ++n; }
                    if (n != 1 || on_curve(on)) break;
                    last = on; ++len; involved = involved || is_fresh(on);
                }
                if (len >= kKinkCorner) continue;
                const u32 id = static_cast<u32>(first);
                if (std::binary_search(seen.begin(), seen.end(), id)) continue;
                // Kinks at both ends: pieces turning 45 degrees into the run's start and out of its end (no straight on).
                std::vector<std::pair<int, bool>> ins, outs; // (turn sign, involves a new piece)
                beyond(ref_tile(first), ref_entry_edge(first), next);
                bool straight_in = false;
                for (const PieceRef r : next) {
                    const PieceRef into = ref_reverse(r);
                    const int t = heading_turn(ref_heading(into), h);
                    if (t == 0) straight_in = true;
                    else if ((t == 1 || t == -1) && !on_curve(into)) ins.push_back({t, is_fresh(into)});
                }
                beyond(ref_tile(last), ref_exit_edge(last), next);
                bool straight_out = false;
                for (const PieceRef r : next) {
                    const int t = heading_turn(h, ref_heading(r));
                    if (t == 0) straight_out = true;
                    else if ((t == 1 || t == -1) && !on_curve(r)) outs.push_back({t, is_fresh(r)});
                }
                if (straight_in || straight_out) continue; // points: the line goes on straight there, the kink is a turnout's
                bool bad = false, corner = false;
                for (const auto& a : ins)
                    for (const auto& b : outs) {
                        if (!(involved || a.second || b.second)) continue;
                        const bool same = a.first == b.first;
                        if (len < (same ? kKinkCorner : kKinkGap)) { bad = true; corner = corner || same; }
                    }
                if (!bad) continue;
                seen.insert(std::upper_bound(seen.begin(), seen.end(), id), id);
                const i32 x = m.tile_x(ref_tile(c0)), y = m.tile_y(ref_tile(c0));
                i32 item = -1;
                for (std::size_t i = 0; i < plan.items.size(); ++i)
                    if (plan.items[i].x == x && plan.items[i].y == y && plan.items[i].layer == kLayerSurface && plan.items[i].piece == ref_piece(c0)) item = static_cast<i32>(i);
                problem(plan, Err::KinkTooClose, x, y, item, corner ? kKinkCorner : kKinkGap, corner ? 1 : 0);
            }
        }
    }
}

// Base prices times the tier's factor, item by item and in each column.
void scale_plan(const World& w, Plan& plan) {
    const TierRules* t = w.tier_rules();
    if (t == nullptr || t->build_permille == 1000) return;
    const i32 f = t->build_permille;
    for (PlanItem& it : plan.items) it.cost = static_cast<i32>(scale_permille(it.cost, f));
    plan.cost_track = scale_permille(plan.cost_track, f);
    plan.cost_earth = scale_permille(plan.cost_earth, f);
    plan.cost_bridge = scale_permille(plan.cost_bridge, f);
    plan.cost_tunnel = scale_permille(plan.cost_tunnel, f);
    plan.cost_vehicles = scale_permille(plan.cost_vehicles, f);
    plan.cost = plan.cost_track + plan.cost_earth + plan.cost_bridge + plan.cost_tunnel + plan.cost_vehicles;
}

void finish_money(const World& w, const Command& c, Plan& plan) {
    if (c.type != CmdType::Undo) scale_plan(w, plan); // an undo gives back what was paid
    const Company& co = w.companies[c.company];
    plan.available = co.unlimited ? (static_cast<i64>(1) << 60) : co.money;
    if (co.unlimited) return;
    if (plan.cost > co.money) problem(plan, Err::NotEnoughMoney, -1, -1, -1, static_cast<i32>(min_of<i64>(plan.cost, 0x7FFFFFFF)), static_cast<i32>(clamp_of<i64>(co.money, 0, 0x7FFFFFFF)));
}

// ---- The line described: parts and side profile (docs/mechanics/19 4.3) ---------

// The height (mm) of the land at the middle of a tile's edge: the mean of its two corners.
i32 edge_ground_mm(const Map& m, i32 x, i32 y, Edge e) {
    static constexpr int kCx[4][2] = {{0, 1}, {1, 1}, {0, 1}, {0, 0}}; // S, E, N, W: the corners' x offsets
    static constexpr int kCy[4][2] = {{0, 0}, {0, 1}, {1, 1}, {0, 1}};
    return (m.corner(x + kCx[e][0], y + kCy[e][0]) + m.corner(x + kCx[e][1], y + kCy[e][1])) * kLevelMm / 2;
}

// Height (mm) of an item's track at one of its ends.
i32 item_edge_mm(const PlanItem& it, Edge e) {
    if (it.layer == kLayerSurface) return formation_edge_mm(it.formation, it.level, e);
    return it.level * kLevelMm;
}

// A plan's items that run end to end, start to finish: their parts and profile. `wanted_h2` (half
// metres, -1 none) is the level the drag asked for at the far end; when the line does not get
// there, the plan says why (the climb is too steep for the route: `climb_m` the most it can climb).
// Track relaid at a new level (TrackItem::relay; items [first, end) of the plan): one part.
void describe_relaid(Plan& plan, std::size_t first) {
    if (first >= plan.items.size()) return;
    PlanPart p;
    p.kind = PartKind::Relaid;
    p.first_item = static_cast<i32>(first);
    for (std::size_t i = first; i < plan.items.size() && plan.items[i].what == PlanWhat::Track; ++i) {
        const PlanItem& it = plan.items[i];
        p.last_item = static_cast<i32>(i);
        p.tiles += 1;
        p.length_m += kPieceLenMm[it.piece < kPieceCount ? it.piece : 0];
        for (const i8 d : it.d) p.extent_m = max_of(p.extent_m, abs_of(static_cast<i32>(d)));
        p.cost += it.cost;
        p.bad = p.bad || it.bad;
    }
    p.length_m = (p.length_m + 500) / 1000;
    plan.parts.push_back(p);
}

// The town's buildings a line buys and clears (PlanWhat::Building items): one part.
void describe_bought(Plan& plan) {
    PlanPart p;
    p.kind = PartKind::Cleared;
    p.first_item = -1;
    for (std::size_t i = 0; i < plan.items.size(); ++i) {
        const PlanItem& it = plan.items[i];
        if (it.what != PlanWhat::Building) continue;
        if (p.first_item < 0) p.first_item = static_cast<i32>(i);
        p.last_item = static_cast<i32>(i);
        p.tiles += 1; // buildings
        p.cost += it.cost;
    }
    if (p.first_item >= 0) plan.parts.push_back(p);
}

// `chain`: how many of the plan's items, from the first, make the line (the rest relay track that is there).
void describe_line(const World& w, Plan& plan, i32 wanted_h2, i32 climb_m, std::size_t chain, std::size_t twin = 0) {
    const Map& m = w.map;
    const std::size_t n = min_of(chain, plan.items.size());
    if (n == 0) return;
    for (std::size_t i = 0; i < n; ++i)
        if (const PlanItem& it = plan.items[i]; it.what != PlanWhat::Track || it.layer > kLayerTunnel || it.piece >= kPieceCount || !m.has_tile(it.x, it.y)) return;
    // The chain: each item's entry and exit edge.
    std::vector<Edge> entry(n), exit_edge(n);
    const auto node_of = [](const PlanItem& it, Edge e) { return std::pair<i32, i32>{it.x * 2 + kEdgeHx[e], it.y * 2 + kEdgeHy[e]}; };
    for (std::size_t i = 0; i < n; ++i) {
        const PlanItem& it = plan.items[i];
        const Edge a = kPieceEndA[it.piece];
        const Edge b = kPieceEndB[it.piece];
        if (i == 0) {
            if (n == 1) {
                entry[0] = a;
                exit_edge[0] = b;
                continue;
            }
            const PlanItem& nx = plan.items[1];
            const auto na = node_of(nx, kPieceEndA[nx.piece]);
            const auto nb = node_of(nx, kPieceEndB[nx.piece]);
            const bool b_joins = node_of(it, b) == na || node_of(it, b) == nb;
            const bool a_joins = node_of(it, a) == na || node_of(it, a) == nb;
            if (!a_joins && !b_joins) return;
            entry[0] = b_joins ? a : b;
            exit_edge[0] = b_joins ? b : a;
            continue;
        }
        const auto at = node_of(plan.items[i - 1], exit_edge[i - 1]);
        if (node_of(it, a) == at) {
            entry[i] = a;
            exit_edge[i] = b;
        } else if (node_of(it, b) == at) {
            entry[i] = b;
            exit_edge[i] = a;
        } else {
            return; // not one line
        }
    }
    // The profile.
    plan.profile.resize(n + 1);
    const auto water_at = [&](i32 x, i32 y, Edge e) {
        i32 wmm = kNoWaterMm;
        for (int side = 0; side < 2; ++side) {
            const i32 tx = side == 0 ? x : x + kEdgeDx[e];
            const i32 ty = side == 0 ? y : y + kEdgeDy[e];
            if (!m.has_tile(tx, ty)) continue;
            const Tile& t = m.tile(tx, ty);
            if (t.ground == static_cast<u8>(Ground::Water)) wmm = max_of(wmm, t.water_level * kLevelMm);
        }
        return wmm;
    };
    i32 dist = 0;
    for (std::size_t k = 0; k <= n; ++k) {
        ProfilePoint& pt = plan.profile[k];
        const PlanItem& it = plan.items[k == 0 ? 0 : k - 1];
        const Edge e = k == 0 ? entry[0] : exit_edge[k - 1];
        if (k > 0) dist += kPieceLenMm[it.piece];
        pt.dist_mm = dist;
        pt.ground_mm = edge_ground_mm(m, it.x, it.y, e);
        pt.water_mm = water_at(it.x, it.y, e);
        pt.track_mm = item_edge_mm(it, e);
        pt.layer = it.layer;
        pt.bad = k > 0 && it.bad;
    }
    // The parts: each item's kind, then runs of one kind.
    struct One {
        PartKind kind;
        i32 extent;
        u8 bridge_kind;
    };
    std::vector<One> one(n);
    for (std::size_t i = 0; i < n; ++i) {
        const PlanItem& it = plan.items[i];
        i32 h[4];
        rules::corners_of(m, it.x, it.y, h);
        const i32 lowest = min_of(min_of(h[0], h[1]), min_of(h[2], h[3]));
        const i32 highest = max_of(max_of(h[0], h[1]), max_of(h[2], h[3]));
        One& o = one[i];
        o.bridge_kind = 0;
        if (it.layer == kLayerBridge) {
            o.kind = PartKind::Bridge;
            o.extent = it.level - lowest;
            o.bridge_kind = it.bridge_kind;
        } else if (it.layer == kLayerTunnel) {
            o.kind = PartKind::Tunnel;
            o.extent = max_of(0, highest - it.level);
        } else if (m.tile(it.x, it.y).road != 0) {
            o.kind = PartKind::Crossing;
            o.extent = 0;
        } else {
            i32 fill = 0, cut = 0;
            for (const i8 d : it.d) {
                fill = max_of(fill, static_cast<i32>(d));
                cut = max_of(cut, -static_cast<i32>(d));
            }
            o.kind = cut > 1 ? PartKind::Cutting : (fill > 1 ? PartKind::Embankment : PartKind::Ground);
            o.extent = o.kind == PartKind::Cutting ? cut : (o.kind == PartKind::Embankment ? fill : max_of(fill, cut));
        }
    }
    std::vector<PlanPart> parts;
    const auto add = [&](PlanPart& p, std::size_t i) {
        const PlanItem& it = plan.items[i];
        p.last_item = static_cast<i32>(i);
        p.tiles += 1;
        p.length_m += kPieceLenMm[it.piece]; // millimetres until the end
        p.extent_m = max_of(p.extent_m, one[i].extent);
        p.cost += it.cost;
        p.bad = p.bad || it.bad;
    };
    for (std::size_t i = 0; i < n; ++i) {
        const bool same = !parts.empty() && parts.back().kind == one[i].kind && (one[i].kind != PartKind::Bridge || parts.back().bridge_kind == one[i].bridge_kind);
        if (!same) {
            PlanPart p;
            p.kind = one[i].kind;
            p.first_item = static_cast<i32>(i);
            p.bridge_kind = one[i].bridge_kind;
            parts.push_back(p);
        }
        add(parts.back(), i);
    }
    // A bank or a cutting that touches the ground for a tile stays one part.
    std::vector<PlanPart> merged;
    for (std::size_t k = 0; k < parts.size(); ++k) {
        const PlanPart& p = parts[k];
        if (p.kind == PartKind::Ground && p.tiles < 2 && !merged.empty() && k + 1 < parts.size() && merged.back().kind == parts[k + 1].kind &&
            (merged.back().kind == PartKind::Embankment || merged.back().kind == PartKind::Cutting)) {
            PlanPart& into = merged.back();
            for (const PlanPart* q : {static_cast<const PlanPart*>(&p), static_cast<const PlanPart*>(&parts[k + 1])}) {
                into.last_item = q->last_item;
                into.tiles += q->tiles;
                into.length_m += q->length_m;
                into.extent_m = max_of(into.extent_m, q->kind == into.kind ? q->extent_m : 0);
                into.cost += q->cost;
                into.bad = into.bad || q->bad;
            }
            ++k;
            continue;
        }
        merged.push_back(p);
    }
    for (PlanPart& p : merged) {
        p.length_m = (p.length_m + 500) / 1000;
        if (p.kind != PartKind::Bridge && p.kind != PartKind::Tunnel) continue;
        // Why it is there: what it crosses, else the land.
        Err why = p.kind == PartKind::Bridge ? Err::GroundTooLow : Err::GroundTooHigh;
        for (i32 i = p.first_item; i <= p.last_item; ++i) {
            const Tile& t = m.tile(plan.items[static_cast<std::size_t>(i)].x, plan.items[static_cast<std::size_t>(i)].y);
            if (t.ground == static_cast<u8>(Ground::Water)) why = Err::WaterInTheWay;
            else if (t.road != 0 && why != Err::WaterInTheWay) why = Err::RoadInTheWay;
            else if (t.formation != kFormNone && why != Err::WaterInTheWay && why != Err::RoadInTheWay) why = Err::TrackInTheWay;
            else if ((t.flags & kTileBlocked) != 0 && p.kind == PartKind::Tunnel && why == Err::GroundTooHigh) why = Err::ObjectInTheWay;
        }
        p.why = why;
    }
    plan.parts = std::move(merged);
    // The far end where the drag asked for it?
    if (wanted_h2 >= 0 && plan.profile.back().track_mm != wanted_h2 * 500) {
        PlanProblem pr;
        pr.code = Err::ClimbTooSteep;
        pr.x = plan.items[n - 1].x;
        pr.y = plan.items[n - 1].y;
        pr.item = static_cast<i32>(n - 1);
        pr.n1 = (abs_of(wanted_h2 * 500 - plan.profile.front().track_mm) + kLevelMm / 2) / kLevelMm;
        pr.n2 = climb_m;
        pr.node = static_cast<i32>(n); // the line is whole up to its end; only the end's level differs
        plan.problems.insert(plan.problems.begin(), pr);
        plan.items[n - 1].bad = true;
        plan.parts.back().bad = true;
        plan.profile.back().bad = true;
    }
    describe_relaid(plan, n + twin); // (a double track's second line follows the first: the parts describe the first)
}

// A station's or a depot's levelled site: one part.
void describe_site(const Plan& in, Plan& plan) {
    PlanPart p;
    p.kind = PartKind::Site;
    p.first_item = -1;
    for (std::size_t i = 0; i < in.items.size(); ++i) {
        const PlanItem& it = in.items[i];
        if (it.what != PlanWhat::Platform && it.what != PlanWhat::Depot) continue;
        if (p.first_item < 0) p.first_item = static_cast<i32>(i);
        p.last_item = static_cast<i32>(i);
        p.tiles += 1;
        p.length_m += kTileMm / kLevelMm;
        for (const i8 d : it.d) p.extent_m = max_of(p.extent_m, abs_of(static_cast<i32>(d)));
        p.cost += it.cost;
        p.bad = p.bad || it.bad;
    }
    if (p.first_item >= 0) plan.parts.push_back(p);
    // Track relaid for it (the ramps): the Track items before the platform's.
    std::size_t relaid = 0;
    while (relaid < in.items.size() && in.items[relaid].what == PlanWhat::Track) ++relaid;
    if (relaid > 0) {
        Plan only;
        only.items.assign(in.items.begin(), in.items.begin() + static_cast<std::ptrdiff_t>(relaid));
        describe_relaid(only, 0);
        plan.parts.push_back(only.parts[0]);
    }
}

// ---- LayTrack ----------------------------------------------------------------

// ---- The elevated guideway (docs/core/api.md 17.8) ----------------------------------------

// The lowest edge of a formation, mm (a climbing one is lower at one side).
i32 formation_low_mm(u8 formation, i32 level) {
    i32 lo = formation_edge_mm(formation, level, kEdgeS);
    for (const Edge e : {kEdgeE, kEdgeN, kEdgeW}) lo = min_of(lo, formation_edge_mm(formation, level, e));
    return lo;
}

// How tall the blocking objects are on each tile that the plan's guideway pieces cross (one pass
// over the objects, only when there is a blocked tile to ask about).
std::vector<std::pair<u32, i32>> guide_heights_below(const World& w, const std::vector<TrackItem>& items) {
    const Map& m = w.map;
    std::vector<u32> want;
    for (const TrackItem& in : items)
        if (in.layer == kLayerGuide && m.has_tile(in.x, in.y) && (m.tile(in.x, in.y).flags & (kTileBlocked | kTilePylon)) == kTileBlocked) want.push_back(m.tile_index(in.x, in.y));
    std::vector<std::pair<u32, i32>> out;
    if (want.empty()) return out;
    std::sort(want.begin(), want.end());
    want.erase(std::unique(want.begin(), want.end()), want.end());
    for (u32 i = 0; i < m.objects.slot_count(); ++i) {
        if (!m.objects.alive_at(i)) continue;
        const MapObject& o = m.objects.at(i);
        const ObjectType& ot = w.content->objects[o.type];
        if ((ot.flags & kObjBlocks) == 0 || ot.fp_w == 0) continue;
        const i32 fw = (o.rot & 1) != 0 ? ot.fp_h : ot.fp_w;
        const i32 fh = (o.rot & 1) != 0 ? ot.fp_w : ot.fp_h;
        const i32 x0 = (o.x_mm - fw * kHalfTileMm) / kTileMm;
        const i32 y0 = (o.y_mm - fh * kHalfTileMm) / kTileMm;
        for (i32 y = y0; y < y0 + fh; ++y)
            for (i32 x = x0; x < x0 + fw; ++x) {
                if (!m.has_tile(x, y)) continue;
                const u32 ti = m.tile_index(x, y);
                if (!std::binary_search(want.begin(), want.end(), ti)) continue;
                out.push_back({ti, ot.height_m});
            }
    }
    std::sort(out.begin(), out.end());
    return out;
}

// One guideway piece (with a pylon under it when the item asks, bridge_kind 1).
void plan_guide_piece(const World& w, Overlay& ov, Plan& plan, u8 company, const TrackItem& in, const std::vector<std::pair<u32, i32>>& tall) {
    const Map& m = w.map;
    PlanItem it;
    it.what = PlanWhat::Track;
    it.x = in.x;
    it.y = in.y;
    it.layer = kLayerGuide;
    it.piece = in.piece;
    it.formation = in.formation;
    it.level = in.level;
    it.bridge_kind = static_cast<u8>(in.bridge_kind & 1u);
    it.rail = kRailMaglev;
    const i32 index = static_cast<i32>(plan.items.size());
    plan.items.push_back(it);
    PlanItem& item = plan.items.back();
    const i32 x = in.x;
    const i32 y = in.y;
    if (x < 1 || y < 1 || x >= m.width() - 1 || y >= m.height() - 1) {
        problem(plan, Err::OutOfMap, x, y, index);
        return;
    }
    const u8 formation = in.formation;
    if (in.piece >= kPieceCount || form_kind(formation) < kFormFlat || form_kind(formation) > kFormTiltNW || (formation & ~(kFormKindMask | kFormHalf)) != 0 ||
        in.level < 0 || in.level > kMaxHeight) {
        problem(plan, Err::BadArgument, x, y, index);
        return;
    }
    const Piece piece = static_cast<Piece>(in.piece);
    const u32 ti = m.tile_index(x, y);
    const Tile& t = ov.get(ti);
    const bool want_pylon = (in.bridge_kind & 1u) != 0;
    const bool has_pylon = (t.flags & kTilePylon) != 0;
    const bool have = (t.guide & piece_bit(piece)) != 0 && t.guide_form == formation && t.guide_level == in.level;
    if (have && (!want_pylon || has_pylon)) {
        item.action = PlanAction::Keep; // dragging over your own guideway is harmless
        return;
    }
    if (t.guide != 0 && (t.guide_form != formation || t.guide_level != in.level)) {
        problem(plan, Err::FormationDiffers, x, y, index, t.guide_level);
        return;
    }
    if (t.owner != 0xFF && t.owner != company) {
        problem(plan, Err::NotOwner, x, y, index);
        return;
    }
    const u8 after = static_cast<u8>(t.guide | piece_bit(piece));
    if (!rules::formation_carries(formation, after)) {
        problem(plan, Err::NeedsLevelTrack, x, y, index);
        return;
    }
    if (!have && any_reserved(w, ti, kLayerGuide)) {
        problem(plan, Err::TrainInTheWay, x, y, index);
        return;
    }
    // Room under the beam for what lies below; on free land it may come down to the ground (a ramp's foot).
    const i32 low_mm = formation_low_mm(formation, in.level);
    const i32 ground = m.tile_high(x, y) * kLevelMm;
    i32 need = -1; // the lowest the beam's underside may be, or -1: free land
    // Over wired track (electric, high speed) its catenary needs more room: kGuideOverWiresMm.
    const bool wired = (t.track != 0 || t.station != 0) && rail_wired(rail_of(t, kLayerSurface));
    const i32 rail_base = max_of(ground, t.formation != kFormNone ? t.formation_level * kLevelMm : ground);
    if (t.track != 0 || t.station != 0 || t.depot != 0 || t.road != 0) need = rail_base + (wired ? kGuideOverWiresMm : kGuideOverMm);
    if (t.formation != kFormNone && t.track == 0) need = max_of(need, t.formation_level * kLevelMm + kGuideOverMm);
    if (t.bridge != kAxisNone) need = max_of(need, t.bridge_level * kLevelMm + (rail_wired(rail_of(t, kLayerBridge)) ? kGuideOverWiresMm : kGuideOverMm));
    if (t.ground == static_cast<u8>(Ground::Water)) need = max_of(need, t.water_level * kLevelMm + kLevelMm);
    if ((t.flags & (kTileBlocked | kTilePylon)) == kTileBlocked) {
        i32 h = 10; // something stands here: as tall as it is
        for (auto i = std::lower_bound(tall.begin(), tall.end(), std::pair<u32, i32>{ti, -1}); i != tall.end() && i->first == ti; ++i) h = max_of(h, i->second);
        if (h > kGuideOverBuildingMaxM) { // houses, terraces and low blocks it passes over; towers and tall blocks it goes round
            problem(plan, Err::ObjectInTheWay, x, y, index, 2, h);
            return;
        }
        need = max_of(need, ground + (h + kGuideOverBuildingM) * kLevelMm);
    }
    if (need >= 0 ? low_mm - kGuideBeamMm < need : low_mm < m.tile_low(x, y) * kLevelMm) {
        problem(plan, Err::NoClearance, x, y, index, max_of(0, (low_mm - kGuideBeamMm - ground) / kLevelMm), 1); // n2 1: a guideway's beam
        return;
    }
    i64 price = 0;
    if (!have) price += kPieceLenMm[piece] * kPriceGuideBeamPerKm / 1000000 + junction_price(t.guide, piece);
    if (want_pylon && !has_pylon) {
        // On a road only at its verge (a straight lane, street or main road); on track only at the
        // lineside of the company's own straight railway (the old corridor into a town).
        const bool lineside = t.track != 0 && track_takes_pylon(t) && t.owner == company;
        if ((t.road != 0 && !road_takes_pylon(t.road)) || (t.track != 0 && !lineside) || t.station != 0 || t.depot != 0 || (t.formation != kFormNone && !lineside) ||
            t.bridge != kAxisNone || (t.flags & kTileBlocked) != 0) {
            problem(plan, Err::NoPylonHere, x, y, index); // on a road only at its verge: a straight lane, street or main road
            return;
        }
        if (lineside && wired && low_mm - rail_base < kGuideLinesideWiresMm) { // its bracket over the wires
            problem(plan, Err::NoClearance, x, y, index, max_of(0, (low_mm - kGuideBeamMm - rail_base) / kLevelMm), 2);
            return;
        }
        const i32 height = low_mm / kLevelMm - m.tile_low(x, y);
        if (height > kGuidePylonMaxM) {
            problem(plan, Err::NoPylonHere, x, y, index, height);
            return;
        }
        price += guide_pylon_price(height, t.ground == static_cast<u8>(Ground::Water));
    }
    item.cost = static_cast<i32>(price);
    plan.cost += price;
    plan.cost_track += price;
    Tile& e = ov.edit(ti);
    e.guide = after;
    e.guide_form = formation;
    e.guide_level = static_cast<i8>(in.level);
    e.owner = company;
    e.rail = with_rail(e.rail, kLayerGuide, kRailMaglev);
    for (int p = 0; p < kPieceCount; ++p) // no signal stays on what has become a junction
        if (surface_piece_in_conflict(after, static_cast<Piece>(p))) e.guide_signals = static_cast<u16>(e.guide_signals & ~(3u << (2 * p)));
    if (want_pylon) e.flags = static_cast<u8>(e.flags | kTileBlocked | kTilePylon);
}

// A guideway piece on a tile, in the overlay: (tile, piece, direction).
struct GuideStep {
    u32 ti;
    Piece piece;
    u32 dir;
};

// The next guideway piece beyond `s` (the one joining its exit at the same height), or false.
bool guide_next(const Map& m, const Overlay& ov, const GuideStep& s, GuideStep& out) {
    const Tile& t = ov.get(s.ti);
    const Edge e = s.dir == 0 ? kPieceEndB[s.piece] : kPieceEndA[s.piece];
    const i32 z = formation_edge_mm(t.guide_form, t.guide_level, e);
    const i32 nx = m.tile_x(s.ti) + kEdgeDx[e];
    const i32 ny = m.tile_y(s.ti) + kEdgeDy[e];
    if (!m.has_tile(nx, ny)) return false;
    const u32 ni = m.tile_index(nx, ny);
    const Tile& n = ov.get(ni);
    const Edge back = opposite_edge(e);
    if (n.guide == 0 || formation_edge_mm(n.guide_form, n.guide_level, back) != z) return false;
    const u32 h = kPieceHeading[s.piece][s.dir];
    for (int p = 0; p < kPieceCount; ++p) {
        if ((n.guide & (1u << p)) == 0) continue;
        const u32 dir = kPieceEndA[p] == back ? 0u : (kPieceEndB[p] == back ? 1u : 2u);
        if (dir == 2 || heading_turn(h, kPieceHeading[p][dir]) == 2) continue;
        out = GuideStep{ni, static_cast<Piece>(p), dir};
        return true;
    }
    return false;
}

// A guideway that ends where track on the ground (or a depot) meets it at the same height rests on it.
bool guide_meets_ground_track(const Map& m, const Overlay& ov, const GuideStep& s) {
    const Tile& t = ov.get(s.ti);
    const Edge e = s.dir == 0 ? kPieceEndB[s.piece] : kPieceEndA[s.piece];
    const i32 nx = m.tile_x(s.ti) + kEdgeDx[e];
    const i32 ny = m.tile_y(s.ti) + kEdgeDy[e];
    if (!m.has_tile(nx, ny)) return false;
    const Tile& n = ov.get(m.tile_index(nx, ny));
    const Edge back = opposite_edge(e);
    for (int p = 0; p < kPieceCount; ++p)
        if ((n.track & (1u << p)) != 0 && (kPieceEndA[p] == back || kPieceEndB[p] == back))
            return formation_edge_mm(n.formation, n.formation_level, back) == formation_edge_mm(t.guide_form, t.guide_level, e);
    return false;
}

// What carries a guideway tile: a pylon, a station, a depot, or the ground (a ramp's foot).
bool guide_supported(const Map& m, const Overlay& ov, u32 ti) {
    const Tile& t = ov.get(ti);
    if ((t.flags & kTilePylon) != 0 || t.station != 0 || t.depot != 0) return true;
    return formation_low_mm(t.guide_form, t.guide_level) <= m.tile_high(m.tile_x(ti), m.tile_y(ti)) * kLevelMm + kLevelMm;
}

// ---- Big curves (docs/core/api.md 8.1) ----------------------------------------

u8 layer_mask(const Tile& t, u8 layer) { return layer == kLayerGuide ? t.guide : t.track; }

// Is a curve whole in the overlay: its pieces there, no other track on its tiles' layer, and
// nothing joining it at its two ends but straight track going on? Else the problem and where.
bool curve_whole(const Map& m, const Overlay& ov, const TrackCurve& cv, const CurveInfo& info, Err& why, i32& wx, i32& wy) {
    for (const u32 r : info.pieces) {
        const u8 mask = layer_mask(ov.get(ref_tile(r)), cv.layer);
        wx = m.tile_x(ref_tile(r));
        wy = m.tile_y(ref_tile(r));
        if ((mask & piece_bit(ref_piece(r))) == 0) {
            why = Err::CurveOffTrack;
            return false;
        }
        if (mask != piece_bit(ref_piece(r))) {
            why = Err::CurveInTheWay;
            return false;
        }
        if (ov.get(ref_tile(r)).station != 0) { // a platform stands on straight track, not on an arc
            why = Err::PlatformOnCurve;
            return false;
        }
    }
    // Its ends: beyond A, at most one piece, arriving with the heading in; beyond B, at most one,
    // leaving with the heading out.
    for (int end = 0; end < 2; ++end) {
        const u32 r = end == 0 ? ref_reverse(info.pieces.front()) : info.pieces.back(); // leaving the curve
        const Edge e = ref_exit_edge(r);
        const i32 nx = m.tile_x(ref_tile(r)) + kEdgeDx[e];
        const i32 ny = m.tile_y(ref_tile(r)) + kEdgeDy[e];
        if (!m.has_tile(nx, ny)) continue;
        const u8 mask = layer_mask(ov.get(m.tile_index(nx, ny)), cv.layer);
        const Edge back = opposite_edge(e);
        const u32 want = end == 0 ? (cv.heading + 4u) & 7u : static_cast<u32>((cv.heading + cv.turn) & 7);
        int n = 0;
        for (int p = 0; p < kPieceCount; ++p) {
            if ((mask & (1u << p)) == 0) continue;
            u32 dir = 2;
            if (kPieceEndA[p] == back) dir = 0;
            else if (kPieceEndB[p] == back) dir = 1;
            if (dir == 2) continue;
            ++n;
            if (n > 1 || kPieceHeading[p][dir] != want) {
                why = Err::CurveInTheWay;
                wx = nx;
                wy = ny;
                return false;
            }
        }
    }
    return true;
}

// Whether one of the plan's own pieces at this tile was refused (its problem says why; what follows
// from the piece being missing, a span or a curve off its track, is not said again).
bool item_refused_at(const Plan& plan, i32 x, i32 y) {
    for (const PlanProblem& pr : plan.problems)
        if (pr.item >= 0 && pr.x == x && pr.y == y) return true;
    return false;
}

// Every big curve, the map's and the new ones, still whole after this plan.
void check_curves(const World& w, const Overlay& ov, Plan& plan, const std::vector<TrackCurve>& adding, const std::vector<CurveInfo>& adding_info) {
    const Map& m = w.map;
    for (std::size_t i = 0; i < m.curves.size() + adding.size(); ++i) {
        const bool fresh = i >= m.curves.size();
        const TrackCurve& cv = fresh ? adding[i - m.curves.size()] : m.curves[i];
        const CurveInfo& info = fresh ? adding_info[i - m.curves.size()] : m.curve_info[i];
        if (!info.ok) continue;
        if (!fresh && ov.changed.empty()) continue;
        Err why = Err::Ok;
        i32 x = 0;
        i32 y = 0;
        if (!curve_whole(m, ov, cv, info, why, x, y) && !(why == Err::CurveOffTrack && item_refused_at(plan, x, y))) problem(plan, why, x, y, -1, cv.radius_mm / 1000);
    }
}

// The widest big curve a kink in the guideway at this piece would have room for (metres, whole):
// the straight runs either side of the bend, the shorter one the curve's tangent (as the drag's
// fit_curves has it), 0 when there is none.
i32 guide_kink_room_m(const Map& m, const Overlay& ov, u32 ti, Piece p) {
    i32 best = 0;
    for (u32 dir = 0; dir < 2; ++dir) {
        GuideStep st{ti, p, dir};
        GuideStep n{};
        if (!guide_next(m, ov, st, n)) continue;
        const u32 h_in = kPieceHeading[p][dir];
        const u32 h_out = kPieceHeading[n.piece][n.dir];
        if (h_in == h_out) continue;
        const auto run = [&](GuideStep s, u32 h) { // pieces in a row with heading h, from s on
            i64 um = 0;
            for (int k = 0; k < 512; ++k) {
                um += (h & 1u) != 0 ? 5656854 : 8000000;
                GuideStep nx{};
                if (!guide_next(m, ov, s, nx) || kPieceHeading[nx.piece][nx.dir] != h) break;
                s = nx;
            }
            return um;
        };
        const i64 back = run(GuideStep{ti, p, dir ^ 1u}, kPieceHeading[p][dir ^ 1u]);
        const i64 on = run(n, h_out);
        const i64 r_mm = min_of(back, on) * 1000 / kTan22Ppm;
        best = max_of(best, static_cast<i32>(min_of<i64>(r_mm / 1000, kCurveMaxRadiusMm / 1000)));
    }
    return best;
}

// Every guideway tile the plan touches: a support within the span either way, and wide curves.
void check_guide(const World& w, const Overlay& ov, Plan& plan, const std::vector<u32>& curve_keys) {
    const Map& m = w.map;
    for (const auto& ch : ov.changed) {
        const Tile& t = ch.second;
        if (t.guide == 0) continue;
        const i32 x = m.tile_x(ch.first);
        const i32 y = m.tile_y(ch.first);
        for (int p = 0; p < kPieceCount; ++p) {
            if ((t.guide & (1u << p)) == 0) continue;
            // Spans: the nearest support each way.
            if (!guide_supported(m, ov, ch.first)) {
                i32 reach[2] = {-1, -1};
                for (u32 dir = 0; dir < 2; ++dir) {
                    GuideStep s{ch.first, static_cast<Piece>(p), dir};
                    for (i32 k = 1; k <= 4 * kGuideMaxSpanTiles; ++k) { // (further than the span, to say how long it is)
                        GuideStep n{};
                        if (!guide_next(m, ov, s, n)) {
                            if (guide_meets_ground_track(m, ov, s)) reach[dir] = k; // it rests on the track it joins
                            else { // a piece of the plan refused there: its own problem says why
                                const Edge e = s.dir == 0 ? kPieceEndB[s.piece] : kPieceEndA[s.piece];
                                if (item_refused_at(plan, m.tile_x(s.ti) + kEdgeDx[e], m.tile_y(s.ti) + kEdgeDy[e])) reach[dir] = 0;
                            }
                            break;
                        }
                        if (guide_supported(m, ov, n.ti)) {
                            reach[dir] = k;
                            break;
                        }
                        s = n;
                    }
                }
                if (reach[0] < 0 || reach[1] < 0 || reach[0] + reach[1] > kGuideMaxSpanTiles) {
                    problem(plan, Err::SpanTooLong, x, y, -1, kGuideMaxSpanTiles * kTileMm / 1000,
                            reach[0] >= 0 && reach[1] >= 0 ? (reach[0] + reach[1]) * kTileMm / 1000 : 0); // n2 0: no support within 128 m
                    break;
                }
            }
            // Turns: only on big curves (a turn at either end of this piece where neither piece is on one).
            const PieceRef self = make_ref(ch.first, kLayerGuide, static_cast<Piece>(p), 0);
            const bool self_curved = std::binary_search(curve_keys.begin(), curve_keys.end(), ref_key(self));
            bool tight = false;
            for (u32 dir = 0; dir < 2 && !tight && !self_curved; ++dir) {
                GuideStep st{ch.first, static_cast<Piece>(p), dir};
                GuideStep n{};
                if (!guide_next(m, ov, st, n)) continue;
                const u32 h_here = kPieceHeading[p][dir];
                const u32 h_next = kPieceHeading[n.piece][n.dir];
                const PieceRef next = make_ref(n.ti, kLayerGuide, n.piece, 0);
                if (h_here != h_next && !std::binary_search(curve_keys.begin(), curve_keys.end(), ref_key(next))) tight = true;
            }
            if (tight) problem(plan, Err::CurveTooTight, x, y, -1, kGuideMinRadiusMm / 1000, guide_kink_room_m(m, ov, ch.first, static_cast<Piece>(p)));
        }
    }
}

void building_rect(const ObjectType& ot, const MapObject& o, i32& x0, i32& y0, i32& x1, i32& y1);
u32 town_building_at(const World& w, i32 x, i32 y);

// May a town's building be bought and cleared for the company's track or station? Houses, shops and
// the like; never a building the town keeps, an industry's, a survivor or a works.
bool buyable_building(const ObjectType& bt) { return !bt.keep && bt.plot != kPlotIndustry && bt.category == ObjCategory::Building && bt.per_people == 0; }

// A town's building standing on tile (x, y), bought and cleared for the company's track: its tiles freed in the
// overlay, its price on the plan. False when there is none to buy there (or it is bought already).
bool buy_building_at(const World& w, i32 x, i32 y, Plan& plan, Overlay& ov, std::vector<u32>& bought, std::vector<PlanItem>& gone) {
    const Map& m = w.map;
    const u32 b = town_building_at(w, x, y);
    const MapObject* bo = b != kNoId ? m.objects.get(b) : nullptr;
    if (bo == nullptr || !buyable_building(w.content->objects[bo->type]) || std::find(bought.begin(), bought.end(), b) != bought.end()) return false;
    const ObjectType& bt = w.content->objects[bo->type];
    i32 x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    building_rect(bt, *bo, x0, y0, x1, y1);
    for (i32 fy = y0; fy <= y1; ++fy)
        for (i32 fx = x0; fx <= x1; ++fx)
            if (m.has_tile(fx, fy)) {
                Tile& ft = ov.edit(m.tile_index(fx, fy));
                ft.flags = static_cast<u8>(ft.flags & ~kTileBlocked);
            }
    const i64 price = kPriceClearPerson * bt.population + kPriceClearTile * (x1 - x0 + 1) * (y1 - y0 + 1);
    PlanItem it;
    it.action = PlanAction::Remove;
    it.what = PlanWhat::Building;
    it.x = x0;
    it.y = y0;
    it.cost = static_cast<i32>(price);
    gone.push_back(it);
    plan.cost += price;
    plan.cost_track += price;
    bought.push_back(b);
    return true;
}

// LayTrack with a[4] bit 0 (docs/mechanics/19 4.6c): the town's buildings standing on its surface
// pieces' tiles are bought and cleared first, priced as for an elevated station's plaza.
void plan_buy_buildings(const World& w, const std::vector<TrackItem>& items, Plan& plan, Overlay& ov, std::vector<u32>& bought, std::vector<PlanItem>& gone) {
    const Map& m = w.map;
    for (const TrackItem& in : items) {
        if (in.layer != kLayerSurface || !m.has_tile(in.x, in.y)) continue;
        if ((ov.get(m.tile_index(in.x, in.y)).flags & (kTileBlocked | kTilePylon)) != kTileBlocked) continue;
        buy_building_at(w, in.x, in.y, plan, ov, bought, gone);
    }
}

// The tiles the new big curves on the surface pass over (track.h: curve_cover), sorted.
std::vector<u32> new_curve_cover(const Map& m, const std::vector<TrackCurve>& curves, const std::vector<CurveInfo>& infos) {
    std::vector<u32> cover;
    for (std::size_t i = 0; i < curves.size() && i < infos.size(); ++i)
        if (curves[i].layer == kLayerSurface) curve_cover(m, curves[i], infos[i], cover);
    std::sort(cover.begin(), cover.end());
    cover.erase(std::unique(cover.begin(), cover.end()), cover.end());
    return cover;
}

// The tiles a new big curve passes over beside its staircase (night 5): the arc and the trains on it cross them,
// so nothing that blocks may stand there. A town's building is bought with the rest (a[4] bit 0) or the curve is
// refused there; the forest on them goes (in the overlay, so an undo brings it back; loose trees and bushes go
// when it is laid).
void plan_curve_cover(const World& w, const Command& c, Plan& plan, Overlay& ov, std::vector<u32>* bought, std::vector<PlanItem>& gone, const std::vector<CurveInfo>& infos) {
    const Map& m = w.map;
    for (const u32 ti : new_curve_cover(m, plan.curves, infos)) {
        const Tile& t = ov.get(ti);
        const i32 x = m.tile_x(ti);
        const i32 y = m.tile_y(ti);
        if (t.forest_type != 0 || t.forest_density != 0) {
            Tile& e = ov.edit(ti);
            e.forest_type = 0;
            e.forest_density = 0;
        }
        if ((t.flags & (kTileBlocked | kTilePylon)) != kTileBlocked || t.track != 0 || item_refused_at(plan, x, y)) continue;
        if ((c.a[4] & 1) != 0 && bought != nullptr && buy_building_at(w, x, y, plan, ov, *bought, gone)) continue;
        problem(plan, Err::ObjectInTheWay, x, y, -1);
    }
}

void plan_lay_track(const World& w, const Command& c, Plan& plan, Overlay& ov, std::vector<u32>* bought = nullptr) {
    std::vector<TrackItem> items;
    track_items_of(c, items);
    std::vector<PlanItem> gone;
    if ((c.a[4] & 1) != 0 && bought != nullptr) plan_buy_buildings(w, items, plan, ov, *bought, gone);
    std::vector<TrackCurve> curves;
    track_curves_of(c, curves);
    if ((items.empty() && curves.empty()) || items.size() > 4096 || curves.size() > 64) {
        if (items.size() > 4096 || curves.size() > 64) problem(plan, Err::TooMany, -1, -1, -1);
        return;
    }
    plan.items.reserve(items.size());
    std::vector<std::pair<u32, i32>> tall;
    bool guide_heights_ready = false;
    for (const TrackItem& in : items) {
        if ((in.rail & 3) == kRailMaglev || in.layer == kLayerGuide) {
            const i32 from = w.content->available_from("track_maglev");
            if (from > 0 && w.cal.year < from) {
                problem(plan, Err::NotOnSale, in.x, in.y, -1, from);
                continue;
            }
        }
        if (in.layer == kLayerSurface) {
            const i32 at = plan_surface_piece(w, ov, plan, c.company, in.x, in.y, static_cast<Piece>(in.piece), in.formation, in.level, PlanWhat::Track, static_cast<u8>(in.rail & 3), in.relay);
            // Night 5 (the player's drag): a road is bridged or tunnelled, a level crossing only when asked for.
            if ((c.a[4] & 4) != 0 && in.piece < kPieceCount && w.map.has_tile(in.x, in.y)) {
                const Tile& was = w.map.tile(in.x, in.y);
                if (was.road != 0 && (was.track & piece_bit(static_cast<Piece>(in.piece))) == 0) {
                    // (one sentence for the tile: this one says what to do)
                    plan.problems.erase(std::remove_if(plan.problems.begin(), plan.problems.end(),
                                                       [&](const PlanProblem& pr) { return pr.code == Err::RoadInTheWay && pr.x == in.x && pr.y == in.y; }),
                                        plan.problems.end());
                    problem(plan, Err::RoadNeedsBridge, in.x, in.y, at, balance::kUnderRoad * 8 + 8);
                }
            }
        }
        else if (in.layer == kLayerBridge || in.layer == kLayerTunnel) plan_deck_or_bore(w, ov, plan, c.company, in);
        else if (in.layer == kLayerGuide) {
            if (!guide_heights_ready) {
                tall = guide_heights_below(w, items);
                guide_heights_ready = true;
            }
            plan_guide_piece(w, ov, plan, c.company, in, tall);
        } else problem(plan, Err::BadArgument, in.x, in.y, -1);
    }
    // Signals laid with the track (TrackItem::signals): on the pieces as the overlay now has them.
    for (std::size_t i = 0; i < items.size(); ++i) {
        const TrackItem& in = items[i];
        if (in.signals == 0 || !w.map.has_tile(in.x, in.y) || in.piece >= kPieceCount) continue;
        const u32 ti = w.map.tile_index(in.x, in.y);
        const Tile& t = ov.get(ti);
        const Layer layer = static_cast<Layer>(in.layer);
        const Piece piece = static_cast<Piece>(in.piece);
        const i32 at = i < plan.items.size() ? static_cast<i32>(i) : -1;
        if ((layer == kLayerSurface && surface_piece_in_conflict(t.track, piece)) || (layer == kLayerGuide && surface_piece_in_conflict(t.guide, piece))) {
            problem(plan, Err::SignalOnJunction, in.x, in.y, at);
            continue;
        }
        const int slot = signal_slot(layer, piece);
        const u8 have = static_cast<u8>((layer_signals(t, layer) >> (2 * slot)) & 3u);
        const u8 want = static_cast<u8>(have | (in.signals & 3));
        if (want == have) continue;
        for (const u8 b : {static_cast<u8>(1), static_cast<u8>(2)})
            if ((want & b) != 0 && (have & b) == 0) {
                plan.cost += kPriceSignal;
                plan.cost_track += kPriceSignal;
                if (at >= 0) plan.items[static_cast<std::size_t>(at)].cost += static_cast<i32>(kPriceSignal);
            }
        if (at >= 0) plan.items[static_cast<std::size_t>(at)].signal = want;
        Tile& e = ov.edit(ti);
        layer_signals(e, layer) = static_cast<u16>((layer_signals(e, layer) & ~(3u << (2 * slot))) | (static_cast<u32>(want) << (2 * slot)));
    }
    check_abutments(w, ov, plan);
    check_joints(w, ov, plan);
    if ((c.a[4] & 2) != 0) check_kinks(w, ov, items, curves, plan); // night 5: the player's drag
    // Its big curves: each one's staircase laid (now or before), at least the smallest radius.
    std::vector<CurveInfo> infos;
    for (const TrackCurve& cv : curves) {
        CurveInfo info;
        const i32 least = curve_least_radius_mm(w.map, cv.layer, cv.hx, cv.hy); // a guideway: 200 m near its stations, 400 m elsewhere
        const i32 at_x = cv.hx / 2;
        const i32 at_y = cv.hy / 2;
        if (cv.radius_mm < least) problem(plan, Err::CurveTooTight, at_x, at_y, -1, least / 1000, cv.radius_mm / 1000); // n2: the curve's own radius
        else if (!curve_walk(w.map, cv, info)) problem(plan, Err::OutOfMap, at_x, at_y, -1);
        else {
            bool dup = false;
            for (const TrackCurve& old : w.map.curves) dup = dup || old == cv;
            if (!dup) {
                plan.curves.push_back(cv);
                infos.push_back(std::move(info));
            }
        }
    }
    plan_curve_cover(w, c, plan, ov, bought, gone, infos);
    check_curves(w, ov, plan, plan.curves, infos);
    // New track that ends against a big curve without joining it (beside its staircase, where the
    // drawn curve passes): a line that only looks joined. Refused, naming the curve.
    {
        std::vector<u32> curve_keys;
        for (const auto& e : w.map.curve_index) curve_keys.push_back(e.first);
        for (const CurveInfo& info : infos)
            for (const u32 r : info.pieces) curve_keys.push_back(ref_key(r));
        std::sort(curve_keys.begin(), curve_keys.end());
        const Map& m = w.map;
        for (const TrackItem& in : items) {
            if ((in.layer != kLayerSurface && in.layer != kLayerGuide) || !m.has_tile(in.x, in.y) || curve_keys.empty()) continue;
            for (const Edge e : {kPieceEndA[in.piece], kPieceEndB[in.piece]}) {
                const i32 nx = in.x + kEdgeDx[e];
                const i32 ny = in.y + kEdgeDy[e];
                if (!m.has_tile(nx, ny)) continue;
                const u32 ni = m.tile_index(nx, ny);
                const u8 mask = layer_mask(ov.get(ni), in.layer);
                if (mask == 0) continue;
                bool joins = false;
                bool curved = false;
                for (int p = 0; p < kPieceCount; ++p) {
                    if ((mask & (1u << p)) == 0) continue;
                    joins = joins || kPieceEndA[p] == opposite_edge(e) || kPieceEndB[p] == opposite_edge(e);
                    curved = curved || std::binary_search(curve_keys.begin(), curve_keys.end(), ref_key(make_ref(ni, static_cast<Layer>(in.layer), static_cast<Piece>(p), 0)));
                }
                if (!joins && curved) problem(plan, Err::CurveInTheWay, nx, ny, -1);
            }
        }
    }
    if (guide_heights_ready || !curves.empty()) {
        std::vector<u32> keys;
        for (const auto& e : w.map.curve_index) keys.push_back(e.first);
        for (const CurveInfo& info : infos)
            for (const u32 r : info.pieces) keys.push_back(ref_key(r));
        std::sort(keys.begin(), keys.end());
        check_guide(w, ov, plan, keys);
    }
    plan.items.insert(plan.items.end(), gone.begin(), gone.end()); // the buildings bought, after the line's own items
}

// ---- LiftTrack ---------------------------------------------------------------

void plan_lift_track(const World& w, const Command& c, Plan& plan, Overlay& ov) {
    const Map& m = w.map;
    std::vector<TrackItem> items;
    track_items_of(c, items);
    if (items.size() > 4096) {
        problem(plan, Err::TooMany, -1, -1, -1);
        return;
    }
    for (const TrackItem& in : items) {
        if (!m.has_tile(in.x, in.y) || in.piece >= kPieceCount || in.layer > kLayerGuide) continue;
        const u32 ti = m.tile_index(in.x, in.y);
        const Tile& t = ov.get(ti);
        const Piece piece = static_cast<Piece>(in.piece);
        const PieceRef ref = make_ref(ti, static_cast<Layer>(in.layer), piece, 0);
        bool there = false;
        if (in.layer == kLayerSurface) there = (t.track & piece_bit(piece)) != 0;
        else if (in.layer == kLayerBridge) there = t.bridge != kAxisNone && axis_piece(t.bridge) == piece;
        else if (in.layer == kLayerGuide) there = (t.guide & piece_bit(piece)) != 0;
        else there = t.tunnel != kAxisNone && axis_piece(t.tunnel) == piece;
        if (!there) continue; // nothing to lift here
        PlanItem it;
        it.action = PlanAction::Remove;
        it.x = in.x;
        it.y = in.y;
        it.layer = in.layer;
        it.piece = in.piece;
        it.formation = t.formation;
        it.level = in.layer == kLayerSurface ? t.formation_level : (in.layer == kLayerBridge ? t.bridge_level : (in.layer == kLayerGuide ? t.guide_level : t.tunnel_level));
        if (in.layer == kLayerGuide) it.formation = t.guide_form;
        const i32 index = static_cast<i32>(plan.items.size());
        plan.items.push_back(it);
        if (t.owner != c.company) {
            problem(plan, Err::NotOwner, in.x, in.y, index);
            continue;
        }
        if ((in.layer == kLayerSurface || in.layer == kLayerGuide) && (t.station != 0 || t.depot != 0)) {
            problem(plan, Err::StationInTheWay, in.x, in.y, index); // remove the platform or the depot first
            continue;
        }
        if (w.res.holder(ref) != kNoId) {
            problem(plan, Err::TrainInTheWay, in.x, in.y, index);
            continue;
        }
        i64 salvage = rules::piece_price(piece) * kSalvagePercent / 100;
        if (in.layer == kLayerGuide) {
            salvage = kPieceLenMm[piece] * kPriceGuideBeamPerKm / 1000000 * kSalvagePercent / 100;
            if ((t.flags & kTilePylon) != 0 && (t.guide & ~piece_bit(piece)) == 0) salvage += guide_pylon_price(formation_low_mm(t.guide_form, t.guide_level) / kLevelMm - m.tile_low(in.x, in.y), t.ground == static_cast<u8>(Ground::Water)) *
                           kSalvagePercent / 100; // its pylon goes too
        }
        plan.items.back().cost = static_cast<i32>(-salvage);
        plan.cost -= salvage;
        plan.cost_track -= salvage;
        Tile& e = ov.edit(ti);
        layer_signals(e, static_cast<Layer>(in.layer)) =
            static_cast<u16>(layer_signals(e, static_cast<Layer>(in.layer)) & ~(3u << (2 * signal_slot(static_cast<Layer>(in.layer), piece))));
        if (in.layer == kLayerSurface) {
            e.track = static_cast<u8>(e.track & ~piece_bit(piece));
            if (e.track == 0) {
                e.formation = kFormNone;
                e.formation_level = 0;
            }
        } else if (in.layer == kLayerBridge) {
            e.bridge = kAxisNone;
            e.bridge_kind = 0;
        } else if (in.layer == kLayerGuide) {
            e.guide = static_cast<u8>(e.guide & ~piece_bit(piece));
            if (e.guide == 0) {
                e.guide_form = 0;
                e.guide_level = 0;
                e.guide_signals = 0;
                if ((e.flags & kTilePylon) != 0) e.flags = static_cast<u8>(e.flags & ~(kTilePylon | kTileBlocked));
            }
        } else {
            e.tunnel = kAxisNone;
        }
        if (e.track == 0 && e.bridge == kAxisNone && e.tunnel == kAxisNone && e.guide == 0) e.owner = 0xFF;
    }
}

// ---- Signals -----------------------------------------------------------------

// ---- Track kinds --------------------------------------------------------------

i64 rail_price(u8 kind) { return kind == kRailElectric ? kPriceWires : (kind == kRailHighSpeed ? kPriceHighSpeed : 0); }

void plan_rail(const World& w, const Command& c, Plan& plan, Overlay& ov) {
    const Map& m = w.map;
    std::vector<RailItem> items;
    rail_items_of(c, items);
    if (items.size() > 4096) {
        problem(plan, Err::TooMany, -1, -1, -1);
        return;
    }
    for (const RailItem& in : items) {
        PlanItem it;
        it.what = PlanWhat::Rail;
        it.x = in.x;
        it.y = in.y;
        it.layer = in.layer;
        it.rail = in.kind;
        const i32 index = static_cast<i32>(plan.items.size());
        plan.items.push_back(it);
        if (!m.has_tile(in.x, in.y) || in.layer > kLayerTunnel) {
            problem(plan, Err::OutOfMap, in.x, in.y, index);
            continue;
        }
        const u32 ti = m.tile_index(in.x, in.y);
        const Tile& t = ov.get(ti);
        const bool has = in.layer == kLayerSurface ? t.track != 0 : (in.layer == kLayerBridge ? t.bridge != kAxisNone : t.tunnel != kAxisNone);
        if (!has) {
            problem(plan, Err::NothingThere, in.x, in.y, index);
            continue;
        }
        if (t.owner != c.company) {
            problem(plan, Err::NotOwner, in.x, in.y, index);
            continue;
        }
        const u8 from = rail_of(t, in.layer);
        if (from == in.kind) {
            plan.items.back().action = PlanAction::Keep;
            continue;
        }
        const char* what = in.kind == kRailElectric ? "track_electric" : (in.kind == kRailHighSpeed ? "track_highspeed" : (in.kind == kRailMaglev ? "track_maglev" : ""));
        const i32 year = what[0] != 0 ? w.content->available_from(what) : 0;
        if (in.kind > from && year > 0 && w.cal.year < year) {
            problem(plan, Err::NotOnSale, in.x, in.y, index, year);
            continue;
        }
        if (in.kind == kRailMaglev || from == kRailMaglev) {
            // A guideway is a network of its own: not under a train, and the whole tile at once.
            if (any_reserved(w, ti, static_cast<Layer>(in.layer))) {
                problem(plan, Err::TrainInTheWay, in.x, in.y, index);
                continue;
            }
            if (in.layer == kLayerSurface && (t.road != 0 || t.station != 0 || t.depot != 0)) {
                problem(plan, Err::StationInTheWay, in.x, in.y, index);
                continue;
            }
        }
        // Wires under an elevated guideway: only where its beam clears the catenary (and a lineside
        // pylon's bracket on this tile clears it too).
        if (rail_wired(in.kind) && !rail_wired(from) && t.guide != 0 && (in.layer == kLayerSurface || in.layer == kLayerBridge)) {
            const i32 low = formation_low_mm(t.guide_form, t.guide_level);
            const i32 base = in.layer == kLayerBridge ? t.bridge_level * kLevelMm : max_of(m.tile_high(in.x, in.y), t.formation != kFormNone ? static_cast<i32>(t.formation_level) : 0) * kLevelMm;
            const bool pylon = in.layer == kLayerSurface && (t.flags & kTilePylon) != 0;
            if (low - kGuideBeamMm - base < kGuideOverWiresMm || (pylon && low - base < kGuideLinesideWiresMm)) {
                problem(plan, Err::NoClearance, in.x, in.y, index, max_of(0, (low - kGuideBeamMm - base) / kLevelMm), 3); // n2 3: wires under a guideway
                continue;
            }
        }
        // Upgrading pays the difference; taking back gives a fifth of it.
        i64 cost = 0;
        int pieces = 1;
        if (in.layer == kLayerSurface) {
            pieces = 0;
            for (int p = 0; p < kPieceCount; ++p) pieces += (t.track & (1u << p)) != 0 ? 1 : 0;
        }
        if (in.kind == kRailMaglev) cost = kPriceStraight * (kPriceGuidewayFactor - 1) * pieces;
        else if (from == kRailMaglev) cost = -kPriceStraight * (kPriceGuidewayFactor - 1) * pieces * kSalvagePercent / 100 + rail_price(in.kind);
        else if (rail_price(in.kind) >= rail_price(from)) cost = rail_price(in.kind) - rail_price(from);
        else cost = -(rail_price(from) - rail_price(in.kind)) * kSalvagePercent / 100;
        plan.items.back().cost = static_cast<i32>(cost);
        plan.items.back().action = PlanAction::Build;
        plan.cost += cost;
        plan.cost_track += cost;
        Tile& e = ov.edit(ti);
        e.rail = with_rail(e.rail, in.layer, in.kind);
    }
}

void plan_signals(const World& w, const Command& c, Plan& plan, Overlay& ov) {
    const Map& m = w.map;
    std::vector<SignalItem> items;
    signal_items_of(c, items);
    if (items.size() > 4096) {
        problem(plan, Err::TooMany, -1, -1, -1);
        return;
    }
    for (const SignalItem& in : items) {
        PlanItem it;
        it.what = PlanWhat::Signal;
        it.x = in.x;
        it.y = in.y;
        it.layer = in.layer;
        it.piece = in.piece;
        it.signal = in.directions;
        const i32 index = static_cast<i32>(plan.items.size());
        plan.items.push_back(it);
        if (!m.has_tile(in.x, in.y) || in.piece >= kPieceCount || in.layer > kLayerGuide) {
            problem(plan, m.has_tile(in.x, in.y) ? Err::BadArgument : Err::OutOfMap, in.x, in.y, index);
            continue;
        }
        const u32 ti = m.tile_index(in.x, in.y);
        const Tile& t = ov.get(ti);
        const Layer layer = static_cast<Layer>(in.layer);
        const Piece piece = static_cast<Piece>(in.piece);
        const PieceRef ref = make_ref(ti, layer, piece, 0);
        plan.items.back().level = layer == kLayerSurface ? t.formation_level : (layer == kLayerBridge ? t.bridge_level : (layer == kLayerGuide ? t.guide_level : t.tunnel_level));
        if (!piece_present(m, ref)) {
            problem(plan, Err::NothingThere, in.x, in.y, index);
            continue;
        }
        if (t.owner != c.company) {
            problem(plan, Err::NotOwner, in.x, in.y, index);
            continue;
        }
        const int slot = signal_slot(layer, piece);
        const u8 have = static_cast<u8>((layer_signals(t, layer) >> (2 * slot)) & 3u);
        const u8 want = static_cast<u8>(in.directions & 3u);
        if (have == want) {
            plan.items.back().action = PlanAction::Keep;
            continue;
        }
        if (want != 0 && ((layer == kLayerSurface && surface_piece_in_conflict(t.track, piece)) || (layer == kLayerGuide && surface_piece_in_conflict(t.guide, piece)))) {
            problem(plan, Err::SignalOnJunction, in.x, in.y, index);
            continue;
        }
        // A piece signalled one way cannot be run the other way: not under a train that is doing so.
        if (want == 1 || want == 2) {
            const u32 holder = w.res.holder(ref);
            const int dir = holder != kNoId ? train_claim_direction(w, holder, ref) : -1;
            if (dir >= 0 && dir != (want == 1 ? 0 : 1)) {
                problem(plan, Err::TrainInTheWay, in.x, in.y, index);
                continue;
            }
        }
        i64 cost = 0;
        for (int d = 0; d < 2; ++d) {
            const bool was = (have & (1u << d)) != 0;
            const bool will = (want & (1u << d)) != 0;
            if (will && !was) cost += kPriceSignal;
            if (was && !will) cost -= kPriceSignal * kSalvagePercent / 100;
        }
        plan.items.back().action = want == 0 ? PlanAction::Remove : PlanAction::Build;
        plan.items.back().cost = static_cast<i32>(cost);
        plan.cost += cost;
        plan.cost_track += cost;
        Tile& e = ov.edit(ti);
        layer_signals(e, layer) = static_cast<u16>((layer_signals(e, layer) & ~(3u << (2 * slot))) | (static_cast<u32>(want) << (2 * slot)));
    }
}

// ---- Platforms ---------------------------------------------------------------

struct Reach {
    i64 houses = 0;
    i64 people = 0;
    i64 accept_passengers = 0;
    i64 accept_mail = 0;
};

// What a set of station tiles reaches: every house within kReachTiles of one of them.
Reach reach_of(const World& w, const std::vector<u32>& tiles) {
    Reach r;
    const Map& m = w.map;
    for (u32 ti = 0; ti < w.towns.slot_count(); ++ti) {
        if (!w.towns.alive_at(ti)) continue;
        for (const House& h : w.towns.at(ti).houses) {
            const i32 hx = m.tile_x(h.tile);
            const i32 hy = m.tile_y(h.tile);
            bool in = false;
            for (const u32 st : tiles) {
                if (max_of(abs_of(m.tile_x(st) - hx), abs_of(m.tile_y(st) - hy)) <= kReachTiles) {
                    in = true;
                    break;
                }
            }
            if (!in) continue;
            const MapObject* o = m.objects.get(h.object);
            if (o == nullptr) continue;
            const ObjectType& type = w.content->objects[o->type];
            ++r.houses;
            r.people += h.population;
            r.accept_passengers += type.accept_passengers;
            r.accept_mail += type.accept_mail;
        }
    }
    return r;
}

// A building's tiles (its footprint at its rotation).
void building_rect(const ObjectType& ot, const MapObject& o, i32& x0, i32& y0, i32& x1, i32& y1) {
    const i32 fw = (o.rot & 1) != 0 ? ot.fp_h : ot.fp_w;
    const i32 fh = (o.rot & 1) != 0 ? ot.fp_w : ot.fp_h;
    x0 = (o.x_mm - fw * kHalfTileMm) / kTileMm;
    y0 = (o.y_mm - fh * kHalfTileMm) / kTileMm;
    x1 = x0 + fw - 1;
    y1 = y0 + fh - 1;
}

// The town building standing on tile (x, y), or kNoId.
u32 town_building_at(const World& w, i32 x, i32 y) {
    for (u32 s = 0; s < w.towns.slot_count(); ++s) {
        if (!w.towns.alive_at(s)) continue;
        for (const House& h : w.towns.at(s).houses) {
            const MapObject* o = w.map.objects.get(h.object);
            if (o == nullptr) continue;
            const ObjectType& ot = w.content->objects[o->type];
            if (ot.fp_w == 0) continue;
            i32 x0 = 0, y0 = 0, x1 = 0, y1 = 0;
            building_rect(ot, *o, x0, y0, x1, y1);
            if (x >= x0 && x <= x1 && y >= y0 && y <= y1) return h.object;
        }
    }
    return kNoId;
}

struct PlatformPlan {
    u32 station = kNoId; // the station joined, or kNoId for a new one
    std::vector<u32> tiles;
    std::vector<u32> plaza; // an elevated station: the ground its roof and piers stand on (cleared of trees and props)
    std::vector<u32> clear; // ... and the town buildings bought and cleared from it (map objects)
};

void plan_platform(const World& w, const Command& c, Plan& plan, Overlay& ov, PlatformPlan& pp) {
    const Map& m = w.map;
    const i32 x0 = c.a[0];
    const i32 y0 = c.a[1];
    const i32 axis = c.a[2] & 15;
    const i32 layer = c.a[2] >> 4; // kLayerGuide: up on an elevated guideway
    const i32 length = c.a[3];
    const i32 level = c.a[4];
    pp.station = static_cast<u32>(c.a[5]);
    if (layer != kLayerSurface && layer != kLayerGuide) {
        problem(plan, Err::BadArgument, x0, y0, -1);
        return;
    }
    if ((axis != kAxisNS && axis != kAxisEW) || length < 1 || length > 64) {
        problem(plan, Err::BadArgument, x0, y0, -1);
        return;
    }
    if (pp.station != kNoId) {
        const Station* st = w.stations.get(pp.station);
        if (st == nullptr || st->owner != c.company) {
            problem(plan, st == nullptr ? Err::NoSuchEntity : Err::NotOwner, x0, y0, -1);
            return;
        }
    } else if (w.stations.slot_count() >= 65534) {
        problem(plan, Err::TooMany, x0, y0, -1);
        return;
    }
    const int dx = axis == kAxisEW ? 1 : 0;
    const int dy = axis == kAxisNS ? 1 : 0;
    const Piece piece = axis_piece(static_cast<u8>(axis));
    // Track relaid first (docs/mechanics/19 4.4): the platform's own tiles levelled, the ramps either side.
    if (layer == kLayerSurface) {
        std::vector<TrackItem> relays;
        track_items_of(c, relays);
        for (const TrackItem& r : relays) {
            if (r.layer != kLayerSurface || !r.relay) {
                problem(plan, Err::BadArgument, r.x, r.y, -1);
                continue;
            }
            plan_surface_piece(w, ov, plan, c.company, r.x, r.y, static_cast<Piece>(r.piece), r.formation, r.level, PlanWhat::Track, kRailPlain, true);
        }
    }
    for (i32 i = 0; i < length; ++i) {
        const i32 x = x0 + dx * i;
        const i32 y = y0 + dy * i;
        if (!m.has_tile(x, y)) {
            problem(plan, Err::OutOfMap, x, y, -1);
            continue;
        }
        const u32 ti = m.tile_index(x, y);
        const Tile before = ov.get(ti);
        if (before.station != 0) {
            problem(plan, Err::StationInTheWay, x, y, -1);
            continue;
        }
        if (layer == kLayerGuide) { // up on the guideway, 10 m up: over a street or track as well as open ground
            if (before.depot != 0) {
                problem(plan, Err::StationInTheWay, x, y, -1);
                continue;
            }
            if (before.ground == static_cast<u8>(Ground::Water)) {
                problem(plan, Err::WaterInTheWay, x, y, -1);
                continue;
            }
            if ((before.flags & (kTileBlocked | kTilePylon)) == kTileBlocked) {
                problem(plan, Err::ObjectInTheWay, x, y, -1);
                continue;
            }
            // Its roof and piers (the 2045 kit is 32 m wide): kStationPlazaTiles each side of the
            // platform, clear of buildings, depots and other stations (its own platforms may stand there).
            bool plaza_ok = true;
            for (int sdir = -1; sdir <= 1 && plaza_ok; sdir += 2)
                for (i32 k = 1; k <= kStationPlazaTiles && plaza_ok; ++k) {
                    const i32 px = x + (dx != 0 ? 0 : sdir * k);
                    const i32 py = y + (dx != 0 ? sdir * k : 0);
                    if (!m.has_tile(px, py)) continue;
                    const Tile& pt = ov.get(m.tile_index(px, py));
                    if ((pt.flags & (kTileBlocked | kTilePylon)) == kTileBlocked) {
                        // A town's building here is bought and cleared (a survivor or works is not).
                        const u32 bought = town_building_at(w, px, py);
                        const MapObject* bo = bought != kNoId ? m.objects.get(bought) : nullptr;
                        const ObjectType* bt = bo != nullptr ? &w.content->objects[bo->type] : nullptr;
                        if (bt == nullptr || bt->keep || bt->plot == kPlotIndustry || bt->category != ObjCategory::Building || bt->per_people != 0) {
                            problem(plan, Err::ObjectInTheWay, px, py, -1, 1);
                            plaza_ok = false;
                            continue;
                        }
                        i32 fp_x0 = 0, fp_y0 = 0, fp_x1 = 0, fp_y1 = 0;
                        building_rect(*bt, *bo, fp_x0, fp_y0, fp_x1, fp_y1);
                        for (i32 fy = fp_y0; fy <= fp_y1; ++fy)
                            for (i32 fx = fp_x0; fx <= fp_x1; ++fx) {
                                Tile& ft = ov.edit(m.tile_index(fx, fy));
                                ft.flags = static_cast<u8>(ft.flags & ~kTileBlocked);
                            }
                        const i64 price = kPriceClearPerson * bt->population + kPriceClearTile * (fp_x1 - fp_x0 + 1) * (fp_y1 - fp_y0 + 1);
                        PlanItem gone;
                        gone.action = PlanAction::Remove;
                        gone.what = PlanWhat::Building;
                        gone.x = fp_x0;
                        gone.y = fp_y0;
                        gone.cost = static_cast<i32>(price);
                        plan.items.push_back(gone);
                        plan.cost += price;
                        plan.cost_track += price;
                        pp.clear.push_back(bought);
                    }
                    if (!plaza_ok) continue;
                    if (pt.depot != 0 || (pt.station != 0 && pt.owner != c.company)) {
                        problem(plan, Err::StationInTheWay, px, py, -1);
                        plaza_ok = false;
                    } else if (std::find(pp.plaza.begin(), pp.plaza.end(), m.tile_index(px, py)) == pp.plaza.end()) {
                        pp.plaza.push_back(m.tile_index(px, py));
                        if (pt.owner == 0xFF) ov.edit(m.tile_index(px, py)).owner = c.company; // the station's ground: towns keep off
                        plan.cost += kPricePlazaTile;
                        plan.cost_track += kPricePlazaTile;
                    }
                }
            if (!plaza_ok) continue;
            if (before.guide != 0 && before.guide != piece_bit(piece)) {
                problem(plan, Err::TrackInTheWay, x, y, -1); // a junction or another piece up there
                continue;
            }
            if (before.guide != 0 && (before.guide_form != kFormFlat || before.guide_level != level)) {
                // The guideway is not level at the platform's height here (it climbs, or runs at another level).
                problem(plan, Err::NeedsLevelTrack, x, y, -1, before.guide_form != kFormFlat ? -1 : before.guide_level, level);
                continue;
            }
            TrackItem gi;
            gi.x = x;
            gi.y = y;
            gi.layer = kLayerGuide;
            gi.piece = static_cast<u8>(piece);
            gi.formation = kFormFlat;
            gi.level = static_cast<i8>(level);
            const i32 item = static_cast<i32>(plan.items.size());
            plan_guide_piece(w, ov, plan, c.company, gi, {});
            if (plan.items[static_cast<std::size_t>(item)].bad) continue;
            plan.items[static_cast<std::size_t>(item)].what = PlanWhat::Platform;
            plan.items[static_cast<std::size_t>(item)].action = PlanAction::Build;
            plan.items[static_cast<std::size_t>(item)].cost += static_cast<i32>(kPricePlatformTile * 2); // up there: twice the price
            plan.cost += kPricePlatformTile * 2;
            plan.cost_track += kPricePlatformTile * 2;
            ov.edit(ti).station = 0xFFFF;
            pp.tiles.push_back(ti);
            if (pp.station == kNoId) {
                for (int e = 0; e < 4; ++e) {
                    const i32 nx = x + kEdgeDx[e];
                    const i32 ny = y + kEdgeDy[e];
                    if (!m.has_tile(nx, ny)) continue;
                    const Tile& n = m.tile(nx, ny);
                    if (n.station != 0 && n.owner == c.company && w.stations.alive_at(n.station - 1u)) {
                        pp.station = w.stations.id_at(n.station - 1u);
                        break;
                    }
                }
            }
            continue;
        }
        if (before.track != 0 && before.track != piece_bit(piece)) {
            // A platform stands along plain straight track: a diagonal, a bend or points here say why.
            const bool other_way = (before.track & piece_bit(piece)) == 0;
            problem(plan, other_way && before.station == 0 ? Err::PlatformNotStraight : Err::TrackInTheWay, x, y, -1);
            continue;
        }
        if (before.track != 0 && curve_at(m, make_ref(ti, kLayerSurface, piece, 0)) >= 0) {
            problem(plan, Err::PlatformOnCurve, x, y, -1); // the train runs the arc here, not the tile's straight piece
            continue;
        }
        if (before.formation != kFormNone && before.formation != kFormFlat) {
            problem(plan, Err::NeedsLevelTrack, x, y, -1);
            continue;
        }
        const i32 at = before.formation != kFormNone ? before.formation_level : level;
        const u8 kind = before.track != 0 ? rail_of(before, kLayerSurface) : static_cast<u8>(kRailPlain);
        const i32 track_item = plan_surface_piece(w, ov, plan, c.company, x, y, piece, kFormFlat, at, PlanWhat::Platform, kind);
        if (plan.items[static_cast<std::size_t>(track_item)].bad) continue;
        plan.items[static_cast<std::size_t>(track_item)].action = PlanAction::Build;
        plan.items[static_cast<std::size_t>(track_item)].cost += static_cast<i32>(kPricePlatformTile);
        plan.cost += kPricePlatformTile;
        plan.cost_track += kPricePlatformTile;
        ov.edit(ti).station = 0xFFFF; // marked; the real tag is set when executed
        pp.tiles.push_back(ti);
        // A run that touches a station of the company joins it.
        if (pp.station == kNoId) {
            for (int e = 0; e < 4; ++e) {
                const i32 nx = x + kEdgeDx[e];
                const i32 ny = y + kEdgeDy[e];
                if (!m.has_tile(nx, ny)) continue;
                const Tile& n = m.tile(nx, ny);
                if (n.station != 0 && n.owner == c.company && w.stations.alive_at(n.station - 1u)) {
                    pp.station = w.stations.id_at(n.station - 1u);
                    break;
                }
            }
        }
    }
    // No station of the company beside it: a station of road stops, quays or an airport (no platforms yet)
    // within kStationJoinTiles of its tiles takes it as one more part (docs/core/api.md 20.1).
    if (pp.station == kNoId && c.a[5] == -1)
        for (u32 s = 0; s < w.stations.slot_count() && pp.station == kNoId; ++s) {
            if (!w.stations.alive_at(s) || w.stations.at(s).owner != c.company || !w.stations.at(s).tiles.empty()) continue;
            for (const StationPart& part : w.stations.at(s).parts)
                for (const u32 ti : pp.tiles) {
                    const i32 tx = m.tile_x(ti), ty = m.tile_y(ti);
                    const i32 gx = tx < part.x0 ? part.x0 - tx : (tx >= part.x0 + part.w ? tx - (part.x0 + part.w - 1) : 0);
                    const i32 gy = ty < part.y0 ? part.y0 - ty : (ty >= part.y0 + part.h ? ty - (part.y0 + part.h - 1) : 0);
                    if (max_of(gx, gy) <= kStationJoinTiles) pp.station = w.stations.id_at(s);
                }
        }
    std::vector<u32> all = pp.tiles;
    if (pp.station != kNoId) {
        const Station* st = w.stations.get(pp.station);
        if (st != nullptr) all.insert(all.end(), st->tiles.begin(), st->tiles.end());
    }
    check_joints(w, ov, plan);
    check_curves(w, ov, plan, {}, {});
    const Reach r = reach_of(w, all);
    plan.info[0] = r.houses;
    plan.info[1] = r.people;
    plan.info[2] = r.accept_passengers;
    plan.info[3] = r.accept_mail;
    plan.id = pp.station;
}

// ---- Depots ------------------------------------------------------------------

void plan_depot(const World& w, const Command& c, Plan& plan, Overlay& ov) {
    const Map& m = w.map;
    const i32 x = c.a[0];
    const i32 y = c.a[1];
    const i32 entry = c.a[2];
    if (entry < 0 || entry > 3 || !m.has_tile(x, y)) {
        problem(plan, m.has_tile(x, y) ? Err::BadArgument : Err::OutOfMap, x, y, -1);
        return;
    }
    const Tile& t = m.tile(x, y);
    if (t.track != 0 || t.station != 0 || t.depot != 0) {
        problem(plan, Err::TrackInTheWay, x, y, -1);
        return;
    }
    if (w.depots.slot_count() >= 65534) {
        problem(plan, Err::TooMany, x, y, -1);
        return;
    }
    const Piece piece = (entry == kEdgeN || entry == kEdgeS) ? kPieceNS : kPieceEW;
    const i32 item = plan_surface_piece(w, ov, plan, c.company, x, y, piece, kFormFlat, c.a[3], PlanWhat::Depot, static_cast<u8>(c.a[4] & 3));
    if (plan.items[static_cast<std::size_t>(item)].bad) return;
    plan.items[static_cast<std::size_t>(item)].cost += static_cast<i32>(kPriceDepot);
    plan.cost += kPriceDepot;
    plan.cost_track += kPriceDepot;
    check_joints(w, ov, plan);
    check_curves(w, ov, plan, {}, {});
}

// ---- Applying ----------------------------------------------------------------

void book_construction(World& w, u8 company, i64 cost) {
    Company& co = w.companies[company];
    if (co.unlimited) return;
    co.money -= cost;
    co.month.construction += cost;
    co.total.construction += cost;
}

// Trees, bushes and other loose things do not stay on a tile that is built on.
void clear_loose_objects(World& w, std::vector<u32> tiles, UndoRecord* rec) {
    if (tiles.empty()) return;
    std::sort(tiles.begin(), tiles.end());
    Map& m = w.map;
    for (const u32 ti : tiles) {
        m.tile_at(ti).forest_type = 0;
        m.tile_at(ti).forest_density = 0;
    }
    for (u32 i = 0; i < m.objects.slot_count(); ++i) {
        if (!m.objects.alive_at(i)) continue;
        const MapObject& o = m.objects.at(i);
        const ObjectType& type = w.content->objects[o.type];
        if ((type.flags & (kObjBlocks | kObjOnWater)) != 0) continue;
        const i32 tx = min_of(o.x_mm / kTileMm, m.width() - 1);
        const i32 ty = min_of(o.y_mm / kTileMm, m.height() - 1);
        if (!std::binary_search(tiles.begin(), tiles.end(), m.tile_index(tx, ty))) continue;
        if (rec != nullptr) {
            UndoObject gone;
            gone.id = m.objects.id_at(i);
            gone.object = o;
            rec->objects.push_back(gone);
        }
        m.objects.destroy(m.objects.id_at(i));
    }
}

// Applies what was planned. `rec`, when given, receives what it takes to take it back.
void apply_overlay(World& w, const Overlay& ov, bool clear, UndoRecord* rec = nullptr) {
    std::vector<u32> built;
    for (const auto& ch : ov.changed) {
        Tile& t = w.map.tile_at(ch.first);
        if (clear && ch.second.track != 0 && t.track == 0) built.push_back(ch.first);
        if (rec != nullptr) {
            UndoTile ut;
            ut.index = ch.first;
            ut.before = t;
            rec->tiles.push_back(ut);
        }
        t = ch.second;
    }
    if (clear) clear_loose_objects(w, built, rec);
    if (rec != nullptr)
        for (UndoTile& ut : rec->tiles) ut.after = w.map.tile_at(ut.index);
    w.graph_dirty = true;
    ++w.track_revision;
    ++w.land_revision;
    trains_on_track_change(w);
    world_event(w, EventType::TrackChanged, 0, 0);
}

std::string numbered(const char* base, u32 n) {
    std::string s = base;
    std::string digits;
    do {
        digits.insert(digits.begin(), static_cast<char>('0' + n % 10));
        n /= 10;
    } while (n != 0);
    return s + digits;
}

u32 nearest_town(const World& w, i32 x, i32 y, i32 within) {
    u32 best = kNoId;
    i32 best_d = within + 1;
    for (u32 i = 0; i < w.towns.slot_count(); ++i) {
        if (!w.towns.alive_at(i)) continue;
        const Town& t = w.towns.at(i);
        const i32 d = max_of(abs_of(t.cx - x), abs_of(t.cy - y));
        if (d < best_d) {
            best_d = d;
            best = w.towns.id_at(i);
        }
    }
    return best;
}

// ---- Undo ---------------------------------------------------------------------

void keep_undo(World& w, UndoRecord& rec, const Command& c, i64 money) {
    rec.seq = ++w.undo_seq;
    rec.company = c.company;
    rec.type = static_cast<u8>(c.type);
    rec.tick = w.tick;
    rec.money = w.companies[c.company].unlimited ? 0 : money;
    w.undo.push_back(std::move(rec));
    u32 kept = 0;
    for (const UndoRecord& r : w.undo) kept += r.company == c.company ? 1u : 0u;
    for (std::size_t i = 0; kept > kUndoKeep && i < w.undo.size(); ++i) {
        if (w.undo[i].company != c.company) continue;
        w.undo.erase(w.undo.begin() + static_cast<std::ptrdiff_t>(i));
        --kept;
        --i;
    }
}

i32 find_undo(const World& w, u8 company, i32 seq) {
    for (std::size_t i = w.undo.size(); i-- > 0;)
        if (w.undo[i].company == company && (seq < 0 || w.undo[i].seq == static_cast<u32>(seq))) return static_cast<i32>(i);
    return -1;
}

void plan_undo(const World& w, const Command& c, Plan& plan, i32& which) {
    const Map& m = w.map;
    which = find_undo(w, c.company, c.a[0]);
    if (which < 0) {
        problem(plan, Err::NothingToUndo, -1, -1, -1);
        return;
    }
    const UndoRecord& rec = w.undo[static_cast<std::size_t>(which)];
    plan.id = rec.seq;
    for (const UndoTile& ut : rec.tiles) {
        const i32 x = m.tile_x(ut.index);
        const i32 y = m.tile_y(ut.index);
        const Tile& now = m.tile_at(ut.index);
        if (!tile_equal(now, ut.after)) {
            problem(plan, Err::UndoChanged, x, y, -1);
            continue;
        }
        // What goes and what comes back, for the ghost.
        const auto item = [&](PlanAction action, int layer, Piece piece, const Tile& from) {
            PlanItem it;
            it.action = action;
            it.x = x;
            it.y = y;
            it.layer = static_cast<u8>(layer);
            it.piece = piece;
            it.formation = layer == kLayerSurface ? from.formation : static_cast<u8>(kFormFlat);
            it.level = layer == kLayerSurface ? from.formation_level : (layer == kLayerBridge ? from.bridge_level : from.tunnel_level);
            it.bridge_kind = from.bridge_kind;
            plan.items.push_back(it);
        };
        bool rails_change = false;
        for (int p = 0; p < kPieceCount; ++p) {
            const bool was = (ut.before.track & (1u << p)) != 0;
            const bool is = (ut.after.track & (1u << p)) != 0;
            if (is && !was) item(PlanAction::Remove, kLayerSurface, static_cast<Piece>(p), ut.after);
            if (was && !is) item(PlanAction::Build, kLayerSurface, static_cast<Piece>(p), ut.before);
            rails_change = rails_change || was != is;
        }
        if (ut.after.bridge != ut.before.bridge || ut.after.bridge_level != ut.before.bridge_level) {
            if (ut.after.bridge != kAxisNone) item(PlanAction::Remove, kLayerBridge, axis_piece(ut.after.bridge), ut.after);
            if (ut.before.bridge != kAxisNone) item(PlanAction::Build, kLayerBridge, axis_piece(ut.before.bridge), ut.before);
            rails_change = true;
        }
        if (ut.after.tunnel != ut.before.tunnel || ut.after.tunnel_level != ut.before.tunnel_level) {
            if (ut.after.tunnel != kAxisNone) item(PlanAction::Remove, kLayerTunnel, axis_piece(ut.after.tunnel), ut.after);
            if (ut.before.tunnel != kAxisNone) item(PlanAction::Build, kLayerTunnel, axis_piece(ut.before.tunnel), ut.before);
            rails_change = true;
        }
        // Not under a train: no piece of a tile whose rails, platform or signals change may be held.
        if (rails_change || ut.after.station != ut.before.station || ut.after.signals != ut.before.signals || ut.after.depot != ut.before.depot) {
            if (any_reserved(w, ut.index, kLayerSurface) || any_reserved(w, ut.index, kLayerBridge) || any_reserved(w, ut.index, kLayerTunnel))
                problem(plan, Err::TrainInTheWay, x, y, -1);
        }
    }
    for (const UndoCorner& uc : rec.corners) {
        if (m.corner(uc.x, uc.y) != uc.after) {
            problem(plan, Err::UndoChanged, uc.x, uc.y, -1);
            continue;
        }
        PlanItem it;
        it.what = PlanWhat::Land;
        it.x = uc.x;
        it.y = uc.y;
        it.level = uc.before;
        it.d[0] = static_cast<i8>(uc.before - uc.after);
        plan.items.push_back(it);
    }
    if (rec.station != kNoId) { // the station it made goes with it: not while a line calls there
        for (u32 i = 0; i < w.lines.slot_count(); ++i) {
            if (!w.lines.alive_at(i)) continue;
            for (const LineStop& stop : w.lines.at(i).stops) {
                if (stop.station != rec.station) continue;
                const Station* st = w.stations.get(rec.station);
                const u32 at = st != nullptr ? st->ref_tile : 0;
                problem(plan, Err::LineCallsHere, m.tile_x(at), m.tile_y(at), -1);
                i = w.lines.slot_count();
                break;
            }
        }
    }
    if (rec.depot != kNoId) {
        for (u32 i = 0; i < w.trains.slot_count(); ++i) {
            if (!w.trains.alive_at(i) || w.trains.at(i).depot != rec.depot) continue;
            const Train& t = w.trains.at(i);
            if (t.state != TrainState::InDepot && !t.emerging) continue;
            const Depot* d = w.depots.get(rec.depot);
            problem(plan, Err::TrainInTheWay, d != nullptr ? m.tile_x(d->tile) : -1, d != nullptr ? m.tile_y(d->tile) : -1, -1);
            break;
        }
    }
    if (air_undo_blocked(w, rec)) problem(plan, Err::AircraftUsingIt, -1, -1, -1);
    plan.cost = -rec.money; // it all comes back (and salvage that was paid out is paid back)
    plan.cost_track = plan.cost;
}

void apply_undo(World& w, i32 which) {
    UndoRecord rec = std::move(w.undo[static_cast<std::size_t>(which)]);
    w.undo.erase(w.undo.begin() + which);
    if (rec.seq == w.undo_seq) --w.undo_seq;
    Map& m = w.map;
    std::vector<u32> stations_touched;
    for (const UndoTile& ut : rec.tiles) {
        if (ut.after.station != 0 && ut.before.station != ut.after.station) {
            const u32 slot = ut.after.station - 1u;
            if (w.stations.alive_at(slot)) {
                Station& st = w.stations.at(slot);
                for (std::size_t k = 0; k < st.tiles.size(); ++k) {
                    if (st.tiles[k] != ut.index) continue;
                    st.tiles.erase(st.tiles.begin() + static_cast<std::ptrdiff_t>(k));
                    break;
                }
                for (std::size_t k = 0; k < st.parts.size(); ++k) { // a road stop or bay it built
                    if (!st.parts[k].contains(m.tile_x(ut.index), m.tile_y(ut.index))) continue;
                    st.parts.erase(st.parts.begin() + static_cast<std::ptrdiff_t>(k));
                    break;
                }
                bool seen = false;
                for (const u32 s : stations_touched) seen = seen || s == slot;
                if (!seen) stations_touched.push_back(slot);
            }
        }
        m.tile_at(ut.index) = ut.before;
    }
    for (const UndoCorner& uc : rec.corners) m.set_corner(uc.x, uc.y, uc.before);
    air_undo(w, rec); // an airport it built (docs/core/api.md 21.4)
    {
        std::vector<u32> back; // the locks the tiles made or took away
        for (const UndoTile& ut : rec.tiles) back.push_back(ut.index);
        water_sync_locks(w, back);
        water_sync_parts(w);
    }
    for (std::size_t k = rec.objects.size(); k-- > 0;) { // back under the ids they had, when those are still free
        u32 id = rec.objects[k].id;
        if (!m.objects.restore(rec.objects[k].id, rec.objects[k].object)) id = m.objects.create(rec.objects[k].object);
        town_adopt_object(w, id); // a town's building cleared for a station: back in its town
    }
    if (rec.station != kNoId) w.stations.retract(rec.station);
    if (rec.depot != kNoId) w.depots.retract(rec.depot);
    if (rec.has_curves) {
        m.curves = rec.curves;
        m.rebuild_curves();
    }
    for (const u32 slot : stations_touched) {
        if (!w.stations.alive_at(slot)) continue;
        Station& st = w.stations.at(slot);
        if (st.tiles.empty() && st.parts.empty()) w.stations.destroy(w.stations.id_at(slot));
        else station_update_acceptance(w, slot);
    }
    Company& co = w.companies[rec.company];
    if (!co.unlimited) {
        co.money += rec.money;
        co.month.construction -= rec.money;
        co.total.construction -= rec.money;
    }
    w.graph_dirty = true;
    ++w.track_revision;
    ++w.land_revision;
    ++w.meta_revision;
    trains_on_track_change(w);
    road_vehicles_on_road_change(w);
    world_event(w, EventType::TrackChanged, 0, 0);
    world_event(w, EventType::LandChanged, 0, 0);
}

// ---- Land -------------------------------------------------------------------

// Raise or lower corners by a metre. Neighbours follow as far as the steepest slope allows.
// Land under track may move as long as the track's bank or cutting stays within its reach.
void plan_shape_land(const World& w, const Command& c, Plan& plan, std::vector<UndoCorner>& moves) {
    const Map& m = w.map;
    const i32 cx = c.a[0];
    const i32 cy = c.a[1];
    const i32 delta = c.a[2];
    const i32 size = c.a[3];
    if ((delta != 1 && delta != -1) || size < 0 || size > 16) {
        problem(plan, Err::BadArgument, cx, cy, -1);
        return;
    }
    if (!m.has_corner(cx, cy) || !m.has_corner(cx + size, cy + size)) {
        problem(plan, Err::OutOfMap, cx, cy, -1);
        return;
    }
    const auto find = [&](i32 x, i32 y) {
        for (std::size_t k = 0; k < moves.size(); ++k)
            if (moves[k].x == x && moves[k].y == y) return static_cast<i32>(k);
        return -1;
    };
    const auto height_of = [&](i32 x, i32 y) {
        const i32 k = find(x, y);
        return k >= 0 ? static_cast<i32>(moves[static_cast<std::size_t>(k)].after) : m.corner(x, y);
    };
    const auto move_to = [&](i32 x, i32 y, i32 h) {
        const i32 k = find(x, y);
        if (k >= 0) {
            UndoCorner& uc = moves[static_cast<std::size_t>(k)];
            if ((delta > 0 && h > uc.after) || (delta < 0 && h < uc.after)) uc.after = static_cast<i8>(h);
            return;
        }
        UndoCorner uc;
        uc.x = static_cast<i16>(x);
        uc.y = static_cast<i16>(y);
        uc.before = static_cast<i8>(m.corner(x, y));
        uc.after = static_cast<i8>(h);
        moves.push_back(uc);
    };
    for (i32 y = cy; y <= cy + size; ++y)
        for (i32 x = cx; x <= cx + size; ++x) move_to(x, y, m.corner(x, y) + delta);
    // Neighbours follow, breadth first, north, east, south, west.
    const int order[4] = {kEdgeN, kEdgeE, kEdgeS, kEdgeW};
    for (std::size_t i = 0; i < moves.size() && moves.size() <= 4096; ++i) {
        const UndoCorner cur = moves[i];
        for (const int e : order) {
            const i32 nx = cur.x + kEdgeDx[e];
            const i32 ny = cur.y + kEdgeDy[e];
            if (!m.has_corner(nx, ny)) continue;
            const i32 nh = height_of(nx, ny);
            if (delta > 0 && nh < cur.after - kMaxCornerStep) move_to(nx, ny, cur.after - kMaxCornerStep);
            else if (delta < 0 && nh > cur.after + kMaxCornerStep) move_to(nx, ny, cur.after + kMaxCornerStep);
        }
    }
    if (moves.size() > 4096) {
        problem(plan, Err::TooMany, cx, cy, -1);
        return;
    }
    i64 levels = 0;
    std::vector<u32> tiles;
    for (const UndoCorner& uc : moves) {
        PlanItem it;
        it.what = PlanWhat::Land;
        it.x = uc.x;
        it.y = uc.y;
        it.level = uc.after;
        it.d[0] = static_cast<i8>(uc.after - uc.before);
        const i32 index = static_cast<i32>(plan.items.size());
        plan.items.push_back(it);
        levels += abs_of(uc.after - uc.before);
        if (uc.x == 0 || uc.y == 0 || uc.x == m.width() || uc.y == m.height()) problem(plan, Err::OutOfMap, uc.x, uc.y, index); // the map's edge is fixed
        else if (uc.after < 0 || uc.after > kMaxHeight) problem(plan, Err::HeightLimit, uc.x, uc.y, index);
        for (i32 ty = uc.y - 1; ty <= uc.y; ++ty)
            for (i32 tx = uc.x - 1; tx <= uc.x; ++tx)
                if (m.has_tile(tx, ty)) tiles.push_back(m.tile_index(tx, ty));
    }
    std::sort(tiles.begin(), tiles.end());
    tiles.erase(std::unique(tiles.begin(), tiles.end()), tiles.end());
    i64 earth = 0;
    for (const u32 ti : tiles) {
        const i32 x = m.tile_x(ti);
        const i32 y = m.tile_y(ti);
        const Tile& t = m.tile_at(ti);
        i32 was[4];
        rules::corners_of(m, x, y, was);
        const i32 h[4] = {height_of(x, y), height_of(x + 1, y), height_of(x + 1, y + 1), height_of(x, y + 1)};
        const i32 lowest = min_of(min_of(h[0], h[1]), min_of(h[2], h[3]));
        const i32 highest = max_of(max_of(h[0], h[1]), max_of(h[2], h[3]));
        if ((t.flags & kTileBlocked) != 0) {
            problem(plan, Err::ObjectInTheWay, x, y, -1);
        } else if (t.ground == static_cast<u8>(Ground::Water)) {
            problem(plan, Err::WaterInTheWay, x, y, -1); // rivers and lakes keep their beds
        }
        if (t.formation != kFormNone) {
            const rules::Fit fit = rules::fit_ground_on(t, h, t.formation, t.formation_level);
            if (fit.err != Err::Ok) problem(plan, fit.err, x, y, -1, fit.n1, fit.n2);
            else earth += max_of<i64>(0, fit.price - rules::fit_ground_on(t, was, t.formation, t.formation_level).price);
        }
        if (t.bridge != kAxisNone) {
            const i32 tallest = t.bridge_kind < w.content->bridges.size() ? w.content->bridges[t.bridge_kind].max_height : kDeckHeightMax;
            if (t.bridge_level - highest < 1) problem(plan, Err::GroundTooHigh, x, y, -1, highest - t.bridge_level);
            else if (t.bridge_level - lowest > tallest) problem(plan, Err::BridgeTooHigh, x, y, -1, t.bridge_level - lowest, tallest);
        }
        if (t.tunnel != kAxisNone && lowest - t.tunnel_level < kBoreCoverMin) problem(plan, Err::NoCover, x, y, -1, lowest - t.tunnel_level);
    }
    plan.cost = kTerraformUnit * levels + earth;
    plan.cost_earth = plan.cost;
}

} // namespace build_impl

bool build_handles(CmdType t) {
    switch (t) {
    case CmdType::LayTrack:
    case CmdType::LiftTrack:
    case CmdType::BuildPlatform:
    case CmdType::BuildDepot:
    case CmdType::RemoveDepot:
    case CmdType::CreateTown:
    case CmdType::SetSignals:
    case CmdType::SetRail:
    case CmdType::SetTier:
    case CmdType::ShapeLand:
    case CmdType::SetRoad:
    case CmdType::PlanRoad:
    case CmdType::PlanBlock:
    case CmdType::PlanReserve:
    case CmdType::PlaceIndustry:
    case CmdType::Undo:
    case CmdType::SetRules: return true;
    default: break;
    }
    return road_handles(t) || water_handles(t);
}

Plan build_command_inner(World& w, const Command& c, bool exec);

// Plans the command and, when `exec` is set and the plan has no problem, applies it.
Plan build_command(World& w, const Command& c, bool exec) {
    using namespace build_impl;
    Plan plan;
    std::vector<TrackCurve> curves_before;
    if (exec && !w.map.curves.empty()) curves_before = w.map.curves;
    const u32 undo_seq_before = w.undo_seq;
    plan = build_command_inner(w, c, exec);
    if (!exec || !plan.ok()) return plan;
    // The big curves: those it adds; and a curve whose track is gone is one no longer.
    bool changed = false;
    for (const TrackCurve& cv : plan.curves) {
        bool dup = false;
        for (const TrackCurve& old : w.map.curves) dup = dup || old == cv;
        if (!dup) {
            w.map.curves.push_back(cv);
            changed = true;
        }
    }
    if (changed) w.map.rebuild_curves();
    for (std::size_t i = w.map.curves.size(); i-- > 0;) {
        const CurveInfo& info = w.map.curve_info[i];
        bool whole = info.ok;
        for (std::size_t k = 0; whole && k < info.pieces.size(); ++k) whole = piece_present(w.map, info.pieces[k]);
        if (whole) continue;
        w.map.curves.erase(w.map.curves.begin() + static_cast<std::ptrdiff_t>(i));
        w.map.rebuild_curves();
        changed = true;
    }
    if (changed) {
        w.graph_dirty = true;
        ++w.track_revision;
        world_event(w, EventType::TrackChanged, 0, 0);
        if (w.undo_seq != undo_seq_before && !w.undo.empty()) { // its undo puts them back as they were
            w.undo.back().has_curves = true;
            w.undo.back().curves = curves_before;
        }
    }
    return plan;
}

Plan build_command_inner(World& w, const Command& c, bool exec) {
    using namespace build_impl;
    Plan plan;
    if (c.company >= kMaxCompanies || !w.companies[c.company].active) {
        problem(plan, Err::BadArgument, -1, -1, -1);
        return plan;
    }
    if (water_handles(c.type)) return water_command(w, c, exec);
    Overlay ov{w.map, {}};
    switch (c.type) {
    case CmdType::LayTrack: {
        std::vector<u32> bought;
        plan_lay_track(w, c, plan, ov, &bought);
        finish_money(w, c, plan);
        {
            std::vector<TrackItem> its;
            track_items_of(c, its);
            std::size_t chain = 0; // the line's own items: a[3] when it relays track that is there, else up to the first relay item
            if (c.a[3] > 0) chain = static_cast<std::size_t>(c.a[3]);
            else
                while (chain < its.size() && !its[chain].relay) ++chain;
            describe_line(w, plan, c.a[1] > 0 ? c.a[1] - 1 : -1, c.a[2], chain, c.a[5] > 0 ? static_cast<std::size_t>(c.a[5]) : 0);
            describe_bought(plan);
        }
        if (exec && plan.ok()) {
            UndoRecord rec;
            apply_overlay(w, ov, true, &rec);
            for (const u32 b : bought) { // the town's buildings bought for it (an undo puts them back in their town)
                const MapObject* o = w.map.objects.get(b);
                if (o == nullptr) continue;
                UndoObject u;
                u.id = b;
                u.object = *o;
                rec.objects.push_back(u);
                town_drop_object(w, b);
                w.map.objects.destroy(b);
            }
            if (!plan.curves.empty()) { // the loose trees and bushes under its new big curves' line go too
                std::vector<CurveInfo> infos(plan.curves.size());
                for (std::size_t i = 0; i < plan.curves.size(); ++i) curve_walk(w.map, plan.curves[i], infos[i]);
                clear_loose_objects(w, new_curve_cover(w.map, plan.curves, infos), &rec);
            }
            book_construction(w, c.company, plan.cost);
            keep_undo(w, rec, c, plan.cost);
        }
        break;
    }
    case CmdType::ShapeLand: {
        std::vector<UndoCorner> moves;
        plan_shape_land(w, c, plan, moves);
        finish_money(w, c, plan);
        if (exec && plan.ok()) {
            UndoRecord rec;
            for (const UndoCorner& uc : moves) w.map.set_corner(uc.x, uc.y, uc.after);
            rec.corners = moves;
            book_construction(w, c.company, plan.cost);
            keep_undo(w, rec, c, plan.cost);
            ++w.land_revision;
            world_event(w, EventType::LandChanged, 0, 0);
        }
        break;
    }
    case CmdType::Undo: {
        i32 which = -1;
        plan_undo(w, c, plan, which);
        finish_money(w, c, plan);
        if (exec && plan.ok()) apply_undo(w, which);
        break;
    }
    case CmdType::LiftTrack: {
        plan_lift_track(w, c, plan, ov);
        scale_plan(w, plan);
        plan.available = w.companies[c.company].unlimited ? (static_cast<i64>(1) << 60) : w.companies[c.company].money;
        if (exec && plan.ok() && !ov.changed.empty()) {
            UndoRecord rec;
            apply_overlay(w, ov, false, &rec);
            book_construction(w, c.company, plan.cost);
            keep_undo(w, rec, c, plan.cost);
        }
        break;
    }
    case CmdType::SetRail: {
        plan_rail(w, c, plan, ov);
        finish_money(w, c, plan);
        if (exec && plan.ok() && !ov.changed.empty()) {
            UndoRecord rec;
            apply_overlay(w, ov, false, &rec);
            book_construction(w, c.company, plan.cost);
            keep_undo(w, rec, c, plan.cost);
        }
        break;
    }
    case CmdType::SetSignals: {
        plan_signals(w, c, plan, ov);
        finish_money(w, c, plan);
        if (exec && plan.ok() && !ov.changed.empty()) {
            UndoRecord rec;
            apply_overlay(w, ov, false, &rec);
            book_construction(w, c.company, plan.cost);
            keep_undo(w, rec, c, plan.cost);
        }
        break;
    }
    case CmdType::BuildPlatform: {
        PlatformPlan pp;
        plan_platform(w, c, plan, ov, pp);
        finish_money(w, c, plan);
        describe_site(plan, plan);
        if (exec && plan.ok() && !pp.tiles.empty()) {
            u32 id = pp.station;
            if (id == kNoId) {
                Station st;
                st.owner = c.company;
                st.ref_tile = pp.tiles[0];
                st.town = nearest_town(w, w.map.tile_x(pp.tiles[0]), w.map.tile_y(pp.tiles[0]), kTownReachTiles);
                for (StationCargo& sc : st.cargo) sc.rating = tier_rating_start(w);
                // Named after its town; a second station there gets a number.
                u32 same_town = 0;
                for (u32 i = 0; i < w.stations.slot_count(); ++i)
                    if (w.stations.alive_at(i) && w.stations.at(i).town == st.town && st.town != kNoId) ++same_town;
                const Town* town = w.towns.get(st.town);
                id = w.stations.create(st);
                Station* made = w.stations.get(id);
                if (town != nullptr) made->name = same_town == 0 ? town->name : numbered((town->name + " ").c_str(), same_town + 1);
                else made->name = numbered("Station ", pool_index(id) + 1);
            }
            Station* st = w.stations.get(id);
            for (auto& ch : ov.changed) {
                if (ch.second.station != 0xFFFF) continue;
                ch.second.station = static_cast<u16>(pool_index(id) + 1);
                ch.second.flags = static_cast<u8>(ch.second.flags | kTilePlatformA | kTilePlatformB);
                std::size_t pos = 0;
                while (pos < st->tiles.size() && st->tiles[pos] < ch.first) ++pos;
                st->tiles.insert(st->tiles.begin() + static_cast<std::ptrdiff_t>(pos), ch.first);
            }
            UndoRecord rec;
            if (pp.station == kNoId) rec.station = id; // it made the station: undoing it unmakes it
            apply_overlay(w, ov, true, &rec);
            clear_loose_objects(w, pp.plaza, &rec); // an elevated station's ground: trees and props go (back with an undo)
            for (const u32 gone : pp.clear) { // the town buildings bought for it (an undo puts them back in their town)
                const MapObject* o = w.map.objects.get(gone);
                if (o == nullptr) continue;
                UndoObject u;
                u.id = gone;
                u.object = *o;
                rec.objects.push_back(u);
                town_drop_object(w, gone);
                w.map.objects.destroy(gone);
            }
            book_construction(w, c.company, plan.cost);
            keep_undo(w, rec, c, plan.cost);
            station_update_acceptance(w, pool_index(id));
            plan.id = id;
        }
        break;
    }
    case CmdType::BuildDepot: {
        plan_depot(w, c, plan, ov);
        finish_money(w, c, plan);
        describe_site(plan, plan);
        if (exec && plan.ok()) {
            Depot d;
            d.owner = c.company;
            d.tile = w.map.tile_index(c.a[0], c.a[1]);
            d.entry = static_cast<u8>(c.a[2]);
            const u32 id = w.depots.create(d);
            w.depots.get(id)->name = numbered("Depot ", pool_index(id) + 1);
            ov.edit(d.tile).depot = static_cast<u16>(pool_index(id) + 1);
            UndoRecord rec;
            rec.depot = id;
            apply_overlay(w, ov, true, &rec);
            book_construction(w, c.company, plan.cost);
            keep_undo(w, rec, c, plan.cost);
            plan.id = id;
        }
        break;
    }
    case CmdType::RemoveDepot: {
        const u32 id = static_cast<u32>(c.a[0]);
        const Depot* d = w.depots.get(id);
        if (d == nullptr || d->owner != c.company) {
            problem(plan, d == nullptr ? Err::NoSuchEntity : Err::NotOwner, -1, -1, -1);
            break;
        }
        const i32 x = w.map.tile_x(d->tile);
        const i32 y = w.map.tile_y(d->tile);
        bool busy = any_reserved(w, d->tile, kLayerSurface);
        for (u32 i = 0; i < w.trains.slot_count() && !busy; ++i)
            busy = w.trains.alive_at(i) && w.trains.at(i).state == TrainState::InDepot && w.trains.at(i).depot == id;
        for (u32 i = 0; i < w.road_vehicles.slot_count() && !busy; ++i) // a road depot: vehicles inside, or one bound for it
            busy = w.road_vehicles.alive_at(i) && (w.road_vehicles.at(i).depot == id || w.road_vehicles.at(i).depot_target == id) &&
                   (w.road_vehicles.at(i).state == RoadState::InDepot || w.road_vehicles.at(i).depot_target == id);
        if (busy) {
            problem(plan, Err::TrainInTheWay, x, y, -1);
            break;
        }
        if (exec) {
            Tile& e = ov.edit(d->tile);
            e.track = 0;
            e.formation = kFormNone;
            e.formation_level = 0;
            e.depot = 0;
            if (e.bridge == kAxisNone && e.tunnel == kAxisNone) e.owner = 0xFF;
            w.depots.destroy(id);
            apply_overlay(w, ov, false);
        }
        break;
    }
    case CmdType::PlaceIndustry: {
        const Map& m = w.map;
        const i32 type = c.a[0];
        const i32 x0 = c.a[1];
        const i32 y0 = c.a[2];
        if (type < 0 || type >= static_cast<i32>(w.content->industries.size())) {
            problem(plan, Err::UnknownType, x0, y0, -1);
            break;
        }
        const IndustryType& it = w.content->industries[static_cast<std::size_t>(type)];
        if (x0 < 1 || y0 < 1 || x0 + it.fp_w >= m.width() || y0 + it.fp_h >= m.height()) {
            problem(plan, Err::OutOfMap, x0, y0, -1);
            break;
        }
        i32 lo = kMaxHeight;
        i32 hi = 0;
        for (i32 y = y0; y <= y0 + it.fp_h; ++y)
            for (i32 x = x0; x <= x0 + it.fp_w; ++x) {
                lo = min_of(lo, m.corner(x, y));
                hi = max_of(hi, m.corner(x, y));
            }
        for (i32 y = y0; y < y0 + it.fp_h; ++y) {
            for (i32 x = x0; x < x0 + it.fp_w; ++x) {
                const Tile& t = m.tile(x, y);
                if ((t.flags & kTileBlocked) != 0) problem(plan, Err::ObjectInTheWay, x, y, -1);
                else if (t.track != 0 || t.station != 0 || t.depot != 0 || t.bridge != kAxisNone) problem(plan, Err::TrackInTheWay, x, y, -1);
                else if (t.ground == static_cast<u8>(Ground::Water)) problem(plan, Err::WaterInTheWay, x, y, -1);
            }
        }
        if (hi - lo > 3) problem(plan, Err::NeedsFlatLand, x0, y0, -1, hi - lo); // a yard levels up to 3 m
        if (!plan.ok() || !exec) break;
        Industry ind;
        ind.type = static_cast<u16>(type);
        ind.x = x0;
        ind.y = y0;
        ind.level = hi;
        ind.town = nearest_town(w, x0 + it.fp_w / 2, y0 + it.fp_h / 2, 4 * kTownReachTiles);
        const Town* town = w.towns.get(ind.town);
        ind.name = town != nullptr ? town->name + " " + it.name : it.name;
        plan.id = w.industries.create(std::move(ind));
        std::vector<u32> tiles;
        for (i32 y = y0; y < y0 + it.fp_h; ++y) {
            for (i32 x = x0; x < x0 + it.fp_w; ++x) {
                Tile& t = w.map.tile(x, y);
                t.flags = static_cast<u8>(t.flags | kTileBlocked);
                tiles.push_back(m.tile_index(x, y));
            }
        }
        clear_loose_objects(w, tiles, nullptr);
        // A tile round the yard: trees and bushes go too (no crown over the yard's fence), and the
        // forest's own trees on those tiles (docs/core/api.md 15.7).
        const i32 mx0 = max_of(0, x0 - 1), my0 = max_of(0, y0 - 1);
        const i32 mx1 = min_of(m.width() - 1, x0 + it.fp_w), my1 = min_of(m.height() - 1, y0 + it.fp_h);
        for (i32 y = my0; y <= my1; ++y)
            for (i32 x = mx0; x <= mx1; ++x) {
                Tile& t = w.map.tile(x, y);
                t.forest_type = 0;
                t.forest_density = 0;
            }
        for (u32 i = 0; i < w.map.objects.slot_count(); ++i) {
            if (!w.map.objects.alive_at(i)) continue;
            const MapObject& o = w.map.objects.at(i);
            const ObjectType& ot = w.content->objects[o.type];
            if (ot.category != ObjCategory::Nature || (ot.flags & (kObjBlocks | kObjOnWater)) != 0) continue;
            const i32 tx = o.x_mm / kTileMm, ty = o.y_mm / kTileMm;
            if (tx >= mx0 && tx <= mx1 && ty >= my0 && ty <= my1) w.map.objects.destroy(w.map.objects.id_at(i));
        }
        stations_update_acceptance(w);
        ++w.land_revision;
        ++w.meta_revision;
        world_event(w, EventType::LandChanged, 0, 0);
        break;
    }
    case CmdType::SetRoad: {
        const Map& m = w.map;
        const i32 x = c.a[0];
        const i32 y = c.a[1];
        if (!m.has_tile(x, y)) {
            problem(plan, Err::OutOfMap, x, y, -1);
            break;
        }
        if (c.a[2] < 0 || c.a[2] > kRoadArterial || c.a[3] < 0 || c.a[3] > 15 || c.a[4] < 0 || c.a[4] > kSurfaceMarked) {
            problem(plan, Err::BadArgument, x, y, -1);
            break;
        }
        const Tile& t = m.tile(x, y);
        const u16 road = c.a[2] == 0 ? static_cast<u16>(0) : make_road(c.a[2], c.a[3], c.a[4]);
        if (road != 0 && !road_track_compatible(road, t.track)) {
            problem(plan, Err::TrackInTheWay, x, y, -1); // only a level crossing: straight track across a straight road
            break;
        }
        if (road != 0 && (t.flags & kTileBlocked) != 0) {
            problem(plan, Err::ObjectInTheWay, x, y, -1);
            break;
        }
        if (exec) {
            w.map.tile(x, y).road = road;
            ++w.land_revision;
            world_event(w, EventType::LandChanged, 0, 0);
        }
        break;
    }
    case CmdType::PlanRoad:
    case CmdType::PlanBlock:
    case CmdType::PlanReserve: {
        Town* town = w.towns.get(static_cast<u32>(c.a[0]));
        if (town == nullptr) {
            problem(plan, Err::NoSuchEntity, -1, -1, -1);
            break;
        }
        const Map& m = w.map;
        if (c.type == CmdType::PlanRoad) {
            if (!m.has_tile(c.a[1], c.a[2]) || c.a[3] < 1 || c.a[3] > kRoadArterial || c.a[4] < 0 || c.a[4] > 15 || c.a[5] < 0) {
                problem(plan, m.has_tile(c.a[1], c.a[2]) ? Err::BadArgument : Err::OutOfMap, c.a[1], c.a[2], -1);
                break;
            }
            if (exec) {
                PlanRoad pr;
                pr.x = static_cast<i16>(c.a[1]);
                pr.y = static_cast<i16>(c.a[2]);
                pr.road = make_road(c.a[3], c.a[4], kSurfaceEarth);
                pr.opens_at = static_cast<u32>(c.a[5]);
                town->plan_roads.push_back(pr);
            }
            break;
        }
        const i32 x0 = min_of(c.a[1], c.a[3]);
        const i32 y0 = min_of(c.a[2], c.a[4]);
        const i32 x1 = max_of(c.a[1], c.a[3]);
        const i32 y1 = max_of(c.a[2], c.a[4]);
        const i32 kinds = c.type == CmdType::PlanBlock ? static_cast<i32>(kPlotKinds) : static_cast<i32>(kReserveKinds);
        if (!m.has_tile(x0, y0) || !m.has_tile(x1, y1) || c.a[5] < 0 || c.a[5] >= kinds) {
            problem(plan, m.has_tile(x0, y0) && m.has_tile(x1, y1) ? Err::BadArgument : Err::OutOfMap, x0, y0, -1);
            break;
        }
        if (exec) {
            PlanArea a;
            a.x0 = static_cast<i16>(x0);
            a.y0 = static_cast<i16>(y0);
            a.x1 = static_cast<i16>(x1);
            a.y1 = static_cast<i16>(y1);
            a.kind = static_cast<u8>(c.a[5]);
            (c.type == CmdType::PlanBlock ? town->plan_blocks : town->plan_reserves).push_back(a);
        }
        break;
    }
    case CmdType::CreateTown: {
        if (!w.map.has_tile(c.a[0], c.a[1])) {
            problem(plan, Err::OutOfMap, c.a[0], c.a[1], -1);
            break;
        }
        if (exec) {
            Town t;
            t.cx = c.a[0];
            t.cy = c.a[1];
            std::size_t n = 0;
            while (n < sizeof(c.text) && c.text[n] != 0) ++n;
            t.name.assign(c.text, n);
            plan.id = w.towns.create(std::move(t));
            ++w.meta_revision;
        }
        break;
    }
    case CmdType::SetTier: {
        if (c.a[0] < 0 || c.a[0] >= static_cast<i32>(w.content->tiers.size())) {
            problem(plan, Err::BadArgument, -1, -1, -1);
            break;
        }
        if (exec) {
            w.tier = static_cast<u8>(c.a[0]);
            // At the start of a game (nothing spent yet) the companies get the tier's starting cash.
            const TierRules* t = w.tier_rules();
            for (Company& co : w.companies)
                if (w.tick == 0 && co.active && !co.unlimited && co.total.expenses() == 0 && co.total.income == 0 && t != nullptr) co.money = t->start_money;
        }
        break;
    }
    case CmdType::BuildRoad:
    case CmdType::RemoveRoad:
    case CmdType::BuildRoadStop:
    case CmdType::RemoveRoadStop:
    case CmdType::BuildRoadDepot:
    case CmdType::BuyRoadVehicle:
    case CmdType::SellRoadVehicle:
    case CmdType::RoadVehicleSetLine:
    case CmdType::RoadVehicleToDepot:
    case CmdType::SetRoadCurve:
    case CmdType::RemoveRoadBridge:
    case CmdType::PlanMotorway:
    case CmdType::BuildInterchange: road_command(w, c, exec, plan); break;
    case CmdType::SetRules: {
        if (c.a[0] < 0 || c.a[0] > 1) {
            problem(plan, Err::BadArgument, -1, -1, -1);
            break;
        }
        if (exec) w.signalling = static_cast<u8>(c.a[0]);
        if (exec && (c.a[1] == 1 || c.a[1] == 2)) w.crashes = static_cast<u8>(c.a[1] - 1);
        break;
    }
    default: break;
    }
    return plan;
}

u32 town_nearest(const World& w, i32 x, i32 y) { return build_impl::nearest_town(w, x, y, balance::kTownReachTiles); }
void build_keep_undo(World& w, UndoRecord& rec, const Command& c, i64 money) { build_impl::keep_undo(w, rec, c, money); }
void build_clear_loose(World& w, std::vector<u32> tiles, UndoRecord* rec) { build_impl::clear_loose_objects(w, std::move(tiles), rec); }

// A house joins the nearest town when it is placed, and leaves it when it is removed.
void town_adopt_object(World& w, u32 object_id, i32 reach) {
    const MapObject* o = w.map.objects.get(object_id);
    if (o == nullptr) return;
    const ObjectType& type = w.content->objects[o->type];
    if (type.population == 0 && type.accept_passengers == 0 && type.accept_mail == 0) return;
    const i32 tx = min_of(o->x_mm / kTileMm, w.map.width() - 1);
    const i32 ty = min_of(o->y_mm / kTileMm, w.map.height() - 1);
    Town* t = w.towns.get(build_impl::nearest_town(w, tx, ty, reach));
    if (t == nullptr) return;
    for (const House& had : t->houses)
        if (had.object == object_id) return;
    House h;
    h.object = object_id;
    h.tile = w.map.tile_index(tx, ty);
    h.population = type.population;
    h.built = static_cast<i16>(w.tick == 0 ? 0 : w.cal.year); // the map's own: a year its type was built in (towns.cpp)
    // Kept in the order of the objects, so that a map loads to the same town however it was made.
    std::size_t pos = t->houses.size();
    while (pos > 0 && t->houses[pos - 1].object > object_id) --pos;
    t->houses.insert(t->houses.begin() + static_cast<std::ptrdiff_t>(pos), h);
    t->population += type.population;
}

void town_drop_object(World& w, u32 object_id) {
    for (u32 i = 0; i < w.towns.slot_count(); ++i) {
        if (!w.towns.alive_at(i)) continue;
        Town& t = w.towns.at(i);
        for (std::size_t k = 0; k < t.houses.size(); ++k) {
            if (t.houses[k].object != object_id) continue;
            t.population -= t.houses[k].population;
            t.houses.erase(t.houses.begin() + static_cast<std::ptrdiff_t>(k));
            return;
        }
    }
}

// After a game is loaded (night 5): nothing a town built and no forest under a big curve's line. Games from
// before night 5 let the arc pass over houses beside its staircase (the town only kept off the pieces' own tiles)
// and kept the forest there. A town's building with a tile under the line goes, as a bought one does (its people
// with it); a building a site is replacing is left to the site. The same on every load of the same game.
void track_clear_after_load(World& w) {
    Map& m = w.map;
    if (m.curve_cover_tiles.empty()) return;
    for (const u32 ti : m.curve_cover_tiles) {
        Tile& t = m.tile_at(ti);
        t.forest_type = 0;
        t.forest_density = 0;
    }
    std::vector<u32> gone;
    for (u32 s = 0; s < w.towns.slot_count(); ++s) {
        if (!w.towns.alive_at(s)) continue;
        const Town& tn = w.towns.at(s);
        for (const House& h : tn.houses) {
            const MapObject* o = m.objects.get(h.object);
            if (o == nullptr) continue;
            const ObjectType& ot = w.content->objects[o->type];
            if (ot.fp_w == 0 || ot.fp_h == 0) continue;
            i32 x0 = 0, y0 = 0, x1 = 0, y1 = 0;
            build_impl::building_rect(ot, *o, x0, y0, x1, y1);
            bool under = false;
            for (i32 y = y0; y <= y1 && !under; ++y)
                for (i32 x = x0; x <= x1 && !under; ++x) under = m.has_tile(x, y) && m.under_curve(m.tile_index(x, y));
            if (!under) continue;
            bool on_site = false;
            for (const Site& st : tn.sites) on_site = on_site || std::find(st.old.begin(), st.old.end(), h.object) != st.old.end();
            if (!on_site) gone.push_back(h.object);
        }
    }
    for (const u32 id : gone) {
        const MapObject* o = m.objects.get(id);
        if (o == nullptr) continue;
        i32 x0 = 0, y0 = 0, x1 = 0, y1 = 0;
        build_impl::building_rect(w.content->objects[o->type], *o, x0, y0, x1, y1);
        for (i32 y = y0; y <= y1; ++y)
            for (i32 x = x0; x <= x1; ++x)
                if (m.has_tile(x, y) && m.tile(x, y).track == 0) m.tile(x, y).flags = static_cast<u8>(m.tile(x, y).flags & ~kTileBlocked);
        town_drop_object(w, id);
        m.objects.destroy(id);
    }
}

} // namespace wb
