// Step 2a: the corners of the screen (art/2d/ui2/look_light/ui2_light.png, the notes of step 2a-first-chain section 3).
//   top left     the stock strip: one chip per good in play, its picture and count; a dimmed chip with a padlock where
//                the next good will come. Counts roll to a new value and flash teal for a moment.
//   top right    the icon tray: news as round picture icons, newest on top, a dot while new; hover gives one short
//                line, a click takes the camera there; they leave by themselves. This replaces every card.
//   bottom left  the goal card: the selected research node, what it opens as a dimmed picture with a padlock, and each
//                deed as a picture, a bar and numbers. A click opens the research screen.
// Everything comes from the chain's views (WbChain.h); words only in the one-line hovers.
#include "Ui/WbHud.h"
#include "Ui/WbUiLang.h"
#include "WbChain.h"
#include "WbCamera.h"
#include "WbCommon.h"
#include "WbGame.h"
#include "WbTools.h"
#include "WbLand.h"
#include "WbTune.h"

namespace
{
	FName NewsFallback(EWbNewsKind K)
	{
		switch (K)
		{
		case EWbNewsKind::FirstArrival: return TEXT("station");
		case EWbNewsKind::NodeOpened: return TEXT("diagram");
		case EWbNewsKind::Crash: return TEXT("warning");
		case EWbNewsKind::TrainWaits: return TEXT("waiting");
		case EWbNewsKind::DepotBlocked: return TEXT("depot");
		default: return TEXT("industry");
		}
	}
	bool NewsAlert(EWbNewsKind K) { return K == EWbNewsKind::Crash || K == EWbNewsKind::DepotBlocked || K == EWbNewsKind::TrainWaits; }
}

// n4-stock: the stock strip became the stock tray (Ui/WbStock.cpp)

void FWbHud::NewsTray()
{
	const FWbLook& L = D.L;
	const TArray<FWbNews>& News = Game->Chain().News();
	const float Ds = L.Round;
	float Y = L.Margin;
	const int32 Max = 3;     // the context panel starts at y 300 (ui-panels)
	NewsRects.Reset();
	// n5-first: a train that cannot do its job keeps its icon at the top while the trouble lasts
	TArray<int32> Order;
	for (int32 i = 0; i < News.Num(); ++i) { if (News[i].Kind == EWbNewsKind::TrainStuck) { Order.Add(i); } }
	for (int32 i = 0; i < News.Num(); ++i) { if (News[i].Kind != EWbNewsKind::TrainStuck) { Order.Add(i); } }
	for (int32 k = 0; k < Order.Num() && k < Max; ++k)
	{
		const FWbNews& N = News[Order[k]];
		if (N.Life <= 0.01f) { continue; }
		// ui-alive: an icon pops in, slides down as newer ones arrive above it, and leaves softly (the list takes it out)
		const float Ys = D.M.bOn ? D.M.To(WbKey(TEXT("news_y"), N.Id), Y, 38.0f) : Y;
		const FWbRect R(W - L.Margin - Ds, Ys, Ds, Ds);
		const FWbRect Rest(W - L.Margin - Ds, Y, Ds, Ds);     // where it rests: the click's place
		const FName Id(*FString::Printf(TEXT("news_go_%u"), N.Id));
		NewsRects.Add(N.Id, R);
		D.BeginArrive(WbKey(TEXT("news"), N.Id), R, EWbArrive::Pop);
		const EWbLook S = Hit(Id, Rest);     // the click's place is where it will rest, at once
		D.RoundPicture(R, N.Picture, S, N.bNew, (NewsAlert(N.Kind) && N.bNew) || N.Kind == EWbNewsKind::TrainStuck, FMath::Clamp(N.Life / 0.12f, 0.0f, 1.0f), NewsFallback(N.Kind));     // n5-first: a train in trouble keeps its mark
		D.EndArrive();
		Panes.Add(Rest);
		if (R.Contains(MouseRef))
		{
			// one short line to the left of the icon; hovering marks it seen
			if (N.bNew && SeenSent.Find(N.Id) == nullptr) { SeenSent.Add(N.Id); Game->Action(FName(*FString::Printf(TEXT("news_seen_%u"), N.Id))); }
			const FString Line = WbT(N.Line);
			const FWbFont Ft = L.Name(13.0f);
			const float Tw = D.TextW(Line, Ft) + 24.0f;
			const FWbRect Tr(R.X - 10.0f - Tw, R.Y + (Ds - 32.0f) * 0.5f, Tw, 32.0f);
			const FWbArrive ArriveLine(D, WbKey(TEXT("news_line"), N.Id), Tr, EWbArrive::FromRight);     // ui-alive: the line slides out of its icon
			for (const FWbShadowLayer& Sh : L.ShadowLift) { D.Shadow(Tr, Sh, 5.0f); }
			D.Fill(Tr, L.CardSolid, 5.0f);
			D.Stroke(Tr, L.Edge, 5.0f, 1.0f);
			D.TextBox(Tr.X, Tr.Y, Tr.H, Line, Ft, L.Ink, Tr.W, 0.5f);
		}
		Y += Ds + L.RoundGap;
	}
	// forget the ones that are gone
	for (auto It = SeenSent.CreateIterator(); It; ++It)
	{
		bool bThere = false;
		for (const FWbNews& N : News) { if (N.Id == *It) { bThere = true; break; } }
		if (!bThere) { It.RemoveCurrent(); }
	}
}

