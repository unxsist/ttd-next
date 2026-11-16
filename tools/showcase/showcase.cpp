// Made on the build PC (tools/showcase/make.sh): the region is generated a little before the year, the autopilot's
// busy company (core/tools/autopilot.cpp, --busy) builds and runs to 1 January of the year, then this tool: 1. buys
// one of every model on sale that year that no vehicle of the company is yet (on a line of its mode and cargo that it
// can serve: the line's consist is set to the model for the purchase, then put back); 2. sets the pace back to Normal
// and gives the company a healthy balance; 3. plays ten minutes, sells anything that cannot reach its stops, and
// reports stuck vehicles and the money; 4. saves, and writes showcase_<year>.json (the new-game screen's Showcase
// row: title, save, picture, view).
//
//   showcase <start.wbsave> <year> <out.wbsave> <out.json> [--from-save]      (--from-save: <start> is already played)
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <string>

#include "wb/mapfile.h"
#include "wb/text.h"
#include "wb/world.h"

namespace showcase_load {
inline bool load_any(wb::World& w, wb::ContentPtr content, std::string_view text, std::string* err) {
    if (text.substr(0, 5) != "wbmap") // a binary snapshot (a text map starts "wbmap 1")
        return w.load_snapshot(reinterpret_cast<const wb::u8*>(text.data()), text.size(), content, err);
    return wb::map_load_text(w, content, text, err);
}
} // namespace showcase_load

#define map_load_text(w, c, t, e) showcase_load::load_any(w, c, t, e)
#define main autopilot_main
#include "../../core/tools/autopilot.cpp"
#undef main
#undef map_load_text

namespace {

// A model is its name without the cargo in brackets and without the car of a unit.
std::string model_of(const VehicleType& v) {
    std::string n = v.name;
    if (const std::size_t b = n.rfind(" ("); b != std::string::npos && !n.empty() && n.back() == ')') n = n.substr(0, b);
    for (const char* s : {" cab car", " middle car", " power car", " trailer", " lead car"})
        if (n.size() > std::strlen(s) && n.compare(n.size() - std::strlen(s), std::strlen(s), s) == 0) n = n.substr(0, n.size() - std::strlen(s));
    return n;
}

bool is_unit_car(const VehicleType& v) { return v.mode == kModeRail && v.role == VehicleRole::Loco && v.capacity > 0; }

struct Fleet {
    World& w;
    const Content& c;
    std::set<std::string> present;
    std::vector<std::string> log;
    std::string last_err; // why the last purchase was refused

    void count() {
        present.clear();
        const auto add = [&](const std::vector<u16>& vs) { for (const u16 v : vs) present.insert(model_of(c.vehicles[v])); };
        for (u32 i = 0; i < w.trains.slot_count(); ++i) if (w.trains.alive_at(i)) add(w.trains.at(i).vehicles);
        for (u32 i = 0; i < w.road_vehicles.slot_count(); ++i) if (w.road_vehicles.alive_at(i)) add(w.road_vehicles.at(i).vehicles);
        // A ship counts once it is out of its yard and has a way (one that cannot sail its line waits in the yard).
        for (u32 i = 0; i < w.ships.slot_count(); ++i)
            if (w.ships.alive_at(i) && w.ships.at(i).state != ShipState::InDepot && w.ships.at(i).state != ShipState::NoRoute && w.ships.at(i).state != ShipState::Entering)
                add(w.ships.at(i).vehicles);
        for (u32 i = 0; i < w.aircraft.slot_count(); ++i) if (w.aircraft.alive_at(i)) present.insert(model_of(c.vehicles[w.aircraft.at(i).type]));
    }

    // The tile in the middle of a line's first stop.
    bool first_stop_tile(const Line& l, i32& x, i32& y) const {
        if (l.stops.empty()) return false;
        const Station* st = w.stations.get(l.stops[0].station);
        if (st == nullptr) return false;
        if (!st->tiles.empty()) {
            const u32 t = st->tiles[st->tiles.size() / 2];
            x = w.map.tile_x(t);
            y = w.map.tile_y(t);
            return true;
        }
        x = st->ref_tile % w.map.width();
        y = st->ref_tile / w.map.width();
        return true;
    }

    // Depots of a mode, nearest to the line's first stop first.
    std::vector<u32> depots_for(const Line& l, u8 mode) const {
        i32 x = 0, y = 0;
        std::vector<std::pair<i64, u32>> ds;
        if (!first_stop_tile(l, x, y)) return {};
        for (u32 i = 0; i < w.depots.slot_count(); ++i) {
            if (!w.depots.alive_at(i) || w.depots.at(i).mode != mode) continue;
            const Depot& d = w.depots.at(i);
            const i64 dx = w.map.tile_x(d.tile) - x, dy = w.map.tile_y(d.tile) - y;
            ds.push_back({dx * dx + dy * dy, w.depots.id_at(i)});
        }
        std::sort(ds.begin(), ds.end());
        std::vector<u32> out;
        for (std::size_t i = 0; i < ds.size() && i < 3; ++i) out.push_back(ds[i].second);
        return out;
    }

    // The cargo a line carries: of its consist's first vehicle with a capacity.
    i16 cargo_of(const Line& l) const {
        for (const u16 v : l.consist) if (c.vehicles[v].capacity > 0) return c.vehicles[v].cargo;
        return -1;
    }

