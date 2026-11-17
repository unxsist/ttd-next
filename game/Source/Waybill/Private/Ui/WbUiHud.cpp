// The frame loop and the HUD: top bar, build bar and tool options, mini-map, news toast, undo snack,
// tooltip, menu, the Why? inspector, hotkeys. Numbers are the prototype's (css/screens.css, js/hud.js);
// tools/ui/ue_rects.sh prints the boxes they were checked against. What stands in the world (labels,
// tags, callouts) is WbUiWorld.cpp.
//
// Calm by default (docs/ui/design-system.md): the running game shows the top bar, the build bar and a
// small mini-map and nothing else. The goal chip, the bell's count, news and callouts are the prototype's
// sample state and appear only in the showcase (bDemo: -wbdemo and the comparison captures).
#include "Ui/WbUi.h"
#include "Ui/WbUiLang.h"
#include "WbAudioEvents.h"   // sound
#include "WbCommon.h"
#include "WbTune.h"   // see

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
		WbT(Text).ParseIntoArray(Words, TEXT(" "), true);      // night 5: translated whole, then wrapped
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
	MarksSeen.Reset();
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
	else if (bStartScreen || bLoading)
	{
		// The main menu over the living world: no HUD, nothing in the world named.
		if (bLoading) { DrawLoading(); }
		else { DrawMainMenu(); DrawScreens(); }
		DrawMenu();
		DrawTooltip();
	}
	else
	{
		LayoutHud();
		if (bHud) { DrawDemand(); DrawWorld(); if (!bDemo) { DrawGuideWorld(); } DrawPops(); DrawToolProblems(); DrawCursorChip(); }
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
		DrawScreens();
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
	// Direction J2 (docs/ui/design-system.md 3.1): no box. The company's figures, the date and three round buttons stand on
	// a short dark gradient from the top edge: the shadow of a bar above the screen, so it has no edge of its own.
	D.Shadow(FWbRect(-200.0f, -80.0f, W + 400.0f, 80.0f), FWbShadowLayer{ 0.0f, 34.0f, 64.0f, FWbCol(0.0f, 0.0f, 0.0f, 0.62f) });
	const float Cy = 23.0f;                                     // the strip's middle
	const FWbCol Shade(0.0f, 0.0f, 0.0f, 0.45f);
	auto TextS = [&](float X, float Base, const FString& S, const FWbFont& F, const FWbCol& C, float Align = 0.0f)
	{
		// a soft dark copy one pixel down keeps the words readable over a bright roof
		D.Text(X, Base + 1.0f, S, F, Shade.MulA(C.A), Align);
		return D.Text(X, Base, S, F, C, Align);
	};
	const FWbFont FVal = FWbFont::W(500, 16.0f), FLab = FWbFont::W(400, 11.5f), FSmall = FWbFont::W(500, 11.5f);
	auto Hot = [&](uint32 Id, const FWbRect& B, const FWbTip* T)
	{
		bool bHover = false, bHeld = false;
		const bool bClicked = Click(Id, B, &bHover, &bHeld);
		if (bHover && T) { Tip(B, *T); }
		const float Hv = Anim(Id, bHover ? 1.0f : 0.0f, 80.0f);
		if (Hv > 0.0f || bHeld) { D.Fill(B, (bHeld ? P->Press : P->Hover).MulA(bHeld ? 1.0f : Hv * 0.8f), 8.0f); }
		return bClicked;
	};
	// One figure: an icon, a small label over a value (or the value over a small coloured note, the money).
	struct FStat { FString Icon, Label, Value, Note; FWbCol NoteC; FWbTip Tip; FString Do; };
	TArray<FStat> Left, Right;
	if (Model.Company.bMoneyKnown)
	{
		// The balance rolls to a new value over 450 ms; under it this month's result so far.
		if (!bBalanceInit || bCapture) { BalanceShown = double(Model.Company.Balance); bBalanceInit = true; }
		else { BalanceShown += (double(Model.Company.Balance) - BalanceShown) * FMath::Min(1.0, double(Dt) * 8.0); }
		FStat S;
		S.Icon = TEXT("finances");
		S.Value = WbFmt::Money(int64(FMath::RoundToDouble(BalanceShown)));
		const int64 Chg = Model.Company.YearChange;
		if (bDemo || Chg != 0) { S.Note = WbFmt::Money(Chg, true) + (bDemo ? FString() : FString(TEXT(" / month"))); S.NoteC = Chg > 0 ? P->Pos : Chg < 0 ? P->Neg : P->Text2; }
		S.Tip = FWbTip{ TEXT("Finances"), KeyText(TEXT("win.books")), bDemo ? TEXT("Balance now, and profit so far this year.") : TEXT("What is in the bank, and this month's result so far."), FString(), 4 };
		S.Do = TEXT("finances");
		Left.Add(S);
	}
	if (Model.bFromSimulation)
	{
		// Only what the simulation counts: what the towns' people and post went by your lines last month, the freight your
		// stations took in, and what the company is worth in money and vehicles (it keeps no value for track and buildings).
		int64 Pax = 0, Mail = 0, Freight = 0, Fleet = 0;
		for (const FWbVmTown& T : Model.Towns) { if (T.bReal) { Pax += T.PaxCarriedLast; Mail += T.MailCarriedLast; } }
		FString FreightUnit;
		bool bOneUnit = true;
		for (const FWbVmStation& St : Model.Stations)
		{
			for (const FWbVmStationCargo& C : St.Cargo)
			{
				if (C.Cargo == TEXT("passengers") || C.Cargo == TEXT("mail") || C.DeliveredLast <= 0) { continue; }
				Freight += C.DeliveredLast;
				if (FreightUnit.IsEmpty()) { FreightUnit = C.Unit; } else if (FreightUnit != C.Unit) { bOneUnit = false; }
			}
		}
		for (const FWbVmVehicle& V : Model.Vehicles) { Fleet += FMath::Max<int64>(0, V.Value); }
		Left.Add(FStat{ TEXT("passengers"), TEXT("Passengers"), WbFmt::Int(Pax), FString(), FWbCol(), FWbTip{ TEXT("Passengers"), FString(), TEXT("People from the towns your lines carried last month."), FString(), 4 } });
		Left.Add(FStat{ TEXT("mail"), TEXT("Mail"), WbFmt::Int(Mail), FString(), FWbCol(), FWbTip{ TEXT("Mail"), FString(), TEXT("Bags of post from the towns your lines carried last month."), FString(), 4 } });
		const FString Unit = bOneUnit && FreightUnit == TEXT("tonnes") ? FString(TEXT(" t")) : FString();
		Right.Add(FStat{ TEXT("goods"), TEXT("Freight"), WbFmt::Int(Freight) + Unit, FString(), FWbCol(), FWbTip{ TEXT("Freight"), FString(), TEXT("Goods your stations delivered last month."), FString(), 4 } });
		if (Model.Company.bMoneyKnown)
		{
			Right.Add(FStat{ TEXT("profit"), TEXT("Company value"), WbFmt::Compact(Model.Company.Balance + Fleet), FString(), FWbCol(), FWbTip{ TEXT("Company value"), FString(), TEXT("Money in the bank and what your vehicles would fetch if sold. Track and buildings are not counted."), FString(), 4 }, TEXT("finances") });
		}
	}
	auto StatW = [&](const FStat& S)
	{
		const float Tw = S.Label.IsEmpty() ? FMath::Max(D.TextW(S.Value, FVal), D.TextW(S.Note, FSmall)) : FMath::Max(D.TextW(S.Label, FLab), D.TextW(S.Value, FVal));
		return 20.0f + 10.0f + Tw;
	};
	auto DrawStat = [&](const FStat& S, float X, int32 i)
	{
		const float Wd = StatW(S);
		const FWbRect B(X - 8.0f, Cy - 19.0f, Wd + 16.0f, 38.0f);
		const uint32 Id = MakeId(MakeId(TEXT("tb.stat")), uint32(i));
		Mark(TEXT("stat:") + S.Icon, B);
		if (Hot(Id, B, &S.Tip) && !S.Do.IsEmpty()) { OpenPanel(S.Do); }
		Ico(S.Icon, X, Cy - 10.0f, 20.0f, Shade);
		Ico(S.Icon, X, Cy - 11.0f, 20.0f, P->Text);
		const float Tx = X + 30.0f;
		if (S.Label.IsEmpty())
		{
			TextS(Tx, Cy + (S.Note.IsEmpty() ? 5.5f : -1.0f), S.Value, FVal, P->Text);
			if (!S.Note.IsEmpty()) { TextS(Tx, Cy + 14.0f, S.Note, FSmall, S.NoteC); }
		}
		else
		{
			TextS(Tx, Cy - 4.0f, S.Label, FLab, P->Text.MulA(0.86f));
			TextS(Tx, Cy + 13.0f, S.Value, FVal, P->Text);
		}
		return Wd;
	};
	// ---- centre: the date in gold, the four speeds under it ----
	const FString Date = WbFmt::Date(Model.Clock.Day, Model.Clock.Month, Model.Clock.Year);
	const FWbFont FDate = FWbFont::W(500, 17.0f);
	const float SpeedW = 4.0f * 24.0f + 3.0f * 4.0f;
	const float CentreW = FMath::Max(D.TextW(Date, FDate), SpeedW) + 24.0f;
	const float CxL = FMath::RoundToFloat((W - CentreW) * 0.5f);
	{
		const FWbRect C(CxL, 0.0f, CentreW, 50.0f);
		BeginSurface(MakeId(TEXT("topbar.date")), C);
		FString SeasonName = Model.Clock.Season.Left(1).ToUpper() + Model.Clock.Season.Mid(1);
		const FString Era = bDemo ? FString() : Model.Clock.EraName;
		const FWbTip T{ Era.IsEmpty() ? SeasonName : SeasonName + TEXT(", ") + Era, FString(), Model.Clock.NextSeason + (bDemo ? TEXT(" Farms deliver most grain in late summer.") : TEXT("")), TEXT("Year length|") + Model.Clock.YearLength, 4 };
		const FWbRect DateR(CxL, 2.0f, CentreW, 22.0f);
		Hot(MakeId(TEXT("tb.when")), DateR, &T);
		TextS(W * 0.5f, 19.0f, Date, FDate, P->AccentText, 0.5f);
		// the year as a hairline under the date: how far into it the game is
		static const TArray<FString> SpeedIcons = { TEXT("pause"), TEXT("play"), TEXT("fast"), TEXT("fastest") };
		static const TArray<FWbTip> SpeedTips = {
			FWbTip{ TEXT("Pause"), TEXT("Space"), TEXT("You can still build while paused."), FString(), 4 }, FWbTip{ TEXT("Normal speed"), TEXT("Space"), FString(), FString(), 4 },
			FWbTip{ TEXT("Fast"), TEXT("+"), TEXT("Three times normal speed."), FString(), 4 }, FWbTip{ TEXT("Fastest"), TEXT("+"), TEXT("As fast as your computer allows."), FString(), 4 } };
		float Sx = FMath::RoundToFloat(W * 0.5f - SpeedW * 0.5f);
		for (int32 i = 0; i < 4; ++i)
		{
			const FWbRect B(Sx, 26.0f, 24.0f, 18.0f);
			const uint32 Id = MakeId(MakeId(TEXT("tb.speed")), uint32(i + 1));
			bool bHover = false, bHeld = false;
			Mark(TEXT("speed:") + SpeedIcons[i], B);
			if (Click(Id, B, &bHover, &bHeld) && i != Model.Clock.Speed) { SetSpeed(i); }
			if (bHover) { Tip(B, SpeedTips[i]); }
			const bool bOn = i == Model.Clock.Speed;
			const FWbCol Bg = bOn ? (i == 0 ? P->Warn : P->Accent) : bHeld ? P->Press : bHover ? P->Hover.WithA(0.22f) : FWbCol(0.08f, 0.085f, 0.095f, 0.62f);
			D.Fill(B, Bg, 9.0f);
			Ico(SpeedIcons[i], B.X + 5.0f, B.Y + 2.0f, 14.0f, bOn ? P->TextOnAccent : bHover ? P->Text : P->Text.MulA(0.82f));
			Sx += 24.0f + 4.0f;
		}
		EndSurface();
	}
	// ---- left of the date: money, passengers, mail; right of it: freight, the company's value ----
	const float Gap = 22.0f;
	{
		float Total = 0.0f;
		for (const FStat& S : Left) { Total += StatW(S) + Gap * 2.0f + 1.0f; }
		float X = CxL - Gap - Total + Gap;
		const FWbRect Grp(X - Gap, 0.0f, Total + Gap, 48.0f);
		BeginSurface(MakeId(TEXT("topbar.left")), Grp);
		for (int32 i = 0; i < Left.Num(); ++i)
		{
			X += DrawStat(Left[i], X, i) + Gap;
			VLine(X, Cy - 11.0f, 22.0f, P->Text.MulA(0.22f));
			X += 1.0f + Gap;
		}
		EndSurface();
	}
	{
		float X = CxL + CentreW + Gap;
		float Total = 0.0f;
		for (const FStat& S : Right) { Total += StatW(S) + Gap * 2.0f + 1.0f; }
		const FWbRect Grp(X - Gap, 0.0f, Total + Gap, 48.0f);
		BeginSurface(MakeId(TEXT("topbar.right")), Grp);
		for (int32 i = 0; i < Right.Num(); ++i)
		{
			VLine(X - Gap, Cy - 11.0f, 22.0f, P->Text.MulA(0.22f));
			X += DrawStat(Right[i], X + 1.0f, 10 + i) + Gap * 2.0f + 1.0f;
		}
		EndSurface();
	}
	// ---- far left: the company's round emblem (its name in the tooltip) ----
	{
		const FWbRect E(14.0f, 6.0f, 36.0f, 36.0f);
		BeginSurface(MakeId(TEXT("topbar.emblem")), E);
		bool bHover = false;
		const FWbTip T{ Model.Company.Name, KeyText(TEXT("win.books")), TEXT("Your company: its money, this month and last."), FString(), 4 };
		const bool bClicked = Click(MakeId(TEXT("tb.company")), E, &bHover);
		if (bHover) { Tip(E, T); }
		Mark(TEXT("company"), E);
		D.Shadow(E, FWbShadowLayer{ 0.0f, 2.0f, 8.0f, FWbCol(0.0f, 0.0f, 0.0f, 0.4f) }, 18.0f);
		if (UTexture* Tex = EmblemPicture()) { D.Image(Tex, E, FWbCol(1, 1, 1, 1), FBox2f(FVector2f(0, 0), FVector2f(1, 1)), FVector4f(18, 18, 18, 18)); }
		else
		{
			D.Fill(E, bBlur ? P->Pane : P->PaneFlat, 18.0f);
			Ico(TEXT("logo"), E.X + 8.0f, E.Y + 8.0f, 20.0f, P->AccentText);
		}
		if (bHover) { D.Stroke(E, P->Accent.MulA(0.8f), 18.0f, 1.5f, false); }
		if (bClicked) { OpenPanel(TEXT("finances")); }
		EndSurface();
	}
	// ---- far right: Why?, notifications, postcard, menu: small round buttons ----
	{
		const float Bd = 30.0f, Step = 36.0f;
		float Rx = W - 14.0f - Bd;
		const FWbRect Grp(Rx - 3.0f * Step - 4.0f, 4.0f, 4.0f * Step + 8.0f, Bd + 8.0f);
		BeginSurface(MakeId(TEXT("topbar.buttons")), Grp);
		auto Round = [&](const TCHAR* Name, const TCHAR* Icon, bool bOn, const FWbTip& T, const TCHAR* Badge)
		{
			const FWbRect B(Rx, 8.0f, Bd, Bd);
			const uint32 Id = MakeId(*(FString(TEXT("tb.")) + Name));
			bool bHover = false, bHeld = false;
			const bool bClicked = Click(Id, B, &bHover, &bHeld);
			if (bHover) { Tip(B, T); }
			Mark(FString(TEXT("tb:")) + Name, B);
			const float Hv = Anim(Id, bHover ? 1.0f : 0.0f, 80.0f);
			D.Fill(B, bOn ? P->Select.WithA(0.9f) : FWbCol::Mix(FWbCol(0.07f, 0.075f, 0.085f, 0.58f), FWbCol(0.16f, 0.165f, 0.18f, 0.8f), bHeld ? 1.0f : Hv), Bd * 0.5f);
			Ico(Icon, B.X + 6.0f, B.Y + 6.0f, 18.0f, bOn ? P->AccentText : P->Text);
			if (Badge)
			{
				const FWbRect Dot(B.R() - 11.0f, B.Y - 2.0f, 14.0f, 14.0f);
				D.Fill(Dot, P->Accent, 7.0f);
				D.Text(Dot.X + 7.0f, Dot.Y + 10.5f, Badge, FWbFont::W(700, 9.5f), P->TextOnAccent, 0.5f);
			}
			Rx -= Step;
			return bClicked;
		};
		const FWbTip Tm{ TEXT("Menu"), TEXT("Esc"), TEXT("Settings, saving and loading, and leaving the game."), FString(), 4 }, Tc{ TEXT("Postcard mode"), KeyText(TEXT("view.postcard")), TEXT("Hide the interface and take a picture."), FString(), 4 };
		int32 NAlerts = 0;
		for (const FWbWorldThing& T : Things) { NAlerts += T.Alert.IsEmpty() ? 0 : 1; }
		const FString Count = bDemo ? FString(TEXT("3")) : NAlerts > 0 ? FString::FromInt(FMath::Min(NAlerts, 9)) : FString();
		const FWbTip Tn{ TEXT("Notifications"), FString(), bDemo ? TEXT("Three things want your attention.") : NAlerts > 0 ? TEXT("What the game says is wrong, newest first.") : TEXT("Nothing needs you."), FString(), 4 };
		const FWbTip Tw{ TEXT("Why?"), KeyText(TEXT("view.why")), TEXT("Click, then click anything in the world to have it explained."), FString(), 4 };
		if (Round(TEXT("menu"), TEXT("settings"), false, Tm, nullptr) && !bDemo) { PushScreen(EWbScreen::Pause); }
		if (Round(TEXT("camera"), TEXT("camera"), false, Tc, nullptr)) { bHud = false; }
		const FWbRect Bell(Rx, 8.0f, Bd, Bd);
		if (Round(TEXT("bell"), TEXT("bell"), false, Tn, Count.IsEmpty() ? nullptr : *Count))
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
		if (Round(TEXT("why"), TEXT("why"), bWhyMode, Tw, nullptr))
		{
			bWhyMode = !bWhyMode;
			if (bWhyMode) { SetTool(FString()); ShowSnack(TEXT("why"), 1, TEXT("Why? mode"), TEXT("Click a train, a station, a town or an industry."), FString(), FString(), 5.0f); }
		}
		EndSurface();
	}
}

