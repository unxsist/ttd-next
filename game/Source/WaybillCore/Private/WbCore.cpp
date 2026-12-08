// The game's door to the core: wbg::Core over wb::Sim and wb::present. Copies everything into plain structs.
#include "WbCore.h"

#include <cstdio>
#include <type_traits>

#include "wb/wb.h"
#include "wb/testhooks.h"     // step 3: the scripts' test hooks
#include "tests/save_m11_fixture.h"     // step 3: smoke_age2 loads the M11 fixture
#include "tests/save_age2gate_fixture.h"     // step 4a: smoke_age3 loads the second age's gate
#include "tests/save_jam_fixture.h"     // s3d-c: smoke_demand_jam loads the newcomer's jam

// 1c: 1 once the core's signals are implemented (core/src/signals.cpp and friends, branch day-signals-core); until then
// the signal functions answer "none" and signal commands are refused plainly.
#ifndef WBG_SIGNALS_IMPL
#define WBG_SIGNALS_IMPL 1
#endif

namespace wbg
{
	struct Core::Impl
	{
		wb::Sim sim;
		std::unique_ptr<Core> ghost;   // the preview's state (a copy of sim with the previewed command applied)
		bool world_towns = true, world_rivers = true;   // world: the map maker's options for the next new_game
		bool world_fields = true;                       // fields: with towns
		bool world_camps = false;                       // 2a: camps, and the map starts as a game
		bool world_mines = false;                       // 2b: pits and mines, and the first age's rules
		bool world_works = false;                       // 3b: works on the map (rule 25)
		bool world_demand = false;                      // 3d: towns ask (rule 28)
		// world-game's drawing test (debug_fake_world): per tile kind 0 none, 1 river, 2 road, 3 house
		struct Fake { u8 kind = 0, links = 0, out = 0xFF, facing = 1, hkind = 0, variant = 0, rocks = 0; bool rapid = false; u32 town = 0; };
		std::vector<Fake> fake;
		std::vector<Town> fake_towns;
		bool fake_on = false;
		const Fake* fk(i32 x, i32 y) const { return fake.empty() || x < 0 || y < 0 || x >= sim.width() || y >= sim.height() ? nullptr : &fake[size_t(y) * sim.width() + x]; }
	};

	namespace
	{
		wb::TileXY T(i32 x, i32 y) { return wb::TileXY{ x, y }; }

		Bridge Copy(const wb::Bridge& b)
		{
			Bridge o;
			o.id = b.id; o.ax = b.a.x; o.ay = b.a.y; o.bx = b.b.x; o.by = b.b.y; o.axis = u8(b.axis); o.deck = b.deck; o.ramp_a = b.ramp_a; o.ramp_b = b.ramp_b;
			o.kind = u8(b.kind);     // step 3
			return o;
		}
		Tunnel Copy(const wb::Tunnel& t)
		{
			Tunnel o;
			o.id = t.id; o.ax = t.a.x; o.ay = t.a.y; o.bx = t.b.x; o.by = t.b.y; o.axis = u8(t.axis); o.level = t.level;
			return o;
		}

		DepotView CopyDepot(const wb::Depot& d)
		{
			DepotView o;
			o.id = d.id; o.x = d.tile.x; o.y = d.tile.y; o.exit = u8(d.exit);
			return o;
		}

		PlatformView CopyPlatform(const wb::present::PlatformView& p)
		{
			PlatformView o;
			o.x = p.tile.x; o.y = p.tile.y; o.station = p.station; o.axis = u8(p.axis); o.z = p.z; o.foundation = p.foundation;
			o.end_back = p.end_back; o.end_front = p.end_front; o.side_lo = p.side_lo; o.side_hi = p.side_hi;
			o.row = p.row; o.rows = p.rows; o.pos = p.pos; o.length = p.length;
			return o;
		}

		StationView CopyStation(const wb::present::StationView& v)
		{
			StationView o;
			o.id = v.id; o.name = v.name; o.lo_x = v.lo.x; o.lo_y = v.lo.y; o.hi_x = v.hi.x; o.hi_y = v.hi.y;
			o.sign_x = v.sign_x; o.sign_y = v.sign_y; o.sign_z = v.sign_z;
			for (const wb::present::PlatformView& p : v.tiles) { o.tiles.push_back(CopyPlatform(p)); }
			return o;
		}

		TrainInfo CopyTrain(const wb::TrainInfo& t)
		{
			TrainInfo o;
			o.id = t.id;
			for (wb::VehicleKind k : t.vehicles) { o.vehicles.push_back(VehicleKind(u8(k))); }
			o.has_engine = t.has_engine; o.stopped = t.stopped; o.standing = t.standing; o.lost = t.lost;
			o.depot = t.depot; o.depot_moving = t.depot_moving; o.current_order = t.current_order; o.order_count = t.order_count;
			o.stops = t.stops; o.top_speed_kmh = t.top_speed_kmh; o.power_kw = t.power_kw; o.weight_t = t.weight_t; o.value = t.value;
			o.status = TrainStatus(u8(t.status.key)); o.status_station = t.status.station; o.status_depot = t.status.depot;
			o.crawling = t.crawling;     // 2b
			return o;
		}

		Result Copy(const wb::Outcome& c)
		{
			Result r;
			r.ok = c.ok;
			r.reason = i32(c.reason);
			r.text = wb::reason_text(c.reason);
			r.key = wb::reason_key(c.reason);
			r.price.track = c.price.track; r.price.foundation = c.price.foundation; r.price.trees = c.price.trees; r.price.land = c.price.land;
			r.price.bridge = c.price.bridge; r.price.tunnel = c.price.tunnel; r.price.removal = c.price.removal;
			for (const wb::PieceAt& p : c.pieces_added) { r.pieces_added.push_back(PieceRef{ p.tile.x, p.tile.y, u8(p.piece), 0 }); }
			for (const wb::PieceAt& p : c.pieces_removed) { r.pieces_removed.push_back(PieceRef{ p.tile.x, p.tile.y, u8(p.piece), 0 }); }
			for (const wb::PieceRefusal& p : c.pieces_refused) { r.pieces_refused.push_back(PieceRef{ p.tile.x, p.tile.y, u8(p.piece), i32(p.reason) }); }
			for (const wb::PointMove& p : c.points_moved) { r.points_moved.push_back(PointMove{ p.point.x, p.point.y, p.from, p.to }); }
			for (const wb::PointRefusal& p : c.points_refused) { r.points_refused.push_back(PointRefusal{ p.point.x, p.point.y, i32(p.reason) }); }
			for (const wb::TileXY& t : c.trees_cleared) { r.trees_cleared.push_back(TileRef{ t.x, t.y }); }
			for (const wb::TileXY& t : c.foundations_added) { r.foundations_added.push_back(TileRef{ t.x, t.y }); }
			for (const wb::TileXY& t : c.tiles_changed) { r.tiles_changed.push_back(TileRef{ t.x, t.y }); }
			for (const wb::TileXY& t : c.tiles_refused) { r.tiles_refused.push_back(TileRef{ t.x, t.y }); }
			for (const wb::Bridge& b : c.bridges_added) { r.bridges_added.push_back(Copy(b)); }
			for (const wb::Bridge& b : c.bridges_removed) { r.bridges_removed.push_back(Copy(b)); }
			for (const wb::Tunnel& t : c.tunnels_added) { r.tunnels_added.push_back(Copy(t)); }
			for (const wb::Tunnel& t : c.tunnels_removed) { r.tunnels_removed.push_back(Copy(t)); }
			r.trains_added = c.trains_added;
			r.trains_removed = c.trains_removed;
			r.price.station = c.price.station; r.price.depot = c.price.depot; r.price.vehicles = c.price.vehicles;
			for (const wb::PieceAt& p : c.platforms_added) { r.platforms_added.push_back(PieceRef{ p.tile.x, p.tile.y, u8(p.piece), 0 }); }
			for (const wb::PieceAt& p : c.platforms_removed) { r.platforms_removed.push_back(PieceRef{ p.tile.x, p.tile.y, u8(p.piece), 0 }); }
			for (const wb::Depot& d : c.depots_added) { r.depots_added.push_back(CopyDepot(d)); }
			for (const wb::Depot& d : c.depots_removed) { r.depots_removed.push_back(CopyDepot(d)); }
			for (const wb::Station& st : c.stations_added) { r.stations_added.push_back(Station{ st.id, st.name }); }
			for (const wb::Station& st : c.stations_removed) { r.stations_removed.push_back(Station{ st.id, st.name }); }
			r.station = c.station;
			r.train = c.train;
			// world
			r.price.rocks = c.price.rocks;
			r.price.fields = c.price.fields;
			r.price.signals = c.price.signals;     // 1c
			for (const wb::SignalAt& a : c.signals_added) { r.signals_added.push_back(SignalAt{ a.tile.x, a.tile.y, u8(a.piece), SignalKind(u8(a.kind)), u8(a.facing) }); }
			for (const wb::SignalAt& a : c.signals_removed) { r.signals_removed.push_back(SignalAt{ a.tile.x, a.tile.y, u8(a.piece), SignalKind(u8(a.kind)), u8(a.facing) }); }
			for (const wb::TileXY& t : c.fields_cleared) { r.fields_cleared.push_back(TileRef{ t.x, t.y }); }
			for (const wb::TileXY& t : c.rocks_cleared) { r.rocks_cleared.push_back(TileRef{ t.x, t.y }); }
			for (const wb::PieceAt& p : c.crossings_added) { r.crossings_added.push_back(TileRef{ p.tile.x, p.tile.y }); }
			for (const wb::PieceAt& p : c.crossings_removed) { r.crossings_removed.push_back(TileRef{ p.tile.x, p.tile.y }); }
			// 2a
			for (const wb::GoodAmount& g : c.cost) { r.cost.push_back(GoodCount{ u8(g.good), g.amount }); }
			for (const wb::GoodShort& g : c.missing) { r.missing.push_back(GoodShort{ u8(g.good), g.need, g.have }); }
			r.locked_by = c.locked_by;
			for (const wb::WorksAt& w : c.works_added) { r.works_added.push_back(WorksAt{ w.id, u8(w.kind), w.tile.x, w.tile.y, w.w, w.h, w.rotated }); }
			for (const wb::WorksAt& w : c.works_removed) { r.works_removed.push_back(WorksAt{ w.id, u8(w.kind), w.tile.x, w.tile.y, w.w, w.h, w.rotated }); }
			return r;
		}

