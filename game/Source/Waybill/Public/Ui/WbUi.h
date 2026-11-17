// The interface: view-models, the immediate-mode context and its components, the window manager and
// the HUD. Layout numbers are the prototype's (ui/prototype/css); class names from its CSS are quoted
// in comments so the two can be compared directly. See docs/spikes/06-ui.md.
#pragma once

#include "CoreMinimal.h"
#include "Containers/IndirectArray.h"
#include "InputCoreTypes.h"
#include "Ui/WbUiCore.h"
#include "Ui/WbUiGlyphs.h"

class UTexture;

// ------------------------------------------------------------------------------------------------
// View-models: plain structs, filled on the game thread. Windows read these and nothing else.
// Fields the simulation cannot fill yet come from the prototype's stand-in state (Content/Ui/proto.json)
// and are listed in FWbUiModel::StandIns.
// ------------------------------------------------------------------------------------------------

/** One economy month of the company's books, as the simulation keeps them (wb::Books). */
struct FWbVmBooks
{
	int64 Income = 0, Construction = 0, Vehicles = 0, Running = 0, Upkeep = 0;
	int64 Expenses() const { return Construction + Vehicles + Running + Upkeep; }
	int64 Result() const { return Income - Expenses(); }
};
/** bMoneyKnown: false when the simulation keeps no accounts for the company (a sandbox); the top bar then shows no balance. */
struct FWbVmCompany
{
	FString Name;
	int64 Balance = 0, YearChange = 0;
	bool bMoneyKnown = true;
	// The running game: this economy month so far, the one before, and since the game began.
	FWbVmBooks Month, LastMonth, Total;
	int32 EconomyMonth = 0;       // months completed
	float MonthFrac = 0.0f;       // how far into the current one
};
struct FWbVmClock { int32 Day = 1; int32 Month = 1; int32 Year = 1905; float YearFrac = 0.0f; FString Season = TEXT("spring"); FString NextSeason; FString YearLength = TEXT("20 minutes"); int32 Speed = 1;
	FString EraName; };   // the decades: the calendar year's era ("Cold war modern"), empty when the content has none
struct FWbVmGoal { FString Title; int32 Done = 0; int32 Of = 1; int64 Reward = 0; bool bThousands = false; TArray<FString> Steps; };
struct FWbVmCargoOnBoard { FString Cargo; int32 Amount = 0; FString To; int32 Cap = 0; FString Name, Unit; };
struct FWbVmLine
{
	FString Id, Code, Name, Cargo, Mode, Issue;
	int32 Colour = 12, Vehicles = 0, Headway = 0;
	float Load = 0.0f;
	int64 Profit = 0;
	TArray<float> Trend;
	TArray<FString> Stops;     // station names in order
	TArray<FString> StopNotes; // what a train does at each stop, when the simulation says (else the prototype's wording)
	bool bFiguresKnown = true; // false: load, profit and the trend are not kept by the simulation yet and show as a dash
	// The running game (wb::LineView, wb::LineStatus):
	bool bReal = false;
	uint32 SimId = 0xFFFFFFFFu;
	TArray<FString> StopIds;   // station ids, in order
	TArray<int32> Consist;     // vehicle type indices, front first: what a train bought for this line is made of
	int64 Income = 0, IncomeLast = 0, Cost = 0, CostLast = 0;   // this economy month and the one before
	int32 Seats = 0, OnBoard = 0;      // of its trains, now
	int32 CarriedLast = 0;             // passengers delivered last month
	TArray<FWbVmCargoOnBoard> Freight; // aboard its trains now and room for it, per goods cargo (slice 2)
};
struct FWbVmConsist { FString Type, Name; float Width = 30.0f; int32 Load = 0, Cap = 0; };
struct FWbVmYear { int32 Year = 0; int64 Profit = 0; bool bPartial = false; };
struct FWbVmFix { FString Label, Icon, Cost, Toast, OpenKind, OpenKey; bool bPrimary = false; uint8 Act = 0; FString ActOn; };   // Act: an EWbAct to ask the game for (the running game's fixes)
struct FWbVmWhy { FString Subject, Cause, Detail; TArray<FWbVmFix> Fixes; };
struct FWbVmVehicle
{
	FString Id, Name, Kind, Model, LineId, State, StateText, Eta, Unit;
	int32 Speed = 0, MaxSpeed = 0, Load = 0, Cap = 0, Reliability = 0, Age = 0, Life = 0, Leg = 0;
	int64 Income = 0, Costs = 0, ProfitLast = 0;
	float LegPos = 0.0f;
	TArray<FWbVmConsist> Consist;
	TArray<FWbVmCargoOnBoard> Cargo;
	TArray<FWbVmYear> History;
	TArray<TPair<FString, FString>> Log;
	FWbVmWhy Why;
	// Where the live view looks (Unreal world space), when the vehicle is a train of the running simulation.
	bool bInWorld = false;
	FVector WorldPos = FVector::ZeroVector;
	FVector WorldDir = FVector::ForwardVector;
	uint32 SimTrain = 0xFFFFFFFFu;
	bool bReal = false;        // a train of the running simulation: state, speed, stops and consist are the simulation's, and
	                           // what it keeps no figure for (load, money, reliability, age, cargo, history) shows as a dash
	bool bLegKnown = true;     // false: where it is between two stops is not known yet (no lap measured)
	FVector LabelAnchor = FVector::ZeroVector;   // above the engine, Unreal world space: where its tag stands
	FVector2f MapPos = FVector2f::ZeroVector;    // map metres
	FString Alert;             // what the simulation says is wrong with it, or empty
	// The running game (present::TrainView):
	FString NextStop, Reason;  // where it is bound; when it stands, why (the simulation's reason, as a sentence)
	FString DepotId;           // the depot it waits in, or empty
	bool bInDepot = false;
	int32 Mail = 0, MailCap = 0;       // bags aboard and room for them (Load and Cap are the passengers)
	int64 Value = 0;                   // what it would fetch if sold now (in a depot)
	FString DepotTarget;               // the depot it was sent to and is running to, or empty
	bool bStopped = false;             // standing in a depot it was sent to: until it is sold or given a line
	int32 Fix = 0;                     // stuck with others: 1 sending it back frees them, 2 recalling it does
	// Ageing (the decades): years since it was built of its design life, how reliable it is now, and the newer
	// engine that runs on the track its line has (empty: none yet).
	int32 AgeYears = 0, LifeYears = 30, ReliabilityPm = 1000;
	FString ReplaceWith;
	int32 ReplaceType = -1;
	int64 IncomeLast = 0, IncomeTotal = 0, CostLast = 0;   // Income and Costs are this economy month
	int32 LengthM = 0;
};
/** Night 3 (docs/core/api.md 19.3 WaitingGroup): some of what waits here, by where it goes and where it next gets off. */
struct FWbVmWaitGroup { FString To, Next, Why; int32 Amount = 0; bool bStuck = false; };
struct FWbVmStationCargo
{
	FString Cargo, Name, Unit;
	int32 Waiting = 0, Rating = -1, Was = -1;
	TArray<TPair<FString, int32>> Causes;
	// The running game (wb::CargoStatus):
	bool bActive = false, bAccepted = false;   // collected here; deliveries here are paid
	int32 AcceptPoints = 0;                    // of the 100 a station needs
	int32 LoadedLast = 0, DeliveredLast = 0, LostLast = 0;   // last economy month
	TArray<FWbVmWaitGroup> Groups;             // night 3: the largest groups of what waits, by destination and next stop
	int32 TransferredLast = 0;                 // night 3: units that changed here last month
};
struct FWbVmStation
{
	FString Id, Name, Town;
	int32 Built = 0, Platforms = 0;
	TArray<FString> Lines;
	TArray<FWbVmStationCargo> Cargo;
	TArray<FString> Accepts;
	FWbVmWhy Why;
	bool bReal = false;                 // a station of the running simulation
	TArray<FString> AtPlatform;         // vehicle ids standing here now
	// Night 3 (docs/core/api.md 20.1): what the station is made of besides its platforms, by part kind (1 bus stop, 2 lorry
	// stop, 3 bus bay, 4 lorry bay, 5 quay, 6 airport) and how many of each.
	TArray<TPair<uint8, int32>> Parts;
};
/** A town as far as the simulation knows one: the map's name and the buildings that stand in the village. */
struct FWbVmTown
{
	FString Id, Name, StationId;
	int32 Buildings = 0;
	TArray<TPair<FString, int32>> Kinds;
	// The running game (wb::TownStatus): a real town of the simulation. bReal false: the interface's
	// reading of a map without towns (the M1 diorama: the map's name over its village).
	bool bReal = false, bVisited = false;
	int32 Population = 0, Houses = 0;
	int32 PaxOffered = 0, PaxCarried = 0, MailOffered = 0, MailCarried = 0;                 // this economy month so far
	int32 PaxOfferedLast = 0, PaxCarriedLast = 0, MailOfferedLast = 0, MailCarriedLast = 0; // the month before
	TArray<FString> Stations;
};
/** An industry of the running game (wb::IndustryView, wb::IndustryStatus): what it makes and takes, last month. */
struct FWbVmIndustry
{
	FString Id, Name, TypeName, Town, Recipe;
	uint32 SimId = 0xFFFFFFFFu;
	int32 Kind = 0;                 // 0 primary, 1 processing, 2 consumer
	FVector2f MapPos = FVector2f::ZeroVector;
	struct FFlow { FString Cargo, Name, Unit; int32 Base = 0, Produced = 0, Transported = 0, Received = 0, Stock = 0; bool bMakes = false, bTakes = false; };
	TArray<FFlow> Flows;
};
/** A depot of the running game. */
struct FWbVmDepot { FString Id, Name; uint8 Mode = 0; uint32 SimId = 0xFFFFFFFFu; FVector Anchor = FVector::ZeroVector; FVector2f MapPos = FVector2f::ZeroVector; TArray<FString> Trains; };
/** A vehicle type the roster offers (content/vehicles.wbveh), as the buying window shows it. */
struct FWbVmStock
{
	int32 Type = -1;           // index into the simulation's roster
	FString Id, Name, Role;    // role: engine, tender, coach, van, wagon
	FString Cargo, CargoName, Unit;
	int64 Price = 0, Running = 0;      // to buy; per economy year in service
	int32 Capacity = 0, LengthMm = 0, TopSpeed = 0, PowerKw = 0;
	bool bCanLead = false, bTender = false;
	bool bNeedsTender = false;  // an engine with a cab at one end only: it is bought with its tender
	FString TenderId;           // fleet (quality pass, docs/core/api.md 17.2): the engine's own tender ("" none said)
	FString Duty, Maker;        // fleet: what it is for (express, local, freight, ...) and who built it, for the filters and the row
	FString Successor;          // fleet: the model that replaces it ("" none said): "Replaced by ..." on a leaving row
	// The decades (docs/core/api.md 17.2): when it is sold, how long it lasts, what it runs on.
	int32 YearFrom = 0, YearTo = 0;    // 0: always, never withdrawn
	int32 LifeYears = 30, Reliability = 900;
	uint8 Needs = 0;                   // wb::RailKind it must run on: 0 any, 1 wires, 2 high speed, 3 guideway
	FString Traction;                  // steam, diesel, electric, maglev
	uint8 Mode = 0;                    // night 3 (docs/core/api.md 20.1): 0 rail, 1 road, 2 water, 3 air
	FString NeedsText;                 // night 3: what a ship or an aircraft needs, in words (which waters, its beam; the runway)
	bool OnSale(int32 Year) const { return (YearFrom == 0 || Year >= YearFrom) && (YearTo == 0 || Year <= YearTo); }
};

