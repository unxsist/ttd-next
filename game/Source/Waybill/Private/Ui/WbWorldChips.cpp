// Step 2a (the notes of step 2a-first-chain section 3, "In the world"): a small chip anchored over each woodcutters' camp
// and works showing what waits there (the good's picture and a count). This is how the map says where goods are.
// Stations carry theirs beside their name sign (Ui/WbDock.cpp, Signs). The chips fade with the zoom, are not drawn
// under a pane, and step out of the way of building: faint near the pointer while a tool is in hand, faint everywhere
// while a drag is going.
// Step 2b (ui-age): the chips carry the age's goods as they come (coal, ore, iron: whatever waits at a place); a pit or
// mine whose node has not opened shows pale with a padlock (the node's picture on hover, a click shows it in the
// tree); a works short of one input carries that input's ghost as its mark; a train out of coal carries the fuel mark
// over the map; a town has a small chip under its name (houses, its growth, what it asks for and nobody brings).
#include "Ui/WbPanels.h"
#include "WbCamera.h"
#include "WbChain.h"
#include "WbGame.h"
#include "WbTools.h"
#include "WbTrains.h"
#include "WbTune.h"

extern FName GWbResearchFocus;     // Ui/WbResearchUi.cpp
extern double GWbResearchFocusAt;

float FWbPanels::ZoomFade(const AWbCameraRig* Rig)
{
	// full up to about 60 tiles across, gone by about 110 (tune: chips.fade_from, chips.fade_to)
	if (!Rig) { return 0.0f; }
	const float From = FWbTune::Get().F(TEXT("chips.fade_from"), 60.0f), To = FWbTune::Get().F(TEXT("chips.fade_to"), 110.0f);
	const float Across = float(Rig->TilesAcross());
	return 1.0f - FMath::SmoothStep(From, FMath::Max(From + 1.0f, To), Across);
}

// ---- round 3: why a place is idle (wb::Stall), as a small mark ----

namespace
{
	// how long each stall has been seen (real seconds), so the warm tone comes only when it has lasted; a stall not
	// drawn for a few frames starts again when it comes back
	struct FSeen { double Since = 0.0; uint64 Frame = 0; };
	TMap<uint64, FSeen> GStallSince;
	// the chips' own panes (a chip is clickable, so it is a pane): last frame's and this frame's, so a chip is not taken
	// for something covering it (it hid every other frame)
	TArray<FWbRect> GChipPanes, GChipPanesNow;
}

bool FWbPanels::UnderPane(const FWbRect& R) const
{
	for (const FWbRect& Pn : H.PrevPanes)
	{
		if (!(R.X < Pn.R() && R.R() > Pn.X && R.Y < Pn.B() && R.B() > Pn.Y)) { continue; }
		bool bChip = false;
		// last frame's chips: in GChipPanesNow until this frame's chips start, in GChipPanes after
		for (const TArray<FWbRect>* Set : { &GChipPanes, &GChipPanesNow }) { for (const FWbRect& C : *Set) { if (C.X == Pn.X && C.Y == Pn.Y && C.W == Pn.W && C.H == Pn.H) { bChip = true; break; } } }
		if (!bChip) { return true; }
	}
	return false;
}

FWbPanels::FMark FWbPanels::MarkFor(uint8 Stall)
{
	FMark M;
	switch (Stall)
	{
	case 1: M.Pic = TEXT("pic_station_small"); M.Sym = TEXT("plus"); M.Line = TEXT("No station in reach"); M.WarmAfter = -1.0f; break;     // an opening, never wrong
	case 2: M.Pic = TEXT("pic_trains"); M.Sym = TEXT("plus"); M.Line = TEXT("Full: no train takes it"); M.WarmAfter = 60.0f; break;
	case 3: M.Pic = TEXT("good_logs"); M.Sym = TEXT("arrow_right"); M.Line = TEXT("No logs come in"); M.bHollow = true; M.WarmAfter = 60.0f; break;
	case 4: M.Sym = TEXT("catchment"); M.Line = TEXT("Reaches nothing"); M.WarmAfter = 60.0f; break;
	case 5: M.Sym = TEXT("warning"); M.Line = TEXT("Nothing here fits its wagons"); M.WarmAfter = 30.0f; break;
	case 6: M.Sym = TEXT("waiting"); M.Line = TEXT("Waits its turn"); M.WarmAfter = -1.0f; break;
	default: break;
	}
	return M;
}

