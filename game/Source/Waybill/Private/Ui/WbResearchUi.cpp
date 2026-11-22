// Step 2a (the notes of step 2a-first-chain section 3, "The tree"): the research tree, a screen over the game opened from
// the bar and from the goal card (research_open; research_close or Esc closes it). Each node is a tile in the mock-up's
// style: its picture large (full colour when it can be worked on), what it opens as a row of small pictures, each deed
// as its picture, a bar and numbers. The node being worked on has a teal edge, a teal band and a stopwatch badge; an
// opened node a teal tick; a "later" node is pale with a padlock but keeps its picture. Lines between nodes are a path
// (teal from an opened node). Across the top the road of the six ages: the current one marked with its engine, the five
// later ones small locked steps. No sentence anywhere. The card fits its content; the wheel scrolls it sideways once
// the ages run wider than the screen.
#include "Ui/WbPanels.h"
#include "Ui/WbUiLang.h"
#include "WbChain.h"
#include "WbGame.h"

namespace
{
	const float NodeW = 236.0f, NodeH = 288.0f, ColGap = 76.0f, RowGap = 16.0f, Pad = 28.0f, HeadH = 74.0f;
	const TCHAR* Roman[] = { TEXT("I"), TEXT("II"), TEXT("III"), TEXT("IV"), TEXT("V"), TEXT("VI") };
}

// The tree scrolls sideways with the wheel once the ages run wider than the card (one HUD: file-level values).
float GWbResearchScroll = 0.0f;
// A locked thing's hover names the node that opens it; a click there opens the tree with that node lit (WbDock.cpp).
FName GWbResearchFocus;
double GWbResearchFocusAt = -1e9;

