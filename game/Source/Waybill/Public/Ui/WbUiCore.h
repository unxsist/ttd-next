// The interface's foundation: design tokens, fonts, icons, pictures and the draw list.
// See docs/spikes/06-ui.md. Everything the interface draws goes through FWbDraw, in the
// reference pixels (one is 1.25 device pixels at 1440 lines and 100 %), and is snapped to device pixels once,
// when the list is handed to Slate.
#pragma once

#include "CoreMinimal.h"
#include "Fonts/FontCache.h"
#include "Fonts/SlateFontInfo.h"
#include "Styling/SlateBrush.h"
#include "UObject/StrongObjectPtr.h"

class FSlateWindowElementList;
class FWbUiGlyphs;
class UTexture;
class UTexture2D;

/** A CSS colour: sRGB-encoded components 0..1, straight alpha. Blending is done in this space, as a browser does. */
struct FWbCol
{
	float R = 0, G = 0, B = 0, A = 0;
	FWbCol() = default;
	FWbCol(float InR, float InG, float InB, float InA = 1.0f) : R(InR), G(InG), B(InB), A(InA) {}
	static FWbCol Hex(uint32 Rgb, float Alpha = 1.0f) { return FWbCol(((Rgb >> 16) & 255) / 255.0f, ((Rgb >> 8) & 255) / 255.0f, (Rgb & 255) / 255.0f, Alpha); }
	FWbCol WithA(float Alpha) const { return FWbCol(R, G, B, Alpha); }
	FWbCol MulA(float M) const { return FWbCol(R, G, B, A * M); }
	static FWbCol Mix(const FWbCol& X, const FWbCol& Y, float T) { return FWbCol(X.R + (Y.R - X.R) * T, X.G + (Y.G - X.G) * T, X.B + (Y.B - X.B) * T, X.A + (Y.A - X.A) * T); }
	/** CSS color-mix(in srgb, C p%, transparent). */
	FWbCol Wash(float Share) const { return FWbCol(R, G, B, A * Share); }
};

struct FWbRect
{
	float X = 0, Y = 0, W = 0, H = 0;
	FWbRect() = default;
	FWbRect(float InX, float InY, float InW, float InH) : X(InX), Y(InY), W(InW), H(InH) {}
	float R() const { return X + W; }
	float B() const { return Y + H; }
	bool Contains(const FVector2f& P) const { return P.X >= X && P.X < X + W && P.Y >= Y && P.Y < Y + H; }
	/** The part both rectangles cover (W or H 0 when they do not meet). */
	FWbRect Clipped(const FWbRect& O) const
	{
		const float L = FMath::Max(X, O.X), T = FMath::Max(Y, O.Y);
		return FWbRect(L, T, FMath::Max(0.0f, FMath::Min(R(), O.R()) - L), FMath::Max(0.0f, FMath::Min(B(), O.B()) - T));
	}
	FWbRect Inset(float D) const { return FWbRect(X + D, Y + D, W - 2 * D, H - 2 * D); }
	FWbRect Inset(float L, float T, float Rr, float Bb) const { return FWbRect(X + L, Y + T, W - L - Rr, H - T - Bb); }
};

enum class EWbFace : uint8 { Regular, Medium, SemiBold, Bold, TightMedium, TightSemiBold, Num };

// ---- ticket (n5-ticket, 2026-11-23): the interface as the printed paper of a railway around 1900 (tickets, luggage
// labels, waybills, timetables; art/2d/ui3/char_ticket/char_ticket.png, the painting the player chose). The six faces are
// Archivo cut semi-condensed (Regular .. Bold) and condensed (the two Tight faces), with tabular figures
// (tools/ui/ticket_fonts.py, Content/Ui/Fonts/ArchivoTicket-*.ttf, SIL OFL). Tune key ui.ticket 0: Inter and the look of
// step 2a's mock-up, for comparison (read once, when the interface starts). ----
/** The ticket look and its type are on (FWbHud::Init sets it from ui.ticket before the fonts load). */
WAYBILL_API extern bool GWbTicket;
/** ticket, for measuring only (tune ui.ticket_dbg, read every frame): 1 cards and labels as plain boxes, 2 no dotted
 *  lines, 4 no printed rules inside cards. 0: as designed. */
WAYBILL_API extern int32 GWbTicketDbg;
/** Archivo's x-height is a little lower than Inter's: its type is drawn this much larger, so it reads as large. */
WAYBILL_API float WbTypeScale();
/** The font file of a face in the type in force. */
WAYBILL_API const TCHAR* WbFaceFile(EWbFace Face);

/** A text style: face, size in reference pixels, letter spacing in em. */
struct FWbFont
{
	EWbFace Face = EWbFace::Regular;
	float Size = 13.0f;
	float Spacing = 0.0f;
	/** ticket: drawn in capitals (after the language's table), as a timetable prints titles and small labels. */
	bool bCaps = false;
	FWbFont() = default;
	FWbFont(EWbFace InFace, float InSize, float InSpacing = 0.0f) : Face(InFace), Size(InSize), Spacing(InSpacing) {}
	/** Weight 400, 500, 600, 700 of Inter at a size. */
	static FWbFont W(int32 Weight, float Size, float Spacing = 0.0f)
	{
		return FWbFont(Weight >= 700 ? EWbFace::Bold : Weight >= 600 ? EWbFace::SemiBold : Weight >= 500 ? EWbFace::Medium : EWbFace::Regular, Size, Spacing);
	}
	/** Inter Display 500 / 600: the tighter face (hotkey chips, badges, line codes). */
	static FWbFont Tight(float Size = 10.0f, float Spacing = 0.0f, int32 Weight = 600) { return FWbFont(Weight >= 600 ? EWbFace::TightSemiBold : EWbFace::TightMedium, Size, Spacing); }
	/** ticket: the same style in capitals with a little letter spacing (with the ticket look off: unchanged). */
	FWbFont Caps(float Track = 0.05f) const { FWbFont F = *this; if (GWbTicket) { F.bCaps = true; F.Spacing = Track; } return F; }
};

struct FWbShadowLayer { float X = 0, Y = 0, Blur = 0; FWbCol C; };

