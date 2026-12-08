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
//
// Step 2b, the first age (the notes of step 2b-first-age, the notes of step 2b): everything marked "2b" below was added
// on 2026-11-23 for coal and fuel, ore and iron, passengers, towns that grow, ten nodes, the age's gate and saving.
// Nothing of 2a was renamed or removed. Until the core's age is in (core-age, branch n3-core) the 2b parts hold
// stand-in data: IsAgeStandIn(). Goods are told apart by FWbGood::Id ("coal", "iron"), never by a fixed index: the
// indices follow the core's and settle when it lands (GoodIndex(Id)).
#pragma once

#include "CoreMinimal.h"

class UWbGame;
class UTexture2D;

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
	// ---- 2b ----
	bool bStock = false;    // a good the strip shows because it can be spent: timber, coal, iron
	bool bFuel = false;     // engines burn it (coal)
	bool bPeople = false;   // passengers: counted like a good on platforms and in coaches, never in the stock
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
	// ---- 2b ----
	bool bFuel = false;     // engines burn this good (coal)
	bool bLow = false;      // a fuel good that runs low: less than a few minutes of what the trains burn now (the warning)
	bool bEmpty = false;    // a fuel good at nothing while engines want it: they crawl
	int64 Owed = 0;         // 3d: a delivery to an ask took the stock below nothing: what is owed (Count is then below 0)
	float BurnPerMinute = 0.0f;     // what the company's trains burn of it a minute now (0: nothing burns it)
	float MadePerMinute = 0.0f;     // what came into the stock a minute over the last minutes
	float MinutesLeft = -1.0f;      // Count / (burn - made) when it shrinks; -1 when it does not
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

/** Camp stands for every raw source on the map (2b: a woodcutters' camp, a coal pit, an ore mine: FWbSite::Source says
 *  which); Works for every works the player places (FWbSite::WorksKind: 0 sawmill, 1 ironworks). */
enum class EWbSiteKind : uint8 { Camp = 0, Source = 0 /* 2b: the same value, the better name */, Works = 1, Station = 2 };

/** 2b: why nothing happens at a place (the core's wb::Stall, and three more), for a small picture over it. */
enum class EWbStall : uint8
{
	None = 0,
	NoStation = 1,      // a source or works with no station in reach
	PileFull = 2,       // a source whose pile and station are both full
	NoInput = 3,        // a works with nothing to work
	ReachesNothing = 4, // a station that reaches no source, works or houses
	NothingFits = 5,    // a train at a station: goods wait, none of its wagons takes them
	WaitsTurn = 6,      // a train at a station: a train that came first takes the goods
	Dormant = 7,        // a source whose node has not opened yet (the padlock)
	LacksInput = 8,     // a works with two inputs that has one and not the other: FWbSite::Lacks says which
	NoFuel = 9,         // a train that crawls: the stock has no coal
};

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
	bool bQuiet = false;    // 3b (rule 25): a works of the map nobody has fed yet: no smoke, no crew, no sound
	bool bOfMap = false;    // 3b: a works of the map (not founded: cannot be removed)
	int32 Made = 0;         // a works: goods made in all (its stack grows with it, capped in the drawing)
	/** Who reaches whom: for a camp or works the stations that serve it; for a station the camps and works it reaches
	 *  (as FWbSite indices into Sites(), -1 when not in the list). */
	TArray<int32> Linked;
	bool bLit = false;      // ~23:45: a station being placed would reach this camp or works (its chip lights up)
	int32 Turn = 0;         // quarter turns of the model (camps face their open side away from the wood; a works as placed)
	int32 Stack = 0;        // a works: its output stack as drawn, 0 (bearers) .. 4 (full)
	// ---- ui-panels (2a round 3): why nothing happens here, and what the place makes or takes ----
	uint8 Stall = 0;        // wb::Stall: 0 none, 1 no station in reach, 2 pile full (no train takes it), 3 no input,
	                        // 4 (a station) reaches nothing; 2b: 7 a source asleep until its node opens, 8 a works that lacks
	                        // one of its inputs (Lacks), as EWbStall names them
	TArray<FWbGoodCount> Makes, Takes;  // per unit (Count) for a camp or works
	int32 TicksPerUnit = 0; // one unit every this many ticks while it works (30 ticks a second)
	uint32 SendsTo = 0;     // a camp: the station its goods go to
	// ---- 2b ----
	FName KindId;           // "camp", "pit", "mine", "sawmill", "ironworks", "station" (its model is wk_<KindId>)
	int32 KindAge = 1;      // step 4a: the age its kind belongs to (2 clay pits, brickworks, steelworks; 3 oil wells, refineries, cement works)
	int32 PlacedAge = 0;    // step 4a (rule 25): a works of the map: the age whose pass placed it; 0 founded by the player
	int32 Source = -1;      // a source on the map: 0 camp, 1 coal pit, 2 ore mine (-1: not a source)
	bool bDormant = false;  // a source whose node has not opened: drawn asleep, a padlock on its chip
	FName LockedBy;         // a dormant source: the node that wakes it (FWbNode::Id) ...
	FName LockedPicture;    // ... and that node's picture
	double WokeAt = -1e9;   // FPlatformTime::Seconds() when a source woke (its node opened): a short event at it
	/** A works: one per good it takes (Count waiting to be worked, Cap its yard). The ironworks has two. */
	TArray<FWbGoodCount> Inputs;
	/** A source or works: one per good it makes (Count in its own pile, Cap the pile). */
	TArray<FWbGoodCount> Outputs;
	/** A works that stands still for want of goods: the goods (indices) it has none of. Empty when it works or when
	 *  nothing has ever been brought. The ironworks with ore and no coal: [coal]. */
	TArray<int32> Lacks;
	FName StallPicture;     // Stall as a picture: "stall_no_station", "stall_pile_full", "stall_no_input", "stall_reaches_nothing",
	                        // "stall_dormant", "stall_lacks_input"; None when all is well
	float PerMinute = 0.0f; // a source or works: units a minute while it works (its rate, at normal speed)
	float Recent = 0.0f;    // units it really made in the last game minute
	double LastMadeAt = -1e9;   // FPlatformTime::Seconds() of its last unit
	int32 Pile = 0;         // a source's pile as drawn, 0 (bare) .. 4 (full); a works' input yard the same
	// a station
	int32 Passengers = 0;   // waiting on its platforms
	int32 PassengerCap = 0; // the most that wait here (0: it reaches no houses)
	uint32 Town = 0;        // the town whose houses it reaches (FWbTown::Id; 0 none)
	TArray<int32> GivesGoods;   // goods that come in here to be loaded (a source it reaches; passengers when it has a town)
	TArray<int32> TakesGoods;   // goods it takes off trains (a works it reaches uses them; a town that wants them)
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
	// ---- 2b ----
	FName LockedPicture;    // the picture of the node that opens it
	float PerMinute = 0.0f; // units a minute while it has what it takes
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
	bool bPeople = false;   // 2b: a coach: Good is passengers, Amount the people aboard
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
	// ---- 2b: fuel, the crawl, passengers ----
	bool bBurns = false;    // its engine burns fuel from the stock (the tank engine never does)
	int32 FuelGood = -1;    // what it burns (coal)
	FName FuelPicture;      // "good_coal"
	float BurnPerMinute = 0.0f;     // what it burns a game minute in steam, running or waiting (heavier trains burn more)
	float BurnPer100Tiles = 0.0f;   // no longer used: always 0 (fuel is burnt by time, rule 18)
	bool bCrawling = false; // the stock has no fuel: it runs at a fraction of its speed, with thin steam
	float CrawlFactor = 1.0f;       // that fraction (1 when it runs freely)
	int32 Passengers = 0;   // people aboard, all coaches
	int32 PassengerCap = 0;
	FName StallPicture;     // Stall as a picture: "stall_nothing_fits", "stall_waits_turn", "stall_no_fuel" (Stall 9: it crawls)
};

