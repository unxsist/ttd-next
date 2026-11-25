#include "Ui/WbUiCore.h"
#include "Ui/WbUiLang.h"
#include "Ui/WbUiGlyphs.h"
#include "WbCommon.h"
#include "WbTune.h"

#include "Brushes/SlateColorBrush.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Dom/JsonObject.h"
#include "Engine/Texture2D.h"
#include "Fonts/CompositeFont.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/IConsoleManager.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Modules/ModuleManager.h"
#include "Misc/Compression.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Rendering/DrawElements.h"
#include "Rendering/RenderingCommon.h"
#include "Rendering/SlateRenderer.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Styling/CoreStyle.h"
#include "Textures/SlateShaderResource.h"
#include "TextureResource.h"

#include <cmath>

int32 GWbUiGammaMode = 0;
bool GWbTicket = true;
int32 GWbTicketDbg = 0;

float WbTypeScale() { return GWbTicket ? 1.05f : 1.0f; }

FLinearColor WbToLinear(const FWbCol& C)
{
	if (GWbUiGammaMode == 0)
	{
		FLinearColor L = FLinearColor::FromSRGBColor(FColor(uint8(FMath::Clamp(FMath::RoundToInt(C.R * 255.0f), 0, 255)), uint8(FMath::Clamp(FMath::RoundToInt(C.G * 255.0f), 0, 255)), uint8(FMath::Clamp(FMath::RoundToInt(C.B * 255.0f), 0, 255))));
		L.A = C.A;
		return L;
	}
	return FLinearColor(FMath::Pow(FMath::Max(C.R, 0.0f), 2.2f), FMath::Pow(FMath::Max(C.G, 0.0f), 2.2f), FMath::Pow(FMath::Max(C.B, 0.0f), 2.2f), C.A);
}

// ------------------------------------------------------------------------------------------------ theme

FString FWbUiTheme::Dir()
{
	return FPaths::ProjectContentDir() / TEXT("Ui");
}

static FWbCol WbJsonCol(const TArray<TSharedPtr<FJsonValue>>& A)
{
	return A.Num() >= 4 ? FWbCol(float(A[0]->AsNumber() / 255.0), float(A[1]->AsNumber() / 255.0), float(A[2]->AsNumber() / 255.0), float(A[3]->AsNumber())) : FWbCol();
}

bool FWbUiTheme::Load(FString& OutError)
{
	FString Text;
	const FString Path = Dir() / TEXT("tokens.json");
	if (!FFileHelper::LoadFileToString(Text, *Path))
	{
		OutError = TEXT("cannot read ") + Path;
		return false;
	}
	TSharedPtr<FJsonObject> Root;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
	{
		OutError = TEXT("cannot parse ") + Path;
		return false;
	}
	auto Numbers = [&](const TCHAR* Field, TMap<FName, float>& Out)
	{
		const TSharedPtr<FJsonObject>* O = nullptr;
		if (Root->TryGetObjectField(Field, O))
		{
			for (const auto& KV : (*O)->Values) { Out.Add(FName(*KV.Key), float(KV.Value->AsNumber())); }
		}
	};
	Numbers(TEXT("px"), PxTokens);
	Numbers(TEXT("ms"), MsTokens);
	const TSharedPtr<FJsonObject>* O = nullptr;
	if (Root->TryGetObjectField(TEXT("ease"), O))
	{
		for (const auto& KV : (*O)->Values)
		{
			const TArray<TSharedPtr<FJsonValue>>& A = KV.Value->AsArray();
			if (A.Num() == 4) { EaseTokens.Add(FName(*KV.Key), FVector4f(float(A[0]->AsNumber()), float(A[1]->AsNumber()), float(A[2]->AsNumber()), float(A[3]->AsNumber()))); }
		}
	}
	const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
	if (Root->TryGetArrayField(TEXT("lines"), Arr))
	{
		for (const TSharedPtr<FJsonValue>& V : *Arr) { Lines.Add(WbJsonCol(V->AsArray())); }
	}
	if (Root->TryGetObjectField(TEXT("themes"), O))
	{
		for (const auto& ThemeKV : (*O)->Values)
		{
			FThemeData& Data = Themes.Add(FString(*ThemeKV.Key));
			const TSharedPtr<FJsonObject>& T = ThemeKV.Value->AsObject();
			for (const auto& KV : T->GetObjectField(TEXT("colors"))->Values) { Data.Colors.Add(FName(*KV.Key), WbJsonCol(KV.Value->AsArray())); }
			for (const auto& KV : T->GetObjectField(TEXT("shadows"))->Values)
			{
				TArray<FWbShadowLayer>& Layers = Data.Shadows.Add(FName(*KV.Key));
				for (const TSharedPtr<FJsonValue>& L : KV.Value->AsArray())
				{
					const TArray<TSharedPtr<FJsonValue>>& A = L->AsArray();
					FWbShadowLayer Layer;
					Layer.X = float(A[0]->AsNumber()); Layer.Y = float(A[1]->AsNumber()); Layer.Blur = float(A[2]->AsNumber()); Layer.C = WbJsonCol(A[3]->AsArray());
					Layers.Add(Layer);
				}
			}
		}
	}
	if (Root->TryGetObjectField(TEXT("icons"), O))
	{
		for (const TSharedPtr<FJsonValue>& V : (*O)->GetArrayField(TEXT("names"))) { Icons.Add(V->AsString()); }
		for (const auto& KV : (*O)->GetObjectField(TEXT("alias"))->Values) { Alias.Add(FString(*KV.Key), KV.Value->AsString()); }
	}
	if (Root->TryGetArrayField(TEXT("images"), Arr))
	{
		for (const TSharedPtr<FJsonValue>& V : *Arr)
		{
			const TSharedPtr<FJsonObject>& I = V->AsObject();
			FImageInfo Info;
			Info.Name = I->GetStringField(TEXT("name")); Info.W = I->GetIntegerField(TEXT("w")); Info.H = I->GetIntegerField(TEXT("h"));
			const TArray<TSharedPtr<FJsonValue>>* Hot = nullptr;
			if (I->TryGetArrayField(TEXT("hot"), Hot) && Hot->Num() == 2) { Info.Hot = FIntPoint(int32((*Hot)[0]->AsNumber()), int32((*Hot)[1]->AsNumber())); }
			ImageList.Add(Info);
		}
	}
	if (Root->TryGetObjectField(TEXT("probe"), O))
	{
		for (const TSharedPtr<FJsonValue>& V : (*O)->GetArrayField(TEXT("text"))) { ProbeStrings.Add(V->AsString()); }
		for (const TSharedPtr<FJsonValue>& V : (*O)->GetArrayField(TEXT("styles")))
		{
			const TArray<TSharedPtr<FJsonValue>>& A = V->AsArray();
			FProbeStyle S;
			S.Family = A[0]->AsString(); S.Weight = int32(A[1]->AsNumber()); S.Size = float(A[2]->AsNumber()); S.Spacing = float(A[3]->AsNumber());
			ProbeStyleList.Add(S);
		}
	}
	if (Root->TryGetObjectField(TEXT("look"), O))     // ui-shell: the look of step 2a
	{
		const TSharedPtr<FJsonObject>* Sub = nullptr;
		if ((*O)->TryGetObjectField(TEXT("colors"), Sub)) { for (const auto& KV : (*Sub)->Values) { LookTokens.Colors.Add(FName(*KV.Key), WbJsonCol(KV.Value->AsArray())); } }
		if ((*O)->TryGetObjectField(TEXT("px"), Sub)) { for (const auto& KV : (*Sub)->Values) { LookTokens.Px.Add(FName(*KV.Key), float(KV.Value->AsNumber())); } }
		if ((*O)->TryGetObjectField(TEXT("shadows"), Sub))
		{
			for (const auto& KV : (*Sub)->Values)
			{
				TArray<FWbShadowLayer>& Layers = LookTokens.Shadows.Add(FName(*KV.Key));
				for (const TSharedPtr<FJsonValue>& L : KV.Value->AsArray())
				{
					const TArray<TSharedPtr<FJsonValue>>& A = L->AsArray();
					if (A.Num() < 4) { continue; }
					FWbShadowLayer Layer;
					Layer.X = float(A[0]->AsNumber()); Layer.Y = float(A[1]->AsNumber()); Layer.Blur = float(A[2]->AsNumber()); Layer.C = WbJsonCol(A[3]->AsArray());
					Layers.Add(Layer);
				}
			}
		}
	}
	if (!Themes.Contains(TEXT("dark")) || !Themes.Contains(TEXT("light")) || Lines.Num() != 14)
	{
		OutError = TEXT("tokens.json is incomplete (themes or line colours missing)");
		return false;
	}
	SetTheme(TEXT("dark"));
	return true;
}

FWbCol FWbUiTheme::C(const TCHAR* Name) const
{
	const FThemeData* Data = Themes.Find(ThemeName);
	const FWbCol* Col = Data ? Data->Colors.Find(FName(Name)) : nullptr;
	return Col ? *Col : FWbCol(1.0f, 0.0f, 1.0f, 1.0f);
}

void FWbUiTheme::SetTheme(const FString& Name)
{
	if (!Themes.Contains(Name)) { return; }
	ThemeName = Name;
	FWbPalette& Pal = Palette;
	Pal.Pane = C(TEXT("pane")); Pal.PaneOver = C(TEXT("pane-over")); Pal.PaneFlat = C(TEXT("pane-flat")); Pal.Well = C(TEXT("well")); Pal.Raise = C(TEXT("raise"));
	Pal.Hover = C(TEXT("hover")); Pal.Press = C(TEXT("press")); Pal.Select = C(TEXT("select")); Pal.Line = C(TEXT("line")); Pal.LineStrong = C(TEXT("line-strong"));
	Pal.EdgeHi = C(TEXT("edge-hi")); Pal.EdgeLo = C(TEXT("edge-lo")); Pal.Text = C(TEXT("text")); Pal.Text2 = C(TEXT("text-2")); Pal.Text3 = C(TEXT("text-3"));
	Pal.TextOnAccent = C(TEXT("text-on-accent")); Pal.Accent = C(TEXT("accent")); Pal.AccentHi = C(TEXT("accent-hi")); Pal.AccentText = C(TEXT("accent-text"));
	Pal.Pos = C(TEXT("pos")); Pal.Neg = C(TEXT("neg")); Pal.Warn = C(TEXT("warn")); Pal.Info = C(TEXT("info")); Pal.Scrim = C(TEXT("scrim"));
	Pal.WorldLabel = C(TEXT("world-label")); Pal.OnImage = C(TEXT("on-image")); Pal.OnImageText = C(TEXT("on-image-text"));
	const FThemeData& Data = Themes[ThemeName];
	Pal.Shadow = Data.Shadows.FindRef(FName(TEXT("shadow")));
	Pal.ShadowPop = Data.Shadows.FindRef(FName(TEXT("shadow-pop")));
}

bool FWbUiTheme::DarkInk(int32 Index1) const
{
	const FWbCol C0 = Line(Index1);
	auto Lin = [](float V) { return V <= 0.04045f ? V / 12.92f : FMath::Pow((V + 0.055f) / 1.055f, 2.4f); };
	return 0.2126f * Lin(C0.R) + 0.7152f * Lin(C0.G) + 0.0722f * Lin(C0.B) > 0.36f;
}

float FWbUiTheme::Ease(const TCHAR* Name, float T) const
{
	const FVector4f* B = EaseTokens.Find(FName(Name));
	T = FMath::Clamp(T, 0.0f, 1.0f);
	if (!B) { return T; }
	// Solve x(u) = T on the bezier (0,0) (x1,y1) (x2,y2) (1,1), then return y(u).
	auto Bez = [](float U, float P1, float P2) { const float V = 1.0f - U; return 3.0f * V * V * U * P1 + 3.0f * V * U * U * P2 + U * U * U; };
	float Lo = 0.0f, Hi = 1.0f, U = T;
	for (int32 i = 0; i < 20; ++i)
	{
		U = 0.5f * (Lo + Hi);
		if (Bez(U, B->X, B->Z) < T) { Lo = U; } else { Hi = U; }
	}
	return Bez(U, B->Y, B->W);
}

// ------------------------------------------------------------------------------------------------ fonts

static const TCHAR* GWbFaceNames[int32(EWbFace::Num)] = { TEXT("Regular"), TEXT("Medium"), TEXT("SemiBold"), TEXT("Bold"), TEXT("TightMedium"), TEXT("TightSemiBold") };
static const TCHAR* GWbFaceFiles[int32(EWbFace::Num)] = { TEXT("Inter-Regular.ttf"), TEXT("Inter-Medium.ttf"), TEXT("Inter-SemiBold.ttf"), TEXT("Inter-Bold.ttf"), TEXT("InterDisplay-Medium.ttf"), TEXT("InterDisplay-SemiBold.ttf") };
// ticket: Archivo semi-condensed for the four weights, condensed for the two tight faces (tools/ui/ticket_fonts.py)
static const TCHAR* GWbTicketFiles[int32(EWbFace::Num)] = { TEXT("ArchivoTicket-Regular.ttf"), TEXT("ArchivoTicket-Medium.ttf"), TEXT("ArchivoTicket-SemiBold.ttf"), TEXT("ArchivoTicket-Bold.ttf"), TEXT("ArchivoTicket-CondMedium.ttf"), TEXT("ArchivoTicket-CondSemiBold.ttf") };

const TCHAR* WbFaceFile(EWbFace Face)
{
	const int32 i = FMath::Clamp(int32(Face), 0, int32(EWbFace::Num) - 1);
	return GWbTicket ? GWbTicketFiles[i] : GWbFaceFiles[i];
}

void FWbUiFonts::Init()
{
	SetHinting(Hinting);
}

/** One composite font per hinting mode, made once and never destroyed: Slate's font cache keeps pointers to them. */
static TSharedPtr<FStandaloneCompositeFont> GWbComposites[2][4];     // ticket round 2: [the ticket type?][hinting]

void FWbUiFonts::SetHinting(int32 Mode)
{
	Hinting = FMath::Clamp(Mode, 0, 3);
	TSharedPtr<FStandaloneCompositeFont>& Slot = GWbComposites[GWbTicket ? 1 : 0][Hinting];
	if (!Slot.IsValid())
	{
		const EFontHinting H = Hinting == 0 ? EFontHinting::None : Hinting == 1 ? EFontHinting::AutoLight : Hinting == 2 ? EFontHinting::Auto : EFontHinting::Default;
		TSharedRef<FStandaloneCompositeFont> F = MakeShared<FStandaloneCompositeFont>();
		const FString Dir = FWbUiTheme::Dir() / TEXT("Fonts");
		for (int32 i = 0; i < int32(EWbFace::Num); ++i)
		{
			F->DefaultTypeface.AppendFont(FName(GWbFaceNames[i]), Dir / WbFaceFile(EWbFace(i)), H, EFontLoadingPolicy::LazyLoad);
		}
		Slot = F;
	}
	Composite = Slot;
	Runs.Reset();
}

FSlateFontInfo FWbUiFonts::Info(EWbFace Face, float DevicePx) const
{
	// Slate sizes are points at 96 dpi.
	FSlateFontInfo FontInfo(Composite, DevicePx * 72.0f / float(FontConstants::RenderDPI), FName(GWbFaceNames[int32(Face)]));
	// Slate's shaper switches the OpenType 'kern' feature off unless the face has a legacy kern table or the
	// font info asks for letter spacing. Inter kerns through GPOS only, so ask for the smallest spacing there
	// is: it rounds to zero pixels and leaves kerning on (SlateTextShaper.cpp, PerformHarfBuzzTextShaping).
	FontInfo.LetterSpacing = 1;
	return FontInfo;
}

TSharedPtr<FWbTextRun> FWbUiFonts::Run(const FString& Text, const FWbFont& F, float Scale)
{
	const float DevicePx = F.Size * Scale * WbTypeScale();
	uint32 Key = GetTypeHash(Text);
	Key = HashCombine(Key, uint32(F.Face));
	Key = HashCombine(Key, uint32(FMath::RoundToInt(DevicePx * 64.0f)));
	Key = HashCombine(Key, uint32(FMath::RoundToInt(F.Spacing * 10000.0f)));
	if (TSharedPtr<FWbTextRun>* Found = Runs.Find(Key))
	{
		(*Found)->LastUsed = FPlatformTime::Seconds();
		return *Found;
	}
	TSharedPtr<FWbTextRun> NewRun = MakeShared<FWbTextRun>();
	NewRun->LastUsed = FPlatformTime::Seconds();
	NewRun->Chars = Text.Len();
	const FSlateFontInfo FontInfo = Info(F.Face, DevicePx);
	const TSharedRef<FSlateFontCache> Cache = FSlateApplication::Get().GetRenderer()->GetFontCache();
	const FShapedGlyphSequenceRef Base = Cache->ShapeBidirectionalText(Text, FontInfo, 1.0f, TextBiDi::ETextDirection::LeftToRight, ETextShapingMethod::FullShaping);
	NewRun->Glyphs = Base->GetGlyphsToRender();
	NewRun->Baseline = Base->GetTextBaseline();
	NewRun->MaxHeight = Base->GetMaxTextHeight();
	NewRun->Advance.SetNum(NewRun->Glyphs.Num());
	// Linear advances: the same string shaped many times larger gives each glyph's advance to a fraction
	// of a pixel, kerning included. That is what a browser lays text out with. (Slate keeps advances as
	// whole pixels in 16 bits, hence the cap.)
	const float Big = float(FMath::Clamp(FMath::FloorToInt32(16000.0f / FMath::Max(DevicePx, 1.0f)), 4, 64));
	bool bLinear = false;
	if (bSubpixelLayout)
	{
		const FShapedGlyphSequenceRef Large = Cache->ShapeBidirectionalText(Text, FontInfo, Big, TextBiDi::ETextDirection::LeftToRight, ETextShapingMethod::FullShaping);
		const TArray<FShapedGlyphEntry>& L = Large->GetGlyphsToRender();
		if (L.Num() == NewRun->Glyphs.Num())
		{
			bLinear = true;
			for (int32 i = 0; i < L.Num(); ++i) { NewRun->Advance[i] = float(L[i].XAdvance) / Big; }
		}
	}
	if (!bLinear)
	{
		for (int32 i = 0; i < NewRun->Glyphs.Num(); ++i) { NewRun->Advance[i] = float(NewRun->Glyphs[i].XAdvance); }
	}
	const float Extra = F.Spacing * DevicePx;
	NewRun->Width = 0.0f;
	for (int32 i = 0; i < NewRun->Glyphs.Num(); ++i)
	{
		if (NewRun->Glyphs[i].NumCharactersInGlyph > 0) { NewRun->Advance[i] += Extra * float(NewRun->Glyphs[i].NumCharactersInGlyph); }
		NewRun->Width += NewRun->Advance[i];
	}
	Runs.Add(Key, NewRun);
	return NewRun;
}

float FWbUiFonts::SlateWidth(const FString& Text, const FWbFont& F, float Scale)
{
	const TSharedRef<FSlateFontCache> Cache = FSlateApplication::Get().GetRenderer()->GetFontCache();
	const FShapedGlyphSequenceRef Base = Cache->ShapeBidirectionalText(Text, Info(F.Face, F.Size * Scale * WbTypeScale()), 1.0f, TextBiDi::ETextDirection::LeftToRight, ETextShapingMethod::FullShaping);
	return float(Base->GetMeasuredWidth());
}