		wb::Command ToCommand(const Cmd& c)
		{
			switch (c.kind)
			{
			case CmdKind::Raise:
			case CmdKind::Lower:
			{
				wb::Terraform t;
				t.dir = c.kind == CmdKind::Raise ? 1 : -1;
				for (const TileRef& p : c.points) { t.points.push_back(wb::PointXY{ p.x, p.y }); }
				if (t.points.empty()) { t.points.push_back(wb::PointXY{ c.x, c.y }); }
				return t;
			}
			case CmdKind::BuildTrack: return wb::BuildTrack{ T(c.x, c.y), wb::Piece(c.piece), T(c.x1, c.y1) };
			case CmdKind::RemoveTrack: return wb::RemoveTrack{ T(c.x, c.y), wb::Piece(c.piece), T(c.x1, c.y1) };
			case CmdKind::BuildBridge: return wb::BuildBridge{ T(c.x, c.y), T(c.x1, c.y1), c.bridge_kind == 2 ? wb::BridgeKind::Concrete : c.bridge_kind == 1 ? wb::BridgeKind::Viaduct : wb::BridgeKind::Girder };     // step 3: its kind
			case CmdKind::RemoveBridge: return wb::RemoveBridge{ T(c.x, c.y) };
			case CmdKind::BuildTunnel: return wb::BuildTunnel{ T(c.x, c.y) };
			case CmdKind::RemoveTunnel: return wb::RemoveTunnel{ T(c.x, c.y) };
			case CmdKind::PlaceTrain: return wb::PlaceTrain{ T(c.x, c.y), wb::Piece(c.piece), c.reverse };
			case CmdKind::RemoveTrain: return wb::RemoveTrain{ c.id };
			case CmdKind::BuildStation: return wb::BuildStation{ T(c.x, c.y), T(c.x1, c.y1), wb::Axis(c.dir & 1) };
			case CmdKind::RemoveStation: return wb::RemoveStation{ T(c.x, c.y), T(c.x1, c.y1) };
			case CmdKind::BuildDepot: return wb::BuildDepot{ T(c.x, c.y), wb::Edge(c.dir & 3) };
			case CmdKind::RemoveDepot: return wb::RemoveDepot{ T(c.x, c.y) };
			case CmdKind::RenameStation: return wb::RenameStation{ c.id, c.text };
			case CmdKind::BuyVehicle: return wb::BuyVehicle{ c.id, wb::VehicleKind(u8(c.target)) };
			case CmdKind::SellVehicle: return wb::SellVehicle{ c.id, c.flag };
			case CmdKind::CloneTrain: return wb::CloneTrain{ c.id, c.target };
			case CmdKind::StartStopTrain: return wb::StartStopTrain{ c.id, c.flag };
			case CmdKind::TurnRound: return wb::TurnRound{ c.id };
			case CmdKind::SendToDepot: return wb::SendToDepot{ c.id };
			case CmdKind::AddOrder: return wb::AddOrder{ c.id, c.index, c.flag ? wb::OrderKind::Depot : wb::OrderKind::Station, c.target };
			case CmdKind::RemoveOrder: return wb::RemoveOrder{ c.id, c.index };
			case CmdKind::SkipOrder: return wb::SkipOrder{ c.id, c.index };
			case CmdKind::SetOrderNonStop: return wb::SetOrderNonStop{ c.id, c.index, c.flag };
			// 1c
			case CmdKind::BuildSignal: return wb::BuildSignal{ T(c.x, c.y), wb::Piece(c.piece), wb::SignalKind(c.sig_kind), wb::SignalFacing(c.dir & 3 ? c.dir & 3 : 1) };
			case CmdKind::BuildSignals: return wb::BuildSignals{ T(c.x, c.y), wb::Piece(c.piece), T(c.x1, c.y1), wb::SignalKind(c.sig_kind), wb::SignalFacing(c.dir & 3 ? c.dir & 3 : 1), c.index > 0 ? c.index : 4 };
			case CmdKind::RemoveSignal: return wb::RemoveSignal{ T(c.x, c.y), wb::Piece(c.piece) };
			case CmdKind::RemoveSignals: return wb::RemoveSignals{ T(c.x, c.y), wb::Piece(c.piece), T(c.x1, c.y1) };
			case CmdKind::PlaceSuggested: return wb::PlaceSuggested{ T(c.x, c.y) };
			// 2a
			case CmdKind::PlaceWorks: return wb::BuildWorks{ T(c.x, c.y), wb::WorksKind(u8(c.target)), (c.dir & 1) != 0 };
			case CmdKind::RemoveWorks: return wb::RemoveWorks{ T(c.x, c.y) };
			case CmdKind::SetFullLoad: return wb::SetOrderFullLoad{ c.id, c.index, c.flag };
			case CmdKind::SelectResearch: return wb::SelectNode{ u32(c.index < 0 ? 0 : c.index) };
			case CmdKind::SetSandbox: return wb::SetSandbox{ c.flag };
			}
			return wb::Undo{};
		}
	}

	Core::Core() : impl(new Impl()) {}
	Core::~Core() = default;

	void Core::new_game(u64 seed, i32 w, i32 h)
	{
		// world: the options set_world_options gave (both off: exactly the map of 1a and 1b)
		wb::MapOptions mo;
		mo.towns = impl->world_towns;
		mo.rivers = impl->world_rivers;
		mo.fields = impl->world_fields;
		mo.camps = impl->world_camps;     // 2a
		mo.mines = impl->world_camps && impl->world_mines;     // 2b
		mo.works = mo.mines && impl->world_works;     // 3b
		mo.demand = mo.works && impl->world_demand;     // 3d
		impl->sim.new_game(seed, w, h, mo);
		if (impl->fake_on) { debug_fake_world(true); }
	}
	void Core::step() { impl->sim.step(); }
	u64 Core::tick() const { return impl->sim.tick(); }
	u64 Core::hash() const { return impl->sim.state_hash(); }
	std::vector<u8> Core::save() const { return impl->sim.save(); }
	bool Core::load(const std::vector<u8>& bytes) { return impl->sim.load(bytes); }

	i32 Core::width() const { return impl->sim.width(); }
	i32 Core::height() const { return impl->sim.height(); }
	i32 Core::point(i32 x, i32 y) const
	{
		const i32 w = impl->sim.width(), h = impl->sim.height();
		x = x < 0 ? 0 : x > w ? w : x;
		y = y < 0 ? 0 : y > h ? h : y;
		return impl->sim.point_height(wb::PointXY{ x, y });
	}

	Tile Core::tile(i32 x, i32 y) const
	{
		Tile o;
		if (!impl->sim.in_map(T(x, y))) { return o; }
		const wb::TileInfo t = impl->sim.tile(T(x, y));
		o.pieces = t.pieces;
		o.trees = t.trees;
		o.tree_kind = u8(t.tree_kind);
		o.water = t.kind == wb::TileKind::Water;
		// world: land beside a river is shore for the core; the game draws a lake's water only on a lake's shore
		o.shore = t.shore && (!t.shore_river || point(x, y) == 0 || point(x + 1, y) == 0 || point(x, y + 1) == 0 || point(x + 1, y + 1) == 0);
		o.river_bank = t.shore_river;
		o.bridge_head = t.kind == wb::TileKind::BridgeHead;
		o.tunnel_mouth = t.kind == wb::TileKind::TunnelMouth;
		o.foundation = t.foundation;
		o.under_bridge = t.bridge_over[0] != 0 || t.bridge_over[1] != 0;
		o.structure = t.structure;
		o.station = t.kind == wb::TileKind::Station ? t.structure : 0;
		o.depot = t.kind == wb::TileKind::Depot ? t.structure : 0;
		if (t.kind == wb::TileKind::Works) { o.works = t.structure; o.trees = 0; }     // 2a: nothing grows through a works
		// world
		o.river = t.kind == wb::TileKind::River;
		o.road = t.kind == wb::TileKind::Road || t.road.crossing;
		o.house = t.kind == wb::TileKind::House;
		o.rocks = t.rocks;
		o.field = t.field.field ? u8(u8(t.field.crop) + 1) : 0;
		o.town = o.house ? t.house.town : o.road ? t.road.town : 0;
		if (const Impl::Fake* f = impl->fk(x, y))
		{
			if (f->kind) { o.river = f->kind == 1; o.road = f->kind == 2; o.house = f->kind == 3; o.trees = 0; o.town = f->town; o.field = 0; }
			if (f->rocks) { o.rocks = f->rocks; o.trees = 0; }
		}
		return o;
	}

