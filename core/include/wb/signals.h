// Step 1c: signals, blocks, path reservation, crashes, the signal helper, hints and wait reasons.
// The rules: docs/rules/14-signals.md and 15-crashes.md. The contract with the game: this header (changes after its
// first publication are listed in the notes of step 1c).
//
// Where a signal stands: on one track piece of a plain track tile (one piece, or the two parallel corner pieces SW+NE
// or SE+NW), never on a junction or crossing tile, station, depot, bridge end, tunnel mouth or level crossing. A
// signal faces the trains running one way along its piece ("forward": the piece's own direction, piece_from ->
// piece_to, see types.h; "backward": the other way). A train it faces stops with its head at the end of the piece
// where it would enter it. Trains running the other way pass its back. Block signals may face both ways (a pair on
// one piece); path signals face one way.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "wb/types.h"

namespace wb {

class Sim;
enum class Reason : uint8_t;

// ---- kinds and facings ----

// TTD's six kinds. Block signals: red while a train is in the block behind them. Pre-signals: an entry signal is
// also red while every exit (and combo) signal leading out of its block is red; exit signals are block signals that
// entry signals look at; a combo is both. Path signals: red until a train reserves a path through them to the next
// safe place to stop; a one-way path signal can never be passed from behind.
enum class SignalKind : uint8_t { Block = 0, Entry = 1, Exit = 2, Combo = 3, Path = 4, PathOneWay = 5 };
constexpr int kSignalKindCount = 6;
constexpr bool is_path_signal(SignalKind k) { return k == SignalKind::Path || k == SignalKind::PathOneWay; }
const char* signal_kind_key(SignalKind k);   // "signal_block", "signal_entry", "signal_exit", "signal_combo",
                                             // "signal_path", "signal_path_oneway"
const char* signal_kind_name(SignalKind k);  // English: "Block signal", "Entry pre-signal", ...

// Which trains a signal faces: those running along its piece forward (piece_from -> piece_to), backward, or both
// (block kinds only: a two-way pair).
enum class SignalFacing : uint8_t { Forward = 1, Backward = 2, Both = 3 };

enum class Aspect : uint8_t { Red = 0, Green = 1 };

// A signal of a piece (both directions in one).
struct SignalAt {
  TileXY tile;
  Piece piece = Piece::WE;
  SignalKind kind = SignalKind::Path;
  SignalFacing facing = SignalFacing::Forward;
  friend bool operator==(const SignalAt& a, const SignalAt& b) {
    return a.tile == b.tile && a.piece == b.piece && a.kind == b.kind && a.facing == b.facing;
  }
};

// ---- commands (all undo steps; Sim::test equals Sim::exec as for every command) ----

// Put a signal of `kind` and `facing` on a piece, or change the one there to that kind and facing.
struct BuildSignal {
  TileXY tile;
  Piece piece = Piece::WE;
  SignalKind kind = SignalKind::Path;
  SignalFacing facing = SignalFacing::Forward;
};
// The drag: from the piece on `start` along the track towards `end`, a signal on the first tile and then every
// `every` tiles (counted along the track), each of the first one's kind and facing (relative to the drag's direction
// of travel; if the start piece already has a signal, its kind and facing are used). The walk follows the track
// (through bends, bridges and tunnels) and goes on over junctions: where several ways go on it takes the one heading
// for `end` (straight on when two are as good; it stops only when there is no telling). It ends at the end of the
// track or at the tile nearest to `end`. A tile that cannot carry a signal (a junction tile too) is skipped: the count
// goes on over it and the signal goes on the next tile that can (changed 2026-11-22: it stopped at a junction).
// Existing signals on the way are replaced by the drag's kind and facing. Refused if not one signal can be placed.
struct BuildSignals {
  TileXY start;
  Piece piece = Piece::WE;
  TileXY end;
  SignalKind kind = SignalKind::Path;
  SignalFacing facing = SignalFacing::Forward;
  int32_t every = 4;  // 1..16
};
// Take the signal(s) off one piece (both directions).
struct RemoveSignal {
  TileXY tile;
  Piece piece = Piece::WE;
};
// The remove drag (Ctrl+drag, or the Remove tool): the same walk as BuildSignals, taking off every signal on it.
struct RemoveSignals {
  TileXY start;
  Piece piece = Piece::WE;
  TileXY end;
};
// Place what suggest_signals(sim, tile) shows, as one undo step (refused when it does not know the layout, or when
// everything it suggests is already in place). 2b: when the suggestion carries a passing place (Suggestion::builds),
// its platform tiles and track are built too (the land adjusting as for a station and track), then its signals; the
// outcome lists them in platforms_added, pieces_added, points_moved and signals_added. A refused proposal carries
// the reason of what is in the way.
struct PlaceSuggested {
  TileXY tile;
};

// ---- helpers for the signal tool (pure; no state changes) ----

// The kind a Ctrl+click steps to: Block, Entry, Exit, Combo, Path, PathOneWay, Block...
SignalKind next_signal_kind(SignalKind k);
// The facing a click on an existing signal steps to: Both -> Forward -> Backward -> Both (block kinds);
// Forward <-> Backward (path kinds).
SignalFacing next_signal_facing(SignalKind k, SignalFacing f);
// The piece under the pointer that could carry a signal: (fx, fy) in 1/256 of a tile from the tile's SW corner. On a
// tile with the two parallel corner pieces, the one nearer the pointer. False if the tile cannot carry a signal.
bool signal_piece_at(const Sim& sim, TileXY tile, int fx, int fy, Piece& out);
// The facing for a new signal from where the pointer is: signals stand on the right-hand side of the trains they
// face, so a pointer on the right of the piece's forward direction gives Forward, on its left Backward.
SignalFacing signal_facing_at(Piece p, int fx, int fy);
// The command a click sends: on a piece without a signal, a new `kind` signal facing signal_facing_at; on a piece with
// one, the next facing (ctrl: the next kind, same facing; a two-way block signal turned into a path kind faces
// Forward). Returns false when the tile cannot carry a signal (then `out` is untouched).
bool signal_click(const Sim& sim, TileXY tile, int fx, int fy, SignalKind kind, bool ctrl, BuildSignal& out);
// Can this piece carry a signal? `why` gets the reason when not (SignalNotHere, SignalOnStructure, NoTrack).
bool can_hold_signal(const Sim& sim, TileXY tile, Piece piece, Reason* why = nullptr);

// ---- reading: signals ----

std::vector<SignalAt> signals(const Sim& sim);                 // every signal, by tile (y, then x), then piece
std::vector<SignalAt> signals_on_tile(const Sim& sim, TileXY tile);
bool signal_at(const Sim& sim, TileXY tile, Piece piece, SignalAt& out);
// What a signal shows now for trains running `backward` (false: forward) along its piece. A path signal is green only
// while a train's reserved path runs through it; a block signal by its block (and, for entry and combo, the exits).
Aspect signal_aspect(const Sim& sim, TileXY tile, Piece piece, bool backward);
// Grows whenever a signal is built, changed or removed (rebuild the signal models); tiles are also in changed_since.
uint64_t signals_revision(const Sim& sim);

// ---- reading: reserved track ----

// A piece reserved by a train's path (ahead of it, from the path signal it passed or will pass to its next safe
// place to stop). Draw them as a soft tint while the signal tool is active or a train is selected. Read every frame
// (they change as trains move). `backward`: the train runs the piece backward.
struct ReservedPiece {
  TileXY tile;
  Piece piece = Piece::WE;
  uint32_t train = 0;
  bool backward = false;
};
std::vector<ReservedPiece> reserved_pieces(const Sim& sim);                  // all, by train id, then along its path
std::vector<ReservedPiece> train_reservation(const Sim& sim, uint32_t train);  // one train's, from its head on
PieceMask reserved_on_tile(const Sim& sim, TileXY tile);

// ---- reading: why a train waits (the plain status) ----

// When kind is not None, the game shows this sentence instead of the train's status (TrainInfo::status).
enum class TrainWaitKind : uint8_t {
  None = 0,
  Signal = 1,        // wait_signal: "Waiting at a signal"
  TrainAhead = 2,    // wait_train_ahead: "Waiting for Train {train} to clear the line ahead"
  Junction = 3,      // wait_junction: "Waiting for Train {train} to clear the junction"
  Platform = 4,      // wait_platform: "Waiting for a free platform at {station}"
  WayOut = 5,        // wait_way_out: at an entry pre-signal: "Waiting for a way out to clear"
  NoSafePlace = 6,   // wait_no_safe_place: "Waiting: there is no safe place to stop beyond this signal"
  Wreck = 7,         // wait_wreck: "Waiting for the wreck ahead to be cleared"
  Crashed = 8,       // train_crashed: "Crashed"
  Depot = 9,         // wait_depot: "Waiting in the depot for the line to clear"
};
struct TrainWait {
  TrainWaitKind kind = TrainWaitKind::None;
  uint32_t train = 0;     // the train it waits for (0: not known)
  uint32_t station = 0;   // Platform: the station
  TileXY tile;            // the signal (or depot) it waits at
  Piece piece = Piece::WE;
  uint32_t ticks = 0;     // how long it has waited
};
TrainWait train_wait(const Sim& sim, uint32_t train);
const char* train_wait_key(TrainWaitKind k);           // "wait_junction"
std::string train_wait_text(const Sim& sim, uint32_t train);  // the English sentence ("" when None)

// ---- reading: crashes and wrecks ----

// Trains that meet crash, as in TTD (docs/rules/15-crashes.md): both are wrecked where they are, hold their track,
// and are cleared away (the trains are gone) after kWreckTicks.
constexpr int32_t kWreckTicks = 4400;  // about two and a half minutes at normal speed
struct CrashInfo {
  uint32_t id = 0;        // grows with every crash (show a news line for each new id)
  uint64_t tick = 0;      // when
  TileXY tile;            // where (the first train's head)
  uint32_t train_a = 0;   // the train that ran into
  uint32_t train_b = 0;   // the train it hit
  uint32_t town = 0;      // the nearest town within kTownNameReach ("near Kellen"), else 0
  int32_t clear_in = 0;   // ticks until the wrecks are cleared
};
std::vector<CrashInfo> crashes(const Sim& sim);  // crashes whose wrecks are still on the track, oldest first
bool train_wrecked(const Sim& sim, uint32_t train);
std::string crash_text(const Sim& sim, const CrashInfo& c);  // "Train 3 and Train 5 crashed near Kellen."

// ---- reading: hints (trains that block each other) ----

enum class HintKind : uint8_t {
  Deadlock = 0,     // hint_deadlock: "Train 3 and Train 5 wait for each other at this junction."
  LongWait = 1,     // hint_long_wait: "Train 3 has waited a long time at this signal."
  NoRoute = 2,      // hint_no_route: "Train 3 cannot find a way to Kellen."
  NoSafePlace = 3,  // hint_no_safe_place: "Train 3 has no safe place to stop beyond this signal: add a signal further on."
  Crash = 4,        // hint_crash: "Train 3 and Train 5 crashed here: trains that meet on track without signals crash."
  DepotBlocked = 5, // hint_depot: "Train 3 cannot leave the depot while another train is on this stretch of track."
                    // (2b: a deadlock whose fix is a passing place says "... A passing place would let them pass.")
                    // (2a: while signals are locked, "Train 3 waits in the depot: the line is in use. Signalling lets
                    // trains share a line.", with Hint::locked_by)
};
struct Hint {
  uint32_t id = 0;        // stable while the hint lasts (remember which ones were shown)
  HintKind kind = HintKind::LongWait;
  std::vector<uint32_t> trains;  // the trains it is about, lowest id first
  TileXY tile;            // where: the marker in the world, and where "Show" goes
  uint32_t station = 0;   // NoRoute: the destination (0: a depot)
  bool fix = false;       // the helper knows a fix: suggest_signals(sim, fix_at) shows it,
  TileXY fix_at;          // PlaceSuggested{fix_at} places it ("[Show] [Place them]"). 2b: the fix may be a passing
                          // place (track and platform tiles, Suggestion::builds); DepotBlocked carries one too
  uint64_t since = 0;     // the tick it began
  // 2a: the research node that opens signals while it is still shut, on hints whose cure is signals (Deadlock,
  // DepotBlocked, Crash): show that node's picture, not the signal tool. 0 when signals are open (and in sandbox).
  uint32_t locked_by = 0;
};
std::vector<Hint> hints(const Sim& sim);  // by kind, then id
const char* hint_key(HintKind k);
std::string hint_text(const Sim& sim, const Hint& h);  // the English sentence (with the fix, if any)

// ---- the helper's suggestions ----

// What the helper recognises at a tile.
enum class Layout : uint8_t {
  None = 0,            // layout_none: no track here
  Junction = 1,        // layout_junction: a junction (a branch, a merge, a crossing of lines)
  PassingLoop = 2,     // layout_passing_loop: a passing loop on single track
  Terminus = 3,        // layout_terminus: a terminus station and its fan
  ThroughStation = 4,  // layout_through_station: a station trains run through
  Line = 5,            // layout_line: plain track between junctions (a long double line: one-way path signals)
  Unusual = 6,         // layout_unusual: "This layout is unusual: signal it by hand."
  // 2b (night of 2026-11-23): a single line whose trains cannot pass and where no passing place fits; never known.
  // Suggestion::blocked says what is in the way (show reason_text(blocked), mark blocked_at).
  SingleLine = 7,      // layout_single_line: "No room for a passing place here."
};
const char* layout_key(Layout l);
// Why the helper places a signal (one short sentence each).
enum class SuggestWhy : uint8_t {
  JunctionEntry = 0,  // why_junction_entry: "Trains wait here until their way through the junction is free."
  StationEntry = 1,   // why_station_entry: "Trains wait here until a platform is free."
  PlatformExit = 2,   // why_platform_exit: "A train waits here at its platform until its way out is free."
  LoopEntry = 3,      // why_loop_entry: "A train waits here until the single track ahead is free."
  LineSpacing = 4,    // why_line_spacing: "Splits the line into blocks so trains can follow each other."
};
const char* suggest_why_key(SuggestWhy w);
const char* suggest_why_text(SuggestWhy w);
struct SuggestedSignal {
  SignalAt signal;      // facing is Forward or Backward (one way)
  SuggestWhy why = SuggestWhy::JunctionEntry;
  bool exists = false;  // already there as suggested (draw it as confirmed, not as a ghost)
};
// 2b: a piece of track (or a platform tile with its straight piece) the helper would build.
struct SuggestedPiece {
  TileXY tile;
  Piece piece = Piece::WE;
};
struct Suggestion {
  Layout layout = Layout::None;
  bool known = false;                    // false: say "This layout is unusual ..." (text())
  std::vector<SuggestedSignal> signals;  // by tile, then piece
  std::vector<SignalAt> remove;          // signals the helper would take away (inside a junction)
  std::vector<TileXY> area;              // the tiles it looked at (outline them)
  // 2b: the passing place the helper proposes where trains cannot pass (docs/rules/14-signals.md, "The helper
  // proposes the missing passing place"): a second platform at a one-platform terminus (layout Terminus) or a passing
  // loop on a single line (layout PassingLoop). Draw both lists as a ghost with the signals; PlaceSuggested builds all
  // of it as one undo step, and Sim::test(PlaceSuggested{tile}) gives the price (Outcome::cost) and the land that
  // moves. Both empty: signals only, as before.
  std::vector<SuggestedPiece> track;      // track pieces to add, in building order
  std::vector<SuggestedPiece> platforms;  // platform tiles to add to `station`, each with its straight piece
  uint32_t station = 0;                   // the station that gets the platform tiles (0: none)
  bool builds() const { return !track.empty() || !platforms.empty(); }
  // layout SingleLine (never known): what is in the way of a passing place, and where
  Reason blocked{};
  TileXY blocked_at;
  const char* text() const;              // one sentence about the layout
};
// Cheap enough for every pointer move over a new tile (bounded search, about 64 tiles round the tile).
Suggestion suggest_signals(const Sim& sim, TileXY tile);

namespace present {

// What the game draws for each signal, read every frame (aspects change every tick).
struct SignalView {
  TileXY tile;
  Piece piece = Piece::WE;
  SignalKind kind = SignalKind::Path;
  bool backward = false;  // faces trains running the piece backward
  bool two_way = false;   // the piece has a signal for the other way too
  Aspect aspect = Aspect::Red;
  uint32_t train = 0;     // a green path signal: the train it is green for
  float x = 0, y = 0, z = 0;  // the post's foot (tiles, tiles, levels): beside the track on the right of the trains
                              // it faces, a little inside the piece from the end where they enter it
  float yaw_deg = 0;      // the way its face looks: towards the trains it faces (counter-clockwise from east)
};
std::vector<SignalView> signal_views(const Sim& sim);  // every signal direction, in signals() order
std::vector<SignalView> signal_views_on_tile(const Sim& sim, TileXY tile);

// A wreck's vehicles knocked a little off the rails: per vehicle of a crashed train (engine first), an offset from its
// place on the line, a turn and a tilt. Stable for the wreck (from its id), 0 for a train that is not wrecked.
struct WreckPose {
  float dx = 0, dy = 0;     // tiles
  float yaw_deg = 0;        // added to the vehicle's yaw
  float roll_deg = 0;       // tipped over sideways
};
std::vector<WreckPose> wreck_poses(const Sim& sim, uint32_t train);

}  // namespace present

}  // namespace wb