// ------------------------------------------------------------------------------------------------ build bar, tool options

void FWbUi::SetBuildMode(const FString& Mode)
{
	if (Mode == BuildMode && ModeTools(Mode).Num() > 0) { DockOpen = Mode; return; }
	if (ModeTools(Mode).Num() == 0) { ShowSnack(TEXT("info"), 0, TEXT("Not available yet"), FString(), FString(), FString(), 2.5f); return; }
	BuildMode = Mode;
	DockOpen = Mode;      // direction J2: its cards come up over the dock
	// A tool of another mode is put away; land and remove stay in hand.
	for (const FWbVmTool& T : Model.Tools) { if (T.Id == Tool && T.Mode != TEXT("shared") && T.Mode != Mode) { SetTool(FString()); } }
}

TArray<int32> FWbUi::ModeTools(const FString& Mode) const
{
	// Only what the world can build in this game, this year: a tool that is not ready, or whose year has not come, is not
	// on the bar and takes no key (a mode with none is not offered either).
	TArray<int32> Out;
	for (int32 i = 0; i < Model.Tools.Num(); ++i)
	{
		const FWbVmTool& T = Model.Tools[i];
		if (T.Mode == Mode && (bDemo || (T.bReady && ToolFrom(T) <= Model.Clock.Year))) { Out.Add(i); }
	}
	return Out;
}

int32 FWbUi::ToolFrom(const FWbVmTool& T) const
{
	auto Av = [this](const TCHAR* What) { const int32* Y = AvailableFrom.Find(What); return Y ? *Y : 0; };
	if (T.Id == TEXT("guideway")) { return Av(TEXT("track_maglev")); }
	if (T.Id == TEXT("upgrade")) { return Av(TEXT("track_electric")); }
	// A tool whose every option has a year (the airport's sizes) comes with its first.
	if (T.Options.Num() > 0)
	{
		int32 First = MAX_int32;
		for (int32 i = 0; i < T.Options.Num(); ++i) { First = FMath::Min(First, OptionFrom(T, i)); }
		return First == MAX_int32 ? 0 : First;
	}
	return 0;
}

int32 FWbUi::OptionFrom(const FWbVmTool& T, int32 Option) const
{
	if (!T.Options.IsValidIndex(Option)) { return 0; }
	if (T.Id == TEXT("upgrade"))
	{
		const int32* Y = AvailableFrom.Find(Option == 1 ? TEXT("track_highspeed") : TEXT("track_electric"));
		return Option == 2 || !Y ? 0 : *Y;      // taking track back to plain is always possible
	}
	return T.Options[Option].YearFrom;
}

FString FWbUi::ToolKey(int32 ToolIndex) const
{
	if (!Model.Tools.IsValidIndex(ToolIndex)) { return FString(); }
	const FWbVmTool& T = Model.Tools[ToolIndex];
	if (bDemo) { return T.Key; }
	if (T.Id == TEXT("land")) { return KeyText(TEXT("tool.land")); }
	if (T.Id == TEXT("remove")) { return KeyText(TEXT("tool.remove")); }
	const int32 N = ModeTools(T.Mode).IndexOfByKey(ToolIndex);
	return N >= 0 && N < 8 ? KeyText(*FString::Printf(TEXT("tool.%d"), N + 1)) : FString();
}

