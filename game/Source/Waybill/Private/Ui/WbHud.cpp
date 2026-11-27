#include "Ui/WbHud.h"
#include "Ui/WbPanels.h"     // ui-age: FWbPanels::SaveScreen
#include "WbWarmup.h"     // first-view
#include "Ui/WbUiLang.h"
#include "WbCamera.h"
#include "WbChain.h"
#include "WbCommon.h"
#include "WbGame.h"
#include "WbLand.h"
#include "WbSettings.h"
#include "WbSignals.h"
#include "WbTools.h"
#include "WbTune.h"
#include "WbAudio.h"
#include "HAL/IConsoleManager.h"

namespace
{
	FWbFont F(int32 Weight, float Size) { return FWbFont::W(Weight, Size); }
}

// ui-alive: wb.LiveTest N: a live window on a thing, drawn in a card at the bottom right (a check and a measure of the
// live window before the cards use it). 1: the open train (or train 1), 2: works 1, 3: camp 1, 4: station 1, 5: town 1.
// tr-footage (the trailer, dev tooling): a capture has no system pointer, so a script can draw the game's own pointer
// pictures (images.bin: cursor_arrow, cursor_build) where the pointer is, at this size in device pixels; 0 (the default):
// not drawn. The picture follows the system pointer's rule (OnCursorQuery in WbGame.cpp): the cross while a tool is in
// hand on the map, else the arrow.
static TAutoConsoleVariable<int32> CVarWbCapturePointer(TEXT("wb.CapturePointer"), 0, TEXT("tr-footage: draw the pointer in captures at this size in device px (0: off)."));
static TAutoConsoleVariable<int32> CVarWbLiveTest(TEXT("wb.LiveTest"), 0, TEXT("ui-alive: 1..5 draws a live window (train, works, camp, station, town) in a test card."));

bool FWbHud::Init(FString& OutError)
{
	if (!Theme.Load(OutError)) { return false; }
	Theme.SetTheme(TEXT("light"));
	GWbTicket = FWbTune::Get().F(TEXT("ui.ticket"), 1.0f) > 0.5f;     // n5-ticket: the ticket office look and its type (0: step 2a's)
	WbApplyLook(Theme, D.L);     // 2a: the look of the light mock-up (tokens.json "look")
	Fonts.Init();
	if (!Icons.Load(Theme, OutError)) { return false; }
	if (!Images.Load(Theme, OutError)) { return false; }
	Glyphs.Init();
	WbLiveViewBind(Game);     // ui-alive: the live windows (Ui/WbLiveView.cpp)
	return true;
}

float FWbHud::AutoScale(float ViewH) const
{
	// One reference pixel is 1.25 device pixels at 1440 lines, in proportion to the height, in steps of 5 %.
	return FMath::Clamp(FMath::RoundToFloat(ViewH / 1152.0f / 0.05f) * 0.05f, 0.85f, 2.5f);
}

bool FWbHud::WantsPointer(const FVector2f& DevicePx) const
{
	if (bHidden) { return false; }
	const FVector2f R = DevicePx / FMath::Max(Scale, 0.01f);
	if (Game->GetScreen() != EWbScreen::None) { return true; }     // a screen over the world takes every press
	for (const FWbRect& P : PrevPanes) { if (P.Contains(R)) { return true; } }
	return false;
}

bool FWbHud::Mouse(int32 Kind, int32 Btn, const FVector2f& DevicePx)
{
	MouseRef = DevicePx / FMath::Max(Scale, 0.01f);
	if (bHidden || Btn != 0) { return WantsPointer(DevicePx); }
	FName Under;
	for (const FCtl& C : PrevCtls) { if (C.R.Contains(MouseRef) && !C.bInert) { Under = C.Id; } }     // inert: hover only (a deed row stays the goal card's click)
	if (Kind == 1)
	{
		if (!WantsPointer(DevicePx)) { return false; }
		Pressed = Under;
		return true;
	}
	if (Kind == 2)
	{
		const bool bMine = !Pressed.IsNone() || WantsPointer(DevicePx);
		if (!Pressed.IsNone() && Pressed == Under)
		{
			const FName Id = Pressed;
			Pressed = NAME_None;
			bool bLocked = false;
			for (const FCtl& C : PrevCtls) { if (C.Id == Id && C.R.Contains(MouseRef) && !C.bInert) { bLocked = C.bLocked; } }
			// 2a: a locked thing opens the research screen, where the node that opens it is
			if (bLocked)
			{
				// ui-alive: its padlock shakes once, with its sound
				for (const FCtl& C : PrevCtls) { if (C.Id == Id && C.R.Contains(MouseRef) && !C.bInert) { D.M.Fire(FWbDraw::ShakeKey(FWbDraw::ControlKey(C.Id, C.R))); } }
				UiSound(WbUiSnd::Locked);
				if (!Game->Chain().IsResearchOpen()) { Game->Action(TEXT("research_open")); }
			}
			else
			{
				// ui-alive: the control dips once, however short the click
				for (const FCtl& C : PrevCtls) { if (C.Id == Id && C.R.Contains(MouseRef) && !C.bInert) { D.M.Kick(FWbDraw::ClickKey(FWbDraw::ControlKey(C.Id, C.R)), 100.0f); } }
				Game->Action(Id);
			}
			return true;
		}
		Pressed = NAME_None;
		return bMine;
	}
	return false;
}

