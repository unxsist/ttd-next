// The frame loop and the HUD: top bar, build bar and tool options, mini-map, news toast, undo snack,
// tooltip, menu, the Why? inspector, hotkeys. Numbers are the prototype's (css/screens.css, js/hud.js);
// tools/ui/ue_rects.sh prints the boxes they were checked against. What stands in the world (labels,
// tags, callouts) is WbUiWorld.cpp.
//
// Calm by default (docs/ui/design-system.md): the running game shows the top bar, the build bar and a
// small mini-map and nothing else. The goal chip, the bell's count, news and callouts are the prototype's
// sample state and appear only in the showcase (bDemo: -wbdemo and the comparison captures).
#include "Ui/WbUi.h"
#include "WbAudioEvents.h"   // sound
#include "WbCommon.h"

#include "Engine/Texture2D.h"

namespace
{
	float RowText(FWbDraw& D, float X, float RowY, float RowH, const FString& S, const FWbFont& F, const FWbCol& C, float LineH = 20.0f)
	{
		return D.Text(X, FWbDraw::Baseline(RowY + (RowH - LineH) * 0.5f, LineH, F.Size), S, F, C);
	}
	TArray<FString> Wrap(FWbDraw& D, const FString& Text, const FWbFont& F, float MaxW)
	{
		TArray<FString> Words, Out;
		Text.ParseIntoArray(Words, TEXT(" "), true);
		FString Line;
		for (const FString& Word : Words)
		{
			const FString Try = Line.IsEmpty() ? Word : Line + TEXT(" ") + Word;
			if (!Line.IsEmpty() && D.TextW(Try, F) > MaxW) { Out.Add(Line); Line = Word; }
			else { Line = Try; }
		}
		if (!Line.IsEmpty()) { Out.Add(Line); }
		return Out;
	}
}

void FWbUi::Frame(float ViewW, float ViewH, float DeltaSeconds)
{
	Dt = FMath::Clamp(DeltaSeconds, 0.0f, 0.1f);
	Now += Dt;
	const float NewScale = AutoScale(ViewH) * UserScale;
	if (!FMath::IsNearlyEqual(NewScale, Scale) || Icons.NumSlots() == 0)
	{
		Scale = NewScale;
		Icons.Reset();
		Icons.Prewarm(Scale);
		if (Glyphs.IsReady()) { Glyphs.Reset(); }
	}
	W = ViewW / Scale;
	H = ViewH / Scale;
	P = &Theme.P();
	Icons.Update();
	Fonts.Trim(Now);
	D.bBlur = bBlur;
	D.Begin(Scale, &Fonts, &Icons, &Glyphs);

	PrevSurfaces = MoveTemp(Surfaces);
	Surfaces.Reset();
	HotSurface = 0;
	for (int32 i = PrevSurfaces.Num() - 1; i >= 0; --i)
	{
		if (PrevSurfaces[i].R.Contains(In.Mouse)) { HotSurface = PrevSurfaces[i].Id; break; }
	}
	if (Active != 0) { HotSurface = ActiveSurface; }
	Cursor = EWbCursor::Arrow;
	bTipWant = false;
	bTextSeen = false;
	Marks.Reset();
	LiveRequests.Reset();
	PrevFocusables = MoveTemp(Focusables);
	Focusables.Reset();
	{
		FWbWindow* Front = Focused();
		const uint32 Surface = Front ? Front->Id : 0;
		if (Surface != FocusSurface) { FocusSurface = Surface; FocusId = 0; }
		if (In.Pressed[0] || In.Pressed[1]) { bFocusVisible = false; }
	}

	if (bFlatBackground) { D.Fill(FWbRect(0.0f, 0.0f, W, H), FlatColour); }
	if (bCalibration)
	{
		DrawCalibration();
	}
	else if (bStartScreen)
	{
		DrawStartScreen();
		DrawTooltip();
	}
	else
	{
		if (bHud) { DrawWorld(); }
		DrawWindows();
		if (bHud)
		{
			DrawToasts();
			DrawSnack();
			DrawMiniMap();
			DrawToolOptions();
			if (!LineEdit.IsEmpty()) { DrawLineEdit(); }
			DrawBuildBar();
			DrawTopBar();
		}
		DrawWhy();
		DrawMenu();
		DrawTooltip();
	}
	if (TextId != 0 && !bTextSeen) { TextId = 0; bTextFocus = false; }      // the field's window went away
	if (Tool.Len() > 0 && HotSurface == 0) { Cursor = Tool == TEXT("remove") ? EWbCursor::Remove : EWbCursor::Build; }
	else if (bWhyMode && HotSurface == 0) { Cursor = EWbCursor::Why; }
	else if (HoverThing != 0 && HotSurface == 0 && Active == 0 && DragWin == 0) { Cursor = EWbCursor::Hand; }
	if (Active != 0 && !In.Down[0] && !In.Down[1] && !In.Released[0] && !In.Released[1]) { Active = 0; }
	for (int32 i = 0; i < 3; ++i) { In.Pressed[i] = In.Released[i] = false; }
	In.Wheel = 0.0f;
	In.Keys.Reset();
}

// ------------------------------------------------------------------------------------------------ top bar