void FWbUi::SetTool(const FString& Id, int32 Option)
{
	// A tool the world cannot use yet is not taken in hand: it says when it comes.
	for (const FWbVmTool& T : Model.Tools)
	{
		if (T.Id != Id) { continue; }
		if (!T.bReady) { ShowSnack(T.Icon, 0, T.Name + TEXT(": not available yet"), FString(), FString(), FString(), 2.5f); return; }
		if (T.Mode != TEXT("shared")) { BuildMode = T.Mode; }
		DockOpen = ToolCategory(T);      // direction J2: the tool's category stays open over the dock
	}
	// Night 4: an option whose year has not come is never taken (the first that has is).
	for (const FWbVmTool& T : Model.Tools)
	{
		if (T.Id != Id || T.Options.Num() == 0 || OptionShown(T, Option)) { continue; }
		for (int32 i = 0; i < T.Options.Num(); ++i) { if (OptionShown(T, i)) { Option = i; break; } }
	}
	const bool bChanged = Tool != Id || ToolOption != Option;
	Tool = Id;
	ToolOption = Option;
	ToolCount = 0; ToolCost = 0; ToolWhyNot.Reset(); ToolCurveM = 0; ToolCurveKmh = 0; ToolCurveNeedM = 0; ToolProblems.Reset(); ToolHint.Reset(); ToolNote.Reset();
	if (!Id.IsEmpty()) { bWhyMode = false; LineEdit.Reset(); }
	if (bChanged && OnTool) { OnTool(Tool, ToolOption); }
}

void FWbUi::OpenPanel(const FString& Id)
{
	if (bDemo) { Toggle(Id == TEXT("vehicles") ? TEXT("catalogue") : Id); return; }
	if (Id == TEXT("finances")) { Toggle(TEXT("books")); return; }
	if (Id == TEXT("demand")) { bDemand = !bDemand; FlowsAt = -100.0; return; }      // the running game's books; "finances" is the prototype's sample window
	if (Id != TEXT("vehicles")) { Toggle(Id); return; }
	// Buying happens in a depot of the mode in hand (night 3): the one whose window is open, else the first there is.
	for (FWbWindow& Win : Windows) { if (Win.Kind == TEXT("depot") && !Win.bClosing) { Close(Win); return; } }
	const uint8 Mode = BuildMode == TEXT("road") ? 1 : BuildMode == TEXT("water") ? 2 : BuildMode == TEXT("air") ? 3 : 0;
	for (const FWbVmDepot& Dp : Model.Depots) { if (Dp.Mode == Mode) { Open(TEXT("depot"), Dp.Id); return; } }
	static const TCHAR* const Where[4] = { TEXT("Trains are bought in a depot: build one beside the track first"), TEXT("Buses and lorries are bought in a road depot: build one beside a road first"),
		TEXT("Ships are bought at a shipyard: build one on a shore first"), TEXT("Aircraft are bought at an airport: build one first") };
	static const TCHAR* const DepotTool[4] = { TEXT("depot"), TEXT("road.depot"), TEXT("water.shipyard"), TEXT("air.airport") };
	int32 ToolIdx = INDEX_NONE;
	for (int32 i = 0; i < Model.Tools.Num(); ++i) { if (Model.Tools[i].Id == DepotTool[Mode]) { ToolIdx = i; } }
	ShowSnack(TEXT("depot"), 0, Where[Mode], FString(), FString(), ToolKey(ToolIdx), 5.0f);
}

void FWbUi::SetSpeed(int32 Speed)
{
	Model.Clock.Speed = FMath::Clamp(Speed, 0, 3);
	if (OnSpeed) { OnSpeed(Model.Clock.Speed); }
}

void FWbUi::LayoutHud()
{
	// Direction J2: the dock floats at the bottom centre; the open category's cards stand above it and the tool's readout
	// above them. The cards step aside while a plan is being dragged, so the strip and the profile come down to the dock.
	DockTop = H - 18.0f - 52.0f;
	const bool bDragging = ToolCount > 0 || ToolLine.bDragging || !LineEdit.IsEmpty();      // (and while a line is given its stops)
	CardsShow = Anim(MakeId(TEXT("cards.anim")), !DockOpen.IsEmpty() && !bDragging ? 1.0f : 0.0f, Theme.Ms(TEXT("t-open"), 140.0f));
	CardsTop = FMath::RoundToFloat(DockTop - (8.0f + 104.0f) * Theme.Ease(TEXT("ease-out"), CardsShow));
	const bool bStrip = !Tool.IsEmpty() || !LineEdit.IsEmpty();
	if (!bStrip) { StripH = 38.0f; bProfileUp = false; StripRect = FWbRect(); ProfileRect = FWbRect(); }
	StripTop = CardsTop - 8.0f - StripH;
	// Night 5: everything of the bottom stack, from the last frame's sizes: nothing in it is drawn over another part.
	StackTop = bStrip ? StripTop : CardsTop;
	if (bProfileUp) { StackTop = StripTop - 6.0f - ProfileH; }
	SnackTop = StackTop - 8.0f - 32.0f;
	const float Side = 196.0f;
	MiniRect = FWbRect(W - 16.0f - Side, H - 16.0f - Side, Side, Side);
	float L = DockRect.X, R = DockRect.R();
	if (StripRect.W > 0.0f) { L = FMath::Min(L, StripRect.X); R = FMath::Max(R, StripRect.R()); }
	if (bProfileUp && ProfileRect.W > 0.0f) { L = FMath::Min(L, ProfileRect.X); R = FMath::Max(R, ProfileRect.R()); }
	if (CardsShow > 0.01f) { L = FMath::Min(L, W * 0.5f - 420.0f); R = FMath::Max(R, W * 0.5f + 420.0f); }
	// The guide's card and a snack stand on top of the stack: a window never goes under them either (b06, night 5).
	float Top = StackTop;
	for (const FWbRect& On : { GuideRect, SnackRect })
	{
		if (On.W <= 0.0f) { continue; }
		L = FMath::Min(L, On.X); R = FMath::Max(R, On.R()); Top = FMath::Min(Top, On.Y);
	}
	BottomBand = FWbRect(L - 8.0f, Top - 8.0f, R - L + 16.0f, H - Top + 8.0f);
}

float FWbUi::WindowFloor(float X, float Wd) const
{
	float Floor = H - 12.0f;
	if (bFlatBackground || bStartScreen) { return Floor; }
	if (X < BottomBand.R() && X + Wd > BottomBand.X) { Floor = FMath::Min(Floor, BottomBand.Y); }
	if (X + Wd > MiniRect.X - 48.0f) { Floor = FMath::Min(Floor, MiniRect.Y - 8.0f); }
	return Floor;
}

FString FWbUi::ToolCategory(const FWbVmTool& T) const
{
	return T.Mode == TEXT("shared") ? FString(TEXT("land")) : T.Mode;
}

FString FWbUi::CardCost(const FWbVmTool& T) const
{
	if (T.Price <= 0) { return FString(); }
	const FString M = WbFmt::Money(T.Price);
	if (T.Unit == TEXT("tile") || T.Unit == TEXT("platform tile") || T.Unit == TEXT("quay tile")) { return M + TEXT(" / tile"); }
	if (T.Unit == TEXT("corner-metre")) { return M + TEXT(" / m"); }
	return M;
}