    // Buys one vehicle (or train) of `consist` for line `li`, putting the line's consist back after. True when bought.
    bool buy(u32 line_id, const std::vector<i32>& consist) {
        Line* l = w.lines.get(line_id);
        if (l == nullptr || consist.empty()) return false;
        const std::vector<u16> before = l->consist;
        const u8 mode = l->mode;
        if (const Plan pc = w.plan(cmd::line_set_consist(line_id, consist)); !pc.ok()) {
            last_err = std::string("the line takes no such consist: ") + err_text(pc.problems[0].code);
            return false;
        }
        if (!w.execute(cmd::line_set_consist(line_id, consist)).ok()) return false;
        bool ok = false;
        if (mode == kModeAir) {
            for (const LineStop& s : w.lines.get(line_id)->stops) {
                const Command b = cmd::buy_aircraft(line_id, s.station);
                if (w.plan(b).ok() && w.execute(b).ok()) { ok = true; break; }
            }
        } else {
            const u8 dmode = mode == kModeRail ? kModeRail : (mode == kModeRoad ? kModeRoad : kModeWater);
            for (const u32 d : depots_for(*w.lines.get(line_id), dmode)) {
                const Command b = mode == kModeRail ? cmd::buy_train(line_id, d) : (mode == kModeRoad ? cmd::buy_road_vehicle(line_id, d) : cmd::buy_ship(line_id, d));
                const Plan pl = w.plan(b);
                if (!pl.ok()) { last_err = err_text(pl.problems[0].code); continue; }
                if (w.execute(b).ok()) { ok = true; break; }
            }
        }
        std::vector<i32> back(before.begin(), before.end());
        w.execute(cmd::line_set_consist(line_id, back));
        return ok;
    }

    // A train for a rail line with engine `e` in place of its own (its cars kept), or the unit `cab` sized like it.
    std::vector<i32> with_engine(const Line& l, int e) const {
        const VehicleType& ev = c.vehicles[static_cast<std::size_t>(e)];
        std::vector<i32> out{e};
        i32 used = ev.length_mm;
        if (!ev.tender.empty()) {
            const int t = c.find_vehicle(ev.tender);
            if (t >= 0) { out.push_back(t); used += c.vehicles[static_cast<std::size_t>(t)].length_mm; }
        }
        i32 room = 0;
        for (const u16 v : l.consist) room += c.vehicles[v].length_mm;
        for (const u16 v : l.consist) {
            const VehicleType& vt = c.vehicles[v];
            if (vt.role == VehicleRole::Loco || vt.role == VehicleRole::Tender) continue;
            if (used + vt.length_mm > room + 8000) break;
            out.push_back(v);
            used += vt.length_mm;
        }
        return out;
    }
    std::vector<i32> unit_like(const Line& l, const std::string& stem) const {
        const int cab = c.find_vehicle((stem + "_cab").c_str()), mid = c.find_vehicle((stem + "_mid").c_str()), rear = c.find_vehicle((stem + "_cab_rear").c_str());
        if (cab < 0) {
            const int one = c.find_vehicle(stem.c_str()); // a railcar: one car, a cab at each end
            return one >= 0 ? std::vector<i32>{one} : std::vector<i32>{};
        }
        i32 room = 0;
        for (const u16 v : l.consist) room += c.vehicles[v].length_mm;
        std::vector<i32> out{cab};
        i32 used = c.vehicles[static_cast<std::size_t>(cab)].length_mm + (rear >= 0 ? c.vehicles[static_cast<std::size_t>(rear)].length_mm : 0);
        while (mid >= 0 && used + c.vehicles[static_cast<std::size_t>(mid)].length_mm <= std::max(room, used) && out.size() < 8) {
            out.push_back(mid);
            used += c.vehicles[static_cast<std::size_t>(mid)].length_mm;
        }
        if (rear >= 0) out.push_back(rear);
        return out;
    }
    std::vector<i32> with_cars(const Line& l, int car) const {
        std::vector<i32> out;
        i32 room = 0, used = 0;
        for (const u16 v : l.consist) room += c.vehicles[v].length_mm;
        for (const u16 v : l.consist) {
            const VehicleType& vt = c.vehicles[v];
            if (vt.role != VehicleRole::Loco && vt.role != VehicleRole::Tender) break;
            out.push_back(v);
            used += vt.length_mm;
        }
        if (out.empty() || is_unit_car(c.vehicles[out[0]])) return {};
        const i32 len = c.vehicles[static_cast<std::size_t>(car)].length_mm;
        while (used + len <= room && out.size() < 24) { out.push_back(car); used += len; }
        return out.size() > 1 ? out : std::vector<i32>{};
    }

    std::map<u32, int> added;     // line -> vehicles this pass put on it (spread them out)
    std::vector<u32> new_trains;  // trains this pass bought (sold again if they cannot run)

    // build-core's trunk and maglev lines (tools/showcase/extras.cpp): their termini take exactly the trains they have.
    static bool reserved(const std::string& n) {
        // (names are cut short in the save: "... (expr", "... (ma")
        for (const char* s : {"(ex", "(ma"})
            if (n.find(s) != std::string::npos) return true;
        return false;
    }

    // The trains of each line now.
    int trains_on(u32 line) const {
        int n = 0;
        for (u32 i = 0; i < w.trains.slot_count(); ++i) n += w.trains.alive_at(i) && w.trains.at(i).line == line ? 1 : 0;
        return n;
    }

