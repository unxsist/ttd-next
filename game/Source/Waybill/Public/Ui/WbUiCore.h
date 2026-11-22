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

/** A text style: face, size in reference pixels, letter spacing in em. */
struct FWbFont
{
	EWbFace Face = EWbFace::Regular;
	float Size = 13.0f;
	float Spacing = 0.0f;
	FWbFont() = default;
	FWbFont(EWbFace InFace, float InSize, float InSpacing = 0.0f) : Face(InFace), Size(InSize), Spacing(InSpacing) {}
	/** Weight 400, 500, 600, 700 of Inter at a size. */
	static FWbFont W(int32 Weight, float Size, float Spacing = 0.0f)
	{
		return FWbFont(Weight >= 700 ? EWbFace::Bold : Weight >= 600 ? EWbFace::SemiBold : Weight >= 500 ? EWbFace::Medium : EWbFace::Regular, Size, Spacing);
	}
	/** Inter Display 500 / 600: the tighter face (hotkey chips, badges, line codes). */
	static FWbFont Tight(float Size = 10.0f, float Spacing = 0.0f, int32 Weight = 600) { return FWbFont(Weight >= 600 ? EWbFace::TightSemiBold : EWbFace::TightMedium, Size, Spacing); }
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
	FWbFont Number(float Size) const { return FWbFont::W(600, Size); }
	FWbFont Name(float Size = 0.0f) const { return FWbFont::W(500, Size > 0.0f ? Size : FsName); }
	FWbFont Title() const { return FWbFont::W(600, FsTitle); }
	FWbFont Key() const { return FWbFont::Tight(FsKey); }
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
	/** A thin progress bar: the trough and the teal part (T 0..1). */
	void Progress(const FWbRect& R, float T, float Alpha = 1.0f);
	/** The padlock symbol at a centre, on a soft pale disc so it reads over a picture. */
	void Padlock(float Cx, float Cy, float Size, float Alpha = 1.0f);
	/** The teal "new" dot with an ivory ring. */
	void NewDot(float Cx, float Cy, float Radius = 6.0f, float Alpha = 1.0f);
	/** A thin vertical divider. */
	void Divider(float X, float Y, float H);
	/** The hover name: a small card with a name and its key letter, above (bAbove) or below Anchor, kept on screen
	 *  (ScreenW, ScreenH in reference pixels). Nothing longer than a name and a key. */
	void NameTip(const FWbRect& Anchor, const FString& Name, const FString& Key, bool bAbove, float ScreenW, float ScreenH);
	/** A symbol of the icon set at a heavier weight (the set's strokes are thin): WeightPx device pixels more each side. */
	void IconBold(FName Name, float X, float Y, float Size, const FWbCol& C, float WeightPx = 0.6f);
	/** A picture where the atlas has it, else the symbol of the same meaning, bold in the look's ink. */
	void PictureOr(FName Picture, FName FallbackIcon, const FWbRect& R, bool bDimmed = false, float Alpha = 1.0f);
	/** A count as text: thousands grouped as the language writes them ("1,400" / "1.400"). */
	static FString Num(int64 V);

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
	enum class EType : uint8 { Nop, Fill, Stroke, Shadow, Blur, Text, Icon, Image, Lines, ClipPush, ClipPop, XfPush, XfPop, Picture };
	struct FCmd
	{
		EType Type = EType::Nop;
		FWbRect R;
		FWbCol C;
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
	FSlateBrush BoxBrush, RoundBrush, ImageBrush, GlyphBrush;
	double Now = 0.0;
};
