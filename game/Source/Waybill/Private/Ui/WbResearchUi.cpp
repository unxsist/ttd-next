// Step 2a (the notes of step 2a-first-chain section 3, "The tree"): the research tree, a screen over the game opened from
// the bar and from the goal card (research_open; research_close or Esc closes it). Nodes are picture tiles joined by
// lines; open, being worked on, ready and later are told apart at a glance (full colour with a teal tick; a teal ring
// and live bars; plain; pale with a padlock). What a node opens is shown as pictures, its deeds as picture, bar and
// numbers. One click selects the node to work on (research_select_<n>). The ages run left to right in bands, so six
// ages of nodes can follow; tonight the first age has three nodes and two more stand as "later".
#include "Ui/WbPanels.h"
#include "Ui/WbUiLang.h"
#include "WbChain.h"
#include "WbGame.h"

namespace
{
	const float NodeW = 212.0f, NodeH = 236.0f, ColGap = 84.0f, RowGap = 26.0f;
	const TCHAR* Roman[] = { TEXT("I"), TEXT("II"), TEXT("III"), TEXT("IV"), TEXT("V"), TEXT("VI") };
}

// The tree scrolls sideways with the wheel once the ages run wider than the card (one HUD: a file-level value).
float GWbResearchScroll = 0.0f;

