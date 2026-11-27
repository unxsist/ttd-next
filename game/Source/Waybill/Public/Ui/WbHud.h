// The interface of step 2a (the notes of step 2a-first-chain section 3, the mock-up art/2d/ui2/look_light/ui2_light.png):
// pictures, not words. The bar of picture buttons at the bottom centre with its trays (Ui/WbBar.cpp), the stock strip
// top left, the icon tray top right and the goal card bottom left (Ui/WbTray.cpp), the context panel, the research
// screen and the chips over the world (ui-panels: Ui/WbPanels.h), the cost chips and a refusal at the pointer, the
// tile under the pointer outlined, the title and Settings (Ui/WbTitle.cpp). A hover shows a name and a key, nothing
// longer. Drawn with the interface's draw list (WbUiCore.h, the look FWbLook) in reference pixels; every text goes
// through the language table at the draw layer.
#pragma once

#include "CoreMinimal.h"
#include "Ui/WbUiCore.h"
#include "Ui/WbUiGlyphs.h"
#include "WbCore.h"
#include "UObject/StrongObjectPtr.h"

class UWbGame;
class FSlateWindowElementList;
class UTexture2D;
struct FWbTrainTrouble;

/** 1c: what was a card at the bottom left (a hint when trains block each other, a crash). Since 2a it is no longer drawn
 *  (the icon tray shows the chain's news instead); AWbSignals still fills it and scripts check it (expect cards_min). */
struct FWbCard
{
	FString Key;                 // stable while the same thing is meant ("hint_3", "crash_12")
	FName Icon;
	FString Title, Text;         // English (translated whole at the draw layer)
	bool bWarn = false;
	bool bHasWorld = false;      // a place in the world: "Show" goes there, a marker stands there
	FVector World = FVector::ZeroVector;
	TArray<TPair<FName, FString>> Buttons;     // action id, label
	double Born = 0.0;
};

/** ui-alive: sound-3's EWbUiSound by number (WbAudio.h on n3-sound; the order is its). */
namespace WbUiSnd { enum : int32 { TrayOpen, TrayClose, Button, Locked, ChipIn, ChipOut, BarFull, DeedDone, NodeOpen, AgeClosed, LowCoal, Saved, TownGrown, First }; }

/** ui-alive (n3): how large a flourish is. Deed: a deed done (a sparkle at its row). First: the first of anything (the
 *  tray icon rings). Town: a town grew a size. Node: a research node opened (its picture grows, then travels to the bar
 *  button it unlocks, which wakes). Age: the age closes (the large one). */
enum class EWbCheer : uint8 { Deed, First, Town, Node, Age };

class WAYBILL_API FWbHud
{
public:
	explicit FWbHud(UWbGame* InGame) : Game(InGame) {}
	/** 3b: where the guide's pin number I points (for its edge pin's click); false: none. */
	bool GuidePinAt(int32 I, FVector& Out) const;
	/** step 3 round 2 (the newcomer's finding 6): a station was built that does not reach the place the guide meant (its
	 *  badge rings red for a while). */
	double ReachMissAt = -1e9;
	uint32 ReachMissWorks = 0;
	uint8 ReachMissKind = 0;     // EWbSiteKind
	/** step 3 round 2: the nearest clay pit off the screen during the turn's rings (the eye button flies there). */
	FVector TurnPitGo = FVector::ZeroVector;
	float TurnPitGoDist = 0.0f;
	double TurnPitGoAt = -1e9;
	/** step 3 round 2 (the second tester's moment 1): goods a purchase or build was refused for, and when: their tray
	 *  wells pulse red for a moment. */
	TArray<int32> ShortGoods;
	double ShortAt = -1e9;
	/** 3b: a click refused for want of goods, anywhere: at the pointer where it was clicked, each missing good's picture
	 *  and "have / need" for a moment (ShortPopAt), never a sentence. */
	struct FShortPop { int32 Good = 0; int64 Have = 0, Need = 0; };
	TArray<FShortPop> ShortPop;
	FVector2f ShortPopAt = FVector2f::ZeroVector;
	double ShortPopTime = -1e9;
	void ShortPopDraw();
	/** 3b: the guide's lead waits for goods: beside the control it would light, the good's picture and the count filling. */
	void GuidePayChip();
	uint32 LastActKey = 0;
	double LastActAt = 0.0;     // 3b: the player's last act (a command, a panel, a tool): the third line's pins wait for quiet
	void GuideCaption();     // 3b: the age's leads: what the step is for, over the goal card
	bool Init(FString& OutError);
	/** One frame: lays out and draws everything (device size in pixels), then hands the list to Slate. */
	void Paint(FSlateWindowElementList& Out, int32& Layer, const FVector2f& Origin, const FVector2f& DeviceSize, float Dt);