/** 2b: a vehicle kind as the buy tiles, the bar and the research tree show it. */
struct FWbVehicleInfo
{
	uint8 Kind = 0;         // wbg::VehicleKind (buy_<Kind>)
	FName Id;               // "tank_engine", "tender_engine", "goods_engine", "log_wagon", "open_wagon", "coal_wagon",
	                        // "ore_wagon", "flat_wagon", "coach", "covered_van" (the core's keys)
	FName Picture;          // "veh_<Id>"
	FString Name;
	bool bEngine = false;
	bool bBurns = false;    // an engine that burns fuel
	int32 FuelGood = -1;
	FName FuelPicture;
	float BurnPer100Tiles = 0.0f;   // no longer used: always 0 (fuel is burnt by time, rule 18)
	float BurnPerMinute = 0.0f;     // alone, a game minute in steam; a train's own figure is in FWbTrainCargo
	int32 Good = -1;        // a wagon: what it carries (-1 nothing)
	FName GoodPicture;
	int32 Capacity = 0;
	bool bPeople = false;
	int32 TopSpeedKmh = 0, PowerKw = 0;
	bool bInAge = true;     // offered in this age (false: a later age's)
	bool bLocked = false;
	FName LockedBy, LockedPicture;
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

enum class EWbDeedKind : uint8
{
	Made = 0, TrainsRunning = 1, TownsLinked = 2, Stations = 3, Delivered = 4, TrainsOwned = 5 /* trains with an engine and a wagon, in a depot or not */,
	// ---- 2b ----
	Loaded = 6,             // a raw good loaded onto trains since the game began (coal): Good, picture the good's
	PassengersCarried = 7,  // passengers set down in another town since the game began: "deed_passengers"
	TownsServed = 8,        // towns with a station that trains call at: "deed_towns_served"
	TownSize = 9,           // a town of a size (Need: the size; Have: the largest town's): "deed_town_size"
	SourcesServed = 10,     // sources of a kind served by a station (Good: what they give): "deed_sources"
	NodesOpen = 11,         // the gate: every other node of the age open: "deed_nodes"
	CitiesServed = 12,      // step 3: served towns of a city's size (70 houses): "deed_cities"
	AsksMet = 13,           // 3d (rule 28): asks met since the age began: "deed_asks_met"
};

struct FWbDeed
{
	EWbDeedKind Kind = EWbDeedKind::Made;
	FName Picture;          // Made/Delivered: the good's picture; else "deed_trains", "deed_towns", "deed_stations"
	int32 Good = -1;        // Made/Delivered: the good
	int32 Have = 0;
	int32 Need = 0;
	bool bDone = false;
	FString Text;           // short English: "timber made", "trains under way", "towns linked", "stations"
	// ---- 2b ----
	int32 Tier = -1;        // TownSize: the tier the size stands for (EWbTownTier as a number: 1 village .. 3 city)
	uint32 Town = 0;        // TownSize: the town nearest to it now (the card's "go there")
	// ---- 2b, the wait (playtest 2b findings 1 and 7) ----
	bool bCounts = false;   // it counts up by itself while the trains run (made, loaded, delivered, carried, a town's size)
	float PerMinute = 0.0f; // bCounts: how fast it went over the last few minutes, per minute at normal speed (0: standing
	                        // or not measured yet)
	float MinutesLeft = -1.0f;  // bCounts: at that rate, minutes at normal speed until Need (-1: unknown; 0: done)
	bool bSinceAge = false; // step 3: counted since its age began (its hover: "Since this age began")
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
	// ---- 2b ----
	int32 Age = 0;          // the age it belongs to (0 the first)
	bool bGate = false;     // the age's gate ("The next age"): the door to the next age, opening it ends the age
	/** The controls that wake when it opens, as action ids ("tool_signal", "buy_3", "works_kind_1", "tool_tunnel",
	 *  "bridge_long", "station_big"), each with the bar button it lives under in Buttons (same length:
	 *  "tool_signal", "trains", "tool_works", "tool_tunnel", "tool_bridge", "tool_station"). */
	TArray<FName> Unlocks;
	TArray<FName> Buttons;
};

/** A thing that may be locked, by its action id (tool_signal, tool_tunnel, buy_<kind>, sig_kind_<n>, bridge_long). */
struct FWbLock
{
	bool bLocked = false;
	FName Node;             // the node that opens it
	FName NodePicture;      // its picture (the padlock's hover shows it)
};

// ------------------------------------------------------------------------------------------------ news

enum class EWbNewsKind : uint8
{
	FirstArrival = 0, NodeOpened = 1, Crash = 2, TrainWaits = 3, DepotBlocked = 4, FirstMade = 5,
	// ---- 2b ----
	TrainCrawls = 6,        // a train out of coal ("stall_no_fuel"; goes with CoalLow, one icon for all of them)
	CoalLow = 7,            // the stock's fuel runs low
	TownGrew = 8,           // a town rose a tier (hamlet to village ...): its picture
	WorksStarved = 9,       // a works lacks an input for a while: the works' picture, FWbNews::Good what it lacks
	AgeDone = 10,           // the age's gate opened
	SourceWoke = 11,        // coal pits or ore mines woke (their node opened): the camera goes to the nearest
	// ---- n5-first ----
	TrainStuck = 12,        // a train cannot do its job (FWbTrainTrouble): the engine's picture with the trouble's mark;
	                        // it stays while the trouble lasts; a click leads to the cure (cure_<train>)
};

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
	// ---- 2b ----
	int32 Good = -1;        // the good it is about (-1 none)
	uint32 Town = 0;        // the town it is about
};

// ------------------------------------------------------------------------------------------------ 2b: towns

enum class EWbTownTier : uint8 { Hamlet = 0, Village = 1, Town = 2, City = 3 };

/** What a town wants and what it got (timber and coal, once "Town supplies" is open). */
struct FWbTownWant
{
	int32 Good = 0;
	FName Picture;
	bool bOpen = false;     // towns want it now (its node is open); else shown dimmed with the node's padlock
	FName LockedBy, LockedPicture;
	int64 Got = 0;          // delivered to this town in all
	float Fed = 0.0f;       // 0..1: how well it is supplied now (1: as much as speeds its growth fully)
	double GotAt = -1e9;    // FPlatformTime::Seconds() of the last delivery
};

/** A building site of a growing town: a plot being built on, or a piece of street being laid. It settles into the
 *  house (the town's houses are redrawn the moment Progress reaches 1). */
struct FWbBuildSite
{
	uint32 Id = 0;
	uint32 Town = 0;
	FIntPoint Tile = FIntPoint(-1, -1);
	FVector World = FVector::ZeroVector;    // the middle of the tile on the land
	int32 Kind = 0;         // 0 a house, 1 a larger building (terrace, shop), 2 a piece of street
	int32 Turn = 0;         // quarter turns: the side it faces its street
	float YawDeg = 0.0f;    // the same as the house's front will be (wbg::House::yaw_deg: degrees counter-clockwise from east)
	int32 Size = 0;         // the building-site model: 0 small, 1 large
	float Progress = 0.0f;  // 0 just begun .. 1 the house stands (it leaves the list then)
	double StartedAt = 0.0; // FPlatformTime::Seconds()
};

/** A kind of building a town has, with how many: its houses by kind and the landmarks its class has brought. */
struct FWbTownBuilding
{
	FName Id;               // "cottage", "terrace", "shop", "inn", "farm", "church", "town_hall", "square" (wbg::HouseKind)
	FName Picture;          // "house_<Id>"
	int32 Count = 0;
	bool bLandmark = false; // a church, an inn, a town hall, a square
};

