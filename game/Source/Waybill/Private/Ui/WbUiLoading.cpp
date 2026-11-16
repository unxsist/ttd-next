// The loading screen the movie player draws on its own Slate thread while a level loads (OpenLevel, BeginPlay): it
// keeps moving while the game thread is blocked. Its twin, drawn by the interface every frame once the level is in and
// the world still builds, is FWbUi::DrawLoading (WbUiScreens.cpp). Both read FWbLoading and are laid out alike, so the
// hand-over from one to the other is not seen. Quality pass, item 2: never black, never frozen.
#include "WbLoading.h"
#include "Ui/WbUiCore.h"

#include "Brushes/SlateDynamicImageBrush.h"
#include "Fonts/CompositeFont.h"
#include "Fonts/SlateFontInfo.h"
#include "Framework/Application/SlateApplication.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Misc/FileHelper.h"
#include "Modules/ModuleManager.h"
#include "MoviePlayer.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Widgets/SLeafWidget.h"

namespace
{
	/** The colours of the dark theme, read once from the tokens (the loading screen has no theme of its own). */
	struct FWbLoadingLook
	{
		FLinearColor Ground, Scrim, Text, Text2, Text3, Accent, Track, Glow;
		bool bLoaded = false;
	};
	FWbLoadingLook GLook;
	TSharedPtr<FStandaloneCompositeFont> GLoadingFont;

	void LoadLook()
	{
		if (GLook.bLoaded) { return; }
		FWbUiTheme Theme;
		FString Error;
		const bool bOk = Theme.Load(Error);
		if (bOk) { Theme.SetTheme(TEXT("dark")); }
		auto L = [&](const TCHAR* Name, uint32 Fallback, float A) { return WbToLinear(bOk ? Theme.C(Name) : FWbCol::Hex(Fallback, A)); };
		GLook.Ground = L(TEXT("pane-flat"), 0x12151B, 1.0f);
		GLook.Scrim = WbToLinear(FWbCol::Hex(0x05070A, 0.42f));
		GLook.Text = L(TEXT("text"), 0xF1F3F6, 1.0f);
		GLook.Text2 = L(TEXT("text-2"), 0xA9B1BC, 1.0f);
		GLook.Text3 = L(TEXT("text-3"), 0x727B88, 1.0f);
		GLook.Accent = L(TEXT("accent"), 0xFFB224, 1.0f);
		GLook.Track = WbToLinear(FWbCol::Hex(0xFFFFFF, 0.16f));
		GLook.Glow = L(TEXT("accent-hi"), 0xFFC65C, 1.0f);
		GLook.bLoaded = true;
		if (!GLoadingFont.IsValid())
		{
			TSharedRef<FStandaloneCompositeFont> F = MakeShared<FStandaloneCompositeFont>();
			const FString Dir = FWbUiTheme::Dir() / TEXT("Fonts");
			F->DefaultTypeface.AppendFont(TEXT("Regular"), Dir / TEXT("Barlow-Regular.ttf"), EFontHinting::AutoLight, EFontLoadingPolicy::LazyLoad);
			F->DefaultTypeface.AppendFont(TEXT("SemiBold"), Dir / TEXT("Barlow-SemiBold.ttf"), EFontHinting::AutoLight, EFontLoadingPolicy::LazyLoad);
			F->DefaultTypeface.AppendFont(TEXT("TightSemiBold"), Dir / TEXT("BarlowSemiCondensed-SemiBold.ttf"), EFontHinting::AutoLight, EFontLoadingPolicy::LazyLoad);
			GLoadingFont = F;
		}
	}

