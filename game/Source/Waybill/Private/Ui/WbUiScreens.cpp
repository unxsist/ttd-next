// The game's menus: the main menu over the living world, new game, the pause menu, saved games, settings
// and credits. Designed in the prototype first (ui/prototype/js/screens.js, css/screens.css); the numbers
// here are the boxes tools/ui/ue_rects.sh printed for those screens at 2560 x 1440.
//
// A menu takes the whole screen: every key and every click is its own until it is put away, and the
// world behind it gets none. The game side (WbUiMenus.cpp) applies and keeps the settings, lists and
// writes the saved games, makes the counties and their pictures, and drifts the camera.
#include "Ui/WbUi.h"
#include "WbLoading.h"
#include "Ui/WbUiLang.h"
#include "ImageUtils.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Engine/Texture2D.h"
#include "WbCommon.h"
#include "WbGraphics.h"

#include "Engine/Texture.h"

namespace
{
	// >>> brand (2026-11-16): the Freightbound logo (logo A, GPT image, keyed: tools/brand, the working notes),
	// imported as a UI texture by game/Tools/Editor/import_ui_brand.py. Held in the root set: nothing else refers to it.
	// Null in a checkout whose content does not have it yet: the brand blocks then draw the old mark and the name.
	UTexture2D* BrandLogo()
	{
		static TWeakObjectPtr<UTexture2D> Logo;
		static bool bTried = false;
		if (!bTried)
		{
			bTried = true;
			UTexture2D* T = LoadObject<UTexture2D>(nullptr, TEXT("/Game/Generated/UI/T_Logo_Freightbound.T_Logo_Freightbound"), nullptr, LOAD_NoWarn | LOAD_Quiet);
			if (T) { T->AddToRoot(); Logo = T; }
		}
		return Logo.Get();
	}
	// <<< brand

	TArray<FString> WrapText(FWbDraw& Dl, const FString& Text, const FWbFont& F, float MaxW)
	{
		TArray<FString> Words, Out;
		WbT(Text).ParseIntoArray(Words, TEXT(" "), true);      // night 5: translated whole, then wrapped
		FString Line;
		for (const FString& Word : Words)
		{
			const FString Try = Line.IsEmpty() ? Word : Line + TEXT(" ") + Word;
			if (!Line.IsEmpty() && Dl.TextW(Try, F) > MaxW) { Out.Add(Line); Line = Word; }
			else { Line = Try; }
		}
		if (!Line.IsEmpty()) { Out.Add(Line); }
		return Out;
	}

	/** The part of a picture that fills a box of another shape, cut from its middle (CSS object-fit: cover). */
	FBox2f CoverUV(float TexAspect, float BoxAspect)
	{
		if (TexAspect > BoxAspect) { const float U = BoxAspect / TexAspect; return FBox2f(FVector2f(0.5f - U * 0.5f, 0.0f), FVector2f(0.5f + U * 0.5f, 1.0f)); }
		const float V = TexAspect / BoxAspect;
		return FBox2f(FVector2f(0.0f, 0.5f - V * 0.5f), FVector2f(1.0f, 0.5f + V * 0.5f));
	}

	const TArray<FString>& Levels()
	{
		static const TArray<FString> Names = { TEXT("Low"), TEXT("Medium"), TEXT("High"), TEXT("Ultra") };
		return Names;
	}
	// The overall preset is a row of this table; anything else reads Custom. Shadows, light, cover, life, edges, distance, textures.
	const int32 Presets[4][7] = { { 0, 0, 0, 0, 0, 0, 0 }, { 1, 1, 1, 1, 1, 1, 1 }, { 2, 2, 2, 2, 2, 2, 2 }, { 3, 3, 3, 3, 3, 3, 3 } };

	/** Night 4: no key does two things, anywhere (docs/ui/keys.md): every pair of actions clashes on one key. */
	bool KeysClash(const FName A, const FName B) { return A != B; }
}

// ------------------------------------------------------------------------------------------------ keys

const TArray<FWbKeyDef>& WbKeyDefs()
{
	static const TArray<FWbKeyDef> Defs = {
		{ FName(TEXT("cam.fwd")), TEXT("Pan forward"), TEXT("Camera"), EKeys::W },
		{ FName(TEXT("cam.back")), TEXT("Pan back"), TEXT("Camera"), EKeys::S },
		{ FName(TEXT("cam.left")), TEXT("Pan left"), TEXT("Camera"), EKeys::A },
		{ FName(TEXT("cam.right")), TEXT("Pan right"), TEXT("Camera"), EKeys::D },
		{ FName(TEXT("cam.turn_left")), TEXT("Turn left"), TEXT("Camera"), EKeys::Q },
		{ FName(TEXT("cam.turn_right")), TEXT("Turn right"), TEXT("Camera"), EKeys::E },
		{ FName(TEXT("cam.tilt_up")), TEXT("Tilt up"), TEXT("Camera"), EKeys::R },
		{ FName(TEXT("cam.tilt_down")), TEXT("Tilt down"), TEXT("Camera"), EKeys::F },
		{ FName(TEXT("cam.zoom_in")), TEXT("Zoom in"), TEXT("Camera"), EKeys::Z },
		{ FName(TEXT("cam.zoom_out")), TEXT("Zoom out"), TEXT("Camera"), EKeys::X },
		{ FName(TEXT("cam.home")), TEXT("Default view"), TEXT("Camera"), EKeys::Home },
		{ FName(TEXT("cam.focus")), TEXT("Go to the selection or the drag in hand"), TEXT("Camera"), EKeys::G },
		{ FName(TEXT("game.pause")), TEXT("Pause or run"), TEXT("Game"), EKeys::SpaceBar },
		{ FName(TEXT("game.faster")), TEXT("Faster"), TEXT("Game"), EKeys::Equals },
		{ FName(TEXT("game.slower")), TEXT("Slower"), TEXT("Game"), EKeys::Hyphen },
		{ FName(TEXT("game.quicksave")), TEXT("Quick save"), TEXT("Game"), EKeys::F5 },
		{ FName(TEXT("game.quickload")), TEXT("Quick load"), TEXT("Game"), EKeys::F9 },
		{ FName(TEXT("game.feedback")), TEXT("Note (Shift: quick shot)"), TEXT("Game"), EKeys::F8 },
		{ FName(TEXT("tool.1")), TEXT("Tool 1 of the mode"), TEXT("Building"), EKeys::One },
		{ FName(TEXT("tool.2")), TEXT("Tool 2 of the mode"), TEXT("Building"), EKeys::Two },
		{ FName(TEXT("tool.3")), TEXT("Tool 3 of the mode"), TEXT("Building"), EKeys::Three },
		{ FName(TEXT("tool.4")), TEXT("Tool 4 of the mode"), TEXT("Building"), EKeys::Four },
		{ FName(TEXT("tool.5")), TEXT("Tool 5 of the mode"), TEXT("Building"), EKeys::Five },
		{ FName(TEXT("tool.6")), TEXT("Tool 6 of the mode"), TEXT("Building"), EKeys::Six },
		{ FName(TEXT("tool.7")), TEXT("Tool 7 of the mode"), TEXT("Building"), EKeys::Seven },
		{ FName(TEXT("tool.8")), TEXT("Tool 8 of the mode"), TEXT("Building"), EKeys::Eight },
		{ FName(TEXT("tool.land")), TEXT("Land (every mode)"), TEXT("Building"), EKeys::Nine },
		{ FName(TEXT("tool.remove")), TEXT("Remove (every mode)"), TEXT("Building"), EKeys::Zero },
		{ FName(TEXT("mode.rail")), TEXT("Rail"), TEXT("Building"), EKeys::Y },
		{ FName(TEXT("mode.road")), TEXT("Road"), TEXT("Building"), EKeys::U },
		{ FName(TEXT("mode.water")), TEXT("Water"), TEXT("Building"), EKeys::I },
		{ FName(TEXT("mode.air")), TEXT("Air"), TEXT("Building"), EKeys::O },
		// The camera's keys are never a tool's; a tool's keys are letters nothing else uses (docs/ui/keys.md). Shift+K and
		// Shift+M are the second choice of K and M.
		{ FName(TEXT("build.shape")), TEXT("Turn a station, depot or airport; the shape of track or road"), TEXT("Building"), EKeys::T },
		{ FName(TEXT("build.height")), TEXT("Track: follow the land, keep level, no bridges or tunnels (Shift: the gradient)"), TEXT("Building"), EKeys::K },
		{ FName(TEXT("build.tracks")), TEXT("Track: single or double (Shift: signals with it)"), TEXT("Building"), EKeys::M },
		{ FName(TEXT("build.option")), TEXT("The tool's next choice (size, kind, one way or both)"), TEXT("Building"), EKeys::Tab },
		{ FName(TEXT("build.raise")), TEXT("While dragging: raise the end"), TEXT("Building"), EKeys::PageUp },
		{ FName(TEXT("build.lower")), TEXT("While dragging: lower the end"), TEXT("Building"), EKeys::PageDown },
		{ FName(TEXT("build.fix")), TEXT("Take the fix the tool offers"), TEXT("Building"), EKeys::Enter },
		{ FName(TEXT("win.trains")), TEXT("Buy trains"), TEXT("Windows"), EKeys::V },
		{ FName(TEXT("win.lines")), TEXT("Lines"), TEXT("Windows"), EKeys::L },
		{ FName(TEXT("win.books")), TEXT("Finances"), TEXT("Windows"), EKeys::B },
		{ FName(TEXT("view.demand")), TEXT("Demand: who wants to go where"), TEXT("Windows"), EKeys::N },
		{ FName(TEXT("view.labels")), TEXT("Names in the world"), TEXT("Windows"), EKeys::H },
		{ FName(TEXT("view.see")), TEXT("See-through buildings: every building in view down to its ground floor"), TEXT("Windows"), EKeys::J },   // see
		{ FName(TEXT("view.follow")), TEXT("Follow the train"), TEXT("Windows"), EKeys::C },
		{ FName(TEXT("view.why")), TEXT("Why? mode"), TEXT("Windows"), EKeys::F1 },
		{ FName(TEXT("view.postcard")), TEXT("Postcard mode"), TEXT("Windows"), EKeys::P },
		{ FName(TEXT("ui.smaller")), TEXT("Smaller interface"), TEXT("Interface"), EKeys::F3 },
		{ FName(TEXT("ui.larger")), TEXT("Larger interface"), TEXT("Interface"), EKeys::F4 },
		{ FName(TEXT("ui.theme")), TEXT("Dark or light"), TEXT("Interface"), EKeys::F6 },
		{ FName(TEXT("ui.blur")), TEXT("Blur behind panels"), TEXT("Interface"), EKeys::F7 } };
	return Defs;
}

FString WbKeyLabel(const FKey& Key)
{
	if (!Key.IsValid()) { return TEXT("None"); }
	struct FName2 { FKey Key; const TCHAR* Text; };
	static const FName2 Named[] = {
		{ EKeys::SpaceBar, TEXT("Space") }, { EKeys::Equals, TEXT("+") }, { EKeys::Add, TEXT("Num +") }, { EKeys::Hyphen, TEXT("-") }, { EKeys::Subtract, TEXT("Num -") },
		{ EKeys::Escape, TEXT("Esc") }, { EKeys::Delete, TEXT("Del") }, { EKeys::Insert, TEXT("Ins") }, { EKeys::PageUp, TEXT("PgUp") }, { EKeys::PageDown, TEXT("PgDn") },
		{ EKeys::BackSpace, TEXT("Backspace") }, { EKeys::Comma, TEXT(",") }, { EKeys::Period, TEXT(".") }, { EKeys::Slash, TEXT("/") }, { EKeys::Semicolon, TEXT(";") },
		{ EKeys::LeftBracket, TEXT("[") }, { EKeys::RightBracket, TEXT("]") }, { EKeys::Backslash, TEXT("\\") }, { EKeys::Apostrophe, TEXT("'") }, { EKeys::Tilde, TEXT("`") },
		{ EKeys::CapsLock, TEXT("Caps") }, { EKeys::LeftShift, TEXT("Shift") }, { EKeys::RightShift, TEXT("Shift") }, { EKeys::LeftControl, TEXT("Ctrl") }, { EKeys::LeftAlt, TEXT("Alt") }, { EKeys::Multiply, TEXT("Num *") }, { EKeys::Divide, TEXT("Num /") }, { EKeys::Decimal, TEXT("Num .") } };
	for (const FName2& N : Named) { if (Key == N.Key) { return N.Text; } }
	FString Name = Key.GetFName().ToString();
	static const TCHAR* Digits[10] = { TEXT("Zero"), TEXT("One"), TEXT("Two"), TEXT("Three"), TEXT("Four"), TEXT("Five"), TEXT("Six"), TEXT("Seven"), TEXT("Eight"), TEXT("Nine") };
	const bool bPad = Name.RemoveFromStart(TEXT("NumPad"));
	for (int32 i = 0; i < 10; ++i) { if (Name == Digits[i]) { return (bPad ? TEXT("Num ") : TEXT("")) + FString::FromInt(i); } }
	return Name;      // W, F5, Home, Tab, Left ...
}

FKey FWbUi::KeyOf(FName Action) const
{
	if (const FKey* Mine = Set.Keys.Find(Action)) { return *Mine; }
	for (const FWbKeyDef& Def : WbKeyDefs()) { if (Def.Id == Action) { return Def.Default; } }
	return FKey();
}

void FWbUi::ApplyInterfaceSettings()
{
	SetUserScale(float(Set.ScalePct));
	Theme.SetTheme(Set.bLight ? TEXT("light") : TEXT("dark"));
	P = &Theme.P();
	bBlur = Set.bBlur;
}

// ------------------------------------------------------------------------------------------------ the stack

void FWbUi::PushScreen(EWbScreen S)
{
	if (TopScreen() == S) { return; }
	Screens.Add(S);
	ScreenAt = Now; ListFocus = -1; ListDo = 0; KeyCapture = NAME_None; Menu.bOn = false; TextId = 0; bTextFocus = false;
	FString Unused;
	if (S == EWbScreen::Pause)
	{
		// The game stands still behind the pause menu, and goes on at its speed when the menu goes.
		SetTool(FString()); bWhyMode = false; EndLineEdit();
		PauseSpeed = Model.Clock.Speed;
		SetSpeed(0);
	}
	if (S == EWbScreen::Saves)
	{
		SavePick = 0; SavesScroll = 0.0f;
		static const TCHAR* Months[] = { TEXT("Jan"), TEXT("Feb"), TEXT("Mar"), TEXT("Apr"), TEXT("May"), TEXT("Jun"), TEXT("Jul"), TEXT("Aug"), TEXT("Sep"), TEXT("Oct"), TEXT("Nov"), TEXT("Dec") };
		SaveName = FString::Printf(TEXT("%s, %s %d"), *Model.Company.Name, Months[FMath::Clamp(Model.Clock.Month - 1, 0, 11)], Model.Clock.Year);
	}
	if (S == EWbScreen::Settings) { SettingsScroll = 0.0f; }
	if (S == EWbScreen::NewGame && OnAction)
	{
		// The pictures of the two counties on offer: Marlvale, and the one this seed makes.
		FWbUiAction A;
		A.Type = EWbAct::Preview;
		A.List = { 0 };
		if (!NgPreview[0].IsValid()) { OnAction(A, Unused); }
		A.List = { NgSeed };
		if (!NgPreview[1].IsValid()) { OnAction(A, Unused); }
		A.List = { -1 };      // the 4 km Marlvale, the decades county
		if (!NgPreview[2].IsValid()) { OnAction(A, Unused); }
		A.List = { -2 };      // Hollowbrook, the valley where it began
		if (!NgPreview[3].IsValid()) { OnAction(A, Unused); }
		A.List = { -3 };      // Sallowwold on the coast, 2 km
		if (!NgPreview[4].IsValid()) { OnAction(A, Unused); }
		A.List = { -4 };      // and 4 km
		if (!NgPreview[5].IsValid()) { OnAction(A, Unused); }
	}
}

void FWbUi::PopScreen()
{
	if (Screens.Num() == 0) { return; }
	if (Screens.Pop() == EWbScreen::Pause) { SetSpeed(PauseSpeed); }
	ScreenAt = Now - 1.0;      // what comes back from underneath does not arrive again
	ListFocus = -1; ListDo = 0; KeyCapture = NAME_None; Menu.bOn = false; TextId = 0; bTextFocus = false;
}