/** The colour tokens of the current theme, by name (ui/prototype/css/tokens.css). */
struct FWbPalette
{
	FWbCol Pane, PaneOver, PaneFlat, Well, Raise, Hover, Press, Select, Line, LineStrong, EdgeHi, EdgeLo;
	FWbCol Text, Text2, Text3, TextOnAccent, Accent, AccentHi, AccentText, Pos, Neg, Warn, Info, Scrim, WorldLabel, OnImage, OnImageText;
	TArray<FWbShadowLayer> Shadow, ShadowPop;
};

/** Design tokens loaded from Content/Ui/tokens.json (generated from the prototype by tools/ui/ue_export.py). */
class WAYBILL_API FWbUiTheme
{
public:
	bool Load(FString& OutError);
	void SetTheme(const FString& Name);
	void Toggle() { SetTheme(ThemeName == TEXT("dark") ? TEXT("light") : TEXT("dark")); }
	const FString& GetThemeName() const { return ThemeName; }
	bool IsDark() const { return ThemeName == TEXT("dark"); }
	const FWbPalette& P() const { return Palette; }
	/** Any colour token by its CSS name without the dashes ("pane-over"). */
	FWbCol C(const TCHAR* Name) const;
	/** Line colours 1..14 and whether text on them is dark (decided by luminance, as darkInk in ui.js). */
	FWbCol Line(int32 Index1) const { return Lines.IsValidIndex(Index1 - 1) ? Lines[Index1 - 1] : FWbCol::Hex(0x5C6574); }
	bool DarkInk(int32 Index1) const;
	float Px(const TCHAR* Name, float Default = 0.0f) const { const float* V = PxTokens.Find(FName(Name)); return V ? *V : Default; }
	float Ms(const TCHAR* Name, float Default = 0.0f) const { const float* V = MsTokens.Find(FName(Name)); return V ? *V : Default; }
	/** cubic-bezier easing by token name ("ease-out"), T in 0..1. */
	float Ease(const TCHAR* Name, float T) const;
	const TArray<FString>& IconNames() const { return Icons; }
	const TMap<FString, FString>& IconAlias() const { return Alias; }
	struct FImageInfo { FString Name; int32 W = 0, H = 0; FIntPoint Hot = FIntPoint::ZeroValue; };
	const TArray<FImageInfo>& Images() const { return ImageList; }
	const TArray<FString>& ProbeText() const { return ProbeStrings; }
	struct FProbeStyle { FString Family; int32 Weight = 400; float Size = 13; float Spacing = 0; };
	const TArray<FProbeStyle>& ProbeStyles() const { return ProbeStyleList; }
	static FString Dir();
	/** ui-shell: the "look" block of tokens.json (colours, shadows, sizes by name), applied to a FWbLook by WbApplyLook. */
	struct FLookData { TMap<FName, FWbCol> Colors; TMap<FName, TArray<FWbShadowLayer>> Shadows; TMap<FName, float> Px; };
	const FLookData& LookData() const { return LookTokens; }

private:
	struct FThemeData { TMap<FName, FWbCol> Colors; TMap<FName, TArray<FWbShadowLayer>> Shadows; };
	TMap<FString, FThemeData> Themes;
	TMap<FName, float> PxTokens, MsTokens;
	TMap<FName, FVector4f> EaseTokens;
	TArray<FWbCol> Lines;
	TArray<FString> Icons;
	TMap<FString, FString> Alias;
	TArray<FImageInfo> ImageList;
	TArray<FString> ProbeStrings;
	TArray<FProbeStyle> ProbeStyleList;
	FString ThemeName = TEXT("dark");
	FWbPalette Palette;
	FLookData LookTokens;
};

/** One shaped string at one device size: what Chromium would lay out (fractional advances), snapped glyph by glyph. */
struct FWbTextRun
{
	TArray<FShapedGlyphEntry> Glyphs;   // as Slate shaped them at the device size
	TArray<float> Advance;              // ideal advance per glyph in device pixels (linear metrics, kerning and spacing included)
	float Width = 0.0f;                 // ideal width in device pixels
	int16 Baseline = 0;                 // Slate: from the bottom of the line to the baseline (negative)
	uint16 MaxHeight = 0;
	int32 Chars = 0;
	TSharedPtr<FShapedGlyphSequence> Snapped[4];   // per quarter-pixel start offset
	float SnappedWidth[4] = { 0, 0, 0, 0 };        // what the snapped run really takes, in device pixels
	double LastUsed = 0.0;
};

/** Inter from Content/Ui/Fonts, loaded as loose files (no font assets), shaped and cached per string. */
class WAYBILL_API FWbUiFonts
{
public:
	void Init();
	/** 0 none, 1 light auto, 2 auto, 3 the font's own. Clears the cache. */
	void SetHinting(int32 Mode);
	int32 GetHinting() const { return Hinting; }
	FSlateFontInfo Info(EWbFace Face, float DevicePx) const;
	TSharedPtr<FWbTextRun> Run(const FString& Text, const FWbFont& Style, float Scale);
	/** Width in reference pixels: the same number at every scale, as in the prototype. */
	float Width(const FString& Text, const FWbFont& Style, float Scale) { return Run(Text, Style, Scale)->Width / Scale; }
	/** Slate's own width for the string (whole-pixel advances), for the probe report. */
	float SlateWidth(const FString& Text, const FWbFont& Style, float Scale);
	TSharedRef<FShapedGlyphSequence> Snapped(FWbTextRun& InRun, float StartFrac);
	void Trim(double Now);
	int32 NumRuns() const { return Runs.Num(); }
	bool bSubpixelLayout = true;   // false: Slate's whole-pixel advances (for comparison)

private:
	TSharedPtr<FCompositeFont> Composite;
	TMap<uint32, TSharedPtr<FWbTextRun>> Runs;
	int32 Hinting = 0;
};