bool FWbHud::ControlAt(FName Id, FVector2f& Out) const
{
	// 2a: "news_top" is the newest icon of the tray, whatever its id (scripts do not know the news ids)
	const bool bNewsTop = Id == FName(TEXT("news_top"));
	// n5-first: "chip_first" is the first chip over the world (a camp's on a new map)
	if (Id == FName(TEXT("chip_first"))) { for (const FCtl& C : PrevCtls) { if (C.Id.ToString().StartsWith(TEXT("open_works_"))) { Out = FVector2f(C.R.X + C.R.W * 0.5f, C.R.Y + C.R.H * 0.5f) * Scale; return true; } } return false; }
	// step 3 round 2: "glowing" is what the guide makes glow, as a newcomer picks it: the last of the bar button, its tray
	// tile and the panel buttons that is on the screen (the tile once the tray is open, the + until the tray is open)
	if (Id == FName(TEXT("glowing")))
	{
		const FWbGuide& Gd = Game->Chain().GuideFull();     // s3c: in scripts "glowing" is what the guide knows is next (nothing glows on screen)
		TArray<FName> Order;
		if (!Gd.Button.IsNone()) { Order.Add(Gd.Button); }
		if (!Gd.Tile.IsNone()) { Order.Add(Gd.Tile); }
		Order.Append(Gd.Glow);
		bool bFound = false;
		for (const FName& G : Order) { for (const FCtl& C : PrevCtls) { if (C.Id == G) { Out = FVector2f(C.R.X + C.R.W * 0.5f, C.R.Y + C.R.H * 0.5f) * Scale; bFound = true; } } }
		return bFound;
	}
	// n5-first: "news_stuck" is the tray's icon of a train that cannot do its job
	if (Id == FName(TEXT("news_stuck")))
	{
		for (const FWbNews& N : Game->Chain().News())
		{
			if (N.Kind != EWbNewsKind::TrainStuck) { continue; }
			const FName Nid(*FString::Printf(TEXT("news_go_%u"), N.Id));
			for (const FCtl& C : PrevCtls) { if (C.Id == Nid) { Out = FVector2f(C.R.X + C.R.W * 0.5f, C.R.Y + C.R.H * 0.5f) * Scale; return true; } }
		}
		return false;
	}
	for (const FCtl& C : PrevCtls)
	{
		if (C.Id == Id || (bNewsTop && C.Id.ToString().StartsWith(TEXT("news_go_")))) { Out = FVector2f(C.R.X + C.R.W * 0.5f, C.R.Y + C.R.H * 0.5f) * Scale; return true; }
	}
	return false;
}

void FWbHud::Tooltip()
{
	// A name and a key, nothing longer (2a: "a tooltip is a name and a key"). A locked thing shows the node's picture
	// that opens it, with the padlock.
	if (!bHoverTip || Now - HoverSince < 0.25) { return; }
	const FWbLook& L = D.L;
	// ui-alive: the name fades in (and out, by itself)
	const FWbArrive Arrive(D, WbKey(TEXT("tip"), int64(GetTypeHash(HoverId))), HoverRect, EWbArrive::Fade);
	if (HoverTip.Picture.IsNone()) { D.NameTip(HoverRect, WbT(HoverTip.Title), HoverTip.Key, bHoverAbove, W, H); return; }
	const FString Name = WbT(HoverTip.Title);
	const FWbFont Fn = L.Name();
	const float Ps = 44.0f;
	const float Tw = 8.0f + Ps + 8.0f + D.TextW(Name, Fn) + 12.0f, Th = Ps + 12.0f;
	const float X = FMath::Clamp(HoverRect.X + HoverRect.W * 0.5f - Tw * 0.5f, 6.0f, W - Tw - 6.0f);
	const float Y = bHoverAbove ? FMath::Max(6.0f, HoverRect.Y - Th - 8.0f) : FMath::Min(H - Th - 6.0f, HoverRect.B() + 8.0f);
	const FWbRect R(X, Y, Tw, Th);
	for (const FWbShadowLayer& Sh : L.ShadowLift) { D.Shadow(R, Sh, 5.0f); }
	D.Fill(R, L.CardSolid, 5.0f);
	D.Stroke(R, L.Edge, 5.0f, 1.0f);
	const FWbRect Pr(X + 8.0f, Y + 6.0f, Ps, Ps);
	D.PictureOr(HoverTip.Picture, TEXT("diagram"), Pr);
	D.Padlock(Pr.R() - 6.0f, Pr.B() - 6.0f, 11.0f);
	D.TextBox(Pr.R() + 8.0f, Y, Th, Name, Fn, L.Ink2);
}