	u64 Core::revision() const { return impl->sim.revision(); }

	Changes Core::changed_since(u64 rev) const
	{
		const wb::Changes c = impl->sim.changed_since(rev);
		Changes o;
		o.revision = c.revision;
		o.all = c.all;
		for (const wb::TileXY& t : c.tiles) { o.tiles.push_back(TileRef{ t.x, t.y }); }
		return o;
	}

	std::vector<Bridge> Core::bridges() const
	{
		std::vector<Bridge> o;
		for (const wb::Bridge& b : impl->sim.bridges()) { if (b.id != 0) { o.push_back(Copy(b)); } }
		return o;
	}

	std::vector<Tunnel> Core::tunnels() const
	{
		std::vector<Tunnel> o;
		for (const wb::Tunnel& t : impl->sim.tunnels()) { if (t.id != 0) { o.push_back(Copy(t)); } }
		return o;
	}

	BridgeView Core::bridge_view(u32 id) const
	{
		BridgeView o;
		const wb::Bridge* b = impl->sim.bridge(id);
		if (!b) { return o; }
		const wb::present::BridgeView v = wb::present::bridge_view(impl->sim, *b);
		o.id = v.id; o.axis = u8(v.axis); o.deck_z = v.deck_z;
		for (int i = 0; i < 2; ++i)
		{
			o.heads[i].x = v.heads[i].tile.x; o.heads[i].y = v.heads[i].tile.y; o.heads[i].ramp = v.heads[i].ramp;
			o.heads[i].toward_span = u8(v.heads[i].toward_span); o.heads[i].z_outer = v.heads[i].z_outer;
		}
		for (const wb::present::BridgeSpanView& s : v.span) { o.span.push_back(BridgeSpanView{ s.tile.x, s.tile.y, s.ground_low, s.ground_high, s.water }); }
		o.kind = u8(b->kind);     // step 3
		if (b->kind == wb::BridgeKind::Viaduct || b->kind == wb::BridgeKind::Concrete)     /* step 4a */ { for (const wb::TileXY& t : wb::viaduct_piers(impl->sim, id)) { o.piers.push_back({ t.x, t.y }); } }
		return o;
	}

	TunnelView Core::tunnel_view(u32 id) const
	{
		TunnelView o;
		const wb::Tunnel* t = impl->sim.tunnel(id);
		if (!t) { return o; }
		const wb::present::TunnelView v = wb::present::tunnel_view(impl->sim, *t);
		o.id = v.id; o.axis = u8(v.axis); o.length = v.length;
		for (int i = 0; i < 2; ++i) { o.portals[i] = TunnelPortalView{ v.portals[i].tile.x, v.portals[i].tile.y, u8(v.portals[i].facing), v.portals[i].z }; }
		return o;
	}

	std::vector<u32> Core::trains_on_tile(i32 x, i32 y) const { return impl->sim.trains_on_tile(T(x, y)); }

	namespace
	{
		/** 1c: a signal command while the core has no signals yet: refused plainly. */
		bool NoSignals(const Cmd& c, Result& out)
		{
			if (u8(c.kind) < u8(CmdKind::BuildSignal) || Core::has_signals()) { return false; }
			out = Result(); out.ok = false; out.text = "Signals are not in this build yet."; out.key = "no_signals";
			return true;
		}
	}

	Result Core::test(const Cmd& cmd) const { Result r; if (NoSignals(cmd, r)) { return r; } return Copy(impl->sim.test(ToCommand(cmd))); }
	Result Core::preview(const Cmd& cmd)
	{
		if (!impl->ghost) { impl->ghost.reset(new Core()); }
		impl->ghost->impl->sim = impl->sim;
		Result r;
		if (NoSignals(cmd, r)) { return r; }
		return Copy(impl->ghost->impl->sim.exec(ToCommand(cmd)));
	}
	const Core& Core::preview_core() const
	{
		if (!impl->ghost) { const_cast<Core*>(this)->impl->ghost.reset(new Core()); }
		return *impl->ghost;
	}
	Result Core::exec(const Cmd& cmd) { Result r; if (NoSignals(cmd, r)) { return r; } return Copy(impl->sim.exec(ToCommand(cmd))); }
	Result Core::undo() { return Copy(impl->sim.undo()); }
	Result Core::redo() { return Copy(impl->sim.redo()); }
	bool Core::can_undo() const { return impl->sim.can_undo(); }
	bool Core::can_redo() const { return impl->sim.can_redo(); }

	u8 Core::drag_piece(i32 sx, i32 sy, i32 fx, i32 fy, i32 ex, i32 ey) const { return u8(wb::track_drag_piece(T(sx, sy), fx, fy, T(ex, ey))); }

	void Core::tile_parts(i32 x, i32 y, std::vector<Part>& out) const
	{
		thread_local std::vector<wb::present::Part> tmp;
		tmp.clear();
		wb::present::track_parts(impl->sim, T(x, y), tmp);
		for (const wb::present::Part& p : tmp)
		{
			Part o;
			o.kind = PartKind(u8(p.kind)); o.piece = u8(p.piece); o.x = p.x; o.y = p.y; o.z0 = p.z0; o.z1 = p.z1;
			o.yaw_deg = p.yaw_deg; o.pitch_deg = p.pitch_deg; o.length = p.length;
			out.push_back(o);
		}
	}

	std::vector<Train> Core::trains(float alpha) const
	{
		std::vector<Train> o;
		for (const wb::present::TrainView& v : wb::present::train_views(impl->sim, alpha))
		{
#if WBG_SIGNALS_IMPL
			if (wb::train_wrecked(impl->sim, v.id)) { continue; }     // 1c: wrecks are drawn as wrecks (wrecks())
#endif
			Train t;
			t.id = v.id;
			t.speed_tiles_per_s = v.speed_tiles_per_s;
			if (!v.line.empty()) { t.head_x = v.line.back().tile.x; t.head_y = v.line.back().tile.y; }
			t.depot = v.depot;
			for (const wb::present::VehiclePose& p : v.vehicles) { t.vehicles.push_back(Vehicle{ VehicleKind(u8(p.kind)), p.x, p.y, p.z, p.yaw_deg, p.pitch_deg, p.in_depot, p.travelled }); }
			o.push_back(std::move(t));
		}
		return o;
	}

	i32 Core::train_count() const { return i32(impl->sim.trains().size()); }

	void Core::set_allow_90(bool allow)
	{
		wb::Settings s = impl->sim.settings();
		if (s.allow_90 == allow) { return; }
		s.allow_90 = allow;
		impl->sim.exec(wb::SetSettings{ s });
	}
	bool Core::allow_90() const { return impl->sim.settings().allow_90; }
	void Core::set_adjust_land(bool on)
	{
		wb::Settings s = impl->sim.settings();
		if (s.adjust_land == on) { return; }
		s.adjust_land = on;
		impl->sim.exec(wb::SetSettings{ s });
	}
	bool Core::adjust_land() const { return impl->sim.settings().adjust_land; }

	// ---- 1b ----
	std::vector<Station> Core::stations() const
	{
		std::vector<Station> o;
		for (const wb::Station& st : impl->sim.stations()) { if (st.id != 0) { o.push_back(Station{ st.id, st.name }); } }
		return o;
	}
	StationView Core::station_view(u32 id) const
	{
		if (!impl->sim.station(id)) { return StationView(); }
		return CopyStation(wb::present::station_view(impl->sim, id));
	}
	std::vector<StationView> Core::station_views() const
	{
		std::vector<StationView> o;
		for (const wb::present::StationView& v : wb::present::station_views(impl->sim)) { o.push_back(CopyStation(v)); }
		return o;
	}
	u32 Core::station_at(i32 x, i32 y) const { return impl->sim.in_map(T(x, y)) ? impl->sim.station_at(T(x, y)) : 0; }
	PlatformView Core::platform(i32 x, i32 y) const
	{
		if (!impl->sim.in_map(T(x, y)) || impl->sim.station_at(T(x, y)) == 0) { return PlatformView(); }
		return CopyPlatform(wb::present::platform_view(impl->sim, T(x, y)));
	}
	std::vector<DepotView> Core::depots() const
	{
		std::vector<DepotView> o;
		for (const wb::Depot& d : impl->sim.depots()) { if (d.id != 0) { o.push_back(depot_view(d.id)); } }
		return o;
	}
	DepotView Core::depot_view(u32 id) const
	{
		const wb::Depot* d = impl->sim.depot(id);
		if (!d) { return DepotView(); }
		const wb::present::DepotView v = wb::present::depot_view(impl->sim, *d);
		DepotView o;
		o.id = v.id; o.x = v.tile.x; o.y = v.tile.y; o.exit = u8(v.exit); o.yaw_deg = v.yaw_deg; o.z = v.z; o.foundation = v.foundation; o.trains_inside = v.trains_inside;
		return o;
	}
	u32 Core::depot_at(i32 x, i32 y) const { return impl->sim.in_map(T(x, y)) ? impl->sim.depot_at(T(x, y)) : 0; }
	std::vector<u32> Core::trains_in_depot(u32 depot) const { return impl->sim.trains_in_depot(depot); }
	std::vector<TrainInfo> Core::train_infos() const
	{
		std::vector<TrainInfo> o;
		for (const wb::TrainInfo& t : impl->sim.trains()) { o.push_back(CopyTrain(t)); }
		return o;
	}
	TrainInfo Core::train(u32 id) const { return CopyTrain(impl->sim.train(id)); }
	std::vector<Order> Core::orders(u32 train) const
	{
		std::vector<Order> o;
		for (const wb::Order& x : impl->sim.orders(train)) { o.push_back(Order{ OrderKind(u8(x.kind)), x.target, x.non_stop, x.full_load }); }
		return o;
	}
	std::vector<u32> Core::trains_calling_at(u32 station) const { return impl->sim.trains_calling_at(station); }
	const std::vector<VehicleModel>& Core::vehicle_models()
	{
		static std::vector<VehicleModel> List;
		if (List.empty())
		{
			for (const wb::VehicleModel& m : wb::vehicle_models())
			{
				List.push_back(VehicleModel{ VehicleKind(u8(m.kind)), m.key, m.name, m.engine, m.price, m.top_speed_kmh, m.power_kw, m.weight_t });
			}
		}
		return List;
	}
	void Core::set_stop_only_where_ordered(bool on)
	{
		wb::Settings s = impl->sim.settings();
		if (s.stop_only_where_ordered == on) { return; }
		s.stop_only_where_ordered = on;
		impl->sim.exec(wb::SetSettings{ s });
	}
	bool Core::stop_only_where_ordered() const { return impl->sim.settings().stop_only_where_ordered; }

