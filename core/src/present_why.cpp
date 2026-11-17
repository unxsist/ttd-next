// "Why?" sentences (wb/why.h). Words only: nothing here is read by the simulation.
#include "wb/present/why.h"

#include "wb/text.h"

namespace wb {

namespace why_impl {

std::string num(i64 v) {
    std::string s;
    append_int(s, v);
    return s;
}

const StationView* station_of(const Snapshot& s, u32 id) {
    if (s.map == nullptr) return nullptr;
    for (const StationView& v : s.map->stations)
        if (v.id == id) return &v;
    return nullptr;
}

std::string station_name(const Snapshot& s, u32 id) {
    const StationView* v = station_of(s, id);
    return v != nullptr ? v->name : std::string("the station");
}

std::string depot_name(const Snapshot& s, u32 id) {
    if (s.map != nullptr)
        for (const DepotView& d : s.map->depots)
            if (d.id == id) return d.name;
    return "the depot";
}

const present::TrainView* train_of(const Snapshot& s, u32 id) {
    for (const present::TrainView& t : s.trains)
        if (t.id == id) return &t;
    return nullptr;
}

std::string cargo_word(const Snapshot& s, const present::TrainView& t) {
    // what it carries, for "n passengers aboard"
    if (s.map == nullptr || s.map->content == nullptr) return "units";
    const Content& c = *s.map->content;
    for (const u16 v : t.vehicles) {
        if (v >= c.vehicles.size() || c.vehicles[v].cargo < 0) continue;
        const CargoType& ct = c.cargo[static_cast<std::size_t>(c.vehicles[v].cargo)];
        if (ct.id == "passengers") return "passengers";
        if (ct.id == "mail") return "bags of mail";
        std::string n = ct.name;
        for (char& ch : n) ch = (ch >= 'A' && ch <= 'Z') ? static_cast<char>(ch - 'A' + 'a') : ch;
        return "t of " + n;
    }
    return "units";
}

u32 aboard(const present::TrainView& t) {
    u32 n = 0;
    for (const u32 v : t.load) n += v;
    return n;
}

} // namespace why_impl

std::string money_text(i64 amount) {
    std::string digits = why_impl::num(amount < 0 ? -amount : amount);
    std::string out;
    for (std::size_t i = 0; i < digits.size(); ++i) {
        if (i > 0 && (digits.size() - i) % 3 == 0) out += ',';
        out += digits[i];
    }
    return (amount < 0 ? "-\xC2\xA4" : "\xC2\xA4") + out;
}

std::string date_text(i32 year, i32 month, i32 day) {
    static const char* const kMonths[12] = {"January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"};
    return why_impl::num(day) + " " + kMonths[(month >= 1 && month <= 12) ? month - 1 : 0] + " " + why_impl::num(year);
}

std::string train_name(const Snapshot& s, u32 train_id) {
    using namespace why_impl;
    const present::TrainView* t = train_of(s, train_id);
    if (t == nullptr) return "a train";
    std::string line_name;
    if (s.map != nullptr)
        for (const LineView& l : s.map->lines)
            if (l.id == t->line) line_name = l.name;
    if (line_name.empty()) return "train " + num(pool_index(train_id) + 1);
    u32 count = 0;
    u32 mine = 0;
    for (const present::TrainView& o : s.trains) {
        if (o.line != t->line) continue;
        ++count;
        if (o.id == train_id) mine = count;
    }
    if (count <= 1) return "the " + line_name + " train";
    return line_name + " train " + num(mine);
}

std::string why_industry(const Snapshot& s, u32 industry_id) {
    using namespace why_impl;
    const IndustryStatus* st = nullptr;
    for (const IndustryStatus& v : s.industries)
        if (v.id == industry_id) st = &v;
    const IndustryView* iv = nullptr;
    if (s.map != nullptr)
        for (const IndustryView& v : s.map->industries)
            if (v.id == industry_id) iv = &v;
    if (st == nullptr || iv == nullptr || s.map->content == nullptr) return "This industry has gone.";
    const Content& c = *s.map->content;
    const IndustryType& it = c.industries[iv->type];
    const std::string name = iv->name;
    const bool has_cargo = st->why_cargo >= 0 && static_cast<std::size_t>(st->why_cargo) < c.cargo.size();
    std::string cargo = has_cargo ? c.cargo[static_cast<std::size_t>(st->why_cargo)].name : std::string("output");
    for (char& ch : cargo) ch = static_cast<char>(ch >= 'A' && ch <= 'Z' ? ch - 'A' + 'a' : ch);
    const std::string unit = has_cargo ? c.cargo[static_cast<std::size_t>(st->why_cargo)].unit : std::string();
    const std::string per = unit == "tonne" ? " t" : (unit == "kilolitre" ? " kl" : (unit.empty() ? "" : " " + unit + "s"));
    const IndustryStatus::PerCargo* pc = has_cargo && static_cast<std::size_t>(st->why_cargo) < st->cargo.size() ? &st->cargo[static_cast<std::size_t>(st->why_cargo)] : nullptr;
    const i32 share = pc != nullptr && pc->share3 >= 0 ? pc->share3 / 10 : 0;
    const i32 made = pc != nullptr ? pc->made_month : 0;
    switch (static_cast<IndustryWhy>(st->why)) {
    case kWhyIndUnserved: return "Nobody carries " + name + "'s " + cargo + ". It makes " + num(made) + per + " a month.";
    case kWhyIndRising: return name + " is expanding: " + num(share) + " % of its " + cargo + " was carried over the last three months.";
    case kWhyIndFallingDropped:
        return name + " is cutting back: only " + num(share) + " % of its " + cargo + " has been carried lately. Above 60 % it grows again.";
    case kWhyIndFallingUnserved: return name + " is running down for want of customers: only " + num(share) + " % of its " + cargo + " is carried.";
    case kWhyIndClosing: {
        if (st->state == kIndustryClosed) return name + " has closed. Its yard stands empty until it is cleared.";
        const i32 left = static_cast<i32>(st->closes_month) - static_cast<i32>(s.economy_month);
        return name + " will close in " + num(max_of(0, left)) + (left == 1 ? " month" : " months") + " unless its " + cargo +
               " is carried again for three months running.";
    }
    case kWhyIndIdleWorks: return name + " stands idle: nobody brings it " + cargo + ".";
    case kWhyIndWaitingForInput: return name + " has some of what it needs, but no " + cargo + ": bring " + cargo + " as well and it starts work.";
    case kWhyIndAtCapacity: return name + " is working flat out; " + cargo + " is piling up in its yard. Another " + it.name + " would take more.";
    case kWhyIndConsumer: return name + " takes all the " + cargo + " it is brought.";
    default: break;
    }
    if (it.kind == IndustryKind::Primary) return num(share) + " % of " + name + "'s " + cargo + " is carried. Above 60 % it will grow.";
    return name + " is working.";
}

std::string why_train(const Snapshot& s, const present::TrainView& t) {
    using namespace why_impl;
    const std::string other = t.blocked_by != kNoId ? train_name(s, t.blocked_by) : std::string("another train");
    const std::string next = t.next_station != kNoId ? station_name(s, t.next_station) : std::string();
    const std::string here = t.station != kNoId ? station_name(s, t.station) : std::string();
    const auto state = static_cast<TrainState>(t.state);
    const auto reason = static_cast<WaitReason>(t.reason);
    if (state == TrainState::InDepot) {
        const std::string depot = depot_name(s, t.depot);
        switch (reason) {
        case WaitReason::Stopped:
            return "Stopped in " + depot + ". Give it a line to send it out again, or sell it for " + money_text(t.value) + ".";
        case WaitReason::NoLine: return "Waiting in " + depot + ": its line needs two stations before it can set off.";
        case WaitReason::NoRoute: return "Waiting in " + depot + ": no track leads from here to its line's stations.";
        case WaitReason::NeedsWires:
            return "Waiting in " + depot + ": it is an electric train, and the track to its line's stations has no wires. Wire the line with the upgrade tool, or give it a steam or diesel engine.";
        case WaitReason::NoPlatform: return "Waiting in " + depot + " for a free platform at " + (next.empty() ? std::string("its first station") : next) + ".";
        default: return "Waiting in " + depot + " until " + other + " has cleared the way out.";
        }
    }
    switch (reason) {
    case WaitReason::Loading: {
        const u32 n = aboard(t);
        return "Loading at " + here + ": " + num(n) + " " + cargo_word(s, t) + " aboard.";
    }
    case WaitReason::TrackOccupied:
        return (here.empty() || state != TrainState::Dwelling ? std::string("Waiting at a signal") : "Waiting at " + here) + " for " + other +
               " to clear the track ahead.";
    case WaitReason::NoRoute:
        return next.empty() ? std::string("No track leads to where this train is going.")
                            : "No track leads from here to " + next + ". Lay track to join them, or check that a signal does not point the wrong way.";
    case WaitReason::NoLine: return "This train has no line to run. Give it a line with two or more stations.";
    case WaitReason::Turning: return "Changing ends" + (here.empty() ? std::string() : " at " + here) + ", to head back the way it came.";
    case WaitReason::NoPower: return "This train has no engine, so it cannot move.";
    case WaitReason::NoPlatform: return "Waiting for a free platform at " + (next.empty() ? std::string("the next station") : next) + ": every one there has a train.";
    case WaitReason::HeadOn: return "Holding here to let " + other + " come through the single track ahead. Trains can only pass where there are two tracks.";
    case WaitReason::Deadlocked: {
        std::string way = t.fix == 1 ? std::string(" Sending this train back would free them.")
                                     : (t.fix == 2 ? std::string(" Only taking a train off the line will free them: recall this one to its depot.")
                                                   : std::string(" Send one of them back or recall it to its depot, or add a passing loop or a platform."));
        return "Stuck: this train and " + other + " are each waiting for the other to move." + way;
    }
    case WaitReason::Stopped: return "Stopped.";
    case WaitReason::Crashed: return "Crashed: no signal kept it apart from the other train. The wreck blocks the line until it is cleared; signals between stations prevent this.";
    case WaitReason::BrokenDown:
        return "Broken down. It will limp on at half speed in a moment" +
               (t.age_years >= t.life_years ? ": at " + num(t.age_years) + " years it is past its working life of " + num(t.life_years) + ", and old trains fail more often." : std::string("."));
    default: break;
    }
    if (t.depot_target != kNoId) return "On its way to " + depot_name(s, t.depot_target) + ".";
    if (!next.empty()) return "On its way to " + next + ".";
    return "Running.";
}

std::string road_vehicle_name(const Snapshot& s, u32 id) {
    using namespace why_impl;
    const present::RoadVehicleView* v = nullptr;
    for (const present::RoadVehicleView& r : s.road_vehicles)
        if (r.id == id) v = &r;
    if (v == nullptr) return "a road vehicle";
    const bool bus = s.map->content != nullptr && v->type < s.map->content->vehicles.size() && s.map->content->vehicles[v->type].cargo == s.map->content->passengers;
    const std::string kind = bus ? "bus" : "lorry";
    u32 nth = 0, count = 0;
    for (const present::RoadVehicleView& r : s.road_vehicles) {
        if (r.line != v->line || v->line == kNoId) continue;
        ++count;
        if (r.id <= id) ++nth;
    }
    for (const LineView& l : s.map->lines)
        if (l.id == v->line && v->line != kNoId) return "the " + l.name + " " + kind + (count > 1 ? " " + num(nth) : std::string());
    return kind + " " + num(pool_index(id) + 1);
}

std::string why_road_vehicle(const Snapshot& s, const present::RoadVehicleView& v) {
    using namespace why_impl;
    const std::string next = v.next_station != kNoId ? station_name(s, v.next_station) : std::string();
    const std::string here = v.station != kNoId ? station_name(s, v.station) : std::string();
    switch (static_cast<RoadState>(v.state)) {
    case RoadState::InDepot:
        if (v.depot_target == kNoId && v.reason == static_cast<u8>(WaitReason::NoLine)) return "Waiting in " + depot_name(s, v.depot) + ": its line needs two stops before it can set off.";
        if (v.reason == static_cast<u8>(WaitReason::TrackOccupied)) return "Waiting in " + depot_name(s, v.depot) + " for the road outside the door to clear.";
        if (v.reason == static_cast<u8>(WaitReason::NoRoute)) return "Waiting in " + depot_name(s, v.depot) + ": no road leads from here to its line's stops.";
        return "Stopped in " + depot_name(s, v.depot) + ". Give it a line to send it out again, or sell it for " + money_text(v.value) + ".";
    case RoadState::Loading: return "Loading at " + here + ": " + num(v.load) + " of " + num(v.capacity) + " aboard.";
    case RoadState::Queued:
        return next.empty() ? std::string("Waiting for the road ahead to clear.")
                            : "Waiting behind another vehicle on its way to " + next + ": at a junction, or for a free place at the stop.";
    case RoadState::Crossing: return "Waiting at the level crossing for a train to pass.";
    case RoadState::BrokenDown:
        return "Broken down at the roadside. It will limp on at half speed in a moment" +
               (v.age_years >= v.life_years ? ": at " + num(v.age_years) + " years it is past its working life of " + num(v.life_years) + ", and old vehicles fail more often." : std::string("."));
    case RoadState::NoRoute:
        return next.empty() ? std::string("No road leads to where it is going.")
                            : "No road leads from here to " + next + " (or the stop there does not take what it carries). Build a road to join them.";
    case RoadState::Idle: return "This vehicle has no line to run. Give it a line with two or more stops.";
    default: break;
    }
    if (v.depot_target != kNoId) return "On its way to " + depot_name(s, v.depot_target) + ".";
    if (!next.empty()) return "On its way to " + next + ".";
    return "Driving.";
}

std::string why_problem(Err code, i32 n1, i32 n2) {
    using namespace why_impl;
    switch (code) {
    case Err::Ok: return "This can be built.";
    case Err::OutOfMap: return "That is off the edge of the map.";
    case Err::NeedsFlatLand: return n1 > 0 ? "The ground here rises " + num(n1) + " m; it needs to be within 3 m of level." : std::string("This needs level ground.");
    case Err::SlopeNotAllowed: return "Track cannot lie on ground this steep or this uneven.";
    case Err::HeightLimit: return "The land cannot go any higher or lower here.";
    case Err::ObjectInTheWay:
        if (n1 == 1) return "Something is built here, where the elevated station's roof and piers stand: it is 32 m wide and needs two tiles each side of the platform clear of buildings.";
        if (n1 == 2) return "A building " + num(n2) + " m tall stands here. A guideway passes over houses, terraces and low blocks up to 12 m, never over towers: go round it.";
        return "Something is built here: a house, a farm or a works. Go round it.";
    case Err::TrackInTheWay: return "Track or a building of the railway is already here.";
    case Err::WaterInTheWay: return "This is water. Only a straight bridge can cross it: cross it square, on a straight stretch of track.";
    case Err::StationInTheWay: return "A station or a depot is here. Take it away first, or build round it.";
    case Err::TrainInTheWay: return "A train holds this track: it stands on it or has reserved it for the way ahead (also while the game is paused). Wait until it has passed, or build beside it.";
    case Err::AlreadyBuilt: return "This is already built.";
    case Err::NothingThere: return "There is nothing here to take away.";
    case Err::NotOwner: return "This belongs to another company.";
    case Err::NoClearance:
        if (n2 == 1) // a guideway's beam (plan_guide_piece)
            return "The guideway's beam is too low here: it must clear a building by 3 m, a road or track by 6 m, and wired track by 7.35 m (its overhead wires)" +
                   (n1 > 0 ? std::string(" (there is ") + num(n1) + " m)." : std::string(".")) + " Start it higher, or go round.";
        if (n2 == 2) // a lineside pylon over wired track
            return "A pylon beside wired track needs the guideway at least 9.7 m up, so that its bracket clears the overhead wires. Start it higher, or put the pylon elsewhere.";
        if (n2 == 3) // wiring track under a guideway
            return "The overhead wires would not fit under the guideway here: its beam is " + num(n1) + " m above the track, and the wires and their masts need 7.35 m. Raise the guideway, or leave this track unwired.";
        if (n2 == 6) // a deck over a road (docs/mechanics/19 4.1)
            return "The road below needs 6 m of headroom; the bridge here gives " + num(max_of<i32>(n1, 0)) + " m. Lead the line higher here, or cross the road square on the level.";
        return n1 > 0 ? "There is only " + num(n1) + " m of room here; a train needs 7 m to pass under a bridge." : std::string("There is not enough room above for a train to pass under.");
    case Err::NoCover:
        if (n2 == 7) // under a road, a building, water or track
            return "A tunnel under a road, a building, track or water needs 7 m of ground above it" +
                   (n1 > 0 ? ", and there is only " + num(n1) + " m here." : std::string(" here.")) + " Lead the line lower, or go round.";
        return "A tunnel needs at least 3 m of ground above it" + (n1 > 0 ? ", and there is only " + num(n1) + " m here." : std::string(" here.")) +
               " Lead the line lower, or let it run in a cutting.";
    case Err::NotAligned: return "This must line up with the tiles of the map.";
    case Err::NotStraight: return "This must be built in a straight line.";
    case Err::NotEnoughMoney:
        return "This costs " + money_text(n1) + " and you have " + money_text(n2) + ".";
    case Err::TrackTooShort: return "The track here is shorter than the train.";
    case Err::TrainNotReady: return "The train must stand in a depot for that.";
    case Err::TooMany: return "That is too much in one go.";
    case Err::GroundTooLow:
        return "The ground here is " + num(n1) + " m below the track, and an embankment can be at most 6 m high. A bridge would carry it, or lead the track lower.";
    case Err::GroundTooHigh:
        return "The ground here is " + num(n1) + " m above the track, and a cutting can be at most 6 m deep. A tunnel would take it, or lead the track higher.";
    case Err::GroundUneven: return "Neither an embankment, a cutting, a bridge nor a tunnel fits here.";
    case Err::NeedsLevelTrack:
        if (n2 > 0) // a station up on a guideway (n1 its level here, -1 climbing; n2 the platform's)
            return (n1 < 0 ? std::string("The guideway climbs here") : "The guideway runs at " + num(n1) + " m here") + ", and the station's platform would be at " + num(n2) +
                   " m. A station needs the guideway level along the whole platform: build it where the guideway is level, or lay that stretch level first.";
        return "Turnouts, platforms, depots and bridges need level track; this track climbs here.";
    case Err::FormationDiffers:
        return "The track already here is at " + num(n1) + " m and this would be at " + num(n2) +
               " m. Rails must meet at the same height: join it where the line can reach its level, or cross it on a bridge or in a tunnel.";
    case Err::BridgeTooHigh: return "A bridge here would stand " + num(n1) + " m tall, and the tallest kind stands " + num(n2) + " m. Lead the track lower.";
    case Err::BridgeNeedsStraight:
        return "Track must run straight on for " + num(n1) + (n1 == 1 ? " tile" : " tiles") + " beyond the end of a bridge, where the bridge rests on the bank.";
    case Err::BankInWater: return "An embankment must stand at least 1 m above the water; the water here is at " + num(n1) + " m.";
    case Err::NoConsist: return "The line has no train set yet: choose the engine and the carriages first.";
    case Err::NoPower: return "That train has no engine.";
    case Err::NotConnected: return "No track leads there.";
    case Err::LineIncomplete: return "A line needs at least two stations.";
    case Err::SignalOnJunction: return "A signal cannot stand where tracks join or cross. Put it a little before or after.";
    case Err::NothingToUndo: return "There is nothing left to undo.";
    case Err::UndoChanged: return "This cannot be undone: something was built or changed here afterwards. Undo that first.";
    case Err::LineCallsHere: return "A line still stops at this station. Take the station out of the line first.";
    case Err::NotOnSale: return n1 > 0 ? "That is not built until " + num(n1) + "." : std::string("That model is no longer built. Choose a newer one.");
    case Err::RailKindDiffers: return "A maglev guideway and ordinary track cannot share a tile: they are separate networks.";
    case Err::SpanTooLong:
        return "The guideway's beams reach " + num(n1) + " m between pylons" + (n2 > 0 ? ", and here they would have to span " + num(n2) + " m." : std::string(".")) +
               " Put a pylon where the ground is free.";
    case Err::NoPylonHere:
        return n1 > 0 ? "A pylon can carry the guideway at most 28 m up, and it would have to be " + num(n1) + " m tall here."
                      : std::string("A pylon cannot stand where a building is, on a junction or a busy road, or on track other than your own straight line (it stands at the lineside).");
    case Err::CurveTooTight: {
        // n1 the least radius here, n2 the widest the bend has room for (0: none).
        const std::string room = n2 > 0 ? " This bend has room for " + num(n2) + " m." : std::string();
        if (n1 < 200) // ordinary track (kCurveMinRadiusMm)
            return "A big curve on track has a radius of at least " + num(n1) + " m." + room + " Give it more room, or let the track bend in kinks.";
        return "The maglev takes only wide curves: the guideway turns on curves of at least " + num(n1) + " m radius here (200 m within 1 km of its stations), with room for them on both sides." + room;
    }
    case Err::CurveOffTrack: return "The track here does not follow the curve of " + num(n1) + " m it should make.";
    case Err::RoadInTheWay: return "A road is here. Track crosses a road only straight across it, on level ground; a guideway passes over it.";
    case Err::ModeMismatch: return "These vehicles do not run on this line: a line is all trains, all road vehicles, all ships or all aircraft, and a road line runs one kind of vehicle.";
    case Err::NotARoad: return "A bus or lorry stop stands on a straight piece of road. Build the road first.";
    case Err::RoadJunction: return "A stop cannot stand on a junction, a bend or a dead end: put it on a straight piece of road.";
    case Err::NoRoadAccess: return "It must open onto a road: build it beside one, facing it.";
    case Err::NoStopForCargo: return "A station on this line has no stop for this vehicle: buses call at bus stops, lorries at lorry stops and bays.";
    case Err::TooSteep: return "Too steep for a road here: smooth the land first.";
    case Err::RoadNotOwned: return "This road belongs to the town (or another company): only your own roads can be taken away.";
    case Err::VehicleInTheWay: return "A vehicle stands there. Wait until it has gone.";
    case Err::CurveInTheWay: return "A wide curve passes here: no other track on its tiles, and nothing joining it but straight track at its ends.";
    // Aircraft and airports (docs/mechanics/18).
    case Err::AirportTooSteep: return "The land here would have to move " + num(n1) + " m to make the field level (12 m at most). Find flatter ground.";
    case Err::TownRefusesNoise:
        return "The town will not have it: " + num(n2) + " of its houses lie under the take-offs and landings. Move the airport further out, turn it so the runway points away from the town, or build a smaller field.";
    case Err::RunwayTooShort: return "That aircraft needs a runway of " + num(n2) + " tiles (" + num(n2 * 8) + " m), and one airport of the line has a shorter one (or grass, where it needs a paved runway).";
    case Err::AirportsTooClose: return "The airports of an air line must be at least 2 km apart: for a shorter hop a train or a bus does better.";
    case Err::AircraftUsingIt: return "An aircraft is on this airport or on its way to it. Send it elsewhere first.";
    case Err::NotAnAirport: return "That station has no airport.";
    case Err::PlatformNotStraight: return "Platforms run north-south or east-west for now: use the straight station ground beside the town, or lay a straight run for it.";
    case Err::PlatformOnCurve: return "A wide curve runs here: a platform stands on straight track. Put it before or after the curve.";
    case Err::KinkTooClose:
        return n2 != 0 ? "Too sharp: two kinks here turn the same way within " + num(n1) + " pieces, a corner trains cannot take. Turn on a curve (wider drag), or leave more straight between them."
                       : "Two kinks too close: leave at least " + num(n1) + " pieces of straight between them.";
    case Err::RoadNeedsBridge:
        return "A road is in the way, and there is no room to bridge it here: a bridge needs about " + num(n1) +
               " m of straight track on each side to climb over it. Start further back, or hold Alt for a level crossing.";
    case Err::CannotTurn: return "It cannot turn round now: it is in its depot, a wreck, or already changing ends.";
    case Err::OneWayBehind: return "A signal behind the train lets trains through one way only, towards it, so it cannot turn round here. Let it run on, or add a signal for the other way.";
    case Err::ClimbTooSteep:
        return "The two ends are " + num(n1) + " m apart in height; this route can climb at most " + num(n2) +
               " m at this gradient. Make the route longer, or start or end it at a level it can reach.";
    case Err::MotorwayInTheWay: return "A motorway runs here, with its verges and banks: nothing crosses it on the level. Take the road or the railway over it on a bridge, or join the motorway at an interchange.";
    case Err::MotorwayJunction: return "A motorway has no junctions on the level and no sharp corners: join it at an interchange, and bend it on a wide curve (400 m or more).";
    case Err::RoadSquare: return "Roads here would meet in a paved square. Keep a plot between two roads side by side.";
    case Err::RoadJunctionsTouch: return "Two junctions would touch. Leave at least one tile of road between junctions.";
    case Err::RoadJunctionBend: return "A junction's arms run straight on for a tile. Bend the road a tile further out.";
    // Water (docs/core/api.md 22.8)
    case Err::CanalLandTooHigh:
        return "The land here is " + num(n1) + " m above the canal's banks, and a cutting can be at most " + num(n2) + " m deep. A lock would lift the canal, or lead it round lower ground.";
    case Err::CanalLandTooLow:
        return "The land here is " + num(n1) + " m below the canal's banks, and an embankment can make up at most " + num(n2) + " m. A lock would lower the canal, or lead it round higher ground.";
    case Err::WaterLevelDiffers:
        return "The water here is at " + num(n1) + " m and the canal at " + num(n2) + " m. A lock joins water at two levels.";
    case Err::LockNoWaterBelow: return "A lock needs a canal or open water beyond its low end. Dig the canal up to it first.";
    case Err::LockNoWaterAbove: return "A lock needs a canal or open water beyond its high end. Dig the canal up to it first.";
    case Err::LockRiseTooHigh:
        return "The water rises " + num(n1) + " m here, and one lock lifts at most " + num(n2) + " m. Build two locks with a stretch of canal between them.";
    case Err::LockRiseNone:
        return n1 < 0 ? std::string("The water is lower at this end: turn the lock round.") : std::string("The water is at the same level at both ends: no lock is needed, a canal joins them.");
    case Err::QuayNoWater: return "A quay needs open water in front of it, deep enough for a boat: a canal, a river's channel or the sea.";
    case Err::QuayTooHigh:
        return "The quay would stand " + num(n1) + " m above the water, and boats load from a quay at most " + num(n2) + " m high. Build it nearer the water.";
    case Err::ShipTooBig:
        return "This ship is " + num(n1) + " m long and " + num(n2) + " m wide: too big for a canal or a lock on the way. Choose a smaller boat, or a longer lock.";
    case Err::ShipTooDeep:
        return n1 >= 3 ? std::string("This ship needs the sea's deep water; the water here is too shallow.") : std::string("This ship needs a river's deep channel; a canal or shallow water is too shallow.");
    case Err::NoWaterRoute: return "No water leads from here to there. A canal, or a lock where the water steps, would join them.";
    case Err::ShipInTheWay: return "A boat is here. Wait until it has passed.";
    case Err::NotAShipyard: return "Ships are bought at a shipyard on the water.";
    default: break;
    }
    return "This cannot be done.";
}

std::string why_problem(const PlanProblem& p) { return why_problem(p.code, p.n1, p.n2); }

std::string why_place(const Snapshot& s, i32 x, i32 y) {
    // The nearest town within 64 tiles of the place (docs/mechanics/19 4.6), by its centre.
    if (x < 0 || y < 0) return std::string();
    const TownStatus* best = nullptr;
    i64 best_d = 0;
    for (const TownStatus& t : s.towns) {
        const i64 dx = t.cx - x;
        const i64 dy = t.cy - y;
        const i64 d = dx * dx + dy * dy;
        if (d > 64 * 64 || (best != nullptr && d >= best_d)) continue;
        best = &t;
        best_d = d;
    }
    if (best == nullptr) return std::string();
    return (best_d <= 12 * 12 ? "In " : "Near ") + best->name;
}

std::string why_problem(const Snapshot& s, const PlanProblem& p) {
    const std::string place = why_place(s, p.x, p.y);
    std::string text = why_problem(p);
    if (place.empty() || text.empty()) return text;
    if (text[0] >= 'A' && text[0] <= 'Z') text[0] = static_cast<char>(text[0] - 'A' + 'a'); // (the sentences begin with a common word)
    return place + ": " + text;
}

} // namespace wb