void FWbUi::MenuDo(int32 Code)
{
	FWbUiAction A;
	FString Unused;
	// Leaving a running game writes an autosave first: nothing is lost by a wrong click.
	auto Keep = [&]() { if (!bStartScreen && OnAction) { FWbUiAction S; S.Type = EWbAct::Save; S.A = TEXT("auto"); OnAction(S, Unused); } };
	switch (Code)
	{
	case 1: A.Type = EWbAct::Continue; if (Saves.Num() > 0) { LoadingWhat = Saves[0].Name; } Act(A); break;
	case 2: PushScreen(EWbScreen::NewGame); break;
	case 3: bSavesSaving = false; PushScreen(EWbScreen::Saves); break;
	case 4: PushScreen(EWbScreen::Settings); break;
	case 5: PushScreen(EWbScreen::Credits); break;
	case 6: Keep(); A.Type = EWbAct::Quit; Act(A); break;
	case 7: while (Screens.Num() > 0) { PopScreen(); } break;
	case 8: bSavesSaving = true; PushScreen(EWbScreen::Saves); break;
	case 9: Keep(); A.Type = EWbAct::MainMenu; Act(A); break;
	default: break;
	}
}

// ------------------------------------------------------------------------------------------------ parts

FWbRect FWbUi::BeginModal(const TCHAR* Title, const TCHAR* Icon, float Wd, float BodyH, float FootH, bool* bOutClose)
{
	// .scrim: the screen behind dimmed and softened; .modal.pane-over in its middle, arriving in 160 ms.
	const FWbRect Full(0.0f, 0.0f, W, H);
	const float A = bCapture ? 1.0f : Theme.Ease(TEXT("ease-out"), FMath::Clamp(float((Now - ScreenAt) / 0.16), 0.0f, 1.0f));
	ModalAlpha = A;
	BeginSurface(MakeId(TEXT("screen")), Full);
	if (bBlur) { D.Blur(Full, 0.0f, 6.0f); }
	D.Fill(Full, P->Scrim.MulA(A));
	const float Ht = 1.0f + 30.0f + BodyH + FootH + 1.0f;
	const FWbRect R(FMath::RoundToFloat((W - Wd) * 0.5f), FMath::RoundToFloat((H - Ht) * 0.5f), Wd, Ht);
	D.PushXf(FVector2f(0.0f, 6.0f * (1.0f - A)), 1.0f, FVector2f::ZeroVector, A);
	Pane(R, true, 12.0f, true);
	Ico(Icon, R.X + 12.0f, R.Y + 8.0f, 16.0f, P->Text2);
	D.TextBox(R.X + 35.0f, R.Y + 6.0f, 20.0f, Title, FWbFont::W(600, 15.0f), P->Text);
	const FWbTip Tc{ TEXT("Close"), TEXT("Esc") };
	const bool bClose = IconBtn(MakeId(TEXT("screen.close")), FWbRect(R.R() - 27.0f, R.Y + 5.0f, 22.0f, 22.0f), TEXT("close"), false, &Tc);
	if (bOutClose) { *bOutClose = bClose; }
	ModalRect = R;
	ModalFoot = FWbRect(R.X + 1.0f, R.Y + 31.0f + BodyH, Wd - 2.0f, FootH);
	if (FootH > 0.0f) { HLine(R.X + 1.0f, ModalFoot.Y, Wd - 2.0f, P->Line); }
	return FWbRect(R.X + 1.0f, R.Y + 31.0f, Wd - 2.0f, BodyH);
}

void FWbUi::EndModal()
{
	D.PopXf();
	EndSurface();
}

bool FWbUi::BigItem(uint32 Id, const FWbRect& R, const FString& Label, const FString& Sub, const TCHAR* Key, bool bOn, const TCHAR* Icon, UTexture* Thumb, float TitleSize, bool bDisabled)
{
	// .big-item: a row of a menu. Sub: caption lines under the title, one per "\n".
	bool bHover = false, bHeld = false;
	Marks.Add(Label, R);
	const bool bClicked = !bDisabled && Click(Id, R, &bHover, &bHeld);
	const float Hv = Anim(Id, bHover ? 1.0f : 0.0f, Theme.Ms(TEXT("t-hover"), 80.0f));
	const float Dim = bDisabled ? 0.4f : 1.0f;
	FWbRect B = R;
	if (bHeld) { B.Y += 1.0f; }
	if (bOn)
	{
		D.Fill(B, P->Select, 8.0f);
		D.Fill(B, P->Hover.MulA(Hv * 0.6f), 8.0f);
		D.Fill(FWbRect(B.X + 1.0f, B.Y + 10.0f, 2.0f, B.H - 20.0f), P->Accent, 1.0f);
	}
	else
	{
		D.Fill(B, bHeld ? P->Press : P->Hover.MulA(Hv), 8.0f);
	}
	float Tx = B.X + 10.0f;
	if (Thumb)
	{
		const FWbRect Tr(Tx, B.Y + (B.H - 48.0f) * 0.5f, 76.0f, 48.0f);
		D.Image(Thumb, Tr, FWbCol(1, 1, 1, Dim), CoverUV(16.0f / 9.0f, 76.0f / 48.0f), FVector4f(5, 5, 5, 5), true);
		Tx += 76.0f + 10.0f;
	}
	else if (Icon)
	{
		Ico(Icon, Tx, B.Y + (B.H - 20.0f) * 0.5f, 20.0f, (bOn ? P->AccentText : FWbCol::Mix(P->Text2, P->Text, Hv)).MulA(Dim));
		Tx += 20.0f + 10.0f;
	}
	TArray<FString> Lines;
	Sub.ParseIntoArray(Lines, TEXT("\n"), true);
	float Ty = B.Y + (B.H - (20.0f + 15.0f * Lines.Num())) * 0.5f;
	D.TextBox(Tx, Ty, 20.0f, Label, FWbFont::W(bOn ? 600 : 500, TitleSize), P->Text.MulA(Dim));
	Ty += 20.0f;
	for (const FString& Ln : Lines) { D.TextBox(Tx, Ty, 15.0f, Ln, FWbFont::W(400, 11.0f), P->Text3.MulA(Dim)); Ty += 15.0f; }
	if (Key && *Key && !bDisabled) { KeyChip(B.R() - 10.0f - KeyChipWidth(Key), B.Y + (B.H - 15.0f) * 0.5f, Key); }
	return bClicked;
}

bool FWbUi::Slider(uint32 Id, const FWbRect& R, int32& Value, int32 Min, int32 Max, int32 Step)
{
	// .slider: a 4 px track, the part up to the value in the accent, a 12 px round thumb that grows under the hand.
	bool bHover = false;
	Click(Id, R.Inset(-6.0f, -4.0f, -6.0f, -4.0f), &bHover);
	const bool bDrag = Held(Id);
	int32 New = Value;
	if (bDrag)
	{
		const float T = FMath::Clamp((In.Mouse.X - R.X) / FMath::Max(R.W, 1.0f), 0.0f, 1.0f);
		New = FMath::Clamp(Min + FMath::RoundToInt(T * float(Max - Min) / float(FMath::Max(Step, 1))) * Step, Min, Max);
	}
	const float T = float(New - Min) / float(FMath::Max(1, Max - Min));
	const FWbRect Track(R.X, R.Y + 6.0f, R.W, 4.0f);
	D.Fill(Track, P->Hover, 2.0f);
	if (T > 0.0f) { D.Fill(FWbRect(Track.X, Track.Y, Track.W * T, 4.0f), P->Accent, 2.0f); }
	const float Rad = 6.0f * (bCapture ? 1.0f : Anim(MakeId(Id, 7u), bDrag ? 1.25f : bHover ? 1.15f : 1.0f, 320.0f));
	const float Cx = R.X + R.W * T, Cy = R.Y + 8.0f;
	D.Shadow(FWbRect(Cx - Rad, Cy - Rad, Rad * 2.0f, Rad * 2.0f), FWbShadowLayer{ 0.0f, 1.0f, 3.0f, FWbCol(0, 0, 0, 0.4f) }, Rad);
	D.Fill(FWbRect(Cx - Rad - 1.0f, Cy - Rad - 1.0f, Rad * 2.0f + 2.0f, Rad * 2.0f + 2.0f), P->EdgeLo, Rad + 1.0f);
	D.Fill(FWbRect(Cx - Rad, Cy - Rad, Rad * 2.0f, Rad * 2.0f), P->Text, Rad);
	const bool bChanged = New != Value;
	Value = New;
	return bChanged;
}

bool FWbUi::Switch(uint32 Id, float X, float Y, bool& bOn)
{
	// .switch: 28 x 16; the knob slides 12 px in 140 ms.
	const FWbRect R(X, Y, 28.0f, 16.0f);
	bool bHover = false;
	const bool bClicked = Click(Id, R, &bHover);
	if (bClicked) { bOn = !bOn; }
	const float T = Theme.Ease(TEXT("ease-out"), Anim(MakeId(Id, 3u), bOn ? 1.0f : 0.0f, Theme.Ms(TEXT("t-open"), 140.0f)));
	D.Fill(R, FWbCol::Mix(bHover ? P->Press : P->Hover, P->Accent, T), 8.0f);
	D.Fill(FWbRect(X + 3.0f + 12.0f * T, Y + 3.0f, 10.0f, 10.0f), FWbCol::Mix(bHover ? P->Text : P->Text2, P->TextOnAccent, T), 5.0f);
	return bClicked;
}

bool FWbUi::Select(uint32 Id, const FWbRect& R, const TArray<FString>& Options, int32& Index)
{
	// .select: the choice and a chevron; the list opens as a menu under it, the choice in hand ticked.
	bool bHover = false, bHeld = false;
	const FString Tag = FString::Printf(TEXT("sel%u"), Id);
	const bool bOpen = Menu.bOn && Menu.Tag == Tag;
	if (Click(Id, R, &bHover, &bHeld) && !bOpen)
	{
		TArray<FString> Items;
		for (int32 i = 0; i < Options.Num(); ++i) { Items.Add((i == Index ? TEXT("check|") : TEXT("|")) + Options[i] + TEXT("|")); }
		OpenMenu(Items, R, *Tag);
	}
	D.Fill(R, (bHeld || bOpen) ? P->Press : FWbCol::Mix(P->Raise, P->Hover, Anim(Id, bHover ? 1.0f : 0.0f, 80.0f)), 6.0f);
	D.PushClip(FWbRect(R.X + 4.0f, R.Y, R.W - 4.0f - 24.0f, R.H));
	D.TextBox(R.X + 9.0f, R.Y + (R.H - 20.0f) * 0.5f, 20.0f, Options.IsValidIndex(Index) ? Options[Index] : FString(), FWbFont::W(500, 12.0f), P->Text);
	D.PopClip();
	Ico(TEXT("chevron_down"), R.R() - 9.0f - 12.0f, R.Y + (R.H - 12.0f) * 0.5f, 12.0f, P->Text2);
	const FString Pick = TakeMenuPick(*Tag);
	if (!Pick.IsEmpty())
	{
		const int32 At = Options.IndexOfByKey(Pick);
		if (At != INDEX_NONE && At != Index) { Index = At; return true; }
	}
	return false;
}

float FWbUi::SegWidth(const TArray<FString>& Labels, int32 Value) const
{
	float Total = 6.0f + float(FMath::Max(0, Labels.Num() - 1));
	for (int32 i = 0; i < Labels.Num(); ++i) { Total += FMath::Max(26.0f, 12.0f + D.TextW(Labels[i], FWbFont::W(i == Value ? 600 : 500, 12.0f))); }
	return Total;
}

bool FWbUi::Field(uint32 Id, const FWbRect& R, FString& Value, const TCHAR* Placeholder, const TCHAR* Icon, bool bDigits, int32 MaxLen, bool bOnImage)
{
	// .field: a well with a hairline; the accent while it is typed into. A click takes the whole text in hand:
	// the first key replaces it.
	bool bHover = false;
	const bool bClicked = Click(Id, R, &bHover);
	if (bClicked && TextId != Id) { TextId = Id; TextBuf = Value; bTextFocus = true; bTextCommit = false; bTextFresh = true; }
	bool bEnter = false;
	if (TextId == Id)
	{
		bTextSeen = true; bTextDigits = bDigits; TextMax = MaxLen;
		Value = TextBuf;
		if (bTextCommit || ((In.Pressed[0] || In.Pressed[1]) && !R.Contains(In.Mouse)))
		{
			bEnter = bTextCommit;
			Value = TextBuf.TrimStartAndEnd();
			TextId = 0; bTextFocus = false; bTextCommit = false; bTextFresh = false;
		}
	}
	const bool bOn = TextId == Id;
	D.Fill(R, bOnImage ? FWbCol(0.0f, 0.0f, 0.0f, 0.35f) : bHover && !bOn ? P->Hover : P->Well, 6.0f);
	if (bOn) { D.Stroke(R, P->Accent, 6.0f, 1.5f, false); }
	float Tx = R.X + 7.0f;
	if (Icon) { Ico(Icon, Tx, R.Y + (R.H - 14.0f) * 0.5f, 14.0f, P->Text3); Tx += 20.0f; }
	const FWbFont F = FWbFont::W(400, 12.0f);
	const FWbCol Ink = bOnImage ? P->OnImageText : P->Text;
	const float Tw = Value.IsEmpty() ? 0.0f : D.TextW(Value, F);
	if (bOn && bTextFresh && Tw > 0.0f) { D.Fill(FWbRect(Tx - 2.0f, R.Y + 4.0f, Tw + 4.0f, R.H - 8.0f), P->Accent.Wash(0.35f), 2.0f); }
	D.TextBox(Tx, R.Y + (R.H - 20.0f) * 0.5f, 20.0f, Value.IsEmpty() ? FString(Placeholder) : Value, F, Value.IsEmpty() ? P->Text3 : Ink);
	if (bOn && !bTextFresh && FMath::Fmod(Now, 1.0) < 0.55) { D.Fill(FWbRect(Tx + Tw + 1.0f, R.Y + 5.0f, 1.0f, R.H - 10.0f), Ink); }
	return bEnter;
}

// ------------------------------------------------------------------------------------------------ the main menu