void FWbHud::Pointer()
{
	FWbTools& T = Game->Tools();
	AWbCameraRig* Rig = Game->GetRig();
	AWbLand* Land = Game->GetLand();
	if (!Rig || !Land || !T.bHover) { return; }
	if (T.GetTool() == EWbTool::None) { return; }     // no tool, no selector: the map is left alone while he only looks
	// The tile under the pointer, outlined on its drawn corners; for raise and lower its corner, marked.
	auto Proj = [&](double X, double Y, double Lv, FVector2f& Out) { FVector2f P; if (!Rig->Project(Wb::ToUE(X, Y, Lv), P)) { return false; } Out = P / Scale; return true; };
	const bool bLand = T.GetTool() == EWbTool::Raise || T.GetTool() == EWbTool::Lower;
	const FWbCol Ink = T.bHasPreview && !T.bPreviewOk ? FWbCol::Hex(0xE0402A, 0.95f) : FWbCol(1.0f, 1.0f, 1.0f, 0.92f);
	auto Outline = [&](int32 Tx, int32 Ty)
	{
		if (Tx < 0 || Ty < 0 || Tx >= Land->MapW() || Ty >= Land->MapH()) { return; }
		int32 h[4];
		Land->DrawnCorners(Tx, Ty, h);
		const double Lift = 0.02;
		FVector2f A, B, C, E;
		if (!Proj(Tx, Ty, FMath::Max<double>(h[0], AWbLand::WaterLevel()) + Lift, A) || !Proj(Tx + 1, Ty, FMath::Max<double>(h[1], AWbLand::WaterLevel()) + Lift, B)
			|| !Proj(Tx + 1, Ty + 1, FMath::Max<double>(h[3], AWbLand::WaterLevel()) + Lift, C) || !Proj(Tx, Ty + 1, FMath::Max<double>(h[2], AWbLand::WaterLevel()) + Lift, E)) { return; }
		const TArray<FVector2f> Loop = { A, B, C, E, A };
		D.Lines(Loop, FWbCol(0.0f, 0.0f, 0.0f, 0.35f), 2.6f);
		D.Lines(Loop, Ink, 1.3f);
	};
	if (bLand)
	{
		const FIntPoint P = T.HoverPoint;
		for (int32 dy = -1; dy <= 0; ++dy) { for (int32 dx = -1; dx <= 0; ++dx) { Outline(P.X + dx, P.Y + dy); } }
		FVector2f C;
		if (Proj(P.X, P.Y, Game->Core().point(P.X, P.Y) + 0.02, C))
		{
			D.Fill(FWbRect(C.X - 4.0f, C.Y - 4.0f, 8.0f, 8.0f), FWbCol(0, 0, 0, 0.4f), 1.0f);
			D.Fill(FWbRect(C.X - 3.0f, C.Y - 3.0f, 6.0f, 6.0f), Ink, 1.0f);
		}
	}
	else { Outline(T.HoverTile.X, T.HoverTile.Y); }

	// 2a: at the pointer, what the build costs as goods chips (nothing when it is free); a locked thing as its node's
	// picture with a padlock; a refusal as one short plain line.
	const FWbLook& L = D.L;
	const FVector2f P = Game->Pointer / Scale;
	float Y = FMath::Min(P.Y + 22.0f, H - 60.0f);
	const float X = P.X + 20.0f;
	const FWbCost& Cost = Game->Chain().PreviewCost();
	if (Cost.bValid && (Cost.bLocked || !Cost.bFree))
	{
		TArray<FWbChipPart> Parts;
		if (Cost.bLocked) { Parts.Add(FWbChipPart(Cost.LockedPicture, FString())); }
		else
		{
			for (const FWbGoodCount& G : Cost.Needs)
			{
				const bool bShort = G.Cap < G.Count;
				Parts.Add(FWbChipPart(G.Picture, bShort ? FWbDraw::Num(G.Cap) + TEXT(" / ") + FWbDraw::Num(G.Count) : FWbDraw::Num(G.Count), bShort));
			}
		}
		const float Ch = 22.0f;
		const float Cw = D.ChipsW(Ch, Parts, EWbChip::Small);
		const float Cx = FMath::Min(X, W - Cw - 6.0f);
		if (Cost.bLocked)
		{
			// the node that opens it: its picture with a padlock, in a small card
			const FWbRect R(Cx, Y, Ch + 12.0f + 18.0f, Ch + 8.0f);
			D.Card(R, 4.0f);
			D.PictureOr(Cost.LockedPicture, TEXT("diagram"), FWbRect(R.X + 5.0f, R.Y + 4.0f, Ch, Ch));
			D.Icon(FName(TEXT("lock")), R.X + Ch + 10.0f, R.Y + (R.H - 14.0f) * 0.5f, 14.0f, L.Ink2);
			Y = R.B() + 6.0f;
		}
		else
		{
			// ui-alive: the cost arrives softly at the pointer and goes the same way (it follows the pointer)
			const FWbArrive Arrive(D, WbKey(TEXT("pointer_cost")), FWbRect(Cx, Y, Cw, Ch + 6.0f), EWbArrive::Fade);
			D.Chips(Cx, Y + 3.0f, Ch, Parts, EWbChip::Small);
			Y += Ch + 12.0f;
		}
	}
	// n5-first: a station being placed says what it would give and take there, in pictures
	if (T.GetTool() == EWbTool::Station && !T.IsRemove() && T.bHasPreview && T.bPreviewOk) { StationReachCard(X, Y); }
	if (T.bHasPreview && !T.bPreviewOk && T.bHintIsReason && !T.Hint.IsEmpty() && !(Cost.bValid && (Cost.bLocked || !Cost.bAffordable)))
	{
		// the refusal, as one short plain line (TTD's "why not")
		const FString Why = WbT(T.Hint);
		const FWbFont Ft = L.Name(12.5f);
		// step 3 round 2 (the newcomer's finding 2): what is in the way, as its picture crossed in red, before the words
		const FString Key = UTF8_TO_TCHAR(T.Preview.key.c_str());
		FName BPic, BIcon;
		if (Key.StartsWith(TEXT("station"))) { BPic = TEXT("pic_station_small"); BIcon = TEXT("station"); }
		else if (Key.StartsWith(TEXT("depot"))) { BPic = TEXT("depot"); BIcon = TEXT("depot"); }
		else if (Key.StartsWith(TEXT("works"))) { BPic = TEXT("works_sawmill"); BIcon = TEXT("industry"); }
		else if (Key.StartsWith(TEXT("road"))) { BIcon = TEXT("road"); }
		else if (Key.StartsWith(TEXT("bridge"))) { BIcon = TEXT("bridge"); }
		else if (Key.StartsWith(TEXT("tunnel"))) { BIcon = TEXT("tunnel"); }
		const float Pw = BIcon.IsNone() ? 0.0f : 24.0f;
		const float Tw = D.TextW(Why, Ft) + 34.0f + Pw;
		const FWbRect R(FMath::Min(X, W - Tw - 6.0f), Y, Tw, 28.0f);
		for (const FWbShadowLayer& Sh : L.Shadow) { D.Shadow(R, Sh, 4.0f); }
		D.Fill(R, L.CardSolid, 4.0f);
		D.Stroke(R, L.Edge, 4.0f, 1.0f);
		if (Pw > 0.0f)
		{
			const FWbRect Pr(R.X + 6.0f, R.Y + 3.0f, 22.0f, 22.0f);
			if (BPic.IsNone()) { D.IconBold(BIcon, Pr.X + 2.0f, Pr.Y + 2.0f, 18.0f, L.Ink2, 0.6f); } else { D.PictureOr(BPic, BIcon, Pr); }
			const FWbRect Cx = Pr.Inset(3.0f);
			D.Lines({ FVector2f(Cx.X, Cx.Y), FVector2f(Cx.R(), Cx.B()) }, L.Neg, 2.0f);
			D.Lines({ FVector2f(Cx.X, Cx.B()), FVector2f(Cx.R(), Cx.Y) }, L.Neg, 2.0f);
		}
		else { D.Fill(FWbRect(R.X + 10.0f, R.Y + 10.0f, 8.0f, 8.0f), L.Neg, 4.0f); }
		D.TextBox(R.X + 24.0f + Pw, R.Y, R.H, Why, Ft, L.Ink);
	}
}