TSharedRef<FShapedGlyphSequence> FWbUiFonts::Snapped(FWbTextRun& InRun, float StartFrac)
{
	const int32 Q = FMath::Clamp(FMath::FloorToInt32(StartFrac * 4.0f), 0, 3);
	if (!InRun.Snapped[Q].IsValid())
	{
		// Slate places glyph bitmaps on whole pixels (X = pen + bearing + XOffset, then pen += XAdvance), a
		// browser on quarter pixels. Rounding every glyph to its ideal position makes neighbours wobble by a
		// pixel, which reads as uneven letter gaps at 11 to 13 px. So inside a word every glyph advances by
		// its own advance (kerning included) rounded to whole pixels: the same pair of letters always sits
		// the same way. A space is never narrower than its rounded width, and wider when the words before it
		// ran short, so each word starts on its ideal pixel or a little after it, never before.
		TArray<FShapedGlyphEntry> Glyphs = InRun.Glyphs;
		float Ideal = float(Q) * 0.25f + 0.125f;
		int32 Pen = 0;
		int32 Pos = FMath::FloorToInt32(Ideal + 0.5f);
		for (int32 i = 0; i < Glyphs.Num(); ++i)
		{
			Glyphs[i].XOffset = int16(InRun.Glyphs[i].XOffset + (Pos - Pen));
			Ideal += InRun.Advance[i];
			int32 Next = Pos + FMath::Max(1, FMath::FloorToInt32(InRun.Advance[i] + 0.5f));
			if (!InRun.Glyphs[i].bIsVisible) { Next = FMath::Max(Next, FMath::FloorToInt32(Ideal + 0.5f)); }
			Glyphs[i].XAdvance = int16(Next - Pen);
			Glyphs[i].Kerning = 0;
			Pen = Next;
			Pos = Next;
		}
		InRun.SnappedWidth[Q] = float(Pen);
		InRun.Snapped[Q] = MakeShared<FShapedGlyphSequence>(MoveTemp(Glyphs), InRun.Baseline, InRun.MaxHeight, nullptr, false, FFontOutlineSettings(), FShapedGlyphSequence::FSourceTextRange(0, InRun.Chars));
	}
	return InRun.Snapped[Q].ToSharedRef();
}

void FWbUiFonts::Trim(double Now)
{
	if (Runs.Num() < 6000) { return; }
	for (auto It = Runs.CreateIterator(); It; ++It)
	{
		if (Now - It.Value()->LastUsed > 20.0) { It.RemoveCurrent(); }
	}
}

// ------------------------------------------------------------------------------------------------ icons

bool FWbUiIcons::Load(const FWbUiTheme& Theme, FString& OutError)
{
	TArray<uint8> File;
	const FString Path = FWbUiTheme::Dir() / TEXT("icons.bin");
	if (!FFileHelper::LoadFileToArray(File, *Path) || File.Num() < 16 || FMemory::Memcmp(File.GetData(), "WBIC", 4) != 0)
	{
		OutError = TEXT("cannot read ") + Path;
		return false;
	}
	uint32 Count = 0, CellSize = 0, RawSize = 0;
	FMemory::Memcpy(&Count, File.GetData() + 4, 4);
	FMemory::Memcpy(&CellSize, File.GetData() + 8, 4);
	FMemory::Memcpy(&RawSize, File.GetData() + 12, 4);
	Cell = int32(CellSize);
	Masters.SetNumUninitialized(int32(RawSize));
	if (RawSize != Count * CellSize * CellSize || !FCompression::UncompressMemory(NAME_Zlib, Masters.GetData(), RawSize, File.GetData() + 16, File.Num() - 16))
	{
		OutError = TEXT("icons.bin is damaged");
		return false;
	}
	const TArray<FString>& Names = Theme.IconNames();
	for (int32 i = 0; i < Names.Num() && i < int32(Count); ++i) { Index.Add(FName(*Names[i]), i); }
	for (const auto& KV : Theme.IconAlias())
	{
		if (const int32* I = Index.Find(FName(*KV.Value))) { Index.Add(FName(*KV.Key), *I); }
	}
	// Mirrored copies, "<name>_l": the same master looking left. A train is listed head first, so its engine must look
	// away from the wagons behind it.
	for (const TCHAR* Nm : { TEXT("steam") })
	{
		const int32* I = Index.Find(FName(Nm));
		if (!I) { continue; }
		const int32 N = Cell * Cell, From = *I, To = Masters.Num() / N;
		Masters.AddUninitialized(N);
		const uint8* Src = Masters.GetData() + From * N;
		uint8* Dst = Masters.GetData() + To * N;
		for (int32 y = 0; y < Cell; ++y) { for (int32 x = 0; x < Cell; ++x) { Dst[y * Cell + x] = Src[y * Cell + (Cell - 1 - x)]; } }
		Index.Add(FName(*(FString(Nm) + TEXT("_l"))), To);
	}
	Reset();
	return true;
}

void FWbUiIcons::Reset()
{
	Slots.Reset();
	Pending.Reset();
	AtlasW = 2048; AtlasH = 1024;
	Pixels.SetNumZeroed(AtlasW * AtlasH * 4);
	FMemory::Memzero(Pixels.GetData(), Pixels.Num());
	PenX = 1; PenY = 1; RowH = 0;
	bDirty = true;
}

void FWbUiIcons::Raster(int32 Icon, int32 Px, uint8* Out) const
{
	// Area filter from the 96 px master: every destination pixel is the exact average of the source it covers.
	const uint8* Src = Masters.GetData() + Icon * Cell * Cell;
	const double Step = double(Cell) / double(Px);
	for (int32 y = 0; y < Px; ++y)
	{
		const double Y0 = y * Step, Y1 = (y + 1) * Step;
		for (int32 x = 0; x < Px; ++x)
		{
			const double X0 = x * Step, X1 = (x + 1) * Step;
			double Sum = 0.0;
			for (int32 sy = int32(Y0); sy < Cell && sy < Y1; ++sy)
			{
				const double Wy = FMath::Min(Y1, double(sy + 1)) - FMath::Max(Y0, double(sy));
				for (int32 sx = int32(X0); sx < Cell && sx < X1; ++sx)
				{
					const double Wx = FMath::Min(X1, double(sx + 1)) - FMath::Max(X0, double(sx));
					Sum += Wx * Wy * Src[sy * Cell + sx];
				}
			}
			Out[y * Px + x] = uint8(FMath::Clamp(FMath::RoundToInt(Sum / (Step * Step)), 0, 255));
		}
	}
}

FWbUiIcons::FSlot FWbUiIcons::Get(FName Name, int32 DevicePx)
{
	const int32* I = Index.Find(Name);
	if (!I || DevicePx < 2 || DevicePx > 256) { return FSlot(); }
	const uint64 Key = (uint64(*I) << 16) | uint64(DevicePx);
	if (const FSlot* S = Slots.Find(Key)) { return *S; }
	Pending.AddUnique(Key);
	return FSlot();
}

void FWbUiIcons::Prewarm(float Scale)
{
	static const int32 Sizes[] = { 12, 14, 16, 20, 24 };
	for (int32 S : Sizes)
	{
		const int32 Px = FMath::Max(2, FMath::RoundToInt(S * Scale));
		for (const auto& KV : Index) { Pending.AddUnique((uint64(KV.Value) << 16) | uint64(Px)); }
	}
	Update();
}

void FWbUiIcons::Update()
{
	if (Pending.Num() > 0)
	{
		Pending.Sort([](uint64 A, uint64 B) { return (A & 0xFFFF) != (B & 0xFFFF) ? (A & 0xFFFF) < (B & 0xFFFF) : A < B; });
		TArray<uint8> Tmp;
		for (uint64 Key : Pending)
		{
			if (Slots.Contains(Key)) { continue; }
			const int32 Px = int32(Key & 0xFFFF), Icon = int32(Key >> 16);
			if (PenX + Px + 1 > AtlasW) { PenX = 1; PenY += RowH + 1; RowH = 0; }
			if (PenY + Px + 1 > AtlasH) { UE_LOG(LogWb, Warning, TEXT("LogWb: ui icon atlas is full")); break; }
			Tmp.SetNumUninitialized(Px * Px);
			Raster(Icon, Px, Tmp.GetData());
			for (int32 y = 0; y < Px; ++y)
			{
				uint8* Row = Pixels.GetData() + ((PenY + y) * AtlasW + PenX) * 4;
				for (int32 x = 0; x < Px; ++x) { Row[x * 4 + 0] = 255; Row[x * 4 + 1] = 255; Row[x * 4 + 2] = 255; Row[x * 4 + 3] = Tmp[y * Px + x]; }
			}
			FSlot Slot;
			Slot.Px = Px; Slot.bValid = true;
			Slot.UV = FBox2f(FVector2f(float(PenX) / AtlasW, float(PenY) / AtlasH), FVector2f(float(PenX + Px) / AtlasW, float(PenY + Px) / AtlasH));
			Slots.Add(Key, Slot);
			PenX += Px + 1;
			RowH = FMath::Max(RowH, Px);
			bDirty = true;
		}
		Pending.Reset();
	}
	if (bDirty)
	{
		bDirty = false;
		if (!Atlas.IsValid())
		{
			UTexture2D* T = UTexture2D::CreateTransient(AtlasW, AtlasH, PF_B8G8R8A8, TEXT("WbUiIconAtlas"));
			T->SRGB = true;
			T->Filter = TF_Bilinear;
			T->LODGroup = TEXTUREGROUP_UI;
			T->NeverStream = true;
			Atlas.Reset(T);
		}
		if (UTexture2D* T = Atlas.Get())
		{
			FTexture2DMipMap& Mip = T->GetPlatformData()->Mips[0];
			void* Data = Mip.BulkData.Lock(LOCK_READ_WRITE);
			FMemory::Memcpy(Data, Pixels.GetData(), Pixels.Num());
			Mip.BulkData.Unlock();
			T->UpdateResource();
		}
	}
}

// ------------------------------------------------------------------------------------------------ pictures

bool FWbUiImages::Load(const FWbUiTheme& Theme, FString& OutError)
{
	TArray<uint8> File;
	const FString Path = FWbUiTheme::Dir() / TEXT("images.bin");
	if (!FFileHelper::LoadFileToArray(File, *Path) || File.Num() < 8 || FMemory::Memcmp(File.GetData(), "WBIM", 4) != 0)
	{
		OutError = TEXT("cannot read ") + Path;
		return false;
	}
	uint32 Count = 0;
	FMemory::Memcpy(&Count, File.GetData() + 4, 4);
	int64 At = 8;
	const TArray<FWbUiTheme::FImageInfo>& List = Theme.Images();
	for (uint32 i = 0; i < Count && int32(i) < List.Num() && At + 12 <= File.Num(); ++i)
	{
		uint32 W = 0, H = 0, Z = 0;
		FMemory::Memcpy(&W, File.GetData() + At, 4); FMemory::Memcpy(&H, File.GetData() + At + 4, 4); FMemory::Memcpy(&Z, File.GetData() + At + 8, 4);
		At += 12;
		FEntry& E = Entries.Add(List[i].Name);
		E.W = int32(W); E.H = int32(H);
		E.Bgra.SetNumUninitialized(int32(W * H * 4));
		if (At + Z > File.Num() || !FCompression::UncompressMemory(NAME_Zlib, E.Bgra.GetData(), E.Bgra.Num(), File.GetData() + At, Z))
		{
			OutError = TEXT("images.bin is damaged at ") + List[i].Name;
			return false;
		}
		At += Z;
	}
	return true;
}

UTexture2D* FWbUiImages::Get(const FString& Name)
{
	FEntry* E = Entries.Find(Name);
	if (!E) { return nullptr; }
	if (!E->Texture.IsValid())
	{
		UTexture2D* T = UTexture2D::CreateTransient(E->W, E->H, PF_B8G8R8A8, FName(*(TEXT("WbUiImage_") + Name)), TConstArrayView64<uint8>(E->Bgra.GetData(), E->Bgra.Num()));
		if (T)
		{
			T->SRGB = true;
			T->Filter = TF_Bilinear;
			T->LODGroup = TEXTUREGROUP_UI;
			T->NeverStream = true;
			T->UpdateResource();
			E->Texture.Reset(T);
		}
	}
	return E->Texture.Get();
}

FIntPoint FWbUiImages::Size(const FString& Name) const
{
	const FEntry* E = Entries.Find(Name);
	return E ? FIntPoint(E->W, E->H) : FIntPoint::ZeroValue;
}

const TArray<uint8>* FWbUiImages::Raw(const FString& Name, int32& OutW, int32& OutH) const
{
	const FEntry* E = Entries.Find(Name);
	if (!E) { return nullptr; }
	OutW = E->W; OutH = E->H;
	return &E->Bgra;
}

// ------------------------------------------------------------------------------------------------ art-icons: model pictures
// Owned by art-icons (n2-art-icons). pictures.bin, little endian:
//   "WBPC" u32 version (1) u32 count, then per picture:
//   u16 name length, name (ASCII), u16 W, u16 H, f32 metres (side pictures: vehicle metres across W; else 0),
//   u32 compressed size, zlib(W*H RGBA, sRGB, straight alpha);
//   then u32 alias count and per alias: u16 length, name, u16 length, picture (another name for the same picture).
// Written by tools/pictures/pack.py. The masters are large (256 px square, side pictures 128 px tall); each is
// area-filtered in premultiplied space to the exact device size it is drawn at, with a light sharpen.

// wb.PicturesTest 1: every picture over the frame (bar size, tray size, dimmed, trains from side pictures), drawn by the
// first draw list flushed each frame. A check of the whole path in the game; off by default.
static TAutoConsoleVariable<int32> CVarWbPicturesTest(TEXT("wb.PicturesTest"), 0, TEXT("art-icons: 1 draws every interface picture over the frame (a check)."));

static void WbPicturesTest(FWbDraw& D, float Scale)
{
	static uint64 LastFrame = 0;
	if (CVarWbPicturesTest.GetValueOnGameThread() == 0 || LastFrame == GFrameCounter) { return; }
	LastFrame = GFrameCounter;
	const TArray<FName>& Names = FWbUiPictures::Get().Names();
	const float Bar = 58.0f / 1.25f, Tray = 116.0f / 1.25f, Row = 40.0f / 1.25f;   // device 58, 116, 40 at 1440 lines
	D.Fill(FWbRect(16, 16, 15 * (Bar + 6) + 20, 640), FWbCol::Hex(0xF4EFE4, 0.94f), 6.0f);
	int32 i = 0;
	for (const FName& N : Names)
	{
		if (N.ToString().StartsWith(TEXT("side_"))) { continue; }
		D.Fill(FWbRect(26 + (i % 15) * (Bar + 6), 26 + (i / 15) * (Bar + 6), Bar, Bar), FWbCol::Hex(0xE9E2D3), 5.0f);
		D.Picture(N, FWbRect(26 + (i % 15) * (Bar + 6), 26 + (i / 15) * (Bar + 6), Bar, Bar));
		++i;
	}
	const float Y = 26 + 4 * (Bar + 6) + 8;
	const TCHAR* Big[] = { TEXT("pic_sawmill"), TEXT("pic_camp"), TEXT("pic_veh_tank_engine"), TEXT("pic_brickworks"), TEXT("pic_ironworks") };
	for (int32 k = 0; k < 5; ++k) { D.Picture(Big[k], FWbRect(26 + k * (Tray + 8), Y, Tray, Tray), FWbCol(1, 1, 1, 1), k >= 3); }
	const TCHAR* Train[] = { TEXT("side_veh_tank_engine"), TEXT("side_veh_coach"), TEXT("side_veh_coach"), TEXT("side_veh_log_wagon_loaded"), TEXT("side_veh_open_wagon_loaded"), TEXT("side_veh_covered_van") };
	float X = 26;
	for (const TCHAR* T : Train) { const float W = Row * FWbDraw::PictureAspect(T); D.Picture(T, FWbRect(X, Y + Tray + 12, W, Row)); X += W; }
	X = 26;
	for (const TCHAR* T : Train) { const float W = 2 * Row * FWbDraw::PictureAspect(T); D.Picture(T, FWbRect(X, Y + Tray + Row + 20, W, 2 * Row)); X += W; }
}

FWbUiPictures& FWbUiPictures::Get()
{
	// Never destroyed: its texture must not be released after the object system has shut down.
	static FWbUiPictures* Instance = new FWbUiPictures();
	if (!Instance->bTried) { Instance->Load(); }
	return *Instance;
}

bool FWbUiPictures::Load()
{
	bTried = true;
	TArray<uint8> File;
	const FString Path = FWbUiTheme::Dir() / TEXT("pictures.bin");
	if (!FFileHelper::LoadFileToArray(File, *Path) || File.Num() < 12 || FMemory::Memcmp(File.GetData(), "WBPC", 4) != 0)
	{
		UE_LOG(LogWb, Warning, TEXT("LogWb: ui pictures: cannot read %s"), *Path);
		return false;
	}
	uint32 Version = 0, Count = 0;
	FMemory::Memcpy(&Version, File.GetData() + 4, 4);
	FMemory::Memcpy(&Count, File.GetData() + 8, 4);
	int64 At = 12;
	auto Rd = [&](void* Dst, int64 N) { if (At + N > File.Num()) { return false; } FMemory::Memcpy(Dst, File.GetData() + At, N); At += N; return true; };
	for (uint32 i = 0; i < Count; ++i)
	{
		uint16 Len = 0, W = 0, H = 0; float Metres = 0.0f; uint32 Z = 0;
		if (!Rd(&Len, 2) || At + Len > File.Num()) { break; }
		FString Name = FString::ConstructFromPtrSize(reinterpret_cast<const ANSICHAR*>(File.GetData() + At), Len);
		At += Len;
		if (!Rd(&W, 2) || !Rd(&H, 2) || !Rd(&Metres, 4) || !Rd(&Z, 4) || At + Z > File.Num() || W == 0 || H == 0) { break; }
		FMaster M;
		M.Name = FName(*Name); M.W = W; M.H = H; M.Metres = Metres;
		M.Rgba.SetNumUninitialized(int32(W) * int32(H) * 4);
		if (!FCompression::UncompressMemory(NAME_Zlib, M.Rgba.GetData(), M.Rgba.Num(), File.GetData() + At, Z))
		{
			UE_LOG(LogWb, Warning, TEXT("LogWb: ui pictures: pictures.bin is damaged at %s"), *Name);
			break;
		}
		At += Z;
		for (int32 p = 0; p < M.Rgba.Num(); p += 4)
		{
			const uint32 A = M.Rgba[p + 3];
			for (int32 c = 0; c < 3; ++c) { M.Rgba[p + c] = uint8((uint32(M.Rgba[p + c]) * A + 127) / 255); }
		}
		Index.Add(M.Name, Masters.Num());
		Order.Add(M.Name);
		Masters.Add(MoveTemp(M));
	}
	uint32 NumAlias = 0;
	if (Rd(&NumAlias, 4))
	{
		for (uint32 i = 0; i < NumAlias; ++i)
		{
			FString Pair[2];
			bool bOk = true;
			for (int32 k = 0; k < 2 && bOk; ++k)
			{
				uint16 Len = 0;
				bOk = Rd(&Len, 2) && At + Len <= File.Num();
				if (bOk) { Pair[k] = FString::ConstructFromPtrSize(reinterpret_cast<const ANSICHAR*>(File.GetData() + At), Len); At += Len; }
			}
			if (!bOk) { break; }
			if (const int32* I = Index.Find(FName(*Pair[1]))) { Index.Add(FName(*Pair[0]), *I); }
		}
	}
	bLoaded = Masters.Num() > 0;
	UE_LOG(LogWb, Log, TEXT("LogWb: ui pictures: %d of %u loaded (format %u)"), Masters.Num(), Count, Version);
	Reset();
	return bLoaded;
}

void FWbUiPictures::Reset()
{
	Slots.Reset();
	Pixels.SetNumZeroed(AtlasW * AtlasH * 4);
	PenX = 1; PenY = 1; RowH = 0;
	bDirty = true;
	bFullDirty = true;
}

float FWbUiPictures::Aspect(FName Name) const
{
	const int32* I = Index.Find(Name);
	return I ? float(Masters[*I].W) / float(Masters[*I].H) : 1.0f;
}

float FWbUiPictures::Metres(FName Name) const
{
	const int32* I = Index.Find(Name);
	return I ? Masters[*I].Metres : 0.0f;
}