/** Something the player asks of the game. The game answers at once: done, or a sentence saying why not. */
enum class EWbAct : uint8
{
	None,
	BuyTrain,        // A depot id, B line id (empty: a new line), List the vehicle types, front first
	CreateLine,      // Text its name (may be empty)
	LineAddStop,     // A line id, B station id
	LineClearStops,  // A line id
	DeleteLine,      // A line id
	Rename,          // A kind (line, station, town, depot, company), B id, Text the name
	TrainSetLine,    // A vehicle id, B line id
	LineColour,      // A line id, List[0] one of the design system's line colours (the interface keeps it; the simulation has none)
	Undo,            // the company's newest building command, taken back with its money
	SendToDepot,     // A vehicle id
	ShowGap,         // A vehicle id: a lost train; the camera goes to where its track breaks (night 4)
	SellTrain,       // A vehicle id (in a depot)
	SendBack,        // A vehicle id: it turns round and runs back to an earlier stop (the way out of a deadlock)
	Recall,          // A vehicle id: lifted into the nearest depot at once, for the tier's fee
	NewGame,         // Text the company's name, A "marlvale" or "county", List { seed, mode (0 Cozy, 1 Sandbox) }
	Continue,        // the newest saved game
	Save,            // Text the save's name; A "quick" or "auto" for those; B the file to write over, if any
	Load,            // Text the save's file
	DeleteSave,      // Text the save's file
	QuickLoad,       // the quick save, or the newest
	Preview,         // List { seed }: make that county and its map picture for the new game screen (0: Marlvale)
Quit, MainMenu,
	TurnTrain        // A vehicle id: it brakes to a stand, changes ends and runs the other way (night 5, track)
};
struct FWbUiAction { EWbAct Type = EWbAct::None; FString A, B, Text; TArray<int32> List; };

/** The player's settings: applied at once, kept between runs (Saved/Ui/settings.json). Levels run 0 low to 3 ultra. */
struct FWbSettings
{
	// Display
	int32 WindowMode = 1;          // 0 full screen, 1 borderless, 2 window
	int32 ResX = 0, ResY = 0;      // 0: the monitor's own
	int32 FrameCap = 0;            // 0 match the monitor, -1 no limit, else frames a second
	bool bVSync = true;           // on by default (2026-11-16: with it off the picture tore whenever the frame rate fell under the monitor's FreeSync range); the cap stays one under the refresh
	bool bHoldRefresh = true;      // quality pass: the frame-time governor (WbGraphics::SetGovernor): holds the monitor's refresh by rendering fewer pixels
	int32 MinScreenPct = 60;       // the least of the screen it may render: 50, 60, 67 or 75 %
	// Graphics
	int32 Shadows = 3, Gi = 3, Cover = 3, Life = 3, Aa = 3, ViewDist = 3;   // 3 is the look as it was made; lower levels give some of it up
	int32 Textures = 3;            // big maps and memory: the streaming pools (WbGraphics.h)
	// Interface
	int32 ScalePct = 100, Labels = 0;   // names in the world: 0 towns and stations, 1 towns only, 2 none
	bool bLight = false, bBlur = true;
	int32 SeeThrough = 0;          // see: buildings that hide the streets round the pointer are cut down: 0 with a tool in hand, 1 always, 2 never
	// Controls
	bool bEdgeScroll = false, bInvertTurn = false, bInvertZoom = false;
	int32 PanPct = 100, TurnPct = 100, ZoomPct = 100;
	TMap<FName, FKey> Keys;        // only the keys the player changed
	// Game
	int32 AutosaveMonths = 3;      // 0 never
	int32 LineBuilds = 0;
	int32 Language = -1;           // night 4: index into WbLanguages() (0 English, 1 Dutch); -1: not chosen, the computer's language
	bool bCrashes = true;          // night 4 : the rule a new game starts with
	bool bGuide = true;            // night 4: the first-game guide (guide's WbUiGuide.cpp)          // quality pass: lines built with the line tools, up to 3: the first-time hints teach until then
	int32 StartSpeed = 1, Units = 0;   // 0 km/h and metres, 1 mph and yards
	// Audio
	int32 Master = 100, Music = 100, Effects = 100, Ambience = 100;   // 100: the mix as the sound designer tuned it (docs/audio.md)
	int32 Chosen = 0;              // the tabs the player has changed something on (bit per tab): only those are applied as the game starts
};
/** Something the player can do with a key. The default is the design system's; Settings, Controls rebinds it. */
struct FWbKeyDef { FName Id; const TCHAR* Label; const TCHAR* Group; FKey Default; };
WAYBILL_API const TArray<FWbKeyDef>& WbKeyDefs();
/** A key as a key chip shows it ("Space", "+", "F5"). */
WAYBILL_API FString WbKeyLabel(const FKey& Key);