/** The icon masks of the art kit (Content/Ui/icons.bin, 96 px alpha), resampled to the exact device size on demand. */
class WAYBILL_API FWbUiIcons
{
public:
	bool Load(const FWbUiTheme& Theme, FString& OutError);
	struct FSlot { FBox2f UV = FBox2f(FVector2f::ZeroVector, FVector2f::ZeroVector); int32 Px = 0; bool bValid = false; };
	/** The slot of an icon at a device size; an icon asked for the first time appears on the next frame. */
	FSlot Get(FName Name, int32 DevicePx);
	bool Has(FName Name) const { return Index.Contains(Name); }
	/** Call once per frame before drawing: packs newly asked sizes into the atlas texture. */
	void Update();
	/** Rasterises every icon at the standard sizes for a scale, so nothing pops in later. */
	void Prewarm(float Scale);
	UTexture2D* Texture() const { return Atlas.Get(); }
	void Reset();
	int32 NumSlots() const { return Slots.Num(); }

private:
	void Raster(int32 Icon, int32 Px, uint8* Out) const;
	TArray<uint8> Masters;
	int32 Cell = 96;
	TMap<FName, int32> Index;
	TMap<uint64, FSlot> Slots;
	TArray<uint64> Pending;
	TArray<uint8> Pixels;           // BGRA atlas, CPU copy
	int32 AtlasW = 1024, AtlasH = 1024, PenX = 1, PenY = 1, RowH = 0;
	TStrongObjectPtr<UTexture2D> Atlas;
	bool bDirty = false;
};

/** The few pictures the interface shows as content (Content/Ui/images.bin): news pictures, the mini-map stand-in, cursors. */
class WAYBILL_API FWbUiImages
{
public:
	bool Load(const FWbUiTheme& Theme, FString& OutError);
	UTexture2D* Get(const FString& Name);
	FIntPoint Size(const FString& Name) const;
	const TArray<uint8>* Raw(const FString& Name, int32& OutW, int32& OutH) const;

private:
	struct FEntry { int32 W = 0, H = 0; TArray<uint8> Bgra; TStrongObjectPtr<UTexture2D> Texture; };
	TMap<FString, FEntry> Entries;
};

// ---- art-icons (n2-art-icons): the colour pictures of the game's own models. Owned by art-icons; see
// the notes of step 2a-pictures for the names and tools/pictures/ for how they are made. ----
/** The picture atlas (Content/Ui/pictures.bin): one colour master with alpha per name, area-filtered to the exact
    device size on first use (synchronously, so a picture never pops in) and packed into a run-time atlas texture.
    Loaded on first use; shared by every draw list. */
class WAYBILL_API FWbUiPictures
{
public:
	static FWbUiPictures& Get();
	bool Has(FName Name) const { return Index.Contains(Name); }
	/** Width over height of a picture's master (1 for the square ones; side_veh_* are wider, all at one scale). */
	float Aspect(FName Name) const;
	/** For side_veh_*: the master's width in metres of vehicle at the shared side scale (0 if unknown). */
	float Metres(FName Name) const;
	struct FSlot { FBox2f UV = FBox2f(FVector2f::ZeroVector, FVector2f::ZeroVector); int32 W = 0, H = 0; bool bValid = false; };
	/** The slot of a picture at a device size, rasterised now if new. Variant 0 plain, 1 dimmed (locked). */
	FSlot Request(FName Name, int32 DeviceW, int32 DeviceH, int32 Variant);
	/** Uploads what Request rasterised; FWbDraw::Flush calls it before drawing. */
	void Update();
	/** Rasterises every picture at heights (reference px) for a scale, so the first frame needs no work. */
	void Prewarm(float Scale, const TArray<float>& Heights);
	UTexture2D* Texture() const { return Atlas.Get(); }
	const TArray<FName>& Names() const { return Order; }
	bool IsLoaded() const { return bLoaded; }

private:
	bool Load();
	void Reset();
	void Raster(int32 Pic, int32 W, int32 H, int32 Variant, uint8* OutBgra) const;
	struct FMaster { FName Name; int32 W = 0, H = 0; float Metres = 0.0f; TArray<uint8> Rgba; };   // premultiplied
	TArray<FMaster> Masters;
	TArray<FName> Order;
	TMap<FName, int32> Index;
	TMap<uint64, FSlot> Slots;
	TArray<uint8> Pixels;
	int32 AtlasW = 2048, AtlasH = 2048, PenX = 1, PenY = 1, RowH = 0;
	TStrongObjectPtr<UTexture2D> Atlas;
	bool bDirty = false, bTried = false, bLoaded = false;
	// step 3 (game-age2): what changed since the last upload; only that region goes to the GPU (a whole 2048 x 2048
	// upload a new picture cost about 25 ms: the turn of an age showed many new pictures and stuttered)
	bool bFullDirty = true;
	int32 DirtyX0 = 0, DirtyY0 = 0, DirtyX1 = 0, DirtyY1 = 0;
};
// ---- end art-icons ----

/** How a colour reaches the screen: the display-list colour is CSS sRGB, Slate wants linear. */
WAYBILL_API FLinearColor WbToLinear(const FWbCol& C);
WAYBILL_API extern int32 GWbUiGammaMode;     // 0: exact sRGB curve, 1: power 2.2 (matches Slate's output encode)

// ---- ui-shell (n2-ui-shell): the look of step 2a, the light mock-up the player picked
// (art/2d/ui2/look_light/ui2_light.png). Every panel is built from FWbDraw's Card, Chip, PictureButton, Tile,
// RoundButton, RoundPicture and Progress below; nobody restyles on their own. Values come from tokens.json "look";
// the defaults here are the same numbers, so a missing block still draws the right thing. ----