void FWbHud::GoalCard()
{
	const FWbLook& L = D.L;
	const FWbNode* N = Game->Chain().SelectedNode();
	// step 3: the turn of an age took the goal card's picture up as its ticket; the card comes back at 7.0 s with the new
	// age's node, laid down like a page from its left edge
	const FWbTurn& Tn = Game->Chain().Turn();
	if (Tn.Before(Tn.B.GoalAt)) { GoalRect = FWbRect(); AgeMarkRect = FWbRect(); return; }
	if (!N) { GoalRect = FWbRect(); AgeMark(); if (FWbTune::Get().F(TEXT("guide.leads"), 0.0f) >= 0.5f) { FirstRow(); } return; }     // ui-alive: after the age's gate its place holds the closed-age mark
	AgeMarkRect = FWbRect();
	const int32 Nd = FMath::Clamp(N->Deeds.Num(), 1, 3);
	const float Row = 40.0f, Pw = 148.0f;
	const float Ch = FMath::Max(139.0f, 18.0f + Nd * Row + 8.0f);
	const FWbRect R(L.Margin - 6.0f, FMath::RoundToFloat(H - L.BarBottom - Ch), 330.0f, Ch);
	const FName Id(TEXT("research_open"));
	// ui-alive: the card arrives from the left when a node is chosen (a new node: a new card); the node's picture and
	// the deeds' rows are remembered for the flourishes
	GoalRect = R;
	GoalDeedRects.Reset();
	const FWbArrive Arrive(D, WbKey(TEXT("goal"), N->Index), R, EWbArrive::FromLeft);
	const EWbLook S = Hit(Id, R);
	// the whole card lifts under the pointer (a click opens the research tree)
	struct FCtl2 { FWbDraw& Draw; FCtl2(FWbDraw& InDraw, const FWbRect& Rc) : Draw(InDraw) { Draw.BeginControl(Rc); } ~FCtl2() { Draw.EndControl(); } };
	const FCtl2 Lift(D, R);
	const float PageU = Tn.bOn ? WbEase::InOut(Tn.Beat(Tn.B.GoalAt, 0.7f)) : 1.0f;
	struct FPage { FWbDraw& Draw; bool bOn; FPage(FWbDraw& InDraw, const FWbRect& Rc, float U) : Draw(InDraw), bOn(U < 1.0f) { if (bOn) { Draw.PushClip(FWbRect(Rc.X - 30.0f, Rc.Y - 30.0f, (Rc.W + 30.0f) * U + 30.0f, Rc.H + 60.0f)); } } ~FPage() { if (bOn) { Draw.PopClip(); } } };
	const FPage Page(D, R, PageU);
	D.Card(R, -1.0f, S == EWbLook::Hover);
	Panes.Add(R);
	// the node's own picture (what it is about), dimmed with a padlock until the deeds are done; what it opens when the
	// atlas has no picture for the node
	const FName Pic = FWbUiPictures::Get().Has(N->Picture) || N->Opens.Num() == 0 ? N->Picture : N->Opens[0];
	const FWbRect Pr(R.X + 8.0f, R.Y + 8.0f, Pw - 16.0f, R.H - 16.0f);
	GoalPicRect = Pr;
	// the node being worked on, in full colour and large; a small padlock until it opens (only later nodes are dimmed)
	D.PictureOr(Pic, TEXT("diagram"), Pr, N->State == EWbNodeState::Later);
	if (N->State != EWbNodeState::Open) { D.Padlock(Pr.R() - 14.0f, Pr.B() - 14.0f, 14.0f); }
	// step 3 round 2 (the newcomer's finding 9): the research button's own picture, small, in the picture's top corner:
	// this card is the research's (a click opens the board); it glows when the node is done
	{
		const float Mr = 13.0f;
		const FWbRect Mk(Pr.X + 2.0f, Pr.Y + 2.0f, 2.0f * Mr, 2.0f * Mr);
		for (const FWbShadowLayer& Sh : L.ShadowTight) { D.Shadow(Mk, Sh, Mr); }
		D.Fill(Mk, L.CardSolid, Mr);
		D.Stroke(Mk, N->State == EWbNodeState::Open ? L.Accent : L.Edge, Mr, N->State == EWbNodeState::Open ? 1.5f : 1.0f, false);
		D.PictureOr(TEXT("pic_research"), TEXT("diagram"), Mk.Inset(3.0f));
		if (N->State == EWbNodeState::Open && FWbTune::Get().F(TEXT("guide.leads"), 0.0f) >= 0.5f) { GuideCue(Mk.Inset(-2.0f), 0.0f, 2, false); }     // s3c: nothing lights up because of the guide
	}
	D.Divider(R.X + Pw, R.Y + 14.0f, R.H - 28.0f);
	// each deed: picture, numbers, bar
	const float Dx = R.X + Pw + 14.0f, Dw = R.R() - 16.0f - Dx;
	float Y = R.Y + (R.H - Nd * Row) * 0.5f;
	for (int32 i = 0; i < N->Deeds.Num() && i < 3; ++i)
	{
		const FWbDeed& Dd = N->Deeds[i];
		const float Is = 28.0f;
		D.PictureOr(Dd.Picture, Dd.Kind == EWbDeedKind::TrainsRunning ? FName(TEXT("steam")) : Dd.Kind == EWbDeedKind::TownsLinked ? FName(TEXT("town")) : Dd.Kind == EWbDeedKind::Stations ? FName(TEXT("station")) : FName(TEXT("goods")),
			FWbRect(Dx, Y + (Row - Is) * 0.5f, Is, Is));
		const float Bx = Dx + Is + 10.0f, Bw = Dw - Is - 10.0f;
		const FString Num = FWbDraw::Num(D.M.Roll(WbKey(TEXT("goal_num"), N->Index, i), FMath::Min(Dd.Have, Dd.Need))) + TEXT(" / ") + FWbDraw::Num(Dd.Need);     // ui-alive: the count rolls
		D.TextBox(Bx, Y + 4.0f, 16.0f, Num, L.Number(GWbTicket ? L.FsNum + 1.5f : L.FsNum - 1.0f), Dd.bDone ? L.Accent : L.Ink, Bw, 1.0f);
		// ui-alive: a deed done keeps a small teal tick at the start of its line; it pops in when the deed is made
		const float Tick = D.M.Spring(WbKey(TEXT("goal_tick"), N->Index, i), Dd.bDone ? 1.0f : 0.0f, 6.0f, 0.6f);
		if (Tick > 0.02f)
		{
			const float Ts = 13.0f;
			D.PushXf(FVector2f(0.0f, 0.0f), FMath::Clamp(Tick, 0.0f, 1.3f), FVector2f(Bx + Ts * 0.5f, Y + 4.0f + 8.0f), FMath::Clamp(Tick, 0.0f, 1.0f));
			if (GWbTicket) { D.Stamp(Bx + Ts * 0.5f, Y + 4.0f + 8.0f, Ts + 3.0f); }     // n5-ticket: a deed done, stamped
			else { D.IconBold(FName(TEXT("check")), Bx, Y + 4.0f + 8.0f - Ts * 0.5f, Ts, L.Accent, 0.6f); }
			D.PopXf();
		}
		// ui-alive: the bar eases to its value, a light runs along it when the deed advances, it flashes when it fills
		// game-age (playtest 2b finding 7): a deed that counts by itself says how long it takes at the present rate, a
		// small clock and minutes after its bar (a second pit visibly halves it); the bar is shortened for it
		float BarW = Bw;
		if (Dd.bCounts && !Dd.bDone && Dd.MinutesLeft > 0.0f)
		{
			const int32 Mn = FMath::Max(1, FMath::RoundToInt(Dd.MinutesLeft));
			const FString Eta = (Mn > 999 ? FString(TEXT("999+")) : FString::FromInt(Mn)) + TEXT(" min");
			const FWbFont Ef = L.Number(L.FsNum - 3.0f);
			const float Ew = D.TextW(Eta, Ef), Cy = Y + 24.0f + L.ProgressH * 0.5f;
			BarW = FMath::Max(40.0f, Bw - Ew - 13.0f - 12.0f);
			D.Icon(TEXT("time"), Bx + BarW + 7.0f, Cy - 6.5f, 13.0f, L.Ink3);
			D.TextBox(Bx + BarW + 23.0f, Cy - 8.0f, 16.0f, Eta, Ef, L.Ink3, Ew + 2.0f, 0.0f);
		}
		D.Progress(FWbRect(Bx, Y + 24.0f, BarW, L.ProgressH), Dd.Need > 0 ? float(Dd.Have) / float(Dd.Need) : 1.0f, 1.0f, WbKey(TEXT("goal_deed"), N->Index, i));
		const FWbRect RowR(Dx, Y, Dw, Row);
		GoalDeedRects.Add(RowR);
		// step 3 round 2 (the newcomer's finding 3): the one deed left glows, as the next button does
		if (Game->Chain().Guide().bOneLeft && !Dd.bDone && !Game->Chain().Guide().bFirst && FWbTune::Get().F(TEXT("guide.leads"), 0.0f) >= 0.5f) { GuideCue(RowR.Inset(-3.0f), 0.0f, 2, false); }
		const FName DeedId(*FString::Printf(TEXT("goal_deed_%d"), i));
		Ctls.Add({ DeedId, RowR, false, true });
		if (Dd.Good >= 0 && RowR.Contains(MouseRef)) { RecipeGood = Dd.Good; RecipeAnchor = R; bRecipeBelow = false; }     // how it is made
		else
		{
			Tip(DeedId, RowR, Dd.Text, Dd.bSinceAge ? FString(TEXT("Since this age began")) : FString());     // step 3
			if (bHoverTip && HoverId == DeedId) { HoverRect = R; }     // above the card, not over the row above
		}
		Y += Row;
	}
	if (R.Contains(MouseRef) && !bHoverTip && RecipeGood < 0) { Tip(Id, R, N->Name, TEXT("H")); }
	// s3c: the first chain's row and its caption fold into the log (LogPanel)
	if (FWbTune::Get().F(TEXT("guide.leads"), 0.0f) >= 0.5f) { FirstRow(); if (FirstRowRect.W <= 0.0f) { GuideCaption(); } }
}