/** A difficulty tier (content/tiers.wbdata) as the new game screen offers it. Permilles of the list prices. */
struct FWbVmTier { FString Id, Name; int64 StartMoney = 0; int32 Build = 1000, Running = 1000, Upkeep = 1000, Income = 1000, RecallFee = 0; bool bAutoResolve = false, bDefault = false; };

/** A saved game as the menus list it. */
struct FWbSaveInfo
{
	FString File, Name, Date, Company, Map, Real;
	int64 Money = 0;
	bool bAuto = false, bMoneyKnown = true;
	FDateTime Time;
	TWeakObjectPtr<UTexture> Thumb;
};
enum class EWbScreen : uint8 { None, Main, NewGame, Pause, Saves, Settings, Credits };
struct FWbVmLabel { FString Kind, Icon, Text, N, LineId, OpenKind, OpenKey, Tip; bool bWarn = false; float U = 0, V = 0; bool bInWorld = false; FVector WorldPos = FVector::ZeroVector; };
struct FWbVmCallout { FString Text, Why; float U = 0, V = 0; bool bValid = false; };

/**
 * Something in the world the interface names, points at and opens: a town, a station, a train.
 * The game fills the list every frame. Anchor is a place in the world (the top of the thing); the label
 * stands above it on a short leader and is projected again every frame from the camera that draws the frame.
 * Nothing that points at the world is ever placed in screen coordinates.
 */
struct FWbWorldThing
{
	uint32 Id = 0;                      // stable from frame to frame
	uint8 Type = 0;                     // 0 town, 1 station, 2 vehicle, 3 landmark
	FString Icon, Text, Note, LineId, OpenKind, OpenKey;
	bool bNoteWarn = false;
	FVector Anchor = FVector::ZeroVector;   // Unreal world space
	float ShowWithin = 0.0f;            // metres from the camera beyond which the label is put away; 0 = at any distance
	bool bOnDemand = false;             // drawn only under the pointer or while selected (vehicles)
	FString Alert, AlertWhy;            // the simulation says something is wrong here: a callout, and an arrow at the screen edge when off screen
	FVector2f MapPos = FVector2f::ZeroVector;   // map metres, for the mini-map and "go there"
};
struct FWbVmToolOption { FString Icon, Name, Desc; int32 YearFrom = 0; };   // YearFrom: not shown before (night 4)
/** Demand between two places (night 3, docs/core/api.md 19.3 FlowView): who would travel from one to the other, how many
 *  are carried, and whether it is served (0 unserved, 1 served, 2 stuck: some wait and cannot get there). */
struct FWbVmFlow
{
	FString From, To, FromName, ToName, Cargo = TEXT("passengers");
	FVector A = FVector::ZeroVector, B = FVector::ZeroVector;   // Unreal world space, the places' centres
	int32 Potential = 0, Carried = 0, CarriedLast = 0, Waiting = 0;
	uint8 State = 0;
	FString Why;
};
/** A build tool. Mode: the build bar's group (rail, road, water, air; "shared" for land and remove, in every mode).
 *  bReady: the world's tools can use it in this build; one that is not yet says when it comes (Later). */
struct FWbVmTool { FString Id, Icon, Name, Key, Desc, Unit, Mode = TEXT("rail"), Later; int64 Price = 0; bool bReady = true; TArray<FWbVmToolOption> Options; };
struct FWbVmNews { FString Kicker, Headline, Picture; };
struct FWbVmCatalogueItem { FString Id, Name, Role; int64 Price = 0, Running = 0; int32 Speed = 0, Power = 0, Pull = 0, Reliability = 0, Life = 0, Since = 0, Owned = 0, Thumb = 0; bool bNew = false; };
struct FWbVmFinanceRow { FString Label; TArray<int64> Amounts; bool bIncome = true; };
struct FWbVmFinance { TArray<int32> Years; TArray<FWbVmFinanceRow> Rows; TArray<int64> Balance; int64 Loan = 0, MaxLoan = 0, Value = 0; int32 Interest = 0; };

struct WAYBILL_API FWbUiModel
{
	FWbVmCompany Company;
	FWbVmClock Clock;
	FWbVmGoal Goal;
	TArray<FWbVmLine> Lines;
	TArray<FWbVmVehicle> Vehicles;
	FWbVmStation Station;
	TArray<FWbVmStation> Stations;      // the simulation's stations (the windows of the running game read these)
	TArray<FWbVmTown> Towns;
	TArray<FWbVmDepot> Depots;
	TArray<FWbVmIndustry> Industries;
	TArray<FWbVmStock> Stock;           // what can be bought this year
	FWbVmNews RealNews;                 // the last thing that really happened, for the toast
	TArray<FWbVmLabel> Labels;
	FWbVmCallout Callout;
	TArray<FWbVmTool> Tools, Panels;
	TArray<FString> OptionKeys;
	FWbVmNews News;
	TArray<FWbVmCatalogueItem> Catalogue;
	FString CatalogueTitle, PullUnit, PowerUnit, SpeedUnit = TEXT("km/h");
	FWbVmFinance Finance;
	FString Era = TEXT("1905");
	/** Every figure on screen that does not come from the simulation, for the report. */
	TArray<FString> StandIns;
	bool bFromSimulation = false;

	const FWbVmLine* Line(const FString& Id) const { for (const FWbVmLine& L : Lines) { if (L.Id == Id) { return &L; } } return nullptr; }
	FWbVmVehicle* Vehicle(const FString& Id) { for (FWbVmVehicle& V : Vehicles) { if (V.Id == Id) { return &V; } } return nullptr; }
	const FWbVmStation* RealStation(const FString& Id) const { for (const FWbVmStation& S : Stations) { if (S.Id == Id) { return &S; } } return nullptr; }
	const FWbVmDepot* Depot(const FString& Id) const { for (const FWbVmDepot& D : Depots) { if (D.Id == Id) { return &D; } } return nullptr; }
	const FWbVmIndustry* Industry(const FString& Id) const { for (const FWbVmIndustry& I : Industries) { if (I.Id == Id) { return &I; } } return nullptr; }
	const FWbVmStock* StockOf(int32 Type) const { for (const FWbVmStock& S : Stock) { if (S.Type == Type) { return &S; } } return nullptr; }
	const FWbVmTown* Town(const FString& Id) const { for (const FWbVmTown& T : Towns) { if (T.Id == Id) { return &T; } } return Towns.Num() > 0 ? &Towns[0] : nullptr; }

	/** The prototype's stand-in state for an era ("1905", "2040"). */
	bool LoadStandIn(const FString& InEra, FString& OutError);
};

/** The writing rules of the design system (section 6): money, percentages, dates. */
namespace WbFmt
{
	WAYBILL_API FString Int(int64 N);
	WAYBILL_API FString Money(int64 N, bool bSigned = false);
	WAYBILL_API FString Compact(int64 N, bool bSigned = false);
	WAYBILL_API FString Pct(float N);
	WAYBILL_API FString Date(int32 Day, int32 Month1, int32 Year);
}

// ------------------------------------------------------------------------------------------------
// The context: input, hit testing, motion, and the components.
// ------------------------------------------------------------------------------------------------

struct FWbUiInput
{
	FVector2f Mouse = FVector2f(-1000.0f, -1000.0f);     // reference pixels
	bool Down[3] = { false, false, false };              // left, right, middle
	bool Pressed[3] = { false, false, false };
	bool Released[3] = { false, false, false };
	float Wheel = 0.0f;
	bool bCtrl = false, bShift = false, bAlt = false;
	TArray<FKey> Keys;                                    // pressed since the last frame
};

enum class EWbCursor : uint8 { Arrow, Hand, Move, Build, Remove, Why, Grab, No };

struct FWbTip { FString Title, Key, Desc, Extra; int32 Side = 0; /* 0 auto, 1 top, 2 left, 3 right, 4 bottom */ };

enum class EWbBtn : uint8 { Default, Primary, Ghost, Danger };