struct FWbTown
{
	uint32 Id = 0;          // the core's town id (open_town_<Id>)
	FString Name;
	FName Picture;          // "town_hamlet", "town_village", "town_town", "town_city"
	FIntPoint Centre = FIntPoint(0, 0);
	FIntRect Tiles;         // its bounds
	FVector Anchor = FVector::ZeroVector;   // where its label hangs
	int32 Houses = 0;
	int32 Size = 0;         // the number research asks for (people)
	EWbTownTier Tier = EWbTownTier::Hamlet;
	FString TierName;       // "Hamlet", "Village", "Town", "City"
	int32 NextTierAt = 0;   // the size of the next tier (0: a city already)
	float TierProgress = 0.0f;  // 0..1 from this tier's size to the next
	float Growth = 0.0f;    // 0..1 towards its next house (the bar)
	int32 Pace = 0;         // 0 asleep (nobody serves it), 1 slow, 2 steady, 3 fast (supplied as well)
	bool bServed = false;   // a station reaches its houses
	bool bLinked = false;   // joined to another town by track (the "towns linked" deed counts it)
	TArray<int32> Stations; // its stations (indices into Sites())
	int32 Waiting = 0;      // passengers waiting at all its stations
	int64 Left = 0, Arrived = 0;    // passengers who left from here / got off here, in all
	float PassengersPerMinute = 0.0f;   // both ways, over the last minutes
	TArray<FWbTownWant> Wants;
	TArray<FWbBuildSite> Sites;     // what is being built there now
	double GrewAt = -1e9;   // FPlatformTime::Seconds() when a house last finished
	// 3d (rule 28), on a demand map: the houses it may reach on passengers, whether it waits there for its ask (the
	// stall), gift houses still to be built; blocked: no plot and no street left (rule 19)
	int32 Room = 0; bool bWaits = false; int32 GiftLeft = 0; bool bBlocked = false;
	bool bHemmedIn = false;     // 3d round two: no room for its next gift: it opens no new ask until freed
	double TierAt = -1e9;   // ... when it last rose a tier (the celebration)
	FIntPoint GrewTile = FIntPoint(-1, -1);  // where that house stands
	bool bLit = false;      // a station being placed would serve this town (its label or chip lights up)
	// ---- its gains (the last round) ----
	TArray<FWbTownBuilding> Buildings;  // what it is made of now, by kind (only kinds it has); the landmarks among them
	int32 Landmarks = 0;    // churches, inns, town halls and squares it has now
	int32 Built = 0;        // houses it has built since the game began (the core's count, kept in the save)
	int32 Rebuilt = 0;      // houses it has rebuilt larger since this map was started or loaded (not kept in the save)
	double RebuiltAt = -1e9;    // FPlatformTime::Seconds() of the last of those
};

// ------------------------------------------------------------------------------------------------ 2b: goods on the move

/** Goods that were made, loaded, set down, spent or burnt: each with a place on the map and a count, so the interface
 *  can fly them between that place and the stock strip. Stock says what the strip's count did. */
enum class EWbGoodsEventKind : uint8
{
	Made = 0,       // a works made it (timber, iron): from the works to the strip
	Loaded = 1,     // onto a train at a station (a raw stock good, coal, counts in the stock here)
	Unloaded = 2,   // off a train at a station (to a works; the stock does not change)
	Spent = 3,      // the stock paid for something built: from the strip to the place
	Refund = 4,     // undo gave it back: from the place to the strip
	Burned = 5,     // a train's fuel, a few at a time: from the strip to the engine
	Delivered = 6,  // to a town that wants it (used up there)
	Boarded = 7,    // passengers got on
	Alighted = 8,   // passengers got off in another town
};

struct FWbGoodsEvent
{
	uint64 Seq = 0;         // only grows; remember the last you showed
	EWbGoodsEventKind Kind = EWbGoodsEventKind::Made;
	int32 Good = 0;
	FName Picture;
	int32 Count = 0;        // always positive
	int32 Stock = 0;        // what the stock's count of Good did: +Count, -Count, or 0 (it did not change)
	FIntPoint Tile = FIntPoint(-1, -1);
	FVector World = FVector::ZeroVector;    // where on the map (a little above the thing)
	double At = 0.0;        // FPlatformTime::Seconds()
	uint32 Train = 0, Station = 0, Works = 0, Town = 0;     // whichever it is about (the core's ids)
	/** Boarded/Alighted on a map without the age's rules (the demo railway, a 2a map): the core carries nobody there, so
	 *  people get on and off a coach train only as scenery when it stops at a station (a few per coach, Stock 0, no
	 *  count anywhere). False for everything the core really did. */
	bool bScenery = false;
};

/** Something happened in the world worth a flourish or a sound. */
enum class EWbWorldEventKind : uint8
{
	NodeOpened = 0,     // Id: the node's index
	GateOpened = 1,     // the age is done (Id: the gate node's index)
	WorksPlaced = 2,    // Id: the works
	SourceWoke = 3,     // Id: the source
	HouseStarted = 4,   // a building site appeared (Id: the town)
	HouseBuilt = 5,     // it settled into a house (Id: the town)
	TownTier = 6,       // a town rose a tier (Id: the town)
	CrawlBegan = 7,     // Id: the train
	CrawlEnded = 8,     // Id: the train
	Saved = 9,          // the game saved itself or was saved (Id: 1 by hand)
	WorksStarted = 10,  // a works began to work (Id: the works)
	WorksStopped = 11,  // ... stood still (Id: the works)
};

struct FWbWorldEvent
{
	uint64 Seq = 0;
	EWbWorldEventKind Kind = EWbWorldEventKind::NodeOpened;
	uint32 Id = 0;
	FName Picture;
	FIntPoint Tile = FIntPoint(-1, -1);     // (-1: nowhere on the map)
	FVector World = FVector::ZeroVector;
	double At = 0.0;
};

// ------------------------------------------------------------------------------------------------ 2b: the age

struct FWbAge
{
	int32 Index = 0;        // 0 the first age
	FName Id;               // "age_1" .. "age_6"
	FName Picture;          // "age_1" ..
	FString Name;           // "The first age" (English; the names are open)
	bool bCurrent = false;
	bool bDone = false;     // its gate opened
	bool bInGame = false;   // built (the first only, in 2b)
	int32 Gate = -1;        // its gate node (index into Nodes())
	int32 NodesOpen = 0, NodesTotal = 0;
	double DoneAt = -1e9;   // FPlatformTime::Seconds() when the gate opened
};

// ------------------------------------------------------------------------------------------------ step 3: the turn of an age

/** Step 3 (the notes of step 3-second-age section 8, docs/rules/23-the-step-into-an-age.md): the step into an age as the
 *  game plays it. The core turns the age in one tick (the age, its sources, the towns' new houses, the tree); the game
 *  draws that over ten seconds, and everything that draws a part of it (the world's houses, the new sources, the
 *  engines, the tray, the bar, the goal card, the guide) reads its beat from here. The world and the bar stay live;
 *  Esc or a click on the world skips to the end (FWbChain::TurnSkip). Nothing here is game state. */
/** Step 4a (game-age3): when each thing of a turn happens, seconds from its start. One table an age: the second age's
 * as step 3 built it (turn.* tune keys), the third's as the notes of step 4a-third-age section 10 (turn3.*). A beat that
 *  an age does not have is negative. Every drawer reads its moment from here, never a number of its own. */
