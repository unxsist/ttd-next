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
	if (!N) { GoalRect = FWbRect(); AgeMark(); FirstRow(); return; }     // ui-alive: after the age's gate its place holds the closed-age mark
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
		if (N->State == EWbNodeState::Open) { GuideCue(Mk.Inset(-2.0f), 0.0f, 2, false); }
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
		if (Game->Chain().Guide().bOneLeft && !Dd.bDone && !Game->Chain().Guide().bFirst) { GuideCue(RowR.Inset(-3.0f), 0.0f, 2, false); }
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
	FirstRow();     // n5-first: the first chain as a row of pictures over the card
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
	GuidePulse = Gd.Button;
	GuideTile = Gd.Tile;
	// n5-first: the panel buttons it points at, and the plain cue while the first chain or a train's cure is shown
	for (const FName& G : Gd.Glow) { GuideGlows.Add(G); }
	if (!Gd.Tile.IsNone()) { GuideGlows.Add(Gd.Tile); }
	bGuideStrong = Gd.bFirst || Gd.Train != 0;
	for (const FWbGuideRing& Rg : Gd.Rings)
	{
		if (GuideRings.Num() >= 2) { break; }
		// a depot's ring stands while its panel is shut (the click that is wanted opens it)
		if (Rg.Kind == FName(TEXT("depot")) && Game->Panel == EWbPanel::Depot) { continue; }
		GuideRings.Add({ Rg.World, Rg.Tiles });
	}
	bGuideMark = GuideRings.Num() > 0;
}

void FWbHud::GuideMark()
{
	// ui-alive: each ringed place (at most two) arrives with a pop and leaves softly when the step moves on
	for (int32 i = 0; i < GuideRings.Num(); ++i) { GuideMarkOne(GuideRings[i].At, GuideRings[i].Tiles, i); }
}

void FWbHud::GuideMarkOne(const FVector& MarkAt, const FIntRect& MarkTiles, int32 Index)
{
	if (!Game->GetRig()) { return; }
	FVector2f P;
	if (!Game->GetRig()->Project(MarkAt, P)) { return; }
	P /= Scale;
	const FWbLook& L = D.L;
	const float B = 0.5f + 0.5f * FMath::Sin(float(Now) * 2.0f * PI / 1.7f + float(Index) * 1.3f);
	const FWbArrive Arrive(D, WbKey(TEXT("guide_ring"), MarkTiles.Min.X * 1024 + MarkTiles.Min.Y), FWbRect(P.X - 30.0f, P.Y - 30.0f, 60.0f, 60.0f), EWbArrive::Pop);
	// round the footprint: its four corners on the ground, projected, and a little room
	FVector2f Lo(P), Hi(P);
	const double Z = MarkAt.Z;
	const FIntRect& T = MarkTiles;
	for (const FIntPoint& Cn : { T.Min, FIntPoint(T.Max.X, T.Min.Y), T.Max, FIntPoint(T.Min.X, T.Max.Y) })
	{
		FVector2f Q;
		FVector At = Wb::ToUE(Cn.X, Cn.Y, 0.0); At.Z = Z;
		if (Game->GetRig()->Project(At, Q)) { Q /= Scale; Lo = FVector2f(FMath::Min(Lo.X, Q.X), FMath::Min(Lo.Y, Q.Y)); Hi = FVector2f(FMath::Max(Hi.X, Q.X), FMath::Max(Hi.Y, Q.Y)); }
	}
	const float Grow = 12.0f + 5.0f * B;
	const FWbRect Ring(Lo.X - Grow, Lo.Y - Grow * 0.6f, Hi.X - Lo.X + 2.0f * Grow, Hi.Y - Lo.Y + 1.2f * Grow);     // lying on the ground
	const float Rr = Ring.H * 0.5f;
	D.Stroke(Ring.Inset(-1.5f), FWbCol(1.0f, 1.0f, 1.0f, 0.35f + 0.25f * B), Rr, 4.0f, false);
	D.Stroke(Ring, L.Accent.WithA(0.65f + 0.35f * B), Rr, 2.5f, false);
	// a chevron over it, bobbing gently. Above the place's chip when it has one (the note of 00:55: the
	// chevron sat on the camp's chip and hid its count): the chip hangs over the place's anchor (WbWorldChips.cpp).
	float Top = Ring.Y;
	if (const FWbSite* Site = Game->Chain().SiteAt(MarkTiles.Min.X, MarkTiles.Min.Y))
	{
		FVector2f Cp;
		if (Site->Kind != EWbSiteKind::Station && Game->GetRig()->Project(Site->Anchor + FVector(0.0, 0.0, FWbTune::Get().F(TEXT("chips.lift_m"), 9.0f) * 100.0f), Cp))
		{
			Top = FMath::Min(Top, Cp.Y / Scale - 28.0f - 6.0f - 6.0f);
		}
	}
	const float Cs = 26.0f, Cy = Top - 40.0f - 6.0f * B;
	const FWbRect Disc(P.X - 17.0f, Cy - 4.0f, 34.0f, 34.0f);
	for (const FWbShadowLayer& Sh : L.ShadowTight) { D.Shadow(Disc, Sh, 17.0f); }
	D.Fill(Disc, L.CardSolid, 17.0f);
	D.Stroke(Disc, L.Accent.WithA(0.8f), 17.0f, 1.5f, false);
	D.IconBold(FName(TEXT("chevron_down")), P.X - Cs * 0.5f, Cy + 13.0f - Cs * 0.5f, Cs, L.Accent, 0.6f);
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