void FWbUi::DrawTopBar()
{
	const FWbRect R(0.0f, 0.0f, W, 36.0f);
	BeginSurface(MakeId(TEXT("topbar")), R);
	D.Shadow(R, FWbShadowLayer{ 0.0f, 6.0f, 20.0f, FWbCol(0, 0, 0, 0.22f) });
	if (bBlur) { D.Blur(R, 0.0f, Theme.Px(TEXT("blur"), 22.0f)); }
	D.Fill(R, bBlur ? P->Pane : P->PaneFlat);
	HLine(0.0f, 35.0f, W, P->LineStrong);
	HLine(0.0f, 36.0f, W, P->EdgeLo);
	HLine(0.0f, 0.0f, W, P->EdgeHi);
	const float By = 3.5f, Bh = 28.0f;
	auto TbBtn = [&](uint32 Id, const FWbRect& B, const FWbTip* T)
	{
		bool bHover = false, bHeld = false;
		const bool bClicked = Click(Id, B, &bHover, &bHeld);
		if (bHover && T) { Tip(B, *T); }
		const float Hv = Anim(Id, bHover ? 1.0f : 0.0f, 80.0f);
		D.Fill(B, bHeld ? P->Press : P->Hover.MulA(Hv), 4.0f);
		return bClicked;
	};
	// ---- left: company, balance ----
	float X = 6.0f;
	{
		const FWbFont F = FWbFont::W(600, 13.0f, 0.005f);
		const float Wd = 8.0f + 20.0f + 8.0f + D.TextW(Model.Company.Name, F) + 8.0f;
		const FWbTip T{ Model.Company.Name, FString(), TEXT("Company overview: value, history and headquarters.") };
		if (TbBtn(MakeId(TEXT("tb.company")), FWbRect(X, By, Wd, Bh), &T)) { OpenPanel(TEXT("finances")); }
		Ico(TEXT("logo"), X + 8.0f, By + 4.0f, 20.0f, P->AccentText);
		RowText(D, X + 36.0f, By, Bh, Model.Company.Name, F, P->Text);
		X += Wd + 4.0f;
		VLine(X + 2.0f, 6.0f, 23.0f, P->Line);
		X += 5.0f + 4.0f;
	}
	if (Model.Company.bMoneyKnown)
	{
		// The balance rolls to a new value over 450 ms.
		if (!bBalanceInit || bCapture) { BalanceShown = double(Model.Company.Balance); bBalanceInit = true; }
		else { BalanceShown += (double(Model.Company.Balance) - BalanceShown) * FMath::Min(1.0, double(Dt) * 8.0); }
		const FString Bal = WbFmt::Money(int64(FMath::RoundToDouble(BalanceShown))), Chg = WbFmt::Money(Model.Company.YearChange, true);
		const FWbFont Fb = FWbFont::W(600, 14.0f), Fc = FWbFont::W(500, 12.0f);
		const float Wd = 8.0f + D.TextW(Bal, Fb) + ((bDemo || Model.Company.YearChange != 0) ? 10.0f + D.TextW(Chg, Fc) : 0.0f) + 8.0f;
		const FWbTip T{ TEXT("Finances"), TEXT("B"), bDemo ? TEXT("Balance now, and profit so far this year.") : TEXT("What is in the bank, and this month's result so far.") };
		if (TbBtn(MakeId(TEXT("tb.money")), FWbRect(X, By, Wd, Bh), &T)) { OpenPanel(TEXT("finances")); }
		const float Tx = X + 8.0f + RowText(D, X + 8.0f, By, Bh, Bal, Fb, P->Text) + 10.0f;
		// In the running game the figure beside the balance is this month's result; nothing is shown while it is nothing.
		if (bDemo || Model.Company.YearChange != 0) { RowText(D, Tx, By, Bh, Chg, Fc, Model.Company.YearChange > 0 ? P->Pos : Model.Company.YearChange < 0 ? P->Neg : P->Text); }
	}
	// ---- centre: season, date with the year line, speed ----
	{
		const float Cw = 122.0f + 10.0f + 121.0f;
		const float Cx = 6.0f + (W - 12.0f - Cw) * 0.5f;
		FString SeasonName = Model.Clock.Season.Left(1).ToUpper() + Model.Clock.Season.Mid(1);
		const FWbTip T{ SeasonName, FString(), Model.Clock.NextSeason + (bDemo ? TEXT(" Farms deliver most grain in late summer.") : TEXT("")), TEXT("Year length|") + Model.Clock.YearLength };
		TbBtn(MakeId(TEXT("tb.when")), FWbRect(Cx, By, 122.0f, Bh), &T);
		Ico(Model.Clock.Season, Cx + 8.0f, By + 6.0f, 16.0f, P->Text2);
		D.Text(Cx + 32.0f, FWbDraw::Baseline(By + 4.0f, 15.0f, 13.0f), WbFmt::Date(Model.Clock.Day, Model.Clock.Month, Model.Clock.Year), FWbFont::W(600, 13.0f), P->Text);
		for (int32 i = 0; i < 4; ++i)
		{
			const FWbRect SegR(Cx + 32.0f + 21.0f * i, By + 21.0f, 19.0f, 3.0f);
			const float Fl = FMath::Clamp(Model.Clock.YearFrac * 4.0f - float(i), 0.0f, 1.0f);
			D.Fill(SegR, P->LineStrong, 1.0f);
			if (Fl > 0.0f) { D.Fill(FWbRect(SegR.X, SegR.Y, SegR.W * Fl, 3.0f), Fl < 1.0f ? P->Accent : P->Text2, 1.0f); }
		}
		static const TArray<FString> SpeedIcons = { TEXT("pause"), TEXT("play"), TEXT("fast"), TEXT("fastest") };
		static const TArray<FWbTip> SpeedTips = {
			FWbTip{ TEXT("Pause"), TEXT("Space"), TEXT("You can still build while paused.") }, FWbTip{ TEXT("Normal speed"), TEXT("Space") },
			FWbTip{ TEXT("Fast"), TEXT("+"), TEXT("Three times normal speed.") }, FWbTip{ TEXT("Fastest"), TEXT("+"), TEXT("As fast as your computer allows.") } };
		const int32 NewSpeed = Seg(MakeId(TEXT("tb.speed")), Cx + 132.0f, By, TArray<FString>(), SpeedIcons, Model.Clock.Speed, false, nullptr, &SpeedTips, Model.Clock.Speed == 0);
		if (NewSpeed != Model.Clock.Speed) { SetSpeed(NewSpeed); }
	}
	// ---- right: goal, Why?, notifications, postcard, menu ----
	{
		float Rx = W - 6.0f - 28.0f;
		const FWbTip Tm{ TEXT("Menu"), TEXT("Esc") }, Tc{ TEXT("Postcard mode"), TEXT("P"), TEXT("Hide the interface and take a picture.") };
		const FWbTip Tn{ TEXT("Notifications"), FString(), bDemo ? TEXT("Three things want your attention.") : TEXT("Nothing needs you.") }, Tw{ TEXT("Why?"), TEXT("F1"), TEXT("Click, then click anything in the world to have it explained.") };
		const FWbRect MenuBtn(Rx, By, 28.0f, 28.0f);
		if (IconBtn(MakeId(TEXT("tb.menu")), MenuBtn, TEXT("menu"), false, &Tm) && !bDemo) { OpenMainMenu(MenuBtn); }
		{
			const FString Pick = TakeMenuPick(TEXT("main"));
			if (!Pick.IsEmpty())
			{
				FWbUiAction A;
				A.Type = Pick == TEXT("Quit") ? EWbAct::Quit : Pick == TEXT("Main menu") ? EWbAct::MainMenu : Pick.StartsWith(TEXT("Save")) ? EWbAct::Save : EWbAct::None;
				if (A.Type != EWbAct::None && Act(A) && A.Type == EWbAct::Save) { ShowSnack(TEXT("check"), 2, TEXT("Game saved"), FString(), FString(), FString(), 3.0f); }
			}
		}
		Rx -= 32.0f;
		if (IconBtn(MakeId(TEXT("tb.camera")), FWbRect(Rx, By, 28.0f, 28.0f), TEXT("camera"), false, &Tc)) { bHud = false; }
		Rx -= 32.0f;
		const FWbRect Bell(Rx, By, 28.0f, 28.0f);
		if (IconBtn(MakeId(TEXT("tb.bell")), Bell, TEXT("bell"), false, &Tn, false, bDemo ? TEXT("3") : nullptr))
		{
			if (bDemo) { OpenMenu({ TEXT("#Notifications"), TEXT("warning|Hollowbrook: passengers are waiting too long|"), TEXT("broken|Local No. 9 has broken down|"), TEXT("new|Kestrel 4-4-0 express is now on sale|"), TEXT("-"), TEXT("news|Open the Gazette|G") }, Bell); }
			else
			{
				// Only what the simulation itself reports (a train that cannot find its way): never an invented alert.
				TArray<FString> Items;
				Items.Add(TEXT("#Notifications"));
				for (const FWbWorldThing& T : Things) { if (!T.Alert.IsEmpty()) { Items.Add(TEXT("warning|") + T.Alert + TEXT("|")); } }
				if (Items.Num() == 1) { Items.Add(TEXT("check|Nothing needs you|")); }
				OpenMenu(Items, Bell);
			}
		}
		Rx -= 32.0f;
		if (IconBtn(MakeId(TEXT("tb.why")), FWbRect(Rx, By, 28.0f, 28.0f), TEXT("why"), bWhyMode, &Tw))
		{
			bWhyMode = !bWhyMode;
			if (bWhyMode) { SetTool(FString()); ShowSnack(TEXT("why"), 1, TEXT("Why? mode"), TEXT("Click a train, a station, a town or an industry."), FString(), FString(), 5.0f); }
		}
		// The goal chip is the prototype's sample goal: the simulation sets no goals yet, so the running game shows none.
		if (!bDemo) { EndSurface(); return; }
		Rx -= 4.0f + 2.0f + 1.0f;
		VLine(Rx, 6.0f, 23.0f, P->Line);
		Rx -= 2.0f + 4.0f;
		const FWbFont F = FWbFont::W(400, 12.0f);
		const FString Count = Model.Goal.bThousands ? FString::Printf(TEXT("%dk / %dm"), Model.Goal.Done, Model.Goal.Of / 1000) : FString::Printf(TEXT("%d / %d"), Model.Goal.Done, Model.Goal.Of);
		const float Wd = 8.0f + 16.0f + 8.0f + D.TextW(Model.Goal.Title, F) + 8.0f + D.TextW(Count, F) + 8.0f + 44.0f + 8.0f;
		const FWbRect G(Rx - Wd, By, Wd, Bh);
		const FWbTip Tg{ TEXT("Next goal"), FString(), Model.Goal.Title + TEXT(". Reward ") + WbFmt::Money(Model.Goal.Reward) + TEXT(". Goals are suggestions, never deadlines.") };
		TbBtn(MakeId(TEXT("tb.goal")), G, &Tg);
		Ico(TEXT("flag"), G.X + 8.0f, By + 6.0f, 16.0f, P->AccentText);
		float Tx = G.X + 32.0f;
		Tx += RowText(D, Tx, By, Bh, Model.Goal.Title, F, P->Text) + 8.0f;
		Tx += RowText(D, Tx, By, Bh, Count, F, P->Text2) + 8.0f;
		Bar(FWbRect(Tx, By + 12.0f, 44.0f, 4.0f), 100.0f * float(Model.Goal.Done) / float(FMath::Max(1, Model.Goal.Of)), 1);
	}
	EndSurface();
}

// ------------------------------------------------------------------------------------------------ build bar, tool options

void FWbUi::SetTool(const FString& Id, int32 Option)
{
	const bool bChanged = Tool != Id || ToolOption != Option;
	Tool = Id;
	ToolOption = Option;
	ToolCount = 0; ToolCost = 0;
	if (!Id.IsEmpty()) { bWhyMode = false; LineEdit.Reset(); }
	if (bChanged && OnTool) { OnTool(Tool, ToolOption); }
}