struct FWbTurnBeats
{
	float WaveAt = 2.0f, WaveEnd = 6.0f;        // the re-dressed houses, a ring every WaveRing from each town's centre
	float WaveRing = 0.25f;
	float SignalsAt = -1.0f, SignalsEnd = -1.0f; // the signals in view flick to colour lights, one after another
	float SourcesAt = 3.0f, SourcesEnd = 5.0f;   // the new sources and works land, nearest the view first
	float WhistleAt = 4.0f, WhistleEnd = 6.5f;   // every steam engine in view whistles once
	float WellsAt = 4.0f;                        // the tray grows the age's wells
	float WorksAt = 5.5f;                        // the Works button wakes (negative: not this age)
	float DepotAt = -1.0f;                       // the depot button lifts with the age's first engine under its padlock
	float ResearchAt = 6.0f;                     // the research button's numeral turns
	float BridgeAt = 6.5f;                       // the bridge button shows the age's bridge under its padlock
	float GoalAt = 7.0f;                         // the goal card comes back as a page
	float GuideAt = 9.0f;                        // the guide's sign (pin, ghost) comes
	float TicketGoneAt = 9.0f;                   // the ticket slides into the research button
	// the camera: leg 1 from 0 to Leg1S to the town; leg 2 from Leg2At for Leg2S on to the focus (or back)
	float Leg1S = 1.5f, Leg2At = 7.0f, Leg2S = 2.5f;
	float TownTiles = 16.0f, FocusTiles = 0.0f;  // tiles across at the town; at the focus (0: from what must be in view)
};

struct FWbTurn
{
	FWbTurnBeats B;             // step 4a: this turn's moments (by its age)
	/** Step 4a: the turn's focus as the core names it (the third age: the first refinery and its well, the served town
	 *  nearest them); 0 none (the second age: the camera finds its own town and the guide's ghost). */
	uint32 FocusWorks = 0, FocusSource = 0, FocusTown = 0;
	/** Step 4a: each works the turn placed on the map (the core's works id): the second it lands. */
	TMap<uint32, float> Works;
	/** Step 4a: the signals flick to colour lights in this turn (the third age: every signal, look only). */
	bool bSignals = false;
	/** Step 4a: a long way from the town to the focus: the second leg is a cut behind a short fade (FadeAt its middle). */
	bool bCut = false;
	bool bOn = false;           // playing now (from the turn's tick until Length, or a skip)
	uint64 Serial = 0;          // grows with every turn begun (a reader remembers the last it saw)
	int32 Age = 1;              // the age it steps into (FWbAge::Index: 1 the second)
	bool bReal = false;         // the core turned (false: a script's staging of the event, `turn stage`)
	float T = 100.0f;           // seconds since it began; Length or more once done or skipped
	float Length = 10.0f;
	bool bSkipped = false;
	double SkippedAt = -1e9;    // FPlatformTime::Seconds()
	FVector2D Focus = FVector2D::ZeroVector;   // the view's middle when it began (map tiles)
	/** Each re-dressed house (its tile): the second it rebuilds, a ring every 0.25 s from its town's centre. */
	TMap<FIntPoint, float> Houses;
	/** Each source the turn placed (a clay pit, by the core's works id): the second it appears. */
	TMap<uint32, float> Sources;
	/** The towns whose centres re-dressed (the core's ids), with the second their wave starts (their bells). */
	TMap<uint32, float> Towns;
	/** Step 3 round 2: the camera's glide to the nearest town that re-dresses (turn.camera): on while it glides or holds;
	 *  any camera move, key or click of the player cancels it where the camera is. */
	bool bCam = false;
	FVector CamFocus0 = FVector::ZeroVector, CamFocus1 = FVector::ZeroVector;
	double CamDist0 = 0.0, CamDist1 = 0.0;
	FVector CamWrote = FVector::ZeroVector;
	double CamWroteDist = 0.0;
	/** step 3 round 2 (the second tester): at the goal card's return the camera goes on to the guide's first thing to
	 *  build (the brickworks' ghost with its clay pit in view) and stays there; none: back to where it was. */
	bool bCam2 = false, bCam2Set = false;
	FVector CamFocus2 = FVector::ZeroVector;
	double CamDist2 = 0.0;
	double CamAcross0 = 40.0;     // tiles across the view when the turn began
	/** 0 before At, rising to 1 over Dur seconds after; 1 once done or skipped (or when no turn plays). */
	float Beat(float At, float Dur) const { return bOn ? FMath::Clamp((T - At) / FMath::Max(0.001f, Dur), 0.0f, 1.0f) : 1.0f; }
	/** True while the turn plays and its clock has not reached At. */
	bool Before(float At) const { return bOn && T < At; }
};

// ------------------------------------------------------------------------------------------------ 2b: life (for WbPeople, WbWorksLife)

/** A train taking goods on or setting them down, with the works or source they go to or come from: the crane swings
 *  while this is listed. */
struct FWbLoadingAt
{
	uint32 Train = 0, Station = 0;
	int32 Site = -1;        // the source or works (index into Sites()) the goods come from or go to; -1 none in reach
	int32 Good = -1;
	bool bLoading = true;   // else unloading
	FIntPoint Tile = FIntPoint(-1, -1);     // the platform tile nearest that site (where the crane or the men stand)
	FVector World = FVector::ZeroVector;
	FIntPoint WagonTile = FIntPoint(-1, -1);    // the tile of the first wagon that takes or gives the good
	double Since = 0.0;     // FPlatformTime::Seconds()
};

/** The real count behind the people on a platform. */
struct FWbPlatformPeople
{
	uint32 Station = 0;
	uint32 Town = 0;        // the town they come from (0: the station reaches no houses, nobody waits)
	int32 Waiting = 0;
	int32 Cap = 0;
	TArray<FIntPoint> Tiles;    // the station's platform tiles
	bool bBoarding = false;     // a train takes passengers on now
	bool bAlighting = false;    // a train sets passengers down now
	uint32 Train = 0;           // that train
	int32 JustAlighted = 0;     // people set down in the last seconds (they walk off into the town)
	double ChangedAt = -1e9;
};

// ------------------------------------------------------------------------------------------------ 2b: the guide

/** A ring in the world round what the next step is about. */
/** Step 3 round 2: a rail command of the guide as plain numbers (wbg::Cmd's kind, places and first piece). */
struct FWbGuideCmd { int32 Kind = 0, X = 0, Y = 0, X1 = 0, Y1 = 0, Piece = 0; };

struct FWbGuideRing
{
	FName Kind;             // "source", "works", "town", "station", "depot", "train"
	FName Picture;          // what it is ("site_pit", "town_village", ...)
	uint32 Id = 0;          // the core's id of that thing
	FIntRect Tiles;         // its footprint
	FVector World = FVector::ZeroVector;    // the middle, on the land
	float RadiusUU = 600.0f;
};

/** n5-first: one link of the first chain on the goal card (camp, station, train, station, sawmill, timber). */
struct FWbChainLink
{
	FName Id;               // "camp", "camp_station", "train", "works_station", "works", "timber"
	FName Picture;          // the recipe row's pictures: "site_camp", "pic_station", "pic_veh_log_wagon_loaded", "works_sawmill", "good_timber"
	bool bDone = false;     // it exists (ticked)
	bool bTrouble = false;  // it exists but does not do its part (a train whose orders take its logs nowhere)
};

/** Show, don't tell: one thing at a time. Button is Pulse(). Nothing nags: a step that was shown for a while with no
 *  answer goes quiet (bQuiet) until something changes. */
/** s3c (after M16): one line of the log. A goal names the place and the good, never a button; a met
 *  goal turns into its done form; a fact or an alert says what happened and why. The text is English and is drawn
 *  through the language table (its patterns translate the names' sentences). */
/** 3d (docs/rules/28-demand.md): a town's open ask as the core shows it (FWbAsk's fields, as plain values). */
struct FWbAsk
{
	uint32 town = 0; int32 cx = 0, cy = 0; uint8 good = 1;
	int32 amount = 0, come = 0, gift = 0;     // come 0..amount; gift: the houses it builds when met
	bool invitation = false;                  // no station serves the town yet (dimmed)
	bool waits = false;                       // the town waits at its room for it (the red edge)
	uint32 number = 1; uint64 opened_tick = 0;
	TArray<uint32> stations, trains;          // the stations that take it for the town; the trains that bring it
	bool hemmed_in = false;                   // round two: no room for its gift (it stays open and is met; no next ask)
};

