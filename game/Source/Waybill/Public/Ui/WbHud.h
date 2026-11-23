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

class WAYBILL_API FWbHud
{
public:
	explicit FWbHud(UWbGame* InGame) : Game(InGame) {}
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

	/** 1c: the cards' data (no longer drawn, see FWbCard); AWbSignals fills them every frame (newest first). */
	TArray<FWbCard> Cards;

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
	// ---- 2a round 2: show, don't tell (Ui/WbTray.cpp) ----
	/** The first chain's guide: which bar button pulses and what is marked in the world, one thing at a time, from a
	 *  new map to the first timber (then it stops for good on that map). Once a frame before the bar. */
	void Guide();
	void GuideMark();     // the marked place in the world: a soft teal ring and a bobbing chevron
	/** The recipe strip: how a good is made, in pictures (camp, wagon, works, good), over the hovered chip or deed. */
	void Recipe();
	FName GuidePulse;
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
	struct FFloat { FString Text; FVector World; float Age = 0.0f; };
	TArray<FFloat> Floats;
	void FloatTexts(float Dt);
	FString ToastText;
	float ToastLeft = 0.0f;
	// 1c: the signal helper's reasons at its ghost signals, the suggestion's area (Ui/WbHud.cpp)
	void SignalTags();
	float BarBottom = 0.0f;     // the top of the screen's free area (no bar at the top since 2a: 0)
	// ---- ui-panels (2a): the context panel, the research tree and the world chips are drawn by FWbPanels (Ui/WbPanels.h:
	// Ui/WbDock.cpp, Ui/WbResearchUi.cpp, Ui/WbWorldChips.cpp), a view onto the HUD made where it draws ----
	friend struct FWbPanels;
};