    // The consist that puts vehicle `vi` on line `l`, or empty. `strict`: only a line of its own cargo.
    std::vector<i32> consist_for(const Line& l, int vi, bool strict) const {
        const VehicleType& v = c.vehicles[static_cast<std::size_t>(vi)];
        const i16 lc = cargo_of(l);
        const bool pax_line = lc == c.passengers;
        if (v.mode != kModeRail) {
            if (lc != v.cargo && !(v.cargo2 >= 0 && lc == v.cargo2)) {
                if (strict) return {};
                if ((v.cargo == c.passengers) != pax_line && v.mode != kModeWater) return {}; // a lorry on a lorry line, a bus on a bus line
            }
            return {vi};
        }
        if (is_unit_car(v)) {
            if (lc != v.cargo) return {};
            std::string stem = v.id;
            for (const char* sfx : {"_cab", "_power"})
                if (const std::size_t p = stem.rfind(sfx); p != std::string::npos && p + std::strlen(sfx) == stem.size()) stem = stem.substr(0, p);
            return unit_like(l, stem);
        }
        if (v.role == VehicleRole::Loco) {
            if (v.id.rfind("hst_", 0) == 0) { // a high-speed set: power car, trailers, rear power car
                const std::string stem = v.id.substr(0, v.id.rfind("_power"));
                const int tr = c.find_vehicle(stem + "_trailer"), rr = c.find_vehicle(stem + "_power_rear");
                const int trailer = tr >= 0 ? tr : c.find_vehicle("coach_1995_a"); // the Harrier's trailers are the intercity coach
                if (trailer < 0 || rr < 0 || !pax_line) return {};
                return {vi, trailer, trailer, trailer, trailer, trailer, trailer, rr};
            }
            if (l.consist.empty() || is_unit_car(c.vehicles[l.consist[0]])) return {}; // an engine goes where engines pull cars
            // Express and local engines to passenger lines, freight engines to goods (either, when not strict).
            const bool freight = v.duty == "freight" || v.duty == "trip";
            if (strict && freight == pax_line) return {};
            std::vector<i32> out = with_engine(l, vi);
            return out.size() >= 2 ? out : std::vector<i32>{};
        }
        // A coach or wagon. A mail van rides at the end of a passenger train.
        if (v.cargo == c.find_cargo("mail") && pax_line && !l.consist.empty() && !is_unit_car(c.vehicles[l.consist[0]])) {
            std::vector<i32> out(l.consist.begin(), l.consist.end());
            out.push_back(vi);
            return out;
        }
        if (lc != v.cargo && (strict || pax_line || v.cargo == c.passengers)) return {};
        return with_cars(l, vi);
    }

    // Every model on sale this year that the company has none of: one of it, on a line that can take it, the line with
    // the fewest added first; its own cargo's lines before any other.
    void fill(i32 year) {
        count();
        std::map<std::string, std::vector<int>> missing; // model -> its rows on sale
        for (std::size_t i = 0; i < c.vehicles.size(); ++i) {
            const VehicleType& v = c.vehicles[i];
            if (!v.on_sale(year) || v.role == VehicleRole::Tender || v.role == VehicleRole::Brake) continue;
            if (v.id.find("_mid") != std::string::npos || v.id.find("_rear") != std::string::npos || v.id.find("_trailer") != std::string::npos) continue; // a set is bought by its front
            if (!present.count(model_of(v))) missing[model_of(v)].push_back(static_cast<int>(i));
        }
        for (const auto& [model, rows] : missing) {
            bool done = false;
            for (int pass = 0; pass < 2 && !done; ++pass) {
                for (const int vi : rows) {
                    const VehicleType& v = c.vehicles[static_cast<std::size_t>(vi)];
                    std::vector<std::pair<int, u32>> lines;
                    for (u32 li = 0; li < w.lines.slot_count(); ++li)
                        if (w.lines.alive_at(li) && w.lines.at(li).mode == v.mode && !w.lines.at(li).consist.empty() && !reserved(w.lines.at(li).name)) {
                            // A vehicle that needs special track goes first to lines whose trains need the same (a maglev's
                            // guideway, a high-speed line, wires), and never to a line whose trains need more.
                            bool same = false, more = false;
                            for (const u16 cv : w.lines.at(li).consist) {
                                same = same || (v.needs != 0 && c.vehicles[cv].needs == v.needs);
                                more = more || c.vehicles[cv].needs > v.needs;
                            }
                            if (more && v.mode == kModeRail && v.role == VehicleRole::Loco) continue; // (cars go behind any engine)
                            lines.push_back({(v.needs != 0 && !same ? 1000 : 0) + added[w.lines.id_at(li)] * 4 + trains_on(w.lines.id_at(li)), w.lines.id_at(li)});
                        }
                    std::sort(lines.begin(), lines.end());
                    for (const auto& [score, id] : lines) {
                        const std::vector<i32> consist = consist_for(*w.lines.get(id), vi, pass == 0);
                        if (consist.empty() || !buy(id, consist)) continue;
                        if (v.mode == kModeWater) {
                            u32 newest = 0;
                            for (u32 i = 0; i < w.ships.slot_count(); ++i) if (w.ships.alive_at(i)) newest = std::max(newest, w.ships.id_at(i));
                            for (u32 t = 0; t < 1800; ++t) w.step();
                            const Ship* sh = w.ships.get(newest);
                            if (sh != nullptr && (sh->state == ShipState::NoRoute || sh->state == ShipState::InDepot)) {
                                last_err = "it cannot sail " + w.lines.get(id)->name;
                                if (sh->state == ShipState::InDepot) w.execute(cmd::sell_ship(newest));
                                else w.execute(cmd::ship_to_depot(newest));
                                continue;
                            }
                        }
                        if (v.mode == kModeRail) {
                            u32 newest = 0;
                            for (u32 i = 0; i < w.trains.slot_count(); ++i) if (w.trains.alive_at(i)) newest = std::max(newest, w.trains.id_at(i));
                            // A train that needs wires (or other special track) tries the line first: a while out of
                            // its depot, and if it finds no way it is taken off and the next line is tried.
                            if (v.needs != 0) {
                                for (u32 t = 0; t < 1800; ++t) w.step();
                                const Train* tr = w.trains.get(newest);
                                if (tr != nullptr && (tr->state == TrainState::NoRoute || tr->reason == WaitReason::NoRoute || tr->state == TrainState::InDepot)) {
                                    last_err = "no way for it on " + w.lines.get(id)->name;
                                    w.execute(cmd::remove_train(newest));
                                    continue;
                                }
                            }
                            new_trains.push_back(newest);
                        }
                        ++added[id];
                        done = true;
                        log.push_back("bought " + v.id + " for " + w.lines.get(id)->name + (pass == 1 ? " (not its own cargo)" : ""));
                        break;
                    }
                    if (done) break;
                }
            }
            if (!done) log.push_back("no line for " + model + " (" + c.vehicles[static_cast<std::size_t>(rows[0])].id + (last_err.empty() ? "" : "; last refusal: " + last_err) + ")");
            last_err.clear();
        }
        count();
    }