bool FWbPanels::Mark(const FMark& M, float Cx, float Cy, float Size, uint64 Key, FName TipId)
{
	if (M.Line.IsEmpty()) { return false; }
	const double Now = FPlatformTime::Seconds();
	FSeen& Seen = GStallSince.FindOrAdd(Key);
	if (Seen.Frame + 30 < GFrameCounter) { Seen.Since = Now; }
	Seen.Frame = GFrameCounter;
	const bool bWarm = M.WarmAfter >= 0.0f && Now - Seen.Since > M.WarmAfter;
	// a round badge on the chip's end: ivory with the picture, its symbol in a small disc at the lower right; warm
	// (the refusal tone, quietly) only when it has lasted
	const float Rr = Size * 0.5f;
	const FWbRect R(Cx - Rr, Cy - Rr, Size, Size);
	D.Shadow(R, FWbShadowLayer{ 0.0f, 1.0f, 3.0f, FWbCol(0.16f, 0.11f, 0.05f, 0.3f) }, Rr);
	D.Fill(R, bWarm ? FWbCol::Mix(D.L.CardSolid, D.L.Neg, 0.12f) : D.L.CardSolid, Rr);
	D.Stroke(R, bWarm ? D.L.Neg : D.L.Edge, Rr, bWarm ? 1.5f : 1.0f, !bWarm);
	if (!M.Pic.IsNone())
	{
		Pic(M.Pic, R.Inset(Size * 0.12f), M.bHollow ? 0.55f : 1.0f, false, M.bHollow);
		const float Sr = Size * 0.22f;
		const FWbRect Sd(R.R() - Sr * 2.0f + 2.0f, R.B() - Sr * 2.0f + 2.0f, Sr * 2.0f, Sr * 2.0f);
		D.Fill(Sd, bWarm ? D.L.Neg : D.L.Ink, Sr);
		BoldIcon(M.Sym, Sd.X + Sr * 0.3f, Sd.Y + Sr * 0.3f, Sr * 1.4f, FWbCol(1, 1, 1, 1));
	}
	else
	{
		const float Is = Size * 0.6f;
		BoldIcon(M.Sym, Cx - Is * 0.5f, Cy - Is * 0.5f, Is, bWarm ? D.L.Neg : D.L.Ink2);
	}
	if (!TipId.IsNone()) { Tip(TipId, R, M.Line, FString()); }
	return true;
}

void FWbPanels::ForgetStall(uint64 Key) { GStallSince.Remove(Key); }