// ---- Destinations and transfers (docs/core/api.md 19.3) ----------------------------------------

namespace wb {

namespace why_impl {

// 1234567 as "1,234,567"
std::string count(i64 n) {
    const std::string digits = num(n < 0 ? -n : n);
    std::string out = n < 0 ? "-" : "";
    for (std::size_t i = 0; i < digits.size(); ++i) {
        if (i > 0 && (digits.size() - i) % 3 == 0) out += ',';
        out += digits[i];
    }
    return out;
}

std::string capital(std::string t) {
    if (!t.empty() && t[0] >= 'a' && t[0] <= 'z') t[0] = static_cast<char>(t[0] - 'a' + 'A');
    return t;
}

// "42 passengers", "1 bag of mail", "30 t of coal"
std::string amount_of(const Snapshot& s, u8 cargo, i64 n) {
    if (s.map == nullptr || s.map->content == nullptr || cargo >= s.map->content->cargo.size()) return count(n) + " units";
    const CargoType& ct = s.map->content->cargo[cargo];
    if (ct.id == "passengers") return count(n) + (n == 1 ? " passenger" : " passengers");
    if (ct.id == "mail") return count(n) + (n == 1 ? " bag of mail" : " bags of mail");
    std::string name = ct.name;
    for (char& ch : name) ch = (ch >= 'A' && ch <= 'Z') ? static_cast<char>(ch - 'A' + 'a') : ch;
    return count(n) + " t of " + name;
}

std::string cargo_name(const Snapshot& s, u8 cargo) {
    if (s.map == nullptr || s.map->content == nullptr || cargo >= s.map->content->cargo.size()) return "it";
    std::string name = s.map->content->cargo[cargo].name;
    for (char& ch : name) ch = (ch >= 'A' && ch <= 'Z') ? static_cast<char>(ch - 'A' + 'a') : ch;
    return name;
}

bool is_people(const Snapshot& s, u8 cargo) {
    return s.map != nullptr && s.map->content != nullptr && cargo < s.map->content->cargo.size() && s.map->content->cargo[cargo].id == "passengers";
}

// The first line (by id) that calls at both stations.
const LineView* line_between(const Snapshot& s, u32 a, u32 b) {
    if (s.map == nullptr) return nullptr;
    for (const LineView& l : s.map->lines) {
        bool has_a = false, has_b = false;
        for (const LineStop& st : l.stops) {
            has_a = has_a || st.station == a;
            has_b = has_b || st.station == b;
        }
        if (has_a && has_b) return &l;
    }
    return nullptr;
}

} // namespace why_impl

std::string place_name(const Snapshot& s, PlaceRef p) {
    if (p.kind == PlaceKind::Town) {
        for (const TownStatus& t : s.towns)
            if (t.id == p.id) return t.name;
        return "a town";
    }
    if (p.kind == PlaceKind::Industry) {
        if (s.map != nullptr)
            for (const IndustryView& v : s.map->industries)
                if (v.id == p.id) return v.name;
        return "an industry";
    }
    return "anywhere";
}

std::string why_waiting(const Snapshot& s, u32 station_id, u8 cargo, const WaitingGroup& g) {
    using namespace why_impl;
    const std::string what = amount_of(s, cargo, g.amount);
    if (g.to.none())
        return what + " wait with nowhere particular to go: none of your lines from here reaches a station that takes " + cargo_name(s, cargo) +
               ". They board any vehicle and get off where " + cargo_name(s, cargo) + " is taken.";
    const std::string to = place_name(s, g.to);
    const char* verb = g.amount == 1 ? " waits" : " wait";
    if (g.next == kNoId)
        return what + " for " + to + (g.amount == 1 ? " cannot" : " cannot") + " get there: none of your lines from " + station_name(s, station_id) +
               " reaches a station of " + to + " that takes " + cargo_name(s, cargo) + ".";
    const LineView* line = line_between(s, station_id, g.next);
    const std::string by = line != nullptr ? "the " + line->name + " line" : "a vehicle";
    std::string out = what + " for " + to + verb + " for " + by + " to " + station_name(s, g.next) + (g.next == g.target ? "." : ", where they change.");
    // A long wait is worth saying: more vehicles on that line would carry them.
    constexpr u32 kMonth = 3000; // ticks in an economy month (balance::kMonthTicks)
    if (g.oldest_ticks >= 2 * kMonth)
        out += " The first of them have waited " + count(g.oldest_ticks / kMonth) + " months: the line carries too few.";
    else if (g.oldest_ticks >= kMonth)
        out += " The first of them have waited a month.";
    return out;
}

std::string why_flow(const Snapshot& s, const FlowView& f) {
    using namespace why_impl;
    const bool people = is_people(s, f.cargo);
    const std::string from = place_name(s, f.from);
    const std::string to = place_name(s, f.to);
    std::string out;
    if (f.from == f.to)
        out = people ? "About " + count(f.potential) + " people a month would travel within " + from + "."
                     : "About " + amount_of(s, f.cargo, f.potential) + " a month could go about " + from + ".";
    else if (f.potential > 0)
        out = people ? "About " + count(f.potential) + " people a month would travel from " + from + " to " + to + "."
                     : "About " + amount_of(s, f.cargo, f.potential) + " a month could go from " + from + " to " + to + ".";
    else
        out = (people ? std::string("People travel") : capital(cargo_name(s, f.cargo)) + " goes") + " from " + from + " to " + to + ".";
    if (f.state == FlowState::Unserved)
        return out + " You carry none of " + (people ? "them" : "it") + (f.from == f.to ? ": no line of yours runs within it." : ": no line of yours connects the two.");
    if (f.carried_last_month > 0) {
        out += " You carried " + amount_of(s, f.cargo, f.carried_last_month) + " last month";
        if (f.waiting > 0) out += ", and " + count(f.waiting) + " more " + (f.waiting == 1 ? "is" : "are") + " waiting at your stations";
        out += ".";
    } else if (f.waiting > 0) {
        out += " " + capital(amount_of(s, f.cargo, f.waiting)) + (f.waiting == 1 ? " is" : " are") + " waiting at your stations; none arrived last month.";
    } else if (f.carried_month > 0) {
        out += " You have carried " + amount_of(s, f.cargo, f.carried_month) + " so far this month.";
    }
    if (f.state == FlowState::Stuck) out += " Some of them cannot get there from where they wait: a line they need is gone.";
    return out;
}

std::string news_first_arrival(const Snapshot& s, const Event& e) {
    using namespace why_impl;
    const PlaceRef from{(e.d & 1) != 0 ? PlaceKind::Industry : PlaceKind::Town, e.a};
    const PlaceRef to{(e.d & 2) != 0 ? PlaceKind::Industry : PlaceKind::Town, e.b};
    const u8 cargo = static_cast<u8>(e.c);
    std::string what;
    if (s.map != nullptr && s.map->content != nullptr && cargo < s.map->content->cargo.size()) {
        const std::string& id = s.map->content->cargo[cargo].id;
        what = id == "passengers" ? "passengers" : id == "mail" ? "mail" : cargo_name(s, cargo);
    } else {
        what = "goods";
    }
    std::string out = "The first " + what + " from " + place_name(s, from) + (what == "passengers" ? " have" : " has") + " arrived " +
                      (to.kind == PlaceKind::Town ? "in " : "at ") + place_name(s, to);
    out += (e.d & 4) != 0 ? ", changing on the way." : ".";
    return out;
}

namespace present {

bool place_centre(const Snapshot& s, PlaceRef p, double& x_m, double& y_m) {
    if (p.kind == PlaceKind::Town) {
        for (const TownStatus& t : s.towns)
            if (t.id == p.id) {
                x_m = (t.cx + 0.5) * 8.0;
                y_m = (t.cy + 0.5) * 8.0;
                return true;
            }
        return false;
    }
    if (p.kind == PlaceKind::Industry && s.map != nullptr && s.map->content != nullptr) {
        for (const IndustryView& v : s.map->industries)
            if (v.id == p.id && v.type < s.map->content->industries.size()) {
                const IndustryType& it = s.map->content->industries[v.type];
                x_m = (v.x + it.fp_w * 0.5) * 8.0;
                y_m = (v.y + it.fp_h * 0.5) * 8.0;
                return true;
            }
    }
    return false;
}

} // namespace present

} // namespace wb