class FWbUi;

/** One window of the window manager (WM in ui.js). */
struct FWbWindow
{
	FString Kind, Key;
	float X = 0, Y = 0, W = 380, H = 100;
	bool bPinned = false, bClosing = false;
	int32 Z = 0;
	int32 Tab = 0;
	double OpenedAt = 0.0, ClosedAt = 0.0, NudgeAt = -100.0, SwapAt = -100.0;
	uint32 Id = 0;
	float Scroll = 0.0f;       // how far the body is scrolled when it is taller than the screen allows
	float ContentH = 0.0f;
	bool bFollow = false;      // the main camera follows this vehicle
};

struct FWbWindowKind
{
	float Width = 380.0f;
	bool bMulti = false;
	TFunction<FVector2f(FWbUi&, float W, float H)> DefaultAt;
	/** Draws the window's content below the title bar starting at Y and returns the height used. */
	TFunction<float(FWbUi&, FWbWindow&, float X, float Y, float W)> Build;
	/** Title bar: name, icon, line id for the pill (or code), sub-title. */
	TFunction<void(FWbUi&, FWbWindow&, FString& Title, FString& Icon, FString& LineId, bool& bCode, FString& Sub, bool& bWhy)> Head;
	/** Direction J2: a wide small picture across the top of a selection card (a station's kind ...), or null. */
	TFunction<UTexture*(FWbUi&, FWbWindow&)> Picture;
	/** Direction J2: the vehicle's live view stands across the top of its card, above the title (the window's own picture). */
	bool bLiveTop = false;
};

/** What a live view needs drawn: the interface asks, the subsystem owns the cameras. */
struct FWbLiveRequest { FString VehicleId; int32 W = 378, H = 178; };

class WAYBILL_API FWbUi
{
public:
	// ---- owned by the subsystem ----
	FWbUiTheme Theme;
	FWbUiFonts Fonts;
	FWbUiIcons Icons;
	FWbUiImages Images;
	FWbUiGlyphs Glyphs;
	FWbUiModel Model;
	FWbDraw D;
	FWbUiInput In;

	bool Init(FString& OutError);
	/** Runs one frame of the interface into the draw list. ViewW and ViewH are device pixels. */
	void Frame(float ViewW, float ViewH, float DeltaSeconds);
	/** True when the pointer is over the interface or the interface holds the mouse: the world must not get the event. */
	bool WantsMouse(const FVector2f& DevicePos) const;
	bool WantsKeys() const { return bTextFocus; }
	/** A key went down. Returns true when the interface used it (a hotkey). */
	bool OnKey(const FKey& Key, bool bCtrl, bool bShift, bool bAlt);

	// ---- settings ----
	float UserScale = 1.0f;           // 0.75 .. 1.5, the player's interface size
	bool bBlur = true;                // "Blur behind panels"
	bool bCapture = false;            // review captures: every motion in its final state
	bool bFlatBackground = false;     // comparison captures: a flat colour instead of the world
	FWbCol FlatColour = FWbCol::Hex(0x808080);
	bool bHud = true;
	/**
	 * The showcase layout for stills (-wbdemo): the prototype's sample company, goal, news and callout.
	 * Never the default: the game starts calm (docs/ui/design-system.md, "Calm by default").
	 */
	bool bDemo = false;
	bool bWorldLabels = true;         // H: every label that stands in the world, at once
	bool bCalibration = false;        // the colour and line test card
	float MaxWindowH = 0.0f;          // 0: the screen height minus 100 (design system 4.2); set by scripts to show scrolling
	float Scale = 1.0f;               // effective: automatic x user
	float W = 2560.0f, H = 1440.0f;   // the screen in reference pixels
	double Now = 0.0;
	float Dt = 0.0f;
	const FWbPalette* P = nullptr;
	float AutoScale(float ViewH) const;
	void SetUserScale(float Pct);

	// ---- hit testing and motion ----
	uint32 MakeId(const TCHAR* Str, uint32 Seed = 0) const { return HashCombine(GetTypeHash(FStringView(Str)), Seed) | 1u; }
	uint32 MakeId(uint32 A, uint32 B) const { return HashCombine(A, B) | 1u; }
	/** Everything drawn until EndSurface belongs to this surface; surfaces drawn later are in front. */
	void BeginSurface(uint32 Id, const FWbRect& R);
	void EndSurface();
	bool Hover(const FWbRect& R) const;
	/** Press and release inside: returns true on the click. */
	bool Click(uint32 Id, const FWbRect& R, bool* bOutHover = nullptr, bool* bOutHeld = nullptr, int32 Button = 0);
	/** A value that eases to Target over Ms milliseconds (hover fills, switches). */
	float Anim(uint32 Id, float Target, float Ms);
	void Tip(const FWbRect& R, const FWbTip& T);
	bool Held(uint32 Id) const { return Active == Id; }
	/** Scroll bar: 10 wide, thumb 4 at rest, 6 and darker under the pointer or while dragged. Returns the new offset. */
	float ScrollBar(uint32 Id, const FWbRect& View, float ContentH, float Offset);
	void SetCursor(EWbCursor C) { Cursor = C; }
	EWbCursor GetCursor() const { return Cursor; }

	// ---- components (design system, section 3) ----
	/** .pane / .pane-over: shadow, contour, blur, fill, border, top highlight. */
	void Pane(const FWbRect& R, bool bOver = false, float Radius = 10.0f, bool bDeepShadow = false);
	float BtnWidth(const FString& Label, const TCHAR* Icon = nullptr, const TCHAR* Key = nullptr, int32 Size = 1) const;
	bool Btn(uint32 Id, const FWbRect& R, const FString& Label, const TCHAR* Icon = nullptr, EWbBtn Style = EWbBtn::Default, const FWbTip* T = nullptr, const TCHAR* Key = nullptr, int32 Size = 1, bool bOn = false, bool bDisabled = false);
	bool IconBtn(uint32 Id, const FWbRect& R, const TCHAR* Icon, bool bOn = false, const FWbTip* T = nullptr, bool bOnImage = false, const TCHAR* Badge = nullptr);
	float KeyChipWidth(const FString& Key) const;
	/** bOnAccent: on a primary button (a darker wash of the accent, the button's own ink). */
	void KeyChip(float X, float Y, const FString& Key, bool bOnAccent = false);
	float PillWidth(const FString& Name) const;
	bool Pill(uint32 Id, float X, float Y, const FWbVmLine& L, bool bClick);
	void Code(float X, float Y, const FWbVmLine& L);
	float BadgeWidth(const FString& Text) const;
	void Badge(float X, float Y, const FString& Text, int32 Kind);          // 0 accent, 1 pos, 2 neg, 3 warn, 4 quiet
	void Bar(const FWbRect& R, float Pct, int32 Kind = 0, bool bTall = false); // 0 neutral, 1 accent, 2 pos, 3 neg, 4 warn
	void Spark(float X, float Y, const TArray<float>& Values, int32 Kind = 0, bool bZero = false, float Wd = 56.0f, float Ht = 16.0f);
	bool Check(uint32 Id, float X, float Y, bool bOn);
	/** .tabs: returns the new active tab. Labels sit from X; the row is RowH high with a hairline under it. */
	int32 Tabs(uint32 Id, float X, float Y, float Wd, const TArray<FString>& Labels, int32 Current, bool bMini = false);
	/** .seg: returns the new value. */
	int32 Seg(uint32 Id, float X, float Y, const TArray<FString>& Labels, const TArray<FString>& IconNames, int32 Value, bool bQuiet, float* OutWidth = nullptr, const TArray<FWbTip>* Tips = nullptr, bool bWarn = false);
	void HLine(float X, float Y, float Wd, const FWbCol& C);
	void VLine(float X, float Y, float Ht, const FWbCol& C);
	FWbCol StateColour(const FString& State, bool bOnImage = false) const;
	const TCHAR* StateIcon(const FString& State) const;
	/** A simplified drawing exists for small sizes (steam_s ...): the prototype's icon() rule. */
	FName IconName(const FString& Name, float Size);
	void Ico(const FString& Name, float X, float Y, float Size, const FWbCol& C) { D.Icon(IconName(Name, Size), X, Y, Size, C); }
	/** An icon of the art kit, or another while it has not been drawn yet (tonight's sheet). */
	FString IconOr(const FString& Name, const TCHAR* Else) const { return Icons.Has(FName(*Name)) ? Name : FString(Else); }
	/** .live: the second camera with its chips and buttons. */
	void LiveView(FWbWindow& Win, const FWbVmVehicle& V, const FWbRect& R, bool bPinnable, bool bRoundBottom);