/** The look's tokens: colours (CSS sRGB, straight alpha) and sizes in reference pixels. */
struct FWbLook
{
	FWbCol Card = FWbCol::Hex(0xF7EEDB, 0.94f);          // warm ivory card, a little see-through
	FWbCol CardSolid = FWbCol::Hex(0xF8F0E0, 0.985f);    // a card that must be read over anything (tips, the pointer)
	FWbCol Edge = FWbCol::Hex(0x6E5638, 0.28f);          // the hair-thin darker edge (one device pixel)
	FWbCol EdgeIn = FWbCol::Hex(0xFFFCF4, 0.55f);        // the light top edge inside a card
	FWbCol Well = FWbCol::Hex(0xFBF5E9, 0.85f);          // a picture button's slightly recessed well
	FWbCol WellEdge = FWbCol::Hex(0x6E5638, 0.2f);
	FWbCol WellHover = FWbCol::Hex(0xFFFCF6);
	FWbCol WellPress = FWbCol::Hex(0xE8DDC7);
	FWbCol WellActive = FWbCol::Hex(0xFDF9F0);
	FWbCol Ink = FWbCol::Hex(0x33261C);                  // charcoal brown: names, numbers
	FWbCol Ink2 = FWbCol::Hex(0x685846);                 // second rank: symbols, small numbers
	FWbCol Ink3 = FWbCol::Hex(0x968672);                 // dimmed, locked
	FWbCol Accent = FWbCol::Hex(0x188C80);               // the one teal: active, progress, new
	FWbCol AccentWash = FWbCol::Hex(0x188C80, 0.14f);
	FWbCol Neg = FWbCol::Hex(0xB23E28);                  // not enough, a refusal
	FWbCol Locked = FWbCol::Hex(0xEEE5D2, 0.5f);         // laid over a locked well: pale
	FWbCol Divider = FWbCol::Hex(0x6E5638, 0.2f);
	FWbCol Trough = FWbCol::Hex(0x6E5638, 0.13f);        // a progress bar's empty part
	FWbCol Scrim = FWbCol::Hex(0x281E14, 0.28f);         // behind a screen over the game (Settings)
	// ticket (n5-ticket): the printed paper. Rule: the dark ink of a printed line (a card's double rule, a well's frame,
	// a dotted leader), used at the alphas below. Stamp: the oxblood of the ink stamp and of warnings.
	FWbCol Rule = FWbCol::Hex(0x34372A, 1.0f);
	FWbCol Stamp = FWbCol::Hex(0x8E2A22);
	float RuleA = 0.85f, FrameA = 0.58f, LeaderA = 0.6f;     // round 2: the painting's dark, plainly double rule   // a card's double rule, a well's label frame, a leader's dots
	float Notch = 10.0f, NotchWell = 4.0f;                 // the concave cut of a card's corners, of a well's
	float RuleInset = 3.5f, RuleGap = 2.6f;               // the double rule: how far inside the edge, the gap between
	float PaperA = 1.0f;                                  // how strongly the paper's grain shows (tune ui.paper)
	TArray<FWbShadowLayer> Shadow = { { 0.0f, 3.0f, 9.0f, FWbCol::Hex(0x3C2A14, 0.24f) }, { 0.0f, 1.0f, 2.0f, FWbCol::Hex(0x3C2A14, 0.12f) } };
	TArray<FWbShadowLayer> ShadowLift = { { 0.0f, 5.0f, 14.0f, FWbCol::Hex(0x3C2A14, 0.24f) }, { 0.0f, 1.0f, 3.0f, FWbCol::Hex(0x3C2A14, 0.14f) } };
	TArray<FWbShadowLayer> ShadowTight = { { 0.0f, 1.0f, 3.0f, FWbCol::Hex(0x3C2A14, 0.22f) }, { 0.0f, 0.5f, 1.0f, FWbCol::Hex(0x3C2A14, 0.12f) } };     // round buttons inside a card
	TArray<FWbShadowLayer> PulseGlow = { { 0.0f, 0.0f, 12.0f, FWbCol::Hex(0x188C80, 0.55f) } };
	float Radius = 9.0f, RadiusWell = 5.0f;     // measured on the mock-up: ~9 mock px on its cards
	float BarBtn = 56.0f, BarGap = 4.0f, BarPad = 6.0f, BarBottom = 16.0f, BarSpeed = 34.0f;
	float TileW = 98.0f, TileH = 112.0f, TilePic = 76.0f, TrayGap = 6.0f;
	float ChipH = 58.0f, ChipGap = 12.0f, Margin = 24.0f;
	float Round = 76.0f, RoundGap = 9.0f, RoundSmall = 40.0f;
	float ProgressH = 9.0f;
	float FsStock = 23.0f, FsNum = 13.0f, FsName = 12.5f, FsTitle = 16.0f, FsKey = 10.5f;
	/** The fonts: numbers are semi-bold (Inter), names medium. */
	FWbFont Number(float Size) const { return GWbTicket ? FWbFont::Tight(FMath::RoundToFloat(Size * 1.12f * 2.0f) * 0.5f, 0.0f, 600) : FWbFont::W(600, Size); }     // ticket: tall narrow figures, as if stamped
	FWbFont Name(float Size = 0.0f) const { return FWbFont::W(500, Size > 0.0f ? Size : FsName); }
	FWbFont Title() const { return GWbTicket ? FWbFont::Tight(FsTitle + 1.0f, 0.0f, 600).Caps(0.04f) : FWbFont::W(600, FsTitle); }
	FWbFont Key() const { return FWbFont::Tight(FsKey); }
	/** A card's heading at a size (a train's, a station's, a town's name): ticket: the condensed face in capitals, a little
	 *  larger (capitals read smaller); else bold. */
	FWbFont Head(float Size) const { return GWbTicket ? FWbFont::Tight(Size + 2.5f, 0.0f, 600).Caps(0.06f) : FWbFont::W(700, Size); }
	/** ticket: a small label in capitals with wide spacing (a timetable's column heads). */
	FWbFont Label(float Size = 10.0f) const { return FWbFont::W(600, Size).Caps(0.1f); }
};

/** The state a control is drawn in (FWbHud::Hit gives it from the pointer). */
enum class EWbLook : uint8 { Normal, Hover, Pressed, Active, Locked };

/** How a row of chips sits: on its own card (the stock strip), flat inside a card (a tile's cost), or as a small card
 *  at the pointer (a build's cost). */
enum class EWbChip : uint8 { Card, Flat, Small };

/** One chip: a picture and a number. bShort: there is not enough of it (drawn in the refusal colour). */
struct FWbChipPart
{
	FName Picture;
	FString Text;
	bool bShort = false;
	FWbChipPart() = default;
	FWbChipPart(FName InPicture, const FString& InText, bool bInShort = false) : Picture(InPicture), Text(InText), bShort(bInShort) {}
};
/** Fills a look from the theme's "look" block; names it lacks keep the defaults. */
WAYBILL_API void WbApplyLook(const FWbUiTheme& Theme, FWbLook& Out);
// ---- end ui-shell look ----