void FWbPanels::Research()
{
	const FWbChain& Ch = Game->Chain();
	const TArray<FWbNode>& Nodes = Ch.Nodes();
	// the world stays in view, quieter: a scrim over it, the bar left free below (its research button closes)
	const float BarTop = H.H - (D.L.BarBottom + D.L.BarBtn + 2.0f * D.L.BarPad + 18.0f);
	const FWbRect Screen(0.0f, 0.0f, H.W, BarTop);
	D.Fill(Screen, D.L.Scrim);
	H.Panes.Add(Screen);
	// the tree's extent: columns and rows from the nodes' cells
	int32 Cols = 1, Rows = 1;
	for (const FWbNode& N : Nodes) { Cols = FMath::Max(Cols, N.Cell.X + 1); Rows = FMath::Max(Rows, N.Cell.Y + 1); }
	const float TreeW = Cols * NodeW + (Cols - 1) * ColGap, TreeH = Rows * NodeH + (Rows - 1) * RowGap;
	const float CardW = FMath::Min(H.W - 2 * 80.0f, FMath::Max(TreeW + 2 * 56.0f, 900.0f));
	const float CardH = FMath::Min(BarTop - 2 * 40.0f, TreeH + 2 * 40.0f + 64.0f);
	const FWbRect Cr((H.W - CardW) * 0.5f, FMath::Max(40.0f, (BarTop - CardH) * 0.5f), CardW, CardH);
	D.Card(Cr, -1.0f, true);
	// the head: the six ages as a ribbon (the first one lit, the rest ahead), the close button
	{
		const float Hy = Cr.Y + 18.0f;
		D.Icon(TEXT("diagram"), Cr.X + 24.0f, Hy + 2.0f, 22.0f, D.L.Ink2);
		const float Seg = 54.0f;
		const float Rx = Cr.X + 64.0f;
		for (int32 A = 0; A < 6; ++A)
		{
			const bool bNow = A == 0;
			const FWbRect Ar(Rx + A * (Seg + 6.0f), Hy, Seg, 26.0f);
			D.Fill(Ar, bNow ? D.L.AccentWash : D.L.Trough, 13.0f);
			if (bNow) { D.Stroke(Ar, D.L.Accent.WithA(0.6f), 13.0f); }
			D.TextBox(Ar.X, Ar.Y, Ar.H, Roman[A], D.L.Number(12.5f), bNow ? D.L.Accent : D.L.Ink3, Ar.W, 0.5f);
			if (!bNow) { D.Padlock(Ar.R() - 10.0f, Ar.Y + 13.0f, 10.0f, 0.7f); }
			Tip(FName(*FString::Printf(TEXT("age_%d"), A)), Ar, FString::Printf(TEXT("Age %s"), Roman[A]), FString());
		}
		Round(FName(TEXT("research_close")), Cr.R() - 28.0f, Hy + 13.0f, 14.0f, TEXT("close"), false, true, TEXT("Close"), TEXT("Esc"));
	}
	// the nodes, joined by lines from the ones before them
	const float Room = Cr.W - 2 * 56.0f;
	GWbResearchScroll = FMath::Clamp(GWbResearchScroll, 0.0f, FMath::Max(0.0f, TreeW - Room));
	const float Ox = Cr.X + FMath::Max(56.0f, (Cr.W - TreeW) * 0.5f) - GWbResearchScroll, Oy = Cr.Y + 64.0f + FMath::Max(0.0f, (Cr.H - 64.0f - 40.0f - TreeH) * 0.5f);
	auto NodeRect = [&](const FWbNode& N) { return FWbRect(Ox + N.Cell.X * (NodeW + ColGap), Oy + N.Cell.Y * (NodeH + RowGap), NodeW, NodeH); };
	D.PushClip(Cr.Inset(2.0f));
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
			D.Lines({ P0, FVector2f(Mx, P0.Y), FVector2f(Mx, P3.Y), P3 }, bLit ? D.L.Accent.WithA(0.7f) : D.L.Divider.WithA(0.45f), 2.0f);
		}
	}
	for (const FWbNode& N : Nodes)
	{
		const FWbRect R = NodeRect(N);
		const bool bOpen = N.State == EWbNodeState::Open, bSel = N.State == EWbNodeState::Selected, bLater = N.State == EWbNodeState::Later;
		const FName Id(*FString::Printf(TEXT("research_select_%d"), N.Index));
		// a Ready or Selected node takes the click; an open or later one does not
		const bool bClick = N.State == EWbNodeState::Ready || bSel;
		const EWbLook S = bLater ? EWbLook::Locked : bClick ? Hit(Id, R, bSel, true) : bOpen ? EWbLook::Normal : EWbLook::Normal;
		// a short glow when it has just opened
		const double Since = FPlatformTime::Seconds() - N.OpenedAt;
		const float Glow = bOpen && Since < 4.0 ? float(1.0 - Since / 4.0) : 0.0f;
		if (Glow > 0.0f) { for (const FWbShadowLayer& L : D.L.PulseGlow) { FWbShadowLayer G = L; G.C = G.C.MulA(Glow); D.Shadow(R, G, D.L.Radius); } }
		D.Well(R, S == EWbLook::Locked ? EWbLook::Normal : S, D.L.Radius);
		if (bSel) { D.Stroke(R, D.L.Accent, D.L.Radius, 2.0f, false); }
		// the picture
		const FWbRect Pr(R.X + 10.0f, R.Y + 8.0f, R.W - 20.0f, 92.0f);
		D.PictureOr(N.Picture, TEXT("diagram"), Pr, bLater, 1.0f);
		if (bLater) { D.Padlock(R.X + R.W * 0.5f, Pr.Y + Pr.H * 0.5f, 22.0f); }
		if (bOpen)
		{
			// a teal tick in the corner
			const FWbRect Tk(R.R() - 30.0f, R.Y + 8.0f, 22.0f, 22.0f);
			D.Fill(Tk, D.L.Accent, 11.0f);
			D.Icon(TEXT("check"), Tk.X + 4.0f, Tk.Y + 4.0f, 14.0f, FWbCol(1, 1, 1, 1));
		}
		// its name
		D.TextBox(R.X, Pr.B() + 4.0f, 18.0f, N.Name, D.L.Name(13.0f), bLater ? D.L.Ink3 : D.L.Ink, R.W, 0.5f);
		// what it opens, as pictures
		float Y = Pr.B() + 28.0f;
		if (N.Opens.Num() > 0)
		{
			const float Ps = 30.0f, G = 4.0f;
			const int32 Np = FMath::Min(N.Opens.Num(), 5);
			float Px = R.X + (R.W - (Np * Ps + (Np - 1) * G)) * 0.5f;
			for (int32 i = 0; i < Np; ++i)
			{
				const FWbRect Or(Px, Y, Ps, Ps);
				D.PictureOr(N.Opens[i], TEXT("info"), Or, bLater || !bOpen, bLater ? 0.6f : 1.0f);
				Px += Ps + G;
			}
			Y += Ps + 8.0f;
		}
		// the deeds: picture, bar, numbers
		if (!bLater)
		{
			D.Fill(FWbRect(R.X + 12.0f, Y - 3.0f, R.W - 24.0f, 1.0f), D.L.Divider);
			Y += 4.0f;
			for (int32 Di = 0; Di < N.Deeds.Num() && Di < 3; ++Di)
			{
				const FWbDeed& Dd = N.Deeds[Di];
				const float Dh = 20.0f;
				D.PictureOr(Dd.Picture, TEXT("flag"), FWbRect(R.X + 12.0f, Y, Dh, Dh), false, 1.0f);
				const FString Nums = bOpen || Dd.bDone ? FWbDraw::Num(Dd.Need) : FString::Printf(TEXT("%s / %s"), *FWbDraw::Num(Dd.Have), *FWbDraw::Num(Dd.Need));
				const FWbFont Nf = D.L.Number(11.5f);
				const float Nw = D.TextW(Nums, Nf);
				const float Bx = R.X + 12.0f + Dh + 6.0f, Bw = R.W - 24.0f - Dh - 6.0f - Nw - 8.0f;
				D.Progress(FWbRect(Bx, Y + (Dh - D.L.ProgressH * 0.75f) * 0.5f, Bw, D.L.ProgressH * 0.75f), bOpen ? 1.0f : Dd.Need > 0 ? float(Dd.Have) / float(Dd.Need) : 0.0f, bSel || bOpen ? 1.0f : 0.55f);
				D.TextBox(R.R() - 12.0f - Nw, Y, Dh, Nums, Nf, Dd.bDone || bOpen ? D.L.Accent : D.L.Ink2);
				Tip(FName(*FString::Printf(TEXT("deed_%d_%d"), N.Index, Di)), FWbRect(R.X + 8.0f, Y, R.W - 16.0f, Dh), Dd.Text, FString());
				Y += Dh + 6.0f;
			}
		}
		Tip(FName(*FString::Printf(TEXT("node_%d"), N.Index)), Pr, N.Name, FString());
	}
	D.PopClip();
}