void FWbUi::DrawBuildBar()
{
	// Direction J2 (docs/ui/design-system.md 3.2): a slim floating dark pill at the bottom centre. The building categories
	// (the modes Rail, Road, Water, Air, and Landscape for land and remove), then the windows (vehicles, lines, finances,
	// demand), then undo. A category opens a row of build cards above the dock; the open one has a tiny gold dot.
	const bool bUndo = !bDemo;
	static const TCHAR* const Cats[5] = { TEXT("rail"), TEXT("road"), TEXT("water"), TEXT("air"), TEXT("land") };
	static const TCHAR* const CatNames[5] = { TEXT("Rail"), TEXT("Road"), TEXT("Water"), TEXT("Air"), TEXT("Landscape") };
	static const TCHAR* const CatIcons[5] = { TEXT("track"), TEXT("road"), TEXT("ship"), TEXT("aircraft"), TEXT("raise_land") };
	static const TCHAR* const CatDesc[5] = { TEXT("Track, stations, depots and signals: trains for many people and heavy loads."),
		TEXT("Roads, bus stops, lorry bays and road depots: buses and lorries go where track does not, and feed your stations."),
		TEXT("Canals, locks, docks: ships carry bulk cheaply on rivers, canals and the sea."),
		TEXT("Airports: planes for long distances on big maps."),
		TEXT("Raise and lower the land, and take up what you built.") };
	auto CatTools = [&](int32 c)
	{
		if (c < 4) { return ModeTools(Cats[c]); }
		TArray<int32> Out;
		for (int32 i = 0; i < Model.Tools.Num(); ++i) { if (!bDemo && Model.Tools[i].Mode == TEXT("shared") && Model.Tools[i].bReady) { Out.Add(i); } }
		return Out;
	};
	static const TCHAR* PanelKeys[] = { TEXT("win.trains"), TEXT("win.lines"), TEXT("win.books"), TEXT("view.demand") };
	auto PanelLabel = [](const FString& Id, const FString& Name) -> FString
	{
		if (Id == TEXT("vehicles")) { return TEXT("Vehicles"); }
		if (Id == TEXT("lines")) { return TEXT("Lines"); }
		if (Id == TEXT("finances")) { return TEXT("Finances"); }
		if (Id == TEXT("demand")) { return TEXT("Demand"); }
		return Name;
	};
	const FWbFont FLab = FWbFont::W(500, 10.5f), FLabOn = FWbFont::W(600, 10.5f);
	struct FItem { int32 Kind = 0; int32 Index = 0; FString Label, Icon; float Wd = 0.0f; };   // Kind 0 category, 1 window, 2 undo, 3 divider
	TArray<FItem> Items;
	for (int32 c = 0; c < 5; ++c)
	{
		if (CatTools(c).Num() == 0) { continue; }      // a category the world cannot build in yet is not offered
		Items.Add(FItem{ 0, c, CatNames[c], CatIcons[c] });
	}
	Items.Add(FItem{ 3 });
	for (int32 i = 0; i < Model.Panels.Num(); ++i) { Items.Add(FItem{ 1, i, PanelLabel(Model.Panels[i].Id, Model.Panels[i].Name), Model.Panels[i].Icon }); }
	if (bUndo) { Items.Add(FItem{ 3 }); Items.Add(FItem{ 2, 0, TEXT("Undo"), TEXT("undo") }); }
	float Total = 12.0f;
	for (FItem& It : Items) { It.Wd = It.Kind == 3 ? 9.0f : FMath::Max(50.0f, D.TextW(It.Label, FLabOn) + 18.0f); Total += It.Wd; }
	const float DockH = 52.0f;
	const FWbRect R(FMath::RoundToFloat((W - Total) * 0.5f), DockTop, FMath::RoundToFloat(Total), DockH);

	// ---- the cards of the open category, above the dock ----
	int32 OpenCat = INDEX_NONE;
	for (int32 c = 0; c < 5; ++c) { if (DockOpen == Cats[c]) { OpenCat = c; } }
	if (OpenCat != INDEX_NONE && CardsShow > 0.01f)
	{
		const TArray<int32> List = CatTools(OpenCat);
		const float Cw = 100.0f, Ch = 104.0f, Cg = 6.0f;
		const float RowW = List.Num() * Cw + FMath::Max(0, List.Num() - 1) * Cg;
		const float E = Theme.Ease(TEXT("ease-out"), CardsShow);
		float X = FMath::RoundToFloat((W - RowW) * 0.5f);
		const float Y = DockTop - 8.0f - Ch;
		if (E < 1.0f) { D.PushXf(FVector2f(0.0f, 10.0f * (1.0f - E)), 1.0f, FVector2f::ZeroVector, E); }
		BeginSurface(MakeId(TEXT("cards")), FWbRect(X, Y, RowW, Ch));
		for (int32 n = 0; n < List.Num(); ++n)
		{
			const FWbVmTool& T = Model.Tools[List[n]];
			const FString Key = ToolKey(List[n]);
			const FWbRect C(X, Y, Cw, Ch);
			const uint32 Id = MakeId(*(TEXT("tool.") + T.Id));
			bool bHover = false, bHeld = false;
			Mark(TEXT("tool:") + T.Id, C);
			const bool bClicked = Click(Id, C, &bHover, &bHeld);
			const bool bOn = Tool == T.Id;
			if (bHover)
			{
				FString Desc = T.Desc;
				if (T.Id == TEXT("road")) { Desc += FString::Printf(TEXT(" %s changes how it finds its way."), *KeyText(TEXT("build.shape"))); }
				Tip(C, FWbTip{ T.Name, Key, Desc, T.bReady && T.Price > 0 ? TEXT("Cost|") + WbFmt::Money(T.Price) + TEXT(" per ") + T.Unit : FString(), 1 });
			}
			const float Hv = Anim(Id, bHover ? 1.0f : 0.0f, 80.0f);
			FWbRect Cd = C;
			if (bHeld) { Cd.Y += 1.0f; }
			Pane(Cd, false, 10.0f);
			if (bOn) { D.Fill(Cd, P->Select, 10.0f); }
			else if (Hv > 0.0f) { D.Fill(Cd, P->Hover.MulA(0.5f * Hv), 10.0f); }
			const FWbRect Pic(Cd.X + 5.0f, Cd.Y + 5.0f, Cw - 10.0f, 58.0f);
			if (UTexture* Tex = CardPicture(T.Id)) { D.Image(Tex, Pic, FWbCol(1, 1, 1, 1), FBox2f(FVector2f(0, 0), FVector2f(1, 1)), FVector4f(6, 6, 6, 6), true); }
			else
			{
				D.Fill(Pic, P->Well, 6.0f);
				Ico(T.Icon, Pic.X + (Pic.W - 30.0f) * 0.5f, Pic.Y + (Pic.H - 30.0f) * 0.5f, 30.0f, bOn ? P->AccentText : FWbCol::Mix(P->Text2, P->Text, Hv));
			}
			const FString Cost = CardCost(T);
			const float NameBase = Cost.IsEmpty() ? Cd.Y + 85.0f : Cd.Y + 79.0f;
			D.PushClip(FWbRect(Cd.X + 3.0f, Cd.Y, Cw - 6.0f, Ch));
			D.Text(Cd.X + Cw * 0.5f, NameBase, T.Name, FWbFont::W(500, 11.0f), bOn ? P->AccentText : P->Text, 0.5f);
			if (!Cost.IsEmpty()) { D.Text(Cd.X + Cw * 0.5f, Cd.Y + 95.0f, Cost, FWbFont::W(400, 10.5f), P->Text2, 0.5f); }
			D.PopClip();
			if (bOn || Hv > 0.0f) { D.Stroke(Cd, P->Accent.MulA(bOn ? 1.0f : Hv), 10.0f, 1.5f, false); }
			if (bClicked) { SetTool(bOn ? FString() : T.Id); }
			X += Cw + Cg;
		}
		EndSurface();
		if (E < 1.0f) { D.PopXf(); }
	}

	// ---- the dock ----
	DockRect = R;
	BeginSurface(MakeId(TEXT("toolbar")), R);
	Pane(R, false, DockH * 0.5f);
	float X = R.X + 6.0f;
	const float Y = R.Y;
	for (const FItem& It : Items)
	{
		if (It.Kind == 3) { VLine(X + 4.0f, Y + 14.0f, DockH - 28.0f, P->Line); X += It.Wd; continue; }
		const FWbRect B(X, Y + 4.0f, It.Wd, DockH - 8.0f);
		uint32 Id = 0;
		bool bOn = false, bLit = false, bDim = false;
		FWbTip Tp;
		FString MarkName;
		if (It.Kind == 0)
		{
			const FString Cat = Cats[It.Index];
			Id = MakeId(MakeId(TEXT("mode")), uint32(It.Index));
			bOn = DockOpen == Cat;
			for (const FWbVmTool& T : Model.Tools) { bLit |= T.Id == Tool && !Tool.IsEmpty() && ToolCategory(T) == Cat; }
			const FString Key = It.Index < 4 ? KeyText(*(FString(TEXT("mode.")) + Cat)) : KeyText(TEXT("tool.land"));
			Tp = FWbTip{ CatNames[It.Index], Key, FString(CatDesc[It.Index]), FString(), 1 };
			MarkName = TEXT("mode:") + Cat;
		}
		else if (It.Kind == 1)
		{
			const FWbVmTool& Pn = Model.Panels[It.Index];
			Id = MakeId(*(TEXT("panel.") + Pn.Id));
			const FString Key = bDemo || It.Index >= 4 ? Pn.Key : KeyText(PanelKeys[It.Index]);
			Tp = FWbTip{ Pn.Name, Key, Pn.Desc, FString(), 1 };
			if (Pn.Id == TEXT("vehicles") && !bDemo)
			{
				// Buying follows the mode in hand: its depot, its vehicles.
				if (BuildMode == TEXT("road")) { Tp.Title = TEXT("Buy buses and lorries"); Tp.Desc = TEXT("Choose a bus or a lorry in a road depot and buy it for a line."); }
				else if (BuildMode == TEXT("water")) { Tp.Title = TEXT("Buy ships"); Tp.Desc = TEXT("Choose a ship at a shipyard and buy it for a line."); }
				else if (BuildMode == TEXT("air")) { Tp.Title = TEXT("Buy aircraft"); Tp.Desc = TEXT("Choose an aircraft at an airport and buy it for a line."); }
			}
			const FString WinKind = Pn.Id == TEXT("vehicles") ? FString(TEXT("depot")) : Pn.Id == TEXT("finances") ? FString(TEXT("books")) : Pn.Id;
			for (const FWbWindow& Win : Windows) { bLit |= Win.Kind == WinKind && !Win.bClosing; }
			bLit |= Pn.Id == TEXT("demand") && bDemand;
			MarkName = TEXT("panel:") + Pn.Id;
		}
		else
		{
			Id = MakeId(TEXT("tool.undo"));
			Tp = FWbTip{ TEXT("Undo"), TEXT("Ctrl+Z"), UndoNote.IsEmpty() ? FString(TEXT("Takes back the newest thing you built, with its money.")) : UndoNote, FString(), 1 };
			bDim = !bCanUndo;
			MarkName = TEXT("undo");
		}
		bool bHover = false, bHeld = false;
		Mark(MarkName, B);
		const bool bClicked = Click(Id, B, &bHover, &bHeld) && !bDim;
		if (bHover) { Tip(B, Tp); }
		const float Hv = Anim(Id, bHover && !bDim ? 1.0f : 0.0f, 80.0f);
		FWbRect Bd = B;
		if (bHeld && !bDim) { Bd.Y += 1.0f; }
		if (Hv > 0.0f || (bHeld && !bDim)) { D.Fill(Bd, (bHeld ? P->Press : P->Hover).MulA(bHeld ? 1.0f : Hv), 10.0f); }
		const FWbCol Ink = (bOn || bLit) ? P->AccentText : FWbCol::Mix(P->Text.MulA(0.88f), P->Text, Hv);
		const float A = bDim ? 0.38f : 1.0f;
		Ico(It.Icon, Bd.X + (Bd.W - 20.0f) * 0.5f, Bd.Y + 5.0f, 20.0f, Ink.MulA(A));
		D.Text(Bd.X + Bd.W * 0.5f, Bd.Y + 37.0f, It.Label, bOn || bLit ? FLabOn : FLab, Ink.MulA(A), 0.5f);
		if (bOn) { D.Fill(FWbRect(Bd.X + Bd.W * 0.5f - 2.0f, Bd.Y + 41.0f, 4.0f, 4.0f), P->Accent, 2.0f); }
		X += It.Wd;
		if (!bClicked) { continue; }
		if (It.Kind == 0)
		{
			const FString Cat = Cats[It.Index];
			if (DockOpen == Cat) { DockOpen.Reset(); }
			else if (It.Index < 4) { SetBuildMode(Cat); }
			else { DockOpen = Cat; }
		}
		else if (It.Kind == 1) { OpenPanel(Model.Panels[It.Index].Id); }
		else { FWbUiAction Ac; Ac.Type = EWbAct::Undo; Act(Ac); }
	}
	EndSurface();
	if (!bDemo) { DrawNextStep(CardsTop); }
}

void FWbUi::NextStep(FString& OutText, FString& OutKey, FString& OutDo) const
{
	// The steps of a first railway, in the order a new player meets them; quiet once a train runs a line of two stops.
	OutText.Reset(); OutKey.Reset(); OutDo.Reset();
	if (!Model.bFromSimulation) { return; }
	int32 Track = INDEX_NONE, Station = INDEX_NONE, Depot = INDEX_NONE;
	for (int32 i = 0; i < Model.Tools.Num(); ++i)
	{
		if (Model.Tools[i].Id == TEXT("track")) { Track = i; }
		if (Model.Tools[i].Id == TEXT("station")) { Station = i; }
		if (Model.Tools[i].Id == TEXT("depot")) { Depot = i; }
	}
	if (BuildMode == TEXT("road"))
	{
		// In road mode, a first bus line: stops in two towns, a road depot, a bus.
		int32 Stops = 0;
		for (const FWbVmStation& St : Model.Stations) { for (const TPair<uint8, int32>& Pt : St.Parts) { Stops += (Pt.Key == 1 || Pt.Key == 3) ? 1 : 0; } }
		bool bRoadDepot = false, bBusLine = false;
		for (const FWbVmDepot& Dp : Model.Depots) { bRoadDepot |= Dp.Mode == 1; }
		for (const FWbVmLine& L : Model.Lines) { bBusLine |= L.Mode == TEXT("road") && L.StopIds.Num() >= 2; }
		int32 StopTool = INDEX_NONE, DepotTool = INDEX_NONE;
		for (int32 i = 0; i < Model.Tools.Num(); ++i) { if (Model.Tools[i].Id == TEXT("road.stop")) { StopTool = i; } if (Model.Tools[i].Id == TEXT("road.depot")) { DepotTool = i; } }
		if (bBusLine) { return; }
		if (Stops < 2) { OutText = Stops == 0 ? TEXT("A bus stop in a town, on one of its streets.") : TEXT("A bus stop in the next town."); OutKey = ToolKey(StopTool); OutDo = TEXT("tool:road.stop"); return; }
		if (!bRoadDepot) { OutText = TEXT("A road depot beside a road: buses are bought there."); OutKey = ToolKey(DepotTool); OutDo = TEXT("tool:road.depot"); return; }
		OutText = TEXT("Buy a bus in the road depot."); OutKey = KeyText(TEXT("win.trains")); OutDo = TEXT("panel:vehicles");
		return;
	}
	bool bRuns = false;
	for (const FWbVmLine& L : Model.Lines) { bRuns |= L.StopIds.Num() >= 2 && L.Vehicles > 0; }
	if (bRuns) { return; }
	if (Model.Stations.Num() == 0)
	{
		OutText = TEXT("Lay track from one town to the next, then a station at each end."); OutKey = ToolKey(Track); OutDo = TEXT("tool:track");
	}
	else if (Model.Stations.Num() == 1)
	{
		OutText = TEXT("A station at the other end of the track, beside the houses."); OutKey = ToolKey(Station); OutDo = TEXT("tool:station");
	}
	else if (Model.Depots.Num() == 0)
	{
		OutText = TEXT("A depot beside the track: trains are bought there."); OutKey = ToolKey(Depot); OutDo = TEXT("tool:depot");
	}
	else if (Model.Vehicles.Num() == 0)
	{
		OutText = TEXT("Buy a train in the depot."); OutKey = KeyText(TEXT("win.trains")); OutDo = TEXT("panel:vehicles");
	}
	else
	{
		OutText = TEXT("Give the train its stops: open its line and pick the two stations."); OutKey = KeyText(TEXT("win.lines")); OutDo = TEXT("panel:lines");
	}
}