void FWbUiPictures::Raster(int32 Pic, int32 W, int32 H, int32 Variant, uint8* Out) const
{
	const FMaster& M = Masters[Pic];
	// Area filter in premultiplied space: every destination pixel is the exact average of the master it covers.
	TArray<float> Acc;
	Acc.SetNumZeroed(W * H * 4);
	const double Sx = double(M.W) / W, Sy = double(M.H) / H;
	for (int32 y = 0; y < H; ++y)
	{
		const double Y0 = y * Sy, Y1 = (y + 1) * Sy;
		for (int32 x = 0; x < W; ++x)
		{
			const double X0 = x * Sx, X1 = (x + 1) * Sx;
			double Sum[4] = { 0, 0, 0, 0 };
			for (int32 sy = int32(Y0); sy < M.H && sy < Y1; ++sy)
			{
				const double Wy = FMath::Min(Y1, double(sy + 1)) - FMath::Max(Y0, double(sy));
				const uint8* Row = M.Rgba.GetData() + sy * M.W * 4;
				for (int32 sx = int32(X0); sx < M.W && sx < X1; ++sx)
				{
					const double Wt = Wy * (FMath::Min(X1, double(sx + 1)) - FMath::Max(X0, double(sx)));
					for (int32 c = 0; c < 4; ++c) { Sum[c] += Wt * Row[sx * 4 + c]; }
				}
			}
			for (int32 c = 0; c < 4; ++c) { Acc[(y * W + x) * 4 + c] = float(Sum[c] / (Sx * Sy)); }
		}
	}
	// A light unsharp mask when the master is much larger: small pictures keep a crisp silhouette.
	const float K = (Sx >= 2.0 && Sy >= 2.0) ? 0.35f : 0.0f;
	for (int32 y = 0; y < H; ++y)
	{
		for (int32 x = 0; x < W; ++x)
		{
			float P[4];
			for (int32 c = 0; c < 4; ++c)
			{
				const float V = Acc[(y * W + x) * 4 + c];
				float Blur = 0.0f, Wsum = 0.0f;
				for (int32 dy = -1; dy <= 1; ++dy)
				{
					for (int32 dx = -1; dx <= 1; ++dx)
					{
						const int32 xx = FMath::Clamp(x + dx, 0, W - 1), yy = FMath::Clamp(y + dy, 0, H - 1);
						const float Wt = (dx == 0 ? 2.0f : 1.0f) * (dy == 0 ? 2.0f : 1.0f);
						Blur += Wt * Acc[(yy * W + xx) * 4 + c]; Wsum += Wt;
					}
				}
				P[c] = V + K * (V - Blur / Wsum);
			}
			P[3] = FMath::Clamp(P[3], 0.0f, 255.0f);
			for (int32 c = 0; c < 3; ++c) { P[c] = FMath::Clamp(P[c], 0.0f, P[3]); }
			if (Variant == 1)
			{
				// Locked: grey, light and a little faded, so it reads as "not yet" on the ivory card.
				const float L = 0.2126f * P[0] + 0.7152f * P[1] + 0.0722f * P[2];
				const float G = L * 0.45f + P[3] * 0.50f;
				P[0] = P[1] = P[2] = G;
				for (int32 c = 0; c < 4; ++c) { P[c] *= 0.8f; }
			}
			uint8* D = Out + (y * W + x) * 4;
			const float A = P[3];
			const float Inv = A > 0.5f ? 255.0f / A : 0.0f;
			D[0] = uint8(FMath::Clamp(FMath::RoundToInt(P[2] * Inv), 0, 255));
			D[1] = uint8(FMath::Clamp(FMath::RoundToInt(P[1] * Inv), 0, 255));
			D[2] = uint8(FMath::Clamp(FMath::RoundToInt(P[0] * Inv), 0, 255));
			D[3] = uint8(FMath::Clamp(FMath::RoundToInt(A), 0, 255));
		}
	}
}

FWbUiPictures::FSlot FWbUiPictures::Request(FName Name, int32 W, int32 H, int32 Variant)
{
	const int32* I = Index.Find(Name);
	if (!I || W < 2 || H < 2 || W > 1024 || H > 512) { return FSlot(); }
	const uint64 Key = (uint64(*I) << 32) | (uint64(Variant & 0xF) << 28) | (uint64(W) << 14) | uint64(H);
	if (const FSlot* S = Slots.Find(Key)) { return *S; }
	if (PenX + W + 1 > AtlasW) { PenX = 1; PenY += RowH + 1; RowH = 0; }
	if (PenY + H + 1 > AtlasH)
	{
		// Full (sizes changed many times, e.g. while the interface scale is dragged): start over.
		UE_LOG(LogWb, Log, TEXT("LogWb: ui picture atlas is full; repacking"));
		Reset();
	}
	TArray<uint8> Tmp;
	Tmp.SetNumUninitialized(W * H * 4);
	Raster(*I, W, H, Variant, Tmp.GetData());
	for (int32 y = 0; y < H; ++y) { FMemory::Memcpy(Pixels.GetData() + ((PenY + y) * AtlasW + PenX) * 4, Tmp.GetData() + y * W * 4, W * 4); }
	FSlot Slot;
	Slot.W = W; Slot.H = H; Slot.bValid = true;
	Slot.UV = FBox2f(FVector2f(float(PenX) / AtlasW, float(PenY) / AtlasH), FVector2f(float(PenX + W) / AtlasW, float(PenY + H) / AtlasH));
	Slots.Add(Key, Slot);
	if (!bDirty || bFullDirty) { DirtyX0 = PenX; DirtyY0 = PenY; DirtyX1 = PenX + W; DirtyY1 = PenY + H; }
	else { DirtyX0 = FMath::Min(DirtyX0, PenX); DirtyY0 = FMath::Min(DirtyY0, PenY); DirtyX1 = FMath::Max(DirtyX1, PenX + W); DirtyY1 = FMath::Max(DirtyY1, PenY + H); }
	PenX += W + 1;
	RowH = FMath::Max(RowH, H);
	bDirty = true;
	return Slot;
}

void FWbUiPictures::Prewarm(float Scale, const TArray<float>& Heights)
{
	for (float Hr : Heights)
	{
		const int32 H = FMath::Max(2, FMath::RoundToInt(Hr * Scale));
		for (int32 i = 0; i < Masters.Num(); ++i)
		{
			const int32 W = FMath::Max(2, FMath::RoundToInt(H * float(Masters[i].W) / float(Masters[i].H)));
			Request(Masters[i].Name, W, H, 0);
		}
	}
	Update();
}

void FWbUiPictures::Update()
{
	if (!bDirty || !bLoaded) { return; }
	bDirty = false;
	// step 3: only the region that changed, once the texture stands (the CPU copy stays whole and outlives the copy)
	if (Atlas.IsValid() && !bFullDirty && Atlas->GetResource() && DirtyX1 > DirtyX0 && DirtyY1 > DirtyY0)
	{
		FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(DirtyX0, DirtyY0, DirtyX0, DirtyY0, DirtyX1 - DirtyX0, DirtyY1 - DirtyY0);
		Atlas->UpdateTextureRegions(0, 1, Region, uint32(AtlasW * 4), 4, Pixels.GetData(), [](uint8*, const FUpdateTextureRegion2D* R) { delete R; });
		return;
	}
	bFullDirty = false;
	if (!Atlas.IsValid())
	{
		UTexture2D* T = UTexture2D::CreateTransient(AtlasW, AtlasH, PF_B8G8R8A8, TEXT("WbUiPictureAtlas"));
		T->SRGB = true;
		T->Filter = TF_Bilinear;
		T->LODGroup = TEXTUREGROUP_UI;
		T->NeverStream = true;
		Atlas.Reset(T);
	}
	if (UTexture2D* T = Atlas.Get())
	{
		FTexture2DMipMap& Mip = T->GetPlatformData()->Mips[0];
		void* Data = Mip.BulkData.Lock(LOCK_READ_WRITE);
		FMemory::Memcpy(Data, Pixels.GetData(), Pixels.Num());
		Mip.BulkData.Unlock();
		T->UpdateResource();
	}
}

// ------------------------------------------------------------------------------------------------ draw list

void FWbDraw::Begin(float InScale, FWbUiFonts* InFonts, FWbUiIcons* InIcons, FWbUiGlyphs* InGlyphs)
{
	Scale = InScale;
	Fonts = InFonts;
	Icons = InIcons;
	Glyphs = InGlyphs;
	Cmds.Reset();
	Clips.Reset();
	LineSets.Reset();
	Cursor = CursorEnd = INDEX_NONE;
	Now = FPlatformTime::Seconds();
	// ui-alive
	for (auto& KV : Groups) { KV.Value.bSeen = false; }
	ArriveStack.Reset();
	Ctl = FCtlMotion();
	CtlDepth = 0;
	bCtlXf = bCtlOn = false;
	bNoLeaving = false;
}

FWbDraw::FCmd& FWbDraw::Add(EType Type)
{
	if (Cursor != INDEX_NONE && Cursor < CursorEnd)
	{
		FCmd& C = Cmds[Cursor++];
		C = FCmd();
		C.Type = Type;
		return C;
	}
	FCmd& C = Cmds.AddDefaulted_GetRef();
	C.Type = Type;
	return C;
}

int32 FWbDraw::Hole(int32 Count)
{
	const int32 At = Cmds.Num();
	Cmds.AddDefaulted(Count);
	return At;
}

void FWbDraw::FillHole(int32 Index)
{
	Cursor = Index;
	CursorEnd = Cmds.Num();
	for (int32 i = Index; i < Cmds.Num() && Cmds[i].Type == EType::Nop; ++i) { CursorEnd = i + 1; }
}

void FWbDraw::EndHole()
{
	Cursor = CursorEnd = INDEX_NONE;
}

void FWbDraw::FillR(const FWbRect& R, const FWbCol& C, const FVector4f& Radii)
{
	if (C.A <= 0.0f || R.W <= 0.0f || R.H <= 0.0f) { return; }
	FCmd& Cmd = Add(EType::Fill);
	Cmd.R = R; Cmd.C = C; Cmd.Radii = Radii;
}

void FWbDraw::Stroke(const FWbRect& R, const FWbCol& C, float Radius, float Width, bool bDevicePx)
{
	if (C.A <= 0.0f || R.W <= 0.0f || R.H <= 0.0f) { return; }
	FCmd& Cmd = Add(EType::Stroke);
	Cmd.R = R; Cmd.C = C; Cmd.Radii = FVector4f(Radius, Radius, Radius, Radius); Cmd.P0 = Width; Cmd.P1 = bDevicePx ? 1.0f : 0.0f;
}

void FWbDraw::Shadow(const FWbRect& R, const FWbShadowLayer& Layer, float Radius)
{
	if (!bShadows || Layer.C.A <= 0.0f) { return; }
	if (Radius >= 0.45f * FMath::Min(R.W, R.H) && Layer.Blur > 0.0f)
	{
		// 2a ui-shell: a round shape (a round button, the tray's icons). The box shadow below is a blurred rectangle
		// masked round inside, which leaves square corners round a circle; this is a stack of soft discs instead,
		// each a little larger and fainter, summing to the layer's alpha at the middle.
		const int32 N = FMath::Clamp(FMath::CeilToInt32(Layer.Blur * 0.75f), 3, 8);
		const float A = 1.0f - FMath::Pow(1.0f - FMath::Min(Layer.C.A, 0.95f), 1.0f / float(N));
		for (int32 i = 0; i < N; ++i)
		{
			const float E = FMath::Lerp(-0.35f * Layer.Blur, Layer.Blur, float(i) / float(N - 1));
			const FWbRect Rr(R.X + Layer.X - E, R.Y + Layer.Y - E, R.W + 2.0f * E, R.H + 2.0f * E);
			Fill(Rr, Layer.C.WithA(A), FMath::Max(0.0f, Radius + E));
		}
		return;
	}
	FCmd& Cmd = Add(EType::Shadow);
	Cmd.R = R; Cmd.C = Layer.C; Cmd.P0 = Layer.X; Cmd.P1 = Layer.Y; Cmd.P2 = Layer.Blur;
	Cmd.Radii = FVector4f(Radius, Radius, Radius, Radius);
}

void FWbDraw::Blur(const FWbRect& R, float Radius, float Sigma)
{
	if (!bBlur || Sigma <= 0.0f) { return; }
	FCmd& Cmd = Add(EType::Blur);
	Cmd.R = R; Cmd.Radii = FVector4f(Radius, Radius, Radius, Radius); Cmd.P0 = Sigma;
}

float FWbDraw::TextW(const FString& S0, const FWbFont& F) const
{
	FString Tr;      // night 4: every text the interface draws is looked up in the language's table (WbUiLang.h)
	const FString& S1 = WbTrDraw(S0, Tr) ? Tr : S0;
	const FString& S = F.bCaps ? (Tr = S1.ToUpper()) : S1;     // ticket: capitals after the language's table
	return S.IsEmpty() ? 0.0f : Fonts->Width(S, F, Scale);
}

float FWbDraw::Text(float X, float BaselineY, const FString& S0, const FWbFont& F, const FWbCol& C, float Align)
{
	FString Tr;
	const FString& S1 = WbTrDraw(S0, Tr) ? Tr : S0;
	const FString& S = F.bCaps ? (Tr = S1.ToUpper()) : S1;     // ticket: capitals after the language's table
	if (S.IsEmpty()) { return 0.0f; }
	TSharedPtr<FWbTextRun> Run = Fonts->Run(S, F, Scale);
	if (C.A > 0.0f)
	{
		FCmd& Cmd = Add(EType::Text);
		Cmd.R = FWbRect(X, BaselineY, Run->Width / Scale, F.Size);
		Cmd.C = C;
		Cmd.Run = Run;
		Cmd.P0 = Align;
		Cmd.P1 = float(int32(F.Face));
		Cmd.P2 = F.Size * Scale * WbTypeScale();
	}
	return Run->Width / Scale;
}

float FWbDraw::Baseline(float Top, float LineH, float Size)
{
	// Inter's line metrics: ascent 0.969 em, descent 0.241 em (hhea 1984 / 494 of 2048). ticket: Archivo's, 0.878 and
	// 0.21 of an em drawn WbTypeScale larger (its capitals then sit in the middle of the line box as Inter's did).
	const float Sz = Size * WbTypeScale();
	const float Asc = FMath::RoundToFloat(Sz * (GWbTicket ? 0.878f : 0.969f)), Desc = FMath::RoundToFloat(Sz * (GWbTicket ? 0.21f : 0.241f));
	return Top + FMath::FloorToFloat((LineH - (Asc + Desc)) * 0.5f) + Asc;
}

float FWbDraw::TextBox(float X, float Top, float LineH, const FString& S, const FWbFont& F, const FWbCol& C, float Width, float Align)
{
	return Text(X + (Width > 0.0f ? Width * Align : 0.0f), Baseline(Top, LineH, F.Size), S, F, C, Width > 0.0f ? Align : 0.0f);
}

void FWbDraw::Icon(FName Name, float X, float Y, float Size, const FWbCol& C)
{
	if (C.A <= 0.0f) { return; }
	FCmd& Cmd = Add(EType::Icon);
	Cmd.R = FWbRect(X, Y, Size, Size); Cmd.C = C; Cmd.Name = Name;
}

void FWbDraw::Image(UTexture* Texture, const FWbRect& R, const FWbCol& Tint, const FBox2f& UV, const FVector4f& Radii, bool bOpaque)
{
	if (!Texture || Tint.A <= 0.0f) { return; }
	FCmd& Cmd = Add(EType::Image);
	Cmd.R = R; Cmd.C = Tint; Cmd.UV = UV; Cmd.Texture = Texture; Cmd.Radii = Radii; Cmd.P0 = bOpaque ? 1.0f : 0.0f;
}

void FWbDraw::Picture(FName Name, const FWbRect& R, const FWbCol& Tint, bool bDimmed, bool bMirror)
{
	// art-icons
	if (Tint.A <= 0.0f || R.W <= 0.0f || R.H <= 0.0f || !FWbUiPictures::Get().Has(Name)) { return; }
	const float Asp = FWbUiPictures::Get().Aspect(Name);
	float W = R.W, H = R.W / Asp;
	if (H > R.H) { H = R.H; W = R.H * Asp; }
	FCmd& Cmd = Add(EType::Picture);
	Cmd.R = FWbRect(R.X + 0.5f * (R.W - W), R.Y + 0.5f * (R.H - H), W, H); Cmd.C = Tint; Cmd.Name = Name; Cmd.P0 = bDimmed ? 1.0f : 0.0f; Cmd.P1 = bMirror ? 1.0f : 0.0f;
}

void FWbDraw::Lines(const TArray<FVector2f>& Points, const FWbCol& C, float Width)
{
	if (Points.Num() < 2 || C.A <= 0.0f) { return; }
	FCmd& Cmd = Add(EType::Lines);
	Cmd.C = C; Cmd.P0 = Width; Cmd.Ref = LineSets.Add(Points);
}

void FWbDraw::PushClip(const FWbRect& R) { Add(EType::ClipPush).R = R; Clips.Add(Clips.Num() > 0 ? Clips.Last().Clipped(R) : R); }
void FWbDraw::PopClip() { Add(EType::ClipPop); if (Clips.Num() > 0) { Clips.Pop(); } }

void FWbDraw::PushXf(const FVector2f& Offset, float InScale, const FVector2f& Pivot, float Alpha)
{
	FCmd& Cmd = Add(EType::XfPush);
	Cmd.R = FWbRect(Offset.X, Offset.Y, Pivot.X, Pivot.Y); Cmd.P0 = InScale; Cmd.P1 = Alpha;
}

void FWbDraw::PopXf() { Add(EType::XfPop); }

namespace
{
	struct FWbXf { float K = 1.0f; FVector2f T = FVector2f::ZeroVector; float Alpha = 1.0f; };     // ui-alive: p' = p * K + T

	inline float WbSnap(float V) { return FMath::FloorToFloat(V + 0.5f); }

	/** The Gaussian-blurred edge of a box shadow: the share of the span [A, B] seen at X. */
	inline float WbShadowProfile(float X, float A, float B, float Sigma)
	{
		const float K = 1.0f / (Sigma * 1.41421356f);
		return 0.5f * (std::erf((X - A) * K) - std::erf((X - B) * K));
	}

	void WbShadowAxis(float S0, float S1, float P0, float P1, float Sigma, TArray<float>& Out, float Round = 0.0f)
	{
		// Night 5: a rounded box keeps no shadow only inside its rounded shape; its corner squares get fine cells
		// so the arc can be cut out (before, the square corners stayed shadow-free and showed as a pale box).
		if (Round > 1.0f)
		{
			const int32 Fine = FMath::Clamp(FMath::CeilToInt32(Round / 1.5f), 4, 24);
			for (int32 i = 1; i < Fine; ++i)
			{
				const float T = float(i) / Fine;
				Out.Add(P0 + Round * T); Out.Add(P1 - Round * T);
			}
			Out.Add(P0 + Round); Out.Add(P1 - Round);
		}
		const float Ext = 3.0f * Sigma;
		const int32 Steps = 12;
		const float Mid = 0.5f * (S0 + S1);
		for (int32 i = 0; i <= Steps; ++i)
		{
			const float T = float(i) / Steps;
			Out.Add(FMath::Lerp(S0 - Ext, FMath::Min(S0 + Ext, Mid), T));
			Out.Add(FMath::Lerp(FMath::Max(S1 - Ext, Mid), S1 + Ext, T));
		}
		Out.Add(P0); Out.Add(P1);
		Out.Sort();
		for (int32 i = Out.Num() - 1; i > 0; --i)
		{
			if (Out[i] - Out[i - 1] < 0.01f) { Out.RemoveAt(i); }
		}
	}
}

/** ticket: the paper's grain (Content/Ui/paper.png, made by tools/ui/ticket_paper.py from GPT image's tile), loaded on first
 *  use and kept for the whole run (rooted: the interface's draw lists are plain classes). Null when the file is missing. */