	/** A picture from disk as a brush the loading thread can draw (decoded here, on the game thread). */
	TSharedPtr<FSlateDynamicImageBrush> LoadPicture(const FString& Path)
	{
		if (Path.IsEmpty()) { return nullptr; }
		TArray<uint8> Bytes;
		if (!FFileHelper::LoadFileToArray(Bytes, *Path)) { return nullptr; }
		IImageWrapperModule& Wrappers = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
		const EImageFormat Format = Wrappers.DetectImageFormat(Bytes.GetData(), Bytes.Num());
		if (Format == EImageFormat::Invalid) { return nullptr; }
		TSharedPtr<IImageWrapper> W = Wrappers.CreateImageWrapper(Format);
		TArray<uint8> Bgra;
		if (!W.IsValid() || !W->SetCompressed(Bytes.GetData(), Bytes.Num()) || !W->GetRaw(ERGBFormat::BGRA, 8, Bgra)) { return nullptr; }
		static int32 Serial = 0;
		return FSlateDynamicImageBrush::CreateWithImageData(FName(*FString::Printf(TEXT("WbLoadingPicture%d"), ++Serial)), FVector2f(float(W->GetWidth()), float(W->GetHeight())), Bgra);
	}
}

/** Paints itself from FWbLoading every frame: the picture (or the ground colour), the name of what is coming, the stage,
 *  a bar that fills with the load and a light that runs along it always, so the screen is never still. */