// ---- ui-alive (n3-ui-alive, the night of 2026-11-23): motion. One small spring and tween store for the whole
// interface, kept in the draw list (D.M), so every panel moves in one manner and nobody animates on their own.
// Values are keyed: a key is stable while the same thing is meant (WbKey("dock", panel, id)). A value that was not
// asked for a quarter of a second starts afresh. Time is the interface's own clock (the sum of the frames' Dt), so a
// film on a fixed time step shows the motion as it is. bOn false (Settings: Motion off): every value is at its target
// at once, nothing arrives, leaves, flies or flourishes. Published in the notes of step 2b ("ui-alive"). ----

/** A stable key from a name and up to two numbers. */
WAYBILL_API uint64 WbKey(const TCHAR* Name, int64 A = 0, int64 B = 0);
WAYBILL_API uint64 WbKey(FName Name, int64 A = 0, int64 B = 0);

namespace WbEase
{
	inline float Out(float T) { T = FMath::Clamp(T, 0.0f, 1.0f); const float U = 1.0f - T; return 1.0f - U * U * U; }
	inline float In(float T) { T = FMath::Clamp(T, 0.0f, 1.0f); return T * T * T; }
	inline float InOut(float T) { T = FMath::Clamp(T, 0.0f, 1.0f); return T < 0.5f ? 4.0f * T * T * T : 1.0f - 4.0f * (1.0f - T) * (1.0f - T) * (1.0f - T); }
	/** Out with one small overshoot (about 6 %): a thing that pops into place. */
	inline float Back(float T) { T = FMath::Clamp(T, 0.0f, 1.0f); const float U = T - 1.0f; return 1.0f + 2.1f * U * U * U + 1.1f * U * U; }
	/** 0, up to 1 in the middle, 0 again: a bump. */
	inline float Bump(float T) { T = FMath::Clamp(T, 0.0f, 1.0f); return FMath::Sin(T * PI); }
}

class WAYBILL_API FWbUiMotion
{
public:
	/** Settings: Motion. Off: To, From, Spring and Roll give the target, Shot gives 1. */
	bool bOn = true;
	/** The interface's clock in seconds and this frame's step. */
	double Now = 0.0;
	float Dt = 0.0f;
	/** Once a frame before anything is drawn (FWbHud::Paint). */
	void Tick(float InDt);

	/** Eases to Target without overshoot: the value for this frame. HalfMs: the time to cover half of what is left
	 *  (45: there in about 150 ms). First asked: at Target. Asked twice in a frame: the same value. */
	float To(uint64 Key, float Target, float HalfMs = 45.0f);
	/** As To, but first asked it starts at Start (a bar that fills from 0, a card's presence from 0). */
	float From(uint64 Key, float Start, float Target, float HalfMs = 45.0f);
	/** A spring with a little life: reaches Target with one small overshoot (Damp 0.7: about 5 %), in about 150 ms. */
	float Spring(uint64 Key, float Target, float Hz = 6.5f, float Damp = 0.7f);
	/** Pushes a Spring value (units a second): a bump that swings back to its target. */
	void Kick(uint64 Key, float Velocity);
	/** Puts a value somewhere at once. */
	void Set(uint64 Key, float Value);
	/** A count that rolls to Value: what to show this frame (there within about 350 ms). */
	int64 Roll(uint64 Key, int64 Value);
	/** Remembers Value under Key and returns what was remembered before (first asked: Value). For "did it change". */
	float Last(uint64 Key, float Value);

	/** A one-shot: starts now. */
	void Fire(uint64 Key);
	/** Seconds since Fire (very large when never). */
	float Since(uint64 Key) const;
	/** 0..1 over Ms since Fire, linear (1 when never fired, when over, or with motion off). Ease it with WbEase. */
	float Shot(uint64 Key, float Ms) const;
	/** True while anything moved this frame (a value not at its target, a one-shot under way). */
	bool IsBusy() const { return bBusy; }

private:
	struct FVal { double X = 0.0; float V = 0.0f; float Target = 0.0f; double Used = -1.0; uint64 Frame = 0; };
	FVal& Val(uint64 Key, float Start, bool& bFresh);
	TMap<uint64, FVal> Vals;
	TMap<uint64, double> Shots;
	uint64 Frame = 0;
	double PrunedAt = 0.0;
	bool bBusy = false;
};

/** How a card arrives (and leaves, the same way back): a fade alone, rising out of what is below it (a tray out of the
 *  bar), dropping from above, sliding from an edge, or popping from its middle (a tray icon). */
enum class EWbArrive : uint8 { Fade, Rise, Drop, FromLeft, FromRight, Pop };

/** What a live window looks at (FWbDraw::LiveView): the id is the core's (a train, a station, a depot), the site's
 *  (FWbSite::Id of a camp or a works) or a town's index. */
enum class EWbLive : uint8 { Train, Camp, Works, Station, Depot, Town };
/** The live window's source (Ui/WbLiveView.cpp sets it): the picture of a thing in the world at a device size and
 *  how far it is faded in (0..1). Null: no live windows. */
WAYBILL_API extern UTexture* (*GWbLiveViewAsk)(EWbLive What, uint32 Id, int32 DeviceW, int32 DeviceH, float& OutAlpha);
/** The live windows look into this game's world (FWbHud::Init calls it; Ui/WbLiveView.cpp). */
WAYBILL_API void WbLiveViewBind(class UWbGame* Game);
/** How many pictures the live window has taken since the game began (measuring). */
WAYBILL_API int32 WbLiveViewTaken();
// ---- end ui-alive motion ----

/** The display list. Coordinates are reference pixels; Flush snaps to device pixels. */
class WAYBILL_API FWbDraw
{
public:
	void Begin(float InScale, FWbUiFonts* InFonts, FWbUiIcons* InIcons, FWbUiGlyphs* InGlyphs = nullptr);