/** 3d: an ask just met (its ticket shows the stamp until the town's next ask opens). */
struct FWbAskMet
{
	int32 Good = -1, Amount = 0, Gift = 0;
	uint64 Tick = 0;        // the game tick it was met
};

struct FWbLogLine
{
	FString Key;                // stable: "b_camp", "train_2_waits", "node_7" ...
	FString Text;               // the line as it reads now (the done form once done)
	bool bGoal = false;         // a goal (open or done); else a fact or an alert
	bool bDone = false;
	bool bAlert = false;        // a wait or a refusal, with its reason
	double At = 0.0;            // when it came or last changed (the panel's brief mark)
	FVector Place = FVector::ZeroVector;
	bool bPlace = false;        // a click moves the camera there
};

struct FWbGuide
{
	FName Step;             // a stable key: "serve_camp", "place_sawmill", "serve_works", "build_depot", "buy_train",
	                        // "second_train", "second_camp", "link_towns", "more_stations", "serve_pit", "coal_train",
	                        // "serve_town", "passenger_train", "supply_town", "serve_mine", "place_ironworks",
	                        // "feed_ironworks_ore", "feed_ironworks_coal", "buy_coal_engine", "grow_town", "choose_node",
	                        // "feed_engines" (trains crawl), "wait_faster" (bWait), None when nothing needs doing
	FName Button;           // the bar button to glow (== Pulse())
	FName Tile;             // the tile inside that button's tray to glow ("works_kind_1", "buy_6"); None
	TArray<FWbGuideRing> Rings;     // at most two: where it is about (a pit to serve, the two towns to link)
	int32 Node = -1;        // the node it works towards (index), and the deed of it
	int32 Deed = -1;
	FName Good;             // the good it is about (its picture), None
	bool bQuiet = false;    // shown long enough: draw nothing until Step changes
	bool bOneLeft = false;  // step 3 round 2: one deed of the selected node is left (its row on the goal card glows; never quiet)
	double Since = 0.0;     // FPlatformTime::Seconds() when Step became this
	// 2b (playtest findings 1 and 7): Step "wait_faster": the selected deed only counts by itself and nothing was built
	// for a minute: Rings[0] is what makes it go faster (an unserved camp, pit or mine of that good, a town without a
	// station, the town on the line that wants timber). One ring, gone at the next build; never again for that deed
	// once a source was added. Button and Tile are None: the ring is the whole hint.
	bool bWait = false;
	// ---- n5-first (2026-11-23 evening): the first chain led by the hand (the notes of step 2b, "first") ----
	/** True until the first timber is in the stock: the goal card shows the chain as a row of pictures (Links), the
	 *  step never goes quiet, and the world shows a ghost of the thing to build (Ghost) where it can. */
	bool bFirst = false;
	TArray<FWbChainLink> Links;
	int32 Present = -1;     // the link being worked on (index into Links), -1 none
	/** A thing to build, suggested where it fits (a works beside a station). One click on it builds it. */
	bool bGhost = false;
	int32 GhostKind = 1;    // the core's works kind (1 sawmill, 4 ironworks)
	FIntRect GhostTiles;    // its footprint (Min inclusive, Max exclusive)
	int32 GhostX = 0, GhostY = 0, GhostTurn = 0;    // the PlaceWorks command (x, y, dir)
	uint32 GhostStation = 0;    // the station it is beside
	/** The bar buttons and panel buttons to glow besides Button and Tile ("depot_new", "buy_5", "order_add",
	 *  "depot_go", "train_depot", "depot_sell_last"). */
	TArray<FName> Glow;
	/** n5-first round 2: a ghost of a rail command for the first chain's present step (a station by the camp or by the
	 *  sawmill, the line between them, the depot beside it): drawn by the tools' own preview while no tool is in hand,
	 *  built by one click on it. CmdKind: wbg::CmdKind as a number (0: none). Never after the first timber. */
	FName CmdGhost;         // "station", "track", "depot"; None
	int32 CmdKind = 0;
	int32 CmdX = 0, CmdY = 0, CmdX1 = 0, CmdY1 = 0, CmdDir = 0, CmdPiece = 0;
	FIntRect CmdTiles;      // what it covers (Max exclusive)
	/** No line could be suggested: a dotted line between the two stations' nearest ends (map tiles), builds nothing. */
	bool bHintLine = false;
	FVector2D HintA = FVector2D::ZeroVector, HintB = FVector2D::ZeroVector;
	TArray<FWbGuideCmd> HintCmds;   // step 3 round 2: the runs and curves of the dotted way (one click on it builds them); empty: none fits
	uint32 Train = 0;       // the train the step is about (orders, wagons), 0 none
	/** 3b (never a dead end): the lead's own click was tested and the stock is short: the step became "wait_goods",
	 *  nothing glows that would be refused; PayFor is the control it would have lit (its chip shows the good and
	 *  PayHave / PayNeed), PayStep the step it waits to give. PayGood -1: payable (or nothing to pay). */
	/** 3b (lead, then let go): which line the player is on. 1: the first line, every act shown as a ghost and pinned
	 *  (the ghost never builds: the player builds it with the tool); 2: the second line, only the two ends pinned, no
	 *  ghosts; 3: from the third, the goal row alone (the pins come back after guide.pin_idle_s with nothing done). */
	int32 LineNo = 1;
	/** 3b: after the first line the guide's own plan is not shown, but kept (scripts build at it: `xplan`): the command
	 *  ghost and the dotted way it would have shown. */
	int32 HidKind = 0, HidX = 0, HidY = 0, HidX1 = 0, HidY1 = 0, HidDir = 0, HidPiece = 0;
	TArray<FWbGuideCmd> HidHint;
	int32 PayGood = -1;
	int64 PayHave = 0, PayNeed = 0;
	FName PayFor, PayStep;
	FVector GoTo = FVector::ZeroVector;     // where "go there" takes the camera (the ghost, the ring, the train)
	bool bGoTo = false;
};


/** n5-first: why a train cannot do its job, and the cure (docs/rules/21-trains-that-cannot-work.md). */
enum class EWbTrouble : uint8
{
	None = 0,
	StuckGoods = 1,         // goods aboard (or that it loads) that no station on its orders takes: Good says which
	NothingToCarry = 2,     // no station on its orders gives anything its wagons carry (wrong wagons, no wagons)
	NoRoute = 3,            // no orders, or fewer than two stations
};
struct FWbTrainTrouble
{
	uint32 Train = 0;
	EWbTrouble Kind = EWbTrouble::None;
	int32 Good = -1;        // StuckGoods: the good; NothingToCarry: the good its stations give (the wagon to buy)
	FName Picture;          // the good's picture (StuckGoods, NothingToCarry), "pic_station" (NoRoute)
	int32 Aboard = 0;       // StuckGoods: how many are aboard now
	// the cure
	int32 CureWorksKind = -1;   // StuckGoods: FWbWorksKind::Index of the works that takes the good (the sawmill)
	uint32 CureStation = 0;     // ... the station on its orders it goes beside
	uint32 CureTown = 0;        // 3d: StuckGoods on a demand map: a town elsewhere that asks for the good
	uint8 CureWagon = 0xFF;     // NothingToCarry: the vehicle kind to buy (the log wagon); 0xFF none
	double Since = 0.0;         // FPlatformTime::Seconds() since when it holds
	bool bShown = false;        // held long enough to be told (a train being set up is not nagged at)
};

// ------------------------------------------------------------------------------------------------ 2b: saving

