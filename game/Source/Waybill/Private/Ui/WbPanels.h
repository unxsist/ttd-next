// Step 2a (the notes of step 2a-first-chain section 3): the context panel on the right edge, the research tree and the
// chips over the world, drawn to the light mock-up (art/2d/ui2/look_light/ui2_light.png): pictures of the game's own
// models instead of words. Owned by the ui-panels helper: Ui/WbDock.cpp, Ui/WbResearchUi.cpp, Ui/WbWorldChips.cpp.
// FWbPanels is a short-lived view onto the HUD (a friend of FWbHud), made once per frame where it draws.
#pragma once

#include "Ui/WbHud.h"
#include "WbChain.h"

class UWbGame;
class FWbChain;
struct FWbSite;

// ---- n3 ui-age (step 2b): what the age's cards read, gathered in one place (Ui/WbAgeViews.cpp) from WbChain.h, so a
// view game-age adds is wired once. A field whose view is not in yet keeps its default and its part of a card is
// simply not drawn. ----
struct FWbAgeSite
{
	bool bDormant = false;      // a pit or mine whose node has not opened: a padlock
	FName LockNode, LockPicture;
	FString LockName;
	int32 MissingGood = -1;     // a works standing for want of this input (the ironworks: ore or coal)
};
struct FWbAgeTrain
{
	bool bBurns = false;        // its engine burns a good from the stock
	int32 Fuel = -1;
	FName FuelPicture;
	float PerMinute = 0.0f;     // at its present load
	bool bCrawl = false;        // the stock has none: it crawls
};
struct FWbAgeWant
{
	int32 Good = -1;            // -1: passengers
	FName Picture;
	bool bLocked = false;       // the town does not ask for it yet (its node's picture and name)
	FName LockPicture;
	FString LockName;
	bool bServed = false;       // it arrived lately
	int32 Lately = 0;           // how much, a minute
};
struct FWbAgeTown
{
	uint32 Id = 0;
	FString Name;
	FVector Anchor = FVector::ZeroVector;
	FIntRect Tiles;
	int32 Houses = 0, People = 0;
	int32 Size = 0;             // 0 hamlet, 1 village, 2 town, 3 city
	int32 SizeFrom = 0, SizeTo = 0;     // the houses this size began at and the next size comes at (SizeTo 0: the largest)
	float Growth = 0.0f;        // toward its next house, 0..1
	bool bGrowing = false;      // served now: the bar moves
	TArray<FWbAgeWant> Wants;
	int32 PaxWaiting = 0, PaxIn = 0, PaxOut = 0;
	TArray<uint32> Stations;
	bool bWantsUnmet = false;   // asks for something nobody brings (the mark over the map)
};
struct FWbAgeTree
{
	int32 Age = 0;              // the age being played, 0..5
	int32 Gate = -1;            // the node that closes the age (FWbNode::Index), -1 none
	int32 GateCol = -1;
	FName AgePicture[6];
};
struct FWbAgeSave
{
	int32 Slot = 0;             // game-age's slot index
	bool bAuto = false;
	int32 Age = 0;              // 0..5
	double PlayedSeconds = 0.0;
	FDateTime When;
	FString Picture;            // a small picture of the map at that time (a file beside the save), empty: none
	FString Name;               // the map's name or seed
	bool bLatest = false;
};
namespace WbAge
{
	FWbAgeSite Site(const FWbChain& Ch, const FWbSite& S);
	FWbAgeTrain Train(UWbGame* Game, uint32 Train);
	/** Whether a vehicle kind burns a good (the buy tray); the good's picture. */
	bool Burns(UWbGame* Game, uint8 VehicleKind, FName& OutFuelPicture);
	TArray<FWbAgeTown> Towns(UWbGame* Game);
	bool Town(UWbGame* Game, uint32 Id, FWbAgeTown& Out);
	FWbAgeTree Tree(const FWbChain& Ch);
	TArray<FWbAgeSave> Saves(UWbGame* Game);
	/** The game is writing a save by itself now, or did within the last seconds (the quiet mark): 0 none, else the
	 *  seconds since it began. */
	bool Autosaving(UWbGame* Game, double& OutSince);
	/** Saving, loading and deleting: game-age's actions. Slot -1: a new slot. */
	void SaveInto(UWbGame* Game, int32 Slot);
	void SaveLoad(UWbGame* Game, int32 Slot);
	void SaveDelete(UWbGame* Game, int32 Slot);
}