	void Fill(const FWbRect& R, const FWbCol& C, float Radius = 0.0f) { FillR(R, C, FVector4f(Radius, Radius, Radius, Radius)); }
	/** Radii: top left, top right, bottom right, bottom left. */
	void FillR(const FWbRect& R, const FWbCol& C, const FVector4f& Radii);
	/** A border inside the rectangle. Width in device pixels when bDevicePx (hairlines), else reference pixels. */
	void Stroke(const FWbRect& R, const FWbCol& C, float Radius = 0.0f, float Width = 1.0f, bool bDevicePx = true);
	/** CSS box-shadow outside the rectangle: offset, blur radius, colour. Radius: the box's corner radius (the shadow
	    is cut out under the rounded shape only). */
	void Shadow(const FWbRect& R, const FWbShadowLayer& Layer, float Radius = 0.0f);
	/** The world behind the rectangle, blurred (CSS backdrop-filter: blur). */
	void Blur(const FWbRect& R, float Radius, float Sigma);
	/** Text with its baseline at Y. Returns the width in reference pixels. Align 0: X is the left edge;
	    1: X is the right edge (the drawn glyphs end exactly there); 0.5: X is the centre. */
	float Text(float X, float BaselineY, const FString& S, const FWbFont& F, const FWbCol& C, float Align = 0.0f);
	float TextW(const FString& S, const FWbFont& F) const;
	/** Text in a CSS line box: the box top, the line height. Align 0 left, 0.5 centre, 1 right within Width. */
	float TextBox(float X, float Top, float LineH, const FString& S, const FWbFont& F, const FWbCol& C, float Width = 0.0f, float Align = 0.0f);
	void Icon(FName Name, float X, float Y, float Size, const FWbCol& C);
	/** art-icons: a colour picture of a model (pictures.bin), fitted inside R keeping its aspect, centred, and snapped
	    to whole device pixels. Tint multiplies (white: as rendered; its alpha fades). bDimmed: greyed and lightened,
	    for locked things (draw the padlock over it with Icon). A name not in the atlas draws nothing. */
	void Picture(FName Name, const FWbRect& R, const FWbCol& Tint = FWbCol(1, 1, 1, 1), bool bDimmed = false, bool bMirror = false);     // bMirror (ui-panels): left and right swapped (a train running right)
	/** art-icons: the picture's width over height; a train in a row is side_veh_* pictures at one height, each
	    PictureAspect * H wide, laid edge to edge. */
	static float PictureAspect(FName Name) { return FWbUiPictures::Get().Aspect(Name); }
	/** bOpaque ignores the texture's alpha (a scene capture leaves it undefined). */
	void Image(UTexture* Texture, const FWbRect& R, const FWbCol& Tint = FWbCol(1, 1, 1, 1), const FBox2f& UV = FBox2f(FVector2f(0, 0), FVector2f(1, 1)), const FVector4f& Radii = FVector4f(0, 0, 0, 0), bool bOpaque = false);
	void Lines(const TArray<FVector2f>& Points, const FWbCol& C, float Width);
	void PushClip(const FWbRect& R);
	void PopClip();
	/** The clip in force while drawing now (each nested clip within the one around it); false: none. */
	bool CurrentClip(FWbRect& Out) const { if (Clips.Num() == 0) { return false; } Out = Clips.Last(); return true; }
	TArray<FWbRect> Clips;
	/** Everything until PopXf moves by Offset, scales around Pivot and fades by Alpha (window and toast motion). */
	void PushXf(const FVector2f& Offset, float Scale, const FVector2f& Pivot, float Alpha);
	void PopXf();
	/** Reserves Count commands to be filled in later (a pane behind content whose height is not known yet). */
	int32 Hole(int32 Count);
	void FillHole(int32 Index);
	void EndHole();

