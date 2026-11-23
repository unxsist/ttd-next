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

void FWbHud::StockStrip(float Dt)
{
	const FWbLook& L = D.L;
	const TArray<FWbStockChip>& Stock = Game->Chain().Stock();
	if (Stock.Num() == 0) { return; }
	float X = L.Margin;
	const float Y = L.Margin, Hc = L.ChipH;
	StockRects.Reset();
	// ui-alive: what is still on its way to a chip (pictures in the air, goods a place has made and not yet sent): the
	// chip's number waits for it. Counted afresh every frame, so nothing can be held for ever.
	StockHeld.Reset();
	for (const FFly& F : Flies) { if (F.bIn && F.Good >= 0) { StockHeld.FindOrAdd(F.Good) += F.Amount; } }
	for (const auto& KV : Pending) { if (KV.Value.Count > 0) { StockHeld.FindOrAdd(KV.Value.Good) += KV.Value.Count; } }
	for (const FWbStockChip& C : Stock)
	{
		// ui-alive: a chip whose good comes into play (its padlock goes) opens with a ring and a light
		if (D.M.Last(WbKey(TEXT("stock_locked"), C.Good), C.bLocked ? 1.0f : 0.0f) > 0.5f && !C.bLocked) { D.M.Fire(WbKey(TEXT("stock_open"), C.Good)); }
		if (C.bLocked)
		{
			// 2b: a good of this age that is not in play yet shows what it is, greyed, beside its padlock (coal, iron);
			// the next age's good stays a padlock alone (the mock-up's last chip)
			const FWbGood* Lg = Game->Chain().Good(C.Good);
			const bool bKnown = Lg && Lg->bStock && FWbUiPictures::Get().Has(C.Picture);
			float Cw = 0.0f;
			if (!bKnown) { Cw = D.Chip(X, Y, Hc, FWbChipPart(C.Picture, FString()), EWbChip::Card); }
			else
			{
				const float Pic = Hc * 0.66f, Pad = Hc * 0.2f, Ls = FMath::RoundToFloat(Hc * 0.38f);
				Cw = Pad + Pic + Hc * 0.1f + Ls + Hc * 0.26f;
				const FWbRect Lr(X, Y, Cw, Hc);
				for (FWbShadowLayer Layer : L.Shadow) { Layer.C = Layer.C.MulA(0.6f); D.Shadow(Lr, Layer, L.Radius); }
				D.Fill(Lr, L.Card.MulA(0.9f), L.Radius);
				D.Fill(Lr, FWbCol(L.Ink3.R, L.Ink3.G, L.Ink3.B, 0.16f), L.Radius);
				D.Stroke(Lr, L.Edge.MulA(0.8f), L.Radius, 1.0f);
				D.Picture(C.Picture, FWbRect(X + Pad, Y + (Hc - Pic) * 0.5f, Pic, Pic), FWbCol(0.86f, 0.86f, 0.86f, 0.85f), true);
				D.Icon(FName(TEXT("lock")), X + Pad + Pic + Hc * 0.1f, Y + (Hc - Ls) * 0.5f, Ls, L.Ink2.MulA(0.8f));
			}
			const FWbRect Cr(X, Y, Cw, Hc);
			Panes.Add(Cr);
			FName NodePic;
			for (const FWbNode& N : Game->Chain().Nodes()) { if (N.Id == C.LockedBy) { NodePic = N.Picture; } }
			Tip(FName(*FString::Printf(TEXT("stock_lock_%d"), C.Good)), Cr, Game->Chain().Good(C.Good) ? Game->Chain().Good(C.Good)->Name : FString(), FString(), NodePic);
			HoverBelow(Cr);
			X += Cw + L.ChipGap;
			continue;
		}
		// ui-alive: the shown count rolls to the real one, less what is still flying to the chip (each picture brings
		// its share when it lands); the number is teal while it moves; the chip bumps as goods land and dips as it pays
		const int64 Held = StockHeld.FindRef(C.Good);
		const int64 Real = FMath::Max<int64>(0, C.Count - Held);
		const int64 Show = D.M.Roll(WbKey(TEXT("stock_roll"), C.Good), Real);
		const float Flash = D.M.To(WbKey(TEXT("stock_flash"), C.Good), Show != Real ? 1.0f : 0.0f, Show != Real ? 20.0f : 160.0f);
		const FString Text = FWbDraw::Num(Show);
		// the chip's width follows the real count, so it does not jitter while rolling
		const float Cw = Hc * 0.2f + Hc * 0.74f + Hc * 0.14f + D.TextW(FWbDraw::Num(C.Count), FWbFont::W(700, L.FsStock)) + Hc * 0.3f;
		const FWbRect Cr(X, Y, Cw, Hc);
		StockRects.Add(C.Good, Cr);
		// 2b: a fuel that runs low warns: a slow red breath round the chip, the number in the refusal colour; empty
		// (engines crawl): the breath is stronger and quicker
		const bool bWarn = C.bLow || C.bEmpty;
		const float Warn = D.M.To(WbKey(TEXT("stock_warn"), C.Good), bWarn ? 1.0f : 0.0f, 120.0f);
		if (Warn > 0.0f)
		{
			const float Br = 0.5f + 0.5f * FMath::Sin(float(D.M.Now) * 2.0f * PI / (C.bEmpty ? 1.1f : 2.2f));
			D.Shadow(Cr, FWbShadowLayer{ 0.0f, 0.0f, 12.0f, L.Neg.MulA(Warn * (C.bEmpty ? 0.35f + 0.4f * Br : 0.2f + 0.3f * Br)) }, L.Radius);
		}
		const float Bump = D.M.Spring(StockBumpKey(C.Good), 0.0f, 7.0f, 0.5f);
		const bool bBump = FMath::Abs(Bump) > 0.0005f;
		if (bBump) { D.PushXf(FVector2f(0.0f, 0.0f), 1.0f + FMath::Clamp(Bump, -0.12f, 0.16f), FVector2f(Cr.X + Cr.W * 0.5f, Cr.Y + Cr.H * 0.5f), 1.0f); }
		D.Card(Cr);
		{
			// the chip's inside, drawn here so the number can flash (Chips draws the same layout)
			const float Pic = Hc * 0.74f, Pad = Hc * 0.2f, Gap = Hc * 0.14f;
			D.PictureOr(C.Picture, TEXT("goods"), FWbRect(X + Pad, Y + (Hc - Pic) * 0.5f, Pic, Pic));
			const FWbCol Ink = FWbCol::Mix(FWbCol::Mix(L.Ink, L.Neg, Warn), L.Accent, Flash);
			D.TextBox(X + Pad + Pic + Gap, Y, Hc, Text, FWbFont::W(700, L.FsStock), Ink);     // bold, as the mock-up's
			if (Warn > 0.0f) { D.Stroke(Cr, L.Neg.MulA(0.75f * Warn), L.Radius, 1.5f, false); }
			// a picture landed: a light crosses the chip and a ring leaves its picture
			const float Land = D.M.Shot(WbKey(TEXT("stock_land"), C.Good), 380.0f);
			D.Glint(Cr.Inset(2.0f), Land, 0.5f);
			D.Ripple(X + Pad + Pic * 0.5f, Y + Hc * 0.5f, Pic * 0.4f, Pic * 0.85f, Land, L.Accent);
			const float Opened = D.M.Shot(WbKey(TEXT("stock_open"), C.Good), 900.0f);
			D.Glint(Cr.Inset(2.0f), FMath::Clamp(Opened * 1.6f, 0.0f, 1.0f), 0.7f);
			D.Ripple(Cr.X + Cr.W * 0.5f, Cr.Y + Cr.H * 0.5f, Cr.H * 0.5f, Cr.H * 1.3f, Opened, L.Accent);
			D.Ripple(Cr.X + Cr.W * 0.5f, Cr.Y + Cr.H * 0.5f, Cr.H * 0.5f, Cr.H * 1.7f, FMath::Clamp((Opened - 0.2f) / 0.8f, 0.0f, 1.0f), FWbCol::Hex(0xE2A93B));
		}
		if (bBump) { D.PopXf(); }
		Panes.Add(Cr);
		// the hover shows how the good is made, in pictures (Recipe)
		Ctls.Add({ FName(*FString::Printf(TEXT("stock_%d"), C.Good)), Cr, false, true });
		if (Cr.Contains(MouseRef)) { RecipeGood = C.Good; RecipeAnchor = Cr; bRecipeBelow = true; }
		X += Cw + L.ChipGap;
	}
}