static UTexture2D* WbPaperTexture()
{
	static UTexture2D* Tex = nullptr;
	static bool bTried = false;
	if (bTried) { return Tex; }
	bTried = true;
	TArray<uint8> File;
	if (!FFileHelper::LoadFileToArray(File, *(FWbUiTheme::Dir() / TEXT("paper.png")))) { UE_LOG(LogWb, Warning, TEXT("LogWb: ticket: no paper.png")); return nullptr; }
	IImageWrapperModule& Module = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
	TSharedPtr<IImageWrapper> W = Module.CreateImageWrapper(EImageFormat::PNG);
	TArray<uint8> Raw;
	if (!W.IsValid() || !W->SetCompressed(File.GetData(), File.Num()) || !W->GetRaw(ERGBFormat::BGRA, 8, Raw)) { return nullptr; }
	Tex = UTexture2D::CreateTransient(int32(W->GetWidth()), int32(W->GetHeight()), PF_B8G8R8A8, TEXT("WbUiPaper"), TConstArrayView64<uint8>(Raw.GetData(), Raw.Num()));
	if (Tex)
	{
		Tex->SRGB = true;
		Tex->Filter = TF_Bilinear;
		Tex->AddressX = TA_Wrap;
		Tex->AddressY = TA_Wrap;
		Tex->LODGroup = TEXTUREGROUP_UI;
		Tex->NeverStream = true;
		Tex->UpdateResource();
		Tex->AddToRoot();
	}
	return Tex;
}