	// ---- ui-shell: the look's pieces (see FWbLook). Pictures are the game's own models (Picture, art-icons); a
	// name the atlas does not have falls back to the symbol of the same meaning (FallbackIcon), never to a drawing. ----
	/** A card: the short soft shadow, the ivory fill, the hair-thin darker edge. Radius < 0: the look's. bLift: the
	 *  higher shadow of a tray or a tip. Alpha fades the whole card. */
	void Card(const FWbRect& R, float Radius = -1.0f, bool bLift = false, float Alpha = 1.0f);
	/** A picture button's well alone (no picture), in a state. */
	void Well(const FWbRect& R, EWbLook S, float Radius = -1.0f);
	/** A square picture button: the well, the picture inset, the teal underline when active, pale with a padlock when
	 *  locked, and a soft teal glow when Pulse > 0 (0..1, the caller breathes it). */
	void PictureButton(const FWbRect& R, FName Picture, EWbLook S, float Pulse = 0.0f, FName FallbackIcon = NAME_None);
	/** A tray tile: a larger picture over a row of cost chips (none: the picture fills the tile). */
	void Tile(const FWbRect& R, FName Picture, EWbLook S, const TArray<FWbChipPart>& Cost = TArray<FWbChipPart>(), float Pulse = 0.0f, FName FallbackIcon = NAME_None);
	/** A row of chips from (X, Y), H tall; returns the width it took. A part with no picture is a number alone; a part
	 *  with no text is a dimmed chip with a padlock (the next good). */
	float Chips(float X, float Y, float H, const TArray<FWbChipPart>& Parts, EWbChip Style, float Alpha = 1.0f);
	float ChipsW(float H, const TArray<FWbChipPart>& Parts, EWbChip Style) const;
	/** One chip (see Chips). */
	float Chip(float X, float Y, float H, const FWbChipPart& Part, EWbChip Style, float Alpha = 1.0f) { return Chips(X, Y, H, { Part }, Style, Alpha); }
	/** A round button with a symbol from the icon set (stop, turn, depot, eye, copy, pause...). Ink: the symbol's colour
	 *  (default: the look's ink; active: teal). */
	void RoundButton(const FWbRect& R, FName Icon, EWbLook S, const FWbCol* Ink = nullptr);
	/** A round card holding a picture (the icon tray): bNew puts the teal dot at its top right, bAlert a small "!" on
	 *  a red disc there instead (a crash, a train that cannot leave). */
	void RoundPicture(const FWbRect& R, FName Picture, EWbLook S, bool bNew = false, bool bAlert = false, float Alpha = 1.0f, FName FallbackIcon = NAME_None);
	/** A thin progress bar: the trough and the teal part (T 0..1). ui-alive: with a Key the teal part eases to T (from
	 *  empty when first shown), a light runs along it when it grows, and it swells and flashes once when it fills. */
	void Progress(const FWbRect& R, float T, float Alpha = 1.0f, uint64 Key = 0);
	/** The padlock symbol at a centre, on a soft pale disc so it reads over a picture. */
	void Padlock(float Cx, float Cy, float Size, float Alpha = 1.0f);
	/** The teal "new" dot with an ivory ring. */
	void NewDot(float Cx, float Cy, float Radius = 6.0f, float Alpha = 1.0f);
	/** A thin vertical divider (ticket: a column of fine dots). */
	void Divider(float X, float Y, float H);
	// ---- ticket (n5-ticket): the printed marks ----
	/** A dotted leader from X0 to X1 at Y (a timetable's dots between a name and its figures; a divider in a card). */
	void Leader(float X0, float X1, float Y, float Alpha = 1.0f);
	/** A ticket's shape: corners cut in a small concave notch (Notch reference px; 0: square; negative: a straight
	 *  chamfered cut of that size, as a framed box), the fill, a hair-thin
	 *  edge, and Rules printed rules inside (0, 1 or 2: a double rule at the look's inset). One draw call. */
	void Ticket(const FWbRect& R, const FWbCol& FillC, float Notch, const FWbCol& EdgeC, int32 Rules = 0, float Alpha = 1.0f, float Inset = -1.0f, float RuleAlpha = -1.0f, const FWbCol* RuleC = nullptr, float Gap = -1.0f);
	/** The paper's fine grain laid over R (Content/Ui/paper.png, tiled; ui.paper). Alpha multiplies the look's PaperA. */
	void Paper(const FWbRect& R, float Alpha = 1.0f);
	/** The round ink stamp of a finished thing, in the dark ink (the picture mark_stamp), Size reference px across; under
	 *  22 px a plain inked tick. Red is for trouble alone (TroubleMark). */
	void Stamp(float Cx, float Cy, float Size, float Alpha = 1.0f);
	/** A tag in the world (a station's sign, a works' chip, a town's chip, a train's name): a slip of ticket card with a
	 *  hair-thin edge and, when tall enough, one printed rule inside. bDark: a dark card with cream print (a town's name). */
	void Tag(const FWbRect& R, const FWbCol& FillC, const FWbCol& EdgeC, float Alpha = 1.0f, const FWbCol* RuleC = nullptr);
	/** A label that is not a control (a fact, a box of figures): the well's look at rest. */
	void Label(const FWbRect& R, float Alpha = 1.0f);
	/** The mark of a finished thing at a centre, Radius reference px (ticket: the ink stamp on a cream disc; else a teal
	 *  disc with a tick). Every "done" tick goes through this. */
	void DoneMark(float Cx, float Cy, float Radius, float Alpha = 1.0f);
	/** The mark of trouble at a centre (a cream ring, a red disc, a "!"; ticket: oxblood and the condensed face). Every
	 *  "!" goes through this. */
	void TroubleMark(float Cx, float Cy, float Radius, float Alpha = 1.0f);
	/** A small punched eyelet (a luggage label's hole) at a centre. */
	void Eyelet(float Cx, float Cy, float Radius, float Alpha = 1.0f);
	/** Well draws the eyelet at its top (the stock tray's wells set it round their wells). */
	bool bEyelet = false;
	/** The hover name: a small card with a name and its key letter, above (bAbove) or below Anchor, kept on screen
	 *  (ScreenW, ScreenH in reference pixels). Nothing longer than a name and a key. */
	void NameTip(const FWbRect& Anchor, const FString& Name, const FString& Key, bool bAbove, float ScreenW, float ScreenH);
	/** A symbol of the icon set at a heavier weight (the set's strokes are thin): WeightPx device pixels more each side. */
	void IconBold(FName Name, float X, float Y, float Size, const FWbCol& C, float WeightPx = 0.6f);
	/** A picture where the atlas has it, else the symbol of the same meaning, bold in the look's ink. */
	void PictureOr(FName Picture, FName FallbackIcon, const FWbRect& R, bool bDimmed = false, float Alpha = 1.0f);
	/** A count as text: thousands grouped as the language writes them ("1,400" / "1.400"). */
	static FString Num(int64 V);