	/** True when the pointer (device pixels) is over a part of the interface (the world must not take a press there). */
	bool WantsPointer(const FVector2f& DevicePx) const;
	/** Mouse on the interface: Kind 1 down, 2 up. True when it took it. */
	bool Mouse(int32 Kind, int32 Btn, const FVector2f& DevicePx);
	/** A control's centre by its id, in device pixels (scripts: "xmouse ui:tool_track"). */
	bool ControlAt(FName Id, FVector2f& OutDevicePx) const;
	float GetScale() const { return Scale; }
	/** Interface size from Settings (percent). */
	void SetUserScale(int32 Pct) { UserScale = FMath::Clamp(Pct, 90, 140) / 100.0f; }
	bool bHidden = false;       // scripts: no interface at all (the clean picture of F8 uses its own switch)
	bool bClean = false;        // F8's clean shot: nothing but the world
	FWbDraw D;
	float W = 0, H = 0;          // reference pixels

	/** A short word over the bar for a moment (Undone, Saved), seconds to show. */
	void Toast(const FString& Text, float Seconds = 2.5f) { ToastText = Text; ToastLeft = Seconds; }
	/** The station whose name sign is under the pointer (last frame), 0 none. */
	uint32 HoveredSign() const { return SignHover; }
	/** A station's name sign's middle in device pixels (scripts: "xmouse sign:ID"). */
	/** playtest: the station sign under a device-pixel point now (HoveredSign is last frame's). */
	uint32 SignUnder(const FVector2f& DevicePx) const { const FVector2f P = DevicePx / Scale; for (int32 i = SignRects.Num() - 1; i >= 0; --i) { if (SignRects[i].R.Contains(P)) { return SignRects[i].Id; } } return 0; }
	bool SignAt(uint32 Id, FVector2f& OutDevicePx) const { for (const FSign& S : SignRects) { if (S.Id == Id) { OutDevicePx = FVector2f(S.R.X + S.R.W * 0.5f, S.R.Y + S.R.H * 0.5f) * Scale; return true; } } return false; }
	/** The price of a build rises from where it was built as small text and fades (as TTD shows a cost). World: Unreal units. */
	/** The wheel over the interface: scrolls the train list when it is open. */
	void Wheel(float Delta);
	void AddFloat(const FString& Text, const FVector& World) { Floats.Add({ Text, World, 0.0f }); if (Floats.Num() > 12) { Floats.RemoveAt(0); } }
	/** game-age (playtest 2b finding 8): what a build cost, as the goods' pictures with their counts ("−480" and the
	 *  timber picture), not words. Sign: "−" for a payment, "+" for goods given back. */
	void AddCostFloat(const TArray<TPair<FName, int64>>& Goods, const FString& Sign, const FVector& World) { FFloat F{ FString(), World, 0.0f }; F.Goods = Goods; F.Sign = Sign; Floats.Add(F); if (Floats.Num() > 12) { Floats.RemoveAt(0); } }

	/** 1c: the cards' data (no longer drawn, see FWbCard); AWbSignals fills them every frame (newest first). */
	TArray<FWbCard> Cards;