	// ---- 1c: signals ----
#if WBG_SIGNALS_IMPL
	namespace
	{
		SignalAt CopySig(const wb::SignalAt& a) { return SignalAt{ a.tile.x, a.tile.y, u8(a.piece), SignalKind(u8(a.kind)), u8(a.facing) }; }
	}
	bool Core::has_signals() { return true; }
	std::vector<SignalView> Core::signal_views() const
	{
		std::vector<SignalView> o;
		for (const wb::present::SignalView& v : wb::present::signal_views(impl->sim))
		{
			SignalView w;
			w.x = v.tile.x; w.y = v.tile.y; w.piece = u8(v.piece); w.kind = SignalKind(u8(v.kind));
			w.backward = v.backward; w.two_way = v.two_way; w.green = v.aspect == wb::Aspect::Green; w.train = v.train;
			w.px = v.x; w.py = v.y; w.pz = v.z; w.yaw_deg = v.yaw_deg;
			o.push_back(w);
		}
		return o;
	}
	std::vector<SignalAt> Core::signals() const { std::vector<SignalAt> o; for (const wb::SignalAt& a : wb::signals(impl->sim)) { o.push_back(CopySig(a)); } return o; }
	std::vector<SignalAt> Core::signals_on(i32 x, i32 y) const { std::vector<SignalAt> o; for (const wb::SignalAt& a : wb::signals_on_tile(impl->sim, T(x, y))) { o.push_back(CopySig(a)); } return o; }
	bool Core::signal_click(i32 x, i32 y, i32 fx, i32 fy, SignalKind kind, bool ctrl, Cmd& out) const
	{
		wb::BuildSignal b;
		if (!wb::signal_click(impl->sim, T(x, y), fx, fy, wb::SignalKind(u8(kind)), ctrl, b)) { return false; }
		out = Cmd();
		out.kind = CmdKind::BuildSignal; out.x = out.x1 = b.tile.x; out.y = out.y1 = b.tile.y; out.piece = u8(b.piece);
		out.sig_kind = u8(b.kind); out.dir = u8(b.facing);
		return true;
	}
	bool Core::signal_piece_at(i32 x, i32 y, i32 fx, i32 fy, u8& piece, u8& facing) const
	{
		wb::Piece p;
		if (!wb::signal_piece_at(impl->sim, T(x, y), fx, fy, p)) { return false; }
		piece = u8(p);
		facing = u8(wb::signal_facing_at(p, fx, fy));
		return true;
	}
	std::vector<ReservedPiece> Core::reserved() const
	{
		std::vector<ReservedPiece> o;
		for (const wb::ReservedPiece& r : wb::reserved_pieces(impl->sim)) { o.push_back(ReservedPiece{ r.tile.x, r.tile.y, u8(r.piece), r.train, r.backward }); }
		return o;
	}
	Suggestion Core::suggest(i32 x, i32 y) const
	{
		const wb::Suggestion g = wb::suggest_signals(impl->sim, T(x, y));
		Suggestion o;
		o.layout = u8(g.layout); o.known = g.known; o.text = g.text() ? g.text() : "";
		for (const wb::SuggestedSignal& s : g.signals) { o.signals.push_back(SuggestedSignal{ CopySig(s.signal), u8(s.why), wb::suggest_why_text(s.why), s.exists }); }
		for (const wb::SignalAt& a : g.remove) { o.remove.push_back(CopySig(a)); }
		for (const wb::TileXY& t : g.area) { o.area.push_back(TileRef{ t.x, t.y }); }
		// signals-2 (2b): the passing place it would build, or what is in its way
		for (const wb::SuggestedPiece& q : g.track) { o.track.push_back(PieceRef{ q.tile.x, q.tile.y, u8(q.piece), 0 }); }
		for (const wb::SuggestedPiece& q : g.platforms) { o.platforms.push_back(PieceRef{ q.tile.x, q.tile.y, u8(q.piece), 0 }); }
		o.station = g.station; o.builds = g.builds();
		if (g.layout == wb::Layout::SingleLine) { o.blocked_key = wb::reason_key(g.blocked); o.blocked_text = wb::reason_text(g.blocked); o.blocked_x = g.blocked_at.x; o.blocked_y = g.blocked_at.y; }
		return o;
	}
	std::vector<Hint> Core::hints() const
	{
		std::vector<Hint> o;
		for (const wb::Hint& h : wb::hints(impl->sim))
		{
			Hint w;
			w.id = h.id; w.kind = u8(h.kind); w.text = wb::hint_text(impl->sim, h); w.x = h.tile.x; w.y = h.tile.y;
			w.trains = h.trains; w.has_fix = h.fix; w.fix_x = h.fix_at.x; w.fix_y = h.fix_at.y; w.locked_by = h.locked_by;     // 2a
			o.push_back(std::move(w));
		}
		return o;
	}
	std::vector<Wreck> Core::wrecks() const
	{
		std::vector<Wreck> o;
		const std::vector<wb::present::TrainView> views = wb::present::train_views(impl->sim, 0.0f);
		for (const wb::CrashInfo& c : wb::crashes(impl->sim))
		{
			Wreck w;
			w.id = c.id; w.x = c.tile.x; w.y = c.tile.y; w.text = wb::crash_text(impl->sim, c); w.clear_in = c.clear_in;
			for (u32 id : { c.train_a, c.train_b })
			{
				if (!id) { continue; }
				w.trains.push_back(id);
				const std::vector<wb::present::WreckPose> poses = wb::present::wreck_poses(impl->sim, id);
				for (const wb::present::TrainView& v : views)
				{
					if (v.id != id) { continue; }
					for (size_t i = 0; i < v.vehicles.size(); ++i)
					{
						const wb::present::VehiclePose& p = v.vehicles[i];
						Vehicle vv{ VehicleKind(u8(p.kind)), p.x, p.y, p.z, p.yaw_deg, p.pitch_deg, p.in_depot, p.travelled };
						if (i < poses.size()) { vv.x += poses[i].dx; vv.y += poses[i].dy; vv.yaw_deg += poses[i].yaw_deg; vv.roll_deg = poses[i].roll_deg; }
						w.vehicles.push_back(vv);
					}
				}
			}
			o.push_back(std::move(w));
		}
		return o;
	}
	bool Core::train_wrecked(u32 train) const { return wb::train_wrecked(impl->sim, train); }
	std::string Core::wait_text(u32 train) const { return wb::train_wait_text(impl->sim, train); }
#else
	bool Core::has_signals() { return false; }
	std::vector<SignalView> Core::signal_views() const { return {}; }
	std::vector<SignalAt> Core::signals() const { return {}; }
	std::vector<SignalAt> Core::signals_on(i32, i32) const { return {}; }
	bool Core::signal_click(i32, i32, i32, i32, SignalKind, bool, Cmd&) const { return false; }
	bool Core::signal_piece_at(i32, i32, i32, i32, u8&, u8&) const { return false; }
	std::vector<ReservedPiece> Core::reserved() const { return {}; }
	Suggestion Core::suggest(i32, i32) const { return {}; }
	std::vector<Hint> Core::hints() const { return {}; }
	std::vector<Wreck> Core::wrecks() const { return {}; }
	bool Core::train_wrecked(u32) const { return false; }
	std::string Core::wait_text(u32) const { return {}; }
#endif