void FWbUi::DrawNextStep(float BarTop)
{
	// guide (night 4): the first-game guide replaces the one-line hint (WbUiGuide.cpp); NextStep stays for scripts.
	DrawGuide(BarTop);
	if (BarTop > -1.0f) { return; }
	// One calm line above the bar (and above the strip of the tool in hand): the next thing to do and its key. A click
	// does it; the cross puts it away for this game.
	FString Text, Key, Do;
	NextStep(Text, Key, Do);
	const uint32 AnimId = MakeId(TEXT("next.anim"));
	// Out of the way while a tooltip is up or a plan is in hand (the strip and the tooltip say what matters then).
	const bool bBusy = bTipVisible || ToolCount > 0 || bDemand;      // the demand map is a view of its own
	const float Show = Anim(AnimId, !Text.IsEmpty() && !bHintDismissed && LineEdit.IsEmpty() && !bBusy ? 1.0f : 0.0f, Theme.Ms(TEXT("t-open"), 140.0f));
	if (Show <= 0.01f || Text.IsEmpty()) { return; }
	const FWbFont F6 = FWbFont::W(600, 12.0f), F4 = FWbFont::W(400, 12.0f);
	const FString Lead = TEXT("Next");
	const float KeyW = Key.IsEmpty() ? 0.0f : KeyChipWidth(Key) + 8.0f;
	const float Wd = FMath::CeilToFloat(10.0f + 16.0f + 6.0f + D.TextW(Lead, F6) + 8.0f + D.TextW(Text, F4) + 8.0f + KeyW + 22.0f);
	const float Top = (Snack.bOn ? SnackTop : StackTop) - 8.0f - 30.0f;      // night 5: on top of the bottom stack
	const FWbRect R(FMath::RoundToFloat((W - Wd) * 0.5f), Top, Wd, 30.0f);
	if (Show < 1.0f) { D.PushXf(FVector2f(0.0f, 4.0f * (1.0f - Show)), 1.0f, FVector2f::ZeroVector, Show); }
	const uint32 Id = MakeId(TEXT("next"));
	BeginSurface(Id, R);
	bool bHover = false, bHeld = false;
	const FWbRect Close(R.R() - 22.0f, R.Y + 7.0f, 16.0f, 16.0f);
	const bool bOnClose = Close.Contains(In.Mouse);
	const bool bClicked = Click(Id, R, &bHover, &bHeld);
	Pane(R);
	if (bHover && !bOnClose) { D.Fill(R.Inset(1.0f), P->Hover, 6.0f); }
	Mark(TEXT("next"), R);
	float X = R.X + 10.0f;
	Ico(IconOr(TEXT("hint"), TEXT("why")), X, R.Y + 7.0f, 16.0f, P->AccentText);
	X += 22.0f;
	X += D.TextBox(X, R.Y + 5.0f, 20.0f, Lead, F6, P->AccentText) + 8.0f;
	X += D.TextBox(X, R.Y + 5.0f, 20.0f, Text, F4, P->Text) + 8.0f;
	if (!Key.IsEmpty()) { KeyChip(X, R.Y + 7.0f, Key); }
	Ico(TEXT("close"), Close.X + 2.0f, Close.Y + 2.0f, 12.0f, bOnClose ? P->Text : P->Text3);
	EndSurface();
	if (Show < 1.0f) { D.PopXf(); }
	if (bClicked)
	{
		if (bOnClose) { bHintDismissed = true; }
		else if (Do.StartsWith(TEXT("tool:"))) { SetTool(Do.Mid(5)); }
		else if (Do.StartsWith(TEXT("panel:"))) { OpenPanel(Do.Mid(6)); }
	}
}

void FWbUi::DrawToolOptions()
{
	const FWbVmTool* T = nullptr;
	for (const FWbVmTool& Tl : Model.Tools) { if (Tl.Id == Tool) { T = &Tl; } }
	const uint32 AnimId = MakeId(TEXT("toolopts.anim"));
	const float Show = Anim(AnimId, T ? 1.0f : 0.0f, Theme.Ms(TEXT("t-open"), 140.0f));
	if (!T) { return; }
	// Quality pass: the tools that lay a line have their own strip and the side profile over it (WbUiBuild.cpp).
	if (!bDemo && (T->Id == TEXT("track") || T->Id == TEXT("road"))) { DrawToolProfile(DrawLineStrip(*T, Show)); return; }
	int32 NShown = 0;
	for (int32 i = 0; i < T->Options.Num(); ++i) { NShown += OptionShown(*T, i) ? 1 : 0; }
	const float OptsW = 32.0f * NShown + 2.0f * FMath::Max(0, NShown - 1);
	// The readout, as runs of text: what is in hand; while dragging what it builds and costs, the big curve it makes
	// (radius, the speed it allows), and why it cannot be built when it cannot.
	struct FRun { FString S; FWbFont F; FWbCol C; };
	TArray<FRun> Runs;
	const FWbFont F6 = FWbFont::W(600, 12.0f), F4 = FWbFont::W(400, 12.0f);
	const FString What = T->Options.IsValidIndex(ToolOption) ? T->Options[ToolOption].Name : T->Name;
	Runs.Add({ What + TEXT("  "), F6, P->Text });
	if (ToolCount > 0)
	{
		const int64 Cost = ToolCost != 0 ? ToolCost : T->Price * ToolCount;
		Runs.Add({ FString::Printf(TEXT("%d %s%s"), ToolCount, *T->Unit, ToolCount > 1 ? TEXT("s") : TEXT("")), F6, P->Text });
		Runs.Add({ TEXT(" \u00B7 "), F4, P->Text2 });
		Runs.Add({ Cost < 0 ? WbFmt::Money(-Cost) + TEXT(" back") : WbFmt::Money(Cost), F6, P->AccentText });
		if (ToolCurveNeedM > ToolCurveM)
		{
			// Too tight: the radius the drag tried and the least allowed there, in the warning tone.
			Runs.Add({ TEXT(" \u00B7 "), F4, P->Text2 });
			Runs.Add({ ToolCurveM > 0 ? FString::Printf(TEXT("curve %s m, too tight (%s m needed)"), *WbFmt::Int(ToolCurveM), *WbFmt::Int(ToolCurveNeedM))
				: FString::Printf(TEXT("curve too tight (%s m needed)"), *WbFmt::Int(ToolCurveNeedM)), F4, P->Warn });
		}
		else if (ToolCurveM > 0) { Runs.Add({ TEXT(" \u00B7 "), F4, P->Text2 }); Runs.Add({ FString::Printf(TEXT("curve %s m, %d %s"), *WbFmt::Int(ToolCurveM), ToolCurveKmh, *Model.SpeedUnit), F4, P->Text }); }
		if (!ToolWhyNot.IsEmpty()) { Runs.Add({ TEXT("   Why not? "), F6, P->Warn }); Runs.Add({ ToolWhyNot, F4, P->Text }); }
		else if (Cost > Model.Company.Balance && Model.Company.bMoneyKnown) { Runs.Add({ TEXT("  not enough money"), F4, P->Neg }); }
		else if (!ToolNote.IsEmpty()) { Runs.Add({ TEXT(" \u00B7 "), F4, P->Text2 }); Runs.Add({ ToolNote, F4, P->Text2 }); }
	}
	else if (!ToolHint.IsEmpty() && T->Id != TEXT("upgrade") && T->Id != TEXT("guideway") && T->Price <= 0) { Runs.Add({ ToolHint, F4, P->Text2 }); }
	else if (T->Id == TEXT("upgrade") && ToolOption == 2) { Runs.Add({ TEXT("a fifth of the difference comes back"), F4, P->Text2 }); }
	else if (const int32* From = AvailableFrom.Find(T->Id == TEXT("guideway") ? TEXT("track_maglev") : T->Id == TEXT("upgrade") ? (ToolOption == 1 ? TEXT("track_highspeed") : TEXT("track_electric")) : TEXT("")); From && Model.Clock.Year < *From)
	{
		// Not yet: when it can first be built, said before the drag.
		Runs.Add({ FString::Printf(TEXT("can be built from %d"), *From), F4, P->Warn });
	}
	else if (T->Price > 0)
	{
		// The upgrade's price is the option's: wires 120 a tile, high speed 500 (wires included).
		const int64 Price = T->Id == TEXT("upgrade") && ToolOption == 1 ? 500 : T->Price;
		Runs.Add({ WbFmt::Money(Price), F6, P->Text });
		Runs.Add({ TEXT(" per ") + T->Unit, F4, P->Text2 });
		if (!ToolHint.IsEmpty()) { Runs.Add({ TEXT("   ") + ToolHint, F4, P->Text2 }); }
	}
	// A station or a depot can be turned before it is placed (the world takes the key while such a tool is in hand).
	static const TCHAR* const Turnable[] = { TEXT("station"), TEXT("depot"), TEXT("road.stop"), TEXT("road.bay"), TEXT("road.depot"), TEXT("water.quay"), TEXT("water.shipyard"), TEXT("air.airport") };
	for (const TCHAR* Tn : Turnable) { if (T->Id == Tn && ToolWhyNot.IsEmpty()) { Runs.Add({ TEXT("   ") + KeyText(TEXT("build.shape")), F6, P->Text2 }); Runs.Add({ TEXT(" turns it"), F4, P->Text3 }); } }
	if (T->Options.Num() > 1 && ToolWhyNot.IsEmpty()) { Runs.Add({ TEXT("   ") + KeyText(TEXT("build.option")), F6, P->Text2 }); Runs.Add({ TEXT(" next choice"), F4, P->Text3 }); }
	if (ToolCount > 0) { Runs.Add({ TEXT("   Esc"), F6, P->Text2 }); Runs.Add({ TEXT(" cancels"), F4, P->Text3 }); }      // night 5: the same words as the line tools
	float ReadW = 0.0f;
	for (const FRun& Ru : Runs) { ReadW += D.TextW(Ru.S, Ru.F); }
	ReadW = FMath::Clamp(ReadW, 220.0f, FMath::Min(W - 120.0f - OptsW, 1000.0f));
	const float Wd = 1.0f + 3.0f + OptsW + 4.0f + 5.0f + 4.0f + ReadW + 12.0f + 1.0f;
	const FWbRect R(FMath::RoundToFloat((W - Wd) * 0.5f), StripTop, Wd, 38.0f);
	StripH = 38.0f; StripRect = R; bProfileUp = false;
	const float E = Theme.Ease(TEXT("ease-out"), Show);
	if (E < 1.0f) { D.PushXf(FVector2f(0.0f, 6.0f * (1.0f - E)), 1.0f, FVector2f::ZeroVector, E); }
	BeginSurface(MakeId(TEXT("toolopts")), R);
	Pane(R, false, 19.0f);
	float X = R.X + 4.0f;
	for (int32 i = 0; i < T->Options.Num(); ++i)
	{
		if (!OptionShown(*T, i)) { continue; }      // night 4: an option whose year has not come is not shown
		const FWbRect B(X, R.Y + 3.0f, 32.0f, 32.0f);
		const bool bOn = i == ToolOption;
		bool bHover = false, bHeld = false;
		const uint32 Id = MakeId(MakeId(TEXT("opt")), uint32(i));
		if (Click(Id, B, &bHover, &bHeld)) { SetTool(Tool, i); }
		const FString Key = bDemo ? (Model.OptionKeys.IsValidIndex(i) ? Model.OptionKeys[i] : FString()) : FString();      // Tab steps through them (night 4)
		if (bHover) { Tip(B, FWbTip{ T->Options[i].Name, Key, T->Options[i].Desc, FString(), 1 }); }
		D.Fill(B, bOn ? P->Select : bHeld ? P->Press : bHover ? P->Hover : FWbCol(), 16.0f);
		Ico(T->Options[i].Icon, B.X + 6.0f, B.Y + 6.0f, 20.0f, bOn ? P->AccentText : bHover ? P->Text : P->Text2);
		const FWbFont F = FWbFont::Tight(9.0f);
		D.Text(B.X + 29.0f, B.Y + 29.0f, Key, F, bOn ? P->AccentText : P->Text3, 1.0f);
		X += 34.0f;
	}
	if (NShown > 0)
	{
		X += 2.0f + 2.0f;
		VLine(X, R.Y + 7.0f, 24.0f, P->Line);
		X += 1.0f + 2.0f + 4.0f;
	}
	// .readout
	float Tx = X + 6.0f;
	D.PushClip(FWbRect(X, R.Y, R.R() - X - 6.0f, R.H));
	for (const FRun& Ru : Runs) { Tx += RowText(D, Tx, R.Y + 9.0f, 20.0f, Ru.S, Ru.F, Ru.C); }
	D.PopClip();
	EndSurface();
	if (E < 1.0f) { D.PopXf(); }
}