void FWbPanels::WorldChips()
{
	AWbCameraRig* Rig = Game->GetRig();
	if (!Rig) { return; }
	GChipPanes = MoveTemp(GChipPanesNow);
	GChipPanesNow.Reset();
	const float Zoom = ZoomFade(Rig);
	if (Zoom <= 0.02f) { return; }
	const FWbTools& T = Game->Tools();
	// placing a station or a works: the chips stay, they are what is being aimed at (playtest 2a, finding 3)
	const bool bAiming = T.GetTool() == EWbTool::Station || T.GetTool() == EWbTool::Works;
	const bool bTool = T.GetTool() != EWbTool::None && T.GetTool() != EWbTool::Pick && !bAiming;
	const bool bDrag = T.IsDragging();
	const float Lift = FWbTune::Get().F(TEXT("chips.lift_m"), 9.0f) * 100.0f;
	const float Ht = 28.0f;     // round 3: a step larger, so a chip reads at the first view (40 tiles)
	for (const FWbSite& S : Game->Chain().Sites())
	{
		if (S.Kind == EWbSiteKind::Station) { continue; }     // on the station's sign
		FVector2f P;
		if (!Rig->Project(S.Anchor + FVector(0, 0, Lift), P)) { continue; }
		P /= H.Scale;
		// the chip: the place's picture small, then a chip per good waiting (a works with nothing yet shows its
		// picture alone, so it is still found)
		const FWbAgeSite Ag = WbAge::Site(Game->Chain(), S);
		// what the chip counts: a works' inputs in its yard (2b: the ironworks has two; the one it lacks reads in red),
		// a source's own pile; before the age's views: what waits
		const TArray<FWbGoodCount>& Shown = S.Kind == EWbSiteKind::Works ? (S.Inputs.Num() > 0 ? S.Inputs : S.Waiting) : (S.Outputs.Num() > 0 ? S.Outputs : S.Waiting);
		float Wd = 4.0f + PicW(S.Picture, Ht - 2.0f) + 4.0f;
		// step 3 (the plan, section 9): a works with two inputs shows one small well per input, side by side, each with
		// its fill; the one that lacks drawn empty with a red ring and its picture greyed, the other ticked
		const bool bWells = S.Kind == EWbSiteKind::Works && S.Inputs.Num() >= 2;
		if (Ag.bDormant) { Wd += 18.0f; }
		else if (bWells) { Wd += S.Inputs.Num() * (Ht + 2.0f); }
		else { for (const FWbGoodCount& G : Shown) { Wd += ChipW(G.Picture, FString::FromInt(G.Count), Ht - 4.0f) + 3.0f; } }
		const uint64 Key = (uint64(S.Kind) << 40) | (uint64(S.Id) << 8) | S.Stall;
		FMark Mk = Ag.bDormant ? FMark() : MarkFor(S.Stall);
		// a works standing for want of one input: that input's own picture, hollow, with the arrow
		if (!Ag.bDormant && Ag.MissingGood >= 0)
		{
			if (const FWbGood* Gd = Game->Chain().Good(Ag.MissingGood))
			{
				Mk = MarkFor(3);
				Mk.Pic = Gd->Picture;
				Mk.Line = NoInputLine(Gd->Id);
			}
		}
		if (!Mk.Line.IsEmpty()) { Wd += Ht + 2.0f; }
		// n5-first: a source says what takes its good (logs, an arrow, the sawmill), so a camp is never taken for a mill
		const FWbWorksKind* Taker = nullptr;
		int32 Becomes = -1;
		if (S.Kind == EWbSiteKind::Source && !Ag.bDormant && S.Outputs.Num() > 0)
		{
			for (const FWbWorksKind& K : Game->Chain().WorksKinds()) { if (!Taker && K.Takes.Contains(S.Outputs[0].Good)) { Taker = &K; Becomes = K.Makes.Num() ? K.Makes[0] : -1; } }
		}
		const float ArrowW = 13.0f;
		if (Taker) { Wd += ArrowW + 4.0f + PicW(Taker->Picture, Ht - 4.0f) + 3.0f; }
		FWbRect R(P.X - Wd * 0.5f, P.Y - Ht - 6.0f, Wd, Ht + 4.0f);
		// a station's sign beside it (a works by its station): the chip steps up above the sign
		for (int32 Pass = 0; Pass < 2; ++Pass)
		{
			for (const FWbHud::FSign& Sg : H.SignRects)
			{
				if (R.X < Sg.R.R() + 4.0f && R.R() > Sg.R.X - 4.0f && R.Y < Sg.R.B() + 4.0f && R.B() > Sg.R.Y - 4.0f) { R.Y = Sg.R.Y - R.H - 6.0f; }
			}
		}
		if (R.R() < 0 || R.X > H.W || R.B() < H.BarBottom || R.Y > H.H) { continue; }
		if (UnderPane(R)) { continue; }
		// out of the builder's way
		float A = Zoom;
		if (bDrag && !bAiming) { A *= 0.2f; }
		else if (bTool && R.Inset(-70.0f).Contains(H.MouseRef)) { A *= 0.25f; }
		if (A <= 0.02f) { continue; }
		D.PushXf(FVector2f(0, 0), 1.0f, FVector2f(0, 0), A);
		D.Shadow(R, FWbShadowLayer{ 0.0f, 1.0f, 4.0f, FWbCol(0.16f, 0.11f, 0.05f, 0.26f) }, 4.0f);
		D.Tag(R, D.L.Card.WithA(0.95f), D.L.Edge);     // ticket: a slip of card
		// a station being placed would reach it: the chip lights up in teal (playtest 2a, finding 3)
		if (S.bLit) { D.Fill(R.Inset(GWbTicket ? 1.0f : 0.0f), D.L.AccentWash, GWbTicket ? 0.0f : 4.0f); D.Stroke(R, D.L.Accent, GWbTicket ? 0.0f : 4.0f, 2.0f, false); }
		float X = R.X + 4.0f;
		X += Pic(S.Picture, FWbRect(X, R.Y + 3.0f, PicW(S.Picture, Ht - 2.0f), Ht - 2.0f), Ag.bDormant ? 0.7f : S.bServed || S.Kind == EWbSiteKind::Works ? 1.0f : 0.85f, true, Ag.bDormant).W + 4.0f;
		if (Ag.bDormant) { D.Padlock(X + 7.0f, R.Y + R.H * 0.5f, 15.0f); }
		else if (bWells)
		{
			for (const FWbGoodCount& G : S.Inputs)
			{
				const bool bLacks = S.Lacks.Contains(G.Good);
				const FWbRect Wr(X, R.Y + 3.0f, Ht - 2.0f, Ht - 2.0f);
				D.Fill(Wr, D.L.Well, 3.0f);
				const float Fill = G.Cap > 0 ? FMath::Clamp(float(G.Count) / float(G.Cap), 0.0f, 1.0f) : 0.0f;
				if (Fill > 0.0f) { D.Fill(FWbRect(Wr.X + 1.0f, Wr.B() - 1.0f - (Wr.H - 2.0f) * Fill, Wr.W - 2.0f, (Wr.H - 2.0f) * Fill), D.L.AccentWash.MulA(1.6f), 2.0f); }
				Pic(G.Picture, Wr.Inset(2.0f), bLacks ? 0.55f : 1.0f, true, bLacks);
				D.Stroke(Wr, bLacks ? D.L.Neg : D.L.Edge, 3.0f, bLacks ? 2.0f : 1.0f, false);
				if (!bLacks && G.Count > 0) { D.DoneMark(Wr.R() - 3.0f, Wr.Y + 3.0f, 5.5f); }
				X += Wr.W + 4.0f;
			}
		}
		else { for (const FWbGoodCount& G : Shown) { X += Chip(X, R.Y + 4.0f, Ht - 4.0f, G.Picture, FString::FromInt(G.Count), S.Kind == EWbSiteKind::Works && S.Lacks.Contains(G.Good)) + 3.0f; } }
		if (Taker)
		{
			D.IconBold(FName(TEXT("arrow_right")), X, R.Y + (R.H - ArrowW) * 0.5f, ArrowW, D.L.Ink2, 0.5f);
			X += ArrowW + 4.0f;
			X += Pic(Taker->Picture, FWbRect(X, R.Y + 4.0f, PicW(Taker->Picture, Ht - 4.0f), Ht - 4.0f), Taker->bLocked ? 0.55f : 0.9f, true, Taker->bLocked).W + 3.0f;
		}
		// why it is idle, as a mark on the chip's end
		const FWbRect MarkR(X, R.Y, Ht, R.H);
		if (!Mk.Line.IsEmpty()) { Mark(Mk, X + Ht * 0.5f, R.Y + R.H * 0.5f, Ht, Key, FName(*FString::Printf(TEXT("mark_%d_%u"), int32(S.Kind), S.Id))); }
		// step 3 round 2 (the newcomer's finding 6): a station placed lately that does not reach this works keeps the
		// mark ringed in red for a while
		if (S.Stall == 1 && !Mk.Line.IsEmpty() && FPlatformTime::Seconds() - H.ReachMissAt < 6.0 && H.ReachMissWorks == S.Id && H.ReachMissKind == uint8(S.Kind))
		{
			const float Bl = 0.5f + 0.5f * FMath::Sin(float(FPlatformTime::Seconds()) * 2.0f * PI / 0.9f);
			D.Stroke(MarkR.Inset(-2.0f - Bl * 2.0f), D.L.Neg.WithA(0.9f), Ht * 0.5f + 3.0f, 2.0f, false);
		}
		// step 3 (the plan, section 9): a clay pit nobody serves yet carries a small teal dot
		if ((S.KindId == TEXT("clay_pit") || S.KindId == TEXT("oil_well")) && !S.bServed) { D.NewDot(R.R() - 2.0f, R.Y + 2.0f, 4.5f); }
		// a little stalk down to the place
		D.Lines({ FVector2f(P.X, R.B()), FVector2f(P.X, P.Y) }, D.L.Edge.WithA(0.5f), 1.0f);
		D.PopXf();
		// a click opens its card (no tool in hand: then the chip is part of the interface); the name on hover
		if (!bTool && !bAiming && A > 0.5f)
		{
			const FName Id(*FString::Printf(TEXT("open_works_%u"), S.Id));
			const EWbLook Ls = H.Hit(Id, R, Game->Panel == EWbPanel::Works && Game->PanelId == S.Id, false);
			H.Panes.Add(R);
			GChipPanesNow.Add(R);
			if (Ls == EWbLook::Hover || Ls == EWbLook::Active) { D.Stroke(R, D.L.Accent.MulA(Ls == EWbLook::Active ? 0.9f : 0.5f), GWbTicket ? 0.0f : 4.0f, 1.5f, false); }
			// the + of "No station in reach" is a button of its own (registered after the chip: the later control wins): the Station tool, with the ghost if the guide has one
			if (S.Stall == 1 && !Mk.Line.IsEmpty())
			{
				const FName Bid(*FString::Printf(TEXT("badge_station_%u"), S.Id));
				const EWbLook Lb = H.Hit(Bid, MarkR, false, false);
				if (Lb == EWbLook::Hover || Lb == EWbLook::Active) { D.Stroke(MarkR.Inset(1.0f), D.L.Accent, Ht * 0.5f, 1.5f, false); }
			}
			// a dormant source: the hover names its node (WbDock's locked things do the same), so the tree opens on it
			if (Ag.bDormant && R.Contains(H.MouseRef)) { GWbResearchFocus = Ag.LockNode; }
		}
		if (Ag.bDormant) { H.Tip(FName(*FString::Printf(TEXT("chip_%d_%u"), int32(S.Kind), S.Id)), R, S.Name, FString(), Ag.LockPicture); }
		// (round 2: a source whose recipe row shows over its chip gives no name tag: it lay over the row's first picture,
		// and the row's first picture is the source itself)
		else if ((Mk.Line.IsEmpty() || !FWbRect(X, R.Y, Ht, R.H).Contains(H.MouseRef)) && !(Becomes >= 0 && R.Contains(H.MouseRef))) { Hint(R, FName(*FString::Printf(TEXT("chip_%d_%u"), int32(S.Kind), S.Id)), S.Name); }
		// n5-first: over a source's chip, the recipe row of what its good becomes (camp, log wagon, sawmill, timber)
		if (Becomes >= 0 && R.Contains(H.MouseRef)) { H.ChipRecipeGood = Becomes; H.ChipRecipeAnchor = R; }
	}
	// ---- step 2b: a train out of coal carries the fuel mark over the map (the selected train has it on its tag) ----
	if (AWbTrains* Trains = Game->GetTrains())
	{
		for (const wbg::TrainInfo& Ti : Game->Core().train_infos())
		{
			if (!Ti.has_engine || Ti.depot || (Game->Panel == EWbPanel::Train && Game->PanelId == Ti.id)) { continue; }
			if (!WbAge::Crawls(Game, Ti.id)) { continue; }
			FVector Wp;
			FVector2f P;
			if (!Trains->EnginePos(Ti.id, Wp) || !Rig->Project(Wp + FVector(0, 0, 900.0), P)) { continue; }
			P /= H.Scale;
			const float Sz = 32.0f;
			FWbRect R(P.X - Sz * 0.5f, P.Y - Sz - 4.0f, Sz, Sz);
			// standing at a station its mark would hide under the station's sign: it steps above the sign
			for (const FWbHud::FSign& Sg : H.SignRects)
			{
				if (R.X < Sg.R.R() + 2.0f && R.R() > Sg.R.X - 2.0f && R.Y < Sg.R.B() + 2.0f && R.B() > Sg.R.Y - 2.0f) { R.Y = Sg.R.Y - R.H - 5.0f; }
			}
			if (R.R() < 0 || R.X > H.W || R.B() < H.BarBottom || R.Y > H.H || UnderPane(R)) { continue; }
			D.PushXf(FVector2f(0, 0), 1.0f, FVector2f(0, 0), FMath::Max(Zoom, 0.6f) * (bDrag ? 0.3f : 1.0f));
			FuelMark(Ti.id, R.X + Sz * 0.5f, R.Y + Sz * 0.5f, Sz, NAME_None);
			D.Lines({ FVector2f(P.X, R.B()), FVector2f(P.X, P.Y) }, D.L.Neg.WithA(0.5f), 1.0f);
			D.PopXf();
			if (!bTool && !bAiming)
			{
				const FName Id(*FString::Printf(TEXT("open_train_%u"), Ti.id));
				H.Hit(Id, R, false, false);
				H.Panes.Add(R);
				GChipPanesNow.Add(R);
				Tip(Id, R, TEXT("Out of coal: it crawls"), FString());
			}
		}
	}
	// ---- step 2b: a town's chip under its name: houses, its growth as a small bar (it moves while the town is
	// served), and what it asks for that nobody brings as a ghost with a plus. A click opens the town's card. ----
	const float TownLift = FWbTune::Get().F(TEXT("town.label_lift_m"), 26.0f) * 100.0f;
	for (const FWbAgeTown& Tn : WbAge::Towns(Game))
	{
		FVector2f P;
		if (!Rig->Project(Tn.Anchor + FVector(0, 0, TownLift), P)) { continue; }
		P /= H.Scale;
		TArray<const FWbAgeWant*> Unmet;
		// 3d: on a demand map a town's goods are its ask (the ticket below); only passengers keep their mark here
		const bool bDemand = Game->Chain().IsDemand();
		const int32 Pax = Game->Chain().GoodIndex(TEXT("passengers"));
		for (const FWbAgeWant& Wn : Tn.Wants) { if (!Wn.bLocked && !Wn.bServed && (!bDemand || Wn.Good == Pax)) { Unmet.Add(&Wn); } }
		const FString Houses = FWbDraw::Num(Tn.Houses);
		const FWbFont Nf = D.L.Number(12.5f);
		const float Th = 24.0f, Bw = 44.0f;
		const float Wd = 8.0f + 15.0f + 4.0f + D.TextW(Houses, Nf) + 8.0f + Bw + 8.0f + Unmet.Num() * (Th + 2.0f);
		// under the name (the label is about 30 px tall at this lift)
		const FWbRect R(P.X - Wd * 0.5f, P.Y + 20.0f, Wd, Th);
		if (R.R() < 0 || R.X > H.W || R.B() < H.BarBottom || R.Y > H.H || UnderPane(R)) { continue; }
		float A = Zoom;
		if (bDrag) { A *= 0.2f; }
		else if ((bTool || bAiming) && R.Inset(-70.0f).Contains(H.MouseRef)) { A *= 0.25f; }
		if (A <= 0.02f) { continue; }
		const bool bOpen = Game->Panel == EWbPanel::Town && Game->PanelId == Tn.Id;
		D.PushXf(FVector2f(0, 0), 1.0f, FVector2f(0, 0), A);
		D.Shadow(R, FWbShadowLayer{ 0.0f, 1.0f, 4.0f, FWbCol(0.16f, 0.11f, 0.05f, 0.26f) }, Th * 0.5f);
		if (GWbTicket) { D.Tag(R, D.L.Card.WithA(0.95f), bOpen ? D.L.Accent : D.L.Edge); }     // ticket: a slip of card
		else
		{
			D.Fill(R, D.L.Card.WithA(0.93f), Th * 0.5f);
			D.Stroke(R, bOpen ? D.L.Accent : D.L.Edge, Th * 0.5f, bOpen ? 1.5f : 1.0f, !bOpen);
		}
		float X = R.X + 8.0f;
		BoldIcon(TEXT("home"), X, R.Y + 4.5f, 15.0f, D.L.Ink2);
		X += 19.0f;
		X += D.TextBox(X, R.Y, Th, Houses, Nf, D.L.Ink) + 8.0f;
		// growth toward the next size; the light runs while it is served
		{
			const float Fr = Tn.NextAt <= 0 && Tn.Size >= 3 ? 1.0f : FMath::Clamp(Tn.TierProgress, 0.0f, 1.0f);
			const FWbRect Br(X, R.Y + (Th - 6.0f) * 0.5f, Bw, 6.0f);
			const float Rb = GWbTicket ? 0.0f : 3.0f;     // ticket: a ruled track, square
			D.Fill(Br, D.L.Trough, Rb);
			if (GWbTicket) { D.Stroke(Br, D.L.Rule.WithA(0.45f), 0.0f, 1.0f); }
			const float Fw = FMath::Max(6.0f, Br.W * Fr);
			D.Fill(GWbTicket ? FWbRect(Br.X + 1.5f, Br.Y + 1.5f, FMath::Max(1.0f, Fw - 3.0f), 3.0f) : FWbRect(Br.X, Br.Y, Fw, 6.0f), Tn.bGrowing ? D.L.Accent : D.L.Accent.MulA(0.55f), Rb);
			if (Tn.bGrowing)
			{
				const float Ph = FMath::Fmod(float(H.Now) * (0.35f + 0.25f * Tn.Pace), 1.0f);
				D.PushClip(FWbRect(Br.X, Br.Y, Fw, 6.0f));
				D.Fill(FWbRect(Br.X + (Fw + 16.0f) * Ph - 16.0f, Br.Y, 16.0f, 6.0f), FWbCol(1, 1, 1, 0.45f), 3.0f);
				D.PopClip();
			}
			X += Bw + 8.0f;
		}
		for (int32 i = 0; i < Unmet.Num(); ++i)
		{
			FMark Mk;
			Mk.Pic = Unmet[i]->Picture; Mk.Sym = TEXT("plus"); Mk.bHollow = true; Mk.WarmAfter = 90.0f;
			Mk.Line = TEXT("Nobody brings it");
			Mark(Mk, X + Th * 0.5f - 2.0f, R.Y + Th * 0.5f, Th, (uint64(9) << 40) | (uint64(Tn.Id) << 8) | uint64(i), FName(*FString::Printf(TEXT("town_mark_%u_%d"), Tn.Id, i)));
			X += Th + 2.0f;
		}
		D.PopXf();
		if (!bTool && !bAiming && A > 0.5f)
		{
			const FName Id(*FString::Printf(TEXT("open_town_%u"), Tn.Id));
			const EWbLook Ls = H.Hit(Id, R, bOpen, false);
			H.Panes.Add(R);
			GChipPanesNow.Add(R);
			if (Ls == EWbLook::Hover) { D.Stroke(R, D.L.Accent.MulA(0.5f), GWbTicket ? 0.0f : Th * 0.5f, 1.5f, false); }
			if (Unmet.Num() == 0 || !FWbRect(X - Unmet.Num() * (Th + 2.0f), R.Y, Unmet.Num() * (Th + 2.0f), Th).Contains(H.MouseRef)) { Tip(Id, R, Tn.Name, FString()); }
		}
		if (bDemand) { AskTicket(Tn, R, A, !bTool && !bAiming && A > 0.5f); }
	}
}