	std::string Core::describe(i32 x, i32 y) const
	{
		if (!impl->sim.in_map(T(x, y))) { return "null"; }
		const wb::TileInfo t = impl->sim.tile(T(x, y));
		char buf[512];
		std::snprintf(buf, sizeof(buf),
			"{\"tile\":[%d,%d],\"corners_sw_se_nw_ne\":[%d,%d,%d,%d],\"kind\":%d,\"shore\":%s,\"pieces_we_sn_sw_se_nw_ne\":\"%d%d%d%d%d%d\",\"trees\":%d,\"tree_kind\":%d,\"foundation\":%s,\"structure\":%u,\"bridge_over\":[%u,%u],\"tunnel_under\":%s,\"trains\":[",
			x, y, point(x, y), point(x + 1, y), point(x, y + 1), point(x + 1, y + 1), int(t.kind), t.shore ? "true" : "false",
			(t.pieces >> 0) & 1, (t.pieces >> 1) & 1, (t.pieces >> 2) & 1, (t.pieces >> 3) & 1, (t.pieces >> 4) & 1, (t.pieces >> 5) & 1,
			int(t.trees), int(t.tree_kind), t.foundation ? "true" : "false", t.structure, t.bridge_over[0], t.bridge_over[1], t.tunnel_under ? "true" : "false");
		std::string s = buf;
		bool first = true;
		for (u32 id : impl->sim.trains_on_tile(T(x, y))) { s += (first ? "" : ",") + std::to_string(id); first = false; }
		return s + "]}";
	}

	// ---- world: rivers, rocks and small towns (world-game, over the core's world API) ----
	void Core::set_world_options(bool towns, bool rivers) { impl->world_towns = towns; impl->world_rivers = rivers; }
	bool Core::world_towns() const { return impl->sim.map_options().towns; }
	bool Core::world_rivers() const { return impl->sim.map_options().rivers; }
	RiverTile Core::river(i32 x, i32 y) const
	{
		RiverTile o; o.x = x; o.y = y;
		if (!impl->sim.in_map(T(x, y))) { return o; }
		if (const Impl::Fake* f = impl->fk(x, y))
		{
			if (f->kind != 1) { return o; }
			o.links = f->links; o.out = f->out; o.rapid = f->rapid;
			const i32 h[4] = { point(x, y), point(x + 1, y), point(x, y + 1), point(x + 1, y + 1) };
			for (int i = 0; i < 4; ++i) { o.ground[i] = float(h[i]); o.z[i] = float(h[i]) - 0.08f; }
			return o;
		}
		const wb::present::RiverView v = wb::present::river_view(impl->sim, T(x, y));
		if (!v.valid) { return o; }
		o.links = v.links; o.out = u8(v.out); o.rapid = v.rapid; o.spring = v.spring; o.mouth = v.mouth; o.flow_yaw_deg = v.flow_yaw_deg;
		for (int i = 0; i < 4; ++i) { o.ground[i] = v.ground[i]; o.z[i] = v.surface[i]; }
		return o;
	}
	RoadTile Core::road(i32 x, i32 y) const
	{
		RoadTile o; o.x = x; o.y = y;
		if (!impl->sim.in_map(T(x, y))) { return o; }
		if (const Impl::Fake* f = impl->fk(x, y))
		{
			if (f->kind != 2) { return o; }
			o.links = f->links; o.town = f->town; o.town_street = f->town != 0; o.z_mid = float(point(x, y)); o.variant = f->variant;
			for (int e = 0; e < 4; ++e)
			{
				static const int dx[4] = { -1, 1, 0, 0 }, dy[4] = { 0, 0, -1, 1 };
				const Impl::Fake* n = impl->fk(x + dx[e], y + dy[e]);
				if ((f->links >> e) & 1) { if (!n || n->kind != 2 || !((n->links >> (e ^ 1)) & 1)) { o.dead_ends |= u8(1 << e); } }
			}
			return o;
		}
		const wb::present::RoadView v = wb::present::road_view(impl->sim, T(x, y));
		if (!v.valid) { return o; }
		o.links = v.links; o.dead_ends = v.dead_ends; o.town = v.town_id; o.town_street = v.town; o.crossing = v.crossing;
		o.rail_axis = v.rail == wb::Piece::SN ? 1 : 0; o.crossing_yaw_deg = v.crossing_yaw_deg; o.z_mid = v.z_mid; o.variant = v.variant;
		return o;
	}
	House Core::house(i32 x, i32 y) const
	{
		House o; o.x = x; o.y = y;
		if (!impl->sim.in_map(T(x, y))) { return o; }
		if (const Impl::Fake* f = impl->fk(x, y))
		{
			if (f->kind != 3) { return o; }
			static const float yaw[4] = { 180.f, 0.f, 270.f, 90.f };
			o.kind = HouseKind(f->hkind); o.facing = f->facing; o.yaw_deg = yaw[f->facing & 3]; o.z = float(point(x, y)); o.town = f->town; o.variant = f->variant;
			return o;
		}
		const wb::present::HouseView v = wb::present::house_view(impl->sim, T(x, y));
		if (!v.valid) { return o; }
		o.kind = HouseKind(u8(v.kind)); o.facing = u8(v.facing); o.yaw_deg = v.yaw_deg; o.z = v.z; o.town = v.town; o.variant = v.variant; o.zone = v.zone;
		o.site = v.site; o.site_progress = v.site_progress;     // 2b
		o.age = v.age;     // step 3
		o.flats = v.flats;     // step 4a
		return o;
	}
	void Core::set_world_fields(bool fields) { impl->world_fields = fields; }
	bool Core::world_fields() const { return impl->sim.map_options().fields; }
	Field Core::field(i32 x, i32 y) const
	{
		Field o;
		if (!impl->sim.in_map(T(x, y))) { return o; }
		if (const Impl::Fake* f = impl->fk(x, y)) { if (f->kind) { return o; } }
		const wb::FieldInfo v = impl->sim.tile(T(x, y)).field;
		if (!v.field) { return o; }
		o.field = true; o.crop = u8(v.crop); o.rows_y = v.rows_y; o.block = v.block; o.variant = v.variant;
		for (int e = 0; e < 4; ++e) { o.edge[e] = u8(v.edge[e]); }
		o.edge_tree = v.edge_tree; o.stooks = v.stooks; o.haystack = v.haystack;
		return o;
	}
	Rocks Core::rocks(i32 x, i32 y) const
	{
		Rocks o; o.x = x; o.y = y;
		if (!impl->sim.in_map(T(x, y))) { return o; }
		if (const Impl::Fake* f = impl->fk(x, y))
		{
			if (!f->rocks) { return o; }
			const u32 hv = u32(x) * 2654435761u ^ u32(y) * 40503u;
			o.count = f->rocks; o.px = x + 0.5f; o.py = y + 0.5f; o.z = float(point(x, y)); o.yaw_deg = float(hv % 360); o.scale = 0.85f + float((hv >> 9) % 30) / 100.0f; o.variant = u8((hv >> 4) % 4);
			return o;
		}
		const wb::present::RockView v = wb::present::rock_view(impl->sim, T(x, y));
		o.count = v.count; o.px = v.x; o.py = v.y; o.z = v.z; o.yaw_deg = v.yaw_deg; o.scale = v.scale; o.variant = v.variant;
		return o;
	}
	std::vector<Town> Core::towns() const
	{
		if (!impl->fake.empty()) { return impl->fake_towns; }
		std::vector<Town> o;
		for (const wb::present::TownView& v : wb::present::town_views(impl->sim))
		{
			Town t;
			t.id = v.id; t.name = v.name; t.cx = v.centre.x; t.cy = v.centre.y; t.size = u8(v.size); t.houses = i32(v.houses);
			t.lo_x = v.lo.x; t.lo_y = v.lo.y; t.hi_x = v.hi.x; t.hi_y = v.hi.y; t.label_x = v.label_x; t.label_y = v.label_y; t.label_z = v.label_z;
			o.push_back(t);
		}
		return o;
	}