// ------------------------------------------------------------------------------------------------ mini-map

void FWbUi::DrawMiniMap()
{
	// Direction J2: bottom right, rounded, with a slim column of small round layer buttons beside it.
	if (!bFlatBackground)
	{
		const float Bd = 28.0f, Step = 34.0f;
		struct FLayer { const TCHAR* Name; const TCHAR* Icon; bool bOn; FWbTip Tip; };
		const bool bSee = FWbTune::Get().F(TEXT("see.all"), 0.0f) >= 0.5f;
		const FLayer Layers[] = {
			{ TEXT("demand"), TEXT("demand"), bDemand, FWbTip{ TEXT("Demand"), KeyText(TEXT("view.demand")), TEXT("Who would travel where: bright where your lines carry them, faint where nobody does yet."), FString(), 2 } },
			{ TEXT("labels"), TEXT("town"), bWorldLabels, FWbTip{ TEXT("Names in the world"), KeyText(TEXT("view.labels")), TEXT("Towns, stations and trains named where they stand."), FString(), 2 } },
			{ TEXT("see"), TEXT("eye"), bSee, FWbTip{ TEXT("See-through buildings"), KeyText(TEXT("view.see")), TEXT("Every building in view cut down to its ground floor."), FString(), 2 } },
		};
		const int32 N = UE_ARRAY_COUNT(Layers);
		const float Lx = MiniRect.X - 8.0f - Bd;
		float Ly = MiniRect.B() - N * Step + (Step - Bd);
		const FWbRect Col(Lx - 2.0f, Ly - 2.0f, Bd + 4.0f, N * Step);
		BeginSurface(MakeId(TEXT("minimap.layers")), Col);
		for (int32 i = 0; i < N; ++i)
		{
			const FWbRect B(Lx, Ly, Bd, Bd);
			const uint32 Id = MakeId(MakeId(TEXT("mm.layer")), uint32(i));
			bool bHover = false, bHeld = false;
			Mark(FString(TEXT("layer:")) + Layers[i].Name, B);
			const bool bClicked = Click(Id, B, &bHover, &bHeld);
			if (bHover) { Tip(B, Layers[i].Tip); }
			const float Hv = Anim(Id, bHover ? 1.0f : 0.0f, 80.0f);
			D.Shadow(B, FWbShadowLayer{ 0.0f, 2.0f, 8.0f, FWbCol(0.0f, 0.0f, 0.0f, 0.3f) }, Bd * 0.5f);
			D.Fill(B, Layers[i].bOn ? FWbCol::Mix(P->PaneFlat, P->Accent, 0.22f).WithA(0.92f) : FWbCol::Mix(P->Pane, P->PaneOver, Hv), Bd * 0.5f);
			Ico(Layers[i].Icon, B.X + 6.0f, B.Y + 6.0f, 16.0f, Layers[i].bOn ? P->AccentText : FWbCol::Mix(P->Text.MulA(0.85f), P->Text, Hv));
			if (bClicked)
			{
				if (i == 0) { OpenPanel(TEXT("demand")); }
				else if (i == 1) { bWorldLabels = !bWorldLabels; }
				else { FWbTune::Get().Set(TEXT("see.all"), bSee ? TEXT("0") : TEXT("1")); }
			}
			Ly += Step;
		}
		EndSurface();
	}
	if (Mini.bValid && !bFlatBackground)
	{
		// The running game's mini-map: drawn from the simulation's map. North is up; the outline is what the camera sees;
		// a dot is a train. A click or a drag takes the camera there.
		const FWbRect R = MiniRect;
		const uint32 Id = MakeId(TEXT("minimap"));
		BeginSurface(Id, R);
		Pane(R, false, 12.0f);
		const FWbRect View = R.Inset(4.0f);
		// The part of the map on show: SpanM across round the middle of what the camera sees, kept inside the map.
		const FVector2f Size(FMath::Max(Mini.SizeM.X, 1.0f), FMath::Max(Mini.SizeM.Y, 1.0f));
		const float Full = FMath::Max(Size.X, Size.Y);
		const float Span = FMath::Clamp(Mini.SpanM, 1500.0f, Full);
		FVector2f Centre = Size * 0.5f;
		if (Mini.View.Num() > 0) { Centre = FVector2f::ZeroVector; for (const FVector2f& V : Mini.View) { Centre += V; } Centre /= float(Mini.View.Num()); }
		if (!(Held(Id) && Mini.bHeldOrigin))
		{
			Mini.Origin = FVector2f(FMath::Clamp(Centre.X - Span * 0.5f, 0.0f, FMath::Max(0.0f, Size.X - Span)), FMath::Clamp(Centre.Y - Span * 0.5f, 0.0f, FMath::Max(0.0f, Size.Y - Span)));
		}
		const FVector2f O = Mini.Origin;
		const float SpX = FMath::Min(Span, Size.X), SpY = FMath::Min(Span, Size.Y);
		const FBox2f UV(FVector2f(O.X / Size.X, 1.0f - (O.Y + SpY) / Size.Y), FVector2f((O.X + SpX) / Size.X, 1.0f - O.Y / Size.Y));
		if (UTexture* Tex = Mini.Texture.Get()) { D.Image(Tex, View, FWbCol(1, 1, 1, 1), UV, FVector4f(9, 9, 9, 9), true); }
		auto ToView = [&](const FVector2f& M) { return FVector2f(View.X + View.W * (M.X - O.X) / SpX, View.Y + View.H * (1.0f - (M.Y - O.Y) / SpY)); };
		D.PushClip(View);
		for (const FMiniMap::FDot& Dot : Mini.Dots)
		{
			const FVector2f At = ToView(Dot.P);
			D.Fill(FWbRect(At.X - 4.0f, At.Y - 4.0f, 8.0f, 8.0f), Dot.bSelected ? P->Accent : FWbCol(0, 0, 0, 0.7f), 4.0f);
			D.Fill(FWbRect(At.X - 2.5f, At.Y - 2.5f, 5.0f, 5.0f), Theme.Line(Dot.Colour), 2.5f);
		}
		if (Mini.View.Num() >= 3)
		{
			// What the camera sees: its outline, and a ring at its middle that never shrinks to nothing on a big map.
			TArray<FVector2f> Pts;
			for (const FVector2f& M : Mini.View) { Pts.Add(ToView(M)); }
			const FVector2f First = Pts[0];
			Pts.Add(First);
			D.Lines(Pts, FWbCol(0, 0, 0, 0.6f), 3.5f);
			D.Lines(Pts, FWbCol(1, 1, 1, 0.95f), 1.6f);
			const FVector2f C = ToView(Centre);
			D.Fill(FWbRect(C.X - 6.0f, C.Y - 6.0f, 12.0f, 12.0f), FWbCol(0, 0, 0, 0.55f), 6.0f);
			D.Fill(FWbRect(C.X - 4.5f, C.Y - 4.5f, 9.0f, 9.0f), P->Accent, 4.5f);
			D.Fill(FWbRect(C.X - 2.0f, C.Y - 2.0f, 4.0f, 4.0f), FWbCol(1, 1, 1, 1), 2.0f);
		}
		D.PopClip();
		// The span, small at the foot: "8 km" (the wheel changes it).
		{
			const FString Km = Span >= Full - 1.0f ? FString(TEXT("whole map")) : FString::Printf(TEXT("%d km"), FMath::RoundToInt32(Span / 1000.0f));
			const FWbFont Fk = FWbFont::W(600, 10.0f);
			const float Kw = D.TextW(Km, Fk) + 12.0f;
			const FWbRect Kr(View.R() - 6.0f - Kw, View.B() - 6.0f - 16.0f, Kw, 16.0f);
			D.Fill(Kr, FWbCol(0, 0, 0, 0.55f), 8.0f);
			D.TextBox(Kr.X, Kr.Y, 16.0f, Km, Fk, FWbCol(1, 1, 1, 0.9f), Kr.W, 0.5f);
		}
		bool bHover = false, bHeld = false;
		Mark(TEXT("minimap"), View);
		Click(Id, View, &bHover, &bHeld);
		if (bHover && In.Wheel != 0.0f)
		{
			Mini.SpanM = FMath::Clamp(Span * (In.Wheel > 0.0f ? 1.0f / 1.6f : 1.6f), 1500.0f, Full);
			In.Wheel = 0.0f;
		}
		if (bHover) { Tip(View, FWbTip{ TEXT("Map"), FString(), TEXT("Click or drag to go there. The wheel shows more or less of the map.") }); }
		if (Held(Id) && In.Down[0] && OnGoTo)
		{
			Mini.bHeldOrigin = true;
			const FVector2f M(O.X + (In.Mouse.X - View.X) / View.W * SpX, O.Y + (1.0f - (In.Mouse.Y - View.Y) / View.H) * SpY);
			OnGoTo(FVector2f(FMath::Clamp(M.X, 0.0f, Size.X), FMath::Clamp(M.Y, 0.0f, Size.Y)));
		}
		else { Mini.bHeldOrigin = false; }
		EndSurface();
		return;
	}
	const FWbRect R(W - 16.0f - 236.0f, H - 16.0f - 228.0f, 236.0f, 228.0f);
	BeginSurface(MakeId(TEXT("minimap")), R);
	Pane(R, false, 12.0f);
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
	// STAND-IN: the prototype's code-drawn map picture; the game will draw this from the simulation's map.
	static const TCHAR* Keys[] = { TEXT("map"), TEXT("lines"), TEXT("cargo"), TEXT("owner") };
	const FString Name = FString::Printf(TEXT("minimap_%s_%s"), Keys[FMath::Clamp(MapMode, 0, 3)], *Theme.GetThemeName());
	const FWbRect View(R.X + 4.0f, R.Y + 28.0f, R.W - 8.0f, R.H - 32.0f);
	if (UTexture2D* Tex = Images.Get(Name)) { D.Image(Tex, View, FWbCol(1, 1, 1, 1), FBox2f(FVector2f(0, 0), FVector2f(1, 1)), FVector4f(0, 0, 9, 9)); }
	// The camera's footprint.
	const FWbRect Foot(View.X + View.W * 0.22f - 3.0f, View.Y + View.H * 0.28f + 2.0f, View.W * 0.34f + 6.0f, View.H * 0.26f - 2.0f);
	D.Stroke(Foot.Inset(-1.0f), FWbCol(0, 0, 0, 0.65f), 2.0f, 1.0f, false);
	D.Stroke(Foot, FWbCol(1, 1, 1, 1), 1.0f, 1.5f, false);
	EndSurface();
}