    // Trains this pass bought that cannot run where they were put (no wires, no way, deadlocked): taken off again.
    void weed() {
        for (const u32 id : new_trains) {
            const Train* t = w.trains.get(id);
            if (t == nullptr) continue;
            if (t->state == TrainState::NoRoute || t->reason == WaitReason::NoRoute || t->reason == WaitReason::Deadlocked || t->reason == WaitReason::NoPower) {
                log.push_back("taken off again (cannot run there): " + c.vehicles[t->vehicles.empty() ? 0 : t->vehicles[0]].id);
                w.execute(cmd::remove_train(id));
            }
        }
        for (u32 i = 0; i < w.ships.slot_count(); ++i) // a ship that cannot sail its line waits in its yard
            if (w.ships.alive_at(i) && w.ships.at(i).state == ShipState::NoRoute) {
                log.push_back("into its yard (cannot sail there): " + c.vehicles[w.ships.at(i).vehicles[0]].id);
                w.execute(cmd::ship_to_depot(w.ships.id_at(i)));
            }
        count();
    }

    // Airports of every size on sale, so every aircraft of the year has runways it fits: a pair at two big towns
    // not yet served by air, for each layout the company has none of.
    void airports(i32 year) {
        std::set<i32> have;
        std::set<u32> served;
        for (u32 li = 0; li < w.lines.slot_count(); ++li) {
            if (!w.lines.alive_at(li) || w.lines.at(li).mode != kModeAir) continue;
            for (const LineStop& s : w.lines.at(li).stops) {
                const Station* st = w.stations.get(s.station);
                if (st == nullptr) continue;
                for (const StationPart& part : st->parts) if (part.kind == kPartAirport) have.insert(static_cast<i32>(part.extra));
                served.insert(nearest_town(st->ref_tile));
            }
        }
        std::vector<u32> towns;
        for (u32 i = 0; i < w.towns.slot_count(); ++i) if (w.towns.alive_at(i)) towns.push_back(w.towns.id_at(i));
        std::sort(towns.begin(), towns.end(), [&](u32 a, u32 b) { return w.towns.get(a)->population > w.towns.get(b)->population; });
        for (std::size_t li = 0; li < c.airports.size(); ++li) {
            if (c.airports[li].year_from > year || have.count(static_cast<i32>(li))) continue;
            // The aircraft it is for: the biggest of the year whose runway it takes.
            int plane = -1;
            for (std::size_t i = 0; i < c.vehicles.size(); ++i) {
                const VehicleType& v = c.vehicles[i];
                if (v.mode != kModeAir || !v.on_sale(year) || v.air.runway_tiles > c.airports[li].rw_len || (v.air.runway_surface != 0 && c.airports[li].surface == kAirSurfaceGrass)) continue;
                if (plane < 0 || v.capacity > c.vehicles[static_cast<std::size_t>(plane)].capacity) plane = static_cast<int>(i);
            }
            if (plane < 0) continue;
            u32 a = kNoId, sa = kNoId;
            for (const u32 t : towns) {
                if (served.count(t)) continue;
                const u32 st = airport_near(*w.towns.get(t), static_cast<i32>(li));
                if (st == kNoId) continue;
                if (sa == kNoId) { a = t; sa = st; served.insert(t); continue; }
                const Town& ta = *w.towns.get(a);
                const Town& tb = *w.towns.get(t);
                if (std::max(std::abs(ta.cx - tb.cx), std::abs(ta.cy - tb.cy)) < 150) { w.execute(cmd::remove_airport(st)); continue; }
                served.insert(t);
                const u32 line = w.execute(cmd::create_line()).id;
                const bool ok = w.execute(cmd::line_add_stop(line, sa, 0, 0)).ok() && w.execute(cmd::line_add_stop(line, st, 0, 0)).ok() &&
                                w.execute(cmd::line_set_consist(line, {plane})).ok();
                const std::string name = ta.name + " - " + tb.name + " (air, " + c.airports[li].id + ")";
                w.execute(cmd::set_name(2, line, name));
                for (int k = 0; ok && k < 2; ++k) w.execute(cmd::buy_aircraft(line, k == 0 ? sa : st));
                log.push_back("opened " + name + " with " + c.vehicles[static_cast<std::size_t>(plane)].id);
                break;
            }
        }
    }
    // A ship line for each cargo of a ship model the company has none of (the water pilot opens the best it can).
    void ship_lines(i32 year) {
        count();
        std::set<i32> cargos;
        for (const VehicleType& v : c.vehicles)
            if (v.mode == kModeWater && v.on_sale(year) && v.cargo != c.passengers && v.cargo != c.find_cargo("mail") && !present.count(model_of(v))) cargos.insert(v.cargo);
        int opened = 0;
        for (const i32 cg : cargos) {
            if (opened >= 5) break;
            // Quays on a river or the sea first (the big ships), then any water.
            for (const u8 qc : {static_cast<u8>(kWaterSea), static_cast<u8>(kWaterRiver), static_cast<u8>(kWaterCanal)}) {
                water_pilot::ShipLine sl;
                if (water_pilot::open_ship_line(w, sl, 1, true, cg, qc, true)) {   // water: joins the quays and yards already there
                    ++opened;
                    log.push_back("opened a ship line for " + c.cargo[static_cast<std::size_t>(cg)].id + " with " + sl.ship + (qc == kWaterSea ? " (sea quays)" : (qc == kWaterRiver ? " (river or sea quays)" : "")));
                    count();
                    break;
                }
            }
        }
        passenger_boats(year);
    }