	// ---- ui-alive (n3-ui-alive): the world and the interface answer each other (Ui/WbAlive.cpp). All of it draws
	// nothing and does nothing with motion off (FWbSettings::bUiMotion), is never a pane and never takes a click. ----
	/** A small picture flies over the screen from one place to another (reference pixels) along a soft arc in about
	 *  half a second. Delay (seconds) staggers a row of them. Landing kicks the spring Bump (D.M.Spring(Bump, 0)). */
	void Fly(FName Picture, const FVector2f& From, const FVector2f& To, float Size = 26.0f, float Delay = 0.0f, uint64 Bump = 0);
	/** Goods made or unloaded at a place in the world fly to their chip in the stock strip (one to five pictures by
	 *  Count), and the chip bumps and ticks as each lands. World: Unreal units. */
	void FlyToStock(int32 Good, int32 Count, const FVector& World);
	/** Goods paid fly from their chip to the place in the world where the thing was built. */
	void FlyFromStock(int32 Good, int32 Count, const FVector& World);
	/** A short flourish with its sound. From: where it starts on screen (a deed's row, a tray icon, a card). */
	void Cheer(EWbCheer Kind, FName Picture, const FWbRect& From);
	/** Scripts (`cheer deed|first|town|node|age`, WbScript.cpp): the flourish as the game would start it, from the goal
	 *  card or the tray, with the selected node's picture. */
	void ScriptCheer(const FString& Kind);
	/** Scripts (`uibusy SECONDS`): a busy interface for measuring: the pointer sweeps the bar (every button lifts and
	 *  wakes in turn), goods fly every third of a second, a flourish every two seconds. */
	void ScriptBusy(float Seconds) { BusyLeft = Seconds; }
	/** ui-alive (2b, the end of the age): the card that says the age is done (opens by itself after the gate's medallion;
	 *  the closed-age mark in the goal card's place opens it again; Esc and its button close it). */
	void AgeCard(bool bOpen, int32 Age = -1);     // step 3: Age, the age it is about (-1: the last done)
	bool IsAgeCardOpen() const { return bAgeCard; }
	/** A stock chip's rectangle by good (last frame; false while it is not shown). */
	bool StockChipRect(int32 Good, FWbRect& Out) const { const FWbRect* R = StockRects.Find(Good); if (R) { Out = *R; } return R != nullptr; }
	/** The spring a stock chip bumps on (kick it to bump the chip). */
	static uint64 StockBumpKey(int32 Good) { return WbKey(TEXT("stock_bump"), Good); }