struct FWbPanels
{
	explicit FWbPanels(FWbHud& InHud);
	FWbHud& H;
	FWbDraw& D;
	UWbGame* Game;

	// ---- the parts (the theme's own calls where ui-shell has them, see WbPanels.cpp) ----
	/** The ivory card behind a panel. */
	void Card(const FWbRect& R);
	/** A picture of one of the game's own models (the art-icons atlas), fitted into R keeping its proportions. Alpha
	 *  dims it (locked things). Returns the rectangle it took. */
	FWbRect Pic(FName Name, const FWbRect& R, float Alpha = 1.0f, bool bAlignLeft = false, bool bDim = false, bool bMirror = false);
	/** A symbol of the icon set at the mock-up's weight (the line a device pixel heavier). */
	void BoldIcon(FName Icon, float X, float Y, float Size, const FWbCol& C);
	/** The width a picture takes at a height. */
	float PicW(FName Name, float Height) const;
	/** A goods chip: the good's picture and a number. Returns its width. Height H. */
	float Chip(float X, float Y, float Ht, FName Picture, const FString& Num, bool bShort = false, bool bLock = false);
	float ChipW(FName Picture, const FString& Num, float Ht) const;
	/** A fact: a symbol and a number in a small well (speed, power, weight). */
	void Fact(const FWbRect& R, FName Icon, const FString& Num, const FString& Tip);
	/** A round icon button. Returns true while hovered. */
	bool Round(FName Id, float Cx, float Cy, float Radius, FName Icon, bool bOn, bool bEnabled, const FString& Tip, const FString& Key = FString(), const FWbCol* Ink = nullptr);
	/** A picture tile (a well with a model's picture), its cost in chips under it. */
	bool Tile(FName Id, const FWbRect& R, FName Picture, bool bOn, bool bLocked, const FString& Tip, const TArray<FWbChipPart>& Cost = TArray<FWbChipPart>(), FName LockPicture = NAME_None);
	/** A thin progress bar. */
	void Progress(const FWbRect& R, float T);
	/** Registers a control and gives its look from the pointer (FWbHud::Hit); a disabled one is not registered. */
	EWbLook Hit(FName Id, const FWbRect& R, bool bOn, bool bEnabled);
	/** The name (and key) on hover. */
	void Tip(FName Id, const FWbRect& R, const FString& Name, const FString& Key);
	/** A clickable row (hover and selection wash). */
	bool Row(FName Id, const FWbRect& R, bool bSel, const FString& Tip = FString());
	/** A hover area with a tooltip and no action. */
	bool Hint(const FWbRect& R, FName Key, const FString& Tip);
	/** A train's vehicles, side pictures in a row, head first, fitted into the width. Returns the width used. */
	float Strip(float X, float Y, float Ht, const TArray<FName>& V, float MaxW, float Alpha = 1.0f, bool bMirror = false);
	float StripW(const TArray<FName>& V, float Ht) const;
	/** A train's side pictures, head first (loaded wagons with their load). */
	TArray<FName> SidePics(const wbg::TrainInfo& T) const;
	/** 1 near, fading to 0 far: the world chips by the camera's zoom (tiles across). */
	static float ZoomFade(const class AWbCameraRig* Rig);
	/** A small symbol telling a train's state (running, loading, at a signal, in the depot, crashed, lost). */
	FName StateIcon(const wbg::TrainInfo& T, bool& bOutWarn) const;
	FString TrainName(uint32 Id) const { return FString::Printf(TEXT("Train %u"), Id); }