// ------------------------------------------------------------------------------------------------ notifications, snack

void FWbUi::ShowNews()
{
	FToast T;
	T.At = Now;
	Toasts.Insert(T, 0);
	WbAudio::Ui(EWbSound::News);   // sound
}

void FWbUi::DrawToasts()
{
	// Direction J2: a notification is one small line under the top strip on the right: an icon and the headline. A click
	// puts it away (in the showcase it opens the Gazette); it leaves by itself after its time.
	float Y = TopH + 6.0f;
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
		const FWbVmNews& News = bDemo ? Model.News : Model.RealNews;
		const FWbFont F = FWbFont::W(400, 12.0f), Fk = FWbFont::W(600, 12.0f);
		const FString Kicker = News.Kicker.IsEmpty() ? FString() : News.Kicker + TEXT("  ");
		const float Tw = FMath::Min(D.TextW(Kicker, Fk) + D.TextW(News.Headline, F), W * 0.4f);
		const float Wd = FMath::RoundToFloat(10.0f + 22.0f + 8.0f + Tw + 14.0f);
		const FWbRect R(W - 14.0f - Wd, Y, Wd, 30.0f);
		const uint32 Id = MakeId(MakeId(TEXT("toast")), uint32(i));
		D.PushXf(FVector2f(OffX, 0.0f), 1.0f, FVector2f::ZeroVector, Alpha);
		BeginSurface(Id, R);
		bool bHover = false;
		const bool bClicked = Click(Id, R, &bHover);
		Pane(R, false, 15.0f);
		if (bHover) { D.Fill(R, P->Hover.MulA(0.6f), 15.0f); if (bDemo) { Tip(R, FWbTip{ TEXT("Open the Gazette"), TEXT("G"), FString(), FString(), 4 }); } }
		Mark(TEXT("toast"), R);
		D.Fill(FWbRect(R.X + 5.0f, R.Y + 4.0f, 22.0f, 22.0f), P->Hover, 11.0f);
		Ico(News.Picture.IsEmpty() ? TEXT("news") : TEXT("news"), R.X + 9.0f, R.Y + 8.0f, 14.0f, P->Text);
		D.PushClip(FWbRect(R.X + 32.0f, R.Y, Wd - 40.0f, R.H));
		float Tx = R.X + 36.0f;
		if (!Kicker.IsEmpty()) { Tx += D.Text(Tx, R.Y + 19.5f, Kicker, Fk, P->AccentText); }
		D.Text(Tx, R.Y + 19.5f, News.Headline, F, P->Text);
		D.PopClip();
		if (!bCapture && T.LeaveAt < 0.0) { D.Fill(FWbRect(R.X + 15.0f, R.B() - 2.0f, (R.W - 30.0f) * FMath::Clamp(1.0f - float(Age / T.Seconds), 0.0f, 1.0f), 1.0f), P->Accent.MulA(0.7f)); }
		if (bClicked || (bHover && In.Pressed[1])) { T.LeaveAt = Now; }
		EndSurface();
		D.PopXf();
		Y += 30.0f + 6.0f;
	}
}

void FWbUi::SnackDo(const FString& Do)
{
	if (Do.StartsWith(TEXT("depot:"))) { SetTool(FString()); Open(TEXT("depot"), Do.Mid(6)); }
	else if (Do.StartsWith(TEXT("tool:"))) { SetTool(Do.Mid(5)); }
}

void FWbUi::ShowSnack(const FString& Icon, int32 IconKind, const FString& Text, const FString& Detail, const FString& Action, const FString& ActionKey, float Seconds, const FString& Do)
{
	Snack.Do = Do;      // night 4: what the action button does ("depot:<id>" opens it, "tool:<id>" takes the tool)
	Snack.bOn = true; Snack.At = Now; Snack.LeaveAt = -1.0; Snack.Seconds = Seconds;
	WbAudio::Ui(IconKind == 2 ? EWbSound::Confirm : (IconKind == 0 ? EWbSound::Warn : EWbSound::Tick));   // sound
	Snack.Icon = Icon; Snack.IconKind = IconKind; Snack.Text = Text; Snack.Detail = Detail; Snack.Action = Action; Snack.ActionKey = ActionKey;
}