void FWbUi::OpenPanel(const FString& Id)
{
	if (bDemo) { Toggle(Id == TEXT("vehicles") ? TEXT("catalogue") : Id); return; }
	if (Id == TEXT("finances")) { Toggle(TEXT("books")); return; }      // the running game's books; "finances" is the prototype's sample window
	if (Id != TEXT("vehicles")) { Toggle(Id); return; }
	// Buying happens in a depot: the one whose window is open, else the first there is.
	for (FWbWindow& Win : Windows) { if (Win.Kind == TEXT("depot") && !Win.bClosing) { Close(Win); return; } }
	if (Model.Depots.Num() == 0) { ShowSnack(TEXT("depot"), 0, TEXT("Trains are bought in a depot: build one beside the track first"), FString(), FString(), TEXT("3"), 5.0f); return; }
	Open(TEXT("depot"), Model.Depots[0].Id);
}

void FWbUi::SetSpeed(int32 Speed)
{
	Model.Clock.Speed = FMath::Clamp(Speed, 0, 3);
	if (OnSpeed) { OnSpeed(Model.Clock.Speed); }
}

void FWbUi::DrawBuildBar()
{
	const int32 N = 1 + Model.Tools.Num() + Model.Panels.Num();
	const float Wd = 2.0f + 6.0f + 40.0f * N + 2.0f * (N - 1) + 2.0f * 9.0f;
	const FWbRect R((W - Wd) * 0.5f, H - 8.0f - 48.0f, Wd, 48.0f);
	BeginSurface(MakeId(TEXT("toolbar")), R);
	Pane(R);
	float X = R.X + 4.0f;
	const float Y = R.Y + 4.0f;
	auto ToolBtn = [&](uint32 Id, const FString& Icon, const FString& Key, bool bOn, const FWbTip& T)
	{
		const FWbRect B(X, Y, 40.0f, 40.0f);
		bool bHover = false, bHeld = false;
		const bool bClicked = Click(Id, B, &bHover, &bHeld);
		if (bHover) { Tip(B, T); }
		const float Hv = Anim(Id, bHover ? 1.0f : 0.0f, 80.0f);
		FWbRect Bd = B;
		if (bHeld) { Bd.Y += 1.0f; }
		D.Fill(Bd, bOn ? P->Select : bHeld ? P->Press : P->Hover.MulA(Hv), 4.0f);
		Ico(Icon, Bd.X + 8.0f, Bd.Y + 8.0f, 24.0f, bOn ? P->AccentText : FWbCol::Mix(P->Text2, P->Text, Hv));
		const FWbFont F = FWbFont::Tight(9.0f);
		D.Text(Bd.X + 37.0f, Bd.Y + 37.0f, Key, F, bOn ? P->AccentText : FWbCol::Mix(P->Text3, P->Text2, Hv), 1.0f);
		if (bOn) { D.FillR(FWbRect(B.X + 8.0f, B.Y - 3.0f, 24.0f, 2.0f), P->Accent, FVector4f(0, 0, 1, 1)); }
		X += 42.0f;
		return bClicked;
	};
	auto Sep = [&]() { VLine(X + 3.0f, R.Y + 10.0f, 28.0f, P->Line); X += 7.0f + 2.0f; };
	if (ToolBtn(MakeId(TEXT("tool.select")), TEXT("select"), TEXT("Esc"), Tool.IsEmpty(), FWbTip{ TEXT("Select"), TEXT("Esc"), TEXT("Click things in the world to open them. Right-click puts any tool away."), FString(), 1 })) { SetTool(FString()); }
	Sep();
	for (const FWbVmTool& T : Model.Tools)
	{
		const FWbTip Tp{ T.Name, T.Key, T.Desc, T.Price > 0 ? TEXT("Cost|") + WbFmt::Money(T.Price) + TEXT(" per ") + T.Unit : FString(), 1 };
		if (ToolBtn(MakeId(*(TEXT("tool.") + T.Id)), T.Icon, T.Key, Tool == T.Id, Tp)) { SetTool(Tool == T.Id ? FString() : T.Id); }
	}
	Sep();
	for (const FWbVmTool& Pn : Model.Panels)
	{
		const FWbTip Tp{ Pn.Name, Pn.Key, Pn.Desc, FString(), 1 };
		if (ToolBtn(MakeId(*(TEXT("panel.") + Pn.Id)), Pn.Icon, Pn.Key, false, Tp))
		{
			OpenPanel(Pn.Id);
		}
	}
	EndSurface();
}

void FWbUi::DrawToolOptions()
{
	const FWbVmTool* T = nullptr;
	for (const FWbVmTool& Tl : Model.Tools) { if (Tl.Id == Tool) { T = &Tl; } }
	const uint32 AnimId = MakeId(TEXT("toolopts.anim"));
	const float Show = Anim(AnimId, T ? 1.0f : 0.0f, Theme.Ms(TEXT("t-open"), 140.0f));
	if (!T) { return; }
	const float OptsW = 32.0f * T->Options.Num() + 2.0f * FMath::Max(0, T->Options.Num() - 1);
	const float Wd = 1.0f + 3.0f + OptsW + 4.0f + 5.0f + 4.0f + 220.0f + 12.0f + 1.0f;
	const FWbRect R((W - Wd) * 0.5f, H - 58.0f - 38.0f, Wd, 38.0f);
	const float E = Theme.Ease(TEXT("ease-out"), Show);
	if (E < 1.0f) { D.PushXf(FVector2f(0.0f, 6.0f * (1.0f - E)), 1.0f, FVector2f::ZeroVector, E); }
	BeginSurface(MakeId(TEXT("toolopts")), R);
	Pane(R);
	float X = R.X + 4.0f;
	for (int32 i = 0; i < T->Options.Num(); ++i)
	{
		const FWbRect B(X, R.Y + 3.0f, 32.0f, 32.0f);
		const bool bOn = i == ToolOption;
		bool bHover = false, bHeld = false;
		const uint32 Id = MakeId(MakeId(TEXT("opt")), uint32(i));
		if (Click(Id, B, &bHover, &bHeld)) { SetTool(Tool, i); }
		const FString Key = Model.OptionKeys.IsValidIndex(i) ? Model.OptionKeys[i] : FString();
		if (bHover) { Tip(B, FWbTip{ T->Options[i].Name, Key, T->Options[i].Desc, FString(), 1 }); }
		D.Fill(B, bOn ? P->Select : bHeld ? P->Press : bHover ? P->Hover : FWbCol(), 4.0f);
		Ico(T->Options[i].Icon, B.X + 6.0f, B.Y + 6.0f, 20.0f, bOn ? P->AccentText : bHover ? P->Text : P->Text2);
		const FWbFont F = FWbFont::Tight(9.0f);
		D.Text(B.X + 29.0f, B.Y + 29.0f, Key, F, bOn ? P->AccentText : P->Text3, 1.0f);
		X += 34.0f;
	}
	X += 2.0f + 2.0f;
	VLine(X, R.Y + 7.0f, 24.0f, P->Line);
	X += 1.0f + 2.0f + 4.0f;
	// .readout: what is being built and the cost as you go
	const FString What = T->Options.IsValidIndex(ToolOption) ? T->Options[ToolOption].Name : T->Name;
	float Tx = X + 6.0f;
	Tx += RowText(D, Tx, R.Y + 9.0f, 20.0f, What, FWbFont::W(600, 12.0f), P->Text) + 8.0f;
	if (ToolCount > 0)
	{
		// While dragging: "14 tiles, then the running cost", in red when the company cannot pay for it.
		const int64 Cost = ToolCost != 0 ? ToolCost : T->Price * ToolCount;
		Tx += RowText(D, Tx, R.Y + 9.0f, 20.0f, FString::Printf(TEXT("%d %s%s"), ToolCount, *T->Unit, ToolCount > 1 ? TEXT("s") : TEXT("")), FWbFont::W(600, 12.0f), P->Text);
		Tx += RowText(D, Tx, R.Y + 9.0f, 20.0f, TEXT(" \u00B7 "), FWbFont::W(400, 12.0f), P->Text2);
		Tx += RowText(D, Tx, R.Y + 9.0f, 20.0f, WbFmt::Money(Cost), FWbFont::W(600, 12.0f), P->AccentText);
		if (Cost > Model.Company.Balance) { RowText(D, Tx + 3.0f, R.Y + 9.0f, 20.0f, TEXT("not enough money"), FWbFont::W(400, 12.0f), P->Neg); }
	}
	else
	{
		if (T->Price > 0)
		{
			Tx += RowText(D, Tx, R.Y + 9.0f, 20.0f, WbFmt::Money(T->Price), FWbFont::W(600, 12.0f), P->Text);
			RowText(D, Tx + 3.0f, R.Y + 9.0f, 20.0f, TEXT("per ") + T->Unit, FWbFont::W(400, 12.0f), P->Text2);
		}
	}
	EndSurface();
	if (E < 1.0f) { D.PopXf(); }
}

// ------------------------------------------------------------------------------------------------ mini-map

