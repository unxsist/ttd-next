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
#include "WbGame.h"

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
	const double Wall = FPlatformTime::Seconds();
	float X = L.Margin;
	const float Y = L.Margin, Hc = L.ChipH;
	for (const FWbStockChip& C : Stock)
	{
		if (C.bLocked)
		{
			const FWbChipPart Part(C.Picture, FString());
			const float Cw = D.Chip(X, Y, Hc, Part, EWbChip::Card);
			const FWbRect Cr(X, Y, Cw, Hc);
			Panes.Add(Cr);
			FName NodePic;
			for (const FWbNode& N : Game->Chain().Nodes()) { if (N.Id == C.LockedBy) { NodePic = N.Picture; } }
			Tip(FName(*FString::Printf(TEXT("stock_lock_%d"), C.Good)), Cr, Game->Chain().Good(C.Good) ? Game->Chain().Good(C.Good)->Name : FString(), FString(), NodePic);
			HoverBelow(Cr);
			X += Cw + L.ChipGap;
			continue;
		}
		// the shown count rolls to the real one; a change flashes the number teal
		float& Shown = ShownStock.FindOrAdd(C.Good, float(C.Count));
		const float Target = float(C.Count);
		Shown = FMath::Abs(Target - Shown) < 0.5f ? Target : Shown + (Target - Shown) * FMath::Min(1.0f, Dt * 7.0f);
		const int64 Show = int64(FMath::RoundToDouble(Shown));
		const float Flash = FMath::Clamp(1.0f - float(Wall - C.ChangedAt) / 0.9f, 0.0f, 1.0f);
		const FString Text = FWbDraw::Num(Show);
		// the chip's width follows the real count, so it does not jitter while rolling
		const float Cw = Hc * 0.2f + Hc * 0.74f + Hc * 0.14f + D.TextW(FWbDraw::Num(C.Count), FWbFont::W(700, L.FsStock)) + Hc * 0.3f;
		const FWbRect Cr(X, Y, Cw, Hc);
		D.Card(Cr);
		{
			// the chip's inside, drawn here so the number can flash (Chips draws the same layout)
			const float Pic = Hc * 0.74f, Pad = Hc * 0.2f, Gap = Hc * 0.14f;
			D.PictureOr(C.Picture, TEXT("goods"), FWbRect(X + Pad, Y + (Hc - Pic) * 0.5f, Pic, Pic));
			const FWbCol Ink = FWbCol::Mix(L.Ink, L.Accent, Flash);
			D.TextBox(X + Pad + Pic + Gap, Y, Hc, Text, FWbFont::W(700, L.FsStock), Ink);     // bold, as the mock-up's
		}
		Panes.Add(Cr);
		const FWbGood* G = Game->Chain().Good(C.Good);
		Tip(FName(*FString::Printf(TEXT("stock_%d"), C.Good)), Cr, G ? G->Name : FString(), FString());
		HoverBelow(Cr);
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
	for (int32 i = 0; i < News.Num() && i < Max; ++i)
	{
		const FWbNews& N = News[i];
		const float A = FMath::Clamp(N.Life / 0.12f, 0.0f, 1.0f) * FMath::Clamp(float(FPlatformTime::Seconds() - N.PostedAt) / 0.25f, 0.0f, 1.0f);
		if (A <= 0.01f) { continue; }
		const FWbRect R(W - L.Margin - Ds, Y, Ds, Ds);
		const FName Id(*FString::Printf(TEXT("news_go_%u"), N.Id));
		const EWbLook S = Hit(Id, R);
		D.RoundPicture(R, N.Picture, S, N.bNew, NewsAlert(N.Kind) && N.bNew, A, NewsFallback(N.Kind));
		Panes.Add(R);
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
	const EWbLook S = Hit(Id, R);
	D.Card(R, -1.0f, S == EWbLook::Hover);
	Panes.Add(R);
	// the node's own picture (what it is about), dimmed with a padlock until the deeds are done; what it opens when the
	// atlas has no picture for the node
	const FName Pic = FWbUiPictures::Get().Has(N->Picture) || N->Opens.Num() == 0 ? N->Picture : N->Opens[0];
	const FWbRect Pr(R.X + 10.0f, R.Y + 10.0f, Pw - 20.0f, R.H - 20.0f);
	D.PictureOr(Pic, TEXT("diagram"), Pr, N->State != EWbNodeState::Open);
	if (N->State != EWbNodeState::Open) { D.Padlock(Pr.X + Pr.W * 0.55f, Pr.Y + Pr.H * 0.5f, 20.0f); }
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
		const FString Num = FWbDraw::Num(FMath::Min(Dd.Have, Dd.Need)) + TEXT(" / ") + FWbDraw::Num(Dd.Need);
		D.TextBox(Bx, Y + 4.0f, 16.0f, Num, L.Number(L.FsNum - 1.0f), Dd.bDone ? L.Accent : L.Ink, Bw, 1.0f);
		D.Progress(FWbRect(Bx, Y + 24.0f, Bw, L.ProgressH), Dd.Need > 0 ? float(Dd.Have) / float(Dd.Need) : 1.0f);
		const FWbRect RowR(Dx, Y, Dw, Row);
		const FName DeedId(*FString::Printf(TEXT("goal_deed_%d"), i));
		Tip(DeedId, RowR, Dd.Text, FString());
		if (bHoverTip && HoverId == DeedId) { HoverRect = R; }     // above the card, not over the row above
		Y += Row;
	}
	if (R.Contains(MouseRef) && !bHoverTip) { Tip(Id, R, N->Name, TEXT("H")); }
}
