// The game's door to the core: wbg::Core over wb::Sim and wb::present. Copies everything into plain structs.
#include "WbCore.h"

#include <cstdio>
#include <type_traits>

#include "wb/wb.h"

namespace wbg
{
	struct Core::Impl
	{
		wb::Sim sim;
		std::unique_ptr<Core> ghost;   // the preview's state (a copy of sim with the previewed command applied)
		bool world_towns = true, world_rivers = true;   // world: the map maker's options for the next new_game
	};

	namespace
	{
		wb::TileXY T(i32 x, i32 y) { return wb::TileXY{ x, y }; }

		Bridge Copy(const wb::Bridge& b)
		{
			Bridge o;
			o.id = b.id; o.ax = b.a.x; o.ay = b.a.y; o.bx = b.b.x; o.by = b.b.y; o.axis = u8(b.axis); o.deck = b.deck; o.ramp_a = b.ramp_a; o.ramp_b = b.ramp_b;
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
			case CmdKind::BuildBridge: return wb::BuildBridge{ T(c.x, c.y), T(c.x1, c.y1) };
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
			}
			return wb::Undo{};
		}
	}

	Core::Core() : impl(new Impl()) {}
	Core::~Core() = default;

	void Core::new_game(u64 seed, i32 w, i32 h) { impl->sim.new_game(seed, w, h); }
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
		o.shore = t.shore;
		o.bridge_head = t.kind == wb::TileKind::BridgeHead;
		o.tunnel_mouth = t.kind == wb::TileKind::TunnelMouth;
		o.foundation = t.foundation;
		o.under_bridge = t.bridge_over[0] != 0 || t.bridge_over[1] != 0;
		o.structure = t.structure;
		o.station = t.kind == wb::TileKind::Station ? t.structure : 0;
		o.depot = t.kind == wb::TileKind::Depot ? t.structure : 0;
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

	Result Core::test(const Cmd& cmd) const { return Copy(impl->sim.test(ToCommand(cmd))); }
	Result Core::preview(const Cmd& cmd)
	{
		if (!impl->ghost) { impl->ghost.reset(new Core()); }
		impl->ghost->impl->sim = impl->sim;
		return Copy(impl->ghost->impl->sim.exec(ToCommand(cmd)));
	}
	const Core& Core::preview_core() const
	{
		if (!impl->ghost) { const_cast<Core*>(this)->impl->ghost.reset(new Core()); }
		return *impl->ghost;
	}
	Result Core::exec(const Cmd& cmd) { return Copy(impl->sim.exec(ToCommand(cmd))); }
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
		for (const wb::Order& x : impl->sim.orders(train)) { o.push_back(Order{ OrderKind(u8(x.kind)), x.target, x.non_stop }); }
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

	// ---- world: rivers, rocks and small towns (world-game; filled from the core's world API) ----
	void Core::set_world_options(bool towns, bool rivers) { impl->world_towns = towns; impl->world_rivers = rivers; }
	bool Core::world_towns() const { return impl->world_towns; }
	bool Core::world_rivers() const { return impl->world_rivers; }
	RiverTile Core::river(i32 x, i32 y) const { RiverTile o; o.x = x; o.y = y; return o; }
	RoadTile Core::road(i32 x, i32 y) const { RoadTile o; o.x = x; o.y = y; return o; }
	House Core::house(i32 x, i32 y) const { House o; o.x = x; o.y = y; return o; }
	std::vector<Town> Core::towns() const { return {}; }
}