void FWbDraw::Flush(FSlateWindowElementList& Out, int32& Layer, const FVector2f& Origin)
{
	BoxBrush = FSlateColorBrush(FLinearColor::White);
	RoundBrush = FSlateRoundedBoxBrush(FLinearColor::White, 4.0f);
	FSlateResourceHandle White;
	FVector2f WhiteUV(0.5f, 0.5f);
	if (const FSlateBrush* WhiteBrush = FCoreStyle::Get().GetBrush("GenericWhiteBox"))
	{
		White = FSlateApplication::Get().GetRenderer()->GetResourceHandle(*WhiteBrush);
		if (const FSlateShaderResourceProxy* Proxy = White.GetResourceProxy())
		{
			WhiteUV = FVector2f(Proxy->StartUV) + FVector2f(Proxy->SizeUV) * 0.5f;
		}
	}
	// ui-alive: the motion transform is a uniform scale K and a move T in device pixels (p' = p * K + T), composed
	// down the stack. While K is 1 everything snaps to device pixels as before (crisp, moving in whole pixels); while
	// a thing is scaled (a press, a card arriving) it is drawn unsnapped, so it moves evenly, and is crisp again the
	// moment it rests.
	TArray<FWbXf, TInlineAllocator<8>> Stack;
	FWbXf Xf;
	const float S = Scale;
	auto Dev = [&](float X, float Y) { return FVector2f(X * S, Y * S) * Xf.K + Xf.T; };
	auto Sn = [&](float V) { return Xf.K != 1.0f ? V : WbSnap(V); };
	auto Fx = [&]() { return Xf.K != 1.0f ? ESlateDrawEffect::NoPixelSnapping : ESlateDrawEffect::None; };
	auto Geo = [&](float X0, float Y0, float X1, float Y1) { return FPaintGeometry(FVector2f(X0, Y0) + Origin, FVector2f(X1 - X0, Y1 - Y0), 1.0f); };
	auto PushXfDev = [&](const FVector2f& OffRef, float K, const FVector2f& PivRef, float Alpha)
	{
		Stack.Add(Xf);
		FVector2f O(OffRef.X * S, OffRef.Y * S);
		if (K == 1.0f) { O = FVector2f(WbSnap(O.X), WbSnap(O.Y)); }
		const FVector2f C(PivRef.X * S, PivRef.Y * S);
		FWbXf N;
		N.K = Xf.K * K;
		N.T = (C * (1.0f - K) + O) * Xf.K + Xf.T;
		N.Alpha = Xf.Alpha * Alpha;
		Xf = N;
	};
	auto SetRound = [&](FSlateBrush& B, const FVector4f& Radii, const FWbCol* Outline, float Width)
	{
		const float Rk = S * Xf.K;
		B.DrawAs = ESlateBrushDrawType::RoundedBox;
		B.OutlineSettings.CornerRadii = FVector4(Radii.X * Rk, Radii.Y * Rk, Radii.Z * Rk, Radii.W * Rk);
		B.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
		B.OutlineSettings.bUseBrushTransparency = false;
		B.OutlineSettings.Width = Width;
		B.OutlineSettings.Color = Outline ? FSlateColor(WbToLinear(Outline->MulA(Xf.Alpha))) : FSlateColor(FLinearColor::Transparent);
	};
	bool bPictures = false;   // art-icons: upload newly rasterised pictures after the list
	WbPicturesTest(*this, S);  // art-icons: wb.PicturesTest

	// ui-alive: the cards that arrive and leave. One begun this frame keeps a copy of what it drew; one no longer
	// begun leaves: its copy is replayed, fading the way it came, until it is gone.
	for (auto It = Groups.CreateIterator(); It; ++It)
	{
		FGroup& G = It.Value();
		if (G.bSeen)
		{
			G.Cmds.Reset();
			G.Lines.Reset();
			if (G.Start >= 0 && G.End > G.Start && G.End <= Cmds.Num())
			{
				G.Cmds.Append(Cmds.GetData() + G.Start, G.End - G.Start);
				for (FCmd& C : G.Cmds) { if (C.Type == EType::Lines && LineSets.IsValidIndex(C.Ref)) { C.Ref = G.Lines.Add(LineSets[C.Ref]); } }
			}
		}
		else
		{
			G.P -= G.P * (1.0f - FMath::Pow(2.0f, -M.Dt * 1000.0f / 26.0f));
			if (!M.bOn || bNoLeaving || G.P < 0.04f || G.Cmds.Num() == 0) { It.RemoveCurrent(); }
		}
	}

	auto Exec = [&](FCmd& Cmd, const TArray<TArray<FVector2f>>& Sets)
	{
		switch (Cmd.Type)
		{
		case EType::Nop:
		case EType::Leaving:
			break;
		case EType::XfPush:
			PushXfDev(FVector2f(Cmd.R.X, Cmd.R.Y), Cmd.P0, FVector2f(Cmd.R.W, Cmd.R.H), Cmd.P1);
			break;
		case EType::XfPop:
			if (Stack.Num() > 0) { Xf = Stack.Pop(); }
			break;
		case EType::ClipPush:
		{
			const FVector2f A = Dev(Cmd.R.X, Cmd.R.Y), B = Dev(Cmd.R.R(), Cmd.R.B());
			// Never hand the renderer an empty or inverted scissor rectangle.
			const float X0 = FMath::Max(0.0f, WbSnap(A.X)), Y0 = FMath::Max(0.0f, WbSnap(A.Y));
			const float X1 = FMath::Max(X0 + 1.0f, WbSnap(B.X)), Y1 = FMath::Max(Y0 + 1.0f, WbSnap(B.Y));
			Out.PushClip(FSlateClippingZone(FSlateRect(X0 + Origin.X, Y0 + Origin.Y, X1 + Origin.X, Y1 + Origin.Y)));
			break;
		}
		case EType::ClipPop:
			Out.PopClip();
			break;
		case EType::Fill:
		{
			const FVector2f A = Dev(Cmd.R.X, Cmd.R.Y), B = Dev(Cmd.R.R(), Cmd.R.B());
			float X0 = Sn(A.X), Y0 = Sn(A.Y), X1 = Sn(B.X), Y1 = Sn(B.Y);
			// Something a pixel thin in the design never disappears at a small scale.
			if (X1 <= X0) { X1 = X0 + 1.0f; }
			if (Y1 <= Y0) { Y1 = Y0 + 1.0f; }
			const FLinearColor Tint = WbToLinear(Cmd.C.MulA(Xf.Alpha));
			const bool bRound = Cmd.Radii.X > 0.0f || Cmd.Radii.Y > 0.0f || Cmd.Radii.Z > 0.0f || Cmd.Radii.W > 0.0f;
			if (bRound)
			{
				SetRound(RoundBrush, Cmd.Radii, nullptr, 0.0f);
				FSlateDrawElement::MakeBox(Out, ++Layer, Geo(X0, Y0, X1, Y1), &RoundBrush, Fx(), Tint);
			}
			else
			{
				FSlateDrawElement::MakeBox(Out, ++Layer, Geo(X0, Y0, X1, Y1), &BoxBrush, Fx(), Tint);
			}
			break;
		}
		case EType::Stroke:
		{
			const FVector2f A = Dev(Cmd.R.X, Cmd.R.Y), B = Dev(Cmd.R.R(), Cmd.R.B());
			const float X0 = Sn(A.X), Y0 = Sn(A.Y), X1 = Sn(B.X), Y1 = Sn(B.Y);
			const float Width = Cmd.P1 > 0.5f ? FMath::Max(1.0f, FMath::RoundToFloat(Cmd.P0)) : FMath::Max(1.0f, FMath::RoundToFloat(Cmd.P0 * S));
			SetRound(RoundBrush, Cmd.Radii, &Cmd.C, Width);
			FSlateDrawElement::MakeBox(Out, ++Layer, Geo(X0, Y0, X1, Y1), &RoundBrush, Fx(), FLinearColor(0.0f, 0.0f, 0.0f, 0.0f));
			break;
		}
		case EType::Shadow:
		{
			const FVector2f A = Dev(Cmd.R.X, Cmd.R.Y), B = Dev(Cmd.R.R(), Cmd.R.B());
			const float X0 = Sn(A.X), Y0 = Sn(A.Y), X1 = Sn(B.X), Y1 = Sn(B.Y);
			const float Sigma = FMath::Max(0.5f, Cmd.P2 * S * Xf.K * 0.5f);
			const float OffX = Cmd.P0 * S * Xf.K, OffY = Cmd.P1 * S * Xf.K;
			const float Round = FMath::Min(Cmd.Radii.X * S * Xf.K, 0.5f * FMath::Min(X1 - X0, Y1 - Y0));
			TArray<float> Xs, Ys;
			WbShadowAxis(X0 + OffX, X1 + OffX, X0, X1, Sigma, Xs, Round);
			WbShadowAxis(Y0 + OffY, Y1 + OffY, Y0, Y1, Sigma, Ys, Round);
			TArray<float> Fxs, Fys;
			for (float X : Xs) { Fxs.Add(WbShadowProfile(X, X0 + OffX, X1 + OffX, Sigma)); }
			for (float Y : Ys) { Fys.Add(WbShadowProfile(Y, Y0 + OffY, Y1 + OffY, Sigma)); }
			// How much shadow shows at a point: none inside the box's rounded shape (a pane is see-through), all outside.
			const float Cx = 0.5f * (X0 + X1), Cy = 0.5f * (Y0 + Y1), Hx = 0.5f * (X1 - X0) - Round, Hy = 0.5f * (Y1 - Y0) - Round;
			auto Outside = [&](float X, float Y)
			{
				if (Round <= 1.0f) { return 1.0f; }
				const float Qx = FMath::Abs(X - Cx) - Hx, Qy = FMath::Abs(Y - Cy) - Hy;
				const float Dist = FMath::Sqrt(FMath::Square(FMath::Max(Qx, 0.0f)) + FMath::Square(FMath::Max(Qy, 0.0f))) + FMath::Min(FMath::Max(Qx, Qy), 0.0f) - Round;
				return FMath::Clamp(Dist + 1.0f, 0.0f, 1.0f);
			};
			auto InCorner = [&](float X, float Y) { return Round > 1.0f && FMath::Abs(X - Cx) > Hx && FMath::Abs(Y - Cy) > Hy; };
			TArray<FSlateVertex> Verts;
			TArray<SlateIndex> Indices;
			TArray<float> Mask;
			Verts.Reserve(Xs.Num() * Ys.Num());
			Mask.Reserve(Xs.Num() * Ys.Num());
			const float Alpha = Cmd.C.A * Xf.Alpha;
			const FSlateRenderTransform Identity;
			for (int32 j = 0; j < Ys.Num(); ++j)
			{
				for (int32 i = 0; i < Xs.Num(); ++i)
				{
					const float Mk = Outside(Xs[i], Ys[j]);
					Mask.Add(Mk);
					const FColor Col(uint8(FMath::RoundToInt(Cmd.C.R * 255.0f)), uint8(FMath::RoundToInt(Cmd.C.G * 255.0f)), uint8(FMath::RoundToInt(Cmd.C.B * 255.0f)), uint8(FMath::Clamp(FMath::RoundToInt(Fxs[i] * Fys[j] * Mk * Alpha * 255.0f), 0, 255)));
					Verts.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Identity, FVector2f(Xs[i], Ys[j]) + Origin, WhiteUV, Col));
				}
			}
			const int32 Nx = Xs.Num();
			for (int32 j = 0; j + 1 < Ys.Num(); ++j)
			{
				for (int32 i = 0; i + 1 < Nx; ++i)
				{
					const float Mx = 0.5f * (Xs[i] + Xs[i + 1]), My = 0.5f * (Ys[j] + Ys[j + 1]);
					const SlateIndex V0 = SlateIndex(j * Nx + i), V1 = V0 + 1, V2 = SlateIndex((j + 1) * Nx + i), V3 = V2 + 1;
					if (Mx > X0 && Mx < X1 && My > Y0 && My < Y1)
					{
						// A shadow is never drawn under its own box; in a rounded corner only outside the arc.
						if (!InCorner(Mx, My)) { continue; }
						if (Mask[V0] + Mask[V1] + Mask[V2] + Mask[V3] <= 0.0f) { continue; }
					}
					Indices.Add(V0); Indices.Add(V1); Indices.Add(V3);
					Indices.Add(V0); Indices.Add(V3); Indices.Add(V2);
				}
			}
			if (Indices.Num() > 0 && White.IsValid())
			{
				FSlateDrawElement::MakeCustomVerts(Out, ++Layer, White, Verts, Indices, nullptr, 0, 0);
			}
			break;
		}
		case EType::Ticket:
		{
			// ticket: a card or a label cut from ticket card. One set of vertices: the fill (a fan over the outline with
			// its four concave corner cuts), the hair-thin edge and the printed rules inside it. Straight lines lie on
			// whole device pixels (crisp); the small arcs of the cuts are drawn with a soft one-pixel edge.
			if (!White.IsValid()) { break; }
			const FVector2f A = Dev(Cmd.R.X, Cmd.R.Y), B = Dev(Cmd.R.R(), Cmd.R.B());
			const float X0 = Sn(A.X), Y0 = Sn(A.Y), X1 = Sn(B.X), Y1 = Sn(B.Y);
			if (X1 - X0 < 3.0f || Y1 - Y0 < 3.0f) { break; }
			const float K = S * Xf.K;
			const float N = FMath::Clamp(Cmd.Radii.X * K, 0.0f, 0.3f * FMath::Min(X1 - X0, Y1 - Y0));
			const bool bChamfer = Cmd.Radii.Y > 0.5f;     // ticket round 2: a straight cut (a framed box) instead of the concave notch
			const FSlateRenderTransform Identity;
			TArray<FSlateVertex> V;
			TArray<SlateIndex> I;
			V.Reserve(256); I.Reserve(512);
			auto Col = [&](const FWbCol& C, float Mul = 1.0f)
			{
				return FColor(uint8(FMath::Clamp(FMath::RoundToInt(C.R * 255.0f), 0, 255)), uint8(FMath::Clamp(FMath::RoundToInt(C.G * 255.0f), 0, 255)), uint8(FMath::Clamp(FMath::RoundToInt(C.B * 255.0f), 0, 255)),
					uint8(FMath::Clamp(FMath::RoundToInt(C.A * Mul * Xf.Alpha * 255.0f), 0, 255)));
			};
			auto Vt = [&](float X, float Y, const FColor& C) { V.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Identity, FVector2f(X, Y) + Origin, WhiteUV, C)); return SlateIndex(V.Num() - 1); };
			auto Quad = [&](SlateIndex Q0, SlateIndex Q1, SlateIndex Q2, SlateIndex Q3) { I.Add(Q0); I.Add(Q1); I.Add(Q2); I.Add(Q0); I.Add(Q2); I.Add(Q3); };
			auto Rect = [&](float Ax, float Ay, float Bx, float By, const FColor& C) { if (Bx - Ax < 0.01f || By - Ay < 0.01f) { return; } Quad(Vt(Ax, Ay, C), Vt(Bx, Ay, C), Vt(Bx, By, C), Vt(Ax, By, C)); };
			// the corners in the outline's order (clockwise on the screen): centre and the signs towards the inside
			const float Cx[4] = { X0, X1, X1, X0 }, Cy[4] = { Y0, Y0, Y1, Y1 }, Sx[4] = { 1, -1, -1, 1 }, Sy[4] = { 1, 1, -1, -1 };
			const int32 Seg = FMath::Clamp(FMath::CeilToInt32(N * 0.9f), 2, 10);
			// an arc of a corner at inset D (from the outer edge to the line's middle): from where it leaves one side to
			// where it meets the next, in the outline's order
			auto Arc = [&](int32 c, float D, TArray<FVector2f>& Out)
			{
				if (N <= 0.0f) { Out.Add(FVector2f(Cx[c] + Sx[c] * D, Cy[c] + Sy[c] * D)); return; }
				if (bChamfer)
				{
					// the cut x + y = N moved in by D: it meets the inset sides at A along each
					const float A = FMath::Max(D, N + D * (1.41421356f - 1.0f));
					const FVector2f Top(Cx[c] + Sx[c] * A, Cy[c] + Sy[c] * D), Side(Cx[c] + Sx[c] * D, Cy[c] + Sy[c] * A);
					if (c == 0 || c == 2) { Out.Add(Side); Out.Add(Top); } else { Out.Add(Top); Out.Add(Side); }
					return;
				}
				const float Rr = N + D;
				const float T0 = FMath::Asin(FMath::Clamp(D / Rr, 0.0f, 1.0f)), T1 = FMath::Acos(FMath::Clamp(D / Rr, 0.0f, 1.0f));
				const bool bDown = (c == 0 || c == 2);       // top left and bottom right run from the side edge to the top/bottom edge
				for (int32 k = 0; k <= Seg; ++k)
				{
					const float U = float(k) / Seg;
					const float T = bDown ? FMath::Lerp(T1, T0, U) : FMath::Lerp(T0, T1, U);
					Out.Add(FVector2f(Cx[c] + Sx[c] * Rr * FMath::Cos(T), Cy[c] + Sy[c] * Rr * FMath::Sin(T)));
				}
			};
			// the fill
			{
				TArray<FVector2f> P;
				for (int32 c = 0; c < 4; ++c) { Arc(c, 0.0f, P); }
				const FColor Fc = Col(Cmd.C);
				const SlateIndex Mid = Vt(0.5f * (X0 + X1), 0.5f * (Y0 + Y1), Fc);
				const SlateIndex First = SlateIndex(V.Num());
				for (const FVector2f& Q : P) { Vt(Q.X, Q.Y, Fc); }
				for (int32 k = 0; k < P.Num(); ++k) { I.Add(Mid); I.Add(First + SlateIndex(k)); I.Add(First + SlateIndex((k + 1) % P.Num())); }
			}
			// a line along the outline at inset D (to its middle), one device pixel wide
			auto Line = [&](float D, const FWbCol& C)
			{
				if (C.A <= 0.0f) { return; }
				const FColor Lc = Col(C), Lz = Col(C, 0.0f);
				TArray<FVector2f> Ends[4];
				for (int32 c = 0; c < 4; ++c) { Arc(c, D, Ends[c]); }
				// the straight sides between the corners' arcs, on whole pixels
				const float H = 0.5f;
				if (N <= 0.0f)
				{
					Rect(X0 + D - H, Y0 + D - H, X1 - D + H, Y0 + D + H, Lc);
					Rect(X0 + D - H, Y1 - D - H, X1 - D + H, Y1 - D + H, Lc);
					Rect(X0 + D - H, Y0 + D + H, X0 + D + H, Y1 - D - H, Lc);
					Rect(X1 - D - H, Y0 + D + H, X1 - D + H, Y1 - D - H, Lc);
					return;
				}
				Rect(Ends[0].Last().X, Y0 + D - H, Ends[1][0].X, Y0 + D + H, Lc);           // top
				Rect(X1 - D - H, Ends[1].Last().Y, X1 - D + H, Ends[2][0].Y, Lc);           // right
				Rect(Ends[3][0].X, Y1 - D - H, Ends[2].Last().X, Y1 - D + H, Lc);           // bottom
				Rect(X0 + D - H, Ends[0][0].Y, X0 + D + H, Ends[3].Last().Y, Lc);           // left
				// the arcs: a strip one pixel either side of the line, full in the middle, fading to nothing
				for (int32 c = 0; c < 4; ++c)
				{
					const TArray<FVector2f>& P = Ends[c];
					const FVector2f O(Cx[c], Cy[c]);
					SlateIndex Prev[3] = { 0, 0, 0 };
					for (int32 k = 0; k < P.Num(); ++k)
					{
						const FVector2f Dir = bChamfer ? FVector2f(Sx[c], Sy[c]) * 0.70710678f : (P[k] - O).GetSafeNormal();
						const SlateIndex In = Vt(P[k].X - Dir.X, P[k].Y - Dir.Y, Lz), At = Vt(P[k].X, P[k].Y, Lc), Ou = Vt(P[k].X + Dir.X, P[k].Y + Dir.Y, Lz);
						if (k > 0) { Quad(Prev[0], Prev[1], At, In); Quad(Prev[1], Prev[2], Ou, At); }
						Prev[0] = In; Prev[1] = At; Prev[2] = Ou;
					}
				}
			};
			Line(0.5f, Cmd.C2);
			const int32 Rules = int32(Cmd.P0 + 0.5f);
			if (Rules > 0)
			{
				const float In0 = FMath::Max(1.0f, FMath::RoundToFloat(Cmd.P1 * K)) + 0.5f;
				Line(In0, Cmd.C3);
				if (Rules > 1) { Line(In0 + FMath::Max(2.0f, FMath::RoundToFloat(Cmd.P2 * K)), Cmd.C3); }
			}
			FSlateDrawElement::MakeCustomVerts(Out, ++Layer, White, V, I, nullptr, 0, 0);
			break;
		}
		case EType::Dots:
		{
			// ticket: a dotted leader (R.H 0) or a dotted column (R.W 0): one-pixel dots on whole pixels, every P0 device px
			if (!White.IsValid()) { break; }
			const FVector2f A = Dev(Cmd.R.X, Cmd.R.Y), B = Dev(Cmd.R.R(), Cmd.R.B());
			const bool bRow = Cmd.R.H <= 0.0f;
			const float Pitch = FMath::Max(2.0f, Cmd.P0);
			const float Dot = FMath::Max(1.0f, FMath::RoundToFloat(Cmd.P1));
			const float From = WbSnap(bRow ? A.X : A.Y), To = bRow ? B.X : B.Y, Fixed = FMath::FloorToFloat(bRow ? A.Y : A.X);
			const FColor Dc(uint8(FMath::RoundToInt(Cmd.C.R * 255.0f)), uint8(FMath::RoundToInt(Cmd.C.G * 255.0f)), uint8(FMath::RoundToInt(Cmd.C.B * 255.0f)), uint8(FMath::Clamp(FMath::RoundToInt(Cmd.C.A * Xf.Alpha * 255.0f), 0, 255)));
			const FSlateRenderTransform Identity;
			TArray<FSlateVertex> V;
			TArray<SlateIndex> I;
			for (float P = From; P + Dot <= To + 0.01f && V.Num() < 4000; P += Pitch)
			{
				const float Ax = bRow ? P : Fixed, Ay = bRow ? Fixed : P;
				const SlateIndex Q0 = SlateIndex(V.Num());
				V.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Identity, FVector2f(Ax, Ay) + Origin, WhiteUV, Dc));
				V.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Identity, FVector2f(Ax + Dot, Ay) + Origin, WhiteUV, Dc));
				V.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Identity, FVector2f(Ax + Dot, Ay + Dot) + Origin, WhiteUV, Dc));
				V.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Identity, FVector2f(Ax, Ay + Dot) + Origin, WhiteUV, Dc));
				I.Add(Q0); I.Add(Q0 + 1); I.Add(Q0 + 2); I.Add(Q0); I.Add(Q0 + 2); I.Add(Q0 + 3);
			}
			if (I.Num() > 0) { FSlateDrawElement::MakeCustomVerts(Out, ++Layer, White, V, I, nullptr, 0, 0); }
			break;
		}
		case EType::Paper:
		{
			// ticket: the paper's grain, tiled at one texel a device pixel from the rectangle's corner
			UTexture2D* Tex = WbPaperTexture();
			if (!Tex) { break; }
			const FVector2f A = Dev(Cmd.R.X, Cmd.R.Y), B = Dev(Cmd.R.R(), Cmd.R.B());
			const float X0 = Sn(A.X), Y0 = Sn(A.Y), X1 = Sn(B.X), Y1 = Sn(B.Y);
			if (X1 - X0 < 1.0f || Y1 - Y0 < 1.0f) { break; }
			PaperBrush.DrawAs = ESlateBrushDrawType::Image;
			PaperBrush.Tiling = ESlateBrushTileType::Both;
			PaperBrush.SetResourceObject(Tex);
			PaperBrush.ImageSize = FVector2f(float(Tex->GetSizeX()) * Xf.K, float(Tex->GetSizeY()) * Xf.K);
			FSlateDrawElement::MakeBox(Out, ++Layer, Geo(X0, Y0, X1, Y1), &PaperBrush, Fx(), FLinearColor(1.0f, 1.0f, 1.0f, Cmd.C.A * Xf.Alpha));
			break;
		}
		case EType::Glint:
		{
			// ui-alive: a soft band of light crossing the rectangle once, leaning a little, cut to the rectangle
			const FVector2f A = Dev(Cmd.R.X, Cmd.R.Y), B = Dev(Cmd.R.R(), Cmd.R.B());
			const float X0 = A.X, Y0 = A.Y, X1 = B.X, Y1 = B.Y;
			if (X1 - X0 < 2.0f || Y1 - Y0 < 2.0f || !White.IsValid()) { break; }
			const float T = FMath::Clamp(Cmd.P0, 0.0f, 1.0f);
			const float Half = FMath::Max(6.0f * S, 0.3f * FMath::Min(X1 - X0, 4.0f * (Y1 - Y0)));
			const float Lean = 0.45f * (Y1 - Y0);
			const float Mid = FMath::Lerp(X0 - Half - Lean, X1 + Half + Lean, T);
			const uint8 Al = uint8(FMath::Clamp(FMath::RoundToInt(Cmd.C.A * Xf.Alpha * FMath::Sqrt(FMath::Sin(T * PI)) * 255.0f), 0, 255));
			const FColor Lit(uint8(FMath::RoundToInt(Cmd.C.R * 255.0f)), uint8(FMath::RoundToInt(Cmd.C.G * 255.0f)), uint8(FMath::RoundToInt(Cmd.C.B * 255.0f)), Al);
			const FColor Dark(Lit.R, Lit.G, Lit.B, 0);
			const FSlateRenderTransform Identity;
			TArray<FSlateVertex> Verts;
			TArray<SlateIndex> Indices;
			const float Xs[3] = { Mid - Half, Mid, Mid + Half };
			for (int32 j = 0; j < 2; ++j)
			{
				for (int32 i = 0; i < 3; ++i)
				{
					Verts.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Identity, FVector2f(Xs[i] + (j == 0 ? Lean : -Lean), j == 0 ? Y0 : Y1) + Origin, WhiteUV, i == 1 ? Lit : Dark));
				}
			}
			for (int32 i = 0; i < 2; ++i)
			{
				const SlateIndex V0 = SlateIndex(i), V1 = V0 + 1, V2 = SlateIndex(3 + i), V3 = V2 + 1;
				Indices.Add(V0); Indices.Add(V1); Indices.Add(V3);
				Indices.Add(V0); Indices.Add(V3); Indices.Add(V2);
			}
			const float Cx0 = FMath::Max(0.0f, FMath::CeilToFloat(X0)), Cy0 = FMath::Max(0.0f, FMath::CeilToFloat(Y0));
			Out.PushClip(FSlateClippingZone(FSlateRect(Cx0 + Origin.X, Cy0 + Origin.Y, FMath::Max(Cx0 + 1.0f, FMath::FloorToFloat(X1)) + Origin.X, FMath::Max(Cy0 + 1.0f, FMath::FloorToFloat(Y1)) + Origin.Y)));
			FSlateDrawElement::MakeCustomVerts(Out, ++Layer, White, Verts, Indices, nullptr, 0, 0);
			Out.PopClip();
			break;
		}
		case EType::Blur:
		{
			const FVector2f A = Dev(Cmd.R.X, Cmd.R.Y), B = Dev(Cmd.R.R(), Cmd.R.B());
			const float X0 = WbSnap(A.X), Y0 = WbSnap(A.Y), X1 = WbSnap(B.X), Y1 = WbSnap(B.Y);
			const float Strength = Cmd.P0 * S * Xf.Alpha;
			if (Strength < 0.5f || X1 - X0 < 1.0f || Y1 - Y0 < 1.0f) { break; }
			// The same arithmetic as SBackgroundBlur: a kernel three sigma wide, downsampled when large.
			int32 Kernel = FMath::RoundToInt(Strength * 3.0f), Down = 0;
			if (Kernel > 9)
			{
				Down = Kernel >= 64 ? (Kernel >= 96 ? 4 : 3) : 2;
				Kernel /= Down;
			}
			if (Kernel % 2 == 0) { ++Kernel; }
			int32 RtW = FMath::RoundToInt(X1 - X0), RtH = FMath::RoundToInt(Y1 - Y0);
			float Computed = FMath::Max(0.5f, Strength);
			if (Down > 0)
			{
				RtW = FMath::DivideAndRoundUp(RtW, Down); RtH = FMath::DivideAndRoundUp(RtH, Down);
				Computed /= Down;
			}
			if (RtW > 0 && RtH > 0)
			{
				// The blur pass draws with its own viewport; the scissor must lie inside it (as SBackgroundBlur clips to itself).
				Out.PushClip(FSlateClippingZone(FSlateRect(FMath::Max(0.0f, X0) + Origin.X, FMath::Max(0.0f, Y0) + Origin.Y, X1 + Origin.X, Y1 + Origin.Y)));
				FSlateDrawElement::MakePostProcessBlur(Out, ++Layer, Geo(X0, Y0, X1, Y1), FVector4f(float(Kernel), Computed, float(RtW), float(RtH)), Down,
					FVector4f(Cmd.Radii.X * S, Cmd.Radii.Y * S, Cmd.Radii.Z * S, Cmd.Radii.W * S));
				Out.PopClip();
			}
			break;
		}
		case EType::Text:
		{
			if (!Cmd.Run.IsValid()) { break; }
			const bool bFree = Xf.K != 1.0f;
			if (bOwnGlyphs && Glyphs && Glyphs->IsReady())
			{
				// Each glyph on the quarter pixel nearest its place in the linear layout, as a browser does it. ui-alive:
				// while the text is scaled it is laid out as it rests and its glyphs are moved and sized as a whole,
				// so a card that arrives does not change its type.
				const FVector2f Base(Cmd.R.X * S - Cmd.P0 * Cmd.Run->Width, Cmd.R.Y * S);
				const FVector2f Org = bFree ? Base : Base + Xf.T;
				const float BaseY = WbSnap(Org.Y);
				const EWbFace Face = EWbFace(FMath::Clamp(int32(Cmd.P1), 0, int32(EWbFace::Num) - 1));
				const FLinearColor Tint = WbToLinear(Cmd.C.MulA(Xf.Alpha));
				GlyphBrush.DrawAs = ESlateBrushDrawType::Image;
				float Pen = Org.X;
				++Layer;
				for (int32 i = 0; i < Cmd.Run->Glyphs.Num(); ++i)
				{
					const FShapedGlyphEntry& G = Cmd.Run->Glyphs[i];
					if (G.bIsVisible)
					{
						const float Gx = Pen + float(G.XOffset) + 0.125f;
						const float Ix = FMath::FloorToFloat(Gx);
						const FWbUiGlyphs::FGlyph Slot = Glyphs->Get(Face, Cmd.P2, G.GlyphIndex, FMath::Clamp(FMath::FloorToInt32((Gx - Ix) * 4.0f), 0, 3));
						if (Slot.bValid && Slot.W > 0 && Glyphs->Texture())
						{
							FVector2f Q0(Ix + float(Slot.Left), BaseY - float(Slot.Top) + float(G.YOffset));
							FVector2f Q1 = Q0 + FVector2f(float(Slot.W), float(Slot.H));
							if (bFree) { Q0 = Q0 * Xf.K + Xf.T; Q1 = Q1 * Xf.K + Xf.T; }
							GlyphBrush.SetResourceObject(Glyphs->Texture());
							GlyphBrush.ImageSize = FVector2f(float(Slot.W), float(Slot.H));
							GlyphBrush.SetUVRegion(Slot.UV);
							FSlateDrawElement::MakeBox(Out, Layer, Geo(Q0.X, Q0.Y, Q1.X, Q1.Y), &GlyphBrush, Fx(), Tint);
						}
					}
					Pen += Cmd.Run->Advance[i];
				}
				break;
			}
			const FVector2f P = Dev(Cmd.R.X, Cmd.R.Y);
			float StartX = FMath::FloorToFloat(P.X);
			const float BaseY = WbSnap(P.Y);
			TSharedRef<FShapedGlyphSequence> Seq = Fonts->Snapped(*Cmd.Run, Cmd.P0 > 0.0f ? 0.0f : P.X - StartX);
			if (Cmd.P0 > 0.0f) { StartX = WbSnap(P.X - Cmd.P0 * Cmd.Run->SnappedWidth[0]); }   // anchored on its right edge or centre
			const float Top = BaseY - float(int32(Cmd.Run->MaxHeight) + int32(Cmd.Run->Baseline));
			FSlateDrawElement::MakeShapedText(Out, ++Layer, FPaintGeometry(FVector2f(StartX, Top) + Origin, FVector2f(Cmd.Run->Width + 2.0f, float(Cmd.Run->MaxHeight)), 1.0f), Seq, ESlateDrawEffect::None,
				WbToLinear(Cmd.C.MulA(Xf.Alpha)), FLinearColor::Transparent);
			break;
		}
		case EType::Icon:
		{
			const FVector2f A = Dev(Cmd.R.X, Cmd.R.Y);
			const int32 Px = FMath::Max(2, FMath::RoundToInt(Cmd.R.W * S));     // made at its resting size, stretched while it moves
			const FWbUiIcons::FSlot Slot = Icons->Get(Cmd.Name, Px);
			if (!Slot.bValid || !Icons->Texture()) { break; }
			const float X0 = Sn(A.X), Y0 = Sn(A.Y), Dw = float(Px) * Xf.K;
			ImageBrush.DrawAs = ESlateBrushDrawType::Image;
			ImageBrush.SetResourceObject(Icons->Texture());
			ImageBrush.ImageSize = FVector2f(float(Px), float(Px));
			ImageBrush.SetUVRegion(Slot.UV);
			FSlateDrawElement::MakeBox(Out, ++Layer, Geo(X0, Y0, X0 + Dw, Y0 + Dw), &ImageBrush, Fx(), WbToLinear(Cmd.C.MulA(Xf.Alpha)));
			break;
		}
		case EType::Image:
		{
			UTexture* Tex = Cmd.Texture.Get();
			if (!Tex) { break; }
			const FVector2f A = Dev(Cmd.R.X, Cmd.R.Y), B = Dev(Cmd.R.R(), Cmd.R.B());
			const float X0 = Sn(A.X), Y0 = Sn(A.Y), X1 = Sn(B.X), Y1 = Sn(B.Y);
			const bool bRound = Cmd.Radii.X > 0.0f || Cmd.Radii.Y > 0.0f || Cmd.Radii.Z > 0.0f || Cmd.Radii.W > 0.0f;
			if (bRound) { SetRound(ImageBrush, Cmd.Radii, nullptr, 0.0f); }
			else { ImageBrush.DrawAs = ESlateBrushDrawType::Image; }
			ImageBrush.SetResourceObject(Tex);
			ImageBrush.ImageSize = FVector2f(X1 - X0, Y1 - Y0);
			ImageBrush.SetUVRegion(Cmd.UV);
			// A picture is content: its colours are sRGB already and pass through untouched.
			FSlateDrawElement::MakeBox(Out, ++Layer, Geo(X0, Y0, X1, Y1), &ImageBrush, (Cmd.P0 > 0.5f ? ESlateDrawEffect::IgnoreTextureAlpha : ESlateDrawEffect::None) | Fx(), FLinearColor(Cmd.C.R, Cmd.C.G, Cmd.C.B, Cmd.C.A * Xf.Alpha));
			break;
		}
		case EType::Picture:
		{
			// art-icons: rasterised at its exact device size (Request, before the loop), drawn pixel for pixel. ui-alive:
			// at its resting size, whatever the motion's scale (a moving picture is the resting one stretched: no new
			// size is made for every frame of a move).
			const FVector2f A = Dev(Cmd.R.X, Cmd.R.Y);
			const float X0 = Sn(A.X), Y0 = Sn(A.Y);
			const int32 Pw = FMath::Max(2, FMath::RoundToInt(Cmd.R.W * S)), Ph = FMath::Max(2, FMath::RoundToInt(Cmd.R.H * S));
			FWbUiPictures& Pics = FWbUiPictures::Get();
			const FWbUiPictures::FSlot Slot = Pics.Request(Cmd.Name, Pw, Ph, Cmd.P0 > 0.5f ? 1 : 0);
			if (!Slot.bValid) { break; }
			bPictures = true;
			if (!Pics.Texture()) { Pics.Update(); }
			if (!Pics.Texture()) { break; }
			ImageBrush.DrawAs = ESlateBrushDrawType::Image;
			ImageBrush.SetResourceObject(Pics.Texture());
			ImageBrush.ImageSize = FVector2f(float(Pw), float(Ph));
			// ui-panels: a mirrored picture reads its slot right to left
			ImageBrush.SetUVRegion(Cmd.P1 > 0.5f ? FBox2f(FVector2f(Slot.UV.Max.X, Slot.UV.Min.Y), FVector2f(Slot.UV.Min.X, Slot.UV.Max.Y)) : Slot.UV);
			// Like Image: a picture's colours are sRGB already and pass through untouched; the tint multiplies.
			FSlateDrawElement::MakeBox(Out, ++Layer, Geo(X0, Y0, X0 + float(Pw) * Xf.K, Y0 + float(Ph) * Xf.K), &ImageBrush, Fx(), FLinearColor(Cmd.C.R, Cmd.C.G, Cmd.C.B, Cmd.C.A * Xf.Alpha));
			break;
		}
		case EType::Lines:
		{
			if (!Sets.IsValidIndex(Cmd.Ref)) { break; }
			TArray<FVector2f> Pts;
			Pts.Reserve(Sets[Cmd.Ref].Num());
			for (const FVector2f& Pt : Sets[Cmd.Ref]) { Pts.Add(Dev(Pt.X, Pt.Y)); }
			FSlateDrawElement::MakeLines(Out, ++Layer, FPaintGeometry(Origin, FVector2f(1.0f, 1.0f), 1.0f), MoveTemp(Pts), ESlateDrawEffect::None, WbToLinear(Cmd.C.MulA(Xf.Alpha)), true, FMath::Max(1.0f, Cmd.P0 * S * Xf.K));
			break;
		}
		}
	};
	bool bLeavingDrawn = false;
	auto DrawLeaving = [&]()
	{
		bLeavingDrawn = true;
		for (auto& KV : Groups)
		{
			FGroup& G = KV.Value;
			if (G.bSeen || G.Cmds.Num() == 0) { continue; }
			if (const FGroup* Parent = G.Parent ? Groups.Find(G.Parent) : nullptr) { if (!Parent->bSeen) { continue; } }     // it leaves inside its parent's copy
			FVector2f Off, Piv; float Sc = 1.0f, Al = 1.0f;
			GroupXf(G, Off, Sc, Piv, Al);
			const int32 Depth = Stack.Num();
			PushXfDev(Off, Sc, Piv, Al);
			for (FCmd& C : G.Cmds) { Exec(C, G.Lines); }
			while (Stack.Num() > Depth) { Xf = Stack.Pop(); }
		}
	};
	for (FCmd& Cmd : Cmds)
	{
		if (Cmd.Type == EType::Leaving) { if (!bLeavingDrawn) { DrawLeaving(); } continue; }
		Exec(Cmd, LineSets);
	}
	if (!bLeavingDrawn) { DrawLeaving(); }
	if (bPictures) { FWbUiPictures::Get().Update(); }
}