	// ---- the panels (Ui/WbDock.cpp) ----
	void Dock();
	float Header(const FWbRect& R, float Y);      // the close button; returns Y
	void Train(const FWbRect& R, float& Y);
	void Depot(const FWbRect& R, float& Y);
	void Station(const FWbRect& R, float& Y);
	void List(const FWbRect& R, float& Y);
	void Route(float X, float Y, float Wd, const wbg::TrainInfo& T, const std::vector<wbg::Order>& O);
	/** The hover of a buy tile: the vehicle large with its facts, or (locked) the node that opens it with its deeds. */
	void BuyCard(const wbg::VehicleModel& M, const struct FWbLock& Lk, const FWbRect& Tile, float Right);

	// ---- round 3: why a place is idle (wb::Stall) as a small mark (Ui/WbWorldChips.cpp) ----
	struct FMark { FName Pic, Sym; FString Line; bool bHollow = false; float WarmAfter = -1.0f; };
	static FMark MarkFor(uint8 Stall);
	/** Draws a mark (round badge) centred at Cx, Cy; Key: its place and stall (the warm tone after a while); TipId:
	 *  its one short line on hover. False when the stall shows nothing. */
	bool Mark(const FMark& M, float Cx, float Cy, float Size, uint64 Key, FName TipId);
	void ForgetStall(uint64 Key);
	/** R lies under a pane of the last frame other than a world chip (the dock, the bar, a card). */
	bool UnderPane(const FWbRect& R) const;
	/** A standing train's mark (nothing fits, waits its turn) centred at Cx, Cy; false when it has none. */
	bool TrainStall(uint32 Train, float Cx, float Cy, float Size, FName TipId);
	/** The card of a source or a works (Ui/WbDock.cpp). */
	void WorksCard(const FWbRect& R, float& Y);

	// ---- n3 ui-age (step 2b): the age's cards and screens ----
	/** A card's picture: a wide window on the thing itself (ui-alive's live window; the still picture until it lands).
	 *  Kind: 0 camp or source, 1 works, 2 station, 3 train, 4 town, 5 depot. Returns its height. */
	float Portrait(const FWbRect& R, FName Picture, int32 Kind, uint32 Id);
	/** The live window itself; false when there is none for this thing (the caller draws the still picture). */
	bool LiveWindow(const FWbRect& R, int32 Kind, uint32 Id);
	/** A pile as a bar: the good's picture, how full, count over cap. bShort: the input a works stands for. */
	void Pile(float X, float Y, float Wd, const FWbGoodCount& G, bool bShort = false);
	/** One thing a place needs: there (a teal tick) or missing (a ghost with a plus; ClickId: what a click does). */
	bool Link(const FWbRect& R, FName Picture, bool bThere, FName TipId, const FString& TipLine, FName ClickId = NAME_None);
	/** A town's card (Ui/WbDock.cpp). */
	void TownCard(const FWbRect& R, float& Y);
	/** The one short line for a works that stands for want of an input (whole lines, so each is in the language table). */
	static FString NoInputLine(FName GoodId)
	{
		const FString G = GoodId.ToString();
		if (G == TEXT("logs")) { return TEXT("No logs come in"); }
		if (G == TEXT("coal")) { return TEXT("No coal comes in"); }
		if (G.Contains(TEXT("ore"))) { return TEXT("No ore comes in"); }
		return TEXT("Nothing comes in");
	}
	/** The fuel mark of a crawling train (out of coal), centred; false when it does not crawl. */
	bool FuelMark(uint32 Train, float Cx, float Cy, float Size, FName TipId);
	/** The screen of saves and the quiet autosave mark (Ui/WbSaveUi.cpp): ui-alive calls it once a frame. */
	void SaveScreen();

	// ---- the research tree (Ui/WbResearchUi.cpp) and the chips over the world (Ui/WbWorldChips.cpp) ----
	void Research();
	void WorldChips();

	// a row's hover and press wash (the rest of the colours: D.L, ui-shell's look)
	static FWbCol RowHover() { return FWbCol::Hex(0x6E5638, 0.07f); }
	static FWbCol RowPress() { return FWbCol::Hex(0x6E5638, 0.13f); }
	static FWbFont F(int32 Weight, float Size) { return FWbFont::W(Weight, Size); }
};

/** The pictures' names (art-icons' list) for the game's things. */
namespace WbPic
{
	FName Vehicle(wbg::VehicleKind K);
	FName Station();
	FName Depot();
}