void FWbUi::DrawMainMenu()
{
	// Night 5: no panel. The living world
	// fills the screen (the camera rides along with a train of the newest game, WbUiMenus.cpp DriftCamera); a soft dark
	// wash from the left edge carries the logo and one clean column of large rows; the foot says what is on screen.
	if (MainAt < -50.0) { MainAt = Now + 0.25; }      // a moment for the world to be there first
	const bool bTop = Screens.Num() == 0;
	const FWbRect Full(0.0f, 0.0f, W, H);
	BeginSurface(MakeId(TEXT("mainmenu")), Full);
	// ---- the wash: dark at the left edge, gone by about a third of the screen; a little at the foot and the top
	{
		// Nested layers that all start at the edge, each a little wider and as faint as the others: no seams between
		// strips (side-by-side strips doubled up on their shared device pixel and showed as fine vertical lines).
		const float Reach = FMath::Clamp(W * 0.42f, 620.0f, 1100.0f);
		const int32 N = 40;
		const float A = 1.0f - FMath::Pow(1.0f - 0.80f, 1.0f / N);
		for (int32 k = 1; k <= N; ++k)
		{
			const float Wk = Reach * (1.0f - FMath::Pow(float(k) / N, 1.0f / 1.8f));
			if (Wk > 1.0f) { D.Fill(FWbRect(0.0f, 0.0f, Wk, H), FWbCol(0.035f, 0.038f, 0.045f, A)); }
		}
		const int32 M = 16;
		const float Ab = 1.0f - FMath::Pow(1.0f - 0.42f, 1.0f / M), At = 1.0f - FMath::Pow(1.0f - 0.28f, 1.0f / M);
		for (int32 k = 1; k <= M; ++k)
		{
			const float Hb = 140.0f * (1.0f - FMath::Sqrt(float(k) / M)), Ht = 90.0f * (1.0f - FMath::Sqrt(float(k) / M));
			if (Hb > 1.0f) { D.Fill(FWbRect(0.0f, H - Hb, W, Hb), FWbCol(0.02f, 0.022f, 0.026f, Ab)); }
			if (Ht > 1.0f) { D.Fill(FWbRect(0.0f, 0.0f, W, Ht), FWbCol(0.02f, 0.022f, 0.026f, At)); }
		}
	}
	auto Arrive = [&](float DelayMs)
	{
		const float T = bCapture ? 1.0f : FMath::Clamp(float((Now - MainAt) * 1000.0 - DelayMs) / 520.0f, 0.0f, 1.0f);
		const float E = Theme.Ease(TEXT("ease-out"), T);
		D.PushXf(FVector2f(-14.0f * (1.0f - E), 0.0f), 1.0f, FVector2f::ZeroVector, E);
	};
	const float L = FMath::RoundToFloat(FMath::Clamp(W * 0.035f, 56.0f, 120.0f));      // the column's left edge
	const float ColW = 440.0f;
	// ---- the logo and the line under it
	float Y = FMath::RoundToFloat(FMath::Clamp(H * 0.09f, 64.0f, 140.0f));
	Arrive(0.0f);
	if (UTexture2D* Logo = BrandLogo())
	{
		const float LogoW = 430.0f, LogoH = FMath::RoundToFloat(LogoW * float(Logo->GetSizeY()) / float(FMath::Max(Logo->GetSizeX(), 1)));
		D.Image(Logo, FWbRect(L - 10.0f, Y, LogoW, LogoH));
		Y += LogoH + 10.0f;
	}
	else
	{
		D.TextBox(L, Y, 44.0f, TEXT("FREIGHTBOUND"), FWbFont::W(700, 38.0f, 0.18f), P->Text);
		Y += 54.0f;
	}
	D.PopXf();
	Arrive(70.0f);
	D.TextBox(L, Y, 22.0f, TEXT("A living model railway you run as a business,"), FWbFont::W(400, 15.0f), P->Text.MulA(0.78f));
	D.TextBox(L, Y + 22.0f, 22.0f, TEXT("from 1850 to 2050."), FWbFont::W(400, 15.0f), P->Text.MulA(0.78f));
	D.PopXf();
	Y += 22.0f * 2.0f + FMath::Clamp(H * 0.05f, 28.0f, 72.0f);

	// ---- the rows
	struct FItem { int32 Code; FString Label, Sub, Key; bool bDisabled; };
	TArray<FItem> Items;
	const bool bHave = Saves.Num() > 0;
	if (bHave)
	{
		const FWbSaveInfo& S = Saves[0];
		Items.Add({ 1, TEXT("Continue"), S.Date + TEXT(" · ") + S.Company + (S.bMoneyKnown ? TEXT(" · ") + WbFmt::Money(S.Money) : FString()), TEXT("Enter"), false });
	}
	Items.Add({ 2, TEXT("New game"), FString(), bHave ? TEXT("N") : TEXT("Enter"), false });
	Items.Add({ 3, TEXT("Load game"), bHave ? FString::Printf(TEXT("%d saved %s"), Saves.Num(), Saves.Num() == 1 ? TEXT("game") : TEXT("games")) : FString(), TEXT("L"), !bHave });
	Items.Add({ 0, FString(), FString(), FString(), false });
	Items.Add({ 4, TEXT("Settings"), FString(), TEXT("S"), false });
	Items.Add({ 5, TEXT("Credits"), FString(), TEXT("C"), false });
	Items.Add({ 6, TEXT("Quit to desktop"), FString(), TEXT("Q"), false });
	if (bTop) { ListIds.Reset(); }
	int32 Do = bTop ? ListDo : 0;
	if (bTop) { ListDo = 0; }
	for (int32 i = 0; i < Items.Num(); ++i)
	{
		const FItem& It = Items[i];
		Arrive(140.0f + 45.0f * float(i));
		if (It.Code == 0) { Y += 18.0f; D.PopXf(); continue; }
		const bool bContinue = It.Code == 1;
		const float Ht = bContinue ? 92.0f : 46.0f;
		const FWbRect R(L - 18.0f, Y, ColW + 18.0f, Ht);
		if (bTop && !It.bDisabled) { ListIds.Add(It.Code); }
		const bool bFocus = bTop && !It.bDisabled && ListFocus == ListIds.Num() - 1;
		const uint32 Id = MakeId(MakeId(TEXT("main.item")), uint32(It.Code));
		bool bHover = false, bHeld = false;
		Marks.Add(It.Label, R);
		if (!It.bDisabled && Click(Id, R, &bHover, &bHeld) && bTop) { Do = It.Code; }
		const float Hv = bCapture ? (bFocus ? 1.0f : 0.0f) : Anim(Id, (bHover || bFocus) ? 1.0f : 0.0f, 140.0f);
		const float Dim = It.bDisabled ? 0.38f : 1.0f;
		// under the pointer: a faint wash and the accent bar sliding in at the left; the words move a little right
		if (Hv > 0.001f)
		{
			D.Fill(R, FWbCol(1.0f, 1.0f, 1.0f, 0.06f * Hv), 10.0f);
			D.Fill(FWbRect(R.X, R.Y + 10.0f, 3.0f, (R.H - 20.0f) * Hv), P->Accent, 1.5f);
		}
		const float Tx = L + 8.0f * Hv;
		if (bContinue)
		{
			float X = Tx;
			if (UTexture* Thumb = Saves[0].Thumb.Get())
			{
				const FWbRect Tr(X, R.Y + 10.0f, 128.0f, 72.0f);
				D.Shadow(Tr, FWbShadowLayer{ 0.0f, 3.0f, 10.0f, FWbCol(0, 0, 0, 0.45f) }, 6.0f);
				D.Image(Thumb, Tr, FWbCol(1, 1, 1, 1), CoverUV(16.0f / 9.0f, 128.0f / 72.0f), FVector4f(6, 6, 6, 6), true);
				D.Stroke(Tr, FWbCol(1, 1, 1, 0.14f + 0.3f * Hv), 6.0f, 1.0f, true);
				X += 128.0f + 18.0f;
			}
			D.TextBox(X, R.Y + 16.0f, 32.0f, It.Label, FWbFont::W(600, 26.0f), FWbCol::Mix(P->Text, P->AccentText, Hv).MulA(Dim));
			const TArray<FString> SubLines = WrapText(D, It.Sub, FWbFont::W(400, 13.0f), R.R() - X - 70.0f);
			float Sy = R.Y + 50.0f;
			for (int32 k = 0; k < SubLines.Num() && k < 2; ++k) { D.TextBox(X, Sy, 18.0f, SubLines[k], FWbFont::W(400, 13.0f), P->Text.MulA(0.66f)); Sy += 18.0f; }
		}
		else
		{
			const FWbFont Fi = FWbFont::W(500, 21.0f);
			const float Lw = D.TextBox(Tx, R.Y + 9.0f, 28.0f, It.Label, Fi, FWbCol::Mix(P->Text.MulA(0.92f), P->Text, Hv).MulA(Dim));
			if (!It.Sub.IsEmpty()) { D.TextBox(Tx + Lw + 14.0f, R.Y + 15.0f, 18.0f, It.Sub, FWbFont::W(400, 13.0f), P->Text.MulA(0.5f * Dim)); }
		}
		if (!It.Key.IsEmpty() && !It.bDisabled)
		{
			const float Kw = KeyChipWidth(It.Key);
			D.PushXf(FVector2f::ZeroVector, 1.0f, FVector2f::ZeroVector, 0.45f + 0.55f * Hv);
			KeyChip(R.R() - 14.0f - Kw, R.Y + (R.H - 15.0f) * 0.5f, It.Key);
			D.PopXf();
		}
		D.PopXf();
		Y += Ht + 4.0f;
	}
	// ---- the foot: version and language at the left, what the world behind shows at the right
	Arrive(480.0f);
	{
		const float Fy = H - 44.0f;
		const FWbFont Ff = FWbFont::W(400, 12.0f);
		float Lx = L + D.TextBox(L, Fy, 18.0f, Version, Ff, P->Text.MulA(0.45f)) + 22.0f;
		const TArray<TPair<FString, FString>>& Langs = WbLanguages();
		for (int32 l = 0; l < Langs.Num(); ++l)
		{
			const bool bOn = WbLanguage() == Langs[l].Key;
			const FWbFont Fl = FWbFont::W(bOn ? 600 : 400, 12.0f);
			const float Tw = D.TextW(Langs[l].Value, Fl);
			const FWbRect Lr(Lx - 6.0f, Fy - 2.0f, Tw + 12.0f, 22.0f);
			bool bLh = false;
			Mark(TEXT("lang:") + Langs[l].Key, Lr);
			if (Click(MakeId(MakeId(TEXT("main.lang")), uint32(l)), Lr, &bLh) && !bOn) { Set.Language = l; SettingsChanged(2); }
			if (bOn) { D.Fill(Lr, FWbCol(1, 1, 1, 0.08f), 11.0f); }
			D.TextBox(Lx, Fy, 18.0f, Langs[l].Value, Fl, bOn ? P->AccentText : bLh ? P->Text : P->Text.MulA(0.55f));
			Lx += Tw + 18.0f;
		}
		if (!MenuCaption.IsEmpty())
		{
			// a small live dot, then the caption ("Train 12 · Lynport – Stanford · 1 jul 2000")
			const FWbFont Fc = FWbFont::W(500, 12.0f);
			const float Cw = D.TextW(MenuCaption, Fc);
			const float Cx = W - 40.0f - Cw;
			const float Pulse = bCapture ? 1.0f : 0.6f + 0.4f * FMath::Sin(float(Now) * 2.4f);
			D.Fill(FWbRect(Cx - 16.0f, Fy + 5.0f, 8.0f, 8.0f), P->Pos.MulA(Pulse), 4.0f);
			D.TextBox(Cx, Fy, 18.0f, MenuCaption, Fc, P->Text.MulA(0.72f));
		}
	}
	D.PopXf();
	EndSurface();
	if (Do != 0) { MenuDo(Do); }
}

// ------------------------------------------------------------------------------------------------ the pause menu

void FWbUi::DrawPause()
{
	struct FItem { int32 Code; const TCHAR* Label; FString Sub; const TCHAR* Key; bool bDisabled; };
	FString SavedSub;
	if (SavedAt >= 0.0)
	{
		const int32 Min = int32((Now - SavedAt) / 60.0);
		SavedSub = Min < 1 ? FString(TEXT("Saved just now")) : FString::Printf(TEXT("Last saved %d %s ago"), Min, Min == 1 ? TEXT("minute") : TEXT("minutes"));
	}
	const FItem Items[] = {
		{ 7, TEXT("Resume"), FString(), TEXT("Esc"), false }, { 8, TEXT("Save game"), SavedSub, TEXT("F5"), !bCanSave }, { 3, TEXT("Load game"), FString(), TEXT("F9"), Saves.Num() == 0 },
		{ 4, TEXT("Settings"), FString(), TEXT("S"), false }, { 0, TEXT(""), FString(), TEXT(""), false }, { 9, TEXT("Main menu"), FString(), TEXT(""), false }, { 6, TEXT("Quit to desktop"), FString(), TEXT(""), false } };
	float BodyH = 12.0f - 2.0f;
	for (const FItem& It : Items) { BodyH += It.Code == 0 ? 11.0f : (It.Sub.IsEmpty() ? 34.0f : 43.0f) + 2.0f; }
	bool bClose = false;
	const FWbRect Body = BeginModal(TEXT("Paused"), TEXT("pause"), 300.0f, BodyH, 0.0f, &bClose);
	ListIds.Reset();
	int32 Do = ListDo;
	ListDo = 0;
	float Y = Body.Y + 6.0f;
	for (const FItem& It : Items)
	{
		if (It.Code == 0) { HLine(Body.X + 8.0f, Y + 4.0f, Body.W - 16.0f, P->Line); Y += 11.0f; continue; }
		const FWbRect R(Body.X + 6.0f, Y, Body.W - 12.0f, It.Sub.IsEmpty() ? 34.0f : 43.0f);
		if (!It.bDisabled) { ListIds.Add(It.Code); }
		const bool bFocus = !It.bDisabled && ListFocus == ListIds.Num() - 1;
		if (BigItem(MakeId(MakeId(TEXT("pause.item")), uint32(It.Code)), R, It.Label, It.Sub, It.Key, It.Code == 7, nullptr, nullptr, 14.0f, It.bDisabled)) { Do = It.Code; }
		if (bFocus) { D.Stroke(R.Inset(-2.0f), P->Accent, 6.0f, 2.0f, false); }
		Y += R.H + 2.0f;
	}
	EndModal();
	if (bClose) { Do = 7; }
	if (Do != 0) { MenuDo(Do); }
}

// ------------------------------------------------------------------------------------------------ saved games