/** A saved game: three autosaves (auto_0 the newest) and five slots by hand (slot_0 .. slot_4). Files live in the
 *  game's Saved/Games folder: <Id>.wbsave, <Id>.json (these facts), <Id>.jpg (the picture of the map). */
struct FWbSaveSlot
{
	FName Id;               // "auto_0", "auto_1", "auto_2", "slot_0" .. "slot_4" (load_<Id>, save_<Id> for slots)
	int32 Index = 0;
	bool bAuto = false;
	bool bUsed = false;     // a save is in it
	bool bLatest = false;   // the newest of all (Continue loads it)
	bool bLoadable = true;  // false: written by a newer build than this one
	FString Name;           // the player's name for it, or the largest town's ("Marlow")
	FString File;           // full path of the .wbsave
	FString PictureFile;    // full path of the .jpg ("" when there is none)
	TWeakObjectPtr<UTexture2D> Picture;     // the picture, loaded when first asked (FWbChain::SavePicture)
	FDateTime When;         // local time it was written
	FString WhenText;       // "23 Nov"
	int32 Age = 0;          // FWbAge::Index
	FString AgeName;
	double Hours = 0.0;     // hours played
	int32 Trains = 0, Towns = 0, NodesOpen = 0, NodesTotal = 0;
	int64 Stock[3] = { 0, 0, 0 };   // timber, coal, iron at the time
	uint64 Seed = 0;
	int32 Version = 0;      // the save's version
	bool bStandIn = false;  // stand-in data (no file)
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
	/** 2b: true while the core's age is not in and the 2b views hold stand-in data. */
	bool IsAgeStandIn() const { return bAgeStandIn; }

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
	/** Step 3: the tree has a page for each age played (0 the first); the page shown (the age being played until the
	 *  player turns to another: research_page_<n>, research_page_prev / _next, PageUp / PageDown). */
	int32 ResearchPage() const { return ResearchPageV < 0 ? AgeV : FMath::Clamp(ResearchPageV, 0, AgeV); }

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

	// ================================================================================================ 2b: the first age
	// ---- goods ----
	/** The index of a good by its id ("coal", "iron_ore", "iron", "passengers"), -1 when the game has none such. */
	int32 GoodIndex(FName Id) const;

	// ---- towns ----
	const TArray<FWbTown>& Towns() const { return TownsV; }
	const FWbTown* Town(uint32 Id) const;
	/** The town whose houses, streets or centre hold a tile (a click on a house opens its card), nullptr none. */
	const FWbTown* TownAt(int32 X, int32 Y) const;
	/** Every building site of every town, in one list (the same as each town's Sites). */
	const TArray<FWbBuildSite>& BuildSites() const { return BuildSitesV; }

	/** A station being placed (the Station tool's ghost): the houses it would reach and the town it would serve (0
	 *  houses: none; that town's FWbTown::bLit is set meanwhile). */
	int32 GhostHouses() const { return GhostHousesV; }
	uint32 GhostTown() const { return GhostTownV; }

	// ---- trains ----
	/** The most wagons a train may have now, and the most platform tiles a station (more come with research). */
	int32 MaxWagons() const { return MaxWagonsV; }
	int32 MaxStationTiles() const { return MaxStationTilesV; }
	/** Every vehicle kind of the game, in buy order (engines first). */
	const TArray<FWbVehicleInfo>& Vehicles() const { return VehiclesV; }
	const FWbVehicleInfo* Vehicle(uint8 Kind) const;
	/** A train crawls for want of fuel (TrainCargo(train).bCrawling without the copy). */
	bool IsCrawling(uint32 Train) const { return CrawlingV.Contains(Train); }
	/** The first age's rules run on this map (passengers are counted, towns grow, engines burn coal): a map made with
	 *  pits and mines. False: step 2a's game (or a sandbox of old). */
	bool IsAge() const { return bAgeRules; }
	/** How many trains crawl now. */
	int32 CrawlingCount() const { return CrawlingV.Num(); }

	// ---- goods on the move, and what happened ----
	/** The last 96 goods events, oldest first; Seq only grows (it is not reset by a new map). */
	const TArray<FWbGoodsEvent>& GoodsEvents() const { return GoodsEventsV; }
	uint64 GoodsEventSeq() const { return GoodsSeq; }
	/** The last 32 world events, oldest first. */
	const TArray<FWbWorldEvent>& WorldEvents() const { return WorldEventsV; }
	uint64 WorldEventSeq() const { return WorldSeq; }

	// ---- the age ----
	const TArray<FWbAge>& Ages() const { return AgesV; }
	/** The age being played (index into Ages()). */
	int32 Age() const { return AgeV; }
	/** The gate opened in this game: the age is done (the event runs; age_continue plays on). */
	bool IsAgeDone() const { return bAgeDone; }
	/** The gate's event is on screen (from the gate opening until age_continue). */
	bool IsAgeEventShown() const { return bAgeEvent; }
	// ---- step 3: the turn of an age (FWbTurn) ----
	const FWbTurn& Turn() const { return TurnV; }
	/** Begins the event (the core's AgeBegan; or a script's staging with bReal false). */
	void TurnBegin(int32 NewAge, bool bReal);
	/** Esc or a click on the world while it plays: everything at its end state at once. */
	void TurnSkip();
	/** The player moved the camera, pressed a key or clicked: the turn's camera glide stops where the camera is. */
	void TurnCameraCancel() { if (TurnV.bCam) { TurnV.bCam = false; } }

	// ---- life ----
	const TArray<FWbLoadingAt>& Loading() const { return LoadingV; }
	const TArray<FWbPlatformPeople>& Platforms() const { return PlatformsV; }
	const FWbPlatformPeople* PlatformPeople(uint32 Station) const;

	// ---- the guide ----
	const FWbGuide& Guide() const { return GuideV; }
	/** s3c: the guide's whole knowledge before its leads are taken off (the scripts' plan follows it; nothing on screen). */
	const FWbGuide& GuideFull() const { return GuideFullV; }
	/** s3c: the log (oldest first) and how many research things are new to the player (the research button's count). */
	const TArray<FWbLogLine>& Log() const { return LogV; }
	// ---- 3d: demand (docs/rules/28-demand.md): the open asks as the core shows them, by town ----
	bool IsDemand() const { return bDemandV; }
	const TArray<FWbAsk>& Asks() const { return AsksV; }
	const FWbAsk* AskOfTown(uint32 Town) const { for (const FWbAsk& A : AsksV) { if (A.town == Town) { return &A; } } return nullptr; }
	/** What one wagon of the good carries (the ticket's box: one per wagon-load), 20 when no wagon carries it. */
	int32 WagonLoad(int32 Good) const;
	uint64 AsksRevision() const { return AsksRevV; }
	/** The ask a town met last, while its next has not opened yet (the ticket's stamp); null otherwise. */
	const FWbAskMet* MetOf(uint32 Town) const { return MetV.Find(Town); }
	int32 ResearchNews() const { return ResearchNewsV; }
	uint64 LogSerial() const { return LogSerialV; }
	/** s3c: a refused command's reason, into the log (UWbGame::Exec). */
	void LogRefusal(const FString& Reason);
	FString DepotRefusal(uint32 Train) const;     // s3d-c: "to depot" refused head to head (depot_beyond_train), in the player's words: the other train is the one to send
	/** s3c: a waiting train's reason in words (the log, the train's panel, the news): "this line can hold one train ...". */
	FString TrainWaitReason(uint32 Train) const;
	// ---- n5-first: trains that cannot do their job ----
	/** The train's trouble (nullptr when it has none). bShown: held long enough to be told (the tray, the mark). */
	const FWbTrainTrouble* Trouble(uint32 Train) const { return TroublesV.Find(Train); }
	const TMap<uint32, FWbTrainTrouble>& Troubles() const { return TroublesV; }
	/** True once timber has ever been in the stock in this game (the first chain is done). */
	bool IsFirstChainDone() const { return bFirstDone; }

