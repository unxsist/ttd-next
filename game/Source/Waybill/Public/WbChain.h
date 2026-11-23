// Step 2a: the first chain as the interface sees it (the notes of step 2a-first-chain, the notes of step 2a).
//
// The interface (Ui/*.cpp: the bar, the stock strip, the icon tray, the goal card, the context panel, the research
// screen, the world chips) reads the chain only through here and changes it only through action ids
// (UWbGame::Action). It never reads the core for chain data. Everything is refreshed once a frame in Tick, before the
// interface paints, so every getter is a cheap const reference.
//
// Pictures are names in the picture atlas (art-icons, D.Picture(name, rect)); the list of names this file uses is in
// the notes of step 2a. Words are short English and go through the language table when drawn (WbTr).
//
// Until the core's chain is in (core-chain, core/include/wb/chain.h) the views hold stand-in data (IsStandIn()):
// two goods, a camp and a sawmill near the middle of the map, three nodes and two later ones. The shapes below do not
// change when the real data arrives.
//
// Stability: the interface helpers build against this file. Fields are only ever added; any change is listed in
// the notes of step 2a under "WbChain.h changes".
#pragma once

#include "CoreMinimal.h"

class UWbGame;

// ------------------------------------------------------------------------------------------------ goods and the stock

/** One good. Index is stable (0 logs, 1 timber; more come with every age). */
struct FWbGood
{
	int32 Index = 0;
	FName Id;               // "logs", "timber", "bricks", ...
	FName Picture;          // "good_logs", "good_timber", ...
	FString Name;           // "Logs" (English; WbTr when drawn)
	bool bRaw = false;      // cut or dug from the map (logs); else made at a works (timber)
	bool bInPlay = false;   // open in this game: shown in the stock strip
	// (the recipe strip, the buy tiles): where it comes from and what carries it, from the core's tables
	FName SourcePicture;    // a raw good: the source on the map that gives it ("site_camp"); None for a made good
	FName MadeAtPicture;    // a made good: the works that makes it ("works_sawmill"); None for a raw good
	TArray<int32> MadeFrom; // a made good: the goods its works takes (timber: logs)
	TArray<uint8> Wagons;   // the vehicle kinds (wbg::VehicleKind) that carry it (logs: the log wagon; timber: the open wagon)
	TArray<FName> WagonPictures;    // their side pictures ("veh_log_wagon")
};

/** A chip of the stock strip (top left): one per good in play, then one dimmed chip with a padlock for the next good. */
struct FWbStockChip
{
	int32 Good = 0;         // FWbGood::Index (the locked chip: the next good's index)
	FName Picture;
	int64 Count = 0;
	int64 LastChange = 0;   // the size of the last change (+12 when a load was made, -40 when a bridge was paid)
	double ChangedAt = -1e9;    // FPlatformTime::Seconds() of that change: the strip ticks / flashes for a moment
	bool bLocked = false;   // the "next good" chip: dimmed, a padlock
	FName LockedBy;         // that chip's node (FWbNode::Id), for its hover picture
};

/** A count of one good with its picture (piles, platforms, wagons, costs). */
struct FWbGoodCount
{
	int32 Good = 0;
	FName Picture;
	int32 Count = 0;
	int32 Cap = 0;          // the most there can be (a pile's cap, a wagon's capacity); 0 when there is none
};

// ------------------------------------------------------------------------------------------------ places

enum class EWbSiteKind : uint8 { Camp = 0, Works = 1, Station = 2 };