void FWbHud::FloatTexts(float Dt)
{
	const FWbLook& L = D.L;
	AWbCameraRig* Rig = Game->GetRig();
	for (int32 i = Floats.Num() - 1; i >= 0; --i) { Floats[i].Age += Dt; if (Floats[i].Age > 1.3f) { Floats.RemoveAt(i); } }
	if (!Rig) { return; }
	for (const FFloat& Fl : Floats)
	{
		FVector2f P;
		if (!Rig->Project(Fl.World, P)) { continue; }
		P /= Scale;
		const float T = Fl.Age / 1.3f;
		const float Rise = 46.0f * (1.0f - FMath::Pow(1.0f - T, 2.0f));
		const float A = FMath::Clamp((1.0f - T) / 0.45f, 0.0f, 1.0f) * FMath::Clamp(Fl.Age / 0.06f, 0.0f, 1.0f);
		const FWbFont Ft = L.Number(12.0f);
		if (Fl.Goods.Num() > 0)
		{
			// game-age (playtest 2b finding 8): each good as its count and its picture, no words
			const float Ps = 16.0f;
			TArray<FString> Nums;
			float Tw = 8.0f;
			for (const TPair<FName, int64>& G : Fl.Goods) { Nums.Add(Fl.Sign + FWbDraw::Num(G.Value)); Tw += D.TextW(Nums.Last(), Ft) + 3.0f + Ps + 8.0f; }
			const FWbRect R(P.X - Tw * 0.5f, P.Y - 35.0f - Rise, Tw, 20.0f);
			D.Fill(R, L.CardSolid.MulA(0.85f * A), 4.0f);
			float X = R.X + 6.0f;
			for (int32 g = 0; g < Fl.Goods.Num(); ++g)
			{
				const float Nw = D.TextW(Nums[g], Ft);
				D.TextBox(X, R.Y, R.H, Nums[g], Ft, L.Ink.MulA(A), Nw + 1.0f, 0.0f);
				X += Nw + 3.0f;
				D.PictureOr(Fl.Goods[g].Key, TEXT("goods"), FWbRect(X, R.Y + (R.H - Ps) * 0.5f, Ps, Ps), false, A);
				X += Ps + 8.0f;
			}
			continue;
		}
		const float Tw = D.TextW(Fl.Text, Ft) + 12.0f;
		const FWbRect R(P.X - Tw * 0.5f, P.Y - 34.0f - Rise, Tw, 18.0f);
		D.Fill(R, L.CardSolid.MulA(0.85f * A), 4.0f);
		D.TextBox(R.X, R.Y, R.H, Fl.Text, Ft, L.Ink.MulA(A), R.W, 0.5f);
	}
}