void FWbHud::NewsTray()
{
	const FWbLook& L = D.L;
	const TArray<FWbNews>& News = Game->Chain().News();
	const float Ds = L.Round;
	float Y = L.Margin;
	const int32 Max = 3;     // the context panel starts at y 300 (ui-panels)
	NewsRects.Reset();
	for (int32 i = 0; i < News.Num() && i < Max; ++i)
	{
		const FWbNews& N = News[i];
		if (N.Life <= 0.01f) { continue; }
		// ui-alive: an icon pops in, slides down as newer ones arrive above it, and leaves softly (the list takes it out)
		const float Ys = D.M.bOn ? D.M.To(WbKey(TEXT("news_y"), N.Id), Y, 38.0f) : Y;
		const FWbRect R(W - L.Margin - Ds, Ys, Ds, Ds);
		const FWbRect Rest(W - L.Margin - Ds, Y, Ds, Ds);     // where it rests: the click's place
		const FName Id(*FString::Printf(TEXT("news_go_%u"), N.Id));
		NewsRects.Add(N.Id, R);
		D.BeginArrive(WbKey(TEXT("news"), N.Id), R, EWbArrive::Pop);
		const EWbLook S = Hit(Id, Rest);     // the click's place is where it will rest, at once
		D.RoundPicture(R, N.Picture, S, N.bNew, NewsAlert(N.Kind) && N.bNew, FMath::Clamp(N.Life / 0.12f, 0.0f, 1.0f), NewsFallback(N.Kind));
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
	if (!N) { return; }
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
		D.TextBox(Bx, Y + 4.0f, 16.0f, Num, L.Number(L.FsNum - 1.0f), Dd.bDone ? L.Accent : L.Ink, Bw, 1.0f);
		// ui-alive: the bar eases to its value, a light runs along it when the deed advances, it flashes when it fills
		D.Progress(FWbRect(Bx, Y + 24.0f, Bw, L.ProgressH), Dd.Need > 0 ? float(Dd.Have) / float(Dd.Need) : 1.0f, 1.0f, WbKey(TEXT("goal_deed"), N->Index, i));
		const FWbRect RowR(Dx, Y, Dw, Row);
		GoalDeedRects.Add(RowR);
		const FName DeedId(*FString::Printf(TEXT("goal_deed_%d"), i));
		Ctls.Add({ DeedId, RowR, false, true });
		if (Dd.Good >= 0 && RowR.Contains(MouseRef)) { RecipeGood = Dd.Good; RecipeAnchor = R; bRecipeBelow = false; }     // how it is made
		else
		{
			Tip(DeedId, RowR, Dd.Text, FString());
			if (bHoverTip && HoverId == DeedId) { HoverRect = R; }     // above the card, not over the row above
		}
		Y += Row;
	}
	if (R.Contains(MouseRef) && !bHoverTip && RecipeGood < 0) { Tip(Id, R, N->Name, TEXT("H")); }
}