	// ---- window manager (ui.js WM) ----
	TMap<FString, FWbWindowKind> Kinds;
	/** Stable addresses: a window's build may open another window while a reference to it is held. */
	TIndirectArray<FWbWindow> Windows;
	FWbWindow* Open(const FString& Kind, const FString& Key = FString(), int32 Tab = -1, bool bPinned = false, const FVector2f* At = nullptr);
	void Close(FWbWindow& Win);
	void Toggle(const FString& Kind, const FString& Key = FString());
	/** A window of the build bar or its hotkey: in the running game "vehicles" is a depot's buying window. */
	void OpenPanel(const FString& Id);
	bool CloseTop();
	void CloseAll();
	void FocusWindow(FWbWindow& Win);
	FWbWindow* Focused();
	void LoadLayout();
	void SaveLayout();

	// ---- direction J2 (2026-11-16, docs/ui/design-system.md 3): where the HUD stands, laid out once a frame ----
	float TopH = 46.0f;                // the top strip's reach: windows and notifications start below it
	float DockTop = 0.0f;              // the build dock's top edge
	float CardsTop = 0.0f;             // the build cards' top edge (the dock's while the cards are put away)
	float StripTop = 0.0f;             // the tool readout strip's top edge (above the cards)
	float SnackTop = 0.0f;             // a snack's top edge (above the strip or the cards)
	float CardsShow = 0.0f;            // the cards' motion, 0 put away .. 1 up
	FWbRect MiniRect;                  // the mini-map (its layer buttons stand left of it)
	// Night 5 : one stack at the bottom centre, from the dock up: the cards, the tool's
	// strip (as tall as it needs, StripH), the side profile, then a snack and the guide's tip. StackTop is the top of
	// everything under the snack; BottomBand covers the whole stack, and no window or world callout goes into it.
	float StripH = 38.0f;              // the tool strip's height as last drawn
	bool bProfileUp = false;           // the side profile was drawn last frame (it stands over the strip)
	float ProfileH = 118.0f;
	float StackTop = 0.0f;
	FWbRect StripRect, ProfileRect;    // as last drawn (W = 0: not drawn)
	FWbRect GuideRect, SnackRect;      // the guide's card (or chip) and the snack as last drawn
	FWbRect BottomBand;
	/** The lowest a window's bottom may come at this X and width: above the dock's stack, above the mini-map, on screen. */
	float WindowFloor(float X, float Wd) const;
	FWbRect DockRect = FWbRect(900.0f, 1080.0f, 640.0f, 52.0f);   // the dock as last drawn
	FString DockOpen;                  // the dock category whose cards are up: rail, road, water, air, land; empty: none
	void LayoutHud();
	/** The dock category a tool is under ("land" for the tools of every mode). */
	FString ToolCategory(const FWbVmTool& T) const;
	FString CardCost(const FWbVmTool& T) const;
	/** The build cards' pictures and the top strip's emblem, by game/Content/Data/ui/cards.json (WbUiCards.cpp): the picture
	 *  of a build item for the game year, or null (the card shows the item's icon then). */
	UTexture* CardPicture(const FString& ItemId);
	UTexture* EmblemPicture();
	struct FCardEntry { FString Id, Path; int32 YearFrom = 0; };
	struct FCardSet { bool bRead = false; FString Emblem; TArray<FCardEntry> Entries; TMap<FString, TStrongObjectPtr<UTexture>> Tex; TSet<FString> Missing; } Cards;
	UTexture* CardTexture(const FString& Path);