void FWbHud::SignalTags()
{
	// 1c: the signal helper (one of the four comforts): the suggestion's tiles outlined softly, and each ghost
	// signal's reason as a small tag over it; tags that would overlap are dropped (the first ones stay).
	const FWbLook& L = D.L;
	AWbSignals* Sg = Game->GetSignals();
	AWbCameraRig* Rig = Game->GetRig();
	AWbLand* Land = Game->GetLand();
	if (!Sg || !Rig) { return; }
	if (Land)
	{
		for (const FIntPoint& Tl : Sg->SuggestArea)
		{
			int32 h[4];
			Land->DrawnCorners(Tl.X, Tl.Y, h);
			FVector2f A, B, Cc, E;
			const double Lift = 0.1;
			if (!Rig->Project(Wb::ToUE(Tl.X, Tl.Y, h[0] + Lift), A) || !Rig->Project(Wb::ToUE(Tl.X + 1, Tl.Y, h[1] + Lift), B) || !Rig->Project(Wb::ToUE(Tl.X + 1, Tl.Y + 1, h[3] + Lift), Cc) || !Rig->Project(Wb::ToUE(Tl.X, Tl.Y + 1, h[2] + Lift), E)) { continue; }
			D.Lines({ A / Scale, B / Scale, Cc / Scale, E / Scale, A / Scale }, L.Accent.WithA(0.6f), 1.2f);
		}
	}
	TArray<FWbRect> Taken;
	for (const AWbSignals::FReason& R : Sg->Reasons)
	{
		FVector2f P;
		if (!Rig->Project(R.World, P)) { continue; }
		P /= Scale;
		const FWbFont Ft = L.Name(11.5f);
		const float Tw = D.TextW(R.Text, Ft) + 16.0f;
		const FWbRect Rr(P.X - Tw * 0.5f, P.Y - 24.0f, Tw, 20.0f);
		bool bHit = false;
		for (const FWbRect& O : PrevPanes) { if (Rr.X < O.R() && Rr.R() > O.X && Rr.Y < O.B() && Rr.B() > O.Y) { bHit = true; break; } }     // never under a pane
		for (const FWbRect& O : Taken) { if (Rr.X < O.R() && Rr.R() > O.X && Rr.Y < O.B() && Rr.B() > O.Y) { bHit = true; break; } }
		if (bHit) { continue; }
		Taken.Add(Rr);
		const FWbArrive ArriveTag(D, WbKey(TEXT("signal_tag"), int64(R.World.X), int64(R.World.Y)), Rr, EWbArrive::Rise);     // ui-alive: a tag arrives and leaves softly
		for (const FWbShadowLayer& Sh : L.Shadow) { D.Shadow(Rr, Sh, 4.0f); }
		D.Fill(Rr, L.CardSolid, 4.0f);
		D.Stroke(Rr, L.Edge, 4.0f, 1.0f);
		D.TextBox(Rr.X, Rr.Y, Rr.H, R.Text, Ft, L.Ink, Rr.W, 0.5f);
		D.Lines({ FVector2f(P.X, Rr.B()), FVector2f(P.X, P.Y - 1.0f) }, L.Accent.WithA(0.7f), 1.2f);
	}
}

