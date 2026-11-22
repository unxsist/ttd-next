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
	void Picture(FName Name, const FWbRect& R, const FWbCol& Tint = FWbCol(1, 1, 1, 1), bool bDimmed = false);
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

	void Flush(FSlateWindowElementList& Out, int32& Layer, const FVector2f& WindowOrigin);
	int32 NumCommands() const { return Cmds.Num(); }
	float GetScale() const { return Scale; }
	/** The CSS baseline of text of a size in a line box (Inter: ascent 0.969 em, descent 0.241 em, both rounded). */
	static float Baseline(float Top, float LineH, float Size);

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