FWbRect FWbPanels::AskTicket(const FWbAgeTown& Tn, const FWbRect& Chip, float Alpha, bool bInteract)
{
	// 3d (the notes of step 3d-demand, variant A; docs/rules/28-demand.md): under the town's chip, a slip of ticket card
	// with the asked good's picture, one box per wagon-load (inked as loads come), an arrow and the gift (the houses'
	// picture and "+6"). The same layout for every town, so two neighbours compare at a glance. States: open;
	// invitation (no station yet: dimmed); waits (at its room: the stamp's red edge); met (the ink stamp over the boxes
	// until the next ask opens a game minute later); blocked (no plot or street left to build its gift: the boxes pale
	// and a padlock in place of the arrow; the core's builder adds a blocked town opening no ask, this is its place).
	const FWbChain& Ch = Game->Chain();
	const FWbAsk* Ask = Ch.AskOfTown(Tn.Id);
	const FWbAskMet* Met = Ask ? nullptr : Ch.MetOf(Tn.Id);
	// round two (s3d-core-b): a town a station serves with no room for its next gift opens no new ask: its ticket says
	// so plainly (the building site greyed and a padlock; never red: the player owes nothing), with or without an ask
	const bool bHemmed = (Ask && Ask->hemmed_in) || (Tn.bHemmedIn && Tn.Stations.Num() > 0);
	if (!Ask && !Met && !bHemmed) { return FWbRect(); }
	enum class EState : uint8 { Open, Invitation, Waits, Met, Blocked };
	EState St = EState::Open;
	if (bHemmed && (!Ask || !Ask->invitation)) { St = EState::Blocked; }
	else if (Met) { St = EState::Met; }
	else if (Ask->invitation) { St = EState::Invitation; }
	else if (Ask->waits || Tn.bWaits) { St = EState::Waits; }
	if (!Ask && !Met)
	{
		// hemmed in between asks: only the mark (the site greyed, the padlock), the same height as a ticket
		const float Th0 = 26.0f, Ps = 22.0f;
		FWbRect R0(Chip.X + Chip.W * 0.5f - 30.0f, Chip.B() + 3.0f, 60.0f, Th0);
		if (R0.R() < 0 || R0.X > H.W || R0.B() < H.BarBottom || R0.Y > H.H || UnderPane(R0)) { return FWbRect(); }
		D.PushXf(FVector2f(0, 0), 1.0f, FVector2f(0, 0), Alpha);
		D.Tag(R0, D.L.Card.WithA(0.95f), D.L.Edge);
		D.Picture(TEXT("pic_site"), FWbRect(R0.X + 6.0f, R0.Y + 2.0f, Ps, Ps), FWbCol(1, 1, 1, 1), true);
		D.Padlock(R0.R() - 16.0f, R0.Y + Th0 * 0.5f, 12.0f);
		D.PopXf();
		if (bInteract)
		{
			const FName Id(*FString::Printf(TEXT("open_town_%u_ask"), Tn.Id));
			H.Hit(Id, R0, false, false);
			H.Panes.Add(R0);
			GChipPanesNow.Add(R0);
			Tip(Id, R0, FString::Printf(TEXT("%s has no land left to build on"), *Tn.Name), FString());
		}
		return R0;
	}
	const int32 Good = Ask ? int32(Ask->good) : Met->Good;
	const int32 Amount = Ask ? Ask->amount : Met->Amount;
	const int32 Come = Ask ? Ask->come : Met->Amount;
	const int32 Gift = Ask ? Ask->gift : Met->Gift;
	const FWbGood* Gd = Ch.Good(Good);
	if (!Gd || Amount <= 0) { return FWbRect(); }
	const int32 Load = FMath::Max(1, Ch.WagonLoad(Good));
	const int32 Boxes = FMath::Clamp((Amount + Load - 1) / Load, 1, 12);
	// the size: small and calm at the usual distance (about 40 tiles across at 3440 x 1440)
	const float Th = 26.0f, Pic = 22.0f, Bw = 7.0f, Bh = 11.0f, Bg = 2.0f, Pad = 5.0f;
	const FWbFont Nf = D.L.Number(12.5f);
	const FString GiftText = FString::Printf(TEXT("+%d"), Gift);
	const float BoxesW = Boxes * Bw + (Boxes - 1) * Bg;
	const float Wd = Pad + Pic + 5.0f + BoxesW + 6.0f + 9.0f + 6.0f + Pic + 2.0f + D.TextW(GiftText, Nf) + Pad;
	FWbRect R(Chip.X + Chip.W * 0.5f - Wd * 0.5f, Chip.B() + 3.0f, Wd, Th);
	// out of the way of a station's sign: below it (the signs stay readable; a ticket never covers one)
	for (int32 Tries = 0; Tries < 3; ++Tries)
	{
		bool bMoved = false;
		for (const FWbHud::FSign& Sg : H.SignRects)
		{
			if (R.X < Sg.R.R() + 2.0f && R.R() > Sg.R.X - 2.0f && R.Y < Sg.R.B() + 2.0f && R.B() > Sg.R.Y - 2.0f) { R.Y = Sg.R.B() + 3.0f; bMoved = true; }
		}
		if (!bMoved) { break; }
	}
	if (R.R() < 0 || R.X > H.W || R.B() < H.BarBottom || R.Y > H.H || UnderPane(R)) { return FWbRect(); }
	float A = Alpha * (St == EState::Invitation ? 0.78f : 1.0f);
	if (A <= 0.02f) { return FWbRect(); }
	const bool bOpen = Game->Panel == EWbPanel::Town && Game->PanelId == Tn.Id;
	D.PushXf(FVector2f(0, 0), 1.0f, FVector2f(0, 0), A);
	D.Shadow(R, FWbShadowLayer{ 0.0f, 1.0f, 4.0f, FWbCol(0.16f, 0.11f, 0.05f, St == EState::Invitation ? 0.14f : 0.26f) }, 3.0f);
	const FWbCol Edge = St == EState::Waits ? D.L.Stamp : bOpen ? D.L.Accent : D.L.Edge;
	D.Tag(R, D.L.Card.WithA(0.95f), Edge);
	if (St == EState::Waits) { D.Stroke(R.Inset(0.5f), D.L.Stamp, 0.0f, 1.6f, false); }     // the red edge: the town waits at its room
	float X = R.X + Pad;
	const float Cy = R.Y + Th * 0.5f;
	D.Picture(Gd->Picture, FWbRect(X, Cy - Pic * 0.5f, Pic, Pic), FWbCol(1, 1, 1, 1), St == EState::Blocked);
	X += Pic + 5.0f;
	// the boxes: one per wagon-load; a full load inked, the load on its way a part
	const float Bx0 = X;
	for (int32 i = 0; i < Boxes; ++i)
	{
		const FWbRect Bx(X, Cy - Bh * 0.5f, Bw, Bh);
		const float Fill = FMath::Clamp(float(Come - i * Load) / float(Load), 0.0f, 1.0f);
		const FWbCol Ink = St == EState::Blocked ? D.L.Ink3 : D.L.Rule;
		D.Stroke(Bx, Ink.WithA(0.55f), 0.0f, 1.0f, false);
		if (Fill > 0.0f) { D.Fill(FWbRect(Bx.X + 1.0f, Bx.B() - 1.0f - (Bh - 2.0f) * Fill, Bw - 2.0f, (Bh - 2.0f) * Fill), Ink.WithA(0.92f), 0.0f); }
		X += Bw + Bg;
	}
	X += 6.0f - Bg;
	if (St == EState::Met)
	{
		// met: the ink stamp over the boxes (the finished thing, never red)
		D.Stamp(Bx0 + BoxesW * 0.5f, Cy, FMath::Min(22.0f, BoxesW + 4.0f), 0.8f);
	}
	if (St == EState::Blocked) { D.Padlock(X + 4.5f, Cy, 10.0f); }
	else { D.IconBold(TEXT("arrow_right"), X, Cy - 4.5f, 9.0f, St == EState::Waits ? D.L.Stamp : D.L.Ink2, 0.5f); }
	X += 9.0f + 6.0f;
	// the gift: the houses' picture and "+6"
	D.Picture(TEXT("pic_site"), FWbRect(X, Cy - Pic * 0.5f, Pic, Pic), FWbCol(1, 1, 1, 1), St == EState::Blocked);     // the houses it builds (the village pictures go flat this small)
	X += Pic + 2.0f;
	D.TextBox(X, R.Y, Th, GiftText, Nf, St == EState::Blocked ? D.L.Ink3 : D.L.Ink, R.R() - X, 0.0f);
	D.PopXf();
	if (bInteract)
	{
		// a click opens the town's card (the same as its chip); the hover says it in words
		const FName Id(*FString::Printf(TEXT("open_town_%u_ask"), Tn.Id));
		const EWbLook Ls = H.Hit(Id, R, bOpen, false);
		H.Panes.Add(R);
		GChipPanesNow.Add(R);
		if (Ls == EWbLook::Hover) { D.Stroke(R, D.L.Accent.MulA(0.5f), 0.0f, 1.5f, false); }
		const FString Line = St == EState::Met ? FString::Printf(TEXT("%s has its %s"), *Tn.Name, *Gd->Name.ToLower())
			: St == EState::Invitation ? FString::Printf(TEXT("%s asks for %d %s: it has no station yet"), *Tn.Name, Amount, *Gd->Name.ToLower())
			: St == EState::Waits ? FString::Printf(TEXT("%s has stopped growing: it waits for %s"), *Tn.Name, *Gd->Name.ToLower())
			: St == EState::Blocked ? FString::Printf(TEXT("%s has no land left to build on"), *Tn.Name)
			: FString::Printf(TEXT("%s asks for %d %s"), *Tn.Name, Amount, *Gd->Name.ToLower());
		Tip(Id, R, Line, FString());
	}
	return R;
}
