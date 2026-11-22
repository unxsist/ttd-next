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

void FWbPanels::WorldChips()
{
	AWbCameraRig* Rig = Game->GetRig();
	if (!Rig) { return; }
	const float Zoom = ZoomFade(Rig);
	if (Zoom <= 0.02f) { return; }
	const FWbTools& T = Game->Tools();
	// placing a station or a works: the chips stay, they are what is being aimed at (playtest 2a, finding 3)
	const bool bAiming = T.GetTool() == EWbTool::Station || T.GetTool() == EWbTool::Works;
	const bool bTool = T.GetTool() != EWbTool::None && T.GetTool() != EWbTool::Pick && !bAiming;
	const bool bDrag = T.IsDragging();
	const float Lift = FWbTune::Get().F(TEXT("chips.lift_m"), 9.0f) * 100.0f;
	const float Ht = 24.0f;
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
		bool bUnder = false;
		for (const FWbRect& Pn : H.PrevPanes) { if (R.X < Pn.R() && R.R() > Pn.X && R.Y < Pn.B() && R.B() > Pn.Y) { bUnder = true; break; } }
		if (bUnder) { continue; }
		// out of the builder's way
		float A = Zoom;
		if (bDrag && !bAiming) { A *= 0.2f; }
		else if (bTool && R.Inset(-70.0f).Contains(H.MouseRef)) { A *= 0.25f; }
		if (A <= 0.02f) { continue; }
		D.PushXf(FVector2f(0, 0), 1.0f, FVector2f(0, 0), A);
		D.Shadow(R, FWbShadowLayer{ 0.0f, 1.0f, 4.0f, FWbCol(0.16f, 0.11f, 0.05f, 0.26f) }, 4.0f);
		D.Fill(R, D.L.Card.WithA(0.93f), 4.0f);
		D.Stroke(R, D.L.Edge, 4.0f);
		float X = R.X + 4.0f;
		X += Pic(S.Picture, FWbRect(X, R.Y + 3.0f, PicW(S.Picture, Ht - 2.0f), Ht - 2.0f), S.bServed || S.Kind == EWbSiteKind::Works ? 1.0f : 0.85f, true).W + 4.0f;
		for (const FWbGoodCount& G : S.Waiting) { X += Chip(X, R.Y + 4.0f, Ht - 4.0f, G.Picture, FString::FromInt(G.Count)) + 3.0f; }
		// a little stalk down to the place
		D.Lines({ FVector2f(P.X, R.B()), FVector2f(P.X, P.Y) }, D.L.Edge.WithA(0.5f), 1.0f);
		D.PopXf();
		// the name on hover (no click: the camp has no panel in this step)
		Hint(R, FName(*FString::Printf(TEXT("chip_%d_%u"), int32(S.Kind), S.Id)), S.Name);
	}
}