	// ---- n4-stock (2026-11-23): the stock tray, its card and the stock panel (Ui/WbStock.cpp; the paintings
	// art/2d/ui3/res_late, res_yard). The tray shows at most ui.stock_slots goods, one well each; with more goods in play
	// its last well is the store ("+N"), which opens the panel of every good (C). Pins choose what stays in the tray. ----
	/** Actions "stock_more" (the panel open or shut), "stock_pin_<good>" (pin or unpin a good). True when it was one. */
	bool StockAction(const FString& Id);
	bool IsStockPanelOpen() const { return bStockPanel; }
	void StockPanelOpen(bool bOpen) { bStockPanel = bOpen; }
	/** The pinned goods by id (FWbGood::Id), in the order they were pinned: kept in a save's facts (WbSave.cpp). */
	const TArray<FName>& StockPins() const { return StockPinsV; }
	void SetStockPins(const TArray<FName>& Pins);
	/** Scripts: `expect stock_ui slots|more|panel|intray|pinned|card|pile|trend ...` (WbScript.cpp). */
	bool StockScriptExpect(const TArray<FString>& A, FString& Found) const;

private:
	struct FCtl { FName Id; FWbRect R; bool bLocked = false; bool bInert = false; };     // bLocked: a click opens the research screen; bInert: only hovered (scripts find it)
	struct FTip { FString Title, Key, Text; FName Picture; };          // Picture: a locked thing's node
	/** A control: registers it for the pointer and scripts (ui:<id>) and gives the state to draw it in. */
	EWbLook Hit(FName Id, const FWbRect& R, bool bActive = false, bool bLocked = false);
	/** Its hover: a name and a key (LockPicture: the node that opens a locked thing, shown beside the name). */
	void Tip(FName Id, const FWbRect& R, const FString& Name, const FString& Key, FName LockPicture = NAME_None);
	/** The hover of R shows below it instead of above (the top of the screen). */
	void HoverBelow(const FWbRect& R) { if (bHoverTip && HoverRect.X == R.X && HoverRect.Y == R.Y) { bHoverAbove = false; } }
	// ---- 2a ui-shell: the bar and its trays (Ui/WbBar.cpp) ----
	void Bar();
	void BarTray();
	void BarToast();
	bool BarActive(const FString& Id) const;
	TMap<FName, FWbRect> BarButtons;
	FWbRect BarRect;
	float TrayTop = 0.0f;     // the top of the open tray (the bar's top when none)
	// ---- 2a ui-shell: the stock strip, the icon tray, the goal card (Ui/WbTray.cpp) ----
	void StockStrip(float Dt);
	void NewsTray();
	void GoalCard();
	void LogPanel();     // s3c: the log (Ui/WbLog.cpp)
	FWbRect LogRect;
	// ---- 2a round 2: show, don't tell (Ui/WbTray.cpp) ----
	/** The first chain's guide: which bar button pulses and what is marked in the world, one thing at a time, from a
	 *  new map to the first timber (then it stops for good on that map). Once a frame before the bar. */
	void Guide();
	void GuideMark();     // the marked place in the world: a soft teal ring and a bobbing chevron
	void GuideMarkOne(const FVector& At, const FIntRect& Tiles, int32 Index);
	/** 3b: a footprint's border on the land (each tile edge, following the slopes): a dark under-line and a coloured line;
	 *  returns the topmost screen point (1e9 when nothing showed). */
	FVector2f OutlineTiles(const FIntRect& Tiles, const FWbCol& Col, float Width);
	/** 3b: placing a station: the camps and works its reach would serve outline their own tiles (their chips light). */
	void ReachLitMarks();
	/** 3b: the pin's one warm colour (nothing else on the map uses it) and its dark edge. */
	static FWbCol PinColor();
	static FWbCol PinEdgeColor();
	/** 3b: the one sign of the guide: a small bright pin bobbing with its tip at Tip (screen, ref px). Engine styling:
	 *  a teal head with a cream rim and a tapering stem, its shadow on what it points at. */
	void Pin(FVector2f Tip, int32 Index, float Alpha = 1.0f, bool bUp = false);     // bUp: the head below, the tip pointing up (at the tray)
	/** 3b: a pin at the screen's edge for a place off screen, an arrow pointing at it; a click flies there (Id). */
	void PinEdge(FVector2f Toward, FName Id, int32 Index);
	struct FGuideRing { FVector At = FVector::ZeroVector; FIntRect Tiles; };
	TArray<FGuideRing> GuideRings;     // 2b: at most two places ringed (game-age's FWbGuide::Rings, or the first chain's own)
	FName GuideTile;                   // 2b: the tile in the pulsing button's tray
	/** The recipe strip: how a good is made, in pictures (camp, wagon, works, good), over the hovered chip or deed. */
	void Recipe();
	/** n4-stock: the recipe's pictures alone (source or inputs, wagon, works, the good); Plus: joined by a plus. */
	void RecipeSteps(int32 Good, TArray<FName>& Steps, TArray<bool>& Plus) const;
	FName GuidePulse;
	// ---- n5-first (Ui/WbFirst.cpp): the first chain led by the hand, trains that cannot do their job ----
	void FirstRow();              // the first chain as a row of pictures over the goal card
	void TroubleMarks();          // a mark over each train that cannot do its job (a click: its cure)
	void GuideGhost();            // the guide's ghost of a works in the world (AWbChainDraw::ShowSuggest)
	void GuideHintLine();         // round 2: a dotted line between two stations when no line could be suggested
	void GuideToolTarget();     // step 3 round 2: the ghost marked while its own tool is in hand and the pointer elsewhere
	void OpenEndMarks();     // step 3 round 2: the platforms' open ends while the Track tool is in hand
	/** The next button: a soft glow, a steady teal ring and a chevron bobbing over it. Radius: the button's corner. */
	void GuideCue(const FWbRect& R, float Radius = -1.0f, int32 Index = 0, bool bChevron = true);     // bChevron false: a tile in a grid (the chevron would sit on the tile above)
	void TroubleBadge(const FWbTrainTrouble& T, float Cx, float Cy, float Size, FName Id);
	void StationReachCard(float X, float& Y);   // placing a station: what it would give and take, as pictures
	int32 ChipRecipeGood = -1;    // a source's chip under the pointer: the recipe of what its good becomes (set before the reset)
	FWbRect ChipRecipeAnchor;
	TSet<FName> GuideGlows;       // panel buttons and tray tiles the guide points at now (FWbGuide::Glow, Tile)
	bool bGuideStrong = false;    // the first chain or a train's cure: the cue, not only the breath
	uint64 GhostShownKey = 0;
	FWbRect FirstRowRect;
	bool bGuideMark = false;
	FVector GuideMarkAt = FVector::ZeroVector;
	FIntRect GuideMarkTiles;      // the marked footprint (the ring goes round it)
	bool bChainDone = false;
	uint64 GuideSeed = ~0ull;
	uint64 TrackRevision = ~0ull;
	int32 PlainTrack = 0;
	int32 RecipeGood = -1;
	FWbRect RecipeAnchor;
	bool bRecipeBelow = false;
	TMap<int32, float> ShownStock;     // the count each chip shows while it rolls to the real one
	TSet<uint32> SeenSent;             // news marked seen by a hover
	void Pointer();
	void Title();      // first-view: the title screen and the loading screen (Ui/WbTitle.cpp)
	void Loading();
	void Settings();
	void Tooltip();
	float AutoScale(float ViewH) const;