void FWbUi::DrawSaves()
{
	const bool bSave = bSavesSaving;
	const float NewH = bSave ? 65.0f : 0.0f;
	const float ListH = Saves.Num() == 0 ? 96.0f : FMath::Min(420.0f, 12.0f + 77.0f * Saves.Num() - 2.0f);
	bool bClose = false;
	const FWbRect Body = BeginModal(bSave ? TEXT("Save game") : TEXT("Load game"), bSave ? TEXT("save") : TEXT("expand"), 640.0f, NewH + ListH, 39.0f, &bClose);
	SavePick = FMath::Clamp(SavePick, 0, FMath::Max(0, Saves.Num() - 1));
	FWbUiAction Do;
	if (bSave)
	{
		// .save-new: a name and the Save button; or a row below to write over.
		const float Bw = BtnWidth(TEXT("Save"), nullptr, TEXT("Enter"));
		const bool bEnter = Field(MakeId(TEXT("saves.name")), FWbRect(Body.X + 10.0f, Body.Y + 8.0f, Body.W - 20.0f - 8.0f - Bw, 26.0f), SaveName, TEXT("Name this save"), TEXT("save"), false, 40);
		Mark(TEXT("save name"), FWbRect(Body.X + 10.0f, Body.Y + 8.0f, Body.W - 20.0f - 8.0f - Bw, 26.0f));
		const bool bBtn = Btn(MakeId(TEXT("saves.save")), FWbRect(Body.R() - 10.0f - Bw, Body.Y + 8.0f, Bw, 26.0f), TEXT("Save"), nullptr, EWbBtn::Primary, nullptr, TEXT("Enter"), 1, false, SaveName.TrimStartAndEnd().IsEmpty());
		if ((bEnter || bBtn || ListDo == 1) && !SaveName.TrimStartAndEnd().IsEmpty()) { Do.Type = EWbAct::Save; Do.Text = SaveName.TrimStartAndEnd(); }
		D.TextBox(Body.X + 10.0f, Body.Y + 40.0f, 16.0f, Saves.Num() > 0 ? TEXT("Or click a save below to write over it.") : TEXT("Your saves are kept with the game, on this computer."), FWbFont::W(400, 11.0f), P->Text3);
		HLine(Body.X, Body.Y + NewH - 1.0f, Body.W, P->Line);
	}
	// .save-list
	const FWbRect View(Body.X, Body.Y + NewH, Body.W, ListH);
	if (Saves.Num() == 0)
	{
		D.TextBox(View.X, View.Y + 30.0f, 20.0f, TEXT("No saved games yet"), FWbFont::W(600, 13.0f), P->Text2, View.W, 0.5f);
		D.TextBox(View.X, View.Y + 50.0f, 16.0f, bSave ? TEXT("Give this one a name above.") : TEXT("Start a game; it saves itself as you play."), FWbFont::W(400, 11.0f), P->Text3, View.W, 0.5f);
	}
	else
	{
		SavesContentH = 12.0f + 77.0f * Saves.Num() - 2.0f;
		const bool bScroll = SavesContentH > View.H + 0.5f;
		if (!bScroll) { SavesScroll = 0.0f; }
		D.PushClip(View);
		bHitClip = true; HitClip = View;
		float Y = View.Y + 6.0f - SavesScroll;
		for (int32 i = 0; i < Saves.Num(); ++i)
		{
			const FWbSaveInfo& S = Saves[i];
			const FWbRect R(View.X + 6.0f, Y, View.W - 12.0f - (bScroll ? 8.0f : 0.0f), 75.0f);
			Y += 77.0f;
			if (R.B() < View.Y || R.Y > View.B()) { continue; }
			const uint32 Id = MakeId(MakeId(TEXT("saves.row")), uint32(i));
			bool bHover = false, bHeld = false;
			Mark(FString::Printf(TEXT("save:%d"), i), R);
			if (Click(Id, R, &bHover, &bHeld)) { SavePick = i; }
			const bool bOn = i == SavePick;
			if (bOn) { D.Fill(R, P->Select, 4.0f); D.FillR(FWbRect(R.X, R.Y, 2.0f, R.H), P->Accent, FVector4f(4.0f, 0.0f, 0.0f, 4.0f)); }
			else { D.Fill(R, bHeld ? P->Press : P->Hover.MulA(Anim(Id, bHover ? 1.0f : 0.0f, 80.0f)), 4.0f); }
			const FWbRect Shot(R.X + 6.0f, R.Y + 6.0f, 112.0f, 63.0f);
			if (UTexture* Tex = S.Thumb.Get()) { D.Image(Tex, Shot, FWbCol(1, 1, 1, 1), FBox2f(FVector2f(0, 0), FVector2f(1, 1)), FVector4f(3, 3, 3, 3), true); }
			else { D.Fill(Shot, P->Well, 3.0f); Ico(TEXT("map"), Shot.X + 46.0f, Shot.Y + 21.5f, 20.0f, P->Text3); }
			const float Tx = R.X + 130.0f;
			const float Tw = D.TextBox(Tx, R.Y + 19.5f, 20.0f, S.Name, FWbFont::W(600, 14.0f), P->Text);
			if (S.bAuto) { Badge(Tx + Tw + 6.0f, R.Y + 22.5f, TEXT("Auto"), 4); }
			D.TextBox(Tx, R.Y + 39.5f, 16.0f, S.Date + TEXT(" · ") + S.Company + (S.bMoneyKnown ? TEXT(" · ") + WbFmt::Money(S.Money) : FString()), FWbFont::W(400, 11.0f), P->Text3);
			D.TextBox(R.X, R.Y + 21.5f, 16.0f, S.Real, FWbFont::W(400, 11.0f), P->Text3, R.W - 10.0f, 1.0f);
			D.TextBox(R.X, R.Y + 37.5f, 16.0f, S.Map, FWbFont::W(400, 11.0f), P->Text3, R.W - 10.0f, 1.0f);
		}
		bHitClip = false;
		D.PopClip();
		if (bScroll) { SavesScroll = ScrollBar(MakeId(TEXT("saves.scroll")), View, SavesContentH, SavesScroll); }
	}
	// foot: Back, Delete; what the quick key does; the screen's own action
	const FWbRect Foot = ModalFoot;
	const float By = Foot.Y + 7.0f;
	float X = Foot.X + 8.0f;
	const float BackW = BtnWidth(TEXT("Back"), nullptr, TEXT("Esc"));
	bool bBack = Btn(MakeId(TEXT("saves.back")), FWbRect(X, By, BackW, 26.0f), TEXT("Back"), nullptr, EWbBtn::Ghost, nullptr, TEXT("Esc")) || bClose;
	X += BackW + 6.0f;
	// Delete asks once: the button says what it will do, and a second press within four seconds does it.
	const bool bArmed = DeleteArm == SavePick && Now - DeleteArmAt < 4.0 && Saves.IsValidIndex(SavePick);
	const TCHAR* DelLabel = bArmed ? TEXT("Delete for good") : TEXT("Delete");
	const float DelW = BtnWidth(DelLabel, TEXT("trash"), TEXT("Del"));
	bool bDel = Btn(MakeId(TEXT("saves.delete")), FWbRect(X, By, DelW, 26.0f), DelLabel, TEXT("trash"), bArmed ? EWbBtn::Danger : EWbBtn::Ghost, nullptr, TEXT("Del"), 1, bArmed, Saves.Num() == 0) || ListDo == 2;
	if (bDel && !bArmed) { DeleteArm = SavePick; DeleteArmAt = Now; bDel = false; }
	else if (bDel) { DeleteArm = -1; }
	const TCHAR* Main = bSave ? TEXT("Write over") : TEXT("Load");
	const float MainW = BtnWidth(Main, nullptr, bSave ? nullptr : TEXT("Enter"));
	const FWbRect MainR(Foot.R() - 8.0f - MainW, By, MainW, 26.0f);
	const bool bMain = Btn(MakeId(TEXT("saves.main")), MainR, Main, nullptr, bSave ? EWbBtn::Default : EWbBtn::Primary, nullptr, bSave ? nullptr : TEXT("Enter"), 1, false, Saves.Num() == 0) || (!bSave && ListDo == 1);
	const FString Hint = bSave ? KeyText(TEXT("game.quicksave")) + TEXT(" saves at once, without asking.") : KeyText(TEXT("game.quickload")) + TEXT(" loads the newest save at once.");
	D.TextBox(Foot.X, By + 5.0f, 16.0f, Hint, FWbFont::W(400, 11.0f), P->Text3, MainR.X - 6.0f - Foot.X, 1.0f);
	ListDo = 0;
	EndModal();
	if (Saves.IsValidIndex(SavePick))
	{
		if (bMain && bSave) { Do.Type = EWbAct::Save; Do.Text = Saves[SavePick].bAuto ? SaveName.TrimStartAndEnd() : Saves[SavePick].Name; Do.B = Saves[SavePick].bAuto ? FString() : Saves[SavePick].File; }
		else if (bMain) { Do.Type = EWbAct::Load; Do.Text = Saves[SavePick].File; }
		else if (bDel) { Do.Type = EWbAct::DeleteSave; Do.Text = Saves[SavePick].File; }
	}
	if (Do.Type == EWbAct::Load) { LoadingWhat = Saves.IsValidIndex(SavePick) ? Saves[SavePick].Name : FString(); }
	if (Do.Type != EWbAct::None)
	{
		const bool bDone = Act(Do);
		if (bDone && Do.Type == EWbAct::Save) { SavedAt = Now; bBack = true; }
	}
	if (bBack) { PopScreen(); }
}

// ------------------------------------------------------------------------------------------------ settings

