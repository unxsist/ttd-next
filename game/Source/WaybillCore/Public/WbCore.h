// The game's one door to the core (core/, namespace wb): plain C++, no engine types, exported from WaybillCore.
//
// The core owns all game state (the project notes hard rule 2). The game reads it through here to draw, and sends commands
// through here. Everything is copied into the plain structs below, so the game module never calls a core function
// itself (the core's non-inline functions are not exported from the WaybillCore DLL in editor builds).
//
// Units: tiles (x east, y north) and height levels, as the core. Prices in the core's money units.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

// WAYBILLCORE_API is DLLEXPORT / DLLIMPORT in an editor build. The facade's own file includes no engine header, so the
// two words Unreal's platform headers define are given here the same way.
#if defined(_MSC_VER) && !defined(DLLEXPORT)
#define DLLEXPORT __declspec(dllexport)
#define DLLIMPORT __declspec(dllimport)
#endif
#ifndef WAYBILLCORE_API
#define WAYBILLCORE_API
#endif

namespace wbg
{
	using i32 = int32_t;
	using i64 = int64_t;
	using u8 = uint8_t;
	using u32 = uint32_t;
	using u64 = uint64_t;

	/** The six track pieces of a tile (docs/steps/1a section 3), as bits of a mask. */
	enum Piece : u8 { PieceWE = 0, PieceSN = 1, PieceSW = 2, PieceSE = 3, PieceNW = 4, PieceNE = 5, PieceCount = 6 };

	/** One tile as the game draws it. */
	struct Tile
	{
		u8 pieces = 0;          // bit per Piece
		u8 trees = 0;           // 0..4
		u8 tree_kind = 0;       // 0..2 broadleaf, 3 conifer
		bool water = false;     // all four corners at level 0
		bool shore = false;     // land next to water with some corner at 0
		bool bridge_head = false;
		bool tunnel_mouth = false;
		bool foundation = false;    // some piece does not lie on the natural ground
		bool under_bridge = false;
		u32 structure = 0;      // the bridge or tunnel id of a head or mouth
	};

	/** One part of the track kit placed on a tile (wb::present): kind, start of its centre line, heading, heights. */
	enum class PartKind : u8 { CoreStraight, CoreDiag, H0, H45L, H45R, H90L, H90R, Buffer, Count };
	struct Part
	{
		PartKind kind = PartKind::CoreStraight;
		u8 piece = 0;
		float x = 0, y = 0;         // start of the centre line, tiles
		float z0 = 0, z1 = 0;       // formation height at start and end, levels
		float yaw_deg = 0;          // heading at the start, degrees counter-clockwise from east
		float pitch_deg = 0;
		float length = 0;           // line length, tiles
	};

	/** Heads a (west or south) and b; axis 0 along x, 1 along y. ramp: that head is a flat tile at deck-1 carrying a ramp. */
	struct Bridge { u32 id = 0; i32 ax = 0, ay = 0, bx = 0, by = 0; u8 axis = 0; i32 deck = 0; bool ramp_a = false, ramp_b = false; };
	struct Tunnel { u32 id = 0; i32 ax = 0, ay = 0, bx = 0, by = 0; u8 axis = 0; i32 level = 0; };

	/** A bridge as drawn (wb::present::bridge_view). Directions are Dir8: 0 E, 1 NE, 2 N, ... counter-clockwise. */
	struct BridgeHeadView { i32 x = 0, y = 0; bool ramp = false; u8 toward_span = 0; float z_outer = 0; };
	struct BridgeSpanView { i32 x = 0, y = 0; float ground_low = 0, ground_high = 0; bool water = false; };
	struct BridgeView { u32 id = 0; u8 axis = 0; float deck_z = 0; BridgeHeadView heads[2]; std::vector<BridgeSpanView> span; };
	struct TunnelPortalView { i32 x = 0, y = 0; u8 facing = 0; float z = 0; };
	struct TunnelView { u32 id = 0; u8 axis = 0; TunnelPortalView portals[2]; i32 length = 0; };

	/** One vehicle of a train, posed on the rounded line (wb::present): the middle of the vehicle on the formation. */
	enum class VehicleKind : u8 { TankEngine, OpenWagon, Coach };
	struct Vehicle { VehicleKind kind = VehicleKind::TankEngine; float x = 0, y = 0, z = 0; float yaw_deg = 0, pitch_deg = 0; };
	struct Train { u32 id = 0; std::vector<Vehicle> vehicles; float speed_tiles_per_s = 0; i32 head_x = 0, head_y = 0; };