	// ---- saving (WbSave.cpp) ----
	/** auto_0 .. auto_2 (the newest first), then slot_0 .. slot_4. Always eight; bUsed says whether a save is there. */
	const TArray<FWbSaveSlot>& Saves() const { return SavesV; }
	const FWbSaveSlot* Save(FName Id) const;
	/** The newest save of all (the title's Continue), nullptr when there is none. */
	const FWbSaveSlot* LatestSave() const;
	bool CanContinue() const { return LatestSave() != nullptr; }
	/** A slot's picture as a texture (loaded on the first call; nullptr when it has none). */
	UTexture2D* SavePicture(FName Id);
	/** Names a slot (the next save into it keeps the name; a used slot is renamed at once). */
	void SetSaveName(int32 Slot, const FString& Name);
	/** The save screen is open (save_open / save_close / Escape). */
	bool IsSaveOpen() const { return bSaveOpen; }
	/** FPlatformTime::Seconds() of the last save in this session (-1e9 none) and whether the game did it itself:
	 *  the quiet mark. */
	double LastSavedAt() const { return LastSavedAtV; }
	bool WasLastSaveAuto() const { return bLastSaveAuto; }
	/** Seconds until the game next saves itself. */
	float AutosaveIn() const { return AutosaveInV; }
	/** Hours played in this game (kept in the save's facts). */
	double HoursPlayed() const { return HoursV; }
	/** Saving and loading themselves (the actions call these; false and Why when refused). */
	bool SaveTo(FName Id, FString* Why = nullptr);
	bool LoadFrom(FName Id, FString* Why = nullptr);
	/** step 3 round 2 : the shipped game "The first age, at its gate": step 2b's M11 game,
	 *  a few game minutes before the first age's gate (the core's fixture bytes), loaded from its own file outside the
	 *  player's saves (Saved/Ready), never saved into; the camera on its largest town. Fast brings the turn. */
	bool LoadReadyGate(FString* Why = nullptr, bool bLate = false);     // bLate: "The second age, its engines" (Content/Data/save_s3b_age2_engines.hex)
	/** Step 4a: the third age's ready games (section 14): 3 "The third age begins" (save_s4a_age3_turn.hex), 4 "The third
	 *  age" (save_s4a_age3_town.hex); each loads from Saved/Ready, never the player's saves. */
	bool LoadReady3(int32 Which, FString* Why = nullptr);
	static bool HasReady3(int32 Which);
	bool bReadyCamPending = false;
	int32 ReadyCamKind = 0;     // step 4a: 0 the largest town; 3 the focus town at 30 tiles; 4 the largest city and its station at 20
	/** step 3 round 2: the good the guide's next purchase lacks (its tray well pulses red); -1 none. Set by the guide. */
	int32 ShortGoodV = -1;
	/** 3b: the guide's lead tested against the stock (GuardPay, WbChainAge.cpp): a click that would be refused never glows. */
	void GuardPay(); void MapWorksLead(); void WaitingCopy(FWbGuide& Gd);
	int32 OpenSeenV = -1; double ResearchPinUntilV = 0.0;     // s3b-game-c: a node that opened while the player waited
	/** s3b-game-c (the second blind tester: "Stuur de kopie uit" in a grown game): the copy the guide itself led the player to
	 *  buy for the first goal; only it has the copy's lead (0: none). */
	uint32 GuidedCopyV = 0;
	/** 3b: lead, then let go (LineNo): the guide's ghosts only on the first line. */
	void LetGo();
	/** At quit and when leaving a game: an autosave if anything was played since the last. */
	void SaveOnQuit();
	/** A screenshot of the world arrived (UWbGame::OnScreenshot); true when it was a save's picture. */
	bool OnShot(int32 Width, int32 Height, const TArray<FColor>& Pixels);
	/** What scripts count (since the map began): houses towns built, building sites begun, saves written, pictures. */
	int32 HousesBuilt = 0, SitesBegun = 0, SavesWritten = 0, PicturesWritten = 0, GateEvents = 0;
	/** Goods events since the map began, by kind * 256 + good (the list itself keeps only the last 96). */
	TMap<int32, int32> GoodsEventCounts;
	int32 SceneryPeopleEvents = 0;      // stops where scenery people got on and off (FWbGoodsEvent::bScenery)
	/** Scripts: the game's clock runs this many times faster than Normal while it is above 1 (`warp N`). */
	int32 ScriptWarp = 1;

	// ---- the scripted player (WbScript.cpp hands these over; docs in WbScript.h) ----
	/** A chain command line (sandbox, action, works, research, fullload, chain plan|cam); false when not one. */
	bool ScriptRun(const TArray<FString>& A, FString& OutError);
	/** An `expect` of the chain; false when the word is not one of them. */
	bool ScriptExpect(const TArray<FString>& A, bool& bOk, FString& Found) const;
	/** Step 4a: the third age's script words (WbChainScript3.cpp), asked before the older ones. */
	bool ScriptRun3(const TArray<FString>& A, FString& OutError);
	bool PlanBetween(const FWbSite& Si, const FWbSite& Sj, const FString& Pre, FString& OutWhy);
	bool ScriptUntil3(const FString& What, uint32 A, int32 N, bool& bMet) const;
	bool ScriptTile3(const FString& Tok, FVector2D& Out) const;     // step 4a: focus:well, focus:refinery, focus:<thing>row0|row1|over0|over1
	/** Step 4a (section 11): the third age's goal row on the goal card: the oil chain (well, station, tank train, station,
	 *  refinery, diesel, Wagtail) until a Wagtail runs on diesel, then once Cement is open the cement chain (clay pit,
	 *  clay train, cement works, coal train, cement) until the first cement. The steps and pins are the guide's own. */
	void FillAge3Row(FWbGuide& Gd) const;
	/** s4a-game-c: the third age's turn lead owns the guide whole (step, caption, the row's lit picture, the pin, the
	 *  station's ghost) from the turn until the player acts: the focus well's station place. False: not now. */
	bool TurnOilLead(FWbGuide& Gd) const;
	TMap<FString, uint32> LineTrains3;     // step 4a: the scripts' trains of planned lines (line3)
	TMap<FString, int32> PlanAxis3;     // step 4a: a planned station's platforms' axis (chain axis3)
	TMap<FString, TArray<FWbGuideCmd>> PlanCmds3;     // step 4a: a planned line's corner and leg (chain lay3)
	bool ScriptExpect3(const TArray<FString>& A, bool& bOk, FString& Found) const;
	// 3d: demand's script words (WbChainScriptD.cpp)
	bool ScriptExpectD(const TArray<FString>& A, bool& bOk, FString& Found) const;
	bool ScriptUntilD(const FString& What, uint32 A, int32 N, bool& bMet) const;
	bool ScriptTileD(const FString& Tok, FVector2D& Out) const;
	bool ScriptWay(uint32 StA, uint32 StB, FString& OutWhy);     // WbChainFirst.cpp: a line as the guide plans it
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
	int32 ResearchPageV = -1;   // step 3: -1 the age being played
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
	/** n5-first (`chain plan pair`): two camps joined by an L of track, a station by each (names pa0 pa1 pline0 pline1
	 * pcorner pv0 pv1 pb0 pb1 pdepot pmid): the player's first line of 2026-11-23, between two camps and no sawmill. */
	bool PlanPair(FString& OutWhy);
	uint64 EventSeq = 0;    // the core's chain events seen
	TSet<uint32> HintsSeen; // crash and waiting hints already in the tray
	bool bFilled = false;   // the first fill after a reset posts no news
	uint64 SeenStockRev = ~0ull;
	friend class FWbChainImpl;