void FWbUi::DrawMiniMap()
{
	if (Mini.bValid && !bFlatBackground)
	{
		// The running game's mini-map: small, no modes, drawn from the simulation's map. North is up; the
		// outline is what the camera sees; a dot is a train. A click or a drag takes the camera there.
		const float Side = 178.0f;
		const FWbRect R(8.0f, H - 8.0f - Side, Side, Side);
		const uint32 Id = MakeId(TEXT("minimap"));
		BeginSurface(Id, R);
		Pane(R);
		const FWbRect View(R.X + 1.0f, R.Y + 1.0f, Side - 2.0f, Side - 2.0f);
		if (UTexture* Tex = Mini.Texture.Get()) { D.Image(Tex, View, FWbCol(1, 1, 1, 1), FBox2f(FVector2f(0, 0), FVector2f(1, 1)), FVector4f(5, 5, 5, 5), true); }
		auto ToView = [&](const FVector2f& M) { return FVector2f(View.X + View.W * M.X / FMath::Max(Mini.SizeM.X, 1.0f), View.Y + View.H * (1.0f - M.Y / FMath::Max(Mini.SizeM.Y, 1.0f))); };
		D.PushClip(View);
		if (Mini.View.Num() >= 3)
		{
			TArray<FVector2f> Pts;
			for (const FVector2f& M : Mini.View) { Pts.Add(ToView(M)); }
			const FVector2f First = Pts[0];
			Pts.Add(First);
			D.Lines(Pts, FWbCol(0, 0, 0, 0.6f), 3.0f);
			D.Lines(Pts, FWbCol(1, 1, 1, 0.95f), 1.5f);
		}
		for (const FMiniMap::FDot& Dot : Mini.Dots)
		{
			const FVector2f At = ToView(Dot.P);
			D.Fill(FWbRect(At.X - 4.0f, At.Y - 4.0f, 8.0f, 8.0f), Dot.bSelected ? P->Accent : FWbCol(0, 0, 0, 0.7f), 4.0f);
			D.Fill(FWbRect(At.X - 2.5f, At.Y - 2.5f, 5.0f, 5.0f), Theme.Line(Dot.Colour), 2.5f);
		}
		D.PopClip();
		bool bHover = false, bHeld = false;
		Click(Id, View, &bHover, &bHeld);
		if (Held(Id) && In.Down[0] && OnGoTo)
		{
			const FVector2f M((In.Mouse.X - View.X) / View.W * Mini.SizeM.X, (1.0f - (In.Mouse.Y - View.Y) / View.H) * Mini.SizeM.Y);
			OnGoTo(FVector2f(FMath::Clamp(M.X, 0.0f, Mini.SizeM.X), FMath::Clamp(M.Y, 0.0f, Mini.SizeM.Y)));
		}
		EndSurface();
		return;
	}
	const FWbRect R(8.0f, H - 8.0f - 228.0f, 236.0f, 228.0f);
	BeginSurface(MakeId(TEXT("minimap")), R);
	Pane(R);
	static const TArray<FString> Modes = { TEXT("Map"), TEXT("Lines"), TEXT("Cargo"), TEXT("Owners") };
	D.PushClip(FWbRect(R.X + 1.0f, R.Y + 1.0f, R.W - 2.0f, R.H - 2.0f));
	const int32 NewMode = Tabs(MakeId(TEXT("mm.tabs")), R.X + 3.0f, R.Y + 1.5f, 170.0f, Modes, MapMode, true);
	if (NewMode != MapMode) { MapMode = NewMode; SaveLayout(); }
	float Bx = R.X + 3.0f + 2.0f;
	for (int32 i = 0; i < Modes.Num(); ++i) { Bx += D.TextW(Modes[i], FWbFont::W(i == MapMode ? 600 : 500, 11.0f)) + 12.0f + (i + 1 < Modes.Num() ? 2.0f : 0.0f); }
	Bx += 2.0f;
	const FWbTip T1{ TEXT("Zoom out") }, T2{ TEXT("Zoom in") }, T3{ TEXT("Full map"), TEXT("M") };
	IconBtn(MakeId(TEXT("mm.minus")), FWbRect(Bx, R.Y + 2.5f, 22.0f, 22.0f), TEXT("minus"), false, &T1);
	IconBtn(MakeId(TEXT("mm.plus")), FWbRect(Bx + 22.0f, R.Y + 2.5f, 22.0f, 22.0f), TEXT("plus"), false, &T2);
	IconBtn(MakeId(TEXT("mm.full")), FWbRect(Bx + 44.0f, R.Y + 2.5f, 22.0f, 22.0f), TEXT("expand"), false, &T3);
	D.PopClip();
	HLine(R.X + 1.0f, R.Y + 26.0f, R.W - 2.0f, P->Line);
	// STAND-IN: the prototype's code-drawn map picture; the game will draw this from the simulation's map.
	static const TCHAR* Keys[] = { TEXT("map"), TEXT("lines"), TEXT("cargo"), TEXT("owner") };
	const FString Name = FString::Printf(TEXT("minimap_%s_%s"), Keys[FMath::Clamp(MapMode, 0, 3)], *Theme.GetThemeName());
	const FWbRect View(R.X + 1.0f, R.Y + 27.0f, 234.0f, 200.0f);
	if (UTexture2D* Tex = Images.Get(Name)) { D.Image(Tex, View, FWbCol(1, 1, 1, 1), FBox2f(FVector2f(0, 0), FVector2f(1, 1)), FVector4f(0, 0, 5, 5)); }
	// The camera's footprint.
	const FWbRect Foot(View.X + View.W * 0.22f - 3.0f, View.Y + View.H * 0.28f + 2.0f, View.W * 0.34f + 6.0f, View.H * 0.26f - 2.0f);
	D.Stroke(Foot.Inset(-1.0f), FWbCol(0, 0, 0, 0.65f), 2.0f, 1.0f, false);
	D.Stroke(Foot, FWbCol(1, 1, 1, 1), 1.0f, 1.5f, false);
	EndSurface();
}

// ------------------------------------------------------------------------------------------------ toast, snack

void FWbUi::ShowNews()
{
	FToast T;
	T.At = Now;
	Toasts.Insert(T, 0);
	WbAudio::Ui(EWbSound::News);   // sound
}

void FWbUi::DrawToasts()
{
	float Y = 44.0f;
	for (int32 i = 0; i < Toasts.Num(); ++i)
	{
		FToast& T = Toasts[i];
		const double Age = Now - T.At;
		if (!bCapture && T.LeaveAt < 0.0 && Age > T.Seconds) { T.LeaveAt = Now; }
		if (T.LeaveAt >= 0.0 && (Now - T.LeaveAt) > 0.16) { Toasts.RemoveAt(i--); continue; }
		float Alpha = 1.0f, OffX = 0.0f;
		if (!bCapture)
		{
			const float E = Theme.Ease(TEXT("ease-out"), float(Age * 1000.0 / Theme.Ms(TEXT("t-slide"), 220.0f)));
			Alpha = E; OffX = 24.0f * (1.0f - E);
			if (T.LeaveAt >= 0.0) { const float L = Theme.Ease(TEXT("ease-in"), float((Now - T.LeaveAt) / 0.16)); Alpha *= 1.0f - L; OffX += 24.0f * L; }
		}
		const FWbRect R(W - 8.0f - 320.0f, Y, 320.0f, 66.0f);
		const uint32 Id = MakeId(MakeId(TEXT("toast")), uint32(i));
		D.PushXf(FVector2f(OffX, 0.0f), 1.0f, FVector2f::ZeroVector, Alpha);
		BeginSurface(Id, R);
		bool bHover = false;
		const bool bClicked = Click(Id, R, &bHover);
		FWbRect Rd = R;
		if (bHover) { Rd.X -= 2.0f; }
		Pane(Rd);
		if (bHover) { D.Stroke(Rd, P->Text3, 6.0f, 1.0f, false); if (bDemo) { Tip(R, FWbTip{ TEXT("Open the Gazette"), TEXT("G"), FString(), FString(), 2 }); } }
		const FWbRect Thumb(Rd.X + 9.0f, Rd.Y + 9.0f, 72.0f, 48.0f);
		D.Fill(Thumb, P->Well, 3.0f);
		const FWbVmNews& News = bDemo ? Model.News : Model.RealNews;
		if (UTexture2D* Tex = News.Picture.IsEmpty() ? nullptr : Images.Get(News.Picture)) { D.Image(Tex, Thumb, FWbCol(1, 1, 1, 1), FBox2f(FVector2f(0, 0), FVector2f(1, 1)), FVector4f(3, 3, 3, 3)); }
		else { Ico(TEXT("station"), Thumb.X + 24.0f, Thumb.Y + 12.0f, 24.0f, P->Text3); }
		D.Stroke(Thumb, P->Line, 3.0f);
		const float Tx = Rd.X + 91.0f;
		Ico(TEXT("news"), Tx, Rd.Y + 11.0f, 12.0f, P->Text2);
		D.Text(Tx + 18.0f, FWbDraw::Baseline(Rd.Y + 9.0f, 16.0f, 11.0f), News.Kicker.ToUpper(), FWbFont::Tight(11.0f, 0.08f), P->Text2);
		D.Text(Tx, FWbDraw::Baseline(Rd.Y + 26.0f, 17.0f, 13.0f), News.Headline, FWbFont::W(600, 13.0f), P->Text);
		if (!bCapture && T.LeaveAt < 0.0) { D.Fill(FWbRect(Rd.X + 1.0f, Rd.B() - 3.0f, (Rd.W - 2.0f) * FMath::Clamp(1.0f - float(Age / T.Seconds), 0.0f, 1.0f), 2.0f), P->Accent.MulA(0.9f)); }
		if (bClicked || (bHover && In.Pressed[1])) { T.LeaveAt = Now; }
		EndSurface();
		D.PopXf();
		Y += 66.0f + 6.0f;
	}
}