// ------------------------------------------------------------------------------------------------ round 2: show, don't tell

void FWbHud::Guide()
{
	// Show, don't tell, one thing at a time: the bar button to glow, the tile in its tray, and at most two places
	// ringed in the world. 2b: all of it is game-age's view (FWbChain::Guide), from the first camp to the age's gate;
	// it never names a sleeping source, and a step shown long with no answer goes quiet until something changes.
	// (Step 2a worked the first chain's steps out here; that is gone, so the two can never disagree.)
	FWbChain& Ch = Game->Chain();
	GuidePulse = NAME_None;
	GuideTile = NAME_None;
	bGuideMark = false;
	GuideRings.Reset();
	GuideGlows.Reset();
	bGuideStrong = false;
	if (Ch.IsSandbox() || !Game->InGame()) { return; }
	if (Ch.Turn().Before(Ch.Turn().B.GuideAt)) { return; }     // step 3: the turn of an age shows the guide at its end (9.0 s), nothing before
	const FWbGuide& Gd = Ch.Guide();
	if (Gd.Step.IsNone() || Gd.bQuiet) { return; }
	// 3b: from the third line the goal row alone; the pins come back when nothing has been done for a while (a train in
	// trouble and a wait for goods are always shown)
	{
		const uint32 Act = uint32(Game->ExecSerial) + uint32(Game->Panel) * 7919u + uint32(Game->Tools().GetTool()) * 104729u;
		if (Act != LastActKey) { LastActKey = Act; LastActAt = Now; }
		const bool bTrouble = Gd.Train != 0 && Game->Chain().Troubles().Contains(Gd.Train);
		if (Gd.LineNo >= 3 && !bTrouble && Gd.PayGood < 0 && Now - LastActAt < FWbTune::Get().F(TEXT("guide.pin_idle_s"), 45.0f)) { return; }
	}
	GuidePulse = Gd.Button;
	GuideTile = Gd.Tile;
	// n5-first: the panel buttons it points at, and the plain cue while the first chain or a train's cure is shown
	for (const FName& G : Gd.Glow) { GuideGlows.Add(G); }
	if (!Gd.Tile.IsNone()) { GuideGlows.Add(Gd.Tile); }
	bGuideStrong = Gd.bFirst || Gd.Train != 0;
	// 3b (one sign): with the ghost's own tool in hand only the ghost is pinned (GuideToolTarget), not the place too
	const bool bToolOnGhost = Game->Tools().IsCmdGhostTool();
	for (const FWbGuideRing& Rg : Gd.Rings)
	{
		if (GuideRings.Num() >= 2 || bToolOnGhost) { break; }
		// a depot's ring stands while its panel is shut (the click that is wanted opens it)
		if (Rg.Kind == FName(TEXT("depot")) && Game->Panel == EWbPanel::Depot) { continue; }
		GuideRings.Add({ Rg.World, Rg.Kind == FName(TEXT("train")) ? FIntRect() : Rg.Tiles });     // 3b: a moving train: the pin alone, no square of tiles
	}
	bGuideMark = GuideRings.Num() > 0;
}