/** A woodcutters' camp, a works (sawmill) or a station, as its chip over the world and its panel show it. */
struct FWbSite
{
	EWbSiteKind Kind = EWbSiteKind::Camp;
	uint32 Id = 0;          // the core's id of the camp, works or station (the station id is the station's)
	int32 WorksKind = -1;   // a works: FWbWorksKind::Index (0 sawmill)
	FName Picture;          // "site_camp", "works_sawmill", "station"
	FString Name;           // a station's name; "Camp", "Sawmill" for the others (English)
	FIntRect Tiles;         // its footprint in tiles (Min inclusive, Max exclusive)
	FVector Anchor = FVector::ZeroVector;   // the chip's foot in the world (UE units, above the footprint's middle)
	/** What waits there: a camp's log pile; a sawmill's logs in and timber made (not yet counted: none, timber goes
	 *  straight to the stock; the timber stack is drawn from Made); a station's goods on the platform. */
	TArray<FWbGoodCount> Waiting;
	bool bServed = false;   // a camp or works within reach of a station's platform; a station that reaches one
	bool bWorking = false;  // a works turning logs into timber right now (smoke, saw)
	int32 Made = 0;         // a works: goods made in all (its stack grows with it, capped in the drawing)
	/** Who reaches whom: for a camp or works the stations that serve it; for a station the camps and works it reaches
	 *  (as FWbSite indices into Sites(), -1 when not in the list). */
	TArray<int32> Linked;
	bool bLit = false;      // ~23:45: a station being placed would reach this camp or works (its chip lights up)
	int32 Turn = 0;         // quarter turns of the model (camps face their open side away from the wood; a works as placed)
	int32 Stack = 0;        // a works: its output stack as drawn, 0 (bearers) .. 4 (full)
	// ---- ui-panels (2a round 3): why nothing happens here, and what the place makes or takes ----
	uint8 Stall = 0;        // wb::Stall: 0 none, 1 no station in reach, 2 pile full (no train takes it), 3 no input,
	                        // 4 (a station) reaches nothing
	TArray<FWbGoodCount> Makes, Takes;  // per unit (Count) for a camp or works
	int32 TicksPerUnit = 0; // one unit every this many ticks while it works (30 ticks a second)
	uint32 SendsTo = 0;     // a camp: the station its goods go to
};

/** A kind of works the Works tool places (works_kind_<Index>). */
struct FWbWorksKind
{
	int32 Index = 0;
	FName Id;               // "sawmill"
	FName Picture;          // "works_sawmill"
	FString Name;           // "Sawmill"
	FIntPoint Size = FIntPoint(3, 2);   // tiles, before turning
	TArray<int32> Takes;    // goods in (indices)
	TArray<int32> Makes;    // goods out
	bool bLocked = false;
	FName LockedBy;
	uint8 CoreKind = 1;     // the core's works kind (wbg::WorksKindInfo: 0 camp, 1 sawmill)
};

// ------------------------------------------------------------------------------------------------ trains

/** One vehicle with what it holds. */
struct FWbVehicleLoad
{
	uint8 Kind = 0;         // wbg::VehicleKind
	FName Picture;          // "veh_tank_engine", "veh_log_wagon", ... (the side picture)
	bool bEngine = false;
	int32 Good = -1;        // the good it carries (-1: an engine, or a wagon that carries nothing yet)
	FName GoodPicture;
	int32 Amount = 0;
	int32 Capacity = 0;     // 0: carries nothing (engine)
};

enum class EWbCargoState : uint8 { Moving = 0, Loading = 1, Unloading = 2, WaitingFull = 3 };

struct FWbTrainCargo
{
	uint32 Train = 0;
	TArray<FWbVehicleLoad> Vehicles;    // front to back
	EWbCargoState State = EWbCargoState::Moving;
	uint32 AtStation = 0;   // the station it loads or unloads at (0 none)
	TArray<FWbGoodCount> Totals;        // per good: amount aboard and the capacity for it
	uint8 Stall = 0;        // ui-panels (2a round 3): wb::Stall while standing: 5 nothing fits, 6 waits its turn
};

/** One order line's chain flags (the order itself, its station and non-stop are in the core's orders). */
struct FWbOrderFlags
{
	bool bFullLoad = false; // wait for a full load (TTD's "full load"): toggled by order_full_load(_<i>)
	bool bCanFullLoad = false;  // a station order (a depot order cannot wait for a load)
};

// ------------------------------------------------------------------------------------------------ costs

/** What a command costs in goods. bFree: nothing (the basics), shown as no chip at all. */
struct FWbCost
{
	bool bValid = false;    // there is a command to price (a preview is shown)
	bool bFree = true;
	TArray<FWbGoodCount> Needs;     // Count = what it costs, Cap = what the stock has now
	bool bAffordable = true;
	TArray<FWbGoodCount> Missing;   // Count = how many more are needed ("needs 12, you have 5": Count 7)
	bool bLocked = false;   // refused because a node has not opened yet
	FName LockedBy;         // that node's Id
	FName LockedPicture;    // that node's picture
};

// ------------------------------------------------------------------------------------------------ research

enum class EWbDeedKind : uint8 { Made = 0, TrainsRunning = 1, TownsLinked = 2, Stations = 3, Delivered = 4, TrainsOwned = 5 /* trains with an engine and a wagon, in a depot or not */ };