void FWbUi::DrawSettings()
{
	bool bClose = false;
	const FWbRect Body = BeginModal(TEXT("Settings"), TEXT("settings"), 760.0f, 470.0f, 39.0f, &bClose);
	// .set-nav: the six tabs down the left
	static const TCHAR* TabNames[6] = { TEXT("Display"), TEXT("Graphics"), TEXT("Interface"), TEXT("Controls"), TEXT("Game"), TEXT("Audio") };
	static const TCHAR* TabIcons[6] = { TEXT("monitor"), TEXT("eye"), TEXT("select"), TEXT("keyboard"), TEXT("settings"), TEXT("sound") };
	for (int32 i = 0; i < 6; ++i)
	{
		if (BigItem(MakeId(MakeId(TEXT("set.tab")), uint32(i)), FWbRect(Body.X + 6.0f, Body.Y + 6.0f + 36.0f * i, 157.0f, 34.0f), TabNames[i], FString(), nullptr, i == SettingsTab, TabIcons[i]) && i != SettingsTab)
		{
			SettingsTab = i; SettingsScroll = 0.0f; KeyCapture = NAME_None;
		}
	}
	VLine(Body.X + 169.0f, Body.Y, Body.H, P->Line);

	const FWbRect Page(Body.X + 170.0f, Body.Y, Body.W - 170.0f, Body.H);
	const bool bScroll = SettingsContentH > Page.H + 0.5f;
	if (!bScroll) { SettingsScroll = 0.0f; }
	D.PushClip(Page);
	bHitClip = true; HitClip = Page;
	const float Lx = Page.X + 14.0f, Rx = Page.R() - 14.0f - (bScroll ? 6.0f : 0.0f);
	float Y = Page.Y - SettingsScroll;
	int32 RowN = 0;
	bool bChanged = false;
	const FWbFont FLabel = FWbFont::W(600, 13.0f), FHint = FWbFont::W(400, 11.0f);
	auto Row = [&](const TCHAR* Label, const TCHAR* Hint) -> float
	{
		if (RowN++ > 0) { HLine(Page.X, Y, Page.W, P->Line); }
		const bool bHint = Hint && *Hint;
		D.TextBox(Lx, Y + (bHint ? 5.0f : 12.0f), 20.0f, Label, FLabel, P->Text);
		if (bHint) { D.TextBox(Lx, Y + 25.0f, 15.0f, Hint, FHint, P->Text3); }
		const float Top = Y;
		Y += 44.0f;
		return Top;
	};
	auto SegRow = [&](const TCHAR* Name, const TCHAR* Label, const TCHAR* Hint, const TArray<FString>& Labels, int32& Value, bool bQuiet) -> bool
	{
		const float Top = Row(Label, Hint);
		const float Wd = SegWidth(Labels, Value);
		float Bx = Rx - Wd + 3.0f;
		for (int32 i = 0; i < Labels.Num(); ++i)
		{
			const float Bw = FMath::Max(26.0f, 12.0f + D.TextW(Labels[i], FWbFont::W(i == Value ? 600 : 500, 12.0f)));
			Mark(FString::Printf(TEXT("%s:%d"), Name, i), FWbRect(Bx, Top + 11.0f, Bw, 22.0f));
			Bx += Bw + 1.0f;
		}
		const int32 New = Seg(MakeId(Name), Rx - Wd, Top + 8.0f, Labels, TArray<FString>(), Value, bQuiet);
		if (New == Value) { return false; }
		Value = New;
		return true;
	};
	auto SwitchRow = [&](const TCHAR* Name, const TCHAR* Label, const TCHAR* Hint, bool& bValue) -> bool
	{
		const float Top = Row(Label, Hint);
		Mark(Name, FWbRect(Rx - 28.0f, Top + 14.0f, 28.0f, 16.0f));
		return Switch(MakeId(Name), Rx - 28.0f, Top + 14.0f, bValue);
	};
	auto SliderRow = [&](const TCHAR* Name, const TCHAR* Label, const TCHAR* Hint, int32& Value, int32 Min, int32 Max, int32 Step, const TCHAR* Unit) -> bool
	{
		const float Top = Row(Label, Hint);
		const FWbRect R(Rx - 220.0f, Top + 14.0f, 168.0f, 16.0f);
		Mark(Name, R);
		const bool bMoved = Slider(MakeId(Name), R, Value, Min, Max, Step);
		D.TextBox(Rx - 44.0f, Top + 12.0f, 20.0f, FString::FromInt(Value) + Unit, FLabel, P->Text, 44.0f, 1.0f);
		return bMoved;
	};
	auto SelectRow = [&](const TCHAR* Name, const TCHAR* Label, const TCHAR* Hint, const TArray<FString>& Options, int32& Index) -> bool
	{
		const float Top = Row(Label, Hint);
		float Wd = 0.0f;
		for (const FString& O : Options) { Wd = FMath::Max(Wd, D.TextW(O, FWbFont::W(500, 12.0f))); }
		Wd = FMath::RoundToFloat(Wd + 9.0f + 8.0f + 12.0f + 9.0f);
		const FWbRect R(Rx - Wd, Top + 9.0f, Wd, 26.0f);
		Mark(Name, R);
		return Select(MakeId(Name), R, Options, Index);
	};

	if (SettingsTab == 0)
	{
		static const TArray<FString> Modes = { TEXT("Full screen"), TEXT("Borderless"), TEXT("Window") };
		bChanged |= SegRow(TEXT("set.window"), TEXT("Window"), nullptr, Modes, Set.WindowMode, true);
		TArray<FString> Res;
		Res.Add(TEXT("The monitor's own"));
		int32 ResAt = 0;
		for (int32 i = 0; i < Resolutions.Num(); ++i)
		{
			Res.Add(FString::Printf(TEXT("%d x %d"), Resolutions[i].X, Resolutions[i].Y));
			if (Resolutions[i].X == Set.ResX && Resolutions[i].Y == Set.ResY) { ResAt = i + 1; }
		}
		if (SelectRow(TEXT("set.res"), TEXT("Resolution"), TEXT("In a borderless window the game uses the monitor's own."), Res, ResAt))
		{
			Set.ResX = ResAt > 0 ? Resolutions[ResAt - 1].X : 0; Set.ResY = ResAt > 0 ? Resolutions[ResAt - 1].Y : 0;
			bChanged = true;
		}
		const int32 Hz = FMath::RoundToInt32(WbGraphics::DisplayHz());
		const TArray<FString> CapNames = { FString::Printf(TEXT("Match the monitor (%d Hz)"), Hz), TEXT("30"), TEXT("60"), TEXT("120"), TEXT("144"), TEXT("No limit") };
		static const int32 Caps[6] = { 0, 30, 60, 120, 144, -1 };
		int32 CapAt = 0;
		for (int32 i = 0; i < 6; ++i) { if (Caps[i] == Set.FrameCap) { CapAt = i; } }
		if (SelectRow(TEXT("set.cap"), TEXT("Frame rate limit"), nullptr, CapNames, CapAt)) { Set.FrameCap = Caps[CapAt]; bChanged = true; }
		bChanged |= SwitchRow(TEXT("set.vsync"), TEXT("Vertical sync"), TEXT("On: no tearing. Off: a little less delay, but the picture tears whenever the frame rate drops."), Set.bVSync);
		// Quality pass: the frame-time governor (perf-gpu's WbGraphics), on by default, and what it is doing now.
		const FString HoldHint = FString::Printf(TEXT("Heavy scenes draw fewer pixels, so it never falls under %d frames a second."), Hz);
		bChanged |= SwitchRow(TEXT("set.hold"), TEXT("Hold the monitor's refresh"), *HoldHint, Set.bHoldRefresh);
		if (Set.bHoldRefresh)
		{
			static const TArray<FString> Floors = { TEXT("50 %"), TEXT("60 %"), TEXT("67 %"), TEXT("75 %") };
			static const int32 FloorPct[4] = { 50, 60, 67, 75 };
			int32 FloorAt = 1;
			for (int32 i = 0; i < 4; ++i) { if (FloorPct[i] == Set.MinScreenPct) { FloorAt = i; } }
			if (SegRow(TEXT("set.floor"), TEXT("Lowest resolution"), TEXT("How far down it may go, as a share of the screen's width."), Floors, FloorAt, true)) { Set.MinScreenPct = FloorPct[FloorAt]; bChanged = true; }
			FWbGovernorNow G;
			FString GovLine = TEXT("Starting");
			FWbCol NowC = P->Text2;
			if (WbGraphics::GovernorNow(G))
			{
				const FIntPoint Sz(FMath::RoundToInt32(W * Scale), FMath::RoundToInt32(H * Scale));
				GovLine = FString::Printf(TEXT("%d %% of %d x %d · the card %.1f ms of %.1f"), FMath::RoundToInt32(G.ScreenPct), Sz.X, Sz.Y, G.GpuMs, G.TargetMs);
				if (!G.bGpuBound) { GovLine = FString::Printf(TEXT("The game itself takes %.0f ms a frame: a lower resolution would not help"), G.GameMs); NowC = P->Warn; }
			}
			const float Top = Row(TEXT("Now"), nullptr);
			D.TextBox(Rx - 420.0f, Top + 12.0f, 20.0f, GovLine, FWbFont::W(500, 12.0f), NowC, 420.0f, 1.0f);
		}
	}
	else if (SettingsTab == 1)
	{
		int32* Six[7] = { &Set.Shadows, &Set.Gi, &Set.Cover, &Set.Life, &Set.Aa, &Set.ViewDist, &Set.Textures };
		int32 Overall = 4;
		// perf-gpu decides what each preset sets (WbGraphics::Preset).
		int32 Pre[4][7];
		for (int32 p = 0; p < 4; ++p)
		{
			FWbGraphicsLevels G;
			WbGraphics::Preset(p, G);
			const int32 V[7] = { G.Shadows, G.Gi, G.Cover, G.Life, G.Aa, G.ViewDist, G.Textures };
			for (int32 k = 0; k < 7; ++k) { Pre[p][k] = V[k]; }
		}
		for (int32 p = 0; p < 4; ++p)
		{
			bool bSame = true;
			for (int32 k = 0; k < 7; ++k) { bSame &= *Six[k] == Pre[p][k]; }
			if (bSame) { Overall = p; }
		}
		static const TArray<FString> OverallNames = { TEXT("Low"), TEXT("Medium"), TEXT("High"), TEXT("Ultra"), TEXT("Custom") };
		// big maps and memory: the card's memory and the preset made for it.
		static FString OverallHint;
		if (OverallHint.IsEmpty())
		{
			const int64 Mb = WbGraphics::VideoMemoryMB();
			OverallHint = Mb > 0 ? FString::Printf(TEXT("Sets everything below. %s suits this card's %.0f GB."), *OverallNames[WbGraphics::Recommended()], Mb / 1024.0)
				: FString(TEXT("Sets everything below. Change one and this reads Custom."));
		}
		if (SegRow(TEXT("set.overall"), TEXT("Overall"), *OverallHint, OverallNames, Overall, true) && Overall < 4)
		{
			for (int32 k = 0; k < 7; ++k) { *Six[k] = Pre[Overall][k]; }
			bChanged = true;
		}
		// Each switch says what it costs, from perf-gpu's measurements at 3440 x 1440 (WbGraphics::CostMs, against Ultra).
		const auto Cost = [](const TCHAR* Switch, int32 Level, const TCHAR* Hint) -> FString
		{
			const float Ms = Level >= 3 ? -WbGraphics::CostMs(Switch, 0) : WbGraphics::CostMs(Switch, Level);
			if (FMath::Abs(Ms) < 0.15f) { return Hint; }
			return Level >= 3 ? FString::Printf(TEXT("%s Ultra takes %.1f ms more a frame than Low."), Hint, FMath::Abs(Ms))
				: FString::Printf(TEXT("%s This level saves %.1f ms a frame against Ultra."), Hint, FMath::Abs(Ms));
		};
		bChanged |= SegRow(TEXT("set.shadows"), TEXT("Shadows"), *Cost(TEXT("Shadows"), Set.Shadows, TEXT("Sharper and further shadows.")), Levels(), Set.Shadows, true);
		bChanged |= SegRow(TEXT("set.gi"), TEXT("Global illumination"), *Cost(TEXT("Gi"), Set.Gi, TEXT("Light that bounces: the glow under trees and in station roofs.")), Levels(), Set.Gi, true);
		bChanged |= SegRow(TEXT("set.cover"), TEXT("Ground cover"), *Cost(TEXT("Cover"), Set.Cover, TEXT("Grass, crops and wild flowers.")), Levels(), Set.Cover, true);
		bChanged |= SegRow(TEXT("set.life"), TEXT("Life"), *Cost(TEXT("Life"), Set.Life, TEXT("How near people and animals must be to move.")), Levels(), Set.Life, true);
		bChanged |= SegRow(TEXT("set.aa"), TEXT("Anti-aliasing"), *Cost(TEXT("Aa"), Set.Aa, TEXT("Smooth edges on rails, fences and roofs.")), Levels(), Set.Aa, true);
		bChanged |= SegRow(TEXT("set.view"), TEXT("View distance"), *Cost(TEXT("ViewDist"), Set.ViewDist, TEXT("How far away trees, houses and trains are still drawn.")), Levels(), Set.ViewDist, true);
		bChanged |= SegRow(TEXT("set.textures"), TEXT("Textures"), *Cost(TEXT("Textures"), Set.Textures, TEXT("How much of the art stays sharp; lower it on 8 GB cards.")), Levels(), Set.Textures, true);
	}
	else if (SettingsTab == 2)
	{
		// Night 4: the language, first (each language in its own name, so anyone finds theirs).
		{
			TArray<FString> LangNames;
			for (const TPair<FString, FString>& Lg : WbLanguages()) { LangNames.Add(Lg.Value); }
			int32 LangAt = Set.Language >= 0 ? Set.Language : (WbLanguage() == TEXT("nl") ? 1 : 0);
			if (SegRow(TEXT("set.lang"), TEXT("Language"), nullptr, LangNames, LangAt, false)) { Set.Language = LangAt; bChanged = true; }
		}
		// The size changes when the slider is let go: an interface that resizes under the hand cannot be dragged.
		int32 Shown = ScaleDrag >= 0 ? ScaleDrag : Set.ScalePct;
		if (SliderRow(TEXT("set.scale"), TEXT("Interface size"), TEXT("From 75% to 150%. 100% is tuned for a 1440p monitor."), Shown, 75, 150, 5, TEXT("%"))) { ScaleDrag = Shown; }
		if (ScaleDrag >= 0 && !Held(MakeId(TEXT("set.scale"))))
		{
			if (ScaleDrag != Set.ScalePct) { Set.ScalePct = ScaleDrag; bChanged = true; }
			ScaleDrag = -1;
		}
		static const TArray<FString> Names = { TEXT("Towns and stations"), TEXT("Towns only"), TEXT("None") };
		bChanged |= SegRow(TEXT("set.names"), TEXT("Names in the world"), *(TEXT("Towns read from far, stations from nearer. ") + KeyText(TEXT("view.labels")) + TEXT(" hides them all for a moment.")), Names, Set.Labels, true);
		static const TArray<FString> Themes = { TEXT("Dark"), TEXT("Light") };
		int32 Light = Set.bLight ? 1 : 0;
		if (SegRow(TEXT("set.theme"), TEXT("Theme"), TEXT("Both themes are the same interface in different colours."), Themes, Light, false)) { Set.bLight = Light == 1; bChanged = true; }
		bChanged |= SwitchRow(TEXT("set.blur"), TEXT("Blur behind panels"), TEXT("Turn off on slower graphics cards. Panels become solid."), Set.bBlur);
		// see: the cutaway (WbCutaway.cpp)
		static const TArray<FString> SeeNames = { TEXT("With a tool"), TEXT("Always"), TEXT("Never") };
		bChanged |= SegRow(TEXT("set.see"), TEXT("Cut away buildings"), *(TEXT("Tall buildings that hide the streets round the pointer sink to their ground floor. ") + KeyText(TEXT("view.see")) + TEXT(" does it to every building in view.")), SeeNames, Set.SeeThrough, true);
	}
	else if (SettingsTab == 3)
	{
		bChanged |= SwitchRow(TEXT("set.edge"), TEXT("Edge scrolling"), TEXT("Move the view when the pointer touches the screen edge."), Set.bEdgeScroll);
		bChanged |= SliderRow(TEXT("set.pan"), TEXT("Pan speed"), nullptr, Set.PanPct, 25, 200, 5, TEXT("%"));
		bChanged |= SliderRow(TEXT("set.turn"), TEXT("Turn speed"), nullptr, Set.TurnPct, 25, 200, 5, TEXT("%"));
		bChanged |= SliderRow(TEXT("set.zoom"), TEXT("Zoom speed"), nullptr, Set.ZoomPct, 25, 200, 5, TEXT("%"));
		bChanged |= SwitchRow(TEXT("set.invturn"), TEXT("Invert turning"), TEXT("Dragging right turns the view left."), Set.bInvertTurn);
		bChanged |= SwitchRow(TEXT("set.invzoom"), TEXT("Invert zoom"), TEXT("Wheel up moves away."), Set.bInvertZoom);
		// Every key, by group: click one, press the new key.
		const TCHAR* Group = nullptr;
		for (const FWbKeyDef& Def : WbKeyDefs())
		{
			const FString IdStr = Def.Id.ToString();
			FString Label = Def.Label;
			// A mode's n-th tool is named per mode now.
			if (IdStr.StartsWith(TEXT("tool.")) && IdStr.Mid(5).IsNumeric())
			{
				const int32 N = FCString::Atoi(*IdStr.Mid(5));
				TArray<FString> Names;
				static const TCHAR* const Modes[] = { TEXT("rail"), TEXT("road"), TEXT("water"), TEXT("air") };
				for (const TCHAR* Mo : Modes)
				{
					const TArray<int32> Mine = ModeTools(Mo);
					if (N >= 1 && Mine.IsValidIndex(N - 1) && Model.Tools.IsValidIndex(Mine[N - 1])) { Names.Add(Model.Tools[Mine[N - 1]].Name); }
				}
				if (Names.Num() == 0) { continue; }      // no mode has an n-th tool in this game
				Label = FString::Join(Names, TEXT(", "));
			}
			if (!Group || FCString::Strcmp(Group, Def.Group) != 0)
			{
				Group = Def.Group;
				HLine(Page.X, Y, Page.W, P->Line);
				D.TextBox(Lx, Y + 10.0f, 16.0f, Group, FWbFont::W(600, 11.0f), P->Text2);
				Y += 30.0f;
			}
			HLine(Page.X, Y, Page.W, P->Line);
			D.TextBox(Lx, Y + 4.0f, 20.0f, Label, FWbFont::W(400, 12.0f), P->Text);
			const bool bTaking = KeyCapture == Def.Id;
			const FString Shown = bTaking ? FString(TEXT("Press a key")) : WbKeyLabel(KeyOf(Def.Id));
			const float Cw = bTaking ? D.TextW(Shown, FWbFont::W(500, 11.0f)) + 16.0f : KeyChipWidth(Shown) + 6.0f;
			const FWbRect Cap(Rx - Cw, Y + 3.5f, Cw, 21.0f);
			const uint32 Id = MakeId(MakeId(TEXT("set.key")), GetTypeHash(Def.Id));
			bool bHover = false;
			Mark(TEXT("key:") + IdStr, Cap);
			if (Click(Id, Cap, &bHover)) { KeyCapture = bTaking ? FName() : Def.Id; }
			if (bTaking)
			{
				D.Fill(Cap, P->Select, 4.0f);
				D.Stroke(Cap, P->Accent, 4.0f);
				D.TextBox(Cap.X, Cap.Y + 0.5f, 20.0f, Shown, FWbFont::W(500, 11.0f), P->AccentText, Cap.W, 0.5f);
			}
			else
			{
				if (bHover) { D.Fill(Cap, P->Press, 4.0f); Tip(Cap, FWbTip{ TEXT("Change key"), FString(), TEXT("Click, then press the new key. Esc keeps the old one.") }); }
				KeyChip(Cap.X + 3.0f, Cap.Y + 3.0f, Shown);
			}
			Y += 28.0f;
		}
	}
	else if (SettingsTab == 4)
	{
		static const TArray<FString> AutoNames = { TEXT("Every month"), TEXT("Every 3 months"), TEXT("Every 6 months"), TEXT("Every year"), TEXT("Never") };
		static const int32 Autos[5] = { 1, 3, 6, 12, 0 };
		int32 AutoAt = 1;
		for (int32 i = 0; i < 5; ++i) { if (Autos[i] == Set.AutosaveMonths) { AutoAt = i; } }
		if (SelectRow(TEXT("set.autosave"), TEXT("Save automatically"), TEXT("Autosaves are kept apart from your own saves; the last three stay."), AutoNames, AutoAt)) { Set.AutosaveMonths = Autos[AutoAt]; bChanged = true; }
		static const TArray<FString> Speeds = { TEXT("Paused"), TEXT("Normal"), TEXT("Fast") };
		bChanged |= SegRow(TEXT("set.startspeed"), TEXT("Speed when a game opens"), nullptr, Speeds, Set.StartSpeed, true);
		bChanged |= SwitchRow(TEXT("set.guide"), TEXT("Guide"), TEXT("Shows the next step while you learn the game."), Set.bGuide);
		{
			// In a game: that game's rule (saved with it), switched at once; outside one: what a new game starts with.
			bool bCrash = GameCrashes >= 0 ? GameCrashes == 1 : Set.bCrashes;
			const bool bWas = bCrash;
			SwitchRow(TEXT("set.crashes"), TEXT("Train crashes"), TEXT("Trains that no signal keeps apart can collide; a wreck blocks the line for a couple of weeks."), bCrash);
			if (bCrash != bWas)
			{
				Set.bCrashes = bCrash; bChanged = true;
				if (GameCrashes >= 0) { CrashesAsk = bCrash ? 1 : 0; GameCrashes = CrashesAsk; }
			}
		}
		static const TArray<FString> UnitNames = { TEXT("km/h, metres"), TEXT("mph, yards") };
		bChanged |= SegRow(TEXT("set.units"), TEXT("Speeds and distances"), nullptr, UnitNames, Set.Units, true);
	}
	else
	{
		bChanged |= SliderRow(TEXT("set.master"), TEXT("Everything"), nullptr, Set.Master, 0, 100, 5, TEXT("%"));
		bChanged |= SliderRow(TEXT("set.music"), TEXT("Music"), nullptr, Set.Music, 0, 100, 5, TEXT("%"));
		bChanged |= SliderRow(TEXT("set.effects"), TEXT("Effects"), TEXT("Vehicles, building and the interface."), Set.Effects, 0, 100, 5, TEXT("%"));
		bChanged |= SliderRow(TEXT("set.ambience"), TEXT("Ambience"), TEXT("Towns, weather, birds."), Set.Ambience, 0, 100, 5, TEXT("%"));
		HLine(Page.X, Y, Page.W, P->Line);
		D.TextBox(Lx, Y + 12.0f, 16.0f, TEXT("100% is the mix as it was made."), FHint, P->Text3);
		Y += 40.0f;
	}
	SettingsContentH = Y + SettingsScroll - Page.Y;
	bHitClip = false;
	D.PopClip();
	if (bScroll) { SettingsScroll = ScrollBar(MakeId(TEXT("set.scroll")), Page, SettingsContentH, SettingsScroll); }

	// foot: Reset this tab; Done
	const FWbRect Foot = ModalFoot;
	const float By = Foot.Y + 7.0f;
	const float ResetW = BtnWidth(TEXT("Reset this tab"), TEXT("undo"));
	if (Btn(MakeId(TEXT("set.reset")), FWbRect(Foot.X + 8.0f, By, ResetW, 26.0f), TEXT("Reset this tab"), TEXT("undo"), EWbBtn::Ghost))
	{
		const FWbSettings Def;
		switch (SettingsTab)
		{
		case 0: Set.WindowMode = Def.WindowMode; Set.ResX = Def.ResX; Set.ResY = Def.ResY; Set.FrameCap = Def.FrameCap; Set.bVSync = Def.bVSync; Set.bHoldRefresh = Def.bHoldRefresh; Set.MinScreenPct = Def.MinScreenPct; break;
		case 1: Set.Shadows = Def.Shadows; Set.Gi = Def.Gi; Set.Cover = Def.Cover; Set.Life = Def.Life; Set.Aa = Def.Aa; Set.ViewDist = Def.ViewDist; Set.Textures = Def.Textures; break;
		case 2: Set.ScalePct = Def.ScalePct; Set.Labels = Def.Labels; Set.bLight = Def.bLight; Set.bBlur = Def.bBlur; Set.SeeThrough = Def.SeeThrough; break;
		case 3: Set.bEdgeScroll = Def.bEdgeScroll; Set.bInvertTurn = Def.bInvertTurn; Set.bInvertZoom = Def.bInvertZoom; Set.PanPct = Def.PanPct; Set.TurnPct = Def.TurnPct; Set.ZoomPct = Def.ZoomPct; Set.Keys.Reset(); break;
		case 4: Set.AutosaveMonths = Def.AutosaveMonths; Set.StartSpeed = Def.StartSpeed; Set.Units = Def.Units; break;
		default: Set.Master = Def.Master; Set.Music = Def.Music; Set.Effects = Def.Effects; Set.Ambience = Def.Ambience; break;
		}
		KeyCapture = NAME_None;
		bChanged = true;
	}
	const float DoneW = BtnWidth(TEXT("Done"), nullptr, TEXT("Esc"));
	const FWbRect DoneR(Foot.R() - 8.0f - DoneW, By, DoneW, 26.0f);
	const bool bDone = Btn(MakeId(TEXT("set.done")), DoneR, TEXT("Done"), nullptr, EWbBtn::Primary, nullptr, TEXT("Esc"));
	D.TextBox(Foot.X, By + 5.0f, 16.0f, TEXT("Changes apply at once and are kept."), FHint, P->Text3, DoneR.X - 6.0f - Foot.X, 1.0f);
	EndModal();
	if (bChanged) { SettingsChanged(SettingsTab); }
	if (bDone || bClose) { PopScreen(); }
}

// ------------------------------------------------------------------------------------------------ new game

void FWbUi::ReadShowcases()
{
	bShowcasesRead = true;
	Showcases.Reset();
	const FString Dir = Wb::DataDir() / TEXT("content") / TEXT("showcase");
	TArray<FString> Files;
	IFileManager::Get().FindFiles(Files, *(Dir / TEXT("showcase_*.json")), true, false);
	for (const FString& F : Files)
	{
		FString Text;
		TSharedPtr<FJsonObject> J;
		if (!FFileHelper::LoadFileToString(Text, *(Dir / F)) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), J) || !J.IsValid()) { continue; }
		FShowcase S;
		S.Year = int32(J->GetNumberField(TEXT("year")));
		J->TryGetStringField(TEXT("title"), S.Title);
		// "1905 · Steam, sail ..." : the card writes the year itself
		{
			const FString YearDot = FString::Printf(TEXT("%d \u00B7 "), S.Year);
			if (S.Title.StartsWith(YearDot)) { S.Title.RightChopInline(YearDot.Len()); }
			else if (S.Title.Len() > 7 && FChar::IsDigit(S.Title[0]) && S.Title.Mid(4, 3) == TEXT(" \u00B7 ")) { S.Title.RightChopInline(7); }
		}
		FString Save;
		if (!J->TryGetStringField(TEXT("save"), Save) || !FPaths::FileExists(Dir / Save)) { continue; }      // no save: no card
		S.Json = Dir / F;
		// The picture: the save's own, else 2d's painting of the era (game/Content/Ui/Showcase), else the era's loading picture.
		FString Pic;
		J->TryGetStringField(TEXT("picture"), Pic);
		// 2d's paintings are one per era (1850 1905 1935 1965 1995 2030); a showcase of 1852 takes the nearest.
		static const int32 PaintedEras[] = { 1850, 1905, 1935, 1965, 1995, 2030, 2048 };
		FString Painted;
		int32 Era = -10000;
		for (int32 E : PaintedEras)
		{
			const FString File = FWbUiTheme::Dir() / TEXT("Showcase") / FString::Printf(TEXT("showcase_%d.jpg"), E);
			if (FMath::Abs(E - S.Year) < FMath::Abs(Era - S.Year) && FPaths::FileExists(File)) { Era = E; Painted = File; }
		}
		S.Picture = !Painted.IsEmpty() ? Painted : !Pic.IsEmpty() && FPaths::FileExists(Dir / Pic) ? Dir / Pic : FWbLoading::EraPicture(S.Year);
		Showcases.Add(MoveTemp(S));
	}
	Showcases.Sort([](const FShowcase& A, const FShowcase& B) { return A.Year < B.Year; });
	UE_LOG(LogTemp, Display, TEXT("LogWb: interface: %d showcase games in %s"), Showcases.Num(), *Dir);
}