// ------------------------------------------------------------------------------------------------ ui-alive: motion
// (n3-ui-alive, the night of 2026-11-23; the calls are described in WbUiCore.h and the notes of step 2b)

namespace
{
	inline uint64 WbMix(uint64 X)
	{
		X += 0x9E3779B97F4A7C15ull;
		X = (X ^ (X >> 30)) * 0xBF58476D1CE4E5B9ull;
		X = (X ^ (X >> 27)) * 0x94D049BB133111EBull;
		return X ^ (X >> 31);
	}
	// what a control's key is turned into for each of its values
	const uint64 KHover = 0x484F564552ull, KPress = 0x5052455353ull, KWas = 0x574153ull, KWake = 0x57414B45ull, KGlint = 0x474C494E54ull, KDone = 0x444F4E45ull;
}

uint64 WbKey(const TCHAR* Name, int64 A, int64 B)
{
	uint64 H = 0x57424B45ull;
	for (const TCHAR* C = Name; C && *C; ++C) { H = WbMix(H ^ uint64(*C)); }
	return WbMix(WbMix(H ^ uint64(A)) ^ uint64(B)) | 1ull;     // never 0 (0 means "no key")
}

uint64 WbKey(FName Name, int64 A, int64 B)
{
	return WbMix(WbMix(WbMix(uint64(GetTypeHash(Name)) ^ 0x4E414D45ull) ^ uint64(A)) ^ uint64(B)) | 1ull;
}

void FWbUiMotion::Tick(float InDt)
{
	Dt = FMath::Clamp(InDt, 0.0f, 0.1f);
	Now += Dt;
	++Frame;
	bBusy = false;
	if (Now - PrunedAt > 5.0)
	{
		PrunedAt = Now;
		for (auto It = Vals.CreateIterator(); It; ++It) { if (Now - It.Value().Used > 10.0) { It.RemoveCurrent(); } }
		for (auto It = Shots.CreateIterator(); It; ++It) { if (Now - It.Value() > 30.0) { It.RemoveCurrent(); } }
	}
}

FWbUiMotion::FVal& FWbUiMotion::Val(uint64 Key, float Start, bool& bFresh)
{
	FVal* V = Vals.Find(Key);
	bFresh = !V || Now - V->Used > 0.25;
	if (!V) { V = &Vals.Add(Key); }
	if (bFresh) { V->X = Start; V->V = 0.0f; V->Frame = 0; }
	V->Used = Now;
	return *V;
}

float FWbUiMotion::From(uint64 Key, float Start, float Target, float HalfMs)
{
	bool bFresh = false;
	FVal& V = Val(Key, Start, bFresh);
	V.Target = Target;
	if (!bOn) { V.X = Target; return Target; }
	if (V.Frame != Frame)
	{
		V.Frame = Frame;
		V.X += (double(Target) - V.X) * (1.0 - FMath::Pow(2.0, -double(Dt) * 1000.0 / double(FMath::Max(1.0f, HalfMs))));
		if (FMath::Abs(double(Target) - V.X) < 0.01) { V.X = Target; }
	}
	if (V.X != double(Target)) { bBusy = true; }
	return float(V.X);
}

float FWbUiMotion::To(uint64 Key, float Target, float HalfMs) { return From(Key, Target, Target, HalfMs); }

float FWbUiMotion::Spring(uint64 Key, float Target, float Hz, float Damp)
{
	bool bFresh = false;
	FVal& V = Val(Key, Target, bFresh);
	V.Target = Target;
	if (!bOn) { V.X = Target; V.V = 0.0f; return Target; }
	if (V.Frame != Frame)
	{
		V.Frame = Frame;
		const float W = 2.0f * PI * Hz;
		float X = float(V.X), Left = Dt;
		while (Left > 0.0f)
		{
			const float H = FMath::Min(Left, 0.004f);
			V.V += (-W * W * (X - Target) - 2.0f * Damp * W * V.V) * H;
			X += V.V * H;
			Left -= H;
		}
		if (FMath::Abs(X - Target) < 0.002f && FMath::Abs(V.V) < 0.05f) { X = Target; V.V = 0.0f; }
		V.X = X;
	}
	if (V.X != double(Target)) { bBusy = true; }
	return float(V.X);
}

void FWbUiMotion::Kick(uint64 Key, float Velocity)
{
	if (!bOn) { return; }
	FVal* V = Vals.Find(Key);
	if (!V) { V = &Vals.Add(Key); }
	if (Now - V->Used > 0.25) { V->X = V->Target; V->V = 0.0f; V->Frame = 0; }
	V->Used = Now;
	V->V += Velocity;
}

void FWbUiMotion::Set(uint64 Key, float Value)
{
	bool bFresh = false;
	FVal& V = Val(Key, Value, bFresh);
	V.X = Value; V.V = 0.0f; V.Target = Value;
}

int64 FWbUiMotion::Roll(uint64 Key, int64 Value)
{
	bool bFresh = false;
	FVal& V = Val(Key, 0.0f, bFresh);
	if (bFresh || !bOn) { V.X = double(Value); return Value; }
	if (V.Frame != Frame)
	{
		V.Frame = Frame;
		const double D = double(Value) - V.X;
		double Step = D * (1.0 - FMath::Pow(2.0, -double(Dt) * 1000.0 / 70.0));
		const double Least = double(Dt) / 0.03;     // at least a unit every 30 ms, so it ends
		if (FMath::Abs(Step) < Least) { Step = FMath::Sign(D) * FMath::Min(FMath::Abs(D), Least); }
		V.X += Step;
		if (FMath::Abs(double(Value) - V.X) < 0.5) { V.X = double(Value); }
	}
	if (V.X != double(Value)) { bBusy = true; }
	return int64(FMath::RoundToDouble(V.X));
}

float FWbUiMotion::Last(uint64 Key, float Value)
{
	bool bFresh = false;
	FVal& V = Val(Key, Value, bFresh);
	const float Was = float(V.X);
	V.X = Value;
	return Was;
}

void FWbUiMotion::Fire(uint64 Key) { if (bOn) { Shots.Add(Key, Now); } }

float FWbUiMotion::Since(uint64 Key) const
{
	const double* T = Shots.Find(Key);
	return T ? float(Now - *T) : 1e9f;
}

float FWbUiMotion::Shot(uint64 Key, float Ms) const
{
	if (!bOn) { return 1.0f; }
	return FMath::Clamp(Since(Key) * 1000.0f / FMath::Max(1.0f, Ms), 0.0f, 1.0f);
}

// The live window's source (Ui/WbLiveView.cpp sets it): the picture of a thing in the world at a device size, and how
// far it is faded in. Null: no live windows.
UTexture* (*GWbLiveViewAsk)(EWbLive What, uint32 Id, int32 DeviceW, int32 DeviceH, float& OutAlpha) = nullptr;

uint64 FWbDraw::ControlKey(FName Id, const FWbRect& R)
{
	return WbKey(Id, int64(FMath::RoundToInt(R.X)), int64(FMath::RoundToInt(R.Y)));
}

void FWbDraw::Touch(uint64 Key, const FWbRect& R, bool bHover, bool bPressed, bool bLocked)
{
	Ctl.Key = Key; Ctl.R = R; Ctl.bLocked = bLocked;
	const bool bLift = bHover && !bLocked;
	Ctl.bOver = bLift;
	if (bLift && M.Last(Key ^ KWas, 1.0f) < 0.5f) { M.Fire(Key ^ KWake); }     // the pointer came onto it: its picture wakes
	else if (!bLift) { M.Last(Key ^ KWas, 0.0f); }
	Ctl.Hover = M.To(Key ^ KHover, bLift ? 1.0f : 0.0f, 28.0f);
	Ctl.Press = M.To(Key ^ KPress, bPressed && !bLocked ? 1.0f : 0.0f, 16.0f);
	// a click shorter than a frame still shows: the release kicks a small spring that dips the control once
	Ctl.Press = FMath::Clamp(FMath::Max(Ctl.Press, M.Spring(ClickKey(Key), 0.0f, 8.0f, 0.75f)), 0.0f, 1.0f);
}

void FWbDraw::BeginControl(const FWbRect& R)
{
	if (CtlDepth++ > 0) { return; }
	bCtlXf = false;
	bCtlOn = Ctl.Key != 0 && Ctl.R.X == R.X && Ctl.R.Y == R.Y && Ctl.R.W == R.W && Ctl.R.H == R.H;
	if (!bCtlOn || !M.bOn || (Ctl.Hover <= 0.0f && Ctl.Press <= 0.0f)) { return; }     // Motion off: no lift, no dip (the still look)
	// under the pointer: two device pixels up (in whole pixels, so it stays crisp); pressed: down and a little smaller
	const float Up = 2.0f / FMath::Max(Scale, 0.01f);
	PushXf(FVector2f(0.0f, -Up * Ctl.Hover + (Up + 1.0f) * Ctl.Press), 1.0f - 0.04f * Ctl.Press, FVector2f(R.X + R.W * 0.5f, R.Y + R.H * 0.5f), 1.0f);
	bCtlXf = true;
}

void FWbDraw::EndControl()
{
	if (CtlDepth <= 0) { CtlDepth = 0; return; }
	if (--CtlDepth > 0) { return; }
	if (bCtlXf) { PopXf(); }
	bCtlXf = false;
	bCtlOn = false;
}

void FWbDraw::GroupXf(const FGroup& G, FVector2f& Off, float& Sc, FVector2f& Piv, float& Al) const
{
	const float P = FMath::Clamp(G.P, 0.0f, 1.0f), Q = 1.0f - P;
	Off = FVector2f::ZeroVector;
	Sc = 1.0f;
	Piv = FVector2f(G.R.X + G.R.W * 0.5f, G.R.Y + G.R.H * 0.5f);
	Al = FMath::Clamp(P * 1.3f, 0.0f, 1.0f);
	if (P >= 1.0f) { return; }
	switch (G.How)
	{
	case EWbArrive::Rise: Off.Y = 14.0f * Q; Sc = 1.0f - 0.035f * Q; Piv.Y = G.R.B(); break;
	case EWbArrive::Drop: Off.Y = -14.0f * Q; Sc = 1.0f - 0.035f * Q; Piv.Y = G.R.Y; break;
	case EWbArrive::FromLeft: Off.X = -18.0f * Q; break;
	case EWbArrive::FromRight: Off.X = 18.0f * Q; break;
	case EWbArrive::Pop: Sc = 0.6f + 0.4f * WbEase::Back(P); break;
	default: break;
	}
}

void FWbDraw::BeginArrive(uint64 Key, const FWbRect& R, EWbArrive How)
{
	const uint64 Parent = ArriveStack.Num() > 0 ? ArriveStack.Last() : 0;
	FGroup& G = Groups.FindOrAdd(Key);
	G.R = R; G.How = How; G.Parent = Parent;
	if (!M.bOn) { G.P = 1.0f; }
	else if (!G.bSeen)     // once a frame
	{
		G.P += (1.0f - G.P) * (1.0f - FMath::Pow(2.0f, -M.Dt * 1000.0f / (How == EWbArrive::Fade ? 28.0f : 38.0f)));
		if (G.P > 0.985f) { G.P = 1.0f; }
	}
	G.bSeen = true;
	FVector2f Off, Piv; float Sc = 1.0f, Al = 1.0f;
	GroupXf(G, Off, Sc, Piv, Al);
	PushXf(Off, Sc, Piv, Al);
	G.Start = Cmds.Num();
	G.End = G.Start;
	ArriveStack.Add(Key);
}

void FWbDraw::EndArrive()
{
	if (ArriveStack.Num() == 0) { return; }
	if (FGroup* G = Groups.Find(ArriveStack.Pop())) { G->End = Cmds.Num(); }
	PopXf();
}

float FWbDraw::Arrived(uint64 Key) const
{
	const FGroup* G = Groups.Find(Key);
	return G ? G->P : 1.0f;
}

void FWbDraw::Leaving() { Add(EType::Leaving); }

void FWbDraw::Glint(const FWbRect& R, float T, float Alpha)
{
	if (T <= 0.0f || T >= 1.0f || Alpha <= 0.0f || R.W <= 0.0f || R.H <= 0.0f) { return; }
	FCmd& Cmd = Add(EType::Glint);
	Cmd.R = R; Cmd.C = FWbCol(1.0f, 0.99f, 0.94f, Alpha); Cmd.P0 = T;
}

void FWbDraw::Ripple(float Cx, float Cy, float Radius0, float Radius1, float T, const FWbCol& C)
{
	if (T <= 0.0f || T >= 1.0f) { return; }
	const float R = FMath::Lerp(Radius0, Radius1, WbEase::Out(T));
	const float A = FMath::Pow(1.0f - T, 1.5f);
	Stroke(FWbRect(Cx - R, Cy - R, 2.0f * R, 2.0f * R), C.MulA(A), R, FMath::Lerp(2.5f, 1.0f, T), false);
}

void FWbDraw::Sparkle(float Cx, float Cy, float Radius, float T, const FWbCol& C, int32 Rays)
{
	if (T <= 0.0f || T >= 1.0f || Rays <= 0) { return; }
	const float Open = WbEase::Out(T), A = FMath::Pow(1.0f - T, 1.2f);
	for (int32 i = 0; i < Rays; ++i)
	{
		const float Ang = (float(i) + 0.5f * float(i & 1) * 0.3f) * 2.0f * PI / float(Rays) - PI * 0.5f;
		const bool bLong = (i & 1) == 0;
		const float R0 = Radius * (0.5f + 0.5f * Open), R1 = R0 + Radius * (bLong ? 0.34f : 0.2f) * (1.0f - 0.6f * T);
		const FVector2f Dir(FMath::Cos(Ang), FMath::Sin(Ang));
		Lines({ FVector2f(Cx, Cy) + Dir * R0, FVector2f(Cx, Cy) + Dir * R1 }, C.MulA(A), bLong ? 1.8f : 1.3f);
	}
}

bool FWbDraw::LiveView(const FWbRect& R, EWbLive What, uint32 Id, FName Fallback, float Radius)
{
	const float Rd = Radius < 0.0f ? L.RadiusWell : Radius;
	float A = 0.0f;
	UTexture* Tex = GWbLiveViewAsk ? GWbLiveViewAsk(What, Id, FMath::RoundToInt(R.W * Scale), FMath::RoundToInt(R.H * Scale), A) : nullptr;
	if ((!Tex || A < 1.0f) && !Fallback.IsNone()) { Picture(Fallback, R); }
	if (!Tex || A <= 0.0f) { return false; }
	Image(Tex, R, FWbCol(1.0f, 1.0f, 1.0f, A), FBox2f(FVector2f(0, 0), FVector2f(1, 1)), FVector4f(Rd, Rd, Rd, Rd), true);
	Stroke(R, L.Edge.MulA(A), Rd, 1.0f);
	return A >= 1.0f;
}

/** art-age's loops: pictures <name>~0 .. ~7, ten a second (the notes of step 2b). The frame to show Seconds after
 *  the pointer came; the picture itself when it has no loop. A picture <name>~once: played once, the last frame held. */
static FName WbLoopFrame(FName Pic, float Seconds)
{
	static TMap<FName, int32> Counts;
	FWbUiPictures& P = FWbUiPictures::Get();
	if (!P.IsLoaded() || Pic.IsNone()) { return Pic; }
	int32* C = Counts.Find(Pic);
	if (!C)
	{
		const FString Base = Pic.ToString();
		int32 N = 0;
		while (N < 32 && P.Has(FName(*FString::Printf(TEXT("%s~%d"), *Base, N)))) { ++N; }
		if (N < 2) { N = 0; }
		else if (P.Has(FName(*(Base + TEXT("~once"))))) { N = -N; }
		C = &Counts.Add(Pic, N);
	}
	if (*C == 0) { return Pic; }
	const int32 N = FMath::Abs(*C);
	int32 F = FMath::Max(0, int32(Seconds * 10.0f));
	F = *C < 0 ? FMath::Min(F, N - 1) : F % N;
	return FName(*FString::Printf(TEXT("%s~%d"), *Pic.ToString(), F));
}

// ------------------------------------------------------------------------------------------------ ui-shell: the look of step 2a

void WbApplyLook(const FWbUiTheme& Theme, FWbLook& L)
{
	const FWbUiTheme::FLookData& T = Theme.LookData();
	auto Col = [&](const TCHAR* Name, FWbCol& Out) { if (const FWbCol* C = T.Colors.Find(FName(Name))) { Out = *C; } };
	auto Px = [&](const TCHAR* Name, float& Out) { if (const float* V = T.Px.Find(FName(Name))) { Out = *V; } };
	auto Sh = [&](const TCHAR* Name, TArray<FWbShadowLayer>& Out) { if (const TArray<FWbShadowLayer>* V = T.Shadows.Find(FName(Name))) { if (V->Num() > 0) { Out = *V; } } };
	Col(TEXT("card"), L.Card); Col(TEXT("card-solid"), L.CardSolid); Col(TEXT("edge"), L.Edge); Col(TEXT("edge-in"), L.EdgeIn);
	Col(TEXT("well"), L.Well); Col(TEXT("well-edge"), L.WellEdge); Col(TEXT("well-hover"), L.WellHover); Col(TEXT("well-press"), L.WellPress);
	Col(TEXT("well-active"), L.WellActive); Col(TEXT("ink"), L.Ink); Col(TEXT("ink-2"), L.Ink2); Col(TEXT("ink-3"), L.Ink3);
	Col(TEXT("accent"), L.Accent); Col(TEXT("accent-wash"), L.AccentWash); Col(TEXT("neg"), L.Neg); Col(TEXT("locked"), L.Locked);
	Col(TEXT("divider"), L.Divider); Col(TEXT("trough"), L.Trough); Col(TEXT("scrim"), L.Scrim);
	Sh(TEXT("shadow"), L.Shadow); Sh(TEXT("shadow-lift"), L.ShadowLift); Sh(TEXT("shadow-tight"), L.ShadowTight); Sh(TEXT("pulse"), L.PulseGlow);
	Px(TEXT("radius"), L.Radius); Px(TEXT("radius-well"), L.RadiusWell);
	Px(TEXT("bar-btn"), L.BarBtn); Px(TEXT("bar-gap"), L.BarGap); Px(TEXT("bar-pad"), L.BarPad); Px(TEXT("bar-bottom"), L.BarBottom); Px(TEXT("bar-speed"), L.BarSpeed);
	Px(TEXT("tile-w"), L.TileW); Px(TEXT("tile-h"), L.TileH); Px(TEXT("tile-pic"), L.TilePic); Px(TEXT("tray-gap"), L.TrayGap);
	Px(TEXT("chip-h"), L.ChipH); Px(TEXT("chip-gap"), L.ChipGap); Px(TEXT("margin"), L.Margin);
	Px(TEXT("round"), L.Round); Px(TEXT("round-gap"), L.RoundGap); Px(TEXT("round-small"), L.RoundSmall);
	Px(TEXT("progress-h"), L.ProgressH);
	Px(TEXT("fs-stock"), L.FsStock); Px(TEXT("fs-num"), L.FsNum); Px(TEXT("fs-name"), L.FsName); Px(TEXT("fs-title"), L.FsTitle); Px(TEXT("fs-key"), L.FsKey);
	if (GWbTicket)
	{
		// ticket (n5-ticket): cream ticket card, dark green-black ink, the teal kept as the one accent, oxblood for
		// warnings and stamps (the painting art/2d/ui3/char_ticket). The card is sturdier (less see-through) than 2a's.
		// round 2: the painting's warmer, slightly deeper cream; the edges dark ink
		L.Card = FWbCol::Hex(0xEEDFBC, 0.98f);
		L.CardSolid = FWbCol::Hex(0xF0E3C5, 0.99f);
		L.Edge = FWbCol::Hex(0x3B3828, 0.72f);
		L.EdgeIn = FWbCol::Hex(0xFFFDF6, 0.0f);
		L.Well = FWbCol::Hex(0xF4E9CD, 0.95f);
		L.WellEdge = FWbCol::Hex(0x3B3828, 0.62f);
		L.WellHover = FWbCol::Hex(0xFAF3E0);
		L.WellPress = FWbCol::Hex(0xE5D8BB);
		L.WellActive = FWbCol::Hex(0xF9F1DD);
		L.Ink = FWbCol::Hex(0x1F2A24);
		L.Ink2 = FWbCol::Hex(0x4A5148);
		L.Ink3 = FWbCol::Hex(0x8C8A7B);
		L.Neg = FWbCol::Hex(0x962E22);
		L.Locked = FWbCol::Hex(0xECE4D2, 0.5f);
		L.Divider = FWbCol::Hex(0x24302A, 0.3f);
		L.Trough = FWbCol::Hex(0x24302A, 0.08f);
		L.Shadow = { { 0.0f, 2.0f, 6.0f, FWbCol::Hex(0x30281A, 0.26f) }, { 0.0f, 0.5f, 1.5f, FWbCol::Hex(0x30281A, 0.16f) } };
		L.ShadowLift = { { 0.0f, 4.0f, 11.0f, FWbCol::Hex(0x30281A, 0.26f) }, { 0.0f, 1.0f, 2.0f, FWbCol::Hex(0x30281A, 0.16f) } };
		L.ShadowTight = { { 0.0f, 1.0f, 2.0f, FWbCol::Hex(0x30281A, 0.16f) } };
		L.PaperA = FWbTune::Get().F(TEXT("ui.paper"), L.PaperA);
	}
}