    // A passenger boat line between two towns by a river or the sea: a quay near each town's centre, a shipyard
    // by the first, the biggest passenger vessel of the year that reaches both.
    void passenger_boats(i32 year) {
        std::vector<int> boats;
        for (std::size_t i = 0; i < c.vehicles.size(); ++i)
            if (c.vehicles[i].mode == kModeWater && c.vehicles[i].cargo == c.passengers && c.vehicles[i].on_sale(year) && !present.count(model_of(c.vehicles[i])))
                boats.push_back(static_cast<int>(i));
        if (boats.empty()) return;
        std::sort(boats.begin(), boats.end(), [&](int a, int b) { return c.vehicles[static_cast<std::size_t>(a)].capacity > c.vehicles[static_cast<std::size_t>(b)].capacity; });
        std::vector<u32> towns;
        for (u32 i = 0; i < w.towns.slot_count(); ++i) if (w.towns.alive_at(i)) towns.push_back(w.towns.id_at(i));
        std::sort(towns.begin(), towns.end(), [&](u32 a, u32 b) { return w.towns.get(a)->population > w.towns.get(b)->population; });
        if (towns.size() > 30) towns.resize(30);
        // A town's quay: as an industry's, round a small footprint at its centre, within 40 tiles.
        for (const u8 qcls : {static_cast<u8>(kWaterSea), static_cast<u8>(kWaterRiver)}) {
        const auto town_quay = [&, qcls](const Town& t) {
            Industry fake;
            fake.type = 0;
            const IndustryType& it = c.industries[0];
            fake.x = static_cast<i16>(t.cx - it.fp_w / 2);
            fake.y = static_cast<i16>(t.cy - it.fp_h / 2);
            return water_pilot::quay_for(w, fake, qcls, nullptr, 40);
        };
        // water (2026-11-16): a quay the company has by the town already (an industry's, the other line's) is used, and the
        // shipyard by it: one quay and one yard to a place, not a row of them.
        const auto town_has = [&, qcls](const Town& t, i32& qx, i32& qy) { return water_pilot::quay_station_near(w, t.cx - 2, t.cy - 2, 4, 4, qcls, 40, &qx, &qy); };
        int lines_made = 0;
        for (std::size_t i = 0; i < towns.size() && lines_made < 2 && !boats.empty(); ++i) {
            i32 hax = 0, hay = 0;
            const u32 have_a = town_has(*w.towns.get(towns[i]), hax, hay);
            const Command qa = have_a == kNoId ? town_quay(*w.towns.get(towns[i])) : Command();
            if (have_a == kNoId && qa.type != CmdType::BuildQuay) continue;
            for (std::size_t j = i + 1; j < towns.size() && !boats.empty(); ++j) {
                const Town& ta = *w.towns.get(towns[i]);
                const Town& tb = *w.towns.get(towns[j]);
                if (std::max(std::abs(ta.cx - tb.cx), std::abs(ta.cy - tb.cy)) < 120) continue;
                i32 hbx = 0, hby = 0;
                const u32 have_b = town_has(tb, hbx, hby);
                const Command qb = have_b == kNoId ? town_quay(tb) : Command();
                if (have_b == kNoId && qb.type != CmdType::BuildQuay) continue;
                if (have_a != kNoId && have_a == have_b) continue;
                World trial = w;
                const u32 sa = have_a != kNoId ? have_a : trial.execute(qa).id, sb = have_b != kNoId ? have_b : trial.execute(qb).id;
                const i32 qax = have_a != kNoId ? hax : qa.a[0], qay = have_a != kNoId ? hay : qa.a[1];
                const u32 have_yard = water_pilot::yard_station_near(trial, qax, qay);
                const Command yc = have_yard == kNoId ? water_pilot::yard_near(trial, qax, qay) : Command();
                if (sa == kNoId || sb == kNoId || (have_yard == kNoId && yc.type != CmdType::BuildShipyard)) continue;
                const u32 yard = have_yard != kNoId ? have_yard : trial.execute(yc).id;
                int boat = -1;
                for (const int b : boats) if (water_pilot::reaches_both(trial, yard, sa, sb, b)) { boat = b; break; }
                if (boat < 0) continue;
                // For real, and every passenger boat that reaches both goes on it.
                const u32 ra = have_a != kNoId ? have_a : w.execute(qa).id, rb = have_b != kNoId ? have_b : w.execute(qb).id;
                const u32 ry = have_yard != kNoId ? have_yard : w.execute(yc).id;
                const u32 line = w.execute(cmd::create_line()).id;
                w.execute(cmd::line_add_stop(line, ra, 0, 0));
                w.execute(cmd::line_add_stop(line, rb, 0, 0));
                const std::string name = ta.name + " - " + tb.name + " (boats)";
                w.execute(cmd::set_name(2, line, name));
                std::vector<int> left;
                for (const int b : boats) {
                    w.execute(cmd::line_set_consist(line, {b}));
                    if (w.plan(cmd::buy_ship(line, ry)).ok() && w.execute(cmd::buy_ship(line, ry)).ok()) log.push_back("passenger boats " + name + ": " + c.vehicles[static_cast<std::size_t>(b)].id);
                    else left.push_back(b);
                }
                boats = left;
                ++lines_made;
                count();
                break;
            }
        }
        }
    }
    u32 nearest_town(u32 tile) const {
        const i32 x = static_cast<i32>(tile % w.map.width()), y = static_cast<i32>(tile / w.map.width());
        u32 best = kNoId;
        i64 bd = 0;
        for (u32 i = 0; i < w.towns.slot_count(); ++i) {
            if (!w.towns.alive_at(i)) continue;
            const Town& t = w.towns.at(i);
            const i64 d = static_cast<i64>(t.cx - x) * (t.cx - x) + static_cast<i64>(t.cy - y) * (t.cy - y);
            if (best == kNoId || d < bd) { bd = d; best = w.towns.id_at(i); }
        }
        return best;
    }
    // As the autopilot places one: a ring of spots round the town, the first that is clear and wakes nobody.
    u32 airport_near(const Town& t, i32 layout) {
        for (i32 r = 14; r <= 90; r += 4)
            for (i32 k = 0; k < 16; ++k) {
                const i32 x = t.cx + (k < 4 ? -r + 2 * r * k / 4 : (k < 8 ? r : (k < 12 ? r - 2 * r * (k - 8) / 4 : -r)));
                const i32 y = t.cy + (k < 4 ? -r : (k < 8 ? -r + 2 * r * (k - 4) / 4 : (k < 12 ? r : r - 2 * r * (k - 12) / 4)));
                for (i32 rot = 0; rot < 2; ++rot) {
                    if (!w.map.has_tile(x, y)) continue;
                    const Command b = cmd::build_airport(x, y, rot, layout, -2);
                    const Plan p = w.plan(b);
                    if (!p.ok() || p.info[2] != 0) continue;
                    const CmdResult r2 = w.execute(b);
                    if (r2.ok()) return r2.id;
                }
            }
        return kNoId;
    }