void FWbUi::DrawNewGame()
{
	// One screen: the company, the county (the 4 km decades county, Marlvale, Hollowbrook, or a county from a seed),
	// when it begins (any year from 1850 to 2050, with the eras' presets; Hollowbrook stays in spring 1905), how it
	// plays (the tier) and how fast its years go.
	bool bClose = false;
	if (!bShowcasesRead) { ReadShowcases(); }
	// Night 4: under the county and the rules, a row of games already running (fleet's showcase saves), one per era.
	const float ShowH = Showcases.Num() > 0 ? 186.0f : 0.0f;
	const FWbRect Body0 = BeginModal(TEXT("New game"), TEXT("plus"), 1310.0f, 470.0f + ShowH, 45.0f, &bClose);
	const FWbRect Body(Body0.X, Body0.Y, Body0.W, 470.0f);
	const FWbFont FHead = FWbFont::W(600, 11.0f, 0.01f), FCap = FWbFont::W(400, 11.0f), FT = FWbFont::W(600, 13.0f), FBody = FWbFont::W(400, 13.0f);
	const float ColW = 870.0f;
	FWbUiAction Ask;
	NgYear = FMath::Clamp(NgYear, 1850, 2050);
	const bool bHollow = NgMap == 3, bRegion = NgMap == 6;      // night 3: the 32 km region starts from a made save, in 1935
	// Quality pass: with perf-cpu's region maker in the build the region is made for any year, on its own thread.
	const bool bRegionAnyYear = bRegion && FWbUi::bRegionMaker;
	const int32 YearNow = bHollow ? 1905 : bRegion && !bRegionAnyYear ? 1935 : NgYear;      // Hollowbrook is kept as it was made; the year chosen waits for the others
	// ---- left: the company, the county, when it begins ----
	{
		const float X = Body.X + 10.0f, Wd = ColW - 20.0f;
		D.TextBox(X, Body.Y + 8.0f, 20.0f, TEXT("Your company"), FHead, P->Text2);
		const FWbRect NameR(X, Body.Y + 30.0f, Wd, 26.0f);
		Mark(TEXT("company name"), NameR);
		Field(MakeId(TEXT("ng.company")), NameR, NgCompany, TEXT("Name your company"), TEXT("edit"), false, 30);
		HLine(Body.X, Body.Y + 64.0f, ColW, P->Line);
		D.TextBox(X, Body.Y + 73.0f, 20.0f, TEXT("The county"), FHead, P->Text2);
		// Four cards: Marlvale and Sallowwold (the coast) each in two sizes, switched on the card; Hollowbrook; a seed's.
		// A card shows the size last chosen on it (Marlvale 4 km and Sallowwold 2 km at first).
		static const int32 Sizes[2][2] = { { 0, 2 }, { 4, 5 } };      // a sized card's slots: 2 km, 4 km
		if (NgMap == 0 || NgMap == 2) { NgCardSlot[0] = NgMap; }
		if (NgMap == 4 || NgMap == 5) { NgCardSlot[1] = NgMap; }
		const int32 Order[5] = { NgCardSlot[0], NgCardSlot[1], 3, 6, 1 };
		const float CardW = (Wd - 32.0f) / 5.0f;
		for (int32 k = 0; k < 5; ++k)
		{
			const int32 i = Order[k];
			const int32 Sized = k < 2 ? k : -1;      // which pair of sizes this card switches between
			// .mapcard: the map's picture with its towns named, the county's name, a line about it
			const FWbRect Card(X + (CardW + 8.0f) * k, Body.Y + 95.0f, CardW, 248.0f);
			const uint32 Id = MakeId(MakeId(TEXT("ng.card")), uint32(i));
			const FWbRect Shot(Card.X + 9.0f, Card.Y + 9.0f, Card.W - 18.0f, 150.0f);
			const FWbRect SeedRow(Shot.X + 6.0f, Shot.B() - 36.0f, Shot.W - 12.0f, 30.0f);
			bool bHover = false, bHeld = false;
			// The size switch of a sized card: two chips over the picture's top left; each is its map's script mark.
			const FWbRect SizeRow(Shot.X + 6.0f, Shot.Y + 6.0f, 2.0f * 38.0f + 2.0f, 20.0f);
			const bool bOnSize = Sized >= 0 && SizeRow.Contains(In.Mouse);
			if (Sized < 0) { Mark(i == 3 ? TEXT("card hollowbrook") : i == 6 ? TEXT("card region") : TEXT("card county"), Card); }
			const bool bOnSeed = i == 1 && SeedRow.Contains(In.Mouse);
			if (!bOnSeed && !bOnSize && Click(Id, Card, &bHover, &bHeld)) { NgMap = i; }
			const bool bOn = Sized >= 0 ? (NgMap == Sizes[Sized][0] || NgMap == Sizes[Sized][1]) : NgMap == i;
			D.Fill(Card, bOn ? P->Select : bHeld ? P->Press : FWbCol::Mix(P->Raise, P->Hover, Anim(Id, bHover ? 1.0f : 0.0f, 80.0f)), 8.0f);
			if (bOn || bHover) { D.Stroke(Card, P->Accent.MulA(bOn ? 1.0f : 0.5f), 8.0f, bOn ? 1.5f : 1.0f, false); }
			D.Fill(Shot, P->Well, 6.0f);
			const bool bBusy = i == 1 && bNgBusy;
			if (UTexture* Tex = NgPreview[i].Get())
			{
				const FBox2f UV = CoverUV(1.0f, Shot.W / Shot.H);
				D.Image(Tex, Shot, FWbCol(1, 1, 1, bBusy ? 0.35f : 1.0f), UV, FVector4f(3, 3, 3, 3), true);
				if (!bBusy)
				{
					D.PushClip(Shot);
					// Every town a dot; names in the order the map lists them (the market town first), each only where it
					// does not cover a name already written (a busy 4 km county has more towns than its picture has room).
					TArray<FWbRect> Placed;
					if (Sized >= 0) { Placed.Add(SizeRow); }      // the size switch keeps its corner
					for (const FNgTown& Town : NgTowns[i])
					{
						const float U = (Town.At.X - UV.Min.X) / (UV.Max.X - UV.Min.X), V = (Town.At.Y - UV.Min.Y) / (UV.Max.Y - UV.Min.Y);
						if (U < 0.02f || U > 0.98f || V < 0.02f || V > 0.98f) { continue; }
						const float Px = Shot.X + U * Shot.W, Py = Shot.Y + V * Shot.H;
						const FWbFont Fn = FWbFont::W(600, 10.0f, 0.01f);
						const float Tw = D.TextW(Town.Name, Fn);
						const float Lx = FMath::Clamp(Px - Tw * 0.5f - 4.0f, Shot.X + 3.0f, Shot.R() - Tw - 11.0f);
						const float Floor = i == 1 ? SeedRow.Y - 2.0f : Shot.B() - 2.0f;
						const float Ly = Py + 5.0f + 14.0f > Floor ? FMath::Min(Py - 19.0f, Floor - 14.0f) : Py + 5.0f;
						D.Fill(FWbRect(Px - 3.0f, Py - 3.0f, 6.0f, 6.0f), FWbCol(0.0f, 0.0f, 0.0f, 0.55f), 3.0f);
						D.Fill(FWbRect(Px - 2.0f, Py - 2.0f, 4.0f, 4.0f), FWbCol(1.0f, 1.0f, 1.0f, 0.95f), 2.0f);
						const FWbRect Box(Lx - 2.0f, Ly - 2.0f, Tw + 12.0f, 18.0f);
						bool bFree = true;
						for (const FWbRect& Pr : Placed) { bFree &= Box.R() < Pr.X || Pr.R() < Box.X || Box.B() < Pr.Y || Pr.B() < Box.Y; }
						if (!bFree) { continue; }
						Placed.Add(Box);
						D.Fill(FWbRect(Lx, Ly, Tw + 8.0f, 14.0f), P->OnImage, 2.0f);
						D.TextBox(Lx + 4.0f, Ly, 14.0f, Town.Name, Fn, P->OnImageText);
					}
					D.PopClip();
				}
			}
			if (i == 6)
			{
				// Quality pass: the region is made when the game starts, so it has no map to show yet: its card shows the
				// era's picture for the year chosen (the loading curtain's, GPT image) under the size.
				const FString Pic = FWbLoading::EraPicture(NgYear);
				if (Pic != RegionCardPicturePath) { RegionCardPicturePath = Pic; RegionCardPicture.Reset(!Pic.IsEmpty() ? FImageUtils::ImportFileAsTexture2D(Pic) : nullptr); }
				if (RegionCardPicture.IsValid())
				{
					const float Ar = float(RegionCardPicture->GetSizeX()) / FMath::Max(1.0f, float(RegionCardPicture->GetSizeY()));
					D.Image(RegionCardPicture.Get(), Shot, FWbCol(1, 1, 1, 1), CoverUV(Ar, Shot.W / Shot.H), FVector4f(3, 3, 3, 3), true);
					const FWbRect Tag(Shot.X + 6.0f, Shot.B() - 26.0f, 56.0f, 20.0f);
					D.Fill(Tag, P->OnImage, 3.0f);
					D.TextBox(Tag.X, Tag.Y, 20.0f, TEXT("32 km"), FWbFont::W(700, 12.0f), P->OnImageText, Tag.W, 0.5f);
				}
				else
				{
					Ico(TEXT("aircraft"), Shot.X + Shot.W * 0.5f - 16.0f, Shot.Y + 44.0f, 32.0f, P->Text2);
					D.TextBox(Shot.X, Shot.Y + 84.0f, 26.0f, TEXT("32 km"), FWbFont::W(700, 20.0f), P->Text, Shot.W, 0.5f);
				}
			}
			if (bBusy)
			{
				D.TextBox(Shot.X, Shot.Y + 52.0f, 16.0f, TEXT("Making the county"), FWbFont::W(600, 11.0f), P->Text2, Shot.W, 0.5f);
				const FWbRect Rail(Shot.X + 36.0f, Shot.Y + 74.0f, Shot.W - 72.0f, 3.0f);
				D.Fill(Rail, P->LineStrong, 1.5f);
				const float U = bCapture ? 0.5f : float(FMath::Fmod(Now, 1.2) / 1.2);
				D.Fill(FWbRect(Rail.X + (Rail.W - 28.0f) * (0.5f - 0.5f * FMath::Cos(U * 2.0f * PI)), Rail.Y, 28.0f, 3.0f), P->Accent, 1.5f);
			}
			if (Sized >= 0)
			{
				static const TCHAR* const SizeNames[2] = { TEXT("2 km"), TEXT("4 km") };
				static const TCHAR* const SizeMarks[2][2] = { { TEXT("card marlvale"), TEXT("card decades") }, { TEXT("card sallowwold"), TEXT("card sallowwold 4km") } };
				for (int32 z = 0; z < 2; ++z)
				{
					const FWbRect Chip(SizeRow.X + z * 40.0f, SizeRow.Y, 38.0f, 20.0f);
					const uint32 ZId = MakeId(MakeId(TEXT("ng.size")), uint32(Sized * 2 + z));
					bool bZHover = false;
					const bool bZOn = i == Sizes[Sized][z];
					Mark(SizeMarks[Sized][z], Chip);
					if (Click(ZId, Chip, &bZHover)) { NgMap = Sizes[Sized][z]; NgCardSlot[Sized] = NgMap; }
					D.Fill(Chip, bZOn ? P->Accent : bZHover ? P->OnImage.MulA(0.95f) : P->OnImage.MulA(0.75f), 10.0f);
					D.TextBox(Chip.X, Chip.Y, 20.0f, SizeNames[z], FWbFont::W(600, 11.0f), bZOn ? P->TextOnAccent : P->OnImageText, Chip.W, 0.5f);
				}
			}
			if (i == 1)
			{
				D.Fill(SeedRow, P->OnImage, 4.0f);
				D.TextBox(SeedRow.X + 8.0f, SeedRow.Y + 7.5f, 15.0f, TEXT("Seed"), FCap, P->OnImageText);
				const float SeedL = FMath::Max(38.0f, 8.0f + D.TextW(TEXT("Seed"), FCap) + 6.0f);      // the label's width in the language in use
				const FWbRect SeedR(SeedRow.X + SeedL, SeedRow.Y + 4.0f, SeedRow.W - SeedL - 6.0f - 22.0f - 4.0f, 22.0f);
				Mark(TEXT("seed"), SeedR);
				const uint32 SeedId = MakeId(TEXT("ng.seed"));
				const bool bWas = TextId == SeedId;
				Field(SeedId, SeedR, NgSeedText, TEXT("1 to 9999"), nullptr, true, 6, true);
				const FWbRect RollR(SeedR.R() + 6.0f, SeedRow.Y + 4.0f, 22.0f, 22.0f);
				const FWbTip Tr{ TEXT("Another county"), FString(), TEXT("Rolls a new seed. The same seed always makes the same county.") };
				const bool bRoll = IconBtn(MakeId(TEXT("ng.roll")), RollR, TEXT("replace"), false, &Tr, true);
				Mark(TEXT("roll"), RollR);
				if (bRoll) { NgSeedText = FString::FromInt(FMath::RandRange(1, 9999)); }
				const int32 Typed = FCString::Atoi(*NgSeedText);
				if ((bRoll || (bWas && TextId != SeedId)) && Typed > 0 && Typed != NgSeed)
				{
					NgSeed = Typed; NgMap = 1;
					Ask.Type = EWbAct::Preview; Ask.List = { NgSeed };
				}
				else if (bWas && TextId != SeedId && Typed <= 0) { NgSeedText = FString::FromInt(NgSeed); }
			}
			const FString Title = i == 0 || i == 2 ? FString(TEXT("Marlvale")) : i == 4 || i == 5 ? FString(TEXT("Sallowwold, coast")) : i == 3 ? FString(TEXT("Hollowbrook")) : i == 6 ? FString(TEXT("Region, 32 km"))
				: NgCountyName.IsEmpty() ? FString(TEXT("A new county")) : NgCountyName;
			D.TextBox(Shot.X, Card.Y + 167.0f, 20.0f, Title, FT, P->Text);
			float Ty = Card.Y + 187.0f;
			const FString Note = i == 2 ? FString(TEXT("Four kilometres across: room for a town to become a city over the decades."))
				: i == 3 ? FString(TEXT("A village in a river valley, half a kilometre across, in spring 1905."))
				: i == 6 ? FString(TEXT("A large region for aircraft: towns far apart, from 1935."))
				: i == 4 ? FString(TEXT("Towns on a river that meets the sea to the east: ports and ships, two kilometres across."))
				: i == 5 ? FString(TEXT("Four kilometres of farmland and coast: room for sea ports to grow over the decades."))
				: !NgNote[i].IsEmpty() ? NgNote[i] : i == 0 ? FString(TEXT("Three towns on a river, two kilometres across. The first county.")) : FString(TEXT("A new county, made from a seed."));
			for (const FString& Ln : WrapText(D, Note, FCap, Shot.W)) { D.TextBox(Shot.X, Ty, 15.0f, Ln, FCap, P->Text2); Ty += 15.0f; }
		}
		// The company's name follows the county until the player types one of their own.
		{
			const FString Want = NgMap == 1 && !NgCountyName.IsEmpty() ? NgCountyName + TEXT(" Railway") : bHollow ? FString(TEXT("Hollowbrook Valley Railway")) : bRegion ? FString(TEXT("Wychham Region Transport")) : NgMap >= 4 ? FString(TEXT("Sallowwold Railway")) : FString(TEXT("Marlvale Railway"));
			if (NgCompany == NgCompanyAuto && Want != NgCompanyAuto && TextId != MakeId(TEXT("ng.company"))) { NgCompany = Want; NgCompanyAuto = Want; }
		}
		// ---- when it begins: any year, the eras' first years as presets, and what that era gives ----
		HLine(Body.X, Body.Y + 351.0f, ColW, P->Line);
		D.TextBox(X, Body.Y + 360.0f, 20.0f, TEXT("When it begins"), FHead, P->Text2);
		static const TArray<FString> YearPresets = { TEXT("1850"), TEXT("1905"), TEXT("1920"), TEXT("1955"), TEXT("1995"), TEXT("2030") };
		if (bHollow || (bRegion && !bRegionAnyYear)) { D.TextBox(X, Body.Y + 386.0f, 20.0f, bHollow ? TEXT("Hollowbrook is kept as it was: spring 1905.") : TEXT("The region begins in 1935."), FBody, P->Text2); }
		else
		{
			int32 PresetAt = INDEX_NONE;
			for (int32 p = 0; p < YearPresets.Num(); ++p) { if (FCString::Atoi(*YearPresets[p]) == NgYear) { PresetAt = p; } }
			{
				float Bx = X + 3.0f;
				for (int32 p = 0; p < YearPresets.Num(); ++p)
				{
					const float Bw = FMath::Max(26.0f, 12.0f + D.TextW(YearPresets[p], FWbFont::W(p == PresetAt ? 600 : 500, 12.0f)));
					Mark(TEXT("year:") + YearPresets[p], FWbRect(Bx, Body.Y + 385.0f, Bw, 22.0f));
					Bx += Bw + 1.0f;
				}
			}
			float SegW = 0.0f;
			const int32 NewPreset = Seg(MakeId(TEXT("ng.year")), X, Body.Y + 382.0f, YearPresets, TArray<FString>(), PresetAt, true, &SegW);
			if (NewPreset != PresetAt && YearPresets.IsValidIndex(NewPreset)) { NgYear = FCString::Atoi(*YearPresets[NewPreset]); NgYearText = YearPresets[NewPreset]; }
			// Any other year, typed.
			D.TextBox(X + SegW + 14.0f, Body.Y + 386.0f, 20.0f, TEXT("or"), FCap, P->Text3);
			const FWbRect YearR(X + SegW + 34.0f, Body.Y + 383.0f, 64.0f, 26.0f);
			Mark(TEXT("year"), YearR);
			const uint32 YearId = MakeId(TEXT("ng.yearfield"));
			const bool bYearWas = TextId == YearId;
			if (!bYearWas && TextId != YearId) { NgYearText = FString::FromInt(NgYear); }
			Field(YearId, YearR, NgYearText, TEXT("Year"), nullptr, true, 4);
			if (bYearWas && TextId != YearId)
			{
				const int32 Typed = FCString::Atoi(*NgYearText);
				if (Typed >= 1000) { NgYear = FMath::Clamp(Typed, 1850, 2050); }
				NgYearText = FString::FromInt(NgYear);
			}
		}
		// The era of that year, and what it gives.
		int32 EraAt = INDEX_NONE;
		for (int32 e = 0; e < Eras.Num(); ++e) { if (Eras[e].From <= YearNow) { EraAt = e; } }
		const FString EraId = Eras.IsValidIndex(EraAt) ? Eras[EraAt].Id : FString();
		FString Gives;
		if (YearNow >= 2030) { Gives = TEXT("The quiet years: maglevs on white guideways, electric everything, towns of glass and white concrete."); }
		else if (EraId == TEXT("contemporary")) { Gives = FString(TEXT("High-speed sets on relaid track, electric units, towns grown into cities.")) + (YearNow < 2008 ? TEXT(" Maglev guideways from 2008.") : TEXT(" Maglev guideways can be built.")); }
		else if (EraId == TEXT("cold_war")) { Gives = FString(TEXT("Diesels take over from steam; concrete estates, motorways, sodium light.")) + (YearNow < 1964 ? TEXT(" High-speed track from 1964.") : TEXT("")); }
		else if (EraId == TEXT("interwar")) { Gives = TEXT("Steam at its best, the first electric lines, buses and tarmac on the roads."); }
		else { Gives = FString(TEXT("Steam on plain track and horses in the lanes.")) + (YearNow < 1895 ? TEXT(" Overhead wires for electric trains from 1895.") : TEXT(" Wires for electric trains can be put up.")); }
		const FString EraName = Eras.IsValidIndex(EraAt) ? Eras[EraAt].Name : FString();
		float Ey = Body.Y + 418.0f;
		const float NameW = EraName.IsEmpty() ? 0.0f : D.TextBox(X, Ey, 19.0f, EraName + TEXT("."), FWbFont::W(600, 13.0f), P->Text) + 6.0f;
		TArray<FString> GivesLines = WrapText(D, Gives, FBody, Wd - NameW);
		if (GivesLines.Num() > 0) { D.TextBox(X + NameW, Ey, 19.0f, GivesLines[0], FBody, P->Text2); }
		if (GivesLines.Num() > 1) { FString Rest; for (int32 g = 1; g < GivesLines.Num(); ++g) { Rest += (g > 1 ? TEXT(" ") : TEXT("")) + GivesLines[g]; } D.TextBox(X, Ey + 19.0f, 19.0f, Rest, FBody, P->Text2); }
	}
	// ---- right: how it plays (the tier), how fast its years go (the pace), and what that means ----
	VLine(Body.X + ColW, Body.Y, Body.H, P->Line);
	{
		const float X0 = Body.X + ColW + 1.0f, X = X0 + 10.0f, Wd = Body.R() - X0 - 20.0f;
		D.TextBox(X, Body.Y + 8.0f, 20.0f, TEXT("How it plays"), FHead, P->Text2);
		const FWbVmTier* T = nullptr;
		if (Tiers.Num() == 0) { D.TextBox(X, Body.Y + 34.0f, 20.0f, TEXT("Reading the rules…"), FCap, P->Text3); }
		else
		{
			NgMode = FMath::Clamp(NgMode, 0, Tiers.Num() - 1);
			TArray<FString> Names;
			for (const FWbVmTier& Ti : Tiers) { Names.Add(Ti.Name); }
			float Bx = X + 3.0f;
			for (int32 i = 0; i < Names.Num(); ++i)
			{
				const float Bw = FMath::Max(26.0f, 12.0f + D.TextW(Names[i], FWbFont::W(i == NgMode ? 600 : 500, 12.0f)));
				Mark(Names[i], FWbRect(Bx, Body.Y + 33.0f, Bw, 22.0f));
				Bx += Bw + 1.0f;
			}
			NgMode = Seg(MakeId(TEXT("ng.tier")), X, Body.Y + 30.0f, Names, TArray<FString>(), NgMode, false);
			T = &Tiers[NgMode];
			struct FSay { const TCHAR* Id; const TCHAR* Text; };
			static const FSay Says[] = {
				{ TEXT("sandbox"), TEXT("Money without end and nothing to pay for. For building the railway you have in mind and watching it run.") },
				{ TEXT("cozy"), TEXT("Generous money, cheap to build and run, and towns that are glad of a railway. Every pound is counted; nothing hurries you.") },
				{ TEXT("easy"), TEXT("Still kind, but track and buildings cost their upkeep.") },
				{ TEXT("medium"), TEXT("Prices and fares as listed. A railway has to pay its way.") },
				{ TEXT("hard"), TEXT("Dearer to build and to run, thinner fares, and stations that start with little trust.") },
				{ TEXT("godlike"), TEXT("Little money, high prices and nothing given back. For players who know the game well.") } };
			FString Say;
			for (const FSay& S2 : Says) { if (T->Id == S2.Id) { Say = S2.Text; } }
			float Ty = Body.Y + 66.0f;
			for (const FString& Ln : WrapText(D, Say, FBody, Wd)) { D.TextBox(X, Ty, 19.0f, Ln, FBody, P->Text2); Ty += 19.0f; }
		}
		// The pace: how long a year, and a decade, takes to play at normal speed.
		HLine(X0, Body.Y + 114.0f, Body.R() - X0, P->Line);
		D.TextBox(X, Body.Y + 123.0f, 20.0f, TEXT("How fast the years go"), FHead, P->Text2);
		if (Paces.Num() > 0)
		{
			if (!Paces.IsValidIndex(NgPace)) { NgPace = 0; for (int32 p = 0; p < Paces.Num(); ++p) { if (Paces[p].bDefault) { NgPace = p; } } }
			TArray<FString> Names;
			for (const FNgPace& Pc : Paces) { Names.Add(Pc.Name); }
			float Bx = X + 3.0f;
			for (int32 i = 0; i < Names.Num(); ++i)
			{
				const float Bw = FMath::Max(26.0f, 12.0f + D.TextW(Names[i], FWbFont::W(i == NgPace ? 600 : 500, 12.0f)));
				Mark(TEXT("pace:") + Names[i], FWbRect(Bx, Body.Y + 148.0f, Bw, 22.0f));
				Bx += Bw + 1.0f;
			}
			NgPace = Seg(MakeId(TEXT("ng.pace")), X, Body.Y + 145.0f, Names, TArray<FString>(), NgPace, true);
			// Thirty ticks a second at normal speed.
			const int32 YearMin = FMath::RoundToInt(Paces[NgPace].Ticks / 30.0f / 60.0f);
			const int32 DecadeMin = YearMin * 10;
			auto Span = [](int32 Min) { return Min < 60 ? FString::Printf(TEXT("%d minutes"), Min) : Min % 60 == 0 ? FString::Printf(TEXT("%d hour%s"), Min / 60, Min >= 120 ? TEXT("s") : TEXT("")) : FString::Printf(TEXT("%d h %d min"), Min / 60, Min % 60); };
			const FString PaceLine = FString::Printf(TEXT("A year takes about %s to play, a decade about %s. The money's months keep their length on every pace."), *Span(YearMin), *Span(DecadeMin));
			float Ty = Body.Y + 180.0f;
			for (const FString& Ln : WrapText(D, PaceLine, FBody, Wd)) { D.TextBox(X, Ty, 19.0f, Ln, FBody, P->Text2); Ty += 19.0f; }
		}
		HLine(X0, Body.Y + 226.0f, Body.R() - X0, P->Line);
		D.TextBox(X, Body.Y + 235.0f, 20.0f, TEXT("What that means"), FHead, P->Text2);
		if (T)
		{
			auto Share = [](int32 Pm, const TCHAR* Zero, const TCHAR* Listed)
			{
				if (Pm == 0) { return FString(Zero); }
				if (Pm == 1000) { return FString(Listed); }
				return FString::Printf(TEXT("%d%% of the list"), FMath::RoundToInt(Pm / 10.0f));
			};
			const bool bSand = T->Id == TEXT("sandbox");
			const FString Facts[6][2] = {
				{ TEXT("Money to start"), bSand ? FString(TEXT("Unlimited")) : WbFmt::Money(T->StartMoney) },
				{ TEXT("Track, stations and trains"), Share(T->Build, TEXT("Free"), TEXT("At list prices")) },
				{ TEXT("Running a train"), Share(T->Running, TEXT("Free"), TEXT("At list prices")) },
				{ TEXT("Upkeep of track and buildings"), Share(T->Upkeep, TEXT("None"), TEXT("At list prices")) },
				{ TEXT("Fares and freight"), T->Income == 1000 ? FString(TEXT("As listed")) : FString::Printf(TEXT("%s%d%%"), T->Income > 1000 ? TEXT("+") : TEXT("−"), FMath::Abs(T->Income - 1000) / 10) },
				{ TEXT("Trains stuck for each other"), T->bAutoResolve ? FString(TEXT("The game frees them")) : T->RecallFee > 0 ? FString::Printf(TEXT("Yours to free; a recall costs %d%%"), T->RecallFee / 10) : FString(TEXT("Yours to free")) } };
			for (int32 k = 0; k < 6; ++k)
			{
				const float Ry = Body.Y + 262.0f + 22.0f * k;
				D.TextBox(X, Ry + 1.0f, 20.0f, Facts[k][0], FBody, P->Text2);
				D.TextBox(X, Ry + 1.0f, 20.0f, Facts[k][1], FWbFont::W(500, 13.0f), P->Text, Wd, 1.0f);
			}
		}
	}
	// ---- foot ----
	// ---- the showcase: a company already running in each era, to look around (fleet's saves) ----
	int32 ShowPick = -1;
	if (Showcases.Num() > 0)
	{
		const float Sy = Body.B();
		HLine(Body.X, Sy, Body.W, P->Line);
		const float X = Body.X + 10.0f, Wd = Body.W - 20.0f;
		D.TextBox(X, Sy + 8.0f, 20.0f, TEXT("Showcase"), FHead, P->Text2);
		D.TextBox(X + D.TextW(TEXT("Showcase"), FHead) + 10.0f, Sy + 8.0f, 20.0f, TEXT("A company already running, in every era: open one and look around."), FCap, P->Text3);
		const int32 N = FMath::Max(Showcases.Num(), 6);
		const float CardW = (Wd - 8.0f * (N - 1)) / N, CardH = 140.0f;
		for (int32 k = 0; k < Showcases.Num(); ++k)
		{
			FShowcase& S = Showcases[k];
			const FWbRect Card(X + (CardW + 8.0f) * k, Sy + 34.0f, CardW, CardH);
			const uint32 Id = MakeId(MakeId(TEXT("ng.show")), uint32(S.Year));
			Mark(FString::Printf(TEXT("showcase %d"), S.Year), Card);
			bool bHover = false, bHeld = false;
			if (Click(Id, Card, &bHover, &bHeld)) { ShowPick = k; }
			if (!S.Tex.IsValid() && !S.Picture.IsEmpty()) { S.Tex.Reset(FImageUtils::ImportFileAsTexture2D(S.Picture)); if (!S.Tex.IsValid()) { S.Picture.Reset(); } }
			D.Fill(Card, P->Well, 4.0f);
			if (S.Tex.IsValid())
			{
				const float Ar = float(S.Tex->GetSizeX()) / FMath::Max(1.0f, float(S.Tex->GetSizeY()));
				const float Lift = bHeld ? 0.85f : 1.0f;
				D.Image(S.Tex.Get(), Card, FWbCol(Lift, Lift, Lift, 1), CoverUV(Ar, Card.W / Card.H), FVector4f(4, 4, 4, 4), true);
			}
			// the year and the title over a dark foot, as on the loading screen
			const FWbRect Shade(Card.X, Card.B() - 52.0f, Card.W, 52.0f);
			D.FillR(Shade, FWbCol(0.0f, 0.0f, 0.0f, 0.55f), FVector4f(0, 0, 4, 4));
			D.TextBox(Card.X + 10.0f, Shade.Y + 5.0f, 22.0f, FString::FromInt(S.Year), FWbFont::W(700, 17.0f), P->OnImageText);
			D.PushClip(FWbRect(Card.X + 10.0f, Shade.Y, Card.W - 20.0f, Shade.H));
			D.TextBox(Card.X + 10.0f, Shade.Y + 28.0f, 16.0f, S.Title, FWbFont::W(500, 11.0f), P->OnImageText.MulA(0.85f), Card.W - 20.0f, 0.0f);
			D.PopClip();
			const float Glow = Anim(Id, bHover ? 1.0f : 0.0f, 80.0f);
			if (bHover) { D.Stroke(Card, P->Accent.MulA(0.5f + 0.5f * Glow), 8.0f, 1.5f, false); }
			if (bHover) { Tip(Card, FWbTip{ S.Title.IsEmpty() ? FString::Printf(TEXT("Showcase, %d"), S.Year) : FString::Printf(TEXT("%d: %s"), S.Year, *S.Title), FString(), TEXT("Opens a copy among your saved games: play on from there, or just look around.") }); }
		}
	}
	const FWbRect Foot = ModalFoot;
	const float BackW = BtnWidth(TEXT("Back"), nullptr, TEXT("Esc"));
	const bool bBack = Btn(MakeId(TEXT("ng.back")), FWbRect(Foot.X + 8.0f, Foot.Y + 10.0f, BackW, 26.0f), TEXT("Back"), nullptr, EWbBtn::Ghost, nullptr, TEXT("Esc")) || bClose;
	const bool bNoCounty = NgMap == 1 && (bNgBusy || !NgPreview[1].IsValid());
	const float StartW = BtnWidth(TEXT("Start"), nullptr, TEXT("Enter"), 2);
	const FWbRect StartR(Foot.R() - 8.0f - StartW, Foot.Y + 7.0f, StartW, 32.0f);
	const bool bStart = (Btn(MakeId(TEXT("ng.start")), StartR, TEXT("Start"), nullptr, EWbBtn::Primary, nullptr, TEXT("Enter"), 2, false, bNoCounty) || ListDo == 1) && !bNoCounty;
	ListDo = 0;
	// A county is made as it stands in its year (the towns grown, the roads paved): that takes a moment, said here.
	const FString FootNote = bRegionAnyYear ? FString(TEXT("The region is made for its year when you start: about a minute, while you watch."))
		: bRegion ? FString(TEXT("The region is loaded as it was made: towns far apart, room for airports."))
		: YearNow != 1905 ? FString::Printf(TEXT("The county is made as it stands in %d when you start: %s."), YearNow, NgMap == 2 || NgMap == 5 ? TEXT("about half a minute") : TEXT("a few seconds"))
		: NgMap == 1 ? FString(TEXT("A new county takes a few seconds to make.")) : FString(TEXT("You can save at any time; the game also saves itself."));
	D.TextBox(Foot.X, Foot.Y + 15.0f, 16.0f, FootNote, FCap, P->Text3, StartR.X - 6.0f - Foot.X, 1.0f);
	EndModal();
	if (Ask.Type != EWbAct::None && OnAction) { FString Unused; OnAction(Ask, Unused); }
	if (ShowPick >= 0)
	{
		FWbUiAction A;
		A.Type = EWbAct::Load;
		A.A = TEXT("showcase");
		A.Text = Showcases[ShowPick].Json;
		A.B = Showcases[ShowPick].Picture;      // the loading screen's picture until the save has its own
		Act(A);
	}
	else if (bStart)
	{
		FWbUiAction A;
		A.Type = EWbAct::NewGame;
		A.Text = NgCompany.TrimStartAndEnd().IsEmpty() ? FString(TEXT("Marlvale Railway")) : NgCompany.TrimStartAndEnd();
		A.A = NgMap == 1 ? TEXT("county") : NgMap == 2 ? TEXT("marlvale_512") : bHollow ? TEXT("hollowbrook") : NgMap == 4 ? TEXT("sallowwold") : NgMap == 5 ? TEXT("sallowwold_512") : bRegion ? TEXT("region") : TEXT("marlvale");
		A.B = Tiers.IsValidIndex(NgMode) ? Tiers[NgMode].Id : FString();
		A.List = { NgSeed, NgMode, YearNow, Paces.IsValidIndex(NgPace) ? Paces[NgPace].Ticks : 0 };
		Act(A);
	}
	else if (bBack) { PopScreen(); }
}