FString FWbDraw::Num(int64 V)
{
	const TCHAR Sep = WbLanguage() == TEXT("nl") ? TEXT('.') : TEXT(',');
	const bool bNeg = V < 0;
	FString Digits = FString::Printf(TEXT("%lld"), bNeg ? -V : V);
	FString Out;
	const int32 N = Digits.Len();
	for (int32 i = 0; i < N; ++i)
	{
		if (i > 0 && (N - i) % 3 == 0) { Out.AppendChar(Sep); }     // "1,400" as the mock-up writes it
		Out.AppendChar(Digits[i]);
	}
	return bNeg ? TEXT("-") + Out : Out;
}

void FWbDraw::Ticket(const FWbRect& R, const FWbCol& FillC, float NotchR, const FWbCol& EdgeC, int32 Rules, float Alpha, float Inset, float RuleAlpha, const FWbCol* RuleC, float Gap)
{
	if (Alpha <= 0.0f || R.W <= 0.0f || R.H <= 0.0f) { return; }
	if (GWbTicketDbg & 1) { Fill(R, FillC.MulA(Alpha)); Stroke(R, EdgeC.MulA(Alpha)); return; }
	FCmd& Cmd = Add(EType::Ticket);
	Cmd.R = R; Cmd.C = FillC.MulA(Alpha); Cmd.C2 = EdgeC.MulA(Alpha);
	Cmd.C3 = (RuleC ? *RuleC : L.Rule).WithA((RuleAlpha < 0.0f ? L.RuleA : RuleAlpha) * Alpha);
	Cmd.Radii = FVector4f(FMath::Abs(NotchR), NotchR < 0.0f ? 1.0f : 0.0f, 0, 0);     // a negative notch: a straight (chamfered) cut
	Cmd.P0 = float((GWbTicketDbg & 4) ? 0 : Rules); Cmd.P1 = Inset < 0.0f ? L.RuleInset : Inset; Cmd.P2 = Gap < 0.0f ? L.RuleGap : Gap;
}

void FWbDraw::Paper(const FWbRect& R, float Alpha)
{
	const float A = L.PaperA * Alpha;
	if (!GWbTicket || A <= 0.0f || R.W <= 0.0f || R.H <= 0.0f) { return; }
	FCmd& Cmd = Add(EType::Paper);
	Cmd.R = R; Cmd.C = FWbCol(1, 1, 1, A);
}

void FWbDraw::Leader(float X0, float X1, float Y, float Alpha)
{
	if (X1 - X0 < 2.0f || Alpha <= 0.0f) { return; }
	if (!GWbTicket) { Fill(FWbRect(X0, Y, X1 - X0, 1.0f / FMath::Max(Scale, 0.01f)), L.Divider.MulA(Alpha)); return; }
	if (GWbTicketDbg & 2) { return; }
	FCmd& Cmd = Add(EType::Dots);
	Cmd.R = FWbRect(X0, Y, X1 - X0, 0.0f); Cmd.C = L.Rule.WithA(L.LeaderA * Alpha);
	Cmd.P0 = FMath::RoundToFloat(2.4f * Scale); Cmd.P1 = 1.0f;
}

void FWbDraw::Stamp(float Cx, float Cy, float Size, float Alpha)
{
	// round 2 : red is trouble and nothing else. A finished thing is stamped in the
	// dark green-black ink (the picture is inked so: tools/ui/ticket_stamp.py ... 1F2A24); where it is small (under 22
	// px) a ring and a tick would read as a red "!" mark's twin, so it is a plain inked tick there
	const FWbRect R(Cx - Size * 0.5f, Cy - Size * 0.5f, Size, Size);
	if (Size < 22.0f)
	{
		const float Is = FMath::RoundToFloat(Size * 0.9f);
		IconBold(FName(TEXT("check")), Cx - Is * 0.5f, Cy - Is * 0.5f, Is, L.Ink.MulA(Alpha), 0.8f);
		return;
	}
	if (FWbUiPictures::Get().Has(FName(TEXT("mark_stamp")))) { Picture(FName(TEXT("mark_stamp")), R, FWbCol(1, 1, 1, Alpha)); return; }
	Stroke(R.Inset(Size * 0.06f), L.Ink.MulA(Alpha), Size * 0.44f, FMath::Max(1.5f, Size * 0.09f), false);
	IconBold(FName(TEXT("check")), R.X + Size * 0.22f, R.Y + Size * 0.22f, Size * 0.56f, L.Ink.MulA(Alpha));
}

void FWbDraw::Tag(const FWbRect& R, const FWbCol& FillC, const FWbCol& EdgeC, float Alpha, const FWbCol* RuleC)
{
	if (!GWbTicket) { Fill(R, FillC.MulA(Alpha), 4.0f); Stroke(R, EdgeC.MulA(Alpha), 4.0f); return; }
	const bool bRule = R.H >= 22.0f;
	Ticket(R, FillC, FMath::Min(4.0f, R.H * 0.17f), EdgeC, bRule ? 1 : 0, Alpha, 2.0f, RuleC ? 0.6f : 0.42f, RuleC);
	if (!RuleC) { Paper(R.Inset(1.0f), Alpha); }
}

void FWbDraw::Label(const FWbRect& R, float Alpha)
{
	if (!GWbTicket) { Fill(R, L.Well.MulA(Alpha), L.RadiusWell); Stroke(R, L.Edge.MulA(Alpha), L.RadiusWell); return; }
	// round 2: a framed box as the painting's facts: its corners cut straight, a dark edge and a printed frame inside
	const float Mn = FMath::Min(R.W, R.H);
	Ticket(R, L.Well, -FMath::Min(L.NotchWell + 1.0f, Mn * 0.18f), L.WellEdge, Mn >= 22.0f ? 1 : 0, Alpha, 2.5f, L.FrameA);
	Paper(R.Inset(1.0f), 0.8f * Alpha);
}

void FWbDraw::DoneMark(float Cx, float Cy, float Radius, float Alpha)
{
	const float Ring = FMath::Max(1.5f, Radius * 0.18f);
	Fill(FWbRect(Cx - Radius - Ring, Cy - Radius - Ring, 2.0f * (Radius + Ring), 2.0f * (Radius + Ring)), L.CardSolid.MulA(Alpha), Radius + Ring);
	if (GWbTicket) { Stamp(Cx, Cy, 2.0f * Radius * 1.12f, Alpha); return; }
	Fill(FWbRect(Cx - Radius, Cy - Radius, 2.0f * Radius, 2.0f * Radius), L.Accent.MulA(Alpha), Radius);
	const float Is = Radius * 1.5f;
	IconBold(FName(TEXT("check")), Cx - Is * 0.5f, Cy - Is * 0.5f, Is, FWbCol(1, 1, 1, Alpha), 0.7f);
}

void FWbDraw::TroubleMark(float Cx, float Cy, float Radius, float Alpha)
{
	const float Ring = FMath::Max(1.5f, Radius * 0.18f);
	Fill(FWbRect(Cx - Radius - Ring, Cy - Radius - Ring, 2.0f * (Radius + Ring), 2.0f * (Radius + Ring)), L.CardSolid.MulA(Alpha), Radius + Ring);
	const FWbCol C = GWbTicket ? L.Stamp : L.Neg;     // ticket: trouble takes the stamp's oxblood
	Fill(FWbRect(Cx - Radius, Cy - Radius, 2.0f * Radius, 2.0f * Radius), C.MulA(Alpha), Radius);
	const FWbFont F = GWbTicket ? FWbFont::Tight(FMath::RoundToFloat(Radius * 1.55f), 0.0f, 600) : FWbFont::W(700, FMath::RoundToFloat(Radius * 1.5f));
	TextBox(Cx - Radius, Cy - Radius, 2.0f * Radius, TEXT("!"), F, FWbCol(1.0f, 0.98f, 0.94f, Alpha), 2.0f * Radius, 0.5f);
}

void FWbDraw::Eyelet(float Cx, float Cy, float Radius, float Alpha)
{
	// a small punched hole with its printed ring: a ring of ink round a slightly darker disc (what lies behind the label)
	const FWbRect O(Cx - Radius, Cy - Radius, 2.0f * Radius, 2.0f * Radius);
	Fill(O, L.Rule.WithA(0.10f * Alpha), Radius);
	const FWbRect H = O.Inset(Radius * 0.42f);
	Fill(H, FWbCol::Hex(0x5B5446, 0.55f * Alpha), H.W * 0.5f);
	Stroke(O, L.Rule.WithA(0.45f * Alpha), Radius, 1.0f);
}

void FWbDraw::Card(const FWbRect& R, float Radius, bool bLift, float Alpha)
{
	if (Alpha <= 0.0f || R.W <= 0.0f || R.H <= 0.0f) { return; }
	const float Rd = Radius < 0.0f ? L.Radius : Radius;
	if (GWbTicket && Rd < 0.45f * FMath::Min(R.W, R.H))
	{
		// ticket: sturdy cream card, its corners cut in a small concave notch, a hair-thin edge, a printed double rule just
		// inside (a single one on a small card, none on a chip), the paper's fine grain
		// round 2: the notch a shape seen at once (smaller on a narrow card, so it never reaches what the card holds), the
		// double rule dark and plainly double (a narrow card with little padding takes it a little closer to the edge)
		const float Mn = FMath::Min(R.W, R.H);
		const float N = Radius < 0.0f ? FMath::Min(L.Notch, FMath::Max(4.0f, Mn * 0.1f)) : FMath::Min(Rd, L.Notch);
		for (FWbShadowLayer Layer : (bLift ? L.ShadowLift : L.Shadow)) { Layer.C = Layer.C.MulA(Alpha); Shadow(R, Layer, N * 0.5f); }
		const int32 Rules = Mn >= 56.0f ? 2 : Mn >= 30.0f ? 1 : 0;
		const bool bTight = Mn < 100.0f;
		Ticket(R, L.Card, N, L.Edge, Rules, Alpha, Rules == 1 ? 2.5f : bTight ? 2.2f : -1.0f, Rules == 1 ? 0.5f : -1.0f, nullptr, bTight ? 2.0f : -1.0f);
		Paper(R.Inset(1.0f), Alpha);
		return;
	}
	for (FWbShadowLayer Layer : (bLift ? L.ShadowLift : L.Shadow)) { Layer.C = Layer.C.MulA(Alpha); Shadow(R, Layer, Rd); }
	Fill(R, L.Card.MulA(Alpha), Rd);
	Stroke(R, L.Edge.MulA(Alpha), Rd, 1.0f);
	const float Px1 = 1.0f / FMath::Max(Scale, 0.01f);
	Stroke(R.Inset(Px1), L.EdgeIn.MulA(Alpha), FMath::Max(0.0f, Rd - Px1), 1.0f);
	if (GWbTicket && R.W >= 24.0f) { Stroke(R.Inset(2.5f), L.Rule.WithA(0.24f * Alpha), FMath::Max(0.0f, Rd - 2.5f), 1.0f); }     // ticket: a printed ring
}

void FWbDraw::Well(const FWbRect& R, EWbLook S, float Radius)
{
	BeginControl(R);
	const float Rd = Radius < 0.0f ? L.RadiusWell : Radius;
	const float Px1 = 1.0f / FMath::Max(Scale, 0.01f);
	// ui-alive: the hover and the press ease in and out (the control's springs) instead of switching
	const bool bEase = bCtlOn && M.bOn && (S == EWbLook::Normal || S == EWbLook::Hover || S == EWbLook::Pressed);
	const float Hv = bEase ? Ctl.Hover : S == EWbLook::Hover ? 1.0f : 0.0f;
	const float Pr = bEase ? Ctl.Press : S == EWbLook::Pressed ? 1.0f : 0.0f;
	FWbCol Fc = S == EWbLook::Active ? L.WellActive : S == EWbLook::Locked ? L.Well.MulA(0.55f) : FWbCol::Mix(FWbCol::Mix(L.Well, L.WellHover, Hv), L.WellPress, Pr);
	// a small crafted tile on the card: a faint short shadow under it (the mock-up's wells), not under a pressed one;
	// a lifted one throws a longer, softer shadow
	if (S != EWbLook::Locked && Pr < 1.0f)
	{
		for (const FWbShadowLayer& Layer : L.ShadowTight) { Shadow(R, FWbShadowLayer{ Layer.X, Layer.Y + 1.5f * Hv, Layer.Blur + 3.0f * Hv, Layer.C.MulA(0.7f * (1.0f - Pr)) }, Rd); }
		if (Hv > 0.0f) { Shadow(R, FWbShadowLayer{ 0.0f, 3.0f, 9.0f, FWbCol::Hex(0x3C2A14, 0.16f * Hv * (1.0f - Pr)) }, Rd); }
	}
	if (GWbTicket)
	{
		// ticket: a small luggage label: lighter card, the tiny corner cut, a hair-thin edge and a hair-thin printed frame
		// inside it; the grain; an eyelet at the top where the caller asks (the stock tray)
		const float Fa = S == EWbLook::Locked ? 0.6f : 1.0f;
		Ticket(R, Fc, FMath::Min(L.NotchWell, FMath::Min(R.W, R.H) * 0.1f), L.WellEdge.MulA((S == EWbLook::Locked ? 0.6f : 1.0f + 0.5f * Hv)), FMath::Min(R.W, R.H) >= 22.0f ? 1 : 0, 1.0f, 2.5f, L.FrameA * Fa);
		Paper(R.Inset(1.0f), 0.8f);
		if (Pr > 0.0f) { Fill(R.Inset(1.0f), L.Rule.WithA(0.05f * Pr)); }
		if (bEyelet) { Eyelet(R.X + R.W * 0.5f, R.Y + 5.5f, 2.4f, Fa); }
		EndControl();
		return;
	}
	Fill(R, Fc, Rd);
	// slightly recessed: a soft darker line along the top inside, the edge all round
	if (Hv < 1.0f) { Fill(FWbRect(R.X + Rd * 0.5f, R.Y + Px1, R.W - Rd, Px1), L.WellEdge.MulA((0.8f + 0.6f * Pr) * (1.0f - Hv))); }
	Stroke(R, S == EWbLook::Locked ? L.WellEdge.MulA(0.6f) : L.WellEdge.MulA(1.0f + 0.5f * Hv), Rd, 1.0f);
	EndControl();
}

void FWbDraw::PictureOr(FName Pic, FName FallbackIcon, const FWbRect& R, bool bDimmed, float Alpha)
{
	if (!Pic.IsNone() && FWbUiPictures::Get().Has(Pic))
	{
		// dimmed (locked): art-icons' grey variant, brought down a little so the thing stays recognisable
		Picture(Pic, R, bDimmed ? FWbCol(0.64f, 0.64f, 0.64f, Alpha) : FWbCol(1.0f, 1.0f, 1.0f, Alpha), bDimmed);
		return;
	}
	const FName Ic = !FallbackIcon.IsNone() ? FallbackIcon : Pic;
	if (Ic.IsNone() || !Icons || !Icons->Has(Ic)) { return; }
	// a symbol in place of a picture: bold and dark, as the mock-up's (the cross, the tree)
	const float S = FMath::RoundToFloat(FMath::Min(R.W, R.H) * 0.5f);
	IconBold(Ic, R.X + (R.W - S) * 0.5f, R.Y + (R.H - S) * 0.5f, S, (bDimmed ? L.Ink3 : L.Ink).MulA(Alpha));
}

void FWbDraw::IconBold(FName Name, float X, float Y, float Size, const FWbCol& C, float WeightPx)
{
	// the icon set's strokes are thin: the same mask a little offset round itself reads as a heavier weight
	const float O = WeightPx / FMath::Max(Scale, 0.01f);
	Icon(Name, X - O, Y, Size, C);
	Icon(Name, X + O, Y, Size, C);
	Icon(Name, X, Y - O, Size, C);
	Icon(Name, X, Y + O, Size, C);
}

void FWbDraw::WakePicture(FName Pic, FName FallbackIcon, const FWbRect& Pr, const FWbRect& WellR, bool bLocked)
{
	// ui-alive: a picture wakes under the pointer: it grows a little, a light crosses it once, and art-age's loop for
	// it plays when the atlas has one. While it grows it is the resting picture stretched; grown, it is made at that
	// size, so it is crisp at rest in both states.
	const bool bWake = bCtlOn && M.bOn && !bLocked && Ctl.Hover > 0.0f;
	if (!bWake) { PictureOr(Pic, FallbackIcon, Pr, bLocked); return; }
	const FName Shown = WbLoopFrame(Pic, M.Since(Ctl.Key ^ KWake));
	const float Grow = 0.06f;
	if (Ctl.Hover < 1.0f)
	{
		PushXf(FVector2f(0.0f, 0.0f), 1.0f + Grow * Ctl.Hover, FVector2f(Pr.X + Pr.W * 0.5f, Pr.Y + Pr.H * 0.5f), 1.0f);
		// the pointer has gone: the loop's frame fades back into the still while the picture settles
		if (!Ctl.bOver && Shown != Pic) { PictureOr(Pic, FallbackIcon, Pr, false); PictureOr(Shown, FallbackIcon, Pr, false, Ctl.Hover); }
		else { PictureOr(Shown, FallbackIcon, Pr, false); }
		PopXf();
	}
	else { PictureOr(Shown, FallbackIcon, Pr.Inset(-Pr.W * Grow * 0.5f, -Pr.H * Grow * 0.5f, -Pr.W * Grow * 0.5f, -Pr.H * Grow * 0.5f), false); }
	const float G = M.Shot(Ctl.Key ^ KWake, 420.0f);
	if (G < 1.0f) { Glint(WellR.Inset(2.0f), G, 0.3f); }
}