void FWbHud::GuideMark()
{
	// ui-alive: each ringed place (at most two) arrives with a pop and leaves softly when the step moves on
	for (int32 i = 0; i < GuideRings.Num(); ++i) { GuideMarkOne(GuideRings[i].At, GuideRings[i].Tiles, i); }
	// s3b-game-c1 (the blind tester: the copy stood unseen in its depot): a depot with a train waiting in it shows it, a
	// small count with the engine's picture beside its pin
	const FWbGuide& Gd = Game->Chain().Guide();
	if ((Gd.Step == FName(TEXT("copy_waits")) || Gd.Step == FName(TEXT("start_copy"))) && Gd.Rings.Num() > 0 && Gd.Rings[0].Kind == FName(TEXT("depot")) && Game->GetRig())
	{
		int32 N = 0;
		for (const wbg::TrainInfo& I : Game->Core().train_infos()) { N += I.has_engine && I.depot == Gd.Rings[0].Id ? 1 : 0; }
		FVector2f P;
		if (N > 0 && Game->GetRig()->Project(Gd.Rings[0].World, P))
		{
			P /= Scale;
			const FWbLook& L = D.L;
			const FWbRect R(P.X + 26.0f, P.Y - 46.0f, 62.0f, 28.0f);
			if (InSafeArea(R))
			{
				for (const FWbShadowLayer& Sh : L.ShadowTight) { D.Shadow(R, Sh, 6.0f); }
				D.Fill(R, L.CardSolid, 6.0f);
				D.Stroke(R, PinColor(), 6.0f, 1.5f, false);
				D.PictureOr(TEXT("pic_veh_tank_engine"), TEXT("train"), FWbRect(R.X + 4.0f, R.Y + 3.0f, 30.0f, 22.0f));
				D.TextBox(R.X + 36.0f, R.Y, R.H, FString::FromInt(N), L.Number(15.0f), L.Ink, 22.0f, 0.5f);
			}
		}
	}
}