	// ---- HUD state ----
	FString Tool;                      // active build tool id, empty for none
	int32 ToolOption = 0;
	bool bWhyMode = false;
	int32 ToolCount = 0;               // tiles (or pieces) in the build being dragged; 0 at rest
	FString SellArm;                   // the train whose Sell button asked once
	double SellArmAt = -100.0;
	bool bCanUndo = false;             // the newest building command can be taken back now
	FString UndoNote;                  // why not (the simulation's reason), or what it gives back
	int64 ToolCost = 0;                // what that build costs, when the world's tool knows (else pieces times the tool's price)
	FString ToolWhyNot;                // the plan in hand cannot be built: the first problem, in the world's own words
	TMap<FString, int32> AvailableFrom;   // the decades: the year a kind of track can first be built ("track_highspeed", 1964)
	int32 ToolCurveM = 0, ToolCurveKmh = 0;   // the big curve the drag makes: its radius and the speed it allows (0: none)
	int32 ToolCurveNeedM = 0;          // the least radius allowed there, when the drag's curve is tighter (0: it fits)
	// The plan's problems, each pinned to its place in the world (the world's tool no longer draws its own labels),
	// and the notes its labels carried: the hint, the price's split, what a platform reaches, a signal's room.
	struct FWbToolProblem { FString Text; FVector World = FVector::ZeroVector; };
	TArray<FWbToolProblem> ToolProblems;
	FString ToolHint, ToolNote;
	// Quality pass (docs/ui/building.md 3.2 to 3.5): the line in hand as the world's tool plans it, for the strip, the side
	// profile above it and the tags on its bridges and tunnels. Filled by the subsystem from AWbBuild's FWbBuildState.
	struct FWbToolPart
	{
		uint8 Kind = 0;                  // the interface's: 0 ground, 1 embankment, 2 cutting, 3 bridge, 4 tunnel, 5 crossing, 6 site, 7 road, 8 relaid, 9 cleared
		FString Label, Why;
		double LengthM = 0.0, ExtentM = 0.0, FromM = 0.0, ToM = 0.0;
		int64 Cost = 0;
		int32 TopKmh = 0;
		bool bBad = false, bTag = false;
		FVector World = FVector::ZeroVector;   // the tag's anchor, Unreal world space
	};
	struct FWbToolProfilePt { float D = 0.0f, Ground = 0.0f, Water = -1.0e9f, Track = 0.0f; uint8 Layer = 0; bool bBad = false; };
	struct FWbToolFix { FString Key, Text; int64 Cost = 0; };
	struct FWbToolLine
	{
		bool bOn = false;                // a linear plan is in hand (track, road)
		bool bDragging = false;
		bool bPlanning = false;
		double LengthM = 0.0, StartM = 0.0, EndM = 0.0, RiseM = 0.0, FallM = 0.0;
		int32 SteepOneIn = 0;
		uint8 HeightMode = 0;            // EWbHeightMode: 0 follow the land, 1 keep level, 2 no bridges or tunnels
		int32 GradeTiles = 1, EndNudge = 0;
		bool bRoadDirect = false;        // road: one corner (true) or the way round what is there
		bool bBendLate = false;          // the slant first
		int32 Tracks = 1;                // build-lead: single (1) or double (2) track in one drag; 0: the world cannot yet
		int32 SignalEvery = 0;           // signals laid with the track every n pieces (0 none); -1: the world cannot yet
		int32 CurveSize = 0;             // night 5 (track): 0 the widest of three that fits, 1 tight, 2 normal, 3 wide (Shift+T)
		FString Joins;
		TArray<FWbToolPart> Parts;
		TArray<FWbToolProfilePt> Profile;
		TArray<FWbToolFix> Fixes;
	} ToolLine;
	/** The world's tool takes a building key (W shape, E height, G gradient, PgUp/PgDn the end, F the fix): "shape", "height",
	 *  "grade", "raise", "lower", "fix". Set by the subsystem. */
	TFunction<void(const FString& What)> OnBuildKey;
	double TeachSeen[10] = { -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 };   // when a kind of part first showed in this drag (the first-time pulse)
	bool bTeachDrag = false;
	FString TeachLine;                  // the first builds: why the tool chose a structure (the profile says it)
	uint8 TeachKind = 0;
	bool BuildKey(const FKey& Key, bool bShift);
	void DrawToolProfile(const FWbRect& Strip);
	FWbRect DrawLineStrip(const FWbVmTool& T, float Show);
	static FWbCol PartColour(uint8 Kind);
	static const TCHAR* PartName(uint8 Kind);
	int32 ToolProblemsDrawn = 0;       // pinned this frame (scripts: expect problems)
	void SetTool(const FString& Id, int32 Option = 0);
	// The build bar's modes: the tools of one mode at a time on the digits, land and remove in every mode.
	FString BuildMode = TEXT("rail");
	void SetBuildMode(const FString& Mode);
	/** The tools of a mode in bar order (indices into Model.Tools); shared ones not included. */
	TArray<int32> ModeTools(const FString& Mode) const;
	/** Night 4 : the first year a tool, or one of its options, can be
	 *  used (0: always). A tool, a mode without tools and an option are not shown before it. */
	int32 ToolFrom(const FWbVmTool& T) const;
	int32 OptionFrom(const FWbVmTool& T, int32 Option) const;
	bool OptionShown(const FWbVmTool& T, int32 Option) const { return OptionFrom(T, Option) <= Model.Clock.Year; }
	/** The key a tool answers to: the n-th of its mode (tool.n), land and remove their own. */
	FString ToolKey(int32 ToolIndex) const;
	/** The next thing a new player could do: a sentence, the key that starts it and what a click on it does ("tool:<id>",
	 *  "panel:<id>"); empty when there is nothing to say (the first line runs). */
	void NextStep(FString& OutText, FString& OutKey, FString& OutDo) const;
	void DrawNextStep(float BarTop);
	bool bHintDismissed = false;
	// ---- the first-game guide (WbUiGuide.cpp, docs/ui/guide.md): teaches by doing, one step at a time ----
	TSharedPtr<struct FWbGuide> Guide;
	int32 GuideBuilt[32] = {};          // plans handed in per EWbBuildTool (the subsystem copies the world tool's counters)
	int32 GuideSignals = -1, GuideJoins = -1;   // signals placed, track joined to track; -1: not known in this build
	bool bGuideCounters = false, bGuideWasLaying = false, bGuidePlanOk = false;
	FString GuideJoinsLive;             // how the drag in hand meets existing track ("joins the line"), or empty
	FString GuideLastJoins;             // the same, kept from the last frame that had a plan (read when the plan is handed in)
	int32 GuideLoopDrags = 0;           // track drags handed in that branched off or joined existing track (a passing loop's ends)
	int32 GuideRailJoin = -1;           // night 5: track joins the first two rail stations (1), does not (0), not known (-1)
	void DrawGuide(float BarTop);
	void DrawGuideWorld();
	/** Scripts and the settings switch: the guide on or off for good, and back to its first step. */
	void SetGuideOn(bool bOn);
	bool GuideOn() const;
	/** The step the guide shows now ("track", "station.a" ...), "tip:<id>" for an answer, "none" when it is quiet. */
	FString GuideStepId() const;
	FString RosterCargo;                // night 3: the cargo whose lorries (ships ...) a non-rail depot lists
	FString RosterCargoFor;             // the line and duty RosterCargo was chosen for (a new line's cargo opens its list)
	// quality pass (fleet): the buy window's duty chip, sort and toggles (WbUiPlay.cpp)
	FString RosterDuty, RosterDutyFor;
	bool RosterDutyEngine = false, bRosterComing = false, bRosterGone = false;
	int32 RosterSort = 0;
	TArray<FString> RosterCompare;      // the models pinned to compare (stock ids), at most three
	// The demand overlay (night 3): flows between places, served and unserved, anchored to the world; N toggles it.
	bool bDemand = false;
	bool bDemandFreight = false;        // the overlay shows people (passengers), or freight
	TArray<FWbVmFlow> Flows;
	bool bFlowsReal = false;            // from the simulation (Snapshot::flows); else the interface's stand-in reading
	double FlowsAt = -100.0;
	int32 HoverFlow = INDEX_NONE;
	struct FDemandCard { FString Key; double At = 0.0; };   // the flow whose card is open ("from>to") and when it opened
	TOptional<FDemandCard> DemandCard;
	FString MenuCaption;               // night 5: what the world behind the main menu shows ("Train 12 · Lynport – Stanford")
	FString DemandFocusWas;            // night 5: the place whose flows the demand map shows (its card is open)
	void RefreshDemandStandIn();
	void DrawDemand();
	FVector2f Pointer = FVector2f(-1000.0f, -1000.0f);
	bool bToolJoins = false;            // the drag's end is drawn to existing track (the world's FWbBuildState::bSnapped)   // the pointer even while a drag on the world hides it from hovering
	/** Closes every window, toast, snack, menu and popover (scripts). */
	void ResetTransient();
	void SetSpeed(int32 Speed);
	/** The game sets this to send speed changes to the simulation. */
	TFunction<void(int32)> OnSpeed;
	/** The game sets this to make the main camera follow a vehicle (or stop). */
	TFunction<void(const FString& VehicleId, bool bOn)> OnFollow;
	void ShowNews();
	void ShowSnack(const FString& Icon, int32 IconKind, const FString& Text, const FString& Detail, const FString& Action, const FString& ActionKey, float Seconds = 7.0f, const FString& Do = FString());
	void ShowWhy(const FString& What, const FWbRect* Anchor, const FVector2f* At = nullptr);
	void ShowTipNow(const FWbRect& R, const FWbTip& T);
	void OpenMenu(const TArray<FString>& Items, const FWbRect& Anchor, const TCHAR* Tag = TEXT(""));
	/** The label of the item picked from the menu opened with this tag, once; empty otherwise. */
	FString TakeMenuPick(const TCHAR* Tag);
	bool Back();                        // Escape and right-click: put away the smallest thing first

	// ---- live views ----
	TArray<FWbLiveRequest> LiveRequests;                 // filled each frame
	TFunction<UTexture*(const FString& VehicleId, int32 W, int32 H)> LiveTexture;
	/**
	 * World to screen, with the camera that draws this frame. False when the point is behind the camera;
	 * OutRefPx then still lies in the direction of the point, far off screen (for the edge arrows).
	 */
	TFunction<bool(const FVector& World, FVector2f& OutRefPx)> Project;

	// ---- the world (WbUiWorld.cpp) ----
	TArray<FWbWorldThing> Things;       // filled by the game every frame, before Frame()
	FVector ViewOrigin = FVector::ZeroVector;   // the camera of this frame, Unreal world space
	uint32 HoverThing = 0;              // the thing under the pointer, picked by the game every frame (0: none)
	/** Where the hover tag of a long thing stands: over the part under the pointer (the coach, not always the engine). */
	FVector HoverAnchor = FVector::ZeroVector;
	bool bHoverAnchor = false;
	const FWbWorldThing* Thing(uint32 Id) const { for (const FWbWorldThing& T : Things) { if (T.Id == Id) { return &T; } } return nullptr; }
	/** The world label under a point, from the frame last drawn (labels are part of the world: they never take the mouse). */
	uint32 PickLabel(const FVector2f& RefPx) const;
	/** A click on the world that was not a drag: opens the thing (or explains it in Why? mode). */
	void WorldClick(uint32 ThingId, int32 Button, bool bOnLabel = false);
	bool IsSelected(const FWbWorldThing& T) const;
	/** The game moves the camera to a place in map metres (mini-map, edge arrows). */
	TFunction<void(const FVector2f& MapM)> OnGoTo;
	/** The player asks the game for something. False: it cannot be done, and OutProblem says why in a sentence. */
	TFunction<bool(const FWbUiAction& Action, FString& OutProblem)> OnAction;
	/** Asks, and puts the game's answer on screen when it is a no. */
	bool Act(const FWbUiAction& Action);
	/** The build bar or a hotkey took a tool in hand or put it away (the world's tools listen). */
	TFunction<void(const FString& Tool, int32 Option)> OnTool;