    // Vehicles that cannot reach their stops or are deadlocked.
    std::vector<std::string> stuck() const {
        std::vector<std::string> out;
        for (u32 i = 0; i < w.trains.slot_count(); ++i) {
            if (!w.trains.alive_at(i)) continue;
            const Train& t = w.trains.at(i);
            if (t.state == TrainState::NoRoute || t.reason == WaitReason::Deadlocked || t.reason == WaitReason::NoRoute)
                out.push_back("train " + std::to_string(w.trains.id_at(i)) + " " + c.vehicles[t.vehicles.empty() ? 0 : t.vehicles[0]].id);
        }
        for (u32 i = 0; i < w.road_vehicles.slot_count(); ++i)
            if (w.road_vehicles.alive_at(i) && w.road_vehicles.at(i).state == RoadState::NoRoute)
                out.push_back("road " + std::to_string(w.road_vehicles.id_at(i)) + " " + c.vehicles[w.road_vehicles.at(i).vehicles[0]].id);
        for (u32 i = 0; i < w.ships.slot_count(); ++i)
            if (w.ships.alive_at(i) && w.ships.at(i).state == ShipState::NoRoute)
                out.push_back("ship " + std::to_string(w.ships.id_at(i)) + " " + c.vehicles[w.ships.at(i).vehicles[0]].id);
        return out;
    }
};

const char* title_of(i32 y) {
    switch (y) {
    case 1850:
    case 1852:
    case 1853: return "Iron rails and canal boats";
    case 1905: return "Steam, sail and the first motor buses";
    case 1935: return "Streamliners, electrics and the airfield";
    case 1965: return "Diesels, motorways and the jet age";
    case 1995: return "High speed, container ships and widebodies";
    case 2030: return "The quiet electric age";
    case 2048: return "Maglevs, driverless lorries and the launch field";
    default: return "A busy company";
    }
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 5) {
        std::fprintf(stderr, "usage: showcase <start.wbsave> <year> <out.wbsave> <out.json> [--from-save]\n");
        return 2;
    }
    const bool from_save = argc > 5 && std::strcmp(argv[5], "--from-save") == 0;
    if (argc > 5 && std::strcmp(argv[5], "--summer") == 0) { // a finished game moved to midsummer of its year (no winter openings)
        std::string err0, bytes0;
        ContentPtr content0 = load_content_dir("content", &err0);
        World w0;
        if (content0 == nullptr || !read_file(argv[1], bytes0) || !w0.load_snapshot(reinterpret_cast<const u8*>(bytes0.data()), bytes0.size(), content0, &err0)) {
            std::fprintf(stderr, "the save does not load: %s\n", err0.c_str());
            return 1;
        }
        const i32 y = w0.cal.year;
        if (!w0.execute(cmd::set_calendar_date(y, 120)).ok()) { std::fprintf(stderr, "cannot set the date\n"); return 1; }
        const i64 m0 = w0.companies[0].money;
        for (u32 t = 0; t < 2 * 60 * 30; ++t) w0.step();
        Fleet f0{w0, *content0, {}, {}};
        const std::vector<std::string> st = f0.stuck();
        std::vector<u8> out0;
        w0.save_snapshot(out0);
        if (!write_file(argv[3], out0.data(), out0.size())) return 1;
        std::printf("summer %d: day %d, money %lld -> %lld in two minutes, stuck %zu\n", y, w0.cal.day_of_year(), static_cast<long long>(m0), static_cast<long long>(w0.companies[0].money), st.size());
        for (const std::string& x : st) std::printf("  %s\n", x.c_str());
        return 0;
    }
    const i32 year = std::atoi(argv[2]);
    const std::string tmp = std::string(argv[3]) + ".autopilot";
    if (!from_save) {
        // The Long pace: twelve economy months to a calendar year, so the company has three years of building while
        // the towns stay as the region made them (a region made long before looks old).
        char* args[] = {argv[0], const_cast<char*>("--map"), argv[1], const_cast<char*>("--until"), argv[2], const_cast<char*>("--destinations"), const_cast<char*>("--busy"), const_cast<char*>("6"),
                        const_cast<char*>("--pace"), const_cast<char*>("36000"), const_cast<char*>("--save"), const_cast<char*>(tmp.c_str())};
        const int rc = autopilot_main(12, args);
        if (rc != 0) std::printf("(the autopilot said %d; carrying on)\n", rc);
    }
    std::string err, bytes;
    ContentPtr content = load_content_dir("content", &err);
    World w;
    if (content == nullptr || !read_file(from_save ? argv[1] : tmp.c_str(), bytes) || !w.load_snapshot(reinterpret_cast<const u8*>(bytes.data()), bytes.size(), content, &err)) {
        std::fprintf(stderr, "the autopilot's save does not load: %s\n", err.c_str());
        return 1;
    }
    Fleet f{w, *content, {}, {}};
    w.companies[0].money = 400000000; // buying is not the point here
    f.airports(year);
    f.ship_lines(year);
    // Two rounds: what cannot run where it was put is taken off and tried on another line.
    for (int round = 0; round < 2; ++round) {
        f.fill(year);
        for (u32 t = 0; t < 2400; ++t) w.step(); // let them leave their depots and find their ways
        f.weed();
        f.new_trains.clear();
    }
    // Normal pace, a healthy balance to build with at once.
    int normal = 14400;
    for (const PaceDef& p : content->paces) if (p.id == "normal") normal = p.ticks_per_year;
    w.execute(cmd::set_calendar_pace(normal));
    w.companies[0].money = year < 1900 ? 1500000 : (year < 1950 ? 3000000 : (year < 2000 ? 8000000 : 20000000));
    const i64 money0 = w.companies[0].money;
    // Ten minutes of play (30 ticks a second). Anything that cannot reach its stops after the first two minutes is sold.
    const u32 ten_min = 10 * 60 * 30;
    for (u32 t = 0; t < ten_min; ++t) {
        w.step();
        if (t == 2 * 60 * 30) {
            for (const std::string& s : f.stuck()) f.log.push_back("stuck after 2 min: " + s);
        }
    }
    // Whatever is still stuck after ten minutes goes: a train off the map, a road vehicle or ship into its depot.
    for (u32 i = 0; i < w.trains.slot_count(); ++i) {
        if (!w.trains.alive_at(i)) continue;
        const Train& t = w.trains.at(i);
        if (t.state == TrainState::NoRoute || t.reason == WaitReason::Deadlocked || t.reason == WaitReason::NoRoute) {
            f.log.push_back("taken off at the end: train " + std::to_string(w.trains.id_at(i)));
            w.execute(cmd::remove_train(w.trains.id_at(i)));
        }
    }
    for (u32 i = 0; i < w.road_vehicles.slot_count(); ++i)
        if (w.road_vehicles.alive_at(i) && w.road_vehicles.at(i).state == RoadState::NoRoute) w.execute(cmd::road_vehicle_to_depot(w.road_vehicles.id_at(i), -1));
    for (u32 i = 0; i < w.ships.slot_count(); ++i)
        if (w.ships.alive_at(i) && w.ships.at(i).state == ShipState::NoRoute) w.execute(cmd::ship_to_depot(w.ships.id_at(i)));
    for (u32 t = 0; t < 300; ++t) w.step();
    const std::vector<std::string> still = f.stuck();
    const i64 money1 = w.companies[0].money;
    // Every model of the year: which are on the company's lines.
    f.count();
    std::vector<std::string> absent;
    std::set<std::string> on_sale;
    for (const VehicleType& v : content->vehicles)
        if (v.on_sale(year) && v.role != VehicleRole::Tender && v.role != VehicleRole::Brake) on_sale.insert(model_of(v));
    for (const std::string& m : on_sale) if (!f.present.count(m)) absent.push_back(m);
    std::vector<u8> out;
    w.save_snapshot(out);
    if (!write_file(argv[3], out.data(), out.size())) { std::fprintf(stderr, "cannot write %s\n", argv[3]); return 1; }
    std::remove(tmp.c_str());
    // The view: over the busiest station (most waiting), looking at it from the south-west, close enough to see trains.
    double vx = w.map.width() * 4.0, vy = w.map.height() * 4.0;
    u32 most = 0;
    // Near the biggest town (within 4 km), where the city and the railway are both in the picture.
    i32 bx = w.map.width() / 2, by = w.map.height() / 2;
    {
        u32 pop = 0;
        for (u32 i = 0; i < w.towns.slot_count(); ++i)
            if (w.towns.alive_at(i) && w.towns.at(i).population > pop) { pop = w.towns.at(i).population; bx = w.towns.at(i).cx; by = w.towns.at(i).cy; }
    }
    for (u32 i = 0; i < w.stations.slot_count(); ++i) {
        if (!w.stations.alive_at(i)) continue;
        const Station& st = w.stations.at(i);
        if (st.tiles.empty()) continue;
        u32 waiting = 0;
        for (const StationCargo& sc : st.cargo) waiting += sc.waiting;
        u32 trains_here = 0;
        for (u32 li = 0; li < w.lines.slot_count(); ++li)
            if (w.lines.alive_at(li)) for (const LineStop& s : w.lines.at(li).stops) trains_here += s.station == w.stations.id_at(i) ? 1u : 0u;
        const i32 tx = w.map.tile_x(st.tiles[0]), ty = w.map.tile_y(st.tiles[0]);
        const bool near_city = std::max(std::abs(tx - bx), std::abs(ty - by)) < 500;
        const u32 score = waiting + 500 * trains_here + (near_city ? 100000u : 0u);
        if (score <= most) continue;
        most = score;
        double sx = 0, sy = 0;
        for (const u32 t : st.tiles) { sx += w.map.tile_x(t); sy += w.map.tile_y(t); }
        vx = sx * 8.0 / static_cast<double>(st.tiles.size()) + 4.0;
        vy = sy * 8.0 / static_cast<double>(st.tiles.size()) + 4.0;
    }
    if (most < 100000u) { vx = bx * 8.0 + 4.0; vy = by * 8.0 + 4.0; } // no station near the biggest town: its centre
    u32 n_tr = 0, n_rv = 0, n_sh = 0, n_ac = 0, n_ln = 0;
    for (u32 i = 0; i < w.trains.slot_count(); ++i) n_tr += w.trains.alive_at(i) ? 1u : 0u;
    for (u32 i = 0; i < w.road_vehicles.slot_count(); ++i) n_rv += w.road_vehicles.alive_at(i) ? 1u : 0u;
    for (u32 i = 0; i < w.ships.slot_count(); ++i) n_sh += w.ships.alive_at(i) ? 1u : 0u;
    for (u32 i = 0; i < w.aircraft.slot_count(); ++i) n_ac += w.aircraft.alive_at(i) ? 1u : 0u;
    for (u32 i = 0; i < w.lines.slot_count(); ++i) n_ln += w.lines.alive_at(i) ? 1u : 0u;
    // Places worth filming (map metres): the busiest station, the biggest town's centre, an airport, a quay, a lock,
    // the middle of the busiest rail line's run, a motorway near the biggest town.
    struct Place { std::string what; double x, y; };
    std::vector<Place> places;
    places.push_back({"the busiest station", vx, vy});
    {
        u32 big = kNoId, pop = 0;
        for (u32 i = 0; i < w.towns.slot_count(); ++i)
            if (w.towns.alive_at(i) && w.towns.at(i).population > pop) { pop = w.towns.at(i).population; big = i; }
        if (big != kNoId) {
            const Town& t = w.towns.at(big);
            places.push_back({"the centre of " + t.name + " (" + std::to_string(t.population) + " people): streets, buses, lorries", t.cx * 8.0 + 4, t.cy * 8.0 + 4});
            // The nearest motorway tile to it.
            if (year >= 1960) {
                i64 bd = -1; i32 mx = 0, my = 0;
                for (i32 y = std::max(0, t.cy - 400); y < std::min(w.map.height(), t.cy + 400); y += 2)
                    for (i32 x = std::max(0, t.cx - 400); x < std::min(w.map.width(), t.cx + 400); x += 2)
                        if (road_class(w.map.tile(x, y).road) == kRoadMotorway) {
                            const i64 d = static_cast<i64>(x - t.cx) * (x - t.cx) + static_cast<i64>(y - t.cy) * (y - t.cy);
                            if (bd < 0 || d < bd) { bd = d; mx = x; my = y; }
                        }
                if (bd >= 0) places.push_back({"a motorway near " + t.name, mx * 8.0 + 4, my * 8.0 + 4});
            }
        }
    }
    for (u32 i = 0; i < w.stations.slot_count(); ++i) {
        if (!w.stations.alive_at(i)) continue;
        for (const StationPart& part : w.stations.at(i).parts) {
            const bool air = part.kind == kPartAirport, quay = part.kind == kPartQuay;
            if (!air && !quay) continue;
            const std::string what = air ? "an airport: " + w.stations.at(i).name : "a quay: " + w.stations.at(i).name;
            bool have = false;
            for (const Place& p : places) have = have || p.what.rfind(air ? "an airport" : "a quay", 0) == 0;
            if (!have) places.push_back({what, (part.x0 + part.w / 2.0) * 8.0, (part.y0 + part.h / 2.0) * 8.0});
        }
    }
    if (!w.locks.empty()) places.push_back({"a canal lock", w.locks[0].x * 8.0 + 4, w.locks[0].y * 8.0 + 4});
    {   // the middle of the line with most trains: trains at speed between its stations
        u32 best = kNoId; int most_tr = 0;
        for (u32 li = 0; li < w.lines.slot_count(); ++li) {
            if (!w.lines.alive_at(li) || w.lines.at(li).mode != kModeRail || w.lines.at(li).stops.size() < 2) continue;
            const int n = f.trains_on(w.lines.id_at(li));
            if (n > most_tr) { most_tr = n; best = li; }
        }
        if (best != kNoId) {
            const Line& l = w.lines.at(best);
            const Station* a = w.stations.get(l.stops[0].station);
            const Station* b = w.stations.get(l.stops[1].station);
            if (a != nullptr && b != nullptr && !a->tiles.empty() && !b->tiles.empty())
                places.push_back({"trains at speed on " + l.name + " (" + std::to_string(most_tr) + " trains), halfway between its stations",
                                  (w.map.tile_x(a->tiles[0]) + w.map.tile_x(b->tiles[0])) * 4.0 + 4, (w.map.tile_y(a->tiles[0]) + w.map.tile_y(b->tiles[0])) * 4.0 + 4});
        }
    }
    std::FILE* j = std::fopen(argv[4], "w");
    if (j == nullptr) return 1;
    std::string save_name = argv[3];
    if (const std::size_t s = save_name.find_last_of("/\\"); s != std::string::npos) save_name = save_name.substr(s + 1);
    std::string pic = save_name.substr(0, save_name.rfind('.')) + ".jpg";
    std::fprintf(j, "{\n  \"year\": %d,\n  \"title\": \"%d \\u00b7 %s\",\n  \"save\": \"%s\",\n  \"picture\": \"%s\",\n", year, year, title_of(year), save_name.c_str(), pic.c_str());
    std::fprintf(j, "  \"view\": {\"x\": %.1f, \"y\": %.1f, \"bearing\": 30.0, \"pitch\": 40.0, \"dist\": 640.0},\n", vx, vy);
    std::fprintf(j, "  \"places\": [\n");
    for (std::size_t i = 0; i < places.size(); ++i) {
        std::string what = places[i].what;
        for (char& ch : what) if (ch == '"') ch = '\'';
        std::fprintf(j, "    {\"what\": \"%s\", \"x\": %.0f, \"y\": %.0f}%s\n", what.c_str(), places[i].x, places[i].y, i + 1 < places.size() ? "," : "");
    }
    std::fprintf(j, "  ],\n");
    std::fprintf(j, "  \"trains\": %u, \"road_vehicles\": %u, \"ships\": %u, \"aircraft\": %u, \"lines\": %u, \"models\": %zu, \"models_missing\": %zu\n}\n", n_tr, n_rv, n_sh,
                 n_ac, n_ln, f.present.size(), absent.size());
    std::fclose(j);
    std::printf("showcase %d: %u trains, %u road vehicles, %u ships, %u aircraft, %u lines; money %lld -> %lld in ten minutes; view (%.0f, %.0f)\n", year, n_tr, n_rv, n_sh, n_ac, n_ln,
                static_cast<long long>(money0), static_cast<long long>(money1), vx, vy);
    for (const std::string& s : f.log) std::printf("  %s\n", s.c_str());
    std::printf("stuck at the end: %zu\n", still.size());
    for (const std::string& s : still) std::printf("  %s\n", s.c_str());
    std::printf("models of %d on sale: %zu; on the company's lines: %zu; missing: %zu\n", year, on_sale.size(), on_sale.size() - absent.size(), absent.size());
    for (const std::string& m : absent) std::printf("  missing: %s\n", m.c_str());
    return 0;
}