	/** What a command would do or did (wb::Outcome, copied). */
	struct TileRef { i32 x = 0, y = 0; };
	struct PieceRef { i32 x = 0, y = 0; u8 piece = 0; i32 reason = 0; };
	struct PointMove { i32 x = 0, y = 0; i32 from = 0, to = 0; };
	struct PointRefusal { i32 x = 0, y = 0; i32 reason = 0; };
	struct Price { i64 track = 0, foundation = 0, trees = 0, land = 0, bridge = 0, tunnel = 0, removal = 0; i64 total() const { return track + foundation + trees + land + bridge + tunnel + removal; } };
	struct Result
	{
		bool ok = false;
		i32 reason = 0;                     // 0 none
		std::string text;                   // the reason as one English sentence (the game translates it whole)
		std::string key;                    // the reason's stable key ("wrong_slope")
		Price price;
		std::vector<PieceRef> pieces_added, pieces_removed, pieces_refused;
		std::vector<PointMove> points_moved;
		std::vector<PointRefusal> points_refused;
		std::vector<TileRef> trees_cleared, foundations_added, tiles_changed, tiles_refused;
		std::vector<Bridge> bridges_added, bridges_removed;
		std::vector<Tunnel> tunnels_added, tunnels_removed;
		std::vector<u32> trains_added, trains_removed;
	};

	enum class CmdKind : u8 { Raise, Lower, BuildTrack, RemoveTrack, BuildBridge, RemoveBridge, BuildTunnel, RemoveTunnel, PlaceTrain, RemoveTrain };
	struct Cmd
	{
		CmdKind kind = CmdKind::Raise;
		std::vector<TileRef> points;    // raise and lower: the grid points of a drag, in order
		i32 x = 0, y = 0;               // the start tile, a head or mouth, the train's tile
		i32 x1 = 0, y1 = 0;             // the end tile of a drag, the other head
		u8 piece = 0;                   // the first piece of a track line; the piece a train is put on
		bool reverse = false;           // a train heading backward along its piece
		u32 id = 0;                     // a train to remove
	};

	/** Changes since a revision: the tiles to draw again. */
	struct Changes { u64 revision = 0; bool all = false; std::vector<TileRef> tiles; bool structures = false; };

	class WAYBILLCORE_API Core
	{
	public:
		Core();
		~Core();
		Core(const Core&) = delete;
		Core& operator=(const Core&) = delete;

		void new_game(u64 seed, i32 w, i32 h);
		/** One tick (30 a second at normal speed). */
		void step();
		u64 tick() const;
		u64 hash() const;
		std::vector<u8> save() const;
		bool load(const std::vector<u8>& bytes);

		i32 width() const;
		i32 height() const;
		/** Height of grid point (x, y), 0 <= x <= width, 0 <= y <= height. */
		i32 point(i32 x, i32 y) const;
		Tile tile(i32 x, i32 y) const;
		u64 revision() const;
		Changes changed_since(u64 revision) const;
		std::vector<Bridge> bridges() const;
		std::vector<Tunnel> tunnels() const;
		BridgeView bridge_view(u32 id) const;
		TunnelView tunnel_view(u32 id) const;
		/** Trains on a tile (for removing one with a click). */
		std::vector<u32> trains_on_tile(i32 x, i32 y) const;

		Result test(const Cmd& cmd) const;
		/** test(cmd), and the state as it would be afterwards kept in preview_core() for drawing the ghost: exactly what
		 *  exec(cmd) would make. */
		Result preview(const Cmd& cmd);
		const Core& preview_core() const;
		Result exec(const Cmd& cmd);
		Result undo();
		Result redo();
		bool can_undo() const;
		bool can_redo() const;

		/** The track drag's first piece (TTD's autorail): press point in the start tile (fx, fy in 0..255) and the tile under
		 *  the pointer now. */
		u8 drag_piece(i32 sx, i32 sy, i32 fx, i32 fy, i32 ex, i32 ey) const;

		/** Drawing (wb::present). */
		void tile_parts(i32 x, i32 y, std::vector<Part>& out) const;
		/** alpha 0..1: how far between this tick and the next to draw. */
		std::vector<Train> trains(float alpha = 0.0f) const;
		i32 train_count() const;

		/** The setting "90-degree turns" (default allowed). */
		void set_allow_90(bool allow);
		bool allow_90() const;

		/** A line describing a tile for F8's debug.json (heights, pieces, what is above, trains on it): JSON object text. */
		std::string describe(i32 x, i32 y) const;

	private:
		struct Impl;
		std::unique_ptr<Impl> impl;
	};
}