	// ---- world-game's drawing test: a town on the flattest block near the middle, a river beside it, rocks up high ----
	void Core::debug_fake_world(bool on)
	{
		impl->fake.clear();
		impl->fake_towns.clear();
		impl->fake_on = on;
		if (!on || width() <= 0) { return; }
		const i32 w = width(), h = height();
		impl->fake.assign(size_t(w) * h, Impl::Fake());
		auto F = [&](i32 x, i32 y) -> Impl::Fake& { return impl->fake[size_t(y) * w + x]; };
		auto flat = [&](i32 x, i32 y) { const i32 a = point(x, y); return a > 0 && a == point(x + 1, y) && a == point(x, y + 1) && a == point(x + 1, y + 1); };
		auto free_ = [&](i32 x, i32 y) { if (x < 1 || y < 1 || x >= w - 1 || y >= h - 1) return false; const wb::TileInfo t = impl->sim.tile(T(x, y)); return t.kind == wb::TileKind::Land && !t.shore; };
		// the flattest 13 x 9 block near the middle
		i32 bx = w / 2, by = h / 2, best = -1;
		for (i32 cy = h / 4; cy < h * 3 / 4; ++cy)
			for (i32 cx = w / 4; cx < w * 3 / 4; ++cx)
			{
				i32 n = 0;
				for (i32 y = cy - 4; y <= cy + 4; ++y) for (i32 x = cx - 6; x <= cx + 6; ++x) n += (free_(x, y) && flat(x, y) && point(x, y) == point(cx, cy)) ? 1 : 0;
				n -= (std::abs(cx - w / 2) + std::abs(cy - h / 2)) / 4;
				if (n > best) { best = n; bx = cx; by = cy; }
			}
		const i32 lv = point(bx, by);
		auto ok = [&](i32 x, i32 y) { return free_(x, y) && flat(x, y) && point(x, y) == lv && F(x, y).kind == 0; };
		auto road = [&](i32 x, i32 y) { if (ok(x, y) || (F(x, y).kind == 2)) { F(x, y).kind = 2; F(x, y).town = 1; } };
		// a main street W-E and two side streets
		for (i32 x = bx - 6; x <= bx + 6; ++x) road(x, by);
		for (i32 y = by - 4; y <= by + 4; ++y) { road(bx - 3, y); road(bx + 3, y); }
		// a lane out east into the country
		for (i32 x = bx + 7; x <= bx + 10; ++x) { if (free_(x, by) && flat(x, by)) { F(x, by).kind = 2; F(x, by).town = 0; } }
		// links between neighbouring road tiles
		static const i32 dx[4] = { -1, 1, 0, 0 }, dy[4] = { 0, 0, -1, 1 };
		for (i32 y = 1; y < h - 1; ++y) for (i32 x = 1; x < w - 1; ++x)
		{
			if (F(x, y).kind != 2) continue;
			for (int e = 0; e < 4; ++e) if (F(x + dx[e], y + dy[e]).kind == 2) F(x, y).links |= u8(1 << e);
			if (F(x, y).links == 0) F(x, y).kind = 0;
		}
		// the town's ends: lanes that run on one tile and stop
		F(bx - 6, by).links |= 1;
		// houses beside the roads, facing them
		u8 v = 0;
		for (i32 y = by - 5; y <= by + 5; ++y) for (i32 x = bx - 7; x <= bx + 7; ++x)
		{
			if (!ok(x, y)) continue;
			for (int e = 0; e < 4; ++e)
			{
				const Impl::Fake& n = F(x + dx[e], y + dy[e]);
				if (n.kind != 2 || n.town == 0) continue;
				Impl::Fake& f = F(x, y);
				f.kind = 3; f.facing = u8(e); f.town = 1; f.variant = v;
				const i32 d = std::max(std::abs(x - bx), std::abs(y - by));
				f.hkind = d <= 1 ? (v % 3 == 0 ? 2 : 1) : d <= 3 ? u8(v % 4 == 0 ? 2 : v % 4 == 1 ? 3 : 1) : u8(v % 3 == 0 ? 4 : 0);
				v = u8(v * 7 + 3);
				break;
			}
		}
		// a church, a town hall and the square near the middle
		u8 civic[3] = { 5, 6, 7 };
		int ci = 0;
		for (i32 r = 1; r <= 3 && ci < 3; ++r)
			for (i32 y = by - r; y <= by + r && ci < 3; ++y)
				for (i32 x = bx - r; x <= bx + r && ci < 3; ++x)
					if (F(x, y).kind == 3 && F(x, y).hkind != 5 && F(x, y).hkind != 6 && F(x, y).hkind != 7) { F(x, y).hkind = civic[ci++]; }
		Town t; t.id = 1; t.name = "Hollin Brook"; t.cx = bx; t.cy = by; t.size = 2; t.houses = 0;
		t.lo_x = bx - 7; t.lo_y = by - 5; t.hi_x = bx + 7; t.hi_y = by + 5; t.label_x = bx + 0.5f; t.label_y = by + 0.5f; t.label_z = float(lv);
		for (const Impl::Fake& f : impl->fake) t.houses += f.kind == 3 ? 1 : 0;
		impl->fake_towns.push_back(t);
		// a river: from the high ground north of the town down to wherever the land falls, one tile a step
		i32 rx = bx - 10, ry = by + 12;
		if (rx < 2) rx = 2;
		if (ry > h - 3) ry = h - 3;
		i32 prev_e = -1;
		for (int step = 0; step < 60; ++step)
		{
			if (rx < 1 || ry < 1 || rx >= w - 1 || ry >= h - 1) break;
			const wb::TileInfo ti = impl->sim.tile(T(rx, ry));
			if (ti.kind == wb::TileKind::Water) break;
			Impl::Fake& f = F(rx, ry);
			if (f.kind != 0) break;
			f.kind = 1;
			// the next tile: down the slope, preferring south then the lower side
			int ne = 2;
			i32 bestz = 1 << 20;
			for (int e = 0; e < 4; ++e)
			{
				if (prev_e >= 0 && e == (prev_e ^ 1)) continue;
				const i32 nx = rx + dx[e], ny = ry + dy[e];
				if (nx < 1 || ny < 1 || nx >= w - 1 || ny >= h - 1 || F(nx, ny).kind != 0) continue;
				const i32 z = point(nx, ny) + point(nx + 1, ny) + point(nx, ny + 1) + point(nx + 1, ny + 1) + (e == 2 ? -1 : 1);
				if (z < bestz) { bestz = z; ne = e; }
			}
			f.out = u8(ne);
			f.links |= u8(1 << ne);
			if (prev_e >= 0) f.links |= u8(1 << (prev_e ^ 1));
			const i32 hh[4] = { point(rx, ry), point(rx + 1, ry), point(rx, ry + 1), point(rx + 1, ry + 1) };
			f.rapid = !(hh[0] == hh[1] && hh[1] == hh[2] && hh[2] == hh[3]);
			prev_e = ne;
			rx += dx[ne]; ry += dy[ne];
		}
		// rocks on high ground without trees
		for (i32 y = 1; y < h - 1; ++y) for (i32 x = 1; x < w - 1; ++x)
		{
			if (F(x, y).kind) continue;
			const wb::TileInfo ti = impl->sim.tile(T(x, y));
			if (ti.kind != wb::TileKind::Land || ti.trees) continue;
			const u32 hv = (u32(x) * 73856093u) ^ (u32(y) * 19349663u);
			if (point(x, y) >= 4 && hv % 9 == 0) F(x, y).rocks = u8(1 + hv % 3);
		}
	}
}

// ------------------------------------------------------------------------------------------------ 2a: the chain

namespace wbg
{
	namespace
	{
		std::vector<GoodCount> Goods(const std::vector<wb::GoodAmount>& v) { std::vector<GoodCount> o; for (const wb::GoodAmount& g : v) { o.push_back(GoodCount{ u8(g.good), g.amount }); } return o; }
		WorksInfo CopyWorks(const wb::WorksView& w)
		{
			WorksInfo o;
			o.id = w.id; o.kind = u8(w.kind); o.x = w.tile.x; o.y = w.tile.y; o.w = w.w; o.h = w.h; o.rotated = w.rotated; o.level = w.level;
			o.input = Goods(w.input); o.output = Goods(w.output); o.working = w.working; o.made = w.made; o.stations = w.stations; o.sends_to = w.sends_to;
			o.stall = u8(w.stall);     // ui-panels
			o.locked_by = w.locked_by; o.per_minute = w.per_minute; o.served = w.served;     // 2b
			for (wb::Good g : w.lacks) { o.lacks.push_back(u8(g)); }
			for (const wb::InputView& i : w.inputs) { o.inputs.push_back(InputInfo{ u8(i.good), i.pile, i.recent, i.lacking }); }     // step 3
			o.hands_on = w.hands_on; o.age = w.age;
			o.founded = w.founded; o.placed_age = w.placed_age; o.quiet = w.quiet;     // 3b (rule 25)
			return o;
		}
	}