	UWbGame* Game = nullptr;
	FWbUiTheme Theme;
	FWbUiFonts Fonts;
	FWbUiIcons Icons;
	FWbUiImages Images;
	FWbUiGlyphs Glyphs;
	float Scale = 1.0f, UserScale = 1.0f;
	double Now = 0.0;
	TArray<FCtl> Ctls, PrevCtls;
	TArray<FWbRect> Panes, PrevPanes;
	// 3b (the blind tester): the map's pins of the last frame (whole rects) and how many waited at the screen's edge;
	// the safe area they keep to; the first line's glide to a pinned thing off screen
	TArray<FWbRect> MapPins, PrevMapPins;
	int32 EdgePins = 0, PrevEdgePins = 0;
	bool bPinMapNow = false;
	FString AutoCamKey; double AutoCamOffAt = 0.0; bool bAutoCamDone = false;
	bool InSafeArea(const FWbRect& R) const;
	void AutoCam(const FVector& MarkAt);
public:
	/** 3b: script checks: the map's pins of the last frame whole and clear of every panel; how many at the edge. */
	bool PinsSafe(FString& Why) const;
	int32 PinsAtEdge() const { return PrevEdgePins; }
private:
	FVector2f MouseRef = FVector2f(-1000, -1000);    // reference pixels
	FName Pressed;
	FName HoverId;
	double HoverSince = 0.0;
	FTip HoverTip;
	FWbRect HoverRect;
	bool bHoverTip = false;
	bool bHoverAbove = true;
	// ---- 1b: the dock on the right, name signs over stations, the selected train's mark (Ui/WbDock.cpp) ----
	void Dock();
	void Signs();
	void TownLabels();      // world-game: the towns' names over the map (Ui/WbTownLabels.cpp)
	void TrainMark();
	struct FSign { uint32 Id; FWbRect R; };
	TArray<FSign> SignRects;
	uint32 SignHover = 0;
	float DockScroll = 0.0f;
	int32 ListScroll = 0;          // the train list: the first row shown
	struct FFloat { FString Text; FVector World; float Age = 0.0f; TArray<TPair<FName, int64>> Goods; FString Sign; };
	TArray<FFloat> Floats;
	void FloatTexts(float Dt);
	FString ToastText;
	float ToastLeft = 0.0f;
	// 1c: the signal helper's reasons at its ghost signals, the suggestion's area (Ui/WbHud.cpp)
	void SignalTags();
	float BarBottom = 0.0f;     // the top of the screen's free area (no bar at the top since 2a: 0)
	// ---- ui-alive (n3): flights, flourishes, what changed since last frame (Ui/WbAlive.cpp) ----
	struct FFly { FName Picture; FVector2f From, To; float Size = 26.0f, Age = 0.0f, Delay = 0.0f, Dur = 0.55f; uint64 Bump = 0; int32 Good = -1; int32 Amount = 0; bool bIn = true; bool bWorldTo = false; FVector World = FVector::ZeroVector; float Arc = 0.0f; float Swoop = 0.0f; /* > 0: it comes into (or leaves) the chip from below by this much */ };
	TArray<FFly> Flies;
	/** s3c-track (the M16 note: "the animation for goods coming out of factories ... is distracting; just a little counter
	 *  above the production site"): what a works made, or a station unloaded into the stock, shows as a small tag over
	 *  the place (the good's picture and "+N"), appearing with each batch and fading where it is; no flight. */
	struct FMadeTag { int32 Good = -1; FName Picture; int32 Count = 0; FVector World = FVector::ZeroVector; float Age = 0.0f; };
	TArray<FMadeTag> MadeTags;
	struct FPuff { FVector2f At; float Age = 0.0f; };
	TArray<FPuff> Puffs;                   // where a paid good landed: a small ring
	TMap<int32, int64> StockHeld;          // per good: what is still flying to its chip (the chip's number waits for it)
	TArray<FName> JustUnlocked;
	struct FCheer { EWbCheer Kind = EWbCheer::Deed; FName Picture; FWbRect From; float Age = 0.0f; FName WakeId; TArray<FName> Wake; TArray<FName> Opens; /* a node: the pictures of what it opens */ bool bFlown = false; };
	struct FPending { int32 Good = 0; int32 Count = 0; FVector World = FVector::ZeroVector; double Since = 0.0, Sent = -100.0; };
	TMap<uint64, FPending> Pending;        // per place and good: what was made and waits a moment to fly together
	uint64 AliveGoodsSeq = 0, AliveWorldSeq = 0;
	TMap<int32, bool> SeenLow;             // per good: its chip warned last frame
	TArray<FCheer> Cheers;
	TMap<int32, FWbRect> StockRects;
	// ---- n4-stock (Ui/WbStock.cpp) ----
	void StockCard();             // the card under the pointer (a good's well in the tray or the panel)
	void StockPanelDraw(const FWbRect& Tray, const FWbRect& MoreWell);
	void StockFlow();             // the net change a minute per good, payments kept out (game ticks)
	void StockChoose(const TArray<int32>& InPlay, int32 Slots);
	bool bStockPanel = false;
	TArray<FName> StockPinsV;
	uint64 PinsSeed = ~0ull;
	TArray<int32> StockSlotsV;    // the goods in the tray, in their wells' order (a good keeps its well)
	int32 StockMoreN = 0;         // goods in play not in the tray ("+N"); 0: no store well
	FWbRect StockMoreRect;        // the store well (the flights of goods not in the tray land on it)
	int32 StockLockedGood = -1;   // the next good still locked, in the tray's last well (-1: none shown)
	int32 StockCardGood = -1;     // the good whose card is open (-1: none)
	FWbRect StockCardAnchor;
	bool bStockCardSide = false;  // the card hangs to the right of its anchor (a good in the panel), else below
	double StockReslotAt = -1e9;
	TMap<int32, int32> StockPileV;    // per good: the pile drawn (1 little, 2 some, 3 much)
	TMap<int32, int32> StockAgeOf;    // per good: the age it was first seen in (the panel's rows)
	struct FFlowSample { uint64 Tick = 0; int64 Net = 0, In = 0, Out = 0; };
	struct FFlow { TArray<FFlowSample> S; int64 Paid = 0, In = 0, Out = 0, LastNet = 0; bool bHave = false; float PerMin = 0.0f, InPerMin = 0.0f, OutPerMin = 0.0f; bool bMeasured = false; bool bSpent = false; };
	TMap<int32, FFlow> StockFlowV;
	uint64 FlowSeq = 0, FlowSeed = ~0ull, FlowTick = 0;
	/** A sound of the interface (EWbUiSound of WbAudio.h as a number; sound-3's hook), panned by X (reference px, < 0: the middle). */
	void UiSound(int32 Sound, FName Good = NAME_None, int32 Amount = 1, float X = -1.0f);
	void Alive(float Dt);          // watches the chain's views for what happened, starts flights and flourishes
	void AliveDraw(float Dt);      // draws them over everything but the hover name
	void AgeEnd(float Dt);         // the end of the age: the card that stays (Ui/WbAgeEnd.cpp)
	// ---- step 3 (game-age2): the turn of an age (Ui/WbAgeTurn.cpp; FWbTurn in WbChain.h) ----
	void AgeTurn(float Dt);        // the age's ticket at the top, the bar waking, the tray's new well, in time with the world
	void TurnTicket(const FWbRect& R, int32 Face, float Stamps);   // the ticket's face: 0 the age that closed, 1 the new one
	/** The goods the turn brings into the tray (their wells come at 4.0 s): hidden until then. */
	bool TurnHidesGood(int32 Good) const;
	uint64 TurnSeen = 0;           // the last turn's serial this interface began to show
	float TurnShownT = -1.0f;      // its clock at the last frame (beats fire once as it passes them)
	TSet<int32> TurnGoods;         // the goods the turn brought into the tray
	TMap<uint32, double> TurnRingAt;   // each new source's teal ring: when it appeared (the interface's clock), for turn.ring_s
	void TurnRings();
	void AgeMark();                // ... and the closed-age mark in the goal card's place
	bool bAgeCard = false, bAgeCardPending = false;
	int32 AgeCardAge = 0;          // the age it is about (FWbAge::Index)
	float AgeCardT = 0.0f;         // seconds since it opened (its numbers count up)
	FWbRect AgeMarkRect;
	bool bAliveSeen = false;
	uint64 AliveSeed = ~0ull;
	TMap<uint32, int32> SeenMade;          // per works: goods made in all (a rise flies to the stock)
	TMap<int32, int64> SeenStock;          // per good: the count (a fall flies to the last build)
	TMap<int32, uint8> SeenNode;           // per node: its state (a node that opens: the flourish)
	TMap<uint64, uint8> SeenDeed;          // per node and deed: done
	TSet<uint32> SeenNews;
	TMap<FName, bool> SeenLock;            // per bar button: locked (a button that unlocks wakes)
	TMap<FName, double> WokeAt;            // per bar button: when it woke (the interface's clock)
	FWbRect GoalRect, GoalPicRect;
	TArray<FWbRect> GoalDeedRects;
	TMap<uint32, FWbRect> NewsRects;
	FVector LastBuildAt = FVector::ZeroVector;
	bool bHaveBuildAt = false;
	bool bTrayWasOpen = false;
	FName TrayAnchor;
	float BarLineX = -1.0f, BarLineAlpha = 0.0f;     // the teal line under the tool in hand
	uint64 PaintedFrame = ~0ull;                    // the frame last painted (a frame painted twice passes its time once)
	int32 ShownSpeed = -1;                          // the speed the bar last showed (a change by key dips its button)
	struct FUnlocked { FName Button; TArray<FName> Pictures; float Age = 0.0f; bool bLocked = false; /* step 3: shown under a padlock (what the age brings later) */ float Life = 2.6f; };
	TArray<FUnlocked> Unlocked;                     // what a node just opened, shown over its bar button for a moment
	TMap<uint64, double> PeopleSent;                // per station and train: when passengers last flew (the interface's clock)
	float BusyLeft = 0.0f, BusyClock = 0.0f;     // uibusy (measuring)
	int32 BusyStep = 0;

	// ---- ui-panels (2a): the context panel, the research tree and the world chips are drawn by FWbPanels (Ui/WbPanels.h:
	// Ui/WbDock.cpp, Ui/WbResearchUi.cpp, Ui/WbWorldChips.cpp), a view onto the HUD made where it draws ----
	friend struct FWbPanels;
};