void FWbUi::ShowSnack(const FString& Icon, int32 IconKind, const FString& Text, const FString& Detail, const FString& Action, const FString& ActionKey, float Seconds)
{
	Snack.bOn = true; Snack.At = Now; Snack.LeaveAt = -1.0; Snack.Seconds = Seconds;
	WbAudio::Ui(IconKind == 2 ? EWbSound::Confirm : (IconKind == 0 ? EWbSound::Warn : EWbSound::Tick));   // sound
	Snack.Icon = Icon; Snack.IconKind = IconKind; Snack.Text = Text; Snack.Detail = Detail; Snack.Action = Action; Snack.ActionKey = ActionKey;
}

void FWbUi::DrawSnack()
{
	if (!Snack.bOn) { return; }
	const double Age = Now - Snack.At;
	if (!bCapture && Snack.LeaveAt < 0.0 && Age > Snack.Seconds) { Snack.LeaveAt = Now; }
	if (Snack.LeaveAt >= 0.0 && Now - Snack.LeaveAt > 0.14) { Snack.bOn = false; return; }
	const FWbFont Fs = FWbFont::W(600, 12.0f), Fd = FWbFont::W(400, 12.0f);
	const float BtnW = Snack.Action.IsEmpty() ? 4.0f : BtnWidth(Snack.Action, nullptr, Snack.ActionKey.IsEmpty() ? nullptr : *Snack.ActionKey, 0);
	const float Wd = 1.0f + 10.0f + 16.0f + 10.0f + D.TextW(Snack.Text, Fs) + (Snack.Detail.IsEmpty() ? 0.0f : 10.0f + D.TextW(Snack.Detail, Fd)) + 10.0f + BtnW + 4.0f + 1.0f;
	const FWbRect R((W - Wd) * 0.5f, H - 104.0f - 32.0f, Wd, 32.0f);
	float Alpha = 1.0f, OffY = 0.0f;
	if (!bCapture)
	{
		const float E = Theme.Ease(TEXT("ease-out"), float(Age / 0.18));
		Alpha = E; OffY = 8.0f * (1.0f - E);
		if (Snack.LeaveAt >= 0.0) { const float L = Theme.Ease(TEXT("ease-in"), float((Now - Snack.LeaveAt) / 0.14)); Alpha *= 1.0f - L; OffY += 6.0f * L; }
	}
	D.PushXf(FVector2f(0.0f, OffY), 1.0f, FVector2f::ZeroVector, Alpha);
	BeginSurface(MakeId(TEXT("snack")), R);
	Pane(R);
	Ico(Snack.Icon, R.X + 11.0f, R.Y + 8.0f, 16.0f, Snack.IconKind == 2 ? P->Pos : Snack.IconKind == 1 ? P->AccentText : P->Text);
	float Tx = R.X + 37.0f;
	Tx += RowText(D, Tx, R.Y + 1.0f, 30.0f, Snack.Text, Fs, P->Text) + 10.0f;
	if (!Snack.Detail.IsEmpty()) { Tx += RowText(D, Tx, R.Y + 1.0f, 30.0f, Snack.Detail, Fd, P->Text2) + 10.0f; }
	if (!Snack.Action.IsEmpty())
	{
		if (Btn(MakeId(TEXT("snack.action")), FWbRect(Tx, R.Y + 5.0f, BtnW, 22.0f), Snack.Action, nullptr, EWbBtn::Default, nullptr, Snack.ActionKey.IsEmpty() ? nullptr : *Snack.ActionKey, 0)) { Snack.LeaveAt = Now; }
	}
	if (!bCapture && Snack.LeaveAt < 0.0) { D.Fill(FWbRect(R.X + 1.0f, R.B() - 3.0f, (R.W - 2.0f) * FMath::Clamp(1.0f - float(Age / Snack.Seconds), 0.0f, 1.0f), 2.0f), P->Accent); }
	EndSurface();
	D.PopXf();
}

// ------------------------------------------------------------------------------------------------ tooltip

void FWbUi::ShowTipNow(const FWbRect& R, const FWbTip& T)
{
	bTipForced = true; bTipVisible = true;
	TipShown = T; TipShownRect = R; TipShownAt = Now - 1.0;
}

void FWbUi::DrawTooltip()
{
	// After 350 ms on a control; at once when the pointer moves from one tip to the next within 400 ms.
	if (!bTipForced)
	{
		if (!bTipWant || In.Pressed[0] || In.Pressed[1] || In.Wheel != 0.0f || In.Keys.Num() > 0)
		{
			if (bTipVisible) { TipHiddenAt = Now; }
			bTipVisible = false; TipKey = 0;
			if (In.Pressed[0] || In.Pressed[1]) { TipSince = Now + 1000.0; }
		}
		else
		{
			if (TipWantKey != TipKey) { TipKey = TipWantKey; TipSince = Now; if (bTipVisible) { TipHiddenAt = Now; } bTipVisible = false; }
			const bool bWarm = Now - TipHiddenAt < 0.4;
			if (!bTipVisible && Now - TipSince >= (bWarm ? 0.06 : Theme.Ms(TEXT("t-tip"), 350.0f) / 1000.0))
			{
				bTipVisible = true; TipShown = TipWant; TipShownRect = TipWantRect; TipShownAt = Now;
			}
		}
	}
	if (!bTipVisible) { return; }
	const FWbTip& T = TipShown;
	const FWbFont Fh = FWbFont::W(600, 12.0f), Fd = FWbFont::W(400, 12.0f), Fx = FWbFont::W(400, 11.0f);
	const float KeyW = T.Key.IsEmpty() ? 0.0f : 8.0f + KeyChipWidth(T.Key);
	const float HeadW = D.TextW(T.Title, Fh) + KeyW;
	float Inner = HeadW;
	TArray<FString> Desc;
	if (!T.Desc.IsEmpty())
	{
		const float Dw = D.TextW(T.Desc, Fd);
		Inner = FMath::Max(Inner, FMath::Clamp(Dw, 150.0f, 262.0f));
		Desc = Wrap(D, T.Desc, Fd, Inner);
	}
	TArray<FString> Extra;
	T.Extra.ParseIntoArray(Extra, TEXT("|"), true);
	if (Extra.Num() == 2) { Inner = FMath::Max(Inner, D.TextW(Extra[0], Fx) + 12.0f + D.TextW(Extra[1], Fx)); }
	const float Wd = FMath::Min(280.0f, Inner + 18.0f);
	Inner = Wd - 18.0f;
	const float Ht = 2.0f + 12.0f + 16.0f + (Desc.Num() > 0 ? 2.0f + 16.0f * Desc.Num() : 0.0f) + (Extra.Num() > 0 ? 4.0f + 1.0f + 4.0f + 16.0f : 0.0f);
	const FWbRect& A = TipShownRect;
	const int32 Side = T.Side != 0 ? T.Side : (A.Y > H * 0.6f ? 1 : 4);
	float X = A.X + A.W * 0.5f - Wd * 0.5f, Y = Side == 1 ? A.Y - Ht - 8.0f : A.B() + 8.0f;
	if (Side == 1 && !Tool.IsEmpty() && A.Y > H - 60.0f) { Y = H - 58.0f - 38.0f - Ht - 6.0f; }   // above the options strip, not on it
	if (Side == 2) { X = A.X - Wd - 8.0f; Y = A.Y + A.H * 0.5f - Ht * 0.5f; }
	if (Side == 3) { X = A.R() + 8.0f; Y = A.Y + A.H * 0.5f - Ht * 0.5f; }
	X = FMath::RoundToFloat(FMath::Clamp(X, 6.0f, W - Wd - 6.0f));
	Y = FMath::RoundToFloat(FMath::Clamp(Y, 6.0f, H - Ht - 6.0f));
	float Alpha = 1.0f;
	if (!bCapture) { Alpha = Theme.Ease(TEXT("ease-out"), float((Now - TipShownAt) / 0.11)); }
	D.PushXf(FVector2f(0.0f, 3.0f * (1.0f - Alpha)), 1.0f, FVector2f::ZeroVector, Alpha);
	const FWbRect R(X, Y, Wd, Ht);
	Pane(R, true, 4.0f);
	float Ty = Y + 7.0f;
	D.Text(X + 9.0f, FWbDraw::Baseline(Ty, 16.0f, 12.0f), T.Title, Fh, P->Text);
	if (!T.Key.IsEmpty()) { KeyChip(X + Wd - 9.0f - KeyChipWidth(T.Key), Ty + 0.5f, T.Key); }
	Ty += 16.0f;
	if (Desc.Num() > 0)
	{
		Ty += 2.0f;
		for (const FString& Line : Desc) { D.Text(X + 9.0f, FWbDraw::Baseline(Ty, 16.0f, 12.0f), Line, Fd, P->Text2); Ty += 16.0f; }
	}
	if (Extra.Num() > 0)
	{
		Ty += 4.0f;
		HLine(X + 9.0f, Ty, Inner, P->Line);
		Ty += 1.0f + 4.0f;
		D.Text(X + 9.0f, FWbDraw::Baseline(Ty, 16.0f, 11.0f), Extra[0], Fx, P->Text2);
		if (Extra.Num() > 1) { D.Text(X + Wd - 9.0f, FWbDraw::Baseline(Ty, 16.0f, 11.0f), Extra[1], Fx, P->Text2, 1.0f); }
	}
	D.PopXf();
}

