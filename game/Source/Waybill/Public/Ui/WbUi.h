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

struct FWbVmCompany { FString Name; int64 Balance = 0; int64 YearChange = 0; };
struct FWbVmClock { int32 Day = 1; int32 Month = 1; int32 Year = 1905; float YearFrac = 0.0f; FString Season = TEXT("spring"); FString NextSeason; int32 Speed = 1; };
struct FWbVmGoal { FString Title; int32 Done = 0; int32 Of = 1; int64 Reward = 0; bool bThousands = false; TArray<FString> Steps; };
struct FWbVmLine
{
	FString Id, Code, Name, Cargo, Mode, Issue;
	int32 Colour = 12, Vehicles = 0, Headway = 0;
	float Load = 0.0f;
	int64 Profit = 0;
	TArray<float> Trend;
	TArray<FString> Stops;     // station names in order
};
struct FWbVmConsist { FString Type, Name; float Width = 30.0f; int32 Load = 0, Cap = 0; };
struct FWbVmCargoOnBoard { FString Cargo; int32 Amount = 0; FString To; };
struct FWbVmYear { int32 Year = 0; int64 Profit = 0; bool bPartial = false; };
struct FWbVmFix { FString Label, Icon, Cost, Toast, OpenKind, OpenKey; bool bPrimary = false; };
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
};
struct FWbVmStationCargo { FString Cargo, Name, Unit; int32 Waiting = 0, Rating = -1, Was = -1; TArray<TPair<FString, int32>> Causes; };
struct FWbVmStation { FString Id, Name, Town; int32 Built = 0, Platforms = 0; TArray<FString> Lines; TArray<FWbVmStationCargo> Cargo; TArray<FString> Accepts; FWbVmWhy Why; };
struct FWbVmLabel { FString Kind, Icon, Text, N, LineId, OpenKind, OpenKey, Tip; bool bWarn = false; float U = 0, V = 0; bool bInWorld = false; FVector WorldPos = FVector::ZeroVector; };
struct FWbVmCallout { FString Text, Why; float U = 0, V = 0; bool bValid = false; };
struct FWbVmToolOption { FString Icon, Name, Desc; };
struct FWbVmTool { FString Id, Icon, Name, Key, Desc, Unit; int64 Price = 0; TArray<FWbVmToolOption> Options; };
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
	void Pane(const FWbRect& R, bool bOver = false, float Radius = 6.0f, bool bDeepShadow = false);
	float BtnWidth(const FString& Label, const TCHAR* Icon = nullptr, const TCHAR* Key = nullptr, int32 Size = 1) const;
	bool Btn(uint32 Id, const FWbRect& R, const FString& Label, const TCHAR* Icon = nullptr, EWbBtn Style = EWbBtn::Default, const FWbTip* T = nullptr, const TCHAR* Key = nullptr, int32 Size = 1, bool bOn = false, bool bDisabled = false);
	bool IconBtn(uint32 Id, const FWbRect& R, const TCHAR* Icon, bool bOn = false, const FWbTip* T = nullptr, bool bOnImage = false, const TCHAR* Badge = nullptr);
	float KeyChipWidth(const FString& Key) const;
	void KeyChip(float X, float Y, const FString& Key);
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
	/** .live: the second camera with its chips and buttons. */
	void LiveView(FWbWindow& Win, const FWbVmVehicle& V, const FWbRect& R, bool bPinnable, bool bRoundBottom);

	// ---- window manager (ui.js WM) ----
	TMap<FString, FWbWindowKind> Kinds;
	/** Stable addresses: a window's build may open another window while a reference to it is held. */
	TIndirectArray<FWbWindow> Windows;
	FWbWindow* Open(const FString& Kind, const FString& Key = FString(), int32 Tab = -1, bool bPinned = false, const FVector2f* At = nullptr);
	void Close(FWbWindow& Win);
	void Toggle(const FString& Kind, const FString& Key = FString());
	bool CloseTop();
	void CloseAll();
	void FocusWindow(FWbWindow& Win);
	FWbWindow* Focused();
	void LoadLayout();
	void SaveLayout();

	// ---- HUD state ----
	FString Tool;                      // active build tool id, empty for none
	int32 ToolOption = 0;
	bool bWhyMode = false;
	int32 ToolCount = 0;               // tiles (or pieces) in the build being dragged; 0 at rest
	void SetTool(const FString& Id, int32 Option = 0);
	/** Closes every window, toast, snack, menu and popover (scripts). */
	void ResetTransient();
	void SetSpeed(int32 Speed);
	/** The game sets this to send speed changes to the simulation. */
	TFunction<void(int32)> OnSpeed;
	/** The game sets this to make the main camera follow a vehicle (or stop). */
	TFunction<void(const FString& VehicleId, bool bOn)> OnFollow;
	void ShowNews();
	void ShowSnack(const FString& Icon, int32 IconKind, const FString& Text, const FString& Detail, const FString& Action, const FString& ActionKey, float Seconds = 7.0f);
	void ShowWhy(const FString& What, const FWbRect* Anchor, const FVector2f* At = nullptr);
	void ShowTipNow(const FWbRect& R, const FWbTip& T);
	void OpenMenu(const TArray<FString>& Items, const FWbRect& Anchor);
	bool Back();                        // Escape and right-click: put away the smallest thing first

	// ---- live views ----
	TArray<FWbLiveRequest> LiveRequests;                 // filled each frame
	TFunction<UTexture*(const FString& VehicleId, int32 W, int32 H)> LiveTexture;
	/** World to screen for labels that follow things; returns false when behind the camera. */
	TFunction<bool(const FVector& World, FVector2f& OutRefPx)> Project;

	// ---- statistics ----
	int32 NumSurfaces() const { return Surfaces.Num(); }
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
	void DrawWorldLabels();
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
	struct FSnack { bool bOn = false; double At = 0.0, LeaveAt = -1.0; float Seconds = 7.0f; FString Icon, Text, Detail, Action, ActionKey; int32 IconKind = 0; } Snack;
	struct FMenu { bool bOn = false; TArray<FString> Items; FWbRect Anchor; double At = 0.0; } Menu;
	struct FWhy { bool bOn = false; FWbVmWhy Data; FWbRect Anchor; bool bAnchor = false; FVector2f At = FVector2f::ZeroVector; double OpenedAt = 0.0; } Why;
	int32 MapMode = 0;
	int32 LinesSortCol = 3; bool bLinesSortAsc = false; int32 LinesMode = 0;
	double BalanceShown = 0.0; bool bBalanceInit = false;
};
