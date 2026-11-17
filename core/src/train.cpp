// Train movement: speed control, reservation of the track ahead, stopping at
// platforms and dwelling. See docs/core/design.md, "Trains".
#include <algorithm>
#include <vector>

#include "sim_internal.h"
#include "wb/balance.h"

namespace wb {

namespace train_impl {

constexpr i64 kHeadGapMm = 3000;       // kept between the head and track another train holds
constexpr i64 kReserveMarginMm = 8000; // reserved beyond the braking distance
constexpr i64 kReleaseSlackMm = 1000;  // the tail clears a piece by this much before it is released
constexpr u32 kHistorySteps = 6;       // path steps kept behind the tail (the renderer needs the curve there)
constexpr u32 kTrimBatch = 32;
constexpr i64 kBrakeCurvePercent = 85; // planned braking uses this share of the brake force
constexpr u32 kWhistleLeadTicks = 45;  // the whistle sounds this long before departure
constexpr i64 kStartingBelowMmS = 2500;
constexpr u32 kRouteRetryTicks = 90;
constexpr i64 kRollingMnPerKg = 20;    // rolling resistance, millinewtons per kilogram
constexpr i64 kDragDivisor = 167;      // air drag in mN = v_mm_s^2 / 167  (about 6 N per (m/s)^2)
// Weight along the slope: 9810 mN/kg, scaled by 0.16 so that the steepest
// track (1 level per tile, 12.5 %) pulls like a 2 % gradient on a real railway.
constexpr i64 kGradeMnPerKg = 1570;

// The tail: path step and offset `length` mm behind the head.
void tail_position(const Train& t, i64 length, u32& idx, i64& off) {
    i64 behind = t.head_off;
    idx = t.head_idx;
    while (behind < length && idx > 0) {
        --idx;
        behind += t.path[idx].len;
    }
    off = behind > length ? behind - length : 0;
}

void trim_history(Train& t) {
    if (t.tail_idx <= kHistorySteps + kTrimBatch) return;
    const u32 cut = t.tail_idx - kHistorySteps;
    t.path.erase(t.path.begin(), t.path.begin() + static_cast<std::ptrdiff_t>(cut));
    t.head_idx -= cut;
    t.tail_idx -= cut;
    t.res_idx -= cut;
    for (Leg& l : t.legs) {
        l.run_first = l.run_first >= cut ? l.run_first - cut : 0;
        l.run_last = l.run_last >= cut ? l.run_last - cut : 0;
        l.stop_idx = l.stop_idx >= cut ? l.stop_idx - cut : 0;
    }
}

constexpr u32 kBlockRetryTicks = 30;   // station blocks: a waiting train looks again this often

i64 value_of(const World& w, const Train& t) {
    if (!t.ever_left) return t.price_paid;
    // A straight line from the price to a tenth of it at the end of its design life (spec 10 4.6).
    return t.price_paid * max_of<i64>(100, 1000 - 900 * min_of(train_life_permille(w, t), 1000) / 1000) / 1000;
}

// Old trains break down more often (spec 10 4.7). Every 10 s a running train may fail, by a
// keyed draw: the chance is a tenth of its unreliability. On mild tiers it then limps at half
// speed for 30 s; where breakdowns are on it first stands for 15 s.
void maybe_break_down(World& w, u32 index) {
    Train& t = w.trains.at(index);
    const TierRules* tier = w.tier_rules();
    u8 mode = tier != nullptr ? tier->breakdowns : 0;
    if (t.owner < kMaxCompanies && w.companies[t.owner].unlimited) mode = 0; // an unlimited company plays as on Sandbox
    if (mode == 0 || t.breakdown_stop != 0 || t.breakdown_slow != 0 || t.speed_q == 0) return;
    if ((w.tick + 37u * index) % 300u != 0) return;
    const u32 chance = static_cast<u32>(1000 - train_reliability(w, t)) / 10;
    const u32 draw = hash3(static_cast<u32>(w.seed), w.trains.id_at(index), w.tick) % 1000u;
    if (draw >= chance) return;
    t.breakdown_stop = mode >= 2 ? 450u : 0u;
    t.breakdown_slow = 900u;
    world_event(w, EventType::TrainBrokeDown, w.trains.id_at(index), 0, mode >= 2 ? 1u : 0u);
}

PieceRef depot_exit_ref(const Depot& d) {
    const Piece piece = (d.entry == kEdgeN || d.entry == kEdgeS) ? kPieceNS : kPieceEW;
    return make_ref(d.tile, kLayerSurface, piece, kPieceEndB[piece] == d.entry ? 0u : 1u);
}

// ---- Movement authority (docs/mechanics/04) ---------------------------------------
// With station blocks a train moves only over track it has been given: its authority, the
// reserved steps of its path up to res_idx. An authority ends at a signal that faces the
// train, where the train then fits clear of every junction, or at its platform. With no
// signals on the way that is the whole stretch to the next platform.

struct Grant {
    bool ok = true;
    WaitReason why = WaitReason::None;
    u32 holder = kNoId; // index of the train in the way
    PieceRef piece = 0; // the piece it could not have
};

// Held at the signal on path step k, would the train stand clear of every junction behind it?
bool fits_at(const World& w, const Train& t, u32 k) {
    i64 span = t.spec.length_mm + balance::kFitMarginMm + balance::kSignalMarginMm;
    for (u32 j = k;; --j) {
        if (piece_in_conflict(w.map, t.path[j].ref)) return false;
        span -= t.path[j].len;
        if (span <= 0 || j == 0) return true;
    }
}

// The head-on rule. Beyond the signal on step k, as far as the next place where the train
// has a choice of ways or could stop again, is any track held by a train coming towards it?
// Then it must not go to that signal: the other train needs the way it would stand in.
u32 head_on_holder(World& w, const Train& t, u32 index, u32 k) {
    const TrackGraph& g = w.track_graph();
    const u32 run_first = t.legs[0].run_first;
    u32 seen = 0;
    for (u32 j = k + 1; j < t.path.size() && j < run_first && seen < balance::kHeadOnScan; ++j, ++seen) {
        const PieceRef r = t.path[j].ref;
        const u32 holder = w.res.blocker(r);
        if (holder != kNoId && holder != index) {
            const int dir = train_claim_direction(w, holder, r);
            if (dir >= 0 && dir != static_cast<int>(ref_dir(r))) {
                // It is coming. It is only in the way if it will need the track this train
                // would stand on at the signal (it may pass by another track: a passing loop).
                const Train& other = w.trains.at(holder);
                i64 span = t.spec.length_mm + balance::kFitMarginMm;
                bool needs = other.path.empty();
                for (u32 s = k; !needs && span > 0; --s) {
                    const PieceRef mine = ref_key(t.path[s].ref);
                    for (u32 q = other.head_idx; q < other.path.size() && !needs; ++q) needs = ref_key(other.path[q].ref) == mine;
                    span -= t.path[s].len;
                    if (s == 0) break;
                }
                if (needs || other.leg_count == 0) return holder;
            }
        }
        if (piece_has_signal(w.map, r)) break; // the next place it could wait
        const i32 d = g.find(r);
        if (d >= 0 && g.succ_end(static_cast<u32>(d)) - g.succ_first(static_cast<u32>(d)) > 1) break; // a way round begins here
    }
    return kNoId;
}

// More track for the train: from the end of what it holds to the next place it may stop.
// All of it or none.
Grant extend_authority(World& w, u32 index) {
    Train& t = w.trains.at(index);
    Grant g;
    const Leg& leg = t.legs[0];
    if (t.res_idx >= leg.run_last) return g;
    u32 last = leg.run_last;
    // A signal inside its own platform does not hold it: it stops at the platform.
    for (u32 k = t.res_idx + 1; k < leg.run_first; ++k) {
        if (!piece_has_signal(w.map, t.path[k].ref) || !fits_at(w, t, k)) continue;
        const u32 coming = head_on_holder(w, t, index, k);
        if (coming != kNoId) {
            g.ok = false;
            g.why = WaitReason::HeadOn;
            g.holder = coming;
            g.piece = t.path[k].ref;
            return g;
        }
        last = k;
        break;
    }
    // Crashes on (docs/mechanics/20-train-crashes.md): track that no signal protects, up to its platform.
    // (A train held at a signal is protected by it; so is a stretch with a signal facing it before its platform.)
    bool unprotected = w.crashes != 0 && last == leg.run_last && !piece_has_signal(w.map, t.path[t.res_idx].ref);
    for (u32 k = t.res_idx + 1; unprotected && k < leg.run_first; ++k) unprotected = !piece_has_signal(w.map, t.path[k].ref);
    bool sight = false;
    for (u32 k = t.res_idx + 1; k <= last; ++k) {
        const u32 holder = w.res.blocker(t.path[k].ref);
        if (holder == kNoId) continue;
        if (holder == index && k > t.res_idx + 1) { // it comes round to track it stands on itself: far enough
            last = k - 1;
            break;
        }
        if (unprotected && holder != index && k < leg.run_first && w.trains.at(holder).state != TrainState::Crashed) {
            // A train coming towards it, or crossing its way: it does not wait, it runs on sight (and may meet it).
            const u32 have = w.res.holder(t.path[k].ref);
            const int dir = have == holder ? train_claim_direction(w, holder, t.path[k].ref) : -1;
            const bool crossing = have != holder;
            const bool coming = dir >= 0 && dir != static_cast<int>(ref_dir(t.path[k].ref));
            if (crossing || coming) {
                sight = true;
                continue;
            }
        }
        g.ok = false;
        g.why = k >= leg.run_first && holder != index ? WaitReason::NoPlatform : WaitReason::TrackOccupied;
        g.holder = holder != index ? holder : kNoId; // (a train longer than the loop it runs round waits for itself)
        g.piece = t.path[k].ref;
        return g;
    }
    for (u32 k = t.res_idx + 1; k <= last; ++k) w.res.try_reserve(t.path[k].ref, index); // (on sight: not what another holds)
    t.res_idx = max_of(t.res_idx, last);
    t.claimed = true;
    if (sight) t.on_sight = true;
    return g;
}

// The way beyond what it holds, planned again from there with the traffic as it is now: a
// free platform, the other track of a loop.
void replan_ahead(World& w, u32 index) {
    Train& t = w.trains.at(index);
    const u16 stop = t.legs[0].stop;
    t.path.resize(static_cast<std::size_t>(t.res_idx) + 1);
    t.leg_count = 0;
    if (stop != kLegDepot) t.next_stop = stop;
    train_plan_leg(w, index);
}

// It did not get the track it asked for: remember why, and since when (the longest wait is served first).
void note_refusal(World& w, Train& t, const Grant& g) {
    if (t.need_since == 0xFFFFFFFFu) t.need_since = w.tick;
    t.reason = t.deadlocked ? WaitReason::Deadlocked : g.why;
    t.blocked_by = g.holder != kNoId ? w.trains.id_at(g.holder) : kNoId;
    t.wait_ref = g.piece;
}

void note_granted(Train& t) {
    t.need_since = 0xFFFFFFFFu;
    t.deadlocked = false;
    t.fix = 0;
    t.reason = WaitReason::None;
    t.blocked_by = kNoId;
    t.wait_ref = 0;
}

// Does the engine have to run round when the train changes direction? Not when the vehicle
// at the other end has a cab that will then face forward.
bool needs_run_round(const World& w, const Train& t) {
    const std::size_t rear = t.vehicles.size() - 1;
    const VehicleType& vt = w.content->vehicles[t.vehicles[rear]];
    const bool rear_backwards = rear < t.vflags.size() && (t.vflags[rear] & 1) != 0;
    return !(vt.cab == 2 || (vt.cab == 1 && rear_backwards));
}

// Does the track ahead of the head end at a buffer stop: no successor, before any place where
// the track divides? (Within kDeadEndScan pieces; a long single line counts as open.)
constexpr int kDeadEndScan = 64;
bool dead_end_ahead(const World& w, const Train& t) {
    PieceRef r = t.path[t.head_idx].ref;
    for (int k = 0; k < kDeadEndScan; ++k) {
        RefList next;
        successors(w.map, r, next);
        if (next.n == 0) return true;
        if (next.n > 1) return false;
        r = next.v[0];
    }
    return false;
}

// Is the path behind the head shorter than the train? Then its tail is clamped to the first step
// and stands on track the path no longer knows (a consist that grew while it stood, an old save).
bool history_short(const Train& t) {
    i64 behind = t.head_off;
    for (u32 k = 0; k < t.head_idx && behind < t.spec.length_mm; ++k) behind += t.path[k].len;
    return behind < t.spec.length_mm;
}

// A standing train whose next stop lies behind it turns round: when no track leads there
// ahead (forward_cost < 0), or when the way back is shorter even after what turning costs.
// With no way either way it still turns once when it stands nose to a buffer stop, so that it
// faces the open line (docs/mechanics/03, "Turning round"); `turned` keeps it from turning back.
bool try_turn(World& w, u32 index, i64 forward_cost) {
    Train& t = w.trains.at(index);
    if (t.turned || t.turn_asked || t.vehicles.empty() || t.speed_q != 0) return false;
    const Line* line = w.lines.get(t.line);
    if (!w.depots.valid(t.depot_target) && (line == nullptr || line->stops.empty())) return false;
    u32 ti = 0;
    i64 toff = 0;
    tail_position(t, t.spec.length_mm, ti, toff);
    const bool to_depot = w.depots.valid(t.depot_target);
    const u16 stop = to_depot ? t.next_stop : static_cast<u16>((t.leg_count > 0 && t.legs[0].stop != kLegDepot ? t.legs[0].stop : t.next_stop) % line->stops.size());
    for (u32 k = ti; k <= t.head_idx; ++k) // not against a signal that makes its own track one-way
        if (piece_one_way_against(w.map, ref_reverse(t.path[k].ref))) return false;
    // Still coming out of its depot (its tail inside), it can only turn away from the depot's door.
    i64 back = t.emerging ? -1 : route_cost_target(w, index, ref_reverse(t.path[ti].ref));
    // A train longer than the path it knows (its tail clamped to the first step), or one whose tail is
    // still in its depot, may have its tail beyond the points it needs: it turns from the first step of
    // its body from which track leads to its stop. (Example: a depot on a stub beside the points, a
    // train longer than the way from the points to the buffer stop of the terminus it first serves.)
    u32 drop = 0;
    if (back < 0 && forward_cost < 0 && (t.emerging || history_short(t))) {
        for (u32 k = ti + 1; k <= t.head_idx && back < 0; ++k) {
            back = route_cost_target(w, index, ref_reverse(t.path[k].ref));
            if (back >= 0) drop = k;
        }
    }
    if (t.emerging && drop == 0) return false;
    if (back < 0) {
        if (forward_cost >= 0 || !dead_end_ahead(w, t)) return false;
        RefList behind;
        successors(w.map, ref_reverse(t.path[ti].ref), behind);
        if (behind.n == 0) return false; // buffers at both ends: nothing to face
        back = 0;
    }
    const bool run_round = needs_run_round(w, t);
    const i64 total = back + balance::kReverseCostMm + (run_round ? balance::kRunRoundCostMm : 0);
    if (forward_cost >= 0 && total >= forward_cost) return false;
    train_reset_route(w, index);
    if (drop > 0) {
        for (u32 k = t.tail_idx; k < drop; ++k) w.res.release(t.path[k].ref, index);
        t.path.erase(t.path.begin(), t.path.begin() + static_cast<std::ptrdiff_t>(drop));
        t.head_idx -= drop;
        t.res_idx -= drop;
        t.tail_idx = t.tail_idx > drop ? t.tail_idx - drop : 0;
        t.emerging = false; // what was left in the depot comes along behind the new tail
    }
    if (!to_depot) t.next_stop = stop;
    t.state = TrainState::Turning;
    t.reason = WaitReason::Turning;
    t.turn_left = static_cast<u32>(run_round ? balance::kRunRoundTicks : balance::kReverseTicks);
    t.turned = true;
    return true;
}

// The wait is over: the tail becomes the head. The train stands on exactly the same track.
void finish_turn(World& w, u32 index) {
    Train& t = w.trains.at(index);
    u32 ti = 0;
    i64 toff = 0;
    tail_position(t, t.spec.length_mm, ti, toff);
    for (u32 k = t.tail_idx; k < ti; ++k) w.res.release(t.path[k].ref, index);
    for (u32 k = t.head_idx + 1; k <= t.res_idx && k < t.path.size(); ++k) w.res.release(t.path[k].ref, index);
    // What lay ahead becomes the history behind the new tail (the renderer wants the curve there).
    const u32 hi = min_of<u32>(t.head_idx + kHistorySteps, static_cast<u32>(t.path.size() - 1));
    std::vector<PathStep> turned;
    for (u32 k = hi + 1; k-- > ti;) {
        PathStep step;
        step.ref = ref_reverse(t.path[k].ref);
        turned.push_back(step);
    }
    finish_path_steps(w.map, turned, 0, 0);
    const u32 old_head = t.head_idx;
    t.path.swap(turned);
    t.tail_idx = hi - old_head;
    t.head_idx = hi - ti;
    t.res_idx = t.head_idx;
    const i64 len = t.path[t.head_idx].len;
    t.head_off = static_cast<i32>(clamp_of<i64>(len - toff, 0, len));
    t.frac_q = 0;
    t.speed_q = 0;
    t.leg_count = 0;
    t.claimed = false;
    t.retry_in = 0;

    // The consist. With a cab at the new front the vehicles simply count from the other end,
    // each now facing the other way. Otherwise the engine (with its tender) runs round: that
    // block keeps its order and its facing at the new front, the rest count from the other end.
    const std::size_t n = t.vehicles.size();
    t.vflags.resize(n, 0);
    const bool run_round = needs_run_round(w, t);
    std::size_t block = 0;
    if (run_round) {
        while (block < n) {
            const VehicleType& vt = w.content->vehicles[t.vehicles[block]];
            if (vt.power_w <= 0 && !vt.stays_with_engine) break;
            ++block;
        }
    }
    std::vector<u16> vehicles(n);
    std::vector<u8> flags(n);
    std::vector<u8> place(n);
    for (std::size_t j = 0; j < n; ++j) {
        const std::size_t to = j < block ? j : block + (n - 1 - j);
        vehicles[to] = t.vehicles[j];
        flags[to] = j < block ? t.vflags[j] : static_cast<u8>(t.vflags[j] ^ 1u);
        place[j] = static_cast<u8>(to);
    }
    for (CargoLoad& load : t.cargo)
        if (load.vehicle < n) load.vehicle = place[load.vehicle];
    t.vehicles.swap(vehicles);
    t.vflags.swap(flags);
    t.state = t.at_stop ? TrainState::Dwelling : TrainState::Blocked;
    t.reason = WaitReason::None;
    world_event(w, EventType::TrainTurned, w.trains.id_at(index), t.at_stop ? t.last_station : kNoId, run_round ? 1u : 0u);
}

// A standing train wants to go. True when it may.
bool depart(World& w, u32 index) {
    Train& t = w.trains.at(index);
    if (w.signalling == 0) {
        if (t.leg_count > 0) return true;
        // Nothing leads on from here: wait at the platform, or go back the way it came.
        t.reason = WaitReason::NoRoute;
        if (t.stood % kBlockRetryTicks == 0) try_turn(w, index, -1);
        return false;
    }
    // Station blocks: the train plans now, with the traffic as it is, and leaves only when
    // the way to the next signal (with none, to its next platform) is its own.
    if (t.need_since == 0xFFFFFFFFu) t.need_since = w.tick;
    if (t.retry_in > 0) {
        --t.retry_in;
        return false;
    }
    if (!t.at_stop) { // stopped out on the line: let go of everything ahead and plan from here
        for (u32 k = t.head_idx + 1; k <= t.res_idx && k < t.path.size(); ++k) w.res.release(t.path[k].ref, index);
        t.res_idx = t.head_idx;
    }
    train_reset_route(w, index);
    t.retry_in = kBlockRetryTicks;
    i64 forward = -1;
    const bool planned = train_plan_leg(w, index, &forward);
    if (try_turn(w, index, planned ? forward : -1)) return false;
    if (!planned) {
        if (t.reason != WaitReason::NoRoute) {
            const Line* line = w.lines.get(t.line);
            const bool to_line = !w.depots.valid(t.depot_target) && line != nullptr && !line->stops.empty();
            world_event(w, EventType::TrainLost, w.trains.id_at(index), to_line ? line->stops[t.next_stop % line->stops.size()].station : kNoId);
        }
        t.reason = WaitReason::NoRoute;
        t.blocked_by = kNoId;
        t.deadlocked = false;
        if (!t.at_stop) t.state = TrainState::NoRoute;
        return false;
    }
    const Grant grant = extend_authority(w, index);
    if (!grant.ok) {
        train_reset_route(w, index);
        t.retry_in = kBlockRetryTicks;
        note_refusal(w, t, grant);
        if (!t.at_stop) t.state = TrainState::Blocked;
        return false;
    }
    t.retry_in = 0;
    note_granted(t);
    return true;
}

// A train in its depot comes out when it has somewhere to go and the way is clear.
void depot_step(World& w, u32 index) {
    Train& t = w.trains.at(index);
    if (t.hold) {
        t.reason = WaitReason::Stopped;
        t.blocked_by = kNoId;
        t.need_since = 0xFFFFFFFFu;
        return;
    }
    if (t.retry_in > 0) {
        --t.retry_in;
        return;
    }
    t.retry_in = kBlockRetryTicks;
    const Depot* depot = w.depots.get(t.depot);
    const Line* line = w.lines.get(t.line);
    if (depot == nullptr || line == nullptr || line->stops.size() < 2) {
        t.reason = WaitReason::NoLine;
        return;
    }
    const PieceRef out = depot_exit_ref(*depot);
    if (t.need_since == 0xFFFFFFFFu) t.need_since = w.tick;
    const u32 holder = w.res.blocker(out);
    if (holder != kNoId) { // another train is still coming out
        t.reason = WaitReason::TrackOccupied;
        t.blocked_by = w.trains.id_at(holder);
        return;
    }
    PathStep first;
    first.ref = out;
    t.path.assign(1, first);
    finish_path_steps(w.map, t.path, 0, 0);
    t.head_idx = 0;
    t.head_off = 0;
    t.frac_q = 0;
    t.speed_q = 0;
    t.tail_idx = 0;
    t.res_idx = 0;
    t.leg_count = 0;
    // Its first call is the first stop of the line that track leads to from here.
    bool planned = false;
    for (std::size_t k = 0; k < line->stops.size() && !planned; ++k) {
        t.next_stop = static_cast<u16>(k);
        planned = train_plan_leg(w, index);
    }
    w.res.try_reserve(out, index);
    Grant grant;
    if (planned && w.signalling != 0) grant = extend_authority(w, index);
    if (!planned || !grant.ok) {
        w.res.release(out, index);
        t.path.clear();
        t.leg_count = 0;
        t.next_stop = 0;
        t.claimed = false;
        t.reason = planned ? grant.why : route_needs_rail(w, index, out) ? WaitReason::NeedsWires : WaitReason::NoRoute; // night 5
        t.blocked_by = planned && grant.holder != kNoId ? w.trains.id_at(grant.holder) : kNoId;
        return;
    }
    t.state = TrainState::Starting;
    t.emerging = true;
    t.ever_left = true;
    t.at_stop = false;
    t.last_station = kNoId;
    note_granted(t);
    t.retry_in = 0;
    world_event(w, EventType::TrainLeftDepot, w.trains.id_at(index), t.depot);
}

} // namespace train_impl

void train_update_stops(Train& t) {
    const i64 length = t.spec.length_mm;
    for (u32 k = 0; k < t.leg_count; ++k) {
        Leg& l = t.legs[k];
        i64 run_len = 0;
        for (u32 i = l.run_first; i <= l.run_last; ++i) run_len += t.path[i].len;
        // Centred on the platform; a train longer than the platform stops with its head at the far end.
        i64 c = length <= run_len ? (run_len + length) / 2 : run_len;
        u32 idx = l.run_first;
        while (idx < l.run_last && c > t.path[idx].len) {
            c -= t.path[idx].len;
            ++idx;
        }
        l.stop_idx = idx;
        l.stop_off = static_cast<i32>(min_of<i64>(c, t.path[idx].len));
    }
}

i64 train_value(const World& w, const Train& t) { return train_impl::value_of(w, t); }

u32 train_braking_step(const World& w, u32 index) {
    const Train& t = w.trains.at(index);
    if (t.path.empty()) return 0;
    const i64 v = mm_s_from_speed_q(t.speed_q);
    const i64 brake = max_of<i64>(1, static_cast<i64>(t.spec.brake_mm_s2) * train_impl::kBrakeCurvePercent / 100);
    const i64 need = v * v / (2 * brake) + train_impl::kHeadGapMm;
    i64 d = static_cast<i64>(t.path[t.head_idx].len) - t.head_off;
    u32 k = t.head_idx;
    while (d < need && k < t.res_idx) {
        ++k;
        d += t.path[k].len;
    }
    return k;
}

void train_trim_authority(World& w, u32 index, u32 keep) {
    Train& t = w.trains.at(index);
    if (t.state == TrainState::Limbo || t.state == TrainState::InDepot || t.path.empty()) return;
    keep = max_of(keep, train_braking_step(w, index));
    if (keep >= t.res_idx) return;
    for (u32 k = keep + 1; k <= t.res_idx && k < t.path.size(); ++k) w.res.release(t.path[k].ref, index);
    t.res_idx = keep;
    t.leg_count = 0;
    t.claimed = false;
    if (t.path.size() > static_cast<std::size_t>(keep) + 1) t.path.resize(static_cast<std::size_t>(keep) + 1);
}

int train_claim_direction(const World& w, u32 index, PieceRef piece) {
    if (!w.trains.alive_at(index)) return -1;
    const Train& t = w.trains.at(index);
    for (u32 k = t.tail_idx; k <= t.res_idx && k < t.path.size(); ++k)
        if (ref_key(t.path[k].ref) == ref_key(piece)) return static_cast<int>(ref_dir(t.path[k].ref));
    return -1;
}

bool train_send_back(World& w, u32 index, bool exec, u32* station) {
    using namespace train_impl;
    Train& t = w.trains.at(index);
    if (t.state == TrainState::Limbo || t.state == TrainState::InDepot || t.state == TrainState::Turning || t.speed_q != 0 || t.emerging || t.path.empty()) return false;
    const Line* line = w.lines.get(t.line);
    if (line == nullptr || line->stops.empty()) return false;
    u32 ti = 0;
    i64 toff = 0;
    tail_position(t, t.spec.length_mm, ti, toff);
    for (u32 k = ti; k <= t.head_idx; ++k) // not against a signal that makes its own track one-way
        if (piece_one_way_against(w.map, ref_reverse(t.path[k].ref))) return false;
    const PieceRef back = ref_reverse(t.path[ti].ref);
    const std::size_t n = line->stops.size();
    const std::size_t target = (t.leg_count > 0 && t.legs[0].stop != kLegDepot ? t.legs[0].stop : t.next_stop) % n;
    // The nearest earlier stop it can reach running the other way, and the way to it clear
    // (as far as the first signal): another train standing there would only make a new ring.
    std::vector<PieceRef> refs;
    std::size_t chosen = n;
    for (std::size_t step = 1; step <= n && chosen == n; ++step) {
        const std::size_t s = (target + n - step % n) % n;
        if (route_cost(w, index, back, line->stops[s], &refs) < 0) continue;
        bool clear = true;
        for (std::size_t k = 0; k < refs.size() && k < 400 && clear; ++k) {
            const u32 holder = w.res.blocker(refs[k]);
            clear = holder == kNoId || holder == index;
            if (piece_has_signal(w.map, refs[k])) break;
        }
        if (clear) chosen = s;
    }
    if (chosen == n) return false;
    if (station != nullptr) *station = line->stops[chosen].station;
    if (!exec) return true;
    train_reset_route(w, index);
    t.next_stop = static_cast<u16>(chosen);
    t.depot_target = kNoId;
    t.state = TrainState::Turning;
    t.reason = WaitReason::Turning;
    t.turn_left = static_cast<u32>(needs_run_round(w, t) ? balance::kRunRoundTicks : balance::kReverseTicks);
    t.turned = true; // and it does not turn again before it has got there
    t.deadlocked = false;
    t.fix = 0;
    t.need_since = 0xFFFFFFFFu;
    t.blocked_by = kNoId;
    t.retry_in = 0;
    return true;
}

bool train_may_turn(const World& w, u32 index, PieceRef* against) {
    const Train& t = w.trains.at(index);
    if (t.path.empty()) return false;
    u32 ti = 0;
    i64 toff = 0;
    train_impl::tail_position(t, t.spec.length_mm, ti, toff);
    for (u32 k = ti; k <= t.head_idx; ++k)
        if (piece_one_way_against(w.map, ref_reverse(t.path[k].ref))) {
            if (against != nullptr) *against = t.path[k].ref;
            return false;
        }
    return true;
}

bool train_turn_round(World& w, u32 index) {
    using namespace train_impl;
    Train& t = w.trains.at(index);
    t.turn_asked = false;
    if (t.state == TrainState::Limbo || t.state == TrainState::InDepot || t.state == TrainState::Crashed || t.state == TrainState::Turning) return false;
    if (t.path.empty() || t.emerging || t.vehicles.empty() || t.speed_q != 0 || !train_may_turn(w, index, nullptr)) return false;
    u32 ti = 0;
    i64 toff = 0;
    tail_position(t, t.spec.length_mm, ti, toff);
    const PieceRef back = ref_reverse(t.path[ti].ref);
    train_reset_route(w, index); // (its current stop becomes next_stop again)
    // Where to, the other way: its current stop if track leads there, else the first of the line's
    // stops after it that track leads to. (None: it waits facing the new way, "no route".)
    const Line* line = w.lines.get(t.line);
    if (!w.depots.valid(t.depot_target) && line != nullptr && !line->stops.empty()) {
        const std::size_t n = line->stops.size();
        const std::size_t cur = t.next_stop % n;
        for (std::size_t step = 0; step < n; ++step) {
            const std::size_t s = (cur + step) % n;
            if (route_cost(w, index, back, line->stops[s], nullptr) < 0) continue;
            t.next_stop = static_cast<u16>(s);
            break;
        }
    }
    t.state = TrainState::Turning;
    t.reason = WaitReason::Turning;
    t.turn_left = static_cast<u32>(needs_run_round(w, t) ? balance::kRunRoundTicks : balance::kReverseTicks);
    t.turned = true; // the player's choice: it does not turn back by itself before it has moved on
    t.deadlocked = false;
    t.fix = 0;
    t.need_since = 0xFFFFFFFFu;
    t.blocked_by = kNoId;
    t.retry_in = 0;
    return true;
}

u32 train_nearest_depot(const World& w, u32 index) {
    const Train& t = w.trains.at(index);
    if (t.path.empty()) return kNoId;
    const u32 at = ref_tile(t.path[t.head_idx].ref);
    const i64 x = w.map.tile_x(at);
    const i64 y = w.map.tile_y(at);
    u32 best = kNoId;
    i64 best_d = -1;
    for (u32 i = 0; i < w.depots.slot_count(); ++i) {
        if (!w.depots.alive_at(i) || w.depots.at(i).owner != t.owner) continue;
        const i64 dx = w.map.tile_x(w.depots.at(i).tile) - x;
        const i64 dy = w.map.tile_y(w.depots.at(i).tile) - y;
        const i64 d = dx * dx + dy * dy;
        if (best_d < 0 || d < best_d) {
            best_d = d;
            best = w.depots.id_at(i);
        }
    }
    return best;
}

void train_recall(World& w, u32 index, u32 depot) {
    Train& t = w.trains.at(index);
    train_release_all(w, index);
    t.path.clear();
    t.head_idx = 0;
    t.head_off = 0;
    t.tail_idx = 0;
    t.res_idx = 0;
    t.leg_count = 0;
    t.speed_q = 0;
    t.frac_q = 0;
    t.last_move_q = 0;
    t.state = TrainState::InDepot;
    t.depot = depot;
    t.depot_target = kNoId;
    t.hold = true;
    t.turn_asked = false;
    t.at_stop = false;
    t.claimed = false;
    t.emerging = false;
    t.turned = false;
    t.reason = WaitReason::Stopped;
    t.blocked_by = kNoId;
    t.need_since = 0xFFFFFFFFu;
    t.deadlocked = false;
    t.fix = 0;
    t.last_station = kNoId;
    t.cargo.clear(); // whoever was aboard got off where it stood
    train_refresh_spec(w, t);
}

// Trains that wait for each other in a ring will wait for ever. Find such rings, in the same
// order on every machine, mark their trains and report each ring once.
void trains_check_deadlocks(World& w) {
    const u32 n = w.trains.slot_count();
    const auto waiting = [&](u32 i) {
        if (i >= n || !w.trains.alive_at(i)) return false;
        const Train& t = w.trains.at(i);
        return t.need_since != 0xFFFFFFFFu && w.tick - t.need_since >= balance::kDeadlockAfter && t.speed_q == 0 &&
               t.state != TrainState::InDepot && t.state != TrainState::Limbo && w.trains.valid(t.blocked_by);
    };
    std::vector<u32> ring;
    for (u32 i = 0; i < n; ++i) {
        if (!waiting(i) || w.trains.at(i).deadlocked) continue;
        ring.clear();
        bool closed = false;
        for (u32 cur = i; ring.size() <= n;) {
            ring.push_back(cur);
            const u32 next = pool_index(w.trains.at(cur).blocked_by);
            if (next == i) {
                closed = true;
                break;
            }
            bool seen = !waiting(next);
            for (const u32 r : ring) seen = seen || r == next;
            if (seen) break; // it waits for a train that moves, or for a ring it is not part of
            cur = next;
        }
        if (!closed) continue;
        u32 ids[4] = {kNoId, kNoId, kNoId, kNoId};
        for (std::size_t k = 0; k < ring.size(); ++k) {
            Train& t = w.trains.at(ring[k]);
            t.deadlocked = true;
            t.deadlock_tick = w.tick;
            t.fix = 0;
            t.reason = WaitReason::Deadlocked;
            if (k < 4) ids[k] = w.trains.id_at(ring[k]);
        }
        // The way out: the first of them (lowest id) that can go back with its way clear; else
        // the first of them that a depot can take.
        std::vector<u32> by_id = ring;
        std::sort(by_id.begin(), by_id.end());
        bool marked = false;
        for (const u32 m : by_id) {
            if (train_send_back(w, m, false, nullptr)) {
                w.trains.at(m).fix = 1;
                marked = true;
                break;
            }
        }
        for (std::size_t k = 0; k < by_id.size() && !marked; ++k) {
            if (train_nearest_depot(w, by_id[k]) == kNoId) continue;
            w.trains.at(by_id[k]).fix = 2;
            marked = true;
        }
        world_event(w, EventType::Deadlock, ids[0], ids[1], ids[2], ids[3], static_cast<i64>(ring.size()));
    }
    // On the gentle tiers the game frees a ring itself, 20 s after it was found.
    const TierRules* tier = w.tier_rules();
    if (tier == nullptr || !tier->auto_resolve) return;
    for (u32 i = 0; i < n; ++i) {
        if (!w.trains.alive_at(i)) continue;
        Train& t = w.trains.at(i);
        if (!t.deadlocked || t.fix == 0 || w.tick - t.deadlock_tick < balance::kAutoResolveTicks) continue;
        const u32 id = w.trains.id_at(i);
        u32 station = kNoId;
        if (t.fix == 1 && train_send_back(w, i, true, &station)) {
            world_event(w, EventType::TrainSentBack, id, station, 1);
            continue;
        }
        const u32 depot = train_nearest_depot(w, i);
        if (depot == kNoId) continue;
        const i64 fee = train_value(w, t) * tier->recall_fee_permille / 1000;
        Company& co = w.companies[t.owner < kMaxCompanies ? t.owner : 0];
        if (!co.unlimited && fee > 0) {
            co.money -= fee;
            co.month.vehicles += fee;
            co.total.vehicles += fee;
        }
        train_recall(w, i, depot);
        world_event(w, EventType::TrainRecalled, id, depot, 1, 0, fee);
    }
}

// Crashes (docs/mechanics/20-train-crashes.md): a train running on sight whose head meets another train's
// body (the same piece, or one crossing it on the tile) crashes, and the other with it.
namespace {
bool pieces_meet(PieceRef a, PieceRef b) {
    if (ref_tile(a) != ref_tile(b) || ref_layer(a) != ref_layer(b)) return false;
    if (ref_key(a) == ref_key(b)) return true;
    const Layer l = ref_layer(a);
    return (l == kLayerSurface || l == kLayerGuide) && pieces_conflict(ref_piece(a), ref_piece(b));
}
void crash_one(World& w, u32 index) {
    Train& t = w.trains.at(index);
    t.state = TrainState::Crashed;
    t.reason = WaitReason::Crashed;
    t.speed_q = 0;
    t.on_sight = false;
    t.at_stop = false;
    t.blocked_by = kNoId;
    t.turn_left = balance::kWreckTicks;
    const i64 cost = balance::kCrashClearPerVehicle * static_cast<i64>(t.vehicles.size());
    if (t.owner < kMaxCompanies && !w.companies[t.owner].unlimited) {
        Company& co = w.companies[t.owner];
        co.money -= cost;
        co.month.running += cost;
        co.total.running += cost;
    }
}
} // namespace

void trains_check_crashes(World& w) {
    if (w.crashes == 0) return;
    const auto moving = [&](const Train& t) { return t.state != TrainState::Limbo && t.state != TrainState::InDepot && !t.path.empty(); };
    for (u32 i = 0; i < w.trains.slot_count(); ++i) {
        if (!w.trains.alive_at(i)) continue;
        Train& t = w.trains.at(i);
        if (!t.on_sight || t.state == TrainState::Crashed || !moving(t)) continue;
        const PieceRef head = t.path[t.head_idx].ref;
        for (u32 j = 0; j < w.trains.slot_count(); ++j) {
            if (j == i || !w.trains.alive_at(j)) continue;
            const Train& o = w.trains.at(j);
            if (!moving(o)) continue;
            u32 tail = 0;
            i64 toff = 0;
            train_impl::tail_position(o, o.spec.length_mm, tail, toff);
            bool hit = false;
            for (u32 k = tail; k <= o.head_idx && k < o.path.size() && !hit; ++k) hit = pieces_meet(head, o.path[k].ref);
            if (!hit) continue;
            const bool wreck = o.state == TrainState::Crashed;
            const i64 cost = balance::kCrashClearPerVehicle * static_cast<i64>(t.vehicles.size() + (wreck ? 0 : o.vehicles.size()));
            crash_one(w, i);
            if (!wreck) crash_one(w, j);
            world_event(w, EventType::TrainCrashed, w.trains.id_at(i), w.trains.id_at(j), 0, 0, cost);
            ++w.meta_revision;
            break;
        }
    }
}

void train_release_all(World& w, u32 index) {
    Train& t = w.trains.at(index);
    if (t.state == TrainState::Limbo) return;
    for (u32 k = t.tail_idx; k <= t.res_idx && k < t.path.size(); ++k) w.res.release(t.path[k].ref, index);
}

void train_reset_route(World& w, u32 index) {
    Train& t = w.trains.at(index);
    if (t.state == TrainState::Limbo || t.state == TrainState::InDepot) return;
    if (t.leg_count > 0 && t.legs[0].stop != kLegDepot) t.next_stop = t.legs[0].stop;
    t.leg_count = 0;
    if (t.path.size() > static_cast<std::size_t>(t.res_idx) + 1) t.path.resize(static_cast<std::size_t>(t.res_idx) + 1);
    t.retry_in = 0;
}

void trains_on_track_change(World& w) {
    const Map& m = w.map;
    for (u32 i = 0; i < w.trains.slot_count(); ++i) {
        if (!w.trains.alive_at(i)) continue;
        Train& t = w.trains.at(i);
        if (t.state == TrainState::Limbo || t.state == TrainState::InDepot) continue;
        bool broken = false;
        for (std::size_t k = static_cast<std::size_t>(t.head_idx) + 1; k < t.path.size() && !broken; ++k)
            broken = !rail_allows(piece_rail(m, t.path[k].ref), t.spec.needs); // the track ahead was converted
        for (std::size_t k = static_cast<std::size_t>(t.res_idx) + 1; k < t.path.size() && !broken; ++k) {
            RefList next;
            successors(m, t.path[k - 1].ref, next);
            bool linked = false;
            for (int j = 0; j < next.n; ++j) linked = linked || next.v[j] == t.path[k].ref;
            if (!linked) broken = true;
        }
        const Line* line = w.lines.get(t.line);
        for (u32 k = 0; k < t.leg_count && !broken; ++k) {
            const Leg& l = t.legs[k];
            if (l.stop == kLegDepot) {
                const Depot* d = w.depots.get(t.depot_target);
                broken = d == nullptr || ref_key(t.path[l.run_last].ref) != ref_key(depot_entry_ref(*d)) || m.tile_at(d->tile).depot == 0;
                continue;
            }
            if (line == nullptr || l.stop >= line->stops.size() || !w.stations.valid(line->stops[l.stop].station)) {
                broken = true;
                break;
            }
            const u16 tag = static_cast<u16>(pool_index(line->stops[l.stop].station) + 1);
            for (u32 s = l.run_first; s <= l.run_last && !broken; ++s) {
                const PieceRef r = t.path[s].ref;
                const Tile& tile = m.tile_at(ref_tile(r));
                if (ref_layer(r) != platform_layer(tile) || tile.station != tag || platform_pieces(tile) != piece_bit(ref_piece(r))) broken = true;
            }
        }
        if (broken) {
            train_reset_route(w, i);
        } else if (static_cast<std::size_t>(t.head_idx) + 1 < t.path.size()) {
            // Nearby edits can change how sharp the curves ahead are.
            finish_path_steps(m, t.path, static_cast<std::size_t>(t.head_idx) + 1, static_cast<std::size_t>(t.head_idx) + 1);
            train_update_stops(t);
        }
    }
}

void train_on_placed(World& w, u32 index) {
    Train& t = w.trains.at(index);
    const Map& m = w.map;
    const Line* line = w.lines.get(t.line);
    t.state = TrainState::Idle;
    if (line == nullptr || line->stops.empty()) return;
    t.state = TrainState::Running;
    const PieceRef head = t.path[t.head_idx].ref;
    const u32 head_tile = ref_tile(head);
    const Tile& tile = m.tile_at(head_tile);
    if (ref_layer(head) != platform_layer(tile) || tile.station == 0 || platform_pieces(tile) != piece_bit(ref_piece(head))) return;
    // Standing at a platform of one of the line's stops: begin by dwelling there.
    for (std::size_t k = 0; k < line->stops.size(); ++k) {
        const LineStop& stop = line->stops[k];
        const Station* st = w.stations.get(stop.station);
        if (st == nullptr || tile.station != pool_index(stop.station) + 1) continue;
        std::vector<PlatformRun> runs;
        w.station_runs(*st, runs);
        for (std::size_t ri = 0; ri < runs.size(); ++ri) {
            const PlatformRun& run = runs[ri];
            if (axis_piece(run.axis) != ref_piece(head)) continue;
            const i32 pos = run.axis == kAxisEW ? m.tile_x(head_tile) - m.tile_x(run.first_tile)
                                                : m.tile_y(head_tile) - m.tile_y(run.first_tile);
            const bool same_row = run.axis == kAxisEW ? m.tile_y(head_tile) == m.tile_y(run.first_tile)
                                                      : m.tile_x(head_tile) == m.tile_x(run.first_tile);
            if (!same_row || pos < 0 || pos >= run.tiles) continue;
            if (stop.platform != 0 && static_cast<std::size_t>(stop.platform - 1) != ri) continue;
            // Extend the path to the end of the platform so the next leg starts there.
            const i32 remaining = ref_dir(head) == 0 ? run.tiles - 1 - pos : pos;
            const Edge e = ref_exit_edge(head);
            i32 x = m.tile_x(head_tile);
            i32 y = m.tile_y(head_tile);
            const std::size_t old_size = t.path.size();
            for (i32 n = 0; n < remaining; ++n) {
                x += kEdgeDx[e];
                y += kEdgeDy[e];
                PathStep s;
                s.ref = make_ref(m.tile_index(x, y), ref_layer(head), ref_piece(head), ref_dir(head));
                t.path.push_back(s);
            }
            finish_path_steps(m, t.path, old_size, static_cast<std::size_t>(t.head_idx) + 1);
            t.state = TrainState::Dwelling;
            t.dwell_left = stop.dwell_ticks;
            t.last_station = stop.station;
            t.next_stop = static_cast<u16>((k + 1) % line->stops.size());
            t.at_stop = true;
            t.on_sight = false;
            t.auto_dwell = stop.dwell_ticks == 0;
            t.stood = 0;
            return;
        }
    }
}

void train_step(World& w, u32 index) {
    using namespace train_impl;
    Train& t = w.trains.at(index);
    t.last_move_q = 0;
    if (t.state == TrainState::Limbo) return;
    if (t.state == TrainState::InDepot) {
        depot_step(w, index);
        return;
    }
    if (t.state == TrainState::Crashed) { // a wreck: it holds its track until it is cleared
        if (t.turn_left > 0) --t.turn_left;
        if (t.turn_left == 0) {
            const u32 gone = w.trains.id_at(index);
            train_release_all(w, index);
            w.trains.destroy(gone);
            ++w.meta_revision;
            world_event(w, EventType::WreckCleared, gone, 0);
        }
        return;
    }
    if (t.state == TrainState::Turning) {
        if (t.at_stop) { // people board while the engine runs round
            ++t.stood;
            if (t.stood % static_cast<u32>(balance::kLoadStep) == 0) train_exchange(w, index);
        }
        if (t.turn_left > 0) --t.turn_left;
        if (t.turn_left == 0) finish_turn(w, index);
        return;
    }
    // The player asked it to turn round (TurnTrain): it has braked to a stand, and changes ends now.
    if (t.turn_asked && t.speed_q == 0) {
        if (train_turn_round(w, index)) return;
    }
    const Line* line = w.lines.get(t.line);
    // Somewhere to go: the stops of its line, or the depot it is sent to.
    const bool has_line = (line != nullptr && !line->stops.empty()) || w.depots.valid(t.depot_target);
    const u32 id = w.trains.id_at(index);
    const bool blocks = w.signalling != 0;

    // Keep two legs planned: the one being run and the one after it. (With station blocks
    // a train plans when it is ready to leave: see depart().)
    if (!blocks && has_line && t.leg_count < 2 && !t.turn_asked) {
        if (t.retry_in > 0) --t.retry_in;
        else if (!train_plan_leg(w, index)) t.retry_in = kRouteRetryTicks;
    }

    if (t.state == TrainState::Dwelling) {
        ++t.stood;
        if (t.at_stop && t.stood % static_cast<u32>(balance::kLoadStep) == 0) train_exchange(w, index);
        if (blocks && has_line && t.at_stop && t.stood == 1 && t.leg_count == 0) {
            // Just arrived. If its next stop lies behind it, it changes ends now, while the
            // passengers board, and not after the whistle.
            i64 forward = -1;
            const bool planned = train_plan_leg(w, index, &forward);
            if (try_turn(w, index, planned ? forward : -1)) return;
            train_reset_route(w, index); // the way out is planned afresh when it is ready to leave
        }
        if (t.auto_dwell) {
            // No booked time: it leaves when loading is done, and never stands longer than the limit.
            t.reason = WaitReason::Loading;
            if (t.stood < static_cast<u32>(balance::kDwellMax) && (t.stood < static_cast<u32>(balance::kDwellMin) || t.loaded_last_step)) return;
            t.auto_dwell = false;
            t.dwell_left = kWhistleLeadTicks + 1;
        }
        if (t.dwell_left > 0) {
            --t.dwell_left;
            t.reason = WaitReason::Loading;
            if (t.dwell_left == kWhistleLeadTicks) world_event(w, EventType::TrainWhistle, id, 0);
            return;
        }
        if (!has_line) {
            t.state = TrainState::Idle;
        } else if (!depart(w, index)) {
            return; // waits at the platform until there is somewhere to go and the way is clear
        } else {
            world_event(w, EventType::TrainDeparted, id, t.last_station);
            t.state = TrainState::Starting;
            t.at_stop = false;
            t.stood = 0;
            t.turned = false;
            t.reason = WaitReason::None;
        }
    } else if (blocks && has_line && t.leg_count == 0 && t.speed_q == 0) {
        // Standing out on the line with nowhere planned (its way was cut, or it was put there).
        if (!depart(w, index)) return;
        t.turned = false;
    } else if (blocks && has_line && t.leg_count == 0 && !t.turn_asked) {
        // Moving, and its plans have changed (another line, a depot): on from the end of what it holds.
        if (t.retry_in > 0) --t.retry_in;
        else if (!train_plan_leg(w, index)) t.retry_in = kBlockRetryTicks;
    }

    const TrainSpec& sp = t.spec;
    const i64 length = sp.length_mm;
    const i64 brake = max_of<i64>(1, (static_cast<i64>(sp.brake_mm_s2) * kBrakeCurvePercent) / 100);

    // Path signals: a running train asks for the next stretch before its brakes would have to
    // come on for the end of what it holds. Refused, it keeps what it has and stops at that end.
    Grant refused;
    if (blocks && t.leg_count > 0) {
        i64 top = sp.max_speed_mm_s;
        if (line != nullptr && line->speed_limit_mm_s > 0) top = min_of<i64>(top, line->speed_limit_mm_s);
        const i64 need = top * top / (2 * brake) + top * balance::kLeadTicks / kTicksPerSecond;
        for (int step = 0; step < balance::kExtendSteps && t.leg_count > 0 && t.res_idx < t.legs[0].run_last; ++step) {
            i64 held = static_cast<i64>(t.path[t.head_idx].len) - t.head_off;
            for (u32 k = t.head_idx + 1; k <= t.res_idx; ++k) held += t.path[k].len;
            if (held >= need) break;
            Grant g = extend_authority(w, index);
            if (!g.ok) {
                if (t.retry_in > 0) {
                    --t.retry_in;
                } else { // look for another way at once, and then every second
                    t.retry_in = kBlockRetryTicks;
                    replan_ahead(w, index);
                    if (t.leg_count == 0) break; // no way at all from here: it stops and thinks again
                    g = extend_authority(w, index);
                }
            }
            if (!g.ok) {
                refused = g;
                break;
            }
            t.retry_in = 0;
            note_granted(t);
        }
    }
    const i64 v_now = mm_s_from_speed_q(t.speed_q);
    const i64 brake_dist = (v_now * v_now) / (2 * brake);
    const i64 tick_move = (t.speed_q >> 16) + 2;
    const i64 horizon = brake_dist + 2 * tick_move + kReserveMarginMm;
    const bool has_leg = t.leg_count > 0;
    const std::size_t path_size = t.path.size();

    i64 cap = sp.max_speed_mm_s;
    if (line != nullptr && line->speed_limit_mm_s > 0) cap = min_of<i64>(cap, line->speed_limit_mm_s);
    if (t.emerging) cap = min_of<i64>(cap, balance::kDepotSpeedMmS);
    // A fault: it stands, then limps.
    maybe_break_down(w, index);
    const bool broken = t.breakdown_stop > 0;
    if (t.breakdown_stop > 0) {
        --t.breakdown_stop;
        cap = 0;
    } else if (t.breakdown_slow > 0) {
        --t.breakdown_slow;
        cap = max_of<i64>(1, cap / 2);
    }
    i64 vmax2 = cap * cap;

    // Curves the train is standing on.
    {
        i64 behind = t.head_off;
        for (u32 k = t.head_idx;; --k) {
            if (t.path[k].kink != 0 && behind <= length) {
                const i64 v = kink_speed_limit_mm_s(t.path[k].kink);
                vmax2 = min_of(vmax2, v * v);
            }
            if (t.path[k].radius_m != 0 && behind <= length) { // a big curve
                const i64 v = curve_speed_limit_mm_s(t.path[k].radius_m * 1000);
                vmax2 = min_of(vmax2, v * v);
            }
            if (behind <= length) { // the track's own limit
                const i64 v = rail_speed_mm_s(piece_rail(w.map, t.path[k].ref));
                vmax2 = min_of(vmax2, v * v);
            }
            if (k == 0 || behind > length) break;
            behind += t.path[k - 1].len;
        }
    }

    // Curves and the stop ahead, within braking distance.
    i64 d_stop = -1;
    if (has_leg) {
        const Leg& leg = t.legs[0];
        if (leg.stop_idx < t.head_idx) d_stop = 0;
        else if (leg.stop_idx == t.head_idx) d_stop = max_of<i64>(0, static_cast<i64>(leg.stop_off) - t.head_off);
    }
    {
        i64 d = static_cast<i64>(t.path[t.head_idx].len) - t.head_off;
        for (std::size_t k = static_cast<std::size_t>(t.head_idx) + 1; k < path_size && d <= horizon; ++k) {
            if (t.path[k].kink != 0) {
                const i64 v = kink_speed_limit_mm_s(t.path[k].kink);
                vmax2 = min_of(vmax2, v * v + 2 * brake * d);
            }
            if (t.path[k].radius_m != 0) {
                const i64 v = curve_speed_limit_mm_s(t.path[k].radius_m * 1000);
                vmax2 = min_of(vmax2, v * v + 2 * brake * d);
            }
            {
                const i64 v = rail_speed_mm_s(piece_rail(w.map, t.path[k].ref));
                vmax2 = min_of(vmax2, v * v + 2 * brake * d);
            }
            if (has_leg && d_stop < 0 && k == t.legs[0].stop_idx) d_stop = d + t.legs[0].stop_off;
            d += t.path[k].len;
        }
    }

    // Reserve the track ahead, as far as the train needs to be able to stop.
    i64 frontier = static_cast<i64>(t.path[t.head_idx].len) - t.head_off;
    for (u32 k = t.head_idx + 1; k <= t.res_idx; ++k) frontier += t.path[k].len;
    i64 want = has_leg ? horizon + kHeadGapMm : brake_dist + 2 * tick_move + kHeadGapMm;
    if (d_stop >= 0) want = min_of(want, d_stop);
    bool blocked = false;
    while (!blocks && frontier < want && static_cast<std::size_t>(t.res_idx) + 1 < path_size) {
        if (!w.res.try_reserve(t.path[t.res_idx + 1].ref, index)) {
            blocked = true;
            break;
        }
        ++t.res_idx;
        frontier += t.path[t.res_idx].len;
    }
    i64 d_limit = blocked ? max_of<i64>(0, frontier - kHeadGapMm) : frontier;
    // Held at a signal, it stands a little before it.
    const bool short_of_way = blocks && has_leg && t.res_idx < t.legs[0].run_last;
    if (short_of_way && piece_has_signal(w.map, t.path[t.res_idx].ref)) d_limit = max_of<i64>(0, frontier - balance::kSignalMarginMm);
    if (d_stop >= 0) d_limit = min_of(d_limit, d_stop);
    vmax2 = min_of(vmax2, 2 * brake * d_limit);
    if (!has_leg) vmax2 = 0; // nowhere to go: come to a stand
    const i64 v_allowed_q = speed_q_from_mm_s(isqrt64(vmax2));

    // Forces. Units: millinewtons, kilograms, mm/s.
    u32 tail_idx = 0;
    i64 tail_off = 0;
    tail_position(t, length, tail_idx, tail_off);
    const i64 z_head = path_height_mm(w.map, t.path[t.head_idx], t.head_off);
    const i64 z_tail = path_height_mm(w.map, t.path[tail_idx], static_cast<i32>(tail_off));
    i64 force = 0;
    if (sp.power_w > 0) {
        const i64 effort = sp.tractive_n * 1000;
        force = v_now > 0 ? min_of(effort, (sp.power_w * 1000000) / v_now) : effort;
    }
    const i64 resist = sp.mass_kg * kRollingMnPerKg + (v_now * v_now) / kDragDivisor;
    const i64 grade = (sp.mass_kg * kGradeMnPerKg * (z_head - z_tail)) / max_of<i64>(length, 1);
    const i64 accel = (force - resist - grade) / sp.mass_kg; // mm/s^2
    i64 vq = t.speed_q + (accel * 65536) / (kTicksPerSecond * kTicksPerSecond);
    if (vq < 0) vq = 0;
    bool braking = false;
    if (vq > v_allowed_q) {
        const i64 full_brake_q = (static_cast<i64>(sp.brake_mm_s2) * 65536) / (kTicksPerSecond * kTicksPerSecond);
        vq = min_of(vq, max_of(v_allowed_q, t.speed_q - full_brake_q));
        braking = vq < t.speed_q;
    }

    // Move.
    const u32 old_frac = t.frac_q;
    const i64 pos_q = static_cast<i64>(t.frac_q) + vq;
    i64 move = pos_q >> 16;
    u32 frac = static_cast<u32>(pos_q & 0xFFFF);
    if (move >= d_limit) {
        move = d_limit;
        frac = 0;
        vq = 0;
    }
    const bool into_depot = has_leg && d_stop >= 0 && move >= d_stop && t.legs[0].stop == kLegDepot;
    const bool arrived = !into_depot && has_leg && d_stop >= 0 && move >= d_stop && line != nullptr && t.legs[0].stop < line->stops.size();
    const i32 old_speed = t.speed_q;
    t.speed_q = static_cast<i32>(vq);
    t.frac_q = frac;
    t.head_off += static_cast<i32>(move);
    while (t.head_off > t.path[t.head_idx].len && t.head_idx < t.res_idx) {
        t.head_off -= t.path[t.head_idx].len;
        ++t.head_idx;
    }
    t.odometer_mm += move;
    t.last_move_q = static_cast<i32>((move << 16) + static_cast<i64>(frac) - static_cast<i64>(old_frac));

    // Let go of the track behind the tail.
    tail_position(t, length, tail_idx, tail_off);
    u32 keep = tail_idx;
    if (tail_off < kReleaseSlackMm && keep > 0) --keep;
    while (t.tail_idx < keep) {
        w.res.release(t.path[t.tail_idx].ref, index);
        ++t.tail_idx;
    }
    if (t.emerging) { // out of the depot once the whole train has passed its door
        i64 out = t.head_off;
        for (u32 k = 0; k < t.head_idx; ++k) out += t.path[k].len;
        if (out >= length) t.emerging = false;
    }
    trim_history(t);

    if (into_depot) {
        // In it goes, and it is off the map.
        train_release_all(w, index);
        t.path.clear();
        t.head_idx = t.head_off = 0;
        t.tail_idx = t.res_idx = 0;
        t.leg_count = 0;
        t.speed_q = 0;
        t.frac_q = 0;
        t.depot = t.depot_target;
        t.depot_target = kNoId;
        t.state = TrainState::InDepot;
        t.hold = true;
        t.turn_asked = false;
        t.at_stop = false;
        t.claimed = false;
        t.emerging = false;
        t.reason = WaitReason::Stopped;
        t.blocked_by = kNoId;
        t.need_since = 0xFFFFFFFFu;
        t.last_station = kNoId;
        world_event(w, EventType::TrainEnteredDepot, id, t.depot);
        return;
    }
    if (arrived) {
        const Leg leg = t.legs[0];
        const LineStop& stop = line->stops[leg.stop];
        t.speed_q = 0;
        t.frac_q = 0;
        t.last_station = stop.station;
        t.dwell_left = stop.dwell_ticks;
        t.state = TrainState::Dwelling;
        t.legs[0] = t.legs[1];
        --t.leg_count;
        t.at_stop = true;
        t.on_sight = false;
        t.auto_dwell = stop.dwell_ticks == 0;
        t.stood = 0;
        t.turned = false;
        t.claimed = false;
        t.reason = WaitReason::Loading;
        t.blocked_by = kNoId;
        world_event(w, EventType::TrainArrived, id, stop.station);
        train_called_at(w, index, stop.station);
        return;
    }
    t.reason = t.turn_asked ? WaitReason::Turning : WaitReason::None; // (TurnTrain: braking to change ends)
    t.blocked_by = kNoId;
    if (!refused.ok) note_refusal(w, t, refused);
    if (broken && t.speed_q == 0) {
        t.state = TrainState::Blocked;
        t.reason = WaitReason::BrokenDown;
    } else if (t.speed_q == 0 && move == 0) {
        if (!has_leg && t.turn_asked) {
            t.state = TrainState::Blocked; // it changes ends on the next tick
        } else if (!has_leg) {
            t.state = has_line ? TrainState::NoRoute : TrainState::Idle;
            t.reason = has_line ? WaitReason::NoRoute : WaitReason::NoLine;
        } else if (short_of_way) {
            t.state = TrainState::Blocked; // at the end of its authority: the reason is the refusal's
        } else if (blocked) {
            t.state = TrainState::Blocked;
            t.reason = WaitReason::TrackOccupied;
            const u32 holder = w.res.blocker(t.path[t.res_idx + 1].ref);
            if (holder != kNoId && holder != index) t.blocked_by = w.trains.id_at(holder);
        } else {
            t.state = TrainState::Starting;
        }
    } else if (braking) {
        t.state = TrainState::Braking;
    } else if (t.speed_q >= old_speed && mm_s_from_speed_q(t.speed_q) < kStartingBelowMmS) {
        t.state = TrainState::Starting;
    } else {
        t.state = TrainState::Running;
    }
}

} // namespace wb