// ------------------------------------------------------------------------------------------------ credits

void FWbUi::DrawCredits()
{
	struct FPart { const TCHAR* Head; const TCHAR* Text; };
	static const FPart Parts[4] = {
		{ TEXT("Made by"), TEXT("Directed and playtested by unxsist. Designed, written, modelled and programmed with Claude, an AI model made by Anthropic.") },
		{ TEXT("Made with"), TEXT("Unreal Engine. The world is modelled with scripts in Blender. The typeface is Inter, by Rasmus Andersson, under the SIL Open Font License.") },
		{ TEXT("Generated content"), TEXT("Textures, icons, illustrations and concept pictures in this game were made with an AI image model, and the code and the 3D models were written with an AI model, under the direction of the people above. Nothing here is taken from another game.") },
		{ TEXT("With thanks"), TEXT("To OpenTTD and the transport games before it, for decades of inspiration. Freightbound is its own game: it shares none of their code, graphics, sounds or names.") } };
	const FWbFont Fp = FWbFont::W(400, 13.0f), FHead = FWbFont::W(600, 11.0f, 0.01f), FCap = FWbFont::W(400, 11.0f);
	const float Inner = 520.0f - 2.0f - 40.0f;
	TArray<FString> Wrapped[4];
	float BodyH = 18.0f + 44.0f + 14.0f + 1.0f;
	for (int32 i = 0; i < 4; ++i)
	{
		Wrapped[i] = WrapText(D, Parts[i].Text, Fp, Inner);
		BodyH += 14.0f + 20.0f + 4.0f + 19.0f * Wrapped[i].Num();
	}
	const TArray<FString> Legal = WrapText(D, TEXT("Unreal Engine is a trademark of Epic Games, Inc. Blender is a trademark of the Blender Foundation."), FCap, Inner);
	BodyH += 14.0f + 1.0f + 12.0f + 16.0f * Legal.Num() + 16.0f;
	bool bClose = false;
	const FWbRect Body = BeginModal(TEXT("Credits"), TEXT("info"), 520.0f, BodyH, 39.0f, &bClose);
	const float X = Body.X + 20.0f;
	float Y = Body.Y + 18.0f;
	// .brand.small
	if (UTexture2D* Logo = BrandLogo())
	{
		// brand: the logo small, the version beside it
		const float LogoH = 44.0f, LogoW = FMath::RoundToFloat(LogoH * float(Logo->GetSizeX()) / float(FMath::Max(Logo->GetSizeY(), 1)));
		D.Image(Logo, FWbRect(X, Y, LogoW, LogoH));
		D.TextBox(X + LogoW + 14.0f, Y + 26.0f, 16.0f, TEXT("Version 0.7"), FCap, P->Text3);
	}
	else
	{
		Ico(TEXT("logo"), X, Y + 4.0f, 36.0f, P->AccentText);
		D.TextBox(X + 52.0f, Y + 2.0f, 26.0f, TEXT("FREIGHTBOUND"), FWbFont::W(600, 20.0f, 0.10f), P->Text);
		D.TextBox(X + 52.0f, Y + 28.0f, 16.0f, TEXT("Version 0.7"), FCap, P->Text3);
	}
	Y += 44.0f + 14.0f;
	HLine(X, Y, Inner, P->Line);
	Y += 1.0f;
	for (int32 i = 0; i < 4; ++i)
	{
		Y += 14.0f;
		D.TextBox(X, Y, 20.0f, Parts[i].Head, FHead, P->Text2);
		Y += 24.0f;
		for (const FString& Ln : Wrapped[i]) { D.TextBox(X, Y, 19.0f, Ln, Fp, P->Text); Y += 19.0f; }
	}
	Y += 14.0f;
	HLine(X, Y, Inner, P->Line);
	Y += 13.0f;
	for (const FString& Ln : Legal) { D.TextBox(X, Y, 16.0f, Ln, FCap, P->Text3); Y += 16.0f; }
	const FWbRect Foot = ModalFoot;
	const float DoneW = BtnWidth(TEXT("Done"), nullptr, TEXT("Esc"));
	const bool bDone = Btn(MakeId(TEXT("credits.done")), FWbRect(Foot.R() - 8.0f - DoneW, Foot.Y + 7.0f, DoneW, 26.0f), TEXT("Done"), nullptr, EWbBtn::Primary, nullptr, TEXT("Esc"));
	EndModal();
	if (bDone || bClose) { PopScreen(); }
}