struct FWbDeed
{
	EWbDeedKind Kind = EWbDeedKind::Made;
	FName Picture;          // Made/Delivered: the good's picture; else "deed_trains", "deed_towns", "deed_stations"
	int32 Good = -1;        // Made/Delivered: the good
	int32 Have = 0;
	int32 Need = 0;
	bool bDone = false;
	FString Text;           // short English: "timber made", "trains under way", "towns linked", "stations"
};

/** Open: done, its things can be built. Ready: can be selected. Selected: being worked on (one at a time).
 *  Later: shown locked, not in this step. */
enum class EWbNodeState : uint8 { Ready = 0, Selected = 1, Open = 2, Later = 3 };

struct FWbNode
{
	int32 Index = 0;        // research_select_<Index>
	FName Id;               // "signalling", "engine", "bridges", "brick", "age2"
	FName Picture;          // "node_signalling", ...
	FString Name;           // "Signalling"
	EWbNodeState State = EWbNodeState::Ready;
	/** What it opens, as pictures ("tool_signal", "sig_path", "veh_tender_engine", "tool_tunnel", "bridge_long"). */
	TArray<FName> Opens;
	TArray<FWbDeed> Deeds;
	float Progress = 0.0f;  // 0..1 over all deeds (the tile's ring)
	FIntPoint Cell = FIntPoint(0, 0);   // its place in the tree: column (age order), row
	TArray<int32> After;    // nodes drawn before it (a line from each); none in this step but the "later" ones
	double OpenedAt = -1e9; // FPlatformTime::Seconds() when it opened (a short glow)
	uint32 CoreId = 0;      // the core's node id
};

/** A thing that may be locked, by its action id (tool_signal, tool_tunnel, buy_<kind>, sig_kind_<n>, bridge_long). */
struct FWbLock
{
	bool bLocked = false;
	FName Node;             // the node that opens it
	FName NodePicture;      // its picture (the padlock's hover shows it)
};

// ------------------------------------------------------------------------------------------------ news

enum class EWbNewsKind : uint8 { FirstArrival = 0, NodeOpened = 1, Crash = 2, TrainWaits = 3, DepotBlocked = 4, FirstMade = 5 };

/** An icon of the tray (top right). Newest first. They leave by themselves (Life runs to 0). */
struct FWbNews
{
	uint32 Id = 0;          // news_go_<Id> (the camera goes there), news_dismiss_<Id>
	EWbNewsKind Kind = EWbNewsKind::FirstArrival;
	FName Picture;          // what it is about: the good, the node, the train's engine ("news_crash" for a crash)
	FString Line;           // one short line for the hover (English)
	FIntPoint Tile = FIntPoint(-1, -1);     // where the camera goes (-1: nowhere)
	uint32 Train = 0, Station = 0;
	bool bNew = true;       // not hovered or clicked yet (the dot)
	double PostedAt = 0.0;  // FPlatformTime::Seconds()
	float Life = 1.0f;      // 1 when posted, 0 when gone (fade in the last part)
};

// ------------------------------------------------------------------------------------------------ the chain

class WAYBILL_API FWbChain
{
public:
	explicit FWbChain(UWbGame* InGame);

	/** Once a frame, before the interface paints (UWbGame::Tick). */
	void Tick(float Dt);
	/** A new map or a loaded game: everything again. */
	void Reset();
	/** The chain's action ids; true when Id was one (UWbGame::Action asks first). */
	bool Action(const FString& Id);

	/** True while the core's chain is not in and the views hold stand-in data. */
	bool IsStandIn() const { return bStandIn; }
	/** Sandbox (scripts, the demo, Explore this railway): everything open and free. */
	bool IsSandbox() const { return bSandbox; }

	// ---- goods and the stock ----
	const TArray<FWbGood>& Goods() const { return GoodsV; }
	const FWbGood* Good(int32 Index) const { return GoodsV.IsValidIndex(Index) ? &GoodsV[Index] : nullptr; }
	const TArray<FWbStockChip>& Stock() const { return StockV; }
	int64 StockOf(int32 Good) const;

	// ---- places ----
	/** Every camp, works and station with goods or a link (the world chips; the panels). */
	const TArray<FWbSite>& Sites() const { return SitesV; }
	const FWbSite* Site(EWbSiteKind Kind, uint32 Id) const;
	/** The site whose footprint holds a tile (camps and works; a station's platform). */
	const FWbSite* SiteAt(int32 X, int32 Y) const;
	const TArray<FWbWorksKind>& WorksKinds() const { return WorksKindsV; }
	/** The Works tool's kind (works_kind_<n>). */
	int32 GetWorksKind() const { return WorksKind; }