	// ---- drawing a line: the stations it calls at, clicked in the world in order ----
	FString LineEdit;                   // the line being given its stops, or empty
	void BeginLineEdit(const FString& LineId);
	void EndLineEdit();
	// ---- the train being put together in a depot's window ----
	TArray<int32> Draft;                // vehicle types, front first
	FString DraftLine;                  // the line it is for; empty: a new line
	// ---- the menus (WbUiScreens.cpp): the main menu, new game, pause, saved games, settings, credits ----
	FWbSettings Set;
	/** Tab 0 display, 1 graphics, 2 interface, 3 controls, 4 game, 5 audio; -1 everything. The game applies and keeps them. */
	TFunction<void(int32 Tab)> OnSettings;
	FKey KeyOf(FName Action) const;
	/** The settings that are the interface's own (size, names, theme, blur, the keys shown on the bar). */
	void ApplyInterfaceSettings();
	TArray<EWbScreen> Screens;          // what is up, the last on top (the main menu is not on it: bStartScreen)
	void PushScreen(EWbScreen S);
	void PopScreen();
	EWbScreen TopScreen() const { return Screens.Num() > 0 ? Screens.Last() : EWbScreen::None; }
	bool MenuUp() const { return bStartScreen || bLoading || Screens.Num() > 0; }
	TArray<FWbSaveInfo> Saves;          // newest first, listed by the game
	bool bSavesSaving = false;          // the saved games screen: saving (a name field) or loading
	int32 SavePick = 0;
	FString SaveName;
	int32 SettingsTab = 0;
	FName KeyCapture;                   // the action whose key is being pressed in Settings, Controls
	float SettingsScroll = 0.0f, SavesScroll = 0.0f;
	int32 ScaleDrag = -1;               // the size slider while it is held: the interface changes size when it is let go
	int32 ListFocus = -1;               // the arrow keys walk the main menu and the pause menu
	TArray<FIntPoint> Resolutions;      // what the monitor offers, listed by the game
	float SettingsContentH = 0.0f, SavesContentH = 0.0f;
	TArray<int32> ListIds;              // the items of the list on screen that can be chosen, in order
	int32 ListDo = 0;                   // the item a key chose, done when the list is next drawn
	void MenuDo(int32 Code);
	FString ScreenNote;                 // what a menu could not do, in a sentence
	double ScreenNoteAt = -100.0;
	int32 PauseSpeed = 1;               // the speed the game had before the pause menu
	int32 DeleteArm = -1;               // the save the Delete button asked about once (a second press deletes)
	double DeleteArmAt = -100.0;
	bool bLoading = false;              // a game is being loaded or started: the screen says so until the world changes
	FString LoadingWhat;
double SavedAt = -1.0;              // when the game was last saved (Now), -1: not in this sitting
	FString Version = TEXT("Version 0.8");
	struct FNgTown { FString Name; FVector2f At = FVector2f::ZeroVector; };   // a town on a preview: where it is, 0..1 from the north-west corner
	TArray<FNgTown> NgTowns[7];      // by card slot; 6 the region (no picture)
	FString NgNote[7];
	void SettingsChanged(int32 Tab) { Set.Chosen |= 1 << Tab; if (Tab == 2) { ApplyInterfaceSettings(); } if (OnSettings) { OnSettings(Tab); } }
	bool KeyIs(const FKey& Key, const TCHAR* Action) const { return Key.IsValid() && Key == KeyOf(FName(Action)); }
	FString KeyText(const TCHAR* Action) const { return WbKeyLabel(KeyOf(FName(Action))); }
	// the new game form
	FString NgCompany = TEXT("Marlvale Railway");
	int32 NgCardSlot[2] = { 2, 4 };   // night 3: the size last chosen on the Marlvale and Sallowwold cards (their NgMap slots)
	int32 NgMap = 6, NgSeed = 7, NgMode = 0;      // quality pass: the 32 km region is the default card (world, perf-cpu)
	static bool bRegionMaker;           // perf-cpu's region maker is in this build: the region is made for any year (WbUiMenus.cpp)   // NgMap: 0 Marlvale (2 km), 1 a county from a seed, 2 Marlvale (4 km, the decades county); NgMode: the tier, an index into Tiers
	// The decades: when a game begins, and how fast its years go (content/eras.wbdata).
	struct FNgEra { FString Id, Name; int32 From = 1850; };
	struct FNgPace { FString Id, Name; int32 Ticks = 14400; bool bDefault = false; };
	TArray<FNgEra> Eras;
	TArray<FNgPace> Paces;
	int32 NgYear = 1905, NgPace = -1;
	FString NgYearText = TEXT("1905");
	FString LoadingCaption;             // the curtain's small line ("Loading", "Making the county")
	/** The picture behind the curtain (a saved game's; an era's): a JPG or PNG on disk, empty for none. */
	void SetLoadingPicture(const FString& Path);
	TStrongObjectPtr<UTexture2D> LoadingPicture;
	/** New game, night 4: fleet's showcase games (content/showcase/showcase_<year>.json), a busy company in each era. */
	struct FShowcase { int32 Year = 0; FString Title, Json, Picture; TStrongObjectPtr<UTexture2D> Tex; };
	TArray<FShowcase> Showcases;
	bool bShowcasesRead = false;
	void ReadShowcases();
	int32 GameCrashes = -1;       // night 4: the running game's crash rule (snapshot crashes: 1 on, 0 off; -1 no game or no rule)
	int32 CrashesAsk = -1;        // the player switched it in Settings during a game: the subsystem sends it
	TStrongObjectPtr<UTexture2D> RegionCardPicture;     // New game: the region card's picture (the era's, until the region is made)
	FString RegionCardPicturePath;
	FString LoadingPicturePath;
	double LoadingShownAt = -1.0;
	float LoadingFill = 0.0f;
	TArray<FWbVmTier> Tiers;
	FString NgSeedText = TEXT("7"), NgCountyName, NgCountyNote, NgCompanyAuto = TEXT("Marlvale Railway");
	TWeakObjectPtr<UTexture> NgPreview[7];
	bool bNgBusy = false;               // a county is being made
	double MainAt = -100.0, ScreenAt = -100.0;
	bool bStartScreen = false;
bool bCanSave = false;              // the game can write and read a saved game
/** Where each world label was drawn this frame, for the anchor self-check: the anchor, its projection, the device-pixel place of the leader's foot. */
	struct FAnchorDrawn { FVector World; FVector2f Foot, Drawn; uint32 Thing = 0; };
	TArray<FAnchorDrawn> AnchorsDrawn;
	/** The mini-map of the running game: a picture made from the simulation's map, the camera's footprint, the trains. */
	struct FMiniMap
	{
		TWeakObjectPtr<UTexture> Texture;
		FVector2f SizeM = FVector2f(512.0f, 512.0f);
		TArray<FVector2f> View;            // the camera's footprint on the ground, map metres, a closed outline
		struct FDot { FVector2f P; int32 Colour = 12; bool bSelected = false; };
		TArray<FDot> Dots;
		bool bValid = false;
		// Night 5: it shows the land round the camera, SpanM across
		// (the wheel over it zooms out to the whole map and back); while the button is down it holds still under the pointer.
		float SpanM = 8000.0f;
		FVector2f Origin = FVector2f::ZeroVector;
		bool bHeldOrigin = false;
	} Mini;