void FWbPanels::Research()
{
	const FWbChain& Ch = Game->Chain();
	const TArray<FWbNode>& Nodes = Ch.Nodes();
	// the world stays in view, quieter: a scrim over it, the bar left free below (its research button closes)
	const float BarTop = H.H - (D.L.BarBottom + D.L.BarBtn + 2.0f * D.L.BarPad + 18.0f);
	const FWbRect Screen(0.0f, 0.0f, H.W, BarTop);
	D.Fill(Screen, D.L.Scrim);
	H.Panes.Add(Screen);
	// the tree's extent from the nodes' cells; the card fits it
	int32 Cols = 1, Rows = 1;
	for (const FWbNode& N : Nodes) { Cols = FMath::Max(Cols, N.Cell.X + 1); Rows = FMath::Max(Rows, N.Cell.Y + 1); }
	const float TreeW = Cols * NodeW + (Cols - 1) * ColGap, TreeH = Rows * NodeH + (Rows - 1) * RowGap;
	const float CardW = FMath::Min(H.W - 2 * 60.0f, FMath::Max(TreeW, 620.0f) + 2 * Pad);
	const float CardH = FMath::Min(BarTop - 2 * 16.0f, HeadH + TreeH + Pad);
	const FWbRect Cr((H.W - CardW) * 0.5f, FMath::Max(16.0f, (BarTop - CardH) * 0.5f), CardW, CardH);
	D.Card(Cr, -1.0f, true);
	// a solid, slightly deeper ground than a panel's card (the world does not show through a whole screen of it), so
	// the node tiles stand off it
	D.Fill(Cr.Inset(1.0f), D.L.CardSolid, D.L.Radius - 1.0f);
	D.FillR(FWbRect(Cr.X + 1.0f, Cr.Y + HeadH - 8.0f, Cr.W - 2.0f, Cr.H - HeadH + 7.0f), D.L.WellPress.MulA(0.55f), FVector4f(0.0f, 0.0f, D.L.Radius - 1.0f, D.L.Radius - 1.0f));

	// ---- the road of the ages ----
	{
		const float Ry = Cr.Y + 18.0f;
		// the current age: its engine and its numeral on a teal-edged plate
		const FWbRect Now(Cr.X + Pad, Ry, 150.0f, 44.0f);
		D.Fill(Now, D.L.AccentWash, 22.0f);
		D.Stroke(Now, D.L.Accent, 22.0f, 2.0f, false);
		Pic(TEXT("side_veh_tank_engine"), FWbRect(Now.X + 14.0f, Now.Y + 5.0f, 72.0f, 34.0f));
		D.TextBox(Now.X + 92.0f, Now.Y, Now.H, Roman[0], D.L.Number(22.0f), D.L.Accent);
		Tip(TEXT("age_0"), Now, FString::Printf(TEXT("Age %s"), Roman[0]), FString());
		// the road on to the five later ages, small locked steps, the last one the farthest
		const float Rx0 = Now.R() + 10.0f, Rx1 = Cr.R() - Pad - 66.0f;
		const float Step = (Rx1 - Rx0) / 5.0f, Cy = Now.Y + Now.H * 0.5f;
		D.Fill(FWbRect(Rx0, Cy - 1.5f, Rx1 - Rx0 + 18.0f, 3.0f), D.L.Divider, 1.5f);
		for (int32 A = 1; A < 6; ++A)
		{
			const float Cx = Rx0 + Step * A;
			const float Rr = 17.0f;
			const FWbRect Sr(Cx - Rr, Cy - Rr, 2 * Rr, 2 * Rr);
			D.Fill(Sr, D.L.CardSolid, Rr);
			D.Stroke(Sr, D.L.Edge, Rr, 1.5f, false);
			D.TextBox(Sr.X, Sr.Y, Sr.H, Roman[A], D.L.Number(13.5f), D.L.Ink3, Sr.W, 0.5f);
			D.Padlock(Sr.R() - 3.0f, Sr.Y + 3.0f, 13.0f);
			Tip(FName(*FString::Printf(TEXT("age_%d"), A)), Sr, FString::Printf(TEXT("Age %s"), Roman[A]), FString());
		}
		Round(FName(TEXT("research_close")), Cr.R() - 26.0f, Cr.Y + 26.0f, 14.0f, TEXT("close"), false, true, TEXT("Close"), TEXT("Esc"));
	}

	// ---- the nodes ----
	const float Room = Cr.W - 2 * Pad;
	const double NowS = FPlatformTime::Seconds();
	const bool bFocus = NowS - GWbResearchFocusAt < 4.0;
	auto Base = [&](const FWbNode& N) { return FVector2f(N.Cell.X * (NodeW + ColGap), N.Cell.Y * (NodeH + RowGap)); };
	if (bFocus)
	{
		// a locked thing was clicked: its node into view
		for (const FWbNode& N : Nodes) { if (N.Id == GWbResearchFocus) { GWbResearchScroll = Base(N).X + NodeW * 0.5f - Room * 0.5f; } }
	}
	GWbResearchScroll = FMath::Clamp(GWbResearchScroll, 0.0f, FMath::Max(0.0f, TreeW - Room));
	const float Ox = Cr.X + Pad + FMath::Max(0.0f, (Room - TreeW) * 0.5f) - GWbResearchScroll, Oy = Cr.Y + HeadH;
	auto NodeRect = [&](const FWbNode& N) { const FVector2f B = Base(N); return FWbRect(Ox + B.X, Oy + B.Y, NodeW, NodeH); };
	D.PushClip(Cr.Inset(2.0f));
	// the paths first, under the tiles: from the right edge of a node to the left edge of the one after it
	for (const FWbNode& N : Nodes)
	{
		const FWbRect B = NodeRect(N);
		for (int32 Ai : N.After)
		{
			if (!Nodes.IsValidIndex(Ai)) { continue; }
			const FWbRect A = NodeRect(Nodes[Ai]);
			const FVector2f P0(A.R(), A.Y + A.H * 0.5f), P3(B.X, B.Y + B.H * 0.5f);
			const float Mx = (P0.X + P3.X) * 0.5f;
			const bool bLit = Nodes[Ai].State == EWbNodeState::Open;
			const FWbCol C = bLit ? D.L.Accent : D.L.Ink3.MulA(0.75f);
			D.Lines({ P0, FVector2f(Mx, P0.Y), FVector2f(Mx, P3.Y), P3 }, C, 3.0f);
			D.Fill(FWbRect(P0.X - 4.0f, P0.Y - 4.0f, 8.0f, 8.0f), C, 4.0f);
			// an arrowhead where the path enters the next node
			D.Lines({ FVector2f(P3.X - 8.0f, P3.Y - 6.0f), FVector2f(P3.X - 1.0f, P3.Y), FVector2f(P3.X - 8.0f, P3.Y + 6.0f) }, C, 3.0f);
		}
	}
	for (const FWbNode& N : Nodes)
	{
		FWbRect R = NodeRect(N);
		// a later node holds only its picture, name and what it opens: its tile is that tall, in the middle of its row
		if (N.State == EWbNodeState::Later)
		{
			const float Lh = 12.0f + 112.0f + 32.0f + (N.Opens.Num() > 0 ? 50.0f : 0.0f) + 6.0f;
			R = FWbRect(R.X, R.Y + (R.H - Lh) * 0.5f, R.W, Lh);
		}
		const bool bOpen = N.State == EWbNodeState::Open, bSel = N.State == EWbNodeState::Selected, bLater = N.State == EWbNodeState::Later;
		const FName Id(*FString::Printf(TEXT("research_select_%d"), N.Index));
		// a Ready or Selected node takes the click; an open or later one does not
		const bool bClick = N.State == EWbNodeState::Ready || bSel;
		const EWbLook S = bClick ? Hit(Id, R, bSel, true) : EWbLook::Normal;
		const bool bHover = S == EWbLook::Hover || S == EWbLook::Pressed;
		// a short glow when it has just opened, or when a locked thing's click brought it here
		const double Since = NowS - N.OpenedAt;
		float Glow = bOpen && Since < 4.0 ? float(1.0 - Since / 4.0) : 0.0f;
		const bool bFocused = bFocus && N.Id == GWbResearchFocus;
		if (bFocused) { Glow = 1.0f; }
		if (Glow > 0.0f) { for (const FWbShadowLayer& L : D.L.PulseGlow) { FWbShadowLayer G = L; G.C = G.C.MulA(Glow); D.Shadow(R.Inset(-4.0f), G, D.L.Radius + 4.0f); } }
		// the tile
		for (const FWbShadowLayer& L : (bSel || bHover) ? D.L.ShadowLift : D.L.Shadow) { D.Shadow(R, L, D.L.Radius); }
		D.Fill(R, bLater ? D.L.Card : bHover ? D.L.WellHover : D.L.CardSolid, D.L.Radius);
		if (bOpen) { D.Fill(R, D.L.AccentWash.MulA(0.6f), D.L.Radius); }
		if (bSel)
		{
			D.FillR(FWbRect(R.X, R.Y, R.W, 7.0f), D.L.Accent, FVector4f(D.L.Radius, D.L.Radius, 0.0f, 0.0f));
			D.Stroke(R, D.L.Accent, D.L.Radius, 3.0f, false);
		}
		else { D.Stroke(R, bOpen ? D.L.Accent.MulA(0.6f) : D.L.Edge, D.L.Radius, 1.0f); }
		// the picture, large; pale with a padlock while later
		const FWbRect Pr(R.X + 12.0f, R.Y + 12.0f, R.W - 24.0f, 112.0f);
		Pic(N.Picture, Pr, 1.0f, false, bLater);
		if (bLater) { D.Padlock(Pr.X + Pr.W * 0.5f, Pr.Y + Pr.H * 0.5f, 30.0f); }
		// the state badge: working on it (a stopwatch) or done (a tick), teal, in the top corner
		if (bSel || bOpen)
		{
			const FWbRect Bd(R.R() - 40.0f, R.Y + 14.0f, 28.0f, 28.0f);
			D.Fill(Bd, D.L.Accent, 14.0f);
			BoldIcon(bOpen ? FName(TEXT("check")) : FName(TEXT("time")), Bd.X + 5.0f, Bd.Y + 5.0f, 18.0f, FWbCol(1, 1, 1, 1));
		}
		// its name
		D.TextBox(R.X, Pr.B() + 4.0f, 22.0f, N.Name, F(700, 15.0f), bLater ? D.L.Ink3 : D.L.Ink, R.W, 0.5f);
		float Y = Pr.B() + 32.0f;
		// what it opens, small pictures in wells
		if (N.Opens.Num() > 0)
		{
			const float Ps = 40.0f, G = 6.0f;
			const int32 Np = FMath::Min(N.Opens.Num(), 5);
			float Px = R.X + (R.W - (Np * Ps + (Np - 1) * G)) * 0.5f;
			for (int32 i = 0; i < Np; ++i)
			{
				const FWbRect Or(Px, Y, Ps, Ps);
				D.Fill(Or, D.L.Well, D.L.RadiusWell);
				D.Stroke(Or, D.L.Edge, D.L.RadiusWell);
				Pic(N.Opens[i], Or.Inset(3.0f), 1.0f, false, bLater);
				Px += Ps + G;
			}
			Y += Ps + 10.0f;
		}
		// the deeds: picture, bar, numbers
		if (!bLater && N.Deeds.Num() > 0)
		{
			D.Fill(FWbRect(R.X + 14.0f, Y - 4.0f, R.W - 28.0f, 1.0f), D.L.Divider);
			Y += 4.0f;
			for (int32 Di = 0; Di < N.Deeds.Num() && Di < 3; ++Di)
			{
				const FWbDeed& Dd = N.Deeds[Di];
				const float Dh = 26.0f;
				Pic(Dd.Picture, FWbRect(R.X + 14.0f, Y, Dh, Dh));
				const bool bDone = bOpen || Dd.bDone;
				const FString Nums = bDone ? FWbDraw::Num(Dd.Need) : FString::Printf(TEXT("%s / %s"), *FWbDraw::Num(Dd.Have), *FWbDraw::Num(Dd.Need));
				const FWbFont Nf = D.L.Number(13.5f);
				const float Nw = D.TextW(Nums, Nf) + (bDone ? 20.0f : 0.0f);
				const float Bx = R.X + 14.0f + Dh + 8.0f, Bw = R.W - 28.0f - Dh - 8.0f - Nw - 8.0f;
				D.Progress(FWbRect(Bx, Y + (Dh - D.L.ProgressH) * 0.5f, Bw, D.L.ProgressH), bOpen ? 1.0f : Dd.Need > 0 ? float(Dd.Have) / float(Dd.Need) : 0.0f, bSel || bOpen || bDone ? 1.0f : 0.6f);
				D.TextBox(R.R() - 14.0f - Nw, Y, Dh, Nums, Nf, bDone ? D.L.Accent : D.L.Ink);
				if (bDone) { BoldIcon(TEXT("check"), R.R() - 30.0f, Y + 5.0f, 16.0f, D.L.Accent); }
				Tip(FName(*FString::Printf(TEXT("deed_%d_%d"), N.Index, Di)), FWbRect(R.X + 8.0f, Y, R.W - 16.0f, Dh), Dd.Text, FString());
				Y += Dh + 6.0f;
			}
		}
		Tip(FName(*FString::Printf(TEXT("node_%d"), N.Index)), Pr, N.Name, FString());
		// brought here by a locked thing's click: a teal ring that pulses round the tile
		if (bFocused)
		{
			const float A = 0.55f + 0.45f * FMath::Sin(float(NowS) * 7.0f);
			D.Stroke(R.Inset(-6.0f), D.L.Accent.MulA(A), D.L.Radius + 6.0f, 4.0f, false);
		}
	}
	D.PopClip();
}