	void Core::set_world_camps(bool camps) { impl->world_camps = camps; }
	void Core::set_world_works(bool works) { impl->world_works = works; }     // 3b
	// ---- 3d: demand ----
	void Core::set_world_demand(bool demand) { impl->world_demand = demand; }
	bool Core::demand_map() const { return wb::demand_map(impl->sim); }
	static AskInfo AskOf(const wb::AskView& a)
	{
		AskInfo o;
		o.town = a.town; o.cx = a.centre.x; o.cy = a.centre.y; o.good = u8(a.good); o.amount = a.amount; o.come = a.come; o.gift = a.gift;
		o.invitation = a.invitation; o.waits = a.waits; o.number = a.number; o.opened_tick = a.opened_tick; o.stations = a.stations; o.trains = a.trains;
		o.hemmed_in = a.hemmed_in;
		return o;
	}
	std::vector<AskInfo> Core::asks() const { std::vector<AskInfo> o; for (const wb::AskView& a : wb::asks(impl->sim)) { o.push_back(AskOf(a)); } return o; }
	bool Core::town_ask(u32 town, AskInfo& out) const { wb::AskView a; if (!wb::town_ask(impl->sim, town, a)) { return false; } out = AskOf(a); return true; }
	std::vector<u8> Core::askable_goods() const { std::vector<u8> o; for (wb::Good g : wb::askable_goods(impl->sim)) { o.push_back(u8(g)); } return o; }
	i64 Core::asks_met() const { return wb::asks_met(impl->sim); }
	i64 Core::asks_met_this_age() const { return wb::asks_met_this_age(impl->sim); }
	u64 Core::demand_revision() const { return wb::demand_revision(impl->sim); }
	i32 Core::ask_next_ticks() { return wb::kAskNextTicks; }
	bool Core::works_map() const { return wb::works_map(impl->sim); }
	u32 Core::start_camp() const { return wb::start_camp(impl->sim); }
	u32 Core::start_works() const { return wb::start_works(impl->sim); }
	std::vector<u32> Core::map_works(u8 age) const { return wb::map_works(impl->sim, age); }
	bool Core::world_camps() const { return impl->sim.map_options().camps; }
	int Core::good_count() { return wb::kGoodCount; }
	std::string Core::good_key(u8 good) { return good < wb::kGoodCount ? wb::good_key(wb::Good(good)) : ""; }
	std::string Core::good_name(u8 good) { return good < wb::kGoodCount ? wb::good_name(wb::Good(good)) : ""; }
	bool Core::good_raw(u8 good) { return good < wb::kGoodCount && wb::good_info(wb::Good(good)).raw; }
	i64 Core::stock(u8 good) const { return good < wb::kGoodCount ? wb::stock(impl->sim, wb::Good(good)) : 0; }
	std::vector<GoodCount> Core::stock() const { return Goods(wb::stock(impl->sim)); }
	std::vector<u8> Core::goods_in_play() const { std::vector<u8> o; for (wb::Good g : wb::goods_in_play(impl->sim)) { o.push_back(u8(g)); } return o; }
	u64 Core::stock_revision() const { return wb::stock_revision(impl->sim); }
	WorksKindInfo Core::works_kind(u8 kind)
	{
		WorksKindInfo o;
		if (kind >= wb::kWorksKindCount) { return o; }
		const wb::WorksKindInfo& k = wb::works_kind_info(wb::WorksKind(kind));
		o.kind = kind; o.key = k.key; o.name = k.name; o.source = k.source; o.w = k.w; o.h = k.h;
		o.takes = Goods(k.takes); o.makes = Goods(k.makes); o.ticks_per_unit = k.ticks_per_unit; o.pile_cap = k.pile_cap;
		return o;
	}
	std::vector<u8> Core::placeable_works() const { std::vector<u8> o; for (wb::WorksKind k : wb::placeable_works(impl->sim)) { o.push_back(u8(k)); } return o; }
	std::vector<WorksInfo> Core::works() const { std::vector<WorksInfo> o; for (const wb::WorksView& w : wb::works(impl->sim)) { o.push_back(CopyWorks(w)); } return o; }
	u32 Core::works_at(i32 x, i32 y) const { return x < 0 || y < 0 || x >= width() || y >= height() ? 0 : wb::works_at(impl->sim, T(x, y)); }
	u64 Core::works_revision() const { return wb::works_revision(impl->sim); }
	StationCargo Core::station_goods(u32 station) const
	{
		const wb::StationGoods g = wb::station_goods(impl->sim, station);
		StationCargo o;
		o.station = g.station; o.waiting = Goods(g.waiting); o.reaches = g.reaches;
		for (wb::Good x : g.gives) { o.gives.push_back(u8(x)); }
		for (wb::Good x : g.takes) { o.takes.push_back(u8(x)); }
		o.stall = u8(g.stall);     // ui-panels
		return o;
	}
	std::vector<u32> Core::works_in_reach(i32 x0, i32 y0, i32 x1, i32 y1) const { return wb::works_in_reach(impl->sim, T(x0, y0), T(x1, y1)); }
	bool Core::vehicle_carries(VehicleKind k, u8& good, i32& capacity)
	{
		wb::Good g = wb::Good::Logs; int32_t c = 0;
		const bool b = wb::vehicle_carries(wb::VehicleKind(u8(k)), g, c);
		good = u8(g); capacity = c;
		return b;
	}
	TrainLoad Core::train_cargo(u32 train) const
	{
		const wb::TrainCargo c = wb::train_cargo(impl->sim, train);
		TrainLoad o;
		for (const wb::VehicleLoad& v : c.vehicles) { o.vehicles.push_back(VehicleLoad{ VehicleKind(u8(v.kind)), v.carries, u8(v.good), v.amount, v.capacity, v.from }); }
		o.unloading = c.unloading; o.loading = c.loading; o.waiting_full_load = c.waiting_full_load;
		o.waiting_turn = c.waiting_turn; o.stall = u8(c.stall);     // ui-panels
		return o;
	}
	std::vector<NodeInfo> Core::research_nodes() const
	{
		std::vector<NodeInfo> o;
		for (const wb::NodeView& n : wb::research_nodes(impl->sim))
		{
			NodeInfo x;
			x.id = n.id; x.key = n.key; x.name = n.name; x.state = u8(n.state); x.col = n.col; x.row = n.row; x.after = n.after; x.opened_tick = n.opened_tick;
			for (wb::Unlock u : n.opens) { x.opens.push_back(u8(u)); }
			for (const wb::DeedView& d : n.deeds) { x.deeds.push_back(DeedInfo{ u8(d.kind), u8(d.good), d.target, d.progress, d.done, u8(d.works), u8(d.tier), d.since_age }); }
			x.age = n.age; x.gate = n.gate;     // 2b
			o.push_back(x);
		}
		return o;
	}
	u32 Core::selected_node() const { return wb::selected_node(impl->sim); }
	u32 Core::locked_by(u8 unlock) const { return unlock < wb::kUnlockCount ? wb::locked_by(impl->sim, wb::Unlock(unlock)) : 0; }
	u32 Core::vehicle_locked_by(VehicleKind k) const { return wb::vehicle_locked_by(impl->sim, wb::VehicleKind(u8(k))); }
	u64 Core::research_revision() const { return wb::research_revision(impl->sim); }
	std::vector<GoodCount> Core::vehicle_cost(VehicleKind k) const { return Goods(wb::vehicle_cost(impl->sim, wb::VehicleKind(u8(k)))); }
	std::vector<ChainEventInfo> Core::chain_events(u64 after_seq) const
	{
		std::vector<ChainEventInfo> o;
		for (const wb::ChainEvent& e : wb::chain_events(impl->sim, after_seq))
		{
			o.push_back(ChainEventInfo{ e.seq, e.tick, u8(e.kind), u8(e.good), e.station, e.works, e.node, e.train, e.tile.x, e.tile.y, e.town, u8(e.tier), e.age, e.count, e.amount, e.gift, e.invitation });
		}
		return o;
	}
	bool Core::sandbox() const { return wb::sandbox(impl->sim); }
	i32 Core::reach() { return wb::kReach; }