// ------------------------------------------------------------------------------------------------ menu

void FWbUi::OpenMenu(const TArray<FString>& Items, const FWbRect& Anchor, const TCHAR* Tag)
{
	Menu.bOn = true; Menu.Items = Items; Menu.Anchor = Anchor; Menu.At = Now; Menu.Tag = Tag;
}

FString FWbUi::TakeMenuPick(const TCHAR* Tag)
{
	if (Menu.PickTag != Tag || Menu.Pick.IsEmpty()) { return FString(); }
	const FString Out = Menu.Pick;
	Menu.Pick.Reset(); Menu.PickTag.Reset();
	return Out;
}

void FWbUi::OpenMainMenu(const FWbRect& Anchor)
{
	// Only what works: leaving for the start screen, and quitting. Saving and loading join when the game can.
	TArray<FString> Items;
	Items.Add(TEXT("#") + Model.Company.Name);
	if (bCanSave) { Items.Add(TEXT("check|Save the game|")); }
	Items.Add(TEXT("home|Main menu|"));
	Items.Add(TEXT("-"));
	Items.Add(TEXT("close|Quit|"));
	OpenMenu(Items, Anchor, TEXT("main"));
}

void FWbUi::DrawMenu()
{
	if (!Menu.bOn) { return; }
	// Items: "icon|label|key" ("!" as the key marks a destructive item), "-" a separator, "#text" a heading.
	const FWbFont F = FWbFont::W(400, 12.0f);
	float Wd = 180.0f, Ht = 8.0f + 2.0f;
	for (const FString& It : Menu.Items)
	{
		if (It == TEXT("-")) { Ht += 9.0f; continue; }
		if (It.StartsWith(TEXT("#"))) { Ht += 22.0f; continue; }
		TArray<FString> Parts;
		It.ParseIntoArray(Parts, TEXT("|"), false);
		const FString Key = Parts.IsValidIndex(2) && Parts[2] != TEXT("!") ? Parts[2] : FString();
		Wd = FMath::Max(Wd, 10.0f + 6.0f + 16.0f + 8.0f + D.TextW(Parts.IsValidIndex(1) ? Parts[1] : It, F) + (Key.IsEmpty() ? 0.0f : 8.0f + KeyChipWidth(Key)) + 8.0f);
		Ht += 24.0f;
	}
	float X = Menu.Anchor.X, Y = Menu.Anchor.B() + 4.0f;
	if (Y + Ht > H - 6.0f) { Y = Menu.Anchor.Y - Ht - 4.0f; }
	X = FMath::RoundToFloat(FMath::Clamp(X, 6.0f, W - Wd - 6.0f));
	Y = FMath::RoundToFloat(FMath::Clamp(Y, 6.0f, H - Ht - 6.0f));
	const FWbRect R(X, Y, Wd, Ht);
	float Alpha = bCapture ? 1.0f : Theme.Ease(TEXT("ease-out"), float((Now - Menu.At) / 0.11));
	D.PushXf(FVector2f(0.0f, -2.0f * (1.0f - Alpha)), 1.0f, FVector2f::ZeroVector, Alpha);
	const uint32 Id = MakeId(TEXT("menu"));
	BeginSurface(Id, R);
	Pane(R, true);
	float Iy = Y + 5.0f;
	bool bPicked = false;
	for (int32 i = 0; i < Menu.Items.Num(); ++i)
	{
		const FString& It = Menu.Items[i];
		if (It == TEXT("-")) { HLine(X + 1.0f, Iy + 4.0f, Wd - 2.0f, P->Line); Iy += 9.0f; continue; }
		if (It.StartsWith(TEXT("#"))) { D.Text(X + 11.0f, FWbDraw::Baseline(Iy + 2.0f, 16.0f, 11.0f), It.Mid(1), FWbFont::W(400, 11.0f), P->Text3); Iy += 22.0f; continue; }
		TArray<FString> Parts;
		It.ParseIntoArray(Parts, TEXT("|"), false);
		const bool bDanger = Parts.IsValidIndex(2) && Parts[2] == TEXT("!");
		const FWbRect Row(X + 5.0f, Iy, Wd - 10.0f, 24.0f);
		bool bHover = false, bHeld = false;
		if (Click(MakeId(Id, uint32(i + 1)), Row, &bHover, &bHeld)) { bPicked = true; Menu.PickTag = Menu.Tag; Menu.Pick = Parts.IsValidIndex(1) ? Parts[1] : It; }
		if (bHover) { D.Fill(Row, bHeld ? P->Press : P->Hover, 3.0f); }
		const FWbCol Ink = bDanger && bHover ? P->Neg : P->Text;
		if (Parts.IsValidIndex(0) && !Parts[0].IsEmpty()) { Ico(Parts[0], Row.X + 6.0f, Row.Y + 4.0f, 16.0f, bDanger && bHover ? P->Neg : P->Text2); }
		RowText(D, Row.X + 30.0f, Row.Y, 24.0f, Parts.IsValidIndex(1) ? Parts[1] : It, F, Ink.MulA(bDanger ? 0.38f + 0.62f * (bHover ? 1.0f : 0.0f) : 1.0f));
		if (Parts.IsValidIndex(2) && !Parts[2].IsEmpty() && !bDanger) { KeyChip(Row.R() - 8.0f - KeyChipWidth(Parts[2]), Row.Y + 4.5f, Parts[2]); }
		Iy += 24.0f;
	}
	EndSurface();
	D.PopXf();
	// A click elsewhere, or a pick, closes it.
	if (bPicked || ((In.Pressed[0] || In.Pressed[1]) && HotSurface != Id && Now - Menu.At > 0.05)) { Menu.bOn = false; }
}

// ------------------------------------------------------------------------------------------------ the Why? inspector

void FWbUi::ShowWhy(const FString& What, const FWbRect* Anchor, const FVector2f* At)
{
	const FWbVmWhy* Src = nullptr;
	if (What.StartsWith(TEXT("vehicle:")))
	{
		if (const FWbVmVehicle* V = Model.Vehicle(What.Mid(8))) { Src = &V->Why; }
	}
	else if (What == TEXT("station")) { Src = &Model.Station.Why; }
	else if (What.StartsWith(TEXT("station:")))
	{
		const FWbVmStation* S = Model.RealStation(What.Mid(8));
		Src = S ? &S->Why : &Model.Station.Why;
	}
	if (!Src || Src->Cause.IsEmpty()) { return; }
	Why.bOn = true; Why.Data = *Src; Why.OpenedAt = Now;
	Why.bAnchor = Anchor != nullptr;
	if (Anchor) { Why.Anchor = *Anchor; }
	Why.At = At ? *At : FVector2f(600.0f, 300.0f);
}

