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
			for (const wb::present::VehiclePose& p : v.vehicles) { t.vehicles.push_back(Vehicle{ VehicleKind(u8(p.kind)), p.x, p.y, p.z, p.yaw_deg, p.pitch_deg }); }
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
}