// ------------------------------------------------------------------------------------------------ the frame, the keys

void FWbUi::SetLoadingPicture(const FString& Path)
{
	if (Path == LoadingPicturePath) { return; }
	LoadingPicturePath = Path;
	LoadingPicture.Reset();
	if (!Path.IsEmpty() && FPaths::FileExists(Path)) { LoadingPicture.Reset(FImageUtils::ImportFileAsTexture2D(Path)); }
}

void FWbUi::DrawLoading()
{
	// The curtain while one world gives way to the next, the twin of the movie player's screen (WbUiLoading.cpp): the
	// picture (a saved game's) or the ground colour, the name of what is coming, the stage the world reports, and a bar
	// that fills with the load while a light runs along it, so the screen is never still. Opaque: a world half built
	// is not shown.
	const FWbLoading::FView L = FWbLoading::Read();
	const FWbRect Full(0.0f, 0.0f, W, H);
	BeginSurface(MakeId(TEXT("loading")), Full);
	if (LoadingShownAt < 0.0) { LoadingShownAt = Now; }
	D.Fill(Full, P->PaneFlat);
	if (LoadingPicture.IsValid())
	{
		const float Iw = float(LoadingPicture->GetSizeX()), Ih = float(LoadingPicture->GetSizeY());
		const float K = FMath::Max(W / FMath::Max(Iw, 1.0f), H / FMath::Max(Ih, 1.0f)) * (1.0f + 0.02f * FMath::Min(float(L.bActive ? FPlatformTime::Seconds() - L.Since : 0.0) / 30.0f, 1.0f));
		const FVector2f Sz(Iw * K, Ih * K);
		D.Image(LoadingPicture.Get(), FWbRect((W - Sz.X) * 0.5f, (H - Sz.Y) * 0.5f, Sz.X, Sz.Y), FWbCol(1, 1, 1, 1), FBox2f(FVector2f(0, 0), FVector2f(1, 1)), FVector4f(0, 0, 0, 0), true);
		D.Fill(Full, FWbCol::Hex(0x05070A, 0.42f));
	}
	const FString What = !LoadingWhat.IsEmpty() ? LoadingWhat : L.What.IsEmpty() ? FString(TEXT("Freightbound")) : L.What;
	const FString Caption = !LoadingCaption.IsEmpty() ? LoadingCaption : !L.Caption.IsEmpty() ? L.Caption : FString(TEXT("LOADING"));
	const float X = 64.0f, BarW = 420.0f, BarY = H - 72.0f, BarH = 4.0f;
	const auto Said = [&](float Top, float LineH, const FString& S, const FWbFont& F, const FWbCol& C)
	{
		D.TextBox(X, Top + 1.0f, LineH, S, F, FWbCol(0.0f, 0.0f, 0.0f, 0.55f * C.A));      // a soft dark copy: readable over a bright field
		D.TextBox(X, Top, LineH, S, F, C);
	};
	Said(BarY - 108.0f, 18.0f, Caption, FWbFont::Tight(12.0f, 0.14f, 600), P->Text2);
	Said(BarY - 88.0f, 38.0f, What, FWbFont::W(600, 28.0f), P->Text);
	if (L.bActive && !L.Stage.IsEmpty()) { Said(BarY - 36.0f, 22.0f, L.Stage, FWbFont::W(400, 14.0f), P->Text); }
	D.Fill(FWbRect(X, BarY, BarW, BarH), FWbCol::Hex(0xFFFFFF, 0.16f));
	const float Target = L.bStepped ? (L.bActive ? L.Fraction : 1.0f) : 0.0f;
	LoadingFill += (Target - LoadingFill) * FMath::Clamp(Dt * 6.0f, 0.0f, 1.0f);
	const float FillW = FMath::RoundToFloat(BarW * (bCapture ? Target : LoadingFill));
	if (FillW > 0.5f) { D.Fill(FWbRect(X, BarY, FillW, BarH), P->Accent); }
	const float Run = 48.0f, U = bCapture ? 0.5f : float(FMath::Fmod(FPlatformTime::Seconds() - L.Since, 1.6) / 1.6);
	const float Span = FillW > Run * 2.0f ? FillW : BarW;
	D.Fill(FWbRect(X + (Span - Run) * (0.5f - 0.5f * FMath::Cos(U * 2.0f * PI)), BarY, Run, BarH), FillW > Run * 2.0f ? P->AccentHi : P->Accent);
	EndSurface();
}

void FWbUi::DrawScreens()
{
	switch (TopScreen())
	{
	case EWbScreen::NewGame: DrawNewGame(); break;
	case EWbScreen::Pause: DrawPause(); break;
	case EWbScreen::Saves: DrawSaves(); break;
	case EWbScreen::Settings: DrawSettings(); break;
	case EWbScreen::Credits: DrawCredits(); break;
	default: break;
	}
	// What a menu could not do, said where the player is looking: a line at the foot of the screen.
	if (MenuUp() && !ScreenNote.IsEmpty() && Now - ScreenNoteAt < 6.0)
	{
		const FWbFont F = FWbFont::W(500, 12.0f);
		const float Wd = 12.0f + 16.0f + 8.0f + D.TextW(ScreenNote, F) + 14.0f;
		const FWbRect R(FMath::RoundToFloat((W - Wd) * 0.5f), H - 72.0f, Wd, 36.0f);
		const float A = bCapture ? 1.0f : FMath::Clamp(float(FMath::Min(Now - ScreenNoteAt, 6.0 - (Now - ScreenNoteAt)) / 0.18), 0.0f, 1.0f);
		D.PushXf(FVector2f(0.0f, 4.0f * (1.0f - A)), 1.0f, FVector2f::ZeroVector, A);
		Pane(R, true, 18.0f, true);
		Ico(TEXT("warning"), R.X + 12.0f, R.Y + 10.0f, 16.0f, P->Warn);
		D.TextBox(R.X + 36.0f, R.Y + 8.0f, 20.0f, ScreenNote, F, P->Text);
		D.PopXf();
	}
}

bool FWbUi::ScreenKey(const FKey& Key, bool bCtrl, bool bShift)
{
	// Every key is the menu's while one is up: the camera and the game behind get none.
	if (bLoading) { return true; }
	if (Menu.bOn) { if (Key == EKeys::Escape) { Menu.bOn = false; } return true; }
	const EWbScreen Top = TopScreen();
	if (Top == EWbScreen::Settings && !KeyCapture.IsNone())
	{
		// A key for an action: Esc keeps the old one; Shift, Ctrl and Alt are not keys of their own.
		if (Key == EKeys::Escape) { KeyCapture = NAME_None; return true; }
		if (Key.IsModifierKey() || Key.IsMouseButton() || !Key.IsValid()) { return true; }
		const FName Action = KeyCapture;
		const FKey Old = KeyOf(Action);
		for (const FWbKeyDef& Def : WbKeyDefs())
		{
			// Whoever had this key takes the one given up: no key ever does two things, and none is left without.
			if (Def.Id != Action && KeyOf(Def.Id) == Key && KeysClash(Action, Def.Id)) { Set.Keys.Add(Def.Id, Old); }
		}
		Set.Keys.Add(Action, Key);
		// A key back on its default needs no entry.
		for (const FWbKeyDef& Def : WbKeyDefs()) { const FKey* Mine = Set.Keys.Find(Def.Id); if (Mine && *Mine == Def.Default) { Set.Keys.Remove(Def.Id); } }
		KeyCapture = NAME_None;
		SettingsChanged(3);
		return true;
	}
	const bool bList = Top == EWbScreen::Pause || (Top == EWbScreen::None && bStartScreen);
	if (bList)
	{
		if (Key == EKeys::Up || Key == EKeys::Down)
		{
			const int32 N = ListIds.Num();
			if (N > 0) { ListFocus = ListFocus < 0 ? (Key == EKeys::Down ? 0 : N - 1) : (ListFocus + (Key == EKeys::Down ? 1 : N - 1)) % N; }
			return true;
		}
		if (Key == EKeys::Enter || Key == EKeys::SpaceBar)
		{
			ListDo = ListIds.IsValidIndex(ListFocus) ? ListIds[ListFocus] : ListIds.Num() > 0 ? ListIds[0] : 0;
			return true;
		}
		int32 Code = 0;
		if (Top == EWbScreen::Pause) { Code = Key == EKeys::Escape ? 7 : Key == EKeys::F5 ? 8 : Key == EKeys::F9 ? 3 : Key == EKeys::S ? 4 : 0; }
		else { Code = Key == EKeys::N ? 2 : Key == EKeys::L ? 3 : Key == EKeys::S ? 4 : Key == EKeys::C ? 5 : Key == EKeys::Q ? 6 : 0; }
		if (Code != 0 && ListIds.Contains(Code)) { ListDo = Code; }
		return true;
	}
	if (Top == EWbScreen::Saves)
	{
		if (Key == EKeys::Escape) { PopScreen(); }
		else if (Key == EKeys::Up) { SavePick = FMath::Max(0, SavePick - 1); }
		else if (Key == EKeys::Down) { SavePick = FMath::Min(Saves.Num() - 1, SavePick + 1); }
		else if (Key == EKeys::Enter) { ListDo = 1; }
		else if (Key == EKeys::Delete) { ListDo = 2; }
		SavesScroll = FMath::Clamp(SavesScroll, FMath::Max(0.0f, 77.0f * SavePick - 345.0f), 77.0f * SavePick);
		return true;
	}
	if (Top == EWbScreen::NewGame)
	{
		if (Key == EKeys::Escape) { PopScreen(); }
		else if (Key == EKeys::Enter) { ListDo = 1; }
		return true;
	}
	if (Key == EKeys::Escape || (Top == EWbScreen::Credits && Key == EKeys::Enter)) { PopScreen(); }
	return true;
}