void FWbUi::DrawWhy()
{
	if (!Why.bOn) { return; }
	// .pop: 320 wide, 10 padding: heading, the cause in one sentence, detail, up to three fixes.
	const float Wd = 320.0f, Inner = Wd - 22.0f;
	const FWbFont Fc = FWbFont::W(500, 13.0f), Fd = FWbFont::W(400, 12.0f);
	const TArray<FString> Cause = Wrap(D, Why.Data.Cause, Fc, Inner), Detail = Wrap(D, Why.Data.Detail, Fd, Inner);
	const float Ht = 22.0f + 20.0f + 4.0f + 19.0f * Cause.Num() + 4.0f + 17.0f * Detail.Num() + (Why.Data.Fixes.Num() > 0 ? 10.0f + 28.0f * Why.Data.Fixes.Num() + 4.0f * (Why.Data.Fixes.Num() - 1) : 0.0f);
	float X = Why.At.X, Y = Why.At.Y;
	if (Why.bAnchor) { X = Why.Anchor.X; Y = Why.Anchor.B() + 6.0f; if (Y + Ht > H - 8.0f) { Y = Why.Anchor.Y - Ht - 6.0f; } }
	X = FMath::RoundToFloat(FMath::Clamp(X, 8.0f, W - Wd - 8.0f));
	Y = FMath::RoundToFloat(FMath::Clamp(Y, 44.0f, H - Ht - 8.0f));
	const FWbRect R(X, Y, Wd, Ht);
	const float Alpha = bCapture ? 1.0f : Theme.Ease(TEXT("ease-out"), float((Now - Why.OpenedAt) / 0.13));
	D.PushXf(FVector2f(0.0f, -2.0f * (1.0f - Alpha)), 1.0f, FVector2f::ZeroVector, Alpha);
	const uint32 Id = MakeId(TEXT("why"));
	BeginSurface(Id, R);
	Pane(R, true);
	const float L = X + 11.0f;
	float Ty = Y + 11.0f;
	Ico(TEXT("why"), L, Ty + 2.0f, 16.0f, P->AccentText);
	float Tx = L + 22.0f + RowText(D, L + 22.0f, Ty, 20.0f, TEXT("Why?"), FWbFont::W(600, 11.0f), P->AccentText) + 6.0f;
	RowText(D, Tx, Ty, 20.0f, Why.Data.Subject, FWbFont::W(500, 11.0f), P->Text3);
	const FWbTip Tc{ TEXT("Close"), TEXT("Esc") };
	if (IconBtn(MakeId(Id, 1), FWbRect(X + Wd - 7.0f - 22.0f, Y + 10.0f, 22.0f, 22.0f), TEXT("close"), false, &Tc)) { Why.bOn = false; }
	Ty += 20.0f + 4.0f;
	for (const FString& Line : Cause) { D.Text(L, FWbDraw::Baseline(Ty, 19.0f, 13.0f), Line, Fc, P->Text); Ty += 19.0f; }
	Ty += 4.0f;
	for (const FString& Line : Detail) { D.Text(L, FWbDraw::Baseline(Ty, 17.0f, 12.0f), Line, Fd, P->Text2); Ty += 17.0f; }
	if (Why.Data.Fixes.Num() > 0) { Ty += 10.0f; }
	for (int32 i = 0; i < Why.Data.Fixes.Num(); ++i)
	{
		const FWbVmFix& Fix = Why.Data.Fixes[i];
		const FWbRect B(L, Ty, Inner, 28.0f);
		bool bHover = false, bHeld = false;
		const bool bClicked = Click(MakeId(Id, uint32(10 + i)), B, &bHover, &bHeld);
		FWbRect Bd = B;
		if (bHeld) { Bd.Y += 1.0f; }
		const bool bPrimary = Fix.bPrimary;
		D.Fill(Bd, bPrimary ? (bHover ? P->AccentHi : P->Accent) : bHeld ? P->Press : bHover ? P->Hover : P->Raise, 4.0f);
		if (!bPrimary) { D.Stroke(Bd, bHover ? P->LineStrong : P->Line, 4.0f); }
		const FWbCol Ink = bPrimary ? P->TextOnAccent : P->Text;
		Ico(Fix.Icon, Bd.X + 11.0f, Bd.Y + 6.0f, 16.0f, bPrimary ? P->TextOnAccent : P->Text2);
		D.Text(Bd.X + 33.0f, FWbDraw::Baseline(Bd.Y + 8.0f, 12.0f, 12.0f), Fix.Label, FWbFont::W(bPrimary ? 600 : 500, 12.0f), Ink);
		float Rx = Bd.R() - 11.0f;
		if (i == 0) { const float Kw = KeyChipWidth(TEXT("Enter")); KeyChip(Rx - Kw + 4.0f, Bd.Y + 6.5f, TEXT("Enter")); Rx -= Kw - 4.0f + 6.0f; }
		if (!Fix.Cost.IsEmpty()) { D.Text(Rx, FWbDraw::Baseline(Bd.Y + 8.0f, 12.0f, 12.0f), Fix.Cost, FWbFont::W(500, 12.0f), bPrimary ? P->TextOnAccent.MulA(0.75f) : P->Text2, 1.0f); }
		if (bClicked)
		{
			Why.bOn = false;
			if (!Fix.OpenKind.IsEmpty()) { Open(Fix.OpenKind, Fix.OpenKey); }
			else { ShowSnack(TEXT("check"), 2, Fix.Toast.IsEmpty() ? Fix.Label : Fix.Toast, Fix.Cost.IsEmpty() ? TEXT("Done") : TEXT("−") + Fix.Cost, TEXT("Undo"), TEXT("Ctrl+Z")); }
		}
		Ty += 32.0f;
	}
	EndSurface();
	D.PopXf();
	if ((In.Pressed[0] || In.Pressed[1]) && HotSurface != Id && !Menu.bOn && Now - Why.OpenedAt > 0.05) { Why.bOn = false; }
}

// ------------------------------------------------------------------------------------------------ keys

bool FWbUi::Back()
{
	if (Menu.bOn) { Menu.bOn = false; return true; }
	if (Why.bOn) { Why.bOn = false; return true; }
	if (!LineEdit.IsEmpty()) { EndLineEdit(); return true; }
	if (!Tool.IsEmpty()) { SetTool(FString()); return true; }
	if (bWhyMode) { bWhyMode = false; return true; }
	if (!bHud) { bHud = true; return true; }
	if (CloseTop()) { return true; }
	// Nothing left to put away: the menu (the running game only; the showcase has none).
	if (!bDemo && !bStartScreen) { OpenMainMenu(FWbRect(W - 6.0f - 28.0f, 3.5f, 28.0f, 28.0f)); return true; }
	return false;
}