void FWbDraw::PictureButton(const FWbRect& R, FName Pic, EWbLook S, float Pulse, FName FallbackIcon)
{
	if (Pulse > 0.0f)
	{
		for (FWbShadowLayer Layer : L.PulseGlow) { Layer.C = Layer.C.MulA(Pulse); Shadow(R, Layer, L.RadiusWell); }
		Stroke(R.Inset(-2.0f), L.Accent.MulA(0.25f + 0.55f * Pulse), L.RadiusWell + 2.0f, 1.5f, false);
	}
	BeginControl(R);
	Well(R, S);
	const float In = FMath::Max(2.0f, FMath::RoundToFloat(R.W * 0.035f));     // the models fill their squares (art-icons)
	WakePicture(Pic, FallbackIcon, R.Inset(In), R, S == EWbLook::Locked);
	if (S == EWbLook::Locked)
	{
		// the picture greyed but recognisable; a small padlock in the corner (the mock-up's tray)
		if (!FWbUiPictures::Get().Has(Pic)) { Fill(R, L.Locked, L.RadiusWell); }
		const float Ps = FMath::RoundToFloat(R.W * 0.2f);
		Padlock(R.R() - Ps * 0.75f - 3.0f, R.B() - Ps * 0.75f - 3.0f, Ps);
	}
	if (S == EWbLook::Active && !bNoActiveLine) { Fill(FWbRect(R.X + 5.0f, R.B() - 3.0f, R.W - 10.0f, GWbTicket ? 2.0f : 3.0f), L.Accent, GWbTicket ? 0.0f : 1.5f); }     // ticket: an ink underline, square
	EndControl();
}

void FWbDraw::Tile(const FWbRect& R, FName Pic, EWbLook S, const TArray<FWbChipPart>& Cost, float Pulse, FName FallbackIcon)
{
	if (Pulse > 0.0f)
	{
		for (FWbShadowLayer Layer : L.PulseGlow) { Layer.C = Layer.C.MulA(Pulse); Shadow(R, Layer, L.RadiusWell); }
		Stroke(R.Inset(-2.0f), L.Accent.MulA(0.25f + 0.55f * Pulse), L.RadiusWell + 2.0f, 1.5f, false);
	}
	BeginControl(R);
	Well(R, S);
	const bool bCost = Cost.Num() > 0;
	const float PicH = bCost ? FMath::Min(L.TilePic * R.H / L.TileH, R.H - 26.0f) : R.H;
	const FWbRect Pr(R.X + 3.0f, R.Y + 3.0f, R.W - 6.0f, PicH - 5.0f);     // the pictures fill their squares (art-icons)
	WakePicture(Pic, FallbackIcon, Pr, FWbRect(R.X, R.Y, R.W, PicH), S == EWbLook::Locked);
	if (bCost)
	{
		const float Px1 = 1.0f / FMath::Max(Scale, 0.01f);
		if (GWbTicket) { Leader(R.X + 8.0f, R.R() - 8.0f, R.Y + PicH); } else { Fill(FWbRect(R.X + 8.0f, R.Y + PicH, R.W - 16.0f, Px1), L.Divider); }
		const float Ch = FMath::Min(20.0f, R.B() - (R.Y + PicH) - 4.0f);
		const float Cw = ChipsW(Ch, Cost, EWbChip::Flat);
		Chips(R.X + (R.W - Cw) * 0.5f, R.Y + PicH + (R.B() - (R.Y + PicH) - Ch) * 0.5f, Ch, Cost, EWbChip::Flat, S == EWbLook::Locked ? 0.5f : 1.0f);
	}
	if (S == EWbLook::Locked)
	{
		if (!FWbUiPictures::Get().Has(Pic)) { Fill(R, L.Locked, L.RadiusWell); }
		const float Ps = FMath::RoundToFloat(FMath::Min(Pr.W, Pr.H) * 0.16f);
		Padlock(Pr.R() - Ps * 0.75f - 2.0f, Pr.B() - Ps * 0.75f - 2.0f, Ps);
	}
	if (S == EWbLook::Active) { Fill(FWbRect(R.X + 6.0f, R.B() - 3.0f, R.W - 12.0f, GWbTicket ? 2.0f : 3.0f), L.Accent, GWbTicket ? 0.0f : 1.5f); }
	EndControl();
}

namespace
{
	struct FWbChipMetrics { float Pad, PadR, Pic, Gap, Font, Between; };
	FWbChipMetrics WbChipMetrics(const FWbLook& L, float H, EWbChip Style)
	{
		switch (Style)
		{
		case EWbChip::Card: return { H * 0.2f, H * 0.3f, H * 0.74f, H * 0.14f, L.FsStock * H / FMath::Max(L.ChipH, 1.0f), L.ChipGap };
		case EWbChip::Small: return { 6.0f, 8.0f, H, 3.0f, FMath::Clamp(H * 0.62f, 11.0f, 16.0f), 10.0f };
		default: return { 0.0f, 0.0f, H, 3.0f, FMath::Clamp(H * 0.62f, 11.0f, 16.0f), 10.0f };
		}
	}
}

float FWbDraw::ChipsW(float H, const TArray<FWbChipPart>& Parts, EWbChip Style) const
{
	const FWbChipMetrics Cm = WbChipMetrics(L, H, Style);
	const FWbFont F = L.Number(Cm.Font);
	float W = 0.0f;
	for (int32 i = 0; i < Parts.Num(); ++i)
	{
		const FWbChipPart& P = Parts[i];
		if (i > 0) { W += Cm.Between; }
		if (P.Text.IsEmpty()) { W += Style == EWbChip::Card ? H * 1.8f : Cm.Pic; continue; }     // the dimmed chip with a padlock
		const float Tw = TextW(P.Text, F);
		W += (Style == EWbChip::Card ? Cm.Pad + Cm.PadR : 0.0f) + (P.Picture.IsNone() ? 0.0f : Cm.Pic + Cm.Gap) + Tw;
	}
	if (Style == EWbChip::Small && Parts.Num() > 0) { W += Cm.Pad + Cm.PadR; }
	return W;
}

float FWbDraw::Chips(float X, float Y, float H, const TArray<FWbChipPart>& Parts, EWbChip Style, float Alpha)
{
	const FWbChipMetrics Cm = WbChipMetrics(L, H, Style);
	const FWbFont F = L.Number(Cm.Font);
	const float X0 = X;
	if (Style == EWbChip::Small && Parts.Num() > 0)
	{
		const float W = ChipsW(H, Parts, Style);
		const FWbRect R(X, Y - 3.0f, W, H + 6.0f);
		for (FWbShadowLayer Layer : L.Shadow) { Layer.C = Layer.C.MulA(Alpha); Shadow(R, Layer, 4.0f); }
		if (GWbTicket) { Ticket(R, L.CardSolid, 3.0f, L.Edge, 0, Alpha); Paper(R.Inset(1.0f), Alpha); }     // ticket: a slip of card
		else
		{
			Fill(R, L.CardSolid.MulA(Alpha), 4.0f);
			Stroke(R, L.Edge.MulA(Alpha), 4.0f, 1.0f);
		}
		X += Cm.Pad;
	}
	for (int32 i = 0; i < Parts.Num(); ++i)
	{
		const FWbChipPart& P = Parts[i];
		if (i > 0) { X += Cm.Between; }
		if (P.Text.IsEmpty())
		{
			// the next good: a dimmed chip with a padlock and no number
			const float W = Style == EWbChip::Card ? H * 1.8f : Cm.Pic;
			const FWbRect R(X, Y, W, H);
			if (Style == EWbChip::Card)
			{
				// pale and a little greyer than a chip in play (the mock-up's dimmed chip), still a card
				for (FWbShadowLayer Layer : L.Shadow) { Layer.C = Layer.C.MulA(0.6f * Alpha); Shadow(R, Layer, L.Radius); }
				if (GWbTicket) { Ticket(R, FWbCol::Mix(L.Card, L.Ink3, 0.16f), L.Notch, L.Edge.MulA(0.8f), 1, 0.9f * Alpha, 2.5f, 0.2f); }
				else
				{
					Fill(R, L.Card.MulA(0.9f * Alpha), L.Radius);
					Fill(R, FWbCol(L.Ink3.R, L.Ink3.G, L.Ink3.B, 0.16f * Alpha), L.Radius);
					Stroke(R, L.Edge.MulA(0.8f * Alpha), L.Radius, 1.0f);
				}
			}
			const float Ls = FMath::RoundToFloat(H * (Style == EWbChip::Card ? 0.5f : 0.7f));
			Icon(FName(TEXT("lock")), R.X + (W - Ls) * 0.5f, R.Y + (H - Ls) * 0.5f, Ls, L.Ink2.MulA(0.8f * Alpha));
			X += W;
			continue;
		}
		const float Tw = TextW(P.Text, F);
		const float W = (Style == EWbChip::Card ? Cm.Pad + Cm.PadR : 0.0f) + (P.Picture.IsNone() ? 0.0f : Cm.Pic + Cm.Gap) + Tw;
		if (Style == EWbChip::Card) { Card(FWbRect(X, Y, W, H), -1.0f, false, Alpha); }
		float Cx = X + (Style == EWbChip::Card ? Cm.Pad : 0.0f);
		if (!P.Picture.IsNone())
		{
			PictureOr(P.Picture, NAME_None, FWbRect(Cx, Y + (H - Cm.Pic) * 0.5f, Cm.Pic, Cm.Pic), false, Alpha);
			Cx += Cm.Pic + Cm.Gap;
		}
		TextBox(Cx, Y, H, P.Text, F, (P.bShort ? L.Neg : L.Ink).MulA(Alpha));
		X += W;
	}
	return X - X0 + (Style == EWbChip::Small && Parts.Num() > 0 ? Cm.PadR : 0.0f);
}

void FWbDraw::RoundButton(const FWbRect& R, FName IconName, EWbLook S, const FWbCol* Ink)
{
	BeginControl(R);
	const float Rd = R.W * 0.5f;
	// ui-alive: the hover and the press ease (the control's springs); a lifted button's shadow grows
	const bool bEase = bCtlOn && M.bOn;
	const float Hv = bEase ? Ctl.Hover : S == EWbLook::Hover ? 1.0f : 0.0f;
	const float Pr = bEase ? Ctl.Press : S == EWbLook::Pressed ? 1.0f : 0.0f;
	// a short tight shadow (they sit inside a card; the card's own shadow made a grey halo round each)
	for (const FWbShadowLayer& Layer : L.ShadowTight) { Shadow(R, FWbShadowLayer{ Layer.X, Layer.Y + 1.5f * Hv, Layer.Blur + 2.5f * Hv, Layer.C.MulA(1.0f - 0.6f * Pr) }, Rd); }
	Fill(R, FWbCol::Mix(L.CardSolid, L.WellHover, Hv), Rd);
	Stroke(R, L.Edge.MulA(1.0f + 0.4f * Hv), Rd, 1.0f);
	if (Pr > 0.0f) { Fill(R.Inset(1.0f), L.WellPress.MulA(Pr), Rd - 1.0f); }
	if (GWbTicket && R.W >= 20.0f) { Stroke(R.Inset(2.5f), L.Rule.WithA(0.26f), Rd - 2.5f, 1.0f); }     // ticket: a printed ring inside
	if (S == EWbLook::Active) { Fill(R.Inset(1.0f), L.AccentWash, Rd - 1.0f); Stroke(R, L.Accent.MulA(0.7f), Rd, 1.5f, false); }
	const float Is = FMath::RoundToFloat(R.W * 0.46f);
	const FWbCol C = Ink ? *Ink : S == EWbLook::Active ? L.Accent : S == EWbLook::Locked ? L.Ink3 : L.Ink;
	IconBold(IconName, R.X + (R.W - Is) * 0.5f, R.Y + (R.H - Is) * 0.5f, Is, C);
	EndControl();
}

void FWbDraw::RoundPicture(const FWbRect& R, FName Pic, EWbLook S, bool bNew, bool bAlert, float Alpha, FName FallbackIcon)
{
	BeginControl(R);
	const float Rd = R.W * 0.5f;
	const bool bEase = bCtlOn && M.bOn;
	const float Hv = bEase ? Ctl.Hover : S == EWbLook::Hover ? 1.0f : 0.0f;
	const float Pr = bEase ? Ctl.Press : S == EWbLook::Pressed ? 1.0f : 0.0f;
	Card(R, Rd, Hv > 0.5f, Alpha);
	if (Hv > 0.0f) { Fill(R.Inset(1.0f), L.WellHover.MulA(0.6f * Alpha * Hv), Rd - 1.0f); }
	if (Pr > 0.0f) { Fill(R.Inset(1.0f), L.WellPress.MulA(Alpha * Pr), Rd - 1.0f); }
	PictureOr(Pic, FallbackIcon, R.Inset(R.W * 0.17f), S == EWbLook::Locked, Alpha);
	const float Dr = FMath::RoundToFloat(R.W * 0.12f);
	const float Dx = R.R() - R.W * 0.13f, Dy = R.Y + R.W * 0.13f;
	if (bAlert) { TroubleMark(Dx, Dy, Dr, Alpha); }
	else if (bNew) { NewDot(Dx, Dy, Dr, Alpha); }
	EndControl();
}

void FWbDraw::Progress(const FWbRect& R, float T, float Alpha, uint64 Key)
{
	const float Tc = FMath::Clamp(T, 0.0f, 1.0f);
	const bool bLive = Key != 0 && M.bOn;
	float Shown = Tc, Done = 1.0f;
	FWbRect Rr = R;
	if (bLive)
	{
		// ui-alive: the teal part eases to its value (from empty when first shown); a light runs along it when it
		// grows; when it fills it swells once and flashes
		const float Was = M.Last(Key ^ KWas, Tc);
		if (Tc > Was + 1e-4f)
		{
			M.Fire(Key ^ KGlint);
			if (Tc >= 1.0f) { M.Fire(Key ^ KDone); }
		}
		Shown = M.From(Key, 0.0f, Tc, 60.0f);
		Done = M.Shot(Key ^ KDone, 520.0f);
		if (Done < 1.0f) { const float Sw = WbEase::Bump(Done) * 0.3f; Rr = FWbRect(R.X, R.Y - R.H * Sw, R.W, R.H * (1.0f + 2.0f * Sw)); }
	}
	float Rd = Rr.H * 0.5f;
	FWbRect Fr(Rr.X, Rr.Y, FMath::Max(Rr.H, Rr.W * Shown), Rr.H);
	if (GWbTicket)
	{
		// ticket: a thin ruled track (a hair-thin printed frame) filled with ink, square at its ends
		Fill(Rr, L.Trough.MulA(Alpha));
		Stroke(Rr, L.Rule.WithA(0.5f * Alpha), 0.0f, 1.0f);
		if (Shown <= 0.0f) { return; }
		const FWbRect In = Rr.Inset(FMath::Min(2.0f, Rr.H * 0.22f));
		Fr = FWbRect(In.X, In.Y, FMath::Max(1.0f, In.W * Shown), In.H);
		Rd = 0.0f;
	}
	else
	{
		Fill(Rr, L.Trough.MulA(Alpha), Rd);
		if (Shown <= 0.0f) { return; }
	}
	if (bLive && Done < 1.0f) { Shadow(Fr, FWbShadowLayer{ 0.0f, 0.0f, 9.0f, L.Accent.MulA(0.7f * WbEase::Bump(Done) * Alpha) }, 0.0f); }
	Fill(Fr, L.Accent.MulA(Alpha), Rd);
	if (bLive)
	{
		if (Done < 1.0f) { Fill(Fr, FWbCol(1.0f, 1.0f, 0.96f, 0.4f * (1.0f - Done) * Alpha), Rd); }
		Glint(FWbRect(Fr.X + Rd * 0.5f, Fr.Y + 0.5f, Fr.W - Rd, Fr.H - 1.0f), M.Shot(Key ^ KGlint, 620.0f), 0.65f * Alpha);
	}
}

void FWbDraw::Padlock(float Cx, float Cy, float Size, float Alpha)
{
	const float D = Size * 1.5f;
	if (bCtlOn && M.bOn)
	{
		// ui-alive: a locked thing pressed shakes its padlock once (FWbHud::Mouse fires it)
		const float T = M.Since(ShakeKey(Ctl.Key)) / 0.38f;
		if (T < 1.0f) { Cx += 4.5f * FMath::Sin(T * 2.0f * PI * 3.0f) * FMath::Square(1.0f - T); }
	}
	Fill(FWbRect(Cx - D * 0.5f, Cy - D * 0.5f, D, D), L.CardSolid.MulA(0.9f * Alpha), D * 0.5f);
	Stroke(FWbRect(Cx - D * 0.5f, Cy - D * 0.5f, D, D), L.Edge.MulA(0.7f * Alpha), D * 0.5f, 1.0f);
	IconBold(FName(TEXT("lock")), Cx - Size * 0.5f, Cy - Size * 0.5f, Size, L.Ink.MulA(Alpha), 0.4f);
}

void FWbDraw::NewDot(float Cx, float Cy, float Radius, float Alpha)
{
	const float Ring = FMath::Max(1.5f, Radius * 0.25f);
	Fill(FWbRect(Cx - Radius - Ring, Cy - Radius - Ring, 2.0f * (Radius + Ring), 2.0f * (Radius + Ring)), L.CardSolid.MulA(Alpha), Radius + Ring);
	Fill(FWbRect(Cx - Radius, Cy - Radius, 2.0f * Radius, 2.0f * Radius), L.Accent.MulA(Alpha), Radius);
}

void FWbDraw::Divider(float X, float Y, float H)
{
	if (GWbTicket && (GWbTicketDbg & 2)) { return; }
	if (GWbTicket && H > 2.0f)
	{
		// ticket: a column of fine dots, as a timetable divides its columns
		FCmd& Cmd = Add(EType::Dots);
		Cmd.R = FWbRect(X, Y, 0.0f, H); Cmd.C = L.Rule.WithA(L.LeaderA);
		Cmd.P0 = FMath::RoundToFloat(2.4f * Scale); Cmd.P1 = 1.0f;
		return;
	}
	Fill(FWbRect(X, Y, 1.0f / FMath::Max(Scale, 0.01f), H), L.Divider);
}

void FWbDraw::NameTip(const FWbRect& Anchor, const FString& Name, const FString& Key, bool bAbove, float ScreenW, float ScreenH)
{
	if (Name.IsEmpty()) { return; }
	const FWbFont Fn = L.Name(), Fk = L.Key();
	const float Nw = TextW(Name, Fn);
	const float Kw = Key.IsEmpty() ? 0.0f : FMath::Max(16.0f, TextW(Key, Fk) + 8.0f);
	const float W = 10.0f + Nw + (Kw > 0.0f ? 8.0f + Kw : 0.0f) + 10.0f, H = 26.0f;
	const float X = FMath::Clamp(Anchor.X + Anchor.W * 0.5f - W * 0.5f, 6.0f, ScreenW - W - 6.0f);
	const float Y = bAbove ? FMath::Max(6.0f, Anchor.Y - H - 8.0f) : FMath::Min(ScreenH - H - 6.0f, Anchor.B() + 8.0f);
	const FWbRect R(X, Y, W, H);
	for (const FWbShadowLayer& Layer : L.ShadowLift) { Shadow(R, Layer, 5.0f); }
	if (GWbTicket) { Ticket(R, L.CardSolid, 3.5f, L.Edge, 0); Paper(R.Inset(1.0f)); }     // ticket: a slip of card
	else
	{
		Fill(R, L.CardSolid, 5.0f);
		Stroke(R, L.Edge, 5.0f, 1.0f);
	}
	TextBox(X + 10.0f, Y, H, Name, Fn, L.Ink);
	if (Kw > 0.0f)
	{
		const FWbRect K(X + 10.0f + Nw + 8.0f, Y + 5.0f, Kw, H - 10.0f);
		if (GWbTicket) { Stroke(K, L.Rule.WithA(0.45f), 0.0f, 1.0f); }     // ticket: the key in a small printed box
		else
		{
			Fill(K, L.Trough, 3.0f);
			Stroke(K, L.Edge.MulA(0.7f), 3.0f, 1.0f);
		}
		TextBox(K.X, K.Y, K.H, Key, Fk, L.Ink2, K.W, 0.5f);
	}
}