void FWbHud::GuideMarkOne(const FVector& MarkAt, const FIntRect& MarkTiles, int32 Index)
{
	// 3b (M14: "the highlighting on the map (largo oval) is somewhat weird"): no ring on the ground any more. The thing's
	// own tiles outlined on the land, and the pin bobbing above it; off the screen, the pin waits at the edge with an
	// arrow and a click on it flies there.
	if (!Game->GetRig() || !Game->GetLand()) { return; }
	const float B = 0.5f + 0.5f * FMath::Sin(float(Now) * 2.0f * PI / 1.7f + float(Index) * 1.3f);
	const FIntRect& T = MarkTiles;
	FVector2f P;
	// 3b (the blind tester): on screen means where the whole pin stands clear of the tray, the cards, the bar and the
	// panels (a place under the tray counted as on screen, and its pin was drawn behind it)
	const bool bProjOn = Game->GetRig()->Project(MarkAt, P);
	// s3b-game-c2 (smoke_first on the package: the second station of the orders could not be picked): a thing that is
	// itself in view never gets the edge pin (that disc, slid inward clear of the panels, came to lie on the very station
	// and took the click); when there is no room for the pin above it, the pin points up at it from below
	const bool bOn = bProjOn && InSafeArea(FWbRect(P.X / Scale - 4.0f, P.Y / Scale - 4.0f, 8.0f, 8.0f));
	const bool bFlip = bOn && !InSafeArea(FWbRect(P.X / Scale - 22.0f, P.Y / Scale - 170.0f, 44.0f, 174.0f));
	if (Index == 0) { AutoCam(MarkAt); }
	if (!bOn)
	{
		FVector2f Q;
		const bool bProj = Game->GetRig()->Project(MarkAt, Q);
		const FVector2f C(W * 0.5f, H * 0.5f);
		const FVector2f Dir = bProj ? Q / Scale - C : FVector2f(0.0f, -1.0f);
		PinEdge(Dir, FName(*FString::Printf(TEXT("pin_go_%d"), Index)), Index);
		return;
	}
	P /= Scale;
	const FWbArrive Arrive(D, WbKey(TEXT("guide_pin"), T.Min.X * 1024 + T.Min.Y), FWbRect(P.X - 20.0f, P.Y - 20.0f, 40.0f, 40.0f), EWbArrive::Pop);
	// the outline: each tile edge of the footprint's border on the land, in the pin's colour
	FVector2f Top(P.X, 1e9f);
	if (T.Width() > 0 && T.Height() > 0 && T.Width() <= 8 && T.Height() <= 8) { Top = OutlineTiles(T, PinColor().WithA(0.8f + 0.2f * B), 2.6f); }
	// the pin above the thing: over its chip when it has one (the chip hangs over the place)
	float TipY = FMath::Min(P.Y, Top.Y < 1e8f ? Top.Y : P.Y) - 30.0f;
	const FWbSite* Site = Game->Chain().SiteAt(T.Min.X, T.Min.Y);
	if (Site && Site->Kind == EWbSiteKind::Station && T.Width() > 0 && T.Height() > 0)
	{
		// 3b : a station's pin stands on the platform's own middle, inside its outline (above
		// it, it floated into the sawmill's yard beside it and read as pointing at the sawmill)
		// (s3b-game-c: at the platform's middle its head covered the name sign; it stands a tile in from the end of the
		// platform farther from the sign on screen, still inside the outline)
		auto At = [this](double X, double Y, FVector2f& Out) { return Game->GetRig()->Project(Wb::ToUE(X, Y, Game->GetLand()->SurfaceLevel(X, Y)) + FVector(0, 0, 300.0), Out); };
		const bool bAlongX = T.Width() >= T.Height();
		const double Cx = 0.5 * (T.Min.X + T.Max.X), Cy = 0.5 * (T.Min.Y + T.Max.Y);
		const double In = FMath::Min(1.0, 0.25 * (bAlongX ? T.Width() : T.Height()));
		const double Ax = bAlongX ? T.Min.X + In : Cx, Ay = bAlongX ? Cy : T.Min.Y + In;
		const double Bx = bAlongX ? T.Max.X - In : Cx, By = bAlongX ? Cy : T.Max.Y - In;
		FVector2f Pa, Pb, Sg;
		const bool bA = At(Ax, Ay, Pa), bB = At(Bx, By, Pb);
		const bool bSign = Game->GetRig()->Project(Site->Anchor, Sg);
		if (bA || bB)
		{
			FVector2f Best = bA ? Pa : Pb;
			if (bA && bB && bSign) { Best = FVector2f::DistSquared(Pa, Sg) >= FVector2f::DistSquared(Pb, Sg) ? Pa : Pb; }
			bPinMapNow = true; Pin(Best / Scale + FVector2f(0.0f, bFlip ? 8.0f : 0.0f), Index, 1.0f, bFlip); bPinMapNow = false;
			return;
		}
	}
	if (Site)
	{
		FVector2f Cp;
		if (Site->Kind != EWbSiteKind::Station && Game->GetRig()->Project(Site->Anchor + FVector(0.0, 0.0, FWbTune::Get().F(TEXT("chips.lift_m"), 9.0f) * 100.0f), Cp))
		{
			TipY = FMath::Min(TipY, Cp.Y / Scale - 28.0f - 10.0f);
		}
	}
	bPinMapNow = true; Pin(FVector2f(P.X, bFlip ? P.Y + 10.0f : TipY), Index, 1.0f, bFlip); bPinMapNow = false;
}

bool FWbHud::InSafeArea(const FWbRect& R) const
{
	// whole on the screen, above the bar, and clear of every large pane of the last frame (the tray, the goal card, the
	// panels, the news; the small chips over camps and works are not in the way of a pin)
	const FWbLook& L = D.L;
	const float BarTop = H - L.BarBottom - L.BarBtn - 2.0f * L.BarPad;
	if (R.X < 8.0f || R.Y < 8.0f || R.R() > W - 8.0f || R.B() > BarTop - 6.0f) { return false; }
	for (const FWbRect& O : PrevPanes)
	{
		if (O.W * O.H < 20000.0f || O.W >= W - 1.0f) { continue; }     // a chip, or a screen-wide pane (the title's, a scrim)
		if (R.X < O.R() && R.R() > O.X && R.Y < O.B() && R.B() > O.Y) { return false; }
	}
	return true;
}

bool FWbHud::PinsSafe(FString& Why) const
{
	for (const FWbRect& R : PrevMapPins)
	{
		if (!InSafeArea(R)) { Why = FString::Printf(TEXT("a pin at %.0f,%.0f %.0fx%.0f is cut off or under a panel"), R.X, R.Y, R.W, R.H); return false; }
	}
	Why = FString::Printf(TEXT("%d pins whole and clear (%d at the edge)"), PrevMapPins.Num(), PrevEdgePins);
	return true;
}