namespace wb {

std::string why_ship(const Snapshot& s, const present::ShipView& v) {
    using namespace why_impl;
    const std::string next = v.next_station != kNoId ? station_name(s, v.next_station) : std::string("its next quay");
    const std::string here = v.station != kNoId ? station_name(s, v.station) : next;
    const std::string yard = depot_name(s, v.depot);
    std::string unit = "tonnes";
    if (s.map != nullptr && v.type < s.map->content->vehicles.size()) {
        const i16 c = s.map->content->vehicles[v.type].cargo;
        if (c >= 0 && static_cast<std::size_t>(c) < s.map->content->cargo.size()) unit = s.map->content->cargo[static_cast<std::size_t>(c)].unit + "s";
    }
    const present::LockView* lock = nullptr;
    for (const present::LockView& l : s.locks)
        if (l.id == v.lock) lock = &l;
    switch (v.state) {
    case ShipState::InDepot:
        if (v.reason == WaitReason::Stopped) return "Laid up in " + yard + ". Give it a line to send it out again, or sell it.";
        if (v.reason == WaitReason::NoLine) return "Waiting in " + yard + ": its line needs two stations with a quay.";
        if (v.reason == WaitReason::NoRoute)
            return "Waiting in " + yard + ": no water it can use leads from here to its line's quays. A canal, or a lock where the water steps, would join them; a big ship needs a river or the sea.";
        return "Waiting in " + yard + ".";
    case ShipState::Leaving: return "Launching from " + yard + ".";
    case ShipState::UnderWay: return "Under way to " + next + ".";
    case ShipState::Slowing: return "Slowing for " + next + ".";
    case ShipState::Turning: return v.berthed ? "Coming alongside at " + here + "." : std::string("Turning round.");
    case ShipState::WaitingLock:
        if (lock != nullptr && lock->ship != kNoId && lock->ship != v.id) return "Waiting at the lock gates: the lock is working for another boat.";
        return "Waiting at the lock gates while the lock is made ready.";
    case ShipState::InLock:
        if (lock != nullptr && lock->phase == LockPhase::Filling) return "In the lock, rising " + num(lock->rise) + " m.";
        if (lock != nullptr && lock->phase == LockPhase::Emptying) return "In the lock, going down " + num(lock->rise) + " m.";
        return "In the lock while the gates are worked.";
    case ShipState::WaitingBerth: return "Holding off the quay at " + next + ": the boats alongside fill it. A longer quay, or a second one there, would take it.";
    case ShipState::Berthed: return "Alongside at " + here + ": " + num(v.load) + " " + unit + " aboard of " + num(v.capacity) + ".";
    case ShipState::NoRoute:
        return "No water this boat can use leads from here to " + next + ". A canal, or a lock where the water steps, would join them; a canal or lock may be too small for it, or a bridge too low (a boat needs 2 m under a deck, a ship 7 m).";
    case ShipState::Idle: return "This boat has no line. Give it a line with two stations that have a quay.";
    case ShipState::Entering: return "Going into " + yard + ".";
    }
    return "Under way.";
}

} // namespace wb