	// ---- statistics and the hand test's questions ----
	int32 NumSurfaces() const { return Surfaces.Num(); }
	bool TipVisible() const { return bTipVisible; }
	/** Where named controls were drawn this frame (every button by its label, and a few rows): scripts point at them by name. */
	TMap<FString, FWbRect> Marks;
	// Scripts: where each named control is, how much of it shows (within the clip it is drawn in and the screen),
	// and the surface it belongs to (a click lands on the topmost surface under the pointer).
	struct FMarkSeen { FWbRect Shown; uint32 Surface = 0; };
	TMap<FString, FMarkSeen> MarksSeen;
	void Mark(const FString& Name, const FWbRect& R)
	{
		Marks.Add(Name, R);
		FWbRect Clip;
		FWbRect Shown = R.Clipped(FWbRect(0.0f, 0.0f, W, H));
		if (D.CurrentClip(Clip)) { Shown = Shown.Clipped(Clip); }
		MarksSeen.Add(Name, FMarkSeen{ Shown, CurSurface });
	}
	/** The topmost surface of the frame last drawn under a point (0: none). */
	uint32 SurfaceAt(const FVector2f& At) const { for (int32 i = Surfaces.Num() - 1; i >= 0; --i) { if (Surfaces[i].R.Contains(At)) { return Surfaces[i].Id; } } return 0; }   // integration: was P, which hides the palette member (C4458, an error in this module)
	bool WhyOpen() const { return Why.bOn; }
	int32 NumToasts() const { return Toasts.Num(); }
	bool LabelShown(uint32 ThingId) const { for (const FLabelHit& Hit : LabelHits) { if (Hit.Thing == ThingId) { return true; } } return false; }
	FString DescribeLayout() const;

private:
	void RegisterWindows();
	void DrawWindows();
	void DrawWindow(FWbWindow& Win);
	void DrawHud();
	void DrawTopBar();
	void DrawBuildBar();
	void DrawToolOptions();
	void DrawMiniMap();
	void DrawWorld();
	void DrawToolProblems();
	void DrawCursorChip();
	// Money rising at a station (night 3): what a delivery paid, or a change to another line's leg.
	struct FWbPop { FVector At = FVector::ZeroVector; int64 Value = 0; double Born = 0.0; bool bChange = false; FString Station; };
	TArray<FWbPop> Pops;
	void DrawPops();
	void DrawProtoLabels();
	void DrawEdgeArrow(const FWbWorldThing& T, const FVector2f& Toward);
	void DrawToasts();
	void DrawSnack();
	void DrawTooltip();
	void DrawMenu();
	void DrawWhy();
	void DrawCalibration();
	void DragWindow(FWbWindow& Win, const FWbRect& Title);
	void PlaceWindow(FWbWindow& Win, float X, float Y);
	float BuildVehicle(FWbWindow& Win, float X, float Y, float Wd);
	float BuildLiveOnly(FWbWindow& Win, float X, float Y, float Wd);
	float BuildLines(FWbWindow& Win, float X, float Y, float Wd);
	float BuildStation(FWbWindow& Win, float X, float Y, float Wd);
	float BuildCatalogue(FWbWindow& Win, float X, float Y, float Wd);
	float BuildFinances(FWbWindow& Win, float X, float Y, float Wd);
	float BuildLine(FWbWindow& Win, float X, float Y, float Wd);
	float BuildStationReal(FWbWindow& Win, const FWbVmStation& S, float X, float Y, float Wd);
	float BuildTown(FWbWindow& Win, float X, float Y, float Wd);
	float BuildDepot(FWbWindow& Win, float X, float Y, float Wd);
	float BuildBooks(FWbWindow& Win, float X, float Y, float Wd);
	float BuildIndustry(FWbWindow& Win, float X, float Y, float Wd);
	float BuildLinesReal(FWbWindow& Win, float X, float Y, float Wd);
	float BuildLineReal(FWbWindow& Win, const FWbVmLine& L, float X, float Y, float Wd);
	float BuildVehicleReal(FWbWindow& Win, FWbVmVehicle& V, float X, float Y, float Wd);
	void DrawLineEdit();
	void DrawScreens();
	void DrawLoading();
	void DrawMainMenu();
	void DrawNewGame();
	void DrawPause();
	void DrawSaves();
	void DrawSettings();
	void DrawCredits();
	bool ScreenKey(const FKey& Key, bool bCtrl, bool bShift);
	/** A modal over a blurred, dimmed screen: returns where its body goes. */
	FWbRect BeginModal(const TCHAR* Title, const TCHAR* Icon, float Wd, float BodyH, float FootH, bool* bOutClose);
	void EndModal();
	bool BigItem(uint32 Id, const FWbRect& R, const FString& Label, const FString& Sub, const TCHAR* Key, bool bOn, const TCHAR* Icon = nullptr, UTexture* Thumb = nullptr, float TitleSize = 14.0f, bool bDisabled = false);
	bool Slider(uint32 Id, const FWbRect& R, int32& Value, int32 Min, int32 Max, int32 Step);
	bool Switch(uint32 Id, float X, float Y, bool& bOn);
	bool Select(uint32 Id, const FWbRect& R, const TArray<FString>& Options, int32& Index);
	float SegWidth(const TArray<FString>& Labels, int32 Value) const;
	/** A form's field (.field): what is typed is the value at once. Returns true when Enter was pressed in it. */
	bool Field(uint32 Id, const FWbRect& R, FString& Value, const TCHAR* Placeholder, const TCHAR* Icon = nullptr, bool bDigits = false, int32 MaxLen = 30, bool bOnImage = false);
	/** A one-line text field. Returns true when Enter committed a changed value. */
	bool TextField(uint32 Id, const FWbRect& R, FString& Value, const TCHAR* Placeholder);
	/** The train a list of vehicle types makes, as the buying window and the line window draw it. */
	void DrawConsist(uint32 Id, float X, float Y, float Wd, const TArray<int32>& Types, TArray<int32>* Editable);

	struct FSurface { uint32 Id = 0; FWbRect R; };
	TArray<FSurface> Surfaces, PrevSurfaces;
	uint32 HotSurface = 0, CurSurface = 0;
	// Keyboard focus: Tab and the arrow keys walk the controls of the focused window; shown only when the keyboard is used.
	TArray<uint32> Focusables, PrevFocusables;
	uint32 FocusId = 0, FocusActivate = 0, FocusSurface = 0;
	bool bFocusVisible = false;
	FWbRect HitClip;                   // while a scrolled body is built: nothing outside it reacts
	bool bHitClip = false;
	float ScrollGrab = 0.0f;
	uint32 Active = 0;                 // the control holding the mouse
	uint32 ActiveSurface = 0;
	TMap<uint32, float> Anims;
	EWbCursor Cursor = EWbCursor::Arrow;
	bool bTextFocus = false;
	uint32 TextId = 0;                 // the text field being typed into
	FString TextBuf;
	bool bTextCommit = false, bTextSeen = false, bTextDigits = false, bTextFresh = false;
	int32 TextMax = 30;
	FWbRect ModalRect, ModalFoot;
	double ModalAlpha = 1.0;
	int32 NextZ = 20;

	// tooltip
	FWbTip TipWant, TipShown;
	FWbRect TipWantRect, TipShownRect;
	bool bTipWant = false, bTipVisible = false, bTipForced = false;
	uint32 TipWantKey = 0, TipKey = 0;
	double TipSince = 0.0, TipHiddenAt = -100.0, TipShownAt = 0.0;

	// window drag
	uint32 DragWin = 0;
	FVector2f DragStartMouse = FVector2f::ZeroVector, DragStartPos = FVector2f::ZeroVector;
	bool bDragMoved = false;
	TMap<FString, FVector2f> SavedPos;
	TMap<FString, bool> SavedPinned;

	// toasts, snack, menu, why
	struct FToast { double At = 0.0; double LeaveAt = -1.0; float Seconds = 9.0f; };
	TArray<FToast> Toasts;
	struct FSnack { bool bOn = false; double At = 0.0, LeaveAt = -1.0; float Seconds = 7.0f; FString Icon, Text, Detail, Action, ActionKey, Do; int32 IconKind = 0; } Snack;
	/** Night 4: what a snack's button does: "depot:<id>" opens that depot's window to buy; "tool:<id>" takes a tool. */
	void SnackDo(const FString& Do);
	struct FMenu { bool bOn = false; TArray<FString> Items; FWbRect Anchor; double At = 0.0; FString Tag, PickTag, Pick; } Menu;
	struct FWhy { bool bOn = false; FWbVmWhy Data; FWbRect Anchor; bool bAnchor = false; FVector2f At = FVector2f::ZeroVector; double OpenedAt = 0.0; } Why;
	struct FLabelHit { uint32 Thing = 0; FWbRect R; };
	TArray<FLabelHit> LabelHits, PrevLabelHits;
	int32 MapMode = 0;
	int32 LinesSortCol = 3; bool bLinesSortAsc = false; int32 LinesMode = 0;
	double BalanceShown = 0.0; bool bBalanceInit = false;
};