	// ---- 2b (WbChainAge.cpp, WbSave.cpp) ----
	friend class FWbAgeImpl;
	friend class FWbSaveImpl;
	void FillAge(float Dt);     // after Fill: towns, fuel, passengers, events, the age, life, the guide
	void FillGuide();           // the pulse carried on into the age, with its rings
	// ---- n5-first (WbChainFirst.cpp) ----
	friend class FWbFirstImpl;
	void FillTroubles();        // every train's trouble, the tray's icon for it
	void FillFirst(FWbGuide& Gd);   // the first chain's links and step (FillGuide calls it first; true when it set a step)
	bool ActionFirst(const FString& Id);
	bool GhostWorks(int32 KindIndex, uint32 Station, const FIntRect& Near, FWbGuide& Gd);
	/** step 3 round 2: a ghost of a station by a town (the guide's serve_town; one click builds it). False: none fits. */
	bool StationGhostByTown(const FWbTown& T, FWbGuide& Gd) const;     // step 3 (WbChainFirst.cpp)
	TMap<uint32, FWbTrainTrouble> TroublesV;
	bool bFirstDone = false;
	bool bBrickDone = false;    // step 3: the second age's first chain is done (bricks have been made)
	bool bSteelDone = false;    // step 3: ... and the steel chain (steel has been made)
	TSharedPtr<struct FWbFirstState> FirstState;
	void ResetAge();
	bool ActionAge(const FString& Id);
	void TickSaves(float Dt);
	bool ActionSave(const FString& Id);
	void PostGoods(EWbGoodsEventKind Kind, int32 Good, int32 Count, int32 Stock, FIntPoint Tile, const FVector& World, uint32 Train = 0, uint32 Station = 0, uint32 Works = 0, uint32 Town = 0);
	void PostWorld(EWbWorldEventKind Kind, uint32 Id, FName Picture, FIntPoint Tile, const FVector& World);
	bool bAgeStandIn = true;
	bool bAgeRules = false;
	TArray<FWbTown> TownsV;
	TArray<FWbVehicleInfo> VehiclesV;
	TSet<uint32> CrawlingV;
	TArray<FWbGoodsEvent> GoodsEventsV;
	TArray<FWbWorldEvent> WorldEventsV;
	uint64 GoodsSeq = 0, WorldSeq = 0;
	TArray<FWbAge> AgesV;
	int32 AgeV = 0;
	bool bAgeDone = false, bAgeEvent = false;
	TArray<FWbLoadingAt> LoadingV;
	TArray<FWbPlatformPeople> PlatformsV;
	FWbGuide GuideV;
	FWbGuide GuideFullV;                     // s3c: before the leads are taken off
	TArray<FWbLogLine> LogV;                 // s3c: the log
	uint64 LogSerialV = 0;                   // s3c: bumped when a line comes (the sound, the panel's mark)
	int32 BasicsV = 0;                       // s3c: how far the first line's basics are (0: not begun; 99: a grown game)
	int32 BricksV = 0;                       // s3c: the same for the second age's brick chain
	bool bLogPrimedV = false, bResearchToldV = false;
	TSet<uint32> NodesOpenSeenV;             // s3c: nodes the log has announced as open
	int32 ResearchNewsV = 0;                 // s3c: nodes opened since the research screen was last open (+1 when one can be chosen)
	TMap<uint32, double> LostSinceV;         // s3c: a train without a way since (held before the log says so)
	// 3d: demand
	bool bDemandV = false;
	TArray<FWbAsk> AsksV;
	TMap<uint32, FWbAskMet> MetV;
	uint64 AsksRevV = ~0ull;
	mutable TMap<int32, int32> WagonLoadV;
	uint64 LogEventSeqV = 0; bool bLogEventsPrimedV = false;     // the core's events the log has read (3d's kinds)
	bool bAskToldV = false;                  // the first ask's "how" line was said
	void UpdateDemandLog(double Now);
	// s3d-b (the newcomer's jam): trains that wait for each other (the core's deadlock hint), the train whose turning
	// round and sending to its depot frees the others (tried on a copy of the game), the words for the log and the cards
	struct FJam { TArray<uint32> Trains; FIntPoint Tile = FIntPoint(0, 0); uint32 Cure = 0; uint8 CureMode = 0; uint64 Rev = ~0ull; };     // CureMode: 1 "to depot" alone, 2 turn then depot, 3 turn (heading there already)
	TMap<FString, FJam> JamsV;
	TMap<uint32, FString> JamTextV;          // a train in a jam: the line's words (its card says them under Start)
	double JamAtV = 0.0;
	double LogSettleAtV = 0.0; bool bLogSettledV = true;     // s3d-b: a loaded game: the log waits until the chain has read it
	void UpdateJams(double Now);
	uint32 JamCure(const TArray<uint32>& Trains, uint8& OutMode) const;
	// s3c-c (the newcomer's stop at the signals step): when each train was last seen held (in its depot, started, or
	// waiting with a reason) and since when it runs clear of its depot; a line turns "runs again" only after a while
	int32 LogReopenedV = 0;                  // lines that went from done back to open (scripts: no flipping)
	TMap<uint32, double> ClearSinceV;
	TMap<uint32, double> HeldSinceV;
	TMap<uint32, uint64> HeldTickV;          // the same in game ticks (a long wait: 30 s of game time)
	TMap<uint32, double> BriefSinceV;       // since when a train waits at a red signal or behind another (said after 20 s)
	double PassAtV = 0.0;
	struct FPassPlace { uint64 Rev = ~0ull; FIntPoint Tile = FIntPoint(-1, -1); bool bOk = false; };
	TMap<uint32, FPassPlace> PassPlaceV;      // per line: a place where the helper can build its passing place (per map revision)
	TMap<uint32, double> PassRunSinceV;      // per line (its copy's id): since when all its trains run
	// the track step: the loose end the log names, worked out again only when the map changes
	uint64 LooseRevV = ~0ull; FString LooseKeyV; FString LooseTextV; FVector LoosePlaceV = FVector::ZeroVector; bool bLooseV = false;
	void UpdatePassing(double Now);
	void UpdateLooseEnd();
	void UpdateLog();
	void LogPut(const FString& Key, const FString& Text, bool bGoal, bool bAlert, const FVector* Place = nullptr);
	void LogDone(const FString& Key, const FString& DoneText);
	FWbLogLine* LogFind(const FString& Key);
	void StripLeads(FWbGuide& Gd) const;
	TArray<FWbBuildSite> BuildSitesV;
	int32 GhostHousesV = 0, MaxWagonsV = 0, MaxStationTilesV = 0;
	uint32 GhostTownV = 0;
	TArray<FWbSaveSlot> SavesV;
	bool bSaveOpen = false;
	double LastSavedAtV = -1e9;
	bool bLastSaveAuto = false;
	float AutosaveInV = 300.0f;
	double HoursV = 0.0;
	TSharedPtr<struct FWbAgeState> AgeState;    // what the 2b fill remembers between frames
	FWbTurn TurnV;              // step 3 (WbChainTurn.cpp)
	int32 PlanJoin3 = 0;       // s4a-game-c (scripts only): 1 the planned line's source end may join a station there, 2 both ends
	bool bOilLeadV = false;    // s4a-game-c: the turn's oil lead holds the guide this frame (LetGo leaves its ghost)
	int32 TurnEndExec = 0;     // step 4a: the game's command count then
	double TurnEndedAt = -1e9;  // step 4a: FPlatformTime::Seconds() when the last turn ended (or was skipped)
	int32 TurnPending = 0;      // the core's AgeBegan seen: the age it began (the event begins after the fill)
	int32 AgeSeenNumber = 0;    // the core's age number at the last fill (0: none seen since the reset)
	void TickTurn(float Dt);
	TSharedPtr<struct FWbSaveState> SaveState;
};
