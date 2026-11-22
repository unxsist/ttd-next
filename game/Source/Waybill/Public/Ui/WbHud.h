// The interface of step 1a (docs/steps/1a section 11, sketch art/2d/reboot/ui_top_light): one slim light bar at the
// top (Rail, Land, Train, Undo, Redo, the three speeds, New map, Settings), the active group's tools in a strip under
// it, tooltips with hotkeys, the tag at the pointer, the hint line at the bottom, the tile under the pointer outlined,
// the plain main menu and Settings. Drawn with the interface's draw list (WbUiCore.h) in reference pixels; every text
// goes through the language table at the draw layer.
#pragma once

#include "CoreMinimal.h"
#include "Ui/WbUiCore.h"
#include "Ui/WbUiGlyphs.h"
#include "WbCore.h"
#include "UObject/StrongObjectPtr.h"

class UWbGame;
class FSlateWindowElementList;
class UTexture2D;

/** 1c: a calm card at the bottom left (the notes of step 1c-signals section 4): a hint when trains block each other, a
 *  news line (a crash). Never a pop-up that stops play: it sits there until it is no longer true or is closed. */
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

	/** A short message over the hint line (Undone, Saved), seconds to show. */
	void Toast(const FString& Text, float Seconds = 2.5f) { ToastText = Text; ToastLeft = Seconds; }
	/** The station whose name sign is under the pointer (last frame), 0 none. */
	uint32 HoveredSign() const { return SignHover; }
	/** A station's name sign's middle in device pixels (scripts: "xmouse sign:ID"). */
	bool SignAt(uint32 Id, FVector2f& OutDevicePx) const { for (const FSign& S : SignRects) { if (S.Id == Id) { OutDevicePx = FVector2f(S.R.X + S.R.W * 0.5f, S.R.Y + S.R.H * 0.5f) * Scale; return true; } } return false; }
	/** The price of a build rises from where it was built as small text and fades (as TTD shows a cost). World: Unreal units. */
	/** The wheel over the interface: scrolls the train list when it is open. */
	void Wheel(float Delta);
	void AddFloat(const FString& Text, const FVector& World) { Floats.Add({ Text, World, 0.0f }); if (Floats.Num() > 12) { Floats.RemoveAt(0); } }

	// ---- 1c: the handbook (F1) and the cards (Ui/WbHandbook.cpp) ----
	bool IsBookOpen() const { return bBook; }
	/** Opens the handbook at a page id ("" the contents). */
	void OpenBook(const FString& Page);
	void CloseBook() { bBook = false; }
	/** A handbook control: handbook (F1, toggles), hb_close, hb_contents, hb_prev, hb_next, hb_page_<id>. */
	void BookAction(const FString& Id);
	FString BookPageId() const { return Pages.IsValidIndex(BookAt) ? Pages[BookAt].Id : FString(); }
	/** The cards shown at the bottom left; the game fills them every frame (newest first). */
	TArray<FWbCard> Cards;

private:
	struct FCtl { FName Id; FWbRect R; };
	struct FTip { FString Title, Key, Text; };
	bool Button(FName Id, const FWbRect& R, FName Icon, const FString& Label, bool bOn, bool bEnabled, const FTip& Tip, bool bLabelBelow);
	void Bar();
	void Strip();
	void SignalStrip(float Top);     // 1c
	void Pointer();
	void HintLine();
	void Title();      // first-view: the title screen and the loading screen (Ui/WbTitle.cpp)
	void Loading();
	void Settings();
	void Tooltip();
	void Panel(const FWbRect& R, float Radius = 0.0f);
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
	// ---- 1b: the dock on the right, name signs over stations, the selected train's mark (Ui/WbDock.cpp) ----
	void Dock();
	void Signs();
	void TownLabels();      // world-game: the towns' names over the map (Ui/WbTownLabels.cpp)
	void TrainMark();
	float DockHeader(const FWbRect& R, FName Icon, const FString& Title, const FString& Sub, const FWbCol& SubInk);
	float DockSection(float X, float Y, float Wd, const FString& Label, const FString& Right = FString());
	bool DockRow(FName Id, const FWbRect& R, bool bSel, bool bMark);
	using FDockButton = TTuple<FName, FName, FString, bool, FTip>;
	/** One row of buttons; Cols (from DockColumns) gives every button's width, so rows on top of each other line up. */
	void DockButtons(float X, float& Y, float Wd, const TArray<FDockButton>& Bs, const TArray<float>* Cols = nullptr, bool bColIcons = false);
	/** Shared column widths for rows of the same count, each column as wide as its longest label needs. */
	TArray<float> DockColumns(float Wd, const TArray<TArray<FDockButton>>& Rows, bool& bOutIcons) const;
	void DockTrain(const FWbRect& R, float& Y);
	void DockDepot(const FWbRect& R, float& Y);
	void DockStation(const FWbRect& R, float& Y);
	void DockList(const FWbRect& R, float& Y);
	void VehicleStrip(float X, float Y, const std::vector<wbg::VehicleKind>& V, float MaxW);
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
	// 1c
	void Handbook();
	float BookExample(float X, float Y, float W, const FString& Page);     // title-demo: "Show me a working example" (Ui/WbTitle.cpp)
	void CardsDraw();
	float StepsCard(float Bottom);     // round 3: "First steps"; returns the y above it
	void CardMarkers();
	void SignalTags();      // the helper's reasons at its ghost signals, the suggestion's area
	void LoadBook();
	/** A paragraph translated whole, then wrapped to Wd; returns the y under it. */
	float Para(float X, float Y, float Wd, const FString& English, const FWbFont& Ft, const FWbCol& C, float LineH);
	struct FBookPage { FString Id, Title, Pic, Section; TArray<FString> Paras; };
	TArray<FBookPage> Pages;
	bool bBookLoaded = false;
	bool bBook = false;
	int32 BookAt = -1;          // -1 the contents
	float BookTop = 0.0f;
	TMap<FString, TStrongObjectPtr<UTexture2D>> BookPics;
	float BarBottom = 0.0f;
};