bool FWbUi::OnKey(const FKey& Key, bool bCtrl, bool bShift, bool bAlt)
{
	In.Keys.Add(Key);
	if (bTipForced) { bTipForced = false; bTipVisible = false; }
	if (bTextFocus && TextId != 0)
	{
		// Typing a name: every key is the field's until Enter or Escape; no hotkey fires and the camera gets none.
		if (Key == EKeys::Enter) { bTextCommit = true; }
		else if (Key == EKeys::Escape) { TextId = 0; bTextFocus = false; }
		else if (Key == EKeys::BackSpace) { if (TextBuf.Len() > 0) { TextBuf.LeftChopInline(1); } }
		else if (!bCtrl && !bAlt && TextBuf.Len() < 30)
		{
			const FString N = Key.GetFName().ToString();
			static const TCHAR* DigitNames[10] = { TEXT("Zero"), TEXT("One"), TEXT("Two"), TEXT("Three"), TEXT("Four"), TEXT("Five"), TEXT("Six"), TEXT("Seven"), TEXT("Eight"), TEXT("Nine") };
			if (N.Len() == 1 && FChar::IsAlpha(N[0])) { TextBuf.AppendChar(bShift ? FChar::ToUpper(N[0]) : FChar::ToLower(N[0])); }
			else if (Key == EKeys::SpaceBar) { if (TextBuf.Len() > 0) { TextBuf.AppendChar(TEXT(' ')); } }
			else if (Key == EKeys::Hyphen) { TextBuf.AppendChar(TEXT('-')); }
			else if (Key == EKeys::Apostrophe) { TextBuf.AppendChar(TEXT('\'')); }
			else if (Key == EKeys::Period) { TextBuf.AppendChar(TEXT('.')); }
			else if (bShift && Key == EKeys::Seven) { TextBuf.AppendChar(TEXT('&')); }
			else { for (int32 i = 0; i < 10; ++i) { if (N == DigitNames[i]) { TextBuf.AppendChar(TCHAR('0' + i)); } } }
		}
		return true;
	}
	if (bStartScreen)
	{
		// The start screen takes its four letters and nothing else; the camera keeps its keys.
		FWbUiAction A;
		A.Type = (Key == EKeys::N || Key == EKeys::Enter) ? EWbAct::NewGame : (Key == EKeys::C && bCanContinue) ? EWbAct::Continue : (Key == EKeys::L && SaveNames.Num() > 0) ? EWbAct::Load : Key == EKeys::Q ? EWbAct::Quit : EWbAct::None;
		if (A.Type == EWbAct::None) { return false; }
		if (A.Type == EWbAct::Load) { A.Text = SaveNames[0]; }
		Act(A);
		return true;
	}
	if (Key == EKeys::Escape) { return Back(); }
	if (Key == EKeys::Enter && !LineEdit.IsEmpty()) { EndLineEdit(); return true; }
	if (bCtrl)
	{
		if (Key == EKeys::Z || Key == EKeys::Y) { ShowSnack(TEXT("undo"), 0, TEXT("Nothing to undo"), FString(), FString(), FString(), 2.5f); return true; }
		return false;
	}
	if (bAlt) { return false; }
	// Keyboard focus inside the focused window: Tab and Shift+Tab, then the arrow keys; Enter or Space activates.
	if (Key == EKeys::Tab || (bFocusVisible && (Key == EKeys::Left || Key == EKeys::Right || Key == EKeys::Up || Key == EKeys::Down)))
	{
		if (PrevFocusables.Num() == 0) { return Key == EKeys::Tab; }
		const bool bBack = (Key == EKeys::Tab && bShift) || Key == EKeys::Left || Key == EKeys::Up;
		const int32 At = PrevFocusables.IndexOfByKey(FocusId);
		const int32 N = PrevFocusables.Num();
		FocusId = PrevFocusables[At == INDEX_NONE ? (bBack ? N - 1 : 0) : (At + (bBack ? N - 1 : 1)) % N];
		bFocusVisible = true;
		return true;
	}
	if (bFocusVisible && FocusId != 0 && (Key == EKeys::Enter || Key == EKeys::SpaceBar) && !Why.bOn)
	{
		FocusActivate = FocusId;
		return true;
	}
	// Build tools: the digits in bar order.
	static const FKey Digits[] = { EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five, EKeys::Six, EKeys::Seven, EKeys::Eight };
	for (int32 i = 0; i < 8 && i < Model.Tools.Num(); ++i)
	{
		if (Key == Digits[i]) { SetTool(Tool == Model.Tools[i].Id ? FString() : Model.Tools[i].Id); return true; }
	}
	// The options of the active tool: Q W E R T in strip order. With no tool these keys stay the camera's.
	if (!Tool.IsEmpty())
	{
		static const FKey Opts[] = { EKeys::Q, EKeys::W, EKeys::E, EKeys::R, EKeys::T };
		for (const FWbVmTool& T : Model.Tools)
		{
			if (T.Id != Tool) { continue; }
			for (int32 i = 0; i < 5; ++i)
			{
				// Only the keys that are an option of this tool are taken; the others stay the camera's.
				if (Key == Opts[i] && i < T.Options.Num()) { SetTool(Tool, i); return true; }
			}
		}
	}
	if (Key == EKeys::V) { OpenPanel(TEXT("vehicles")); return true; }
	if (Key == EKeys::L) { Toggle(TEXT("lines")); return true; }
	// F and R tilt the camera (game/README.md): finances is B, "the books".
	if (Key == EKeys::B) { OpenPanel(TEXT("finances")); return true; }
	if (Key == EKeys::G && bDemo) { ShowNews(); return true; }     // the Gazette is sample news: only in the showcase
	if (Key == EKeys::H)
	{
		bWorldLabels = !bWorldLabels;
		ShowSnack(TEXT("town"), 0, bWorldLabels ? TEXT("World labels on") : TEXT("World labels off"), FString(), FString(), TEXT("H"), 2.0f);
		return true;
	}
	if (Key == EKeys::C)
	{
		// Follow: the main camera keeps on the vehicle of the front window (the key shown on the live view's button).
		FWbWindow* Front = Focused();
		if (!Front || (Front->Kind != TEXT("vehicle") && Front->Kind != TEXT("liveview"))) { return false; }
		const bool bOn = !Front->bFollow;
		for (FWbWindow& Other : Windows) { Other.bFollow = false; }
		Front->bFollow = bOn;
		if (OnFollow) { OnFollow(Front->Key, bOn); }
		return true;
	}
	if (Key == EKeys::SpaceBar) { SetSpeed(Model.Clock.Speed == 0 ? 1 : 0); return true; }
	if (Key == EKeys::Equals || Key == EKeys::Add) { SetSpeed(Model.Clock.Speed + 1); return true; }
	if (Key == EKeys::Hyphen || Key == EKeys::Subtract) { SetSpeed(Model.Clock.Speed - 1); return true; }
	if (Key == EKeys::F1) { bWhyMode = !bWhyMode; if (bWhyMode) { SetTool(FString()); } return true; }
	if (Key == EKeys::P) { bHud = !bHud; return true; }
	if (Key == EKeys::F6) { Theme.Toggle(); SaveLayout(); return true; }
	if (Key == EKeys::F3) { SetUserScale(UserScale * 100.0f - 5.0f); SaveLayout(); return true; }
	if (Key == EKeys::F4) { SetUserScale(UserScale * 100.0f + 5.0f); SaveLayout(); return true; }
	if (Key == EKeys::F7) { bBlur = !bBlur; SaveLayout(); return true; }
	if (Key == EKeys::Enter && Why.bOn && Why.Data.Fixes.Num() > 0)
	{
		const FWbVmFix Fix = Why.Data.Fixes[0];
		Why.bOn = false;
		if (!Fix.OpenKind.IsEmpty()) { Open(Fix.OpenKind, Fix.OpenKey); }
		else { ShowSnack(TEXT("check"), 2, Fix.Toast.IsEmpty() ? Fix.Label : Fix.Toast, Fix.Cost.IsEmpty() ? TEXT("Done") : TEXT("−") + Fix.Cost, TEXT("Undo"), TEXT("Ctrl+Z")); }
		return true;
	}
	return false;
}

// ------------------------------------------------------------------------------------------------ calibration card

void FWbUi::DrawCalibration()
{
	// Known sRGB values at known places, read back from the capture by tools/ui/ue_compare.py to check
	// that a colour token reaches the screen as the same number a browser would show.
	static const uint32 Solid[] = { 0x000000, 0x0F1218, 0x12151B, 0x404040, 0x808080, 0xA9B1BC, 0xF1F3F6, 0xFFB224, 0x49D487, 0xFF6E6E, 0xBF3024, 0xFFFFFF };
	for (int32 i = 0; i < 12; ++i) { D.Fill(FWbRect(40.0f + 60.0f * i, 40.0f, 50.0f, 50.0f), FWbCol::Hex(Solid[i])); }
	// Translucent over the flat background: pane .84, white .15, white .085, black .5, accent .15, black .26
	const FWbCol Over[] = { P->Pane, P->LineStrong, P->Line, P->EdgeLo, P->Select, P->Well, P->Hover, P->PaneOver };
	for (int32 i = 0; i < 8; ++i) { D.Fill(FWbRect(40.0f + 60.0f * i, 110.0f, 50.0f, 50.0f), Over[i]); }
	// The same through the rounded-box path, with a hairline border.
	for (int32 i = 0; i < 8; ++i)
	{
		const FWbRect R(40.0f + 60.0f * i, 180.0f, 50.0f, 50.0f);
		D.Fill(R, Over[i], 6.0f);
		D.Stroke(R, P->LineStrong, 6.0f);
	}
	// Hairlines and a pane.
	for (int32 i = 0; i < 6; ++i) { HLine(40.0f, 250.0f + 4.0f * i, 400.0f, FWbCol(1, 1, 1, 1)); VLine(460.0f + 4.0f * i, 250.0f, 24.0f, FWbCol(1, 1, 1, 1)); }
	Pane(FWbRect(40.0f, 300.0f, 380.0f, 120.0f));
	Pane(FWbRect(460.0f, 300.0f, 280.0f, 120.0f), true, 4.0f);
	// Type: every size and weight on the pane.
	static const float Sizes[] = { 10.0f, 11.0f, 12.0f, 13.0f, 14.0f, 16.0f, 20.0f, 28.0f };
	float Y = 460.0f;
	for (float S : Sizes)
	{
		float X = 40.0f;
		for (int32 Wt = 400; Wt <= 700; Wt += 100) { X += D.Text(X, Y, FString::Printf(TEXT("Hollowbrook & Western 0123456789 %dpx/%d  "), int32(S), Wt), FWbFont::W(Wt, S), FWbCol::Hex(0xF1F3F6)) + 20.0f; }
		Y += S + 12.0f;
	}
	static const TCHAR* Names[] = { TEXT("select"), TEXT("track"), TEXT("station"), TEXT("signals"), TEXT("depot"), TEXT("steam"), TEXT("why"), TEXT("pin"), TEXT("close"), TEXT("passengers"), TEXT("coal"), TEXT("running") };
	static const float IconSizes[] = { 12.0f, 14.0f, 16.0f, 20.0f, 24.0f };
	float Iy = Y + 10.0f;
	for (float S : IconSizes)
	{
		for (int32 i = 0; i < 12; ++i) { Ico(Names[i], 40.0f + 40.0f * i, Iy, S, FWbCol::Hex(0xF1F3F6)); }
		Iy += S + 12.0f;
	}
}