void FWbHud::Settings()
{
	// One card over a soft scrim: rows of choices as small wells, the active one teal; the keys in two columns.
	const FWbLook& L = D.L;
	D.BeginArrive(WbKey(TEXT("settings_scrim")), FWbRect(0, 0, W, H), EWbArrive::Fade);     // ui-alive
	D.Fill(FWbRect(0, 0, W, H), L.Scrim);
	D.EndArrive();
	Panes.Add(FWbRect(0, 0, W, H));
	FWbSettings& S = Game->Settings();
	const float Pw = 640.0f, Ph = 698.0f;
	const FWbRect R(FMath::RoundToFloat((W - Pw) * 0.5f), FMath::RoundToFloat(FMath::Max(40.0f, (H - Ph) * 0.5f)), Pw, Ph);
	const FWbArrive Arrive(D, WbKey(TEXT("settings")), R, EWbArrive::Rise);     // ui-alive
	D.Card(R, -1.0f, true);
	if (!GWbTicket) { D.Fill(R, L.CardSolid.WithA(0.6f), L.Radius); }     // ticket: the card is solid enough
	D.TextBox(R.X + 22.0f, R.Y + 16.0f, 24.0f, TEXT("Settings"), L.Title(), L.Ink);
	{
		const FWbRect Cr(R.R() - 16.0f - 30.0f, R.Y + 13.0f, 30.0f, 30.0f);
		const EWbLook St = Hit(FName(TEXT("set_close")), Cr);
		D.RoundButton(Cr, FName(TEXT("close")), St);
		Tip(FName(TEXT("set_close")), Cr, TEXT("Close"), TEXT("Esc"));
	}
	float Y = R.Y + 58.0f;
	D.Leader(R.X + 22.0f, R.R() - 22.0f, Y - 8.0f);     // ticket: a dotted rule
	auto Row = [&](const TCHAR* Label, const TArray<TPair<FString, FString>>& Options, int32 Chosen)
	{
		D.TextBox(R.X + 22.0f, Y, 28.0f, Label, GWbTicket ? L.Label(11.0f) : L.Name(12.5f), L.Ink2);     // ticket: a small label in spaced capitals
		float X = R.X + 196.0f;
		for (int32 i = 0; i < Options.Num(); ++i)
		{
			const float Wd = D.TextW(WbT(Options[i].Value), F(600, 12.0f)) + 24.0f;
			const FWbRect Br(X, Y + 1.0f, Wd, 26.0f);
			const bool bOn = i == Chosen;
			const EWbLook St = Hit(FName(*Options[i].Key), Br, bOn);
			// ui-alive: the word moves with its well, and the choice's teal eases from the old choice to the new
			D.BeginControl(Br);
			D.Well(Br, St);
			const float OnT = D.M.To(WbKey(FName(*Options[i].Key)), bOn ? 1.0f : 0.0f, 40.0f);
			if (OnT > 0.0f) { const float Rw = GWbTicket ? 0.0f : L.RadiusWell; D.Fill(Br.Inset(GWbTicket ? 1.0f : 0.0f), L.AccentWash.MulA(OnT), Rw); D.Stroke(Br, L.Accent.WithA(0.7f * OnT), Rw, 1.0f); }
			D.TextBox(Br.X, Br.Y, Br.H, Options[i].Value, F(bOn ? 600 : 500, 12.0f), FWbCol::Mix(L.Ink, L.Accent, OnT), Br.W, 0.5f);
			D.EndControl();
			X += Wd + 5.0f;
		}
		Y += 35.0f;
	};
	Row(TEXT("Graphics"), { { TEXT("set_preset_0"), TEXT("Low") }, { TEXT("set_preset_1"), TEXT("Medium") }, { TEXT("set_preset_2"), TEXT("High") }, { TEXT("set_preset_3"), TEXT("Top") } }, S.Preset);
	Row(TEXT("Language"), { { TEXT("set_lang_en"), TEXT("English") }, { TEXT("set_lang_nl"), TEXT("Nederlands") } }, WbLanguage() == TEXT("nl") ? 1 : 0);
	Row(TEXT("90-degree turns"), { { TEXT("set_90_on"), TEXT("Allowed") }, { TEXT("set_90_off"), TEXT("Not allowed") } }, S.bAllow90 ? 0 : 1);
	// land adjusts (docs/rules/13-land-adjusts.md)
	Row(TEXT("Land under track"), { { TEXT("set_adjust_on"), TEXT("Shapes itself") }, { TEXT("set_adjust_off"), TEXT("Stays (foundations)") } }, S.bAdjustLand ? 0 : 1);
	Row(TEXT("Interface size"), { { TEXT("set_scale_90"), TEXT("90 %") }, { TEXT("set_scale_100"), TEXT("100 %") }, { TEXT("set_scale_115"), TEXT("115 %") }, { TEXT("set_scale_130"), TEXT("130 %") } },
		S.UiScalePct <= 95 ? 0 : S.UiScalePct <= 107 ? 1 : S.UiScalePct <= 122 ? 2 : 3);
	Row(TEXT("Sound"), { { TEXT("set_vol_0"), TEXT("Off") }, { TEXT("set_vol_25"), TEXT("25 %") }, { TEXT("set_vol_50"), TEXT("50 %") }, { TEXT("set_vol_80"), TEXT("80 %") }, { TEXT("set_vol_100"), TEXT("100 %") } }, S.bMuted || S.VolumePct <= 12 ? 0 : S.VolumePct <= 37 ? 1 : S.VolumePct <= 65 ? 2 : S.VolumePct <= 90 ? 3 : 4);
	// sound-3's music volume (its actions set_music_<n>)
	Row(TEXT("Music"), { { TEXT("set_music_0"), TEXT("Off") }, { TEXT("set_music_30"), TEXT("30 %") }, { TEXT("set_music_60"), TEXT("60 %") }, { TEXT("set_music_100"), TEXT("100 %") } }, S.MusicPct <= 12 ? 0 : S.MusicPct <= 45 ? 1 : S.MusicPct <= 80 ? 2 : 3);
	// ui-alive: the interface's motion (one setting for all of it)
	Row(TEXT("Motion"), { { TEXT("set_motion_on"), TEXT("On") }, { TEXT("set_motion_off"), TEXT("Off") } }, S.bUiMotion ? 0 : 1);
	Y += 4.0f;
	D.Leader(R.X + 22.0f, R.R() - 22.0f, Y);
	Y += 12.0f;
	D.Icon(FName(TEXT("keyboard")), R.X + 22.0f, Y + 1.0f, 16.0f, L.Ink2);
	Y += 26.0f;
	const TPair<const TCHAR*, const TCHAR*> Keys[] = {
		{ TEXT("Track"), TEXT("T") }, { TEXT("Station"), TEXT("P") }, { TEXT("Depot"), TEXT("O") }, { TEXT("Signals"), TEXT("I") },
		{ TEXT("Suggest signals"), TEXT("U") }, { TEXT("Bridge"), TEXT("B") }, { TEXT("Tunnel"), TEXT("N") }, { TEXT("Works"), TEXT("K") },
		{ TEXT("Trains"), TEXT("L") }, { TEXT("Raise land"), TEXT("R") }, { TEXT("Lower land"), TEXT("F") }, { TEXT("Research"), TEXT("H") },
		{ TEXT("Remove"), TEXT("X") }, { TEXT("Turn station or depot"), TEXT("Z") }, { TEXT("Add stop (train panel)"), TEXT("Ins") }, { TEXT("Start or stop the train"), TEXT("Enter") },
		{ TEXT("Delete the picked order"), TEXT("Del") }, { TEXT("Put the tool away, close the panel"), TEXT("Esc") },
		{ TEXT("Undo"), TEXT("Ctrl+Z") }, { TEXT("Redo"), TEXT("Ctrl+Y") }, { TEXT("Pause"), TEXT("Space") }, { TEXT("Fast"), TEXT("Tab") },
		{ TEXT("Move the map"), TEXT("WASD, arrows, right-drag") }, { TEXT("Zoom"), TEXT("Wheel") }, { TEXT("Turn"), TEXT("Q, E, middle-drag") }, { TEXT("Grid"), TEXT("G") },
		{ TEXT("Stock"), TEXT("C") }, { TEXT("New map"), TEXT("Ctrl+N") }, { TEXT("Note"), TEXT("F8") }, { TEXT("Sound on or off"), TEXT("M") }, { TEXT("Settings"), TEXT("F10") },
	};
	const int32 N = UE_ARRAY_COUNT(Keys);
	const float Cw = (Pw - 44.0f - 24.0f) * 0.5f;
	for (int32 i = 0; i < N; ++i)
	{
		const float Cx = R.X + 22.0f + (i % 2) * (Cw + 24.0f);
		const float Cy = Y + (i / 2) * 19.0f;
		const float Nw = D.TextBox(Cx, Cy, 18.0f, Keys[i].Key, F(400, 11.5f), L.Ink2);
		const float Vw = D.TextW(Keys[i].Value, FWbFont::Tight(10.5f));
		D.TextBox(Cx, Cy, 18.0f, Keys[i].Value, FWbFont::Tight(10.5f), L.Ink, Cw, 1.0f);
		if (GWbTicket) { D.Leader(Cx + Nw + 6.0f, Cx + Cw - Vw - 6.0f, Cy + 13.0f, 0.8f); }     // ticket: a timetable's dots from the name to its key
	}
}