	// ---- ui-alive: motion (see FWbUiMotion above; the manner is the same everywhere) ----
	/** The springs and one-shots. */
	FWbUiMotion M;
	/** PictureButton leaves out an active button's teal line (the bar draws one line that glides between its tools). */
	bool bNoActiveLine = false;
	/** A card, a tray or a tray icon that arrives and leaves softly: everything drawn until EndArrive belongs to it.
	 *  While it arrives it fades in and moves the last few pixels into place (How); when it is no longer drawn it
	 *  leaves the same way back by itself (the list replays what it last drew, fading, for about 120 ms: the caller
	 *  does nothing). Controls are registered at their final place at once: a click never waits for the motion.
	 *  R: the card's rectangle (the pivot of the motion). Not inside FillHole. Nesting is allowed. */
	void BeginArrive(uint64 Key, const FWbRect& R, EWbArrive How = EWbArrive::Rise);
	void EndArrive();
	/** 0..1: how far a card is in (1: fully there; also 1 with motion off or when never begun). */
	float Arrived(uint64 Key) const;
	/** Where what is leaving is drawn in the order (the HUD calls it once, under the bar; never called: at the end). */
	void Leaving();
	/** Nothing leaves softly this frame: what is gone is gone (a screen change, the clean picture of a note). */
	void NoLeaving() { bNoLeaving = true; }
	/** One card is gone at once, without leaving softly (a name over a tray that has just opened under it). */
	void Drop(uint64 Key) { Groups.Remove(Key); }
	/** A control's motion. FWbHud::Hit calls Touch; the look's calls drawn right after with the same rectangle
	 *  (Well, PictureButton, Tile, RoundButton, RoundPicture) then lift under the pointer and dip when pressed.
	 *  What a caller draws over a control itself (a symbol on a RoundButton, a number in a Well) goes between
	 *  BeginControl(R) and EndControl() with the look's call, so it moves with it. */
	void Touch(uint64 Key, const FWbRect& R, bool bHover, bool bPressed, bool bLocked);
	void BeginControl(const FWbRect& R);
	void EndControl();
	/** The key Touch was last given for R (0: none): a locked control's padlock shakes on M.Fire(ShakeKey(key)). */
	static uint64 ControlKey(FName Id, const FWbRect& R);
	static uint64 ShakeKey(uint64 ControlKey) { return ControlKey ^ 0x5348414B45ull; }
	/** A control dips once when clicked, however short the click: D.M.Kick(ClickKey(key), 100) (FWbHud::Mouse does it). */
	static uint64 ClickKey(uint64 ControlKey) { return ControlKey ^ 0x434C49434Bull; }
	/** A light that runs once across R, left to right (T 0..1): a picture waking, a bar that advanced. */
	void Glint(const FWbRect& R, float T, float Alpha = 0.5f);
	/** A ring of short rays opening round a point and fading (T 0..1): the flourish's sparkle. */
	void Sparkle(float Cx, float Cy, float Radius, float T, const FWbCol& C, int32 Rays = 10);
	/** A soft ring that widens from Radius0 to Radius1 and fades (T 0..1): a button waking, a chip that took goods. */
	void Ripple(float Cx, float Cy, float Radius0, float Radius1, float T, const FWbCol& C);
	/** A small live window on a thing in the world (a second camera, lit as the game, never the interface), fitted
	 *  into R with rounded corners (Radius < 0: the look's well radius). One window is live at a time: the first asked
	 *  for in a frame; it renders only while asked for, at a modest rate. While it is not ready, or with live windows
	 *  off (the setting, the Low preset), Fallback is drawn instead (a picture's name; none: nothing) and false is
	 *  returned. */
	bool LiveView(const FWbRect& R, EWbLive What, uint32 Id, FName Fallback = NAME_None, float Radius = -1.0f);

	void Flush(FSlateWindowElementList& Out, int32& Layer, const FVector2f& WindowOrigin);
	int32 NumCommands() const { return Cmds.Num(); }
	float GetScale() const { return Scale; }
	/** The CSS baseline of text of a size in a line box (Inter: ascent 0.969 em, descent 0.241 em, both rounded). */
	static float Baseline(float Top, float LineH, float Size);

	/** ui-shell: the look of step 2a (the HUD copies FWbUiTheme::Look() here at Init). */
	FWbLook L;

	bool bBlur = true;
	bool bShadows = true;
	/** Draw text with the interface's own quarter-pixel glyph bitmaps (WbUiGlyphs.h); false: Slate's glyphs on whole pixels. */
	bool bOwnGlyphs = true;

private:
	enum class EType : uint8 { Nop, Fill, Stroke, Shadow, Blur, Text, Icon, Image, Lines, ClipPush, ClipPop, XfPush, XfPop, Picture, Glint, Leaving, Ticket, Dots, Paper };
	struct FCmd
	{
		EType Type = EType::Nop;
		FWbRect R;
		FWbCol C, C2, C3;     // ticket: the edge's and the rules' colours
		FVector4f Radii = FVector4f(0, 0, 0, 0);
		float P0 = 0, P1 = 0, P2 = 0;
		int32 Ref = INDEX_NONE;
		FName Name;
		FBox2f UV = FBox2f(FVector2f(0, 0), FVector2f(1, 1));
		TWeakObjectPtr<UTexture> Texture;
		TSharedPtr<FWbTextRun> Run;
	};
	FCmd& Add(EType Type);

	TArray<FCmd> Cmds;
	TArray<TArray<FVector2f>> LineSets;
	int32 Cursor = INDEX_NONE, CursorEnd = INDEX_NONE;
	float Scale = 1.0f;
	FWbUiFonts* Fonts = nullptr;
	FWbUiIcons* Icons = nullptr;
	FWbUiGlyphs* Glyphs = nullptr;
	FSlateBrush BoxBrush, RoundBrush, ImageBrush, GlyphBrush, PaperBrush;
	double Now = 0.0;
	// ui-alive: the control being drawn (Touch), the cards that arrive and leave
	struct FCtlMotion { uint64 Key = 0; FWbRect R; float Hover = 0.0f, Press = 0.0f; bool bLocked = false; bool bOver = false; /* the pointer is on it now */ };
	void WakePicture(FName Pic, FName FallbackIcon, const FWbRect& Pr, const FWbRect& WellR, bool bLocked);
	FCtlMotion Ctl;
	int32 CtlDepth = 0;
	bool bCtlXf = false, bCtlOn = false;     // bCtlOn: drawing the control Touch was given
	bool bNoLeaving = false;
	struct FGroup
	{
		FWbRect R;
		EWbArrive How = EWbArrive::Fade;
		uint64 Parent = 0;              // the card it was begun inside
		float P = 0.0f;                 // 0 gone .. 1 there
		bool bSeen = false;             // begun this frame
		int32 Start = 0, End = 0, XfAt = INDEX_NONE;
		TArray<FCmd> Cmds;              // what it last drew (replayed while it leaves)
		TArray<TArray<FVector2f>> Lines;
	};
	TMap<uint64, FGroup> Groups;
	TArray<uint64> ArriveStack;
	void GroupXf(const FGroup& G, FVector2f& OutOffset, float& OutScale, FVector2f& OutPivot, float& OutAlpha) const;
};

/** ui-alive: BeginArrive now, EndArrive when it goes out of scope (a card drawn by a function with several ways out):
 *  `const FWbArrive Arrive(D, WbKey(TEXT("dock"), int(Panel), Id), R, EWbArrive::FromRight);` */
struct FWbArrive
{
	FWbDraw& Draw;
	FWbArrive(FWbDraw& InDraw, uint64 Key, const FWbRect& R, EWbArrive How = EWbArrive::Rise) : Draw(InDraw) { Draw.BeginArrive(Key, R, How); }
	~FWbArrive() { Draw.EndArrive(); }
	FWbArrive(const FWbArrive&) = delete;
	FWbArrive& operator=(const FWbArrive&) = delete;
};
