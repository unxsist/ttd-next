// Step 2a (the notes of step 2a-first-chain section 3, "In the world"): a small chip anchored over each woodcutters' camp
// and works showing what waits there (the good's picture and a count). This is how the map says where goods are.
// Stations carry theirs beside their name sign (Ui/WbDock.cpp, Signs). The chips fade with the zoom, are not drawn
// under a pane, and step out of the way of building: faint near the pointer while a tool is in hand, faint everywhere
// while a drag is going.
#include "Ui/WbPanels.h"
#include "WbCamera.h"
#include "WbChain.h"
#include "WbGame.h"
#include "WbTools.h"
#include "WbTune.h"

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
		float Wd = 4.0f + PicW(S.Picture, Ht - 2.0f) + 4.0f;
		for (const FWbGoodCount& G : S.Waiting) { Wd += ChipW(G.Picture, FString::FromInt(G.Count), Ht - 4.0f) + 3.0f; }
		const uint64 Key = (uint64(S.Kind) << 40) | (uint64(S.Id) << 8) | S.Stall;
		const FMark Mk = MarkFor(S.Stall);
		if (!Mk.Line.IsEmpty()) { Wd += Ht + 2.0f; }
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
		D.Fill(R, D.L.Card.WithA(0.93f), 4.0f);
		D.Stroke(R, D.L.Edge, 4.0f);
		// a station being placed would reach it: the chip lights up in teal (playtest 2a, finding 3)
		if (S.bLit) { D.Fill(R, D.L.AccentWash, 4.0f); D.Stroke(R, D.L.Accent, 4.0f, 2.0f, false); }
		float X = R.X + 4.0f;
		X += Pic(S.Picture, FWbRect(X, R.Y + 3.0f, PicW(S.Picture, Ht - 2.0f), Ht - 2.0f), S.bServed || S.Kind == EWbSiteKind::Works ? 1.0f : 0.85f, true).W + 4.0f;
		for (const FWbGoodCount& G : S.Waiting) { X += Chip(X, R.Y + 4.0f, Ht - 4.0f, G.Picture, FString::FromInt(G.Count)) + 3.0f; }
		// why it is idle, as a mark on the chip's end
		if (!Mk.Line.IsEmpty()) { Mark(Mk, X + Ht * 0.5f, R.Y + R.H * 0.5f, Ht, Key, FName(*FString::Printf(TEXT("mark_%d_%u"), int32(S.Kind), S.Id))); }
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
			if (Ls == EWbLook::Hover || Ls == EWbLook::Active) { D.Stroke(R, D.L.Accent.MulA(Ls == EWbLook::Active ? 0.9f : 0.5f), 4.0f, 1.5f, false); }
		}
		if (Mk.Line.IsEmpty() || !FWbRect(X, R.Y, Ht, R.H).Contains(H.MouseRef)) { Hint(R, FName(*FString::Printf(TEXT("chip_%d_%u"), int32(S.Kind), S.Id)), S.Name); }
	}
}