void FWbHud::AutoCam(const FVector& MarkAt)
{
	// 3b (the blind tester: the sawmill off screen, the camera never moved): on the first line, when the pinned thing is
	// off screen and the player has not moved the camera for a few seconds, the camera glides to hold both where it
	// looks now (the thing just built) and the pinned thing; once a step; any camera input takes over at once
	AWbCameraRig* Rig = Game->GetRig();
	const FWbGuide& Gd = Game->Chain().Guide();
	if (!Rig || Gd.LineNo != 1 || Gd.PayGood >= 0 || Gd.Step == FName(TEXT("first_wait")) || Game->Panel != EWbPanel::None) { return; }
	FVector2f P;
	const bool bOn = Rig->Project(MarkAt, P) && InSafeArea(FWbRect(P.X / Scale - 4.0f, P.Y / Scale - 4.0f, 8.0f, 8.0f));
	const double Tn = FPlatformTime::Seconds();
	const FString Key = Gd.Step.ToString() + FString::Printf(TEXT("@%.0f,%.0f"), MarkAt.X, MarkAt.Y);
	if (Key != AutoCamKey) { AutoCamKey = Key; AutoCamOffAt = Tn; bAutoCamDone = false; }
	if (bOn) { AutoCamOffAt = Tn; return; }
	if (bAutoCamDone || Tn - FMath::Max(AutoCamOffAt, Game->LastCamAt) < FWbTune::Get().F(TEXT("first.autocam_s"), 3.0f)) { return; }
	bAutoCamDone = true;
	const FVector F = Rig->GetView().Focus;
	const FVector2D Dv((MarkAt.X - F.X) / Wb::TileUU, (MarkAt.Y - F.Y) / Wb::TileUU);
	const double Dt = Dv.Size();
	const double Share = FWbTune::Get().F(TEXT("first.camp_share_tiles"), 24.0f);
	const FVector2D To = Dt <= Share ? Dv * 0.5 : Dv - Dv.GetSafeNormal() * FMath::Min(6.0, Dt * 0.25);
	FWbView& Tg = Rig->Target();
	Tg.Focus.X = F.X + To.X * Wb::TileUU; Tg.Focus.Y = F.Y + To.Y * Wb::TileUU;
	// far apart: a little wider, so both stand in the view (at most first.autocam_tiles across)
	const double Need = FMath::Min(double(FWbTune::Get().F(TEXT("first.autocam_tiles"), 56.0f)), Dt * 1.5 + 12.0);
	const double Across = Rig->TilesAcross();
	if (Dt <= Share && Need > Across && Across > 1.0) { Tg.Dist *= Need / Across; }
	UE_LOG(LogWb, Display, TEXT("LogWb: guide: the camera glides to the pinned thing (%s, %.0f tiles away)"), *Gd.Step.ToString(), Dt);
}

bool FWbHud::GuidePinAt(int32 I, FVector& Out) const
{
	if (!GuideRings.IsValidIndex(I)) { return false; }
	Out = GuideRings[I].At;
	return true;
}

FWbCol FWbHud::PinColor()
{
	// 3b : the one warm, bright thing on the screen; the map's other marks are teal or white
	const FLinearColor C = FWbTune::Get().C(TEXT("guide.pin_color"), FLinearColor(0.953f, 0.576f, 0.145f));
	return FWbCol(C.R, C.G, C.B, 1.0f);
}

FWbCol FWbHud::PinEdgeColor() { return FWbCol::Hex(0x3A2412, 0.92f); }

FVector2f FWbHud::OutlineTiles(const FIntRect& T, const FWbCol& Col, float Width)
{
	FVector2f Top(0.0f, 1e9f);
	if (!Game->GetRig() || !Game->GetLand()) { return Top; }
	auto Ground = [this](double X, double Y) { return Wb::ToUE(X, Y, Game->GetLand()->SurfaceLevel(X, Y)) + FVector(0, 0, 40.0); };
	auto Edge = [&](double X0, double Y0, double X1, double Y1)
	{
		FVector2f A, Bq;
		if (Game->GetRig()->Project(Ground(X0, Y0), A) && Game->GetRig()->Project(Ground(X1, Y1), Bq))
		{
			A /= Scale; Bq /= Scale;
			D.Lines({ A, Bq }, PinEdgeColor().WithA(0.45f * Col.A), Width + 2.0f);
			D.Lines({ A, Bq }, Col, Width);
			if (A.Y < Top.Y) { Top = A; } if (Bq.Y < Top.Y) { Top = Bq; }
		}
	};
	for (int32 X = T.Min.X; X < T.Max.X; ++X) { Edge(X, T.Min.Y, X + 1, T.Min.Y); Edge(X, T.Max.Y, X + 1, T.Max.Y); }
	for (int32 Y = T.Min.Y; Y < T.Max.Y; ++Y) { Edge(T.Min.X, Y, T.Min.X, Y + 1); Edge(T.Max.X, Y, T.Max.X, Y + 1); }
	return Top;
}