void FWbUi::DrawSnack()
{
	SnackRect = FWbRect();
	if (!Snack.bOn) { return; }
	const double Age = Now - Snack.At;
	if (!bCapture && Snack.LeaveAt < 0.0 && Age > Snack.Seconds) { Snack.LeaveAt = Now; }
	if (Snack.LeaveAt >= 0.0 && Now - Snack.LeaveAt > 0.14) { Snack.bOn = false; return; }
	const FWbFont Fs = FWbFont::W(600, 12.0f), Fd = FWbFont::W(400, 12.0f);
	const float BtnW = Snack.Action.IsEmpty() ? 4.0f : BtnWidth(Snack.Action, nullptr, Snack.ActionKey.IsEmpty() ? nullptr : *Snack.ActionKey, 0);
	const float Wd = 1.0f + 10.0f + 16.0f + 10.0f + D.TextW(Snack.Text, Fs) + (Snack.Detail.IsEmpty() ? 0.0f : 10.0f + D.TextW(Snack.Detail, Fd)) + 10.0f + BtnW + 4.0f + 1.0f;
	const FWbRect R(FMath::RoundToFloat((W - Wd) * 0.5f), SnackTop, Wd, 32.0f);
	SnackRect = R;
	float Alpha = 1.0f, OffY = 0.0f;
	if (!bCapture)
	{
		const float E = Theme.Ease(TEXT("ease-out"), float(Age / 0.18));
		Alpha = E; OffY = 8.0f * (1.0f - E);
		if (Snack.LeaveAt >= 0.0) { const float L = Theme.Ease(TEXT("ease-in"), float((Now - Snack.LeaveAt) / 0.14)); Alpha *= 1.0f - L; OffY += 6.0f * L; }
	}
	D.PushXf(FVector2f(0.0f, OffY), 1.0f, FVector2f::ZeroVector, Alpha);
	BeginSurface(MakeId(TEXT("snack")), R);
	Pane(R, false, 16.0f);
	Ico(Snack.Icon, R.X + 11.0f, R.Y + 8.0f, 16.0f, Snack.IconKind == 2 ? P->Pos : Snack.IconKind == 1 ? P->AccentText : P->Text);
	float Tx = R.X + 37.0f;
	Tx += RowText(D, Tx, R.Y + 1.0f, 30.0f, Snack.Text, Fs, P->Text) + 10.0f;
	if (!Snack.Detail.IsEmpty()) { Tx += RowText(D, Tx, R.Y + 1.0f, 30.0f, Snack.Detail, Fd, P->Text2) + 10.0f; }
	if (!Snack.Action.IsEmpty())
	{
		if (Btn(MakeId(TEXT("snack.action")), FWbRect(Tx, R.Y + 5.0f, BtnW, 22.0f), Snack.Action, nullptr, Snack.Do.IsEmpty() ? EWbBtn::Default : EWbBtn::Primary, nullptr, Snack.ActionKey.IsEmpty() ? nullptr : *Snack.ActionKey, 0)) { Snack.LeaveAt = Now; if (!Snack.Do.IsEmpty()) { SnackDo(Snack.Do); } }
	}
	if (!bCapture && Snack.LeaveAt < 0.0) { D.Fill(FWbRect(R.X + 16.0f, R.B() - 2.0f, (R.W - 32.0f) * FMath::Clamp(1.0f - float(Age / Snack.Seconds), 0.0f, 1.0f), 1.0f), P->Accent.MulA(0.8f)); }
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
	if (Side == 1 && !Tool.IsEmpty() && A.Y >= CardsTop - 1.0f) { Y = StripTop - Ht - 6.0f; }   // above the options strip, not on it
	if (Side == 2) { X = A.X - Wd - 8.0f; Y = A.Y + A.H * 0.5f - Ht * 0.5f; }
	if (Side == 3) { X = A.R() + 8.0f; Y = A.Y + A.H * 0.5f - Ht * 0.5f; }
	X = FMath::RoundToFloat(FMath::Clamp(X, 6.0f, W - Wd - 6.0f));
	Y = FMath::RoundToFloat(FMath::Clamp(Y, 6.0f, H - Ht - 6.0f));
	float Alpha = 1.0f;
	if (!bCapture) { Alpha = Theme.Ease(TEXT("ease-out"), float((Now - TipShownAt) / 0.11)); }
	D.PushXf(FVector2f(0.0f, 3.0f * (1.0f - Alpha)), 1.0f, FVector2f::ZeroVector, Alpha);
	const FWbRect R(X, Y, Wd, Ht);
	Pane(R, true, 8.0f);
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
		Mark(Parts.IsValidIndex(1) ? Parts[1] : It, Row);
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
	Y = FMath::RoundToFloat(FMath::Clamp(Y, TopH + 6.0f, H - Ht - 8.0f));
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
		D.Fill(Bd, bPrimary ? (bHover ? P->AccentHi : P->Accent) : bHeld ? P->Press : bHover ? P->Hover : P->Raise, 6.0f);
		const FWbCol Ink = bPrimary ? P->TextOnAccent : P->Text;
		Ico(Fix.Icon, Bd.X + 11.0f, Bd.Y + 6.0f, 16.0f, bPrimary ? P->TextOnAccent : P->Text2);
		D.Text(Bd.X + 33.0f, FWbDraw::Baseline(Bd.Y + 8.0f, 12.0f, 12.0f), Fix.Label, FWbFont::W(bPrimary ? 600 : 500, 12.0f), Ink);
		float Rx = Bd.R() - 11.0f;
		if (i == 0) { const float Kw = KeyChipWidth(TEXT("Enter")); KeyChip(Rx - Kw + 4.0f, Bd.Y + 6.5f, TEXT("Enter")); Rx -= Kw - 4.0f + 6.0f; }
		if (!Fix.Cost.IsEmpty()) { D.Text(Rx, FWbDraw::Baseline(Bd.Y + 8.0f, 12.0f, 12.0f), Fix.Cost, FWbFont::W(500, 12.0f), bPrimary ? P->TextOnAccent.MulA(0.75f) : P->Text2, 1.0f); }
		if (bClicked)
		{
			Why.bOn = false;
			if (Fix.Act != 0) { FWbUiAction A; A.Type = EWbAct(Fix.Act); A.A = Fix.ActOn; Act(A); }
			else if (!Fix.OpenKind.IsEmpty()) { Open(Fix.OpenKind, Fix.OpenKey); }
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
	// A drag in hand goes first (docs/ui/building.md 3.3): Esc drops it, a second Esc puts the tool away.
	if (!Tool.IsEmpty() && ToolLine.bDragging && OnBuildKey) { OnBuildKey(TEXT("cancel")); ToolLine.bDragging = false; return true; }
	if (!Tool.IsEmpty()) { SetTool(FString()); return true; }
	if (!DockOpen.IsEmpty()) { DockOpen.Reset(); return true; }      // direction J2: then the cards over the dock
	if (bWhyMode) { bWhyMode = false; return true; }
	if (!bHud) { bHud = true; return true; }
	if (CloseTop()) { return true; }
	// Nothing left to put away: the pause menu (the running game only; the showcase has none).
	if (!bDemo && !bStartScreen) { PushScreen(EWbScreen::Pause); return true; }
	return false;
}

bool FWbUi::OnKey(const FKey& Key, bool bCtrl, bool bShift, bool bAlt)
{
	In.Keys.Add(Key);
	if (bTipForced) { bTipForced = false; bTipVisible = false; }
	if (bTextFocus && TextId != 0)
	{
		// Typing a name: every key is the field's until Enter or Escape; no hotkey fires and the camera gets none.
		// A field just clicked holds its whole text as chosen: the first key typed replaces it, Backspace clears it.
		const bool bFresh = bTextFresh;
		bTextFresh = false;
		if (Key == EKeys::Enter) { bTextCommit = true; }
		else if (Key == EKeys::Escape) { TextId = 0; bTextFocus = false; }
		else if (Key == EKeys::BackSpace) { if (bFresh) { TextBuf.Reset(); } else if (TextBuf.Len() > 0) { TextBuf.LeftChopInline(1); } }
		else if (!bCtrl && !bAlt)
		{
			FString N = Key.GetFName().ToString();
			const bool bPad = N.RemoveFromStart(TEXT("NumPad"));
			static const TCHAR* DigitNames[10] = { TEXT("Zero"), TEXT("One"), TEXT("Two"), TEXT("Three"), TEXT("Four"), TEXT("Five"), TEXT("Six"), TEXT("Seven"), TEXT("Eight"), TEXT("Nine") };
			TCHAR C = 0;
			if (!bPad && N.Len() == 1 && FChar::IsAlpha(N[0])) { C = bShift ? FChar::ToUpper(N[0]) : FChar::ToLower(N[0]); }
			else if (Key == EKeys::SpaceBar) { C = TEXT(' '); }
			else if (Key == EKeys::Hyphen) { C = TEXT('-'); }
			else if (Key == EKeys::Apostrophe) { C = TEXT('\''); }
			else if (Key == EKeys::Period) { C = TEXT('.'); }
			else if (Key == EKeys::Comma) { C = TEXT(','); }
			else if (!bPad && bShift && Key == EKeys::Seven) { C = TEXT('&'); }
			else if (bPad || !bShift) { for (int32 i = 0; i < 10; ++i) { if (N == DigitNames[i]) { C = TCHAR('0' + i); } } }
			if (C != 0 && bTextDigits && !FChar::IsDigit(C)) { C = 0; }
			if (C != 0)
			{
				if (bFresh) { TextBuf.Reset(); }
				if (TextBuf.Len() < TextMax && (C != TEXT(' ') || TextBuf.Len() > 0)) { TextBuf.AppendChar(C); }
			}
		}
		return true;
	}
	if (MenuUp()) { return ScreenKey(Key, bCtrl, bShift); }
if (Key == EKeys::Escape && DemandCard.IsSet()) { DemandCard.Reset(); return true; }      // the demand card first
if (Key == EKeys::Escape) { return Back(); }
	if (Key == EKeys::Enter && !LineEdit.IsEmpty()) { EndLineEdit(); return true; }
	if (bCtrl)
	{
		if (Key == EKeys::Z && !bDemo) { FWbUiAction A; A.Type = EWbAct::Undo; Act(A); return true; }
		if (Key == EKeys::Z || Key == EKeys::Y) { ShowSnack(TEXT("undo"), 0, bDemo ? TEXT("Nothing to undo") : TEXT("There is no redo: build it again"), FString(), FString(), FString(), 2.5f); return true; }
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
	// Every hotkey is the player's to change (Settings, Controls): what each does is looked up, not written here.
	// Saving: at once, without asking; loading the quick save (or the newest) at once.
	if (KeyIs(Key, TEXT("game.quicksave")) && !bDemo)
	{
		FWbUiAction A;
		A.Type = EWbAct::Save; A.A = TEXT("quick"); A.Text = TEXT("Quick save");
		if (Act(A)) { SavedAt = Now; ShowSnack(TEXT("save"), 2, TEXT("Game saved"), TEXT("Quick save"), FString(), FString(), 2.5f); }
		return true;
	}
	if (KeyIs(Key, TEXT("game.quickload")) && !bDemo)
	{
		FWbUiAction A;
		A.Type = EWbAct::QuickLoad;
		Act(A);
		return true;
	}
	// The build bar's modes, then the tools of the mode in bar order, and land and remove in every mode.
	static const TCHAR* const Modes[] = { TEXT("rail"), TEXT("road"), TEXT("water"), TEXT("air") };
	for (const TCHAR* Mo : Modes)
	{
		if (!KeyIs(Key, *(FString(TEXT("mode.")) + Mo))) { continue; }
		if (DockOpen == Mo && Tool.IsEmpty()) { DockOpen.Reset(); } else { SetBuildMode(Mo); }      // a second press puts its cards away
		return true;
	}
	{
		const TArray<int32> Mine = ModeTools(BuildMode);
		for (int32 n = 0; n < Mine.Num() && n < 8; ++n)
		{
			if (KeyIs(Key, *FString::Printf(TEXT("tool.%d"), n + 1))) { const FString& Id = Model.Tools[Mine[n]].Id; SetTool(Tool == Id ? FString() : Id); return true; }
		}
		if (KeyIs(Key, TEXT("tool.land"))) { SetTool(Tool == TEXT("land") ? FString() : FString(TEXT("land"))); return true; }
		if (KeyIs(Key, TEXT("tool.remove"))) { SetTool(Tool == TEXT("remove") ? FString() : FString(TEXT("remove"))); return true; }
	}
	// The line tools' own keys (W shape, E height, G gradient, PgUp / PgDn the end, F the fix: WbUiBuild.cpp).
	if (BuildKey(Key, bShift)) { return true; }
	// Night 4: a tool's options are no longer on Q W E R T (the camera's keys): Tab steps through them (BuildKey).
	if (KeyIs(Key, TEXT("win.trains"))) { OpenPanel(TEXT("vehicles")); return true; }
	if (KeyIs(Key, TEXT("view.demand")) && !bDemo) { OpenPanel(TEXT("demand")); return true; }
	if (KeyIs(Key, TEXT("win.lines"))) { Toggle(TEXT("lines")); return true; }
	// F and R tilt the camera (game/README.md): finances is B, "the books".
	if (KeyIs(Key, TEXT("win.books"))) { OpenPanel(TEXT("finances")); return true; }
	if (Key == EKeys::G && bDemo) { ShowNews(); return true; }     // the Gazette is sample news: only in the showcase
	if (KeyIs(Key, TEXT("view.labels")))
	{
		bWorldLabels = !bWorldLabels;
		ShowSnack(TEXT("town"), 0, bWorldLabels ? TEXT("World labels on") : TEXT("World labels off"), FString(), FString(), KeyText(TEXT("view.labels")), 2.0f);
		return true;
	}
	if (KeyIs(Key, TEXT("view.see")))
	{
		// see: every building in view down to its ground floor, or back (WbCutaway.cpp)
		const bool bOn = FWbTune::Get().F(TEXT("see.all"), 0.0f) < 0.5f;
		FWbTune::Get().Set(TEXT("see.all"), bOn ? TEXT("1") : TEXT("0"));
		ShowSnack(TEXT("eye"), 0, bOn ? TEXT("See-through buildings on") : TEXT("See-through buildings off"), FString(), FString(), KeyText(TEXT("view.see")), 2.0f);
		return true;
	}
	if (KeyIs(Key, TEXT("view.follow")))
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
	if (KeyIs(Key, TEXT("game.pause"))) { SetSpeed(Model.Clock.Speed == 0 ? 1 : 0); return true; }
	if (KeyIs(Key, TEXT("game.faster")) || Key == EKeys::Add) { SetSpeed(Model.Clock.Speed + 1); return true; }
	if (KeyIs(Key, TEXT("game.slower")) || Key == EKeys::Subtract) { SetSpeed(Model.Clock.Speed - 1); return true; }
	if (KeyIs(Key, TEXT("view.why"))) { bWhyMode = !bWhyMode; if (bWhyMode) { SetTool(FString()); } return true; }
	if (KeyIs(Key, TEXT("view.postcard"))) { bHud = !bHud; return true; }
	// The interface's own settings, also in Settings, Interface: kept like every other setting.
	if (KeyIs(Key, TEXT("ui.theme"))) { Set.bLight = !Set.bLight; SettingsChanged(2); return true; }
	if (KeyIs(Key, TEXT("ui.smaller"))) { Set.ScalePct = FMath::Clamp(Set.ScalePct - 5, 75, 150); SettingsChanged(2); return true; }
	if (KeyIs(Key, TEXT("ui.larger"))) { Set.ScalePct = FMath::Clamp(Set.ScalePct + 5, 75, 150); SettingsChanged(2); return true; }
	if (KeyIs(Key, TEXT("ui.blur"))) { Set.bBlur = !Set.bBlur; SettingsChanged(2); return true; }
	if (Key == EKeys::Enter && Why.bOn && Why.Data.Fixes.Num() > 0)
	{
		const FWbVmFix Fix = Why.Data.Fixes[0];
		Why.bOn = false;
		if (Fix.Act != 0) { FWbUiAction A; A.Type = EWbAct(Fix.Act); A.A = Fix.ActOn; Act(A); }
		else if (!Fix.OpenKind.IsEmpty()) { Open(Fix.OpenKind, Fix.OpenKey); }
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