// ------------------------------------------------------------------------------------------------ round 2: show, don't tell

void FWbHud::Guide()
{
	// The first chain, one thing at a time, from a new map with nothing built to the first timber: a station by a camp
	// (the nearest camp marked in the world), the Works tool, a station by the sawmill (the sawmill marked), track,
	// a depot, a train bought in it (the depot marked). The first timber ends it for good on that map; after that only
	// "choose a node" pulses. Built from the chain's views; the track and depot counts from the core's facade.
	FWbChain& Ch = Game->Chain();
	GuidePulse = NAME_None;
	GuideTile = NAME_None;
	bGuideMark = false;
	GuideRings.Reset();
	if (Ch.IsSandbox() || !Game->InGame()) { return; }
	// 2b: the guide carries on through the age from game-age's view (FWbChain::Guide): the bar button to glow, the tile
	// in its tray, and at most two places ringed in the world. A step shown long with no answer goes quiet.
	const FWbGuide& Gd = Ch.Guide();
	if (!Gd.Step.IsNone())
	{
		if (Gd.bQuiet) { return; }
		GuidePulse = Gd.Button;
		GuideTile = Gd.Tile;
		for (const FWbGuideRing& Rg : Gd.Rings)
		{
			if (GuideRings.Num() >= 2) { break; }
			// a depot's ring stands while its panel is shut (the click that is wanted opens it)
			if (Rg.Kind == FName(TEXT("depot")) && Game->Panel == EWbPanel::Depot) { continue; }
			GuideRings.Add({ Rg.World, Rg.Tiles });
		}
		return;
	}
	if (Game->GetSeed() != GuideSeed) { GuideSeed = Game->GetSeed(); bChainDone = false; TrackRevision = ~0ull; }
	if (!bChainDone)
	{
		for (const FWbStockChip& C : Ch.Stock()) { const FWbGood* G = Ch.Good(C.Good); if (!C.bLocked && G && !G->bRaw && C.Count > 0) { bChainDone = true; } }
		for (const FWbNews& N : Ch.News()) { if (N.Kind == EWbNewsKind::FirstMade) { bChainDone = true; } }
	}
	if (bChainDone) { if (Ch.Pulse() == FName(TEXT("research_open"))) { GuidePulse = Ch.Pulse(); } return; }
	AWbCameraRig* Rig = Game->GetRig();
	AWbLand* Land = Game->GetLand();
	auto Ground = [&](const FIntRect& T) { const double Cx = (T.Min.X + T.Max.X) * 0.5, Cy = (T.Min.Y + T.Max.Y) * 0.5; return Wb::ToUE(Cx, Cy, Land ? Land->SurfaceLevel(Cx, Cy) : 0.0); };
	auto Mark = [&](const FIntRect& T) { GuideMarkAt = Ground(T); GuideMarkTiles = T; bGuideMark = true; GuideRings.Add({ GuideMarkAt, T }); };
	// the camp nearest the middle of the screen
	const FWbSite* Camp = nullptr; float Best = 1e30f;
	bool bCampServed = false, bWorks = false, bWorksServed = false;
	const FWbSite* Works = nullptr;
	for (const FWbSite& S : Ch.Sites())
	{
		if (S.Kind == EWbSiteKind::Camp)
		{
			bCampServed |= S.bServed;
			FVector2f P;
			const float Dd = Rig && Rig->Project(Ground(S.Tiles), P) ? FVector2f::DistSquared(P, Game->ViewSize * 0.5f) : 1e29f;
			if (Dd < Best) { Best = Dd; Camp = &S; }
		}
		if (S.Kind == EWbSiteKind::Works) { bWorks = true; bWorksServed |= S.bServed; if (!Works || !Works->bServed) { Works = &S; } }
	}
	if (!bCampServed) { GuidePulse = TEXT("tool_station"); if (Camp) { Mark(Camp->Tiles); } return; }
	if (!bWorks) { GuidePulse = TEXT("tool_works"); return; }
	if (!bWorksServed) { GuidePulse = TEXT("tool_station"); if (Works) { Mark(Works->Tiles); } return; }
	const wbg::Core& C = Game->Core();
	if (C.revision() != TrackRevision && Land)
	{
		// plain track laid (not platforms), counted when the map changes
		TrackRevision = C.revision();
		PlainTrack = 0;
		for (int32 Y = 0; Y < Land->MapH(); ++Y) { for (int32 X = 0; X < Land->MapW(); ++X) { const auto& T = C.tile(X, Y); PlainTrack += T.pieces != 0 && T.station == 0 ? 1 : 0; } }
	}
	const auto Depots = C.depots();
	if (Depots.empty() && PlainTrack < 3) { GuidePulse = TEXT("tool_track"); return; }
	if (Depots.empty()) { GuidePulse = TEXT("tool_depot"); return; }
	int32 Engines = 0;
	for (const wbg::TrainInfo& T : C.train_infos()) { Engines += T.has_engine ? 1 : 0; }
	if (Engines == 0)
	{
		// the depot: a click on it opens its panel, where the train is bought
		const auto& Dp = Depots[0];
		GuideMarkAt = Wb::ToUE(Dp.x + 0.5, Dp.y + 0.5, Dp.z);
		GuideMarkTiles = FIntRect(Dp.x, Dp.y, Dp.x + 1, Dp.y + 1);
		bGuideMark = Game->Panel != EWbPanel::Depot;
		if (bGuideMark) { GuideRings.Add({ GuideMarkAt, GuideMarkTiles }); }
	}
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
	FWbChain& Ch = Game->Chain();
	const FWbGood* G = Ch.Good(RecipeGood);
	if (!G) { return; }
	auto Wagon = [&](const FWbGood& In) -> FName
	{
		if (In.WagonPictures.Num() == 0) { return NAME_None; }
		// the loaded wagon's picture where the atlas has it, else the wagon, else the side picture
		const FString W0 = In.WagonPictures[0].ToString();
		for (const FString& Try : { TEXT("pic_") + W0 + TEXT("_loaded"), TEXT("pic_") + W0, W0 }) { if (FWbUiPictures::Get().Has(FName(*Try))) { return FName(*Try); } }
		return In.WagonPictures[0];
	};
	TArray<FName> Steps;
	TArray<bool> Plus;     // per step: joined to the one before by a plus (another input), not an arrow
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
	if (Steps.Num() < 2) { return; }
	const FWbLook& L = D.L;
	const float Ps = 46.0f, As = 18.0f, Gap = 6.0f, Pad = 10.0f;
	const float Wd = Pad * 2.0f + Steps.Num() * Ps + (Steps.Num() - 1) * (As + 2.0f * Gap), Ht = Ps + 2.0f * Pad - 4.0f;
	const float X = FMath::Clamp(RecipeAnchor.X, 8.0f, W - Wd - 8.0f);
	const float Y = bRecipeBelow ? RecipeAnchor.B() + 8.0f : RecipeAnchor.Y - 8.0f - Ht;
	const FWbRect R(X, Y, Wd, Ht);
	const FWbArrive Arrive(D, WbKey(TEXT("recipe"), RecipeGood, bRecipeBelow ? 1 : 0), R, bRecipeBelow ? EWbArrive::Drop : EWbArrive::Rise);     // ui-alive
	D.Card(R, -1.0f, true);
	D.Fill(R, L.CardSolid.WithA(0.5f), L.Radius);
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