void FWbHud::ReachLitMarks()
{
	// 3b: what a station's reach is *for*, seen at the thing itself: with the Station tool in hand, every camp, pit or works
	// inside the reach outlines its own tiles (its chip lights too, WbWorldChips); the reach itself is a thin line only
	const FWbTools& Tl = Game->Tools();
	if (Tl.GetTool() != EWbTool::Station || Tl.IsRemove() || !Game->GetRig()) { return; }
	const float B = 0.5f + 0.5f * FMath::Sin(float(Now) * 2.0f * PI / 1.6f);
	for (const FWbSite& S : Game->Chain().Sites())
	{
		if (!S.bLit || S.Kind == EWbSiteKind::Station || S.Tiles.Width() <= 0 || S.Tiles.Width() > 8 || S.Tiles.Height() > 8) { continue; }
		OutlineTiles(S.Tiles, FWbCol(1.0f, 1.0f, 1.0f, 0.7f + 0.3f * B), 2.2f);
	}
}

void FWbHud::Pin(FVector2f Tip, int32 Index, float Alpha, bool bUp)
{
	// 3b: half as big again as the first pin (it was about 20 px at 3440), warm with a dark edge and a soft shadow
	const FWbLook& L = D.L;
	const FWbCol Pc = PinColor(), Ec = PinEdgeColor();
	const float B = 0.5f + 0.5f * FMath::Sin(float(Now) * 2.0f * PI / 1.2f + float(Index) * 1.1f);
	const float Sg = bUp ? -1.0f : 1.0f;     // down the screen is +y: a pin pointing up has its head below
	const float Bob = 10.0f * B;
	const FVector2f T(Tip.X, Tip.Y - Bob * Sg);
	const float Hr = 16.5f, Stem = 24.0f;
	const FVector2f Hc(T.X, T.Y - (Stem + Hr) * Sg);
	if (bPinMapNow) { MapPins.Add(bUp ? FWbRect(Tip.X - Hr - 4.0f, Tip.Y, 2.0f * Hr + 8.0f, Stem + 2.0f * Hr + 16.0f) : FWbRect(Tip.X - Hr - 4.0f, Tip.Y - Stem - 2.0f * Hr - 14.0f, 2.0f * Hr + 8.0f, Stem + 2.0f * Hr + 18.0f)); }
	D.PushXf(FVector2f(0, 0), 1.0f, FVector2f(0, 0), Alpha);
	// its shadow on what it points at, smaller and fainter as it rises
	const float Sw = 13.0f - 5.0f * B;
	if (!bUp) { D.Fill(FWbRect(Tip.X - Sw, Tip.Y - 3.0f, 2.0f * Sw, 6.0f), FWbCol(0.1f, 0.07f, 0.04f, 0.32f - 0.1f * B), 3.0f); }
	// the stem: a tapering wedge from the head to the tip, its dark edge first
	for (int32 Pass = 0; Pass < 2; ++Pass)
	{
		for (int32 k = 0; k < 18; ++k)     // close enough to overlap: a solid wedge, not a ladder (seen at 3440)
		{
			const float U = float(k) / 18.0f;
			const float Wd = (1.0f - U) * 10.5f + 2.0f + (Pass == 0 ? 3.0f : 0.0f);
			const float Y0 = Hc.Y + (Hr * 0.6f + (Stem + Hr * 0.4f) * U) * Sg;
			D.Lines({ FVector2f(T.X - Wd * 0.5f, Y0), FVector2f(T.X + Wd * 0.5f, Y0) }, Pass == 0 ? Ec : Pc, Pass == 0 ? 5.0f : 3.6f);
		}
	}
	D.Lines({ FVector2f(T.X, Hc.Y), T }, Ec, 2.4f);
	// the head: a soft shadow, the dark edge, the warm disc, a cream dot
	const FWbRect Rim(Hc.X - Hr - 2.0f, Hc.Y - Hr - 2.0f, 2.0f * Hr + 4.0f, 2.0f * Hr + 4.0f);
	for (const FWbShadowLayer& Sh : L.ShadowLift) { D.Shadow(Rim, Sh, Hr + 2.0f); }
	D.Fill(Rim, Ec, Hr + 2.0f);
	D.Fill(FWbRect(Hc.X - Hr, Hc.Y - Hr, 2.0f * Hr, 2.0f * Hr), Pc, Hr);
	D.Fill(FWbRect(Hc.X - 5.0f, Hc.Y - 5.0f, 10.0f, 10.0f), FWbCol::Hex(0xFFF6E4, 0.97f), 5.0f);
	D.PopXf();
}