	// ---- 2b: the first age (core/include/wb/age.h) ----
	void Core::set_world_mines(bool mines) { impl->world_mines = mines; }
	bool Core::world_mines() const { return impl->sim.map_options().mines; }
	bool Core::age_rules() const { return wb::age_rules(impl->sim); }
	bool Core::good_spent(u8 good) { return good < wb::kGoodCount && wb::good_info(wb::Good(good)).spent; }
	bool Core::good_people(u8 good) { return good < wb::kGoodCount && wb::good_info(wb::Good(good)).people; }
	std::vector<StripChipInfo> Core::stock_strip() const
	{
		std::vector<StripChipInfo> o;
		for (const wb::StripChip& c : wb::stock_strip(impl->sim)) { o.push_back(StripChipInfo{ u8(c.good), c.amount, c.locked_by, c.low, c.owed }); }
		return o;
	}
	u32 Core::works_locked_by(u8 kind) const { return kind < wb::kWorksKindCount ? wb::works_locked_by(impl->sim, wb::WorksKind(kind)) : 0; }
	std::vector<u8> Core::player_works() { std::vector<u8> o; for (wb::WorksKind k : wb::player_works()) { o.push_back(u8(k)); } return o; }
	std::vector<GoodCount> Core::works_cost(u8 kind) const { return kind < wb::kWorksKindCount ? Goods(wb::works_cost(impl->sim, wb::WorksKind(kind))) : std::vector<GoodCount>(); }
	i32 Core::max_wagons() const { return wb::max_wagons(impl->sim); }
	i64 Core::max_station_tiles() const { return wb::max_station_tiles(impl->sim); }
	i32 Core::fuel_per_100_tiles(VehicleKind engine, i32 wagons) { return wb::fuel_per_100_tiles(wb::VehicleKind(u8(engine)), wagons); }
	i32 Core::fuel_per_minute(VehicleKind engine, i32 wagons) { return wb::fuel_per_minute(wb::VehicleKind(u8(engine)), wagons); }
	TrainFuelInfo Core::train_fuel(u32 train) const
	{
		const wb::TrainFuel f = wb::train_fuel(impl->sim, train);
		return TrainFuelInfo{ f.burns, u8(f.good), f.per_100_tiles, f.crawling, f.burnt, f.per_minute, f.in_steam };
	}
	FuelInfo Core::fuel() const
	{
		const wb::FuelView f = wb::fuel(impl->sim);
		return FuelInfo{ f.coal, f.engines, f.crawling, f.burnt_recent, f.loaded_recent, f.low, f.out, f.minutes_left, f.burn_per_minute };
	}
	// ---- step 4a: the third age (s4a-core-a) ----
	int Core::vehicle_kind_count() { return wb::kVehicleKindCount; }
	Core::StationSideInfo Core::station_side(u32 works, bool bToward, i32 tx, i32 ty) const
	{
		const wb::TileXY To = T(tx, ty);
		const wb::StationSide S = wb::works_station_side(impl->sim, works, bToward ? &To : nullptr);
		return StationSideInfo{ S.ok, S.a.x, S.a.y, S.b.x, S.b.y, u8(S.axis) };
	}
	Core::TurnFocusInfo Core::turn_focus() const { const wb::TurnFocus f = wb::turn_focus(impl->sim); return TurnFocusInfo{ f.works, f.source, f.town }; }
	FuelInfo Core::fuel_of(u8 which) const
	{
		if (which == 0) { return fuel(); }
		const wb::FuelView f = wb::fuel(impl->sim, wb::Fuel::Diesel);
		return FuelInfo{ f.coal, f.engines, f.crawling, f.burnt_recent, f.loaded_recent, f.low, f.out, f.minutes_left, f.burn_per_minute };
	}
	i32 Core::fuel_good(u8 which) { return i32(wb::fuel_good(which == 0 ? wb::Fuel::Coal : wb::Fuel::Diesel)); }
	StationPeopleInfo Core::station_people(u32 station) const
	{
		const wb::StationPeople p = wb::station_people(impl->sim, station);
		StationPeopleInfo o;
		o.station = p.station; o.town = p.town; o.houses = p.houses; o.per_minute = p.per_minute; o.waiting = p.waiting; o.cap = p.cap;
		for (wb::Good g : p.town_takes) { o.town_takes.push_back(u8(g)); }
		return o;
	}
	i32 Core::houses_in_reach(i32 x0, i32 y0, i32 x1, i32 y1, u32* town) const { uint32_t t = 0; const i32 n = wb::houses_in_reach(impl->sim, T(x0, y0), T(x1, y1), &t); if (town) { *town = t; } return n; }
	std::vector<TownGrowthInfo> Core::town_growths() const
	{
		std::vector<TownGrowthInfo> o;
		for (const wb::TownGrowth& g : wb::town_growths(impl->sim))
		{
			TownGrowthInfo x;
			x.id = g.id; x.name = g.name; x.cx = g.centre.x; x.cy = g.centre.y; x.tier = u8(g.tier); x.houses = g.houses; x.tier_from = g.tier_from; x.next_tier_houses = g.next_tier_houses;
			x.growth = g.growth; x.growth_need = g.growth_need; x.growth_recent = g.growth_recent; x.growing = g.growing; x.blocked = g.blocked;
			x.passengers_in = g.passengers_in; x.passengers_out = g.passengers_out; x.passengers_recent = g.passengers_recent;
			for (const wb::TownWant& w : g.wants) { x.wants.push_back(TownWantInfo{ u8(w.good), w.wanted, w.delivered, w.recent }); }
			x.wants_locked_by = g.wants_locked_by; x.stations = g.stations;
			for (const wb::SiteView& s : g.sites) { x.sites.push_back(SiteInfo{ s.tile.x, s.tile.y, u8(s.kind), u8(s.house), u8(s.facing), s.progress, s.ticks_left, s.started_tick }); }
			x.built = g.built; x.grew_tick = g.grew_tick;
			x.room = g.room; x.waits_for_ask = g.waits_for_ask; x.gift_left = g.gift_left; x.hemmed_in = g.hemmed_in;     // 3d
			o.push_back(x);
		}
		return o;
	}
	u64 Core::towns_revision() const { return wb::towns_revision(impl->sim); }
	u8 Core::town_tier(u32 houses) { return u8(wb::town_tier(houses)); }
	u32 Core::tier_houses(u8 tier) { return wb::tier_houses(wb::TownSize(tier > 3 ? 3 : tier)); }
	int Core::unlock_count() { return wb::kUnlockCount; }
	std::string Core::unlock_key(u8 unlock) { return unlock < wb::kUnlockCount ? wb::unlock_key(wb::Unlock(unlock)) : ""; }
	i32 Core::age_number() const { return wb::age_number(impl->sim); }
	// ---- step 3 ----
	bool Core::present_age_closed() const { return wb::present_age_closed(impl->sim); }
	u64 Core::age_began_tick() const { return wb::age_began_tick(impl->sim); }
	i64 Core::seconds_since_age_began() const { return wb::seconds_since_age_began(impl->sim); }
	AgeTotalsInfo Core::age_totals_of(int age) const
	{
		AgeTotalsInfo o;
		const wb::AgeTotals t = wb::age_totals(impl->sim, age);
		o.nodes_open = t.nodes_open; o.nodes_total = t.nodes_total;
		return o;
	}
	bool Core::vehicle_carries_now(VehicleKind k, u8& good, i32& capacity) const
	{
		wb::Good g = wb::Good::Logs; int32_t c = 0;
		const bool b = wb::vehicle_carries(impl->sim, wb::VehicleKind(u8(k)), g, c);
		good = u8(g); capacity = c;
		return b;
	}
	u32 Core::bridge_kind_locked_by(u8 kind) const
	{
		return wb::bridge_kind_locked_by(impl->sim, kind == 2 ? wb::BridgeKind::Concrete : kind == 1 ? wb::BridgeKind::Viaduct : wb::BridgeKind::Girder);     // step 4a: the concrete viaduct
	}
	std::vector<TileRef> Core::viaduct_piers(u32 bridge) const { std::vector<TileRef> o; for (const wb::TileXY& t : wb::viaduct_piers(impl->sim, bridge)) { o.push_back(TileRef{ t.x, t.y }); } return o; }
	void Core::test_grant_stock(u8 good, i64 n) { if (good < wb::kGoodCount) { wb::testhook::grant_stock(impl->sim, wb::Good(good), n); } }
	bool Core::test_open_node(u32 node) { return wb::testhook::open_node(impl->sim, node); }
	std::vector<u8> Core::test_fixture(const std::string& which)
	{
		std::vector<u8> b;
		auto nib = [](char c) { return u8(c <= '9' ? c - '0' : c - 'a' + 10); };
		if (which == "age2gate")     // step 4a: the second age a little short of its gate (s4a-core-a)
		{
			for (const char* l : wbt::kSaveAge2GateHex) { for (size_t i = 0; l[i] && l[i + 1]; i += 2) { b.push_back(u8(nib(l[i]) << 4 | nib(l[i + 1]))); } }
			if (b.size() != wbt::kSaveAge2GateSize) { b.clear(); }
			return b;
		}
		if (which == "jam")     // s3d-c: the newcomer's two trains face to face (s3d-core-c)
		{
			for (const char* l : wbt::kSaveJamHex) { for (size_t i = 0; l[i] && l[i + 1]; i += 2) { b.push_back(u8(nib(l[i]) << 4 | nib(l[i + 1]))); } }
			if (b.size() != wbt::kSaveJamSize) { b.clear(); }
			return b;
		}
		if (which != "m11") { return b; }
		for (const char* l : wbt::kSaveM11Hex) { for (size_t i = 0; l[i] && l[i + 1]; i += 2) { b.push_back(u8(nib(l[i]) << 4 | nib(l[i + 1]))); } }
		if (b.size() != wbt::kSaveM11Size) { b.clear(); }
		return b;
	}
	bool Core::age_closed() const { return wb::age_closed(impl->sim); }
	u64 Core::age_closed_tick() const { return wb::age_closed_tick(impl->sim); }
	AgeTotalsInfo Core::age_totals() const
	{
		const wb::AgeTotals t = wb::age_totals(impl->sim);
		AgeTotalsInfo o;
		o.ticks = t.ticks; for (int i = 0; i < wb::kGoodCount; ++i) { o.made.push_back(t.made[i]); }
		o.nodes_open = t.nodes_open; o.nodes_total = t.nodes_total; o.trains = t.trains; o.stations = t.stations;
		o.largest_town = t.largest_town; o.largest_houses = t.largest_houses; o.houses_built = t.houses_built; o.coal_burnt = t.coal_burnt;
		return o;
	}
	SaveFacts Core::save_info(const std::vector<u8>& bytes)
	{
		const wb::SaveInfo i = wb::save_info(bytes);
		SaveFacts o;
		o.ok = i.ok; o.format = i.format; o.seed = i.seed; o.w = i.w; o.h = i.h; o.ticks = i.ticks; o.sandbox = i.sandbox; o.age = i.age; o.age_number = i.age_number; o.age_closed = i.age_closed;
		o.nodes_open = i.nodes_open; o.nodes_total = i.nodes_total; o.trains = i.trains; o.stations = i.stations; o.towns = i.towns;
		o.stock = Goods(i.stock); o.largest_town = i.largest_town; o.largest_houses = i.largest_houses;
		o.demand = i.demand;     // 3d
		return o;
	}
	NextStepInfo Core::next_step(u32 node) const
	{
		// playtest 2b finding 1: a first deed that only counts up while the trains run (Wait: timber for Signalling)
		// left the guide with nothing to point at although the node's next deed has something to do (a second train,
		// a second camp): the first step with something to do goes first, a wait only when every open deed waits
		wb::NextStep s = wb::next_step(impl->sim, node);
		if (s.kind == wb::StepKind::Wait)
		{
			for (const wb::NextStep& x : wb::next_steps(impl->sim, node)) { if (x.kind != wb::StepKind::Wait && x.kind != wb::StepKind::None) { s = x; break; } }
		}
		NextStepInfo o;
		o.kind = u8(s.kind); o.node = s.node; o.deed = s.deed; o.works = s.works; o.works_kind = u8(s.works_kind); o.good = u8(s.good);
		o.town = s.town; o.town2 = s.town2; o.other_node = s.other_node; o.x = s.tile.x; o.y = s.tile.y; o.have = s.have; o.need = s.need;
		o.to_works = s.to_works; o.to_x = s.to_tile.x; o.to_y = s.to_tile.y;     // 3b
		return o;
	}
	i32 Core::crawl_percent() { return wb::kCrawlPercent; }
	i32 Core::input_pile_shown() { return wb::kInputPileShown; }
}