	// ---- trains ----
	/** A train's vehicles and what each holds (an empty Vehicles: no such train). */
	FWbTrainCargo TrainCargo(uint32 Train) const;
	FWbOrderFlags OrderFlags(uint32 Train, int32 Index) const;

	// ---- costs ----
	/** The cost of what the current tool's preview would build (bValid false when nothing is shown). */
	const FWbCost& PreviewCost() const { return PreviewCostV; }
	/** The cost of buying one vehicle of a kind (the depot's buy tiles). */
	FWbCost VehicleCost(uint8 Kind) const;

	// ---- research ----
	const TArray<FWbNode>& Nodes() const { return NodesV; }
	/** The selected node (the goal card), -1 none. */
	int32 Selected() const { return SelectedV; }
	const FWbNode* SelectedNode() const { return NodesV.IsValidIndex(SelectedV) ? &NodesV[SelectedV] : nullptr; }
	/** The research screen is open (research_open / research_close / Escape). */
	bool IsResearchOpen() const { return bResearchOpen; }
	void SetResearchOpen(bool bOpen) { bResearchOpen = bOpen; }

	// ---- locks ----
	/** Whether the thing an action id stands for is locked, and by which node. Unknown ids are never locked. */
	FWbLock Lock(FName ActionId) const;
	/** The goods a vehicle kind carries (empty: none, an engine or a coach): the buy tiles' good chip. */
	TArray<int32> CarriedBy(uint8 VehicleKind) const;

	// ---- show, don't tell ----
	/** The bar button the selected node's next deed needs (a soft pulse on it): "tool_works", "tool_station",
	 *  "tool_track", "tool_depot", "research_open", ... or "open_depot_<id>" when a train is wanted and a depot stands
	 *  (pulse that depot in the world: its panel buys trains). None when nothing needs doing. */
	FName Pulse() const { return PulseV; }

	// ---- news ----
	const TArray<FWbNews>& News() const { return NewsV; }

	// ---- the scripted player (WbScript.cpp hands these over; docs in WbScript.h) ----
	/** A chain command line (sandbox, action, works, research, fullload, chain plan|cam); false when not one. */
	bool ScriptRun(const TArray<FString>& A, FString& OutError);
	/** An `expect` of the chain; false when the word is not one of them. */
	bool ScriptExpect(const TArray<FString>& A, bool& bOk, FString& Found) const;
	/** A place token: camp:<n>, works:<n>, plan:<name> (map tiles, the tile's middle). */
	bool ScriptTile(const FString& Tok, FVector2D& Out) const;
	/** `until <what> A N SECONDS` of the chain: stock GOOD N, load TRAIN N, waiting STATION N, node NODE 0, made 0 N;
	 *  false when the word is not one of them. */
	bool ScriptUntil(const FString& What, uint32 A, int32 N, bool& bMet) const;
	/** The first view after a new map: moves Best (map tiles) so the camp nearest Near is in view, with Near (a town)
	 *  when they lie close enough together to share the view. False when the map has no camps. */
	static bool FrameCamp(const class UWbGame* Game, const FVector2D& Near, FVector2D& InOutBest, double* InOutYawDeg = nullptr);

private:
	void Fill();            // the views from the core
	void FillPulse();
	void PostNews(EWbNewsKind Kind, FName Picture, const FString& Line, FIntPoint Tile, uint32 Train = 0, uint32 Station = 0);

	UWbGame* Game = nullptr;
	bool bStandIn = false;
	bool bSandbox = false;
	bool bResearchOpen = false;
	int32 WorksKind = 0;
	int32 SelectedV = -1;
	uint32 NextNewsId = 1;
	TArray<FWbGood> GoodsV;
	TArray<FWbStockChip> StockV;
	TArray<FWbSite> SitesV;
	TArray<FWbWorksKind> WorksKindsV;
	TArray<FWbNode> NodesV;
	TArray<FWbNews> NewsV;
	FWbCost PreviewCostV;
	FName PulseV;
	TMap<FString, FVector2D> Plan;     // the script's planned layout (chain plan)
	bool PlanLayout(FString& OutWhy, const FString& Prefix = FString());
	uint64 EventSeq = 0;    // the core's chain events seen
	TSet<uint32> HintsSeen; // crash and waiting hints already in the tray
	bool bFilled = false;   // the first fill after a reset posts no news
	uint64 SeenStockRev = ~0ull;
	friend class FWbChainImpl;
};