void FWbHud::PinEdge(FVector2f Toward, FName Id, int32 Index)
{
	if (Toward.SizeSquared() < 1.0f) { return; }
	const FWbLook& L = D.L;
	const FVector2f C(W * 0.5f, H * 0.5f);
	// 3b: never behind or on the bar (a pin waiting at the bottom edge stood on the Land button, seen at lay_track): the
	// bottom edge is the bar's top, with room for the pin over the disc
	const float BarTop = H - L.BarBottom - L.BarBtn - 2.0f * L.BarPad;
	// (s3b-game-c, the blind tester: a pin at the top-left edge was cut in half behind the stock tray) the whole marker,
	// the pin over the disc and the arrow, stays inside the safe area: margins that keep it whole, then along the way
	// toward the middle until it is clear of every panel
	const float Mx = W * 0.5f - 60.0f, MyUp = H * 0.5f - 76.0f, MyDown = BarTop - 44.0f - H * 0.5f;
	const float My = Toward.Y > 0.0f ? MyDown : MyUp;
	const float K = FMath::Min(Mx / FMath::Max(1e-3f, FMath::Abs(Toward.X)), My / FMath::Max(1e-3f, FMath::Abs(Toward.Y)));
	FVector2f E = C + Toward * K;
	auto Marker = [](const FVector2f& At) { return FWbRect(At.X - 36.0f, At.Y - 60.0f, 72.0f, 96.0f); };
	for (int32 Step = 1; Step <= 24 && !InSafeArea(Marker(E)); ++Step) { E = C + Toward * K * (1.0f - 0.04f * float(Step)); }
	FVector2f Dv = Toward; Dv.Normalize();
	const FVector2f Nv(-Dv.Y, Dv.X);
	const FWbRect Disc(E.X - 22.0f, E.Y - 22.0f, 44.0f, 44.0f);
	const EWbLook S = Hit(Id, Disc);
	for (const FWbShadowLayer& Sh : L.ShadowTight) { D.Shadow(Disc, Sh, 22.0f); }
	D.Fill(Disc, S == EWbLook::Hover ? L.WellHover : L.CardSolid, 22.0f);
	D.Stroke(Disc, PinColor(), 22.0f, 2.5f, false);
	// the arrow toward the place, outside the disc
	const FVector2f A = E + Dv * 32.0f;
	D.Lines({ A - Dv * 10.0f + Nv * 9.0f, A, A - Dv * 10.0f - Nv * 9.0f }, PinEdgeColor(), 5.5f);
	D.Lines({ A - Dv * 10.0f + Nv * 9.0f, A, A - Dv * 10.0f - Nv * 9.0f }, PinColor(), 3.4f);
	bPinMapNow = true; Pin(FVector2f(E.X, E.Y + 14.0f), Index, 1.0f); bPinMapNow = false;
	++EdgePins;
	Panes.Add(Disc);
}

void FWbHud::Recipe()
{
	// How a good is made, in pictures only: where each raw good comes from, the wagon that carries it, the works that
	// makes it, the good; a works with two inputs (the ironworks) shows both, joined by a plus. From the chain's own
	// tables (FWbGood::SourcePicture, MadeAtPicture, MadeFrom, WagonPictures: game-age, on main).
	if (RecipeGood < 0) { return; }
	TArray<FName> Steps;
	TArray<bool> Plus;     // per step: joined to the one before by a plus (another input), not an arrow
	RecipeSteps(RecipeGood, Steps, Plus);
	if (Steps.Num() < 2) { return; }
	const FWbLook& L = D.L;
	const float Ps = 46.0f, As = 18.0f, Gap = 6.0f, Pad = 10.0f;
	const float Wd = Pad * 2.0f + Steps.Num() * Ps + (Steps.Num() - 1) * (As + 2.0f * Gap), Ht = Ps + 2.0f * Pad - 4.0f;
	const float X = FMath::Clamp(RecipeAnchor.X, 8.0f, W - Wd - 8.0f);
	const float Y = bRecipeBelow ? RecipeAnchor.B() + 8.0f : RecipeAnchor.Y - 8.0f - Ht;
	const FWbRect R(X, Y, Wd, Ht);
	const FWbArrive Arrive(D, WbKey(TEXT("recipe"), RecipeGood, bRecipeBelow ? 1 : 0), R, bRecipeBelow ? EWbArrive::Drop : EWbArrive::Rise);     // ui-alive
	D.Card(R, -1.0f, true);
	if (!GWbTicket) { D.Fill(R, L.CardSolid.WithA(0.5f), L.Radius); }     // ticket: the card is solid enough
	float Cx = R.X + Pad;
	for (int32 i = 0; i < Steps.Num(); ++i)
	{
		if (i > 0)
		{
			D.IconBold(FName(Plus.IsValidIndex(i) && Plus[i] ? TEXT("plus") : TEXT("arrow_right")), Cx + Gap, R.Y + (Ht - As) * 0.5f, As, L.Ink2, 0.5f);
			Cx += As + 2.0f * Gap;
		}
		D.PictureOr(Steps[i], TEXT("goods"), FWbRect(Cx, R.Y + (Ht - Ps) * 0.5f, Ps, Ps));
		Cx += Ps;
	}
}

void FWbHud::RecipeSteps(int32 Good, TArray<FName>& Steps, TArray<bool>& Plus) const
{
	// n4-stock: the steps alone, for the recipe strip and the stock tray's card
	Steps.Reset(); Plus.Reset();
	const FWbChain& Ch = Game->Chain();
	const FWbGood* G = Ch.Good(Good);
	if (!G) { return; }
	auto Wagon = [&](const FWbGood& In) -> FName
	{
		if (In.WagonPictures.Num() == 0) { return NAME_None; }
		// the loaded wagon's picture where the atlas has it, else the wagon, else the side picture
		const FString W0 = In.WagonPictures[0].ToString();
		for (const FString& Try : { TEXT("pic_") + W0 + TEXT("_loaded"), TEXT("pic_") + W0, W0 }) { if (FWbUiPictures::Get().Has(FName(*Try))) { return FName(*Try); } }
		return In.WagonPictures[0];
	};
	auto Add = [&](FName Pic, bool bPlus = false) { if (!Pic.IsNone()) { Steps.Add(Pic); Plus.Add(bPlus && Steps.Num() > 1); } };
	if (G->bRaw) { Add(G->SourcePicture.IsNone() ? FName(TEXT("site_camp")) : G->SourcePicture); Add(G->Picture); }
	else
	{
		for (int32 i = 0; i < G->MadeFrom.Num(); ++i)
		{
			const FWbGood* In = Ch.Good(G->MadeFrom[i]);
			if (!In) { continue; }
			Add(In->bRaw && !In->SourcePicture.IsNone() ? In->SourcePicture : In->Picture, i > 0);
			Add(Wagon(*In));
		}
		Add(G->MadeAtPicture);
		Add(G->Picture);
	}
}