void FWbHud::Paint(FSlateWindowElementList& Out, int32& Layer, const FVector2f& Origin, const FVector2f& Size, float Dt)
{
	// ui-alive: a frame painted twice passes its time once (a still with the interface in it paints the interface a
	// second time: every clock here ran double while a film was taken)
	if (GFrameCounter == PaintedFrame) { Dt = 0.0f; }
	PaintedFrame = GFrameCounter;
	Now += Dt;
	ToastLeft = FMath::Max(0.0f, ToastLeft - Dt);
	// ui-alive: the interface's motion runs on the frames' own time; one setting switches all of it off
	D.M.bOn = Game->Settings().bUiMotion;
	D.M.Tick(Dt);
	const float NewScale = AutoScale(Size.Y) * UserScale;
	if (!FMath::IsNearlyEqual(NewScale, Scale) || Icons.NumSlots() == 0)
	{
		Scale = NewScale;
		Icons.Reset();
		Icons.Prewarm(Scale);
		if (Glyphs.IsReady()) { Glyphs.Reset(); }
		// 2a: the bar's, the trays' and the corners' pictures at their sizes, so none is made in a frame that shows it
		FWbUiPictures::Get().Prewarm(Scale, { D.L.BarBtn - 4.0f - 2.0f * FMath::RoundToFloat(D.L.BarBtn * 0.07f), D.L.TilePic - 2.0f, D.L.ChipH * 0.74f, D.L.Round * 0.66f, 28.0f, 22.0f });
	}
	W = Size.X / Scale;
	H = Size.Y / Scale;
	MouseRef = Game->Pointer / Scale;
	if (BusyLeft > 0.0f && BarRect.W > 0.0f)
	{
		// uibusy (measuring): the pointer sweeps the bar, so every button lifts and wakes in turn
		MouseRef = FVector2f(BarRect.X + BarRect.W * FMath::Frac(BusyClock * 0.6f), BarRect.Y + BarRect.H * 0.5f);
	}
	Icons.Update();
	Fonts.Trim(Now);
	D.Begin(Scale, &Fonts, &Icons, &Glyphs);
	// ticket round 2: ui.ticket switches the look live (the fonts, the glyphs and the look's tokens made again), so the two
	// looks can be measured in one run
	if (Game)
	{
		static uint32 LookRev = 0;
		if (LookRev != FWbTune::Get().Revision)
		{
			LookRev = FWbTune::Get().Revision;
			const bool bWant = FWbTune::Get().F(TEXT("ui.ticket"), 1.0f) > 0.5f;
			if (bWant != GWbTicket)
			{
				GWbTicket = bWant;
				D.L = FWbLook();
				WbApplyLook(Theme, D.L);
				Fonts.SetHinting(Fonts.GetHinting());
				Glyphs.Reload();
				UE_LOG(LogWb, Display, TEXT("LogWb: ticket: the look switched %s"), bWant ? TEXT("on") : TEXT("off"));
			}
		}
	}
	if (GWbTicket && Game) { static uint32 TuneRev = 0; if (TuneRev != FWbTune::Get().Revision) { TuneRev = FWbTune::Get().Revision; D.L.PaperA = FWbTune::Get().F(TEXT("ui.paper"), 1.0f); GWbTicketDbg = int32(FWbTune::Get().F(TEXT("ui.ticket_dbg"), 0.0f)); } }     // ticket: the grain's strength, live
	PrevCtls = MoveTemp(Ctls); Ctls.Reset();
	PrevPanes = MoveTemp(Panes); Panes.Reset();
	PrevMapPins = MoveTemp(MapPins); MapPins.Reset(); PrevEdgePins = EdgePins; EdgePins = 0;     // 3b
	bHoverTip = false;
	const bool bLoading = Game->GetWarmup() && Game->GetWarmup()->IsBusy();     // first-view: the loading screen covers all
	if (!bHidden && !bClean && !bLoading)
	{
		const EWbScreen Scr = Game->GetScreen();
		if (Scr == EWbScreen::None)
		{
			TownLabels(); Signs(); TrainMark(); SignalTags(); FloatTexts(Dt); Pointer();
			// 2a: the corners, then the context panel and the research screen (ui-panels), then the bar over all
			RecipeGood = ChipRecipeGood; RecipeAnchor = ChipRecipeAnchor; bRecipeBelow = false; ChipRecipeGood = -1;     // n5-first: a source's chip shows what its good becomes
			Guide(); GuideMark(); TroubleMarks(); GuideGhost(); GuideHintLine(); GuideToolTarget(); OpenEndMarks(); ReachLitMarks();     // n5-first: the marks of trains in trouble, the guide's ghost
			Alive(Dt);     // ui-alive: what happened in the world since last frame (flights, flourishes)
			StockStrip(Dt); NewsTray(); GoalCard(); LogPanel();     // s3c: the log over the research card
			Dock();
			D.Leaving();     // ui-alive: cards and trays that are leaving fade out here, under the bar
			Bar();
			Recipe();     // round 2: how a good is made, over the hovered chip or deed
			StockCard();     // n4-stock: the card of the good under the pointer (Ui/WbStock.cpp)
			GuidePayChip(); ShortPopDraw();     // 3b: over the panels and the tray (the wait's chip and pin, a refusal's answer)
			AliveDraw(Dt);     // ui-alive: the flying pictures and the flourishes, over all but a hover's name
			AgeTurn(Dt);    // step 3: the turn of an age (Ui/WbAgeTurn.cpp)
			AgeEnd(Dt);     // ui-alive: the end of the age, the card that stays (Ui/WbAgeEnd.cpp)
			if (const int32 Lt = CVarWbLiveTest.GetValueOnGameThread())
			{
				const FWbRect Card(W - 24.0f - 336.0f, H - 300.0f, 336.0f, 190.0f);
				D.BeginArrive(WbKey(TEXT("live_test"), Lt), Card, EWbArrive::FromRight);
				D.Card(Card);
				const EWbLive What = Lt == 2 ? EWbLive::Works : Lt == 3 ? EWbLive::Camp : Lt == 4 ? EWbLive::Station : Lt == 5 ? EWbLive::Town : EWbLive::Train;
uint32 Id = Lt == 1 && Game->Panel == EWbPanel::Train ? Game->PanelId : 1;
// a place: the first of its kind (ids are the core's, not 1, 2, 3)
if (Lt >= 2 && Lt <= 4) { for (const FWbSite& St : Game->Chain().Sites()) { if (St.Kind == (Lt == 2 ? EWbSiteKind::Works : Lt == 3 ? EWbSiteKind::Camp : EWbSiteKind::Station)) { Id = St.Id; break; } } }
if (Lt == 5 && Game->Chain().Towns().Num() > 0) { Id = Game->Chain().Towns()[0].Id; }
				D.LiveView(Card.Inset(8.0f), What, Id, FName(TEXT("pic_trains")), D.L.Radius - 3.0f);
				D.EndArrive();
			}
		}
		else { SignRects.Reset(); SignHover = 0; Flies.Reset(); Pending.Reset(); }
		if (Scr == EWbScreen::Menu) { Title(); }     // first-view: Ui/WbTitle.cpp
		if (Scr == EWbScreen::Settings) { Settings(); }
		FWbPanels(*this).SaveScreen();     // ui-age (2b): the screen of saves over the title or the game, and the quiet save mark (Ui/WbSaveUi.cpp)
		if (!bHoverTip) { HoverId = NAME_None; }
		Tooltip();
	}
	else { D.NoLeaving(); }     // ui-alive: nothing fades over a clean picture or the loading screen
	Loading();     // first-view: the loading screen and its fade (Ui/WbTitle.cpp)
	Game->PaintOverlay(D);
	if (const int32 Cp = CVarWbCapturePointer.GetValueOnGameThread(); Cp > 0 && Game->bPointerIn && !bHidden && !bLoading)
	{
		// tr-footage: the pointer in captures (off by default)
		const bool bCross = Game->GetScreen() == EWbScreen::None && Game->Tools().GetTool() != EWbTool::None;
		const FString Name = bCross ? TEXT("cursor_build_2x") : TEXT("cursor_arrow_2x");
		if (UTexture2D* Tex = Images.Get(Name))
		{
			const float K = float(Cp) / 64.0f;     // the 2x pictures are 64 px with their hot spot at (4, 4) or (32, 32)
			const FVector2f Hot = bCross ? FVector2f(32.0f, 32.0f) : FVector2f(4.0f, 4.0f);
			const FVector2f At = (Game->Pointer - Hot * K) / Scale;
			D.Image(Tex, FWbRect(At.X, At.Y, float(Cp) / Scale, float(Cp) / Scale));
		}
	}
	D.Flush(Out, Layer, Origin);
	Glyphs.Upload();
}