class SWbLoadingScreen : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SWbLoadingScreen) {}
	SLATE_END_ARGS()

	void Construct(const FArguments&, TSharedPtr<FSlateDynamicImageBrush> InPicture)
	{
		Picture = InPicture;
		White = FCoreStyle::Get().GetBrush(TEXT("GenericWhiteBox"));
		Born = FPlatformTime::Seconds();
	}

	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(1920.0, 1080.0); }

	virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geo, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
	{
		const FWbLoading::FView V = FWbLoading::Read();
		const FVector2f Size = Geo.GetLocalSize();
		const float S = FMath::Max(Size.Y / 1440.0f, 0.75f);        // the interface's automatic scale (design system 4.3)
		const double Now = FPlatformTime::Seconds();
		auto Box = [&](float X, float Y, float W, float H, const FLinearColor& C, int32 L)
		{
			FSlateDrawElement::MakeBox(Out, L, Geo.ToPaintGeometry(FVector2f(W, H), FSlateLayoutTransform(FVector2f(X, Y))), White, ESlateDrawEffect::None, C);
		};
		auto Text = [&](float X, float Top, const FString& Str, const TCHAR* Face, float Px, float Spacing, const FLinearColor& C, int32 L)
		{
			FSlateFontInfo F(GLoadingFont, Px * S * 72.0f / 96.0f, FName(Face));
			F.LetterSpacing = int32(Spacing * 1000.0f);
			if (F.LetterSpacing == 0) { F.LetterSpacing = 1; }      // keeps Barlow's GPOS kerning on (WbUiCore.cpp)
			// a soft dark copy one pixel down: the words stay readable over a bright field
			FSlateDrawElement::MakeText(Out, L, Geo.ToPaintGeometry(FVector2f(Size.X, Px * S * 1.6f), FSlateLayoutTransform(FVector2f(X, Top + FMath::Max(1.0f, S)))), Str, F, ESlateDrawEffect::None, FLinearColor(0.0f, 0.0f, 0.0f, 0.55f * C.A));
			FSlateDrawElement::MakeText(Out, L + 1, Geo.ToPaintGeometry(FVector2f(Size.X, Px * S * 1.6f), FSlateLayoutTransform(FVector2f(X, Top))), Str, F, ESlateDrawEffect::None, C);
		};
		// The picture fills the screen (cropped, never stretched), quietened by the scrim; without one the ground colour.
		Box(0, 0, Size.X, Size.Y, GLook.Ground, Layer);
		if (Picture.IsValid())
		{
			const FVector2f Img = Picture->GetImageSize();
			const float K = FMath::Max(Size.X / FMath::Max(Img.X, 1.0f), Size.Y / FMath::Max(Img.Y, 1.0f));
			const FVector2f Drawn = Img * K;
			// A slow drift (2 % over half a minute) so even a long wait is not a still.
			const float Drift = 1.0f + 0.02f * FMath::Min(float(Now - Born) / 30.0f, 1.0f);
			const FVector2f D2 = Drawn * Drift;
			FSlateDrawElement::MakeBox(Out, Layer + 1, Geo.ToPaintGeometry(D2, FSlateLayoutTransform((Size - D2) * 0.5f)), Picture.Get(), ESlateDrawEffect::None, FLinearColor::White);
			Box(0, 0, Size.X, Size.Y, GLook.Scrim, Layer + 2);
		}
		// Bottom left, on the interface's margins: the caption, what is coming, the stage, and the bar.
		const float X = FMath::RoundToFloat(64.0f * S);
		const float BarW = FMath::RoundToFloat(420.0f * S), BarH = FMath::Max(FMath::RoundToFloat(4.0f * S), 2.0f);
		const float BarY = FMath::RoundToFloat(Size.Y - 72.0f * S);
		const FString Caption = V.Caption.IsEmpty() ? FString(TEXT("LOADING")) : V.Caption;
		Text(X, BarY - 108.0f * S, Caption, TEXT("TightSemiBold"), 12.0f, 0.14f, GLook.Text2, Layer + 3);
		Text(X, BarY - 88.0f * S, V.What.IsEmpty() ? FString(TEXT("Freightbound")) : V.What, TEXT("SemiBold"), 28.0f, 0.0f, GLook.Text, Layer + 3);
		if (!V.Stage.IsEmpty()) { Text(X, BarY - 36.0f * S, V.Stage, TEXT("Regular"), 14.0f, 0.0f, GLook.Text, Layer + 3); }
		Box(X, BarY, BarW, BarH, GLook.Track, Layer + 3);
		// The fill eases towards the reported share; before any share is known a short light shuttles along the track.
		const float Target = V.bStepped ? FMath::Clamp(V.Fraction, 0.0f, 1.0f) : 0.0f;
		Shown = Shown + (Target - Shown) * FMath::Clamp(float(Now - LastPaint) * 6.0f, 0.0f, 1.0f);
		LastPaint = Now;
		const float FillW = FMath::RoundToFloat(BarW * Shown);
		if (FillW > 0.5f) { Box(X, BarY, FillW, BarH, GLook.Accent, Layer + 4); }
		const float Run = 48.0f * S, U = float(FMath::Fmod(Now - Born, 1.6) / 1.6);
		const float Span = FillW > Run * 2.0f ? FillW : BarW;
		const float RunX = X + (Span - Run) * (0.5f - 0.5f * FMath::Cos(U * 2.0f * PI));
		Box(RunX, BarY, Run, BarH, FillW > Run * 2.0f ? GLook.Glow : GLook.Accent, Layer + 5);
		return Layer + 7;
	}

	virtual bool ComputeVolatility() const override { return true; }

private:
	TSharedPtr<FSlateDynamicImageBrush> Picture;
	const FSlateBrush* White = nullptr;
	double Born = 0.0;
	mutable float Shown = 0.0f;
	mutable double LastPaint = 0.0;
};

void FWbLoading::SetupScreen()
{
	if (!IsMoviePlayerEnabled() || !FSlateApplication::IsInitialized() || IsRunningCommandlet()) { return; }
	LoadLook();
	FLoadingScreenAttributes A;
	A.WidgetLoadingScreen = SNew(SWbLoadingScreen, LoadPicture(Read().Picture));
	A.bAutoCompleteWhenLoadingCompletes = true;      // the level is in: the interface's own curtain takes over (DrawLoading)
	A.bMoviesAreSkippable = false;
	A.bWaitForManualStop = false;
	A.bAllowEngineTick = false;
	A.MinimumLoadingScreenDisplayTime = 0.0f;
	GetMoviePlayer()->SetupLoadingScreen(A);
}
