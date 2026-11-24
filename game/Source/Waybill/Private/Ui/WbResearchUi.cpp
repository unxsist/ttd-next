// The research tree (step 2a's screen, grown for the first age in step 2b: the notes of step 2b-first-age section 6): a
// screen over the game opened from the bar and the goal card (research_open; research_close or Esc closes it). The age
// is one picture: its nodes as tiles in columns from left to right (picture large, what it opens as small pictures,
// each deed as picture, bar and numbers), plain paths between them, and at the right end the gate: the node that
// closes the age, drawn as a door to the next one. Across the top the road of the six ages: the age being played with
// its engine, a tick on the road for every node of the age (teal once open, so the road fills as the age is done), the
// five later ages as locked stops. The node being worked on has a teal edge, a teal band and a stopwatch badge; an
// opened node a teal tick; a "later" node is pale with a padlock but keeps its picture. No sentence anywhere. The tiles
// fit the screen (they grow shorter when the age has more rows); the wheel scrolls sideways once the ages run wider.
#include "Ui/WbPanels.h"
#include "Ui/WbUiLang.h"
#include "WbChain.h"
#include "WbGame.h"

namespace
{
	const float NodeW = 236.0f, NodeHMax = 288.0f, ColGap = 76.0f, RowGap = 16.0f, Pad = 28.0f, HeadH = 96.0f;
	const float GateW = 300.0f;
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
	const FWbAgeTree Tree = WbAge::Tree(Ch);
	// step 3: one page an age (the second age's tree on its own page, the notes of step 3-second-age section 6). A page holds
	// its age's nodes and, beyond its gate, the next age's first node as a locked teaser; the stops of the road turn the
	// pages (PageUp, PageDown), the page slides in from the side it comes from
	const int32 Page = FMath::Clamp(Ch.ResearchPage(), 0, 5);
	int32 PGate = -1;
	for (const FWbNode& N : Nodes) { if (N.bGate && N.Age == Page) { PGate = N.Index; } }
	if (PGate < 0 && Page == Tree.Age) { PGate = Tree.Gate; }
	const FIntPoint GateCell = Nodes.IsValidIndex(PGate) ? Nodes[PGate].Cell : FIntPoint(0, 0);
	auto OnPage = [&](const FWbNode& N)
	{
		if (N.Age == Page) { return true; }
		// the teaser: a later node of the next age that comes straight after this page's gate (or after nothing)
		return N.State == EWbNodeState::Later && !N.bGate && N.Age == Page + 1 && (N.After.Num() == 0 || N.After.Contains(PGate));
	};
	auto CellOf = [&](const FWbNode& N) { return N.Age == Page ? N.Cell : FIntPoint(GateCell.X + 1, GateCell.Y); };
	static int32 LastPage = -1;
	const uint64 SlideKey = WbKey(TEXT("research_page_slide"));
	if (LastPage != Page) { if (LastPage >= 0) { D.M.Set(SlideKey, Page > LastPage ? 380.0f : -380.0f); } else { D.M.Set(SlideKey, 0.0f); } LastPage = Page; }
	const float Slide = D.M.To(SlideKey, 0.0f, 55.0f);
	// the world stays in view, quieter: a scrim over the whole screen, as the settings and the saves have; the bar is
	// drawn after it, so it stays free (its research button closes). n5-sharp (play note 2026-11-23): the scrim
	// stopped at the bar's top and cut the goal card in the corner in two, its top half dimmed, its bottom half bright
	const float BarTop = H.H - (D.L.BarBottom + D.L.BarBtn + 2.0f * D.L.BarPad + 18.0f);
	const FWbRect Screen(0.0f, 0.0f, H.W, H.H);
	D.Fill(Screen, D.L.Scrim);
	H.Panes.Add(Screen);
	// the tree's extent from the nodes' cells; the tiles as tall as the screen allows, the card fits them
	int32 Cols = 1, Rows = 1;
	for (const FWbNode& N : Nodes) { if (!OnPage(N)) { continue; } Cols = FMath::Max(Cols, CellOf(N).X + 1); Rows = FMath::Max(Rows, CellOf(N).Y + 1); }
	const float AvailH = BarTop - 2 * 16.0f - HeadH - Pad;
	const float NodeH = FMath::Clamp(FMath::FloorToFloat((AvailH - (Rows - 1) * RowGap) / Rows), 200.0f, NodeHMax);
	const float PicH = FMath::Clamp(NodeH - 176.0f, 52.0f, 112.0f);
	const bool bTight = PicH < 100.0f;
	auto ColW = [&](int32 C) { return C == GateCell.X && PGate >= 0 ? GateW : NodeW; };
	TArray<float> ColX;
	float TreeW = 0.0f;
	for (int32 C = 0; C < Cols; ++C) { ColX.Add(TreeW); TreeW += ColW(C) + (C + 1 < Cols ? ColGap : 0.0f); }
	const float TreeH = Rows * NodeH + (Rows - 1) * RowGap;
	const float CardW = FMath::Min(H.W - 2 * 60.0f, FMath::Max(TreeW, 1100.0f) + 2 * Pad);
	const float CardH = FMath::Min(BarTop - 2 * 16.0f, HeadH + TreeH + Pad);
	const FWbRect Cr((H.W - CardW) * 0.5f, FMath::Max(16.0f, (BarTop - CardH) * 0.5f), CardW, CardH);
	ArriveBegin(TEXT("research"), 0, 0, Cr, 1);
	D.Card(Cr, -1.0f, true);
	// a solid, slightly deeper ground than a panel's card (the world does not show through a whole screen of it), so
	// the node tiles stand off it
	if (GWbTicket) { D.Leader(Cr.X + Pad, Cr.R() - Pad, Cr.Y + HeadH - 10.0f); }     // ticket: one sturdy card; the head ends in a dotted rule
	else
	{
		D.Fill(Cr.Inset(1.0f), D.L.CardSolid, D.L.Radius - 1.0f);
		D.FillR(FWbRect(Cr.X + 1.0f, Cr.Y + HeadH - 10.0f, Cr.W - 2.0f, Cr.H - HeadH + 9.0f), D.L.WellPress.MulA(0.55f), FVector4f(0.0f, 0.0f, D.L.Radius - 1.0f, D.L.Radius - 1.0f));
	}

	// ---- the road of the ages ----
	{
		const int32 Age = FMath::Clamp(Tree.Age, 0, 5);
		const float Cy = Cr.Y + 44.0f;
		// the stretch after the age being played is the long one (its nodes are ticks on it); the others are short
		const float X0 = Cr.X + Pad + 86.0f, X5 = Cr.R() - Pad - 70.0f;
		const float Long = Age < 5 ? FMath::Max(5.0f, (X5 - X0) / 64.0f - 4.0f) : 1.0f;
		// step 3: the ages behind sit close together at the left, then the plate of the age being played (it is wide:
		// a stop behind it would hide under it), then the long stretch of this age and the ages ahead
		const float Past = 58.0f, PlateGap = Age > 0 ? 70.0f : 0.0f;
		const float Xa = X0 + Age * Past + PlateGap;
		const float Unit = (X5 - Xa) / FMath::Max(1.0f, (5.0f - Age) - 1.0f + Long);
		auto StopX = [&](int32 A) { return A < Age ? X0 + A * Past : Xa + Unit * ((A - Age) + (A > Age ? Long - 1.0f : 0.0f)); };
		// the road: a quiet line through all six; the part behind the player teal; the stretch of this age filled by its
		// open nodes, with a tick for each node
		const float RoadR = GWbTicket ? 0.0f : 2.0f;     // ticket: a ruled road, square
		D.Fill(FWbRect(X0, Cy - 2.0f, X5 - X0, 4.0f), D.L.Divider, RoadR);
		if (Age > 0) { D.Fill(FWbRect(X0, Cy - 2.0f, StopX(Age) - X0, 4.0f), D.L.Accent, RoadR); }
		int32 InAge = 0, OpenInAge = 0;
		for (const FWbNode& N : Nodes) { if (N.Age == Tree.Age && (N.State != EWbNodeState::Later || N.Index == Tree.Gate)) { ++InAge; OpenInAge += N.State == EWbNodeState::Open ? 1 : 0; } }
		if (Age < 5 && InAge > 0)
		{
			const float A0 = StopX(Age) + 96.0f, A1 = StopX(Age + 1) - 40.0f;
			D.Fill(FWbRect(A0, Cy - 3.0f, (A1 - A0) * float(OpenInAge) / float(InAge), 6.0f), D.L.Accent, GWbTicket ? 0.0f : 3.0f);
			for (int32 i = 0; i < InAge; ++i)
			{
				const float Tx = A0 + (A1 - A0) * (i + 1) / float(InAge);
				const bool bOn = i < OpenInAge;
				D.Fill(FWbRect(Tx - 5.0f, Cy - 5.0f, 10.0f, 10.0f), bOn ? D.L.Accent : D.L.CardSolid, 5.0f);
				if (!bOn) { D.Stroke(FWbRect(Tx - 5.0f, Cy - 5.0f, 10.0f, 10.0f), D.L.Ink3, 5.0f, 1.5f, false); }
			}
			const FString Nums = FString::Printf(TEXT("%d / %d"), OpenInAge, InAge);
			D.TextBox(A0, Cy + 9.0f, 18.0f, Nums, D.L.Number(12.5f), D.L.Ink2, A1 - A0, 0.5f);
		}
		for (int32 A = 0; A < 6; ++A)
		{
			const float Cx = StopX(A);
			const FName Tid(*FString::Printf(TEXT("age_%d"), A));
			if (A == Age)
			{
				// the age being played: its engine and its numeral on a teal-edged plate
				const FWbRect Now(Cx - 80.0f, Cy - 28.0f, 160.0f, 56.0f);
				for (const FWbShadowLayer& L : D.L.ShadowTight) { D.Shadow(Now, L, 28.0f); }
				const float NowR = GWbTicket ? 3.0f : 28.0f;     // ticket: the age's slip
				D.Fill(Now, D.L.CardSolid, NowR);
				D.Fill(Now, D.L.AccentWash, NowR);
				D.Stroke(Now, D.L.Accent, NowR, 2.0f, false);
				Pic(Tree.AgePicture[A].IsNone() || !FWbUiPictures::Get().Has(Tree.AgePicture[A]) ? FName(TEXT("side_veh_tank_engine")) : Tree.AgePicture[A], FWbRect(Now.X + 14.0f, Now.Y + 5.0f, 84.0f, 46.0f));
				D.TextBox(Now.X + 100.0f, Now.Y, Now.H, Roman[A], D.L.Number(24.0f), D.L.Accent, 44.0f, 0.5f);
				// step 3: its page (another page shown: a click turns back to it)
				const FName Pid(*FString::Printf(TEXT("research_page_%d"), A));
				if (A > 0) { Hit(Pid, Now, Page == A, true); }
				if (Page == A && A > 0) { D.Fill(FWbRect(Now.X + 20.0f, Now.B() + 5.0f, Now.W - 40.0f, 3.0f), D.L.Accent); }
				Tip(A > 0 ? Pid : Tid, Now, FString::Printf(TEXT("Age %s"), Roman[A]), A > 0 ? FString(TEXT("PageDown")) : FString());
			}
			else
			{
				// an age behind: a teal stop with a tick; an age ahead: a locked stop, the next one a little larger
				// an age behind, or the next one once this age's gate has opened: lit
				const bool bDone = A < Age || (A == Age + 1 && Tree.bAgeDone[Age]);
				const float Rr = A == Age + 1 ? 24.0f : 19.0f;
				const FWbRect Sr(Cx - Rr, Cy - Rr, 2 * Rr, 2 * Rr);
				for (const FWbShadowLayer& L : D.L.ShadowTight) { D.Shadow(Sr, L, Rr); }
				D.Fill(Sr, bDone ? D.L.Accent : D.L.CardSolid, Rr);
				D.Stroke(Sr, bDone ? D.L.Accent : D.L.Edge, Rr, 1.5f, false);
				D.TextBox(Sr.X, Sr.Y, Sr.H, Roman[A], D.L.Number(A == Age + 1 ? 16.0f : 13.5f), bDone ? FWbCol(1, 1, 1, 1) : A == Age + 1 ? D.L.Ink2 : D.L.Ink3, Sr.W, 0.5f);
				if (!bDone) { D.Padlock(Sr.R() - 3.0f, Sr.Y + 3.0f, 13.0f); }
				// step 3: an age played before has its page: a click turns to it; the page shown is underlined
				if (A < Age)
				{
					const FName Pid(*FString::Printf(TEXT("research_page_%d"), A));
					Hit(Pid, Sr.Inset(-6.0f), Page == A, true);
					if (Page == A) { D.Fill(FWbRect(Sr.X + 4.0f, Sr.B() + 5.0f, Sr.W - 8.0f, 3.0f), D.L.Accent); }
					Tip(Pid, Sr, FString::Printf(TEXT("Age %s"), Roman[A]), TEXT("PageUp"));
				}
				else { Tip(Tid, Sr, FString::Printf(TEXT("Age %s"), Roman[A]), FString()); }
			}
		}
		Round(FName(TEXT("research_close")), Cr.R() - 26.0f, Cr.Y + 26.0f, 14.0f, TEXT("close"), false, true, TEXT("Close"), TEXT("Esc"));
	}

	// ---- the nodes ----
	const float Room = Cr.W - 2 * Pad;
	const double NowS = FPlatformTime::Seconds();
	const bool bFocus = NowS - GWbResearchFocusAt < 4.0;
	auto Base = [&](const FWbNode& N) { const FIntPoint Cl = CellOf(N); return FVector2f(ColX.IsValidIndex(Cl.X) ? ColX[Cl.X] : 0.0f, Cl.Y * (NodeH + RowGap)); };
	if (bFocus)
	{
		// a locked thing was clicked: its node into view
		for (const FWbNode& N : Nodes) { if (N.Id == GWbResearchFocus) { GWbResearchScroll = Base(N).X + NodeW * 0.5f - Room * 0.5f; } }
	}
	GWbResearchScroll = FMath::Clamp(GWbResearchScroll, 0.0f, FMath::Max(0.0f, TreeW - Room));
	const float Ox = Cr.X + Pad + FMath::Max(0.0f, (Room - TreeW) * 0.5f) - GWbResearchScroll + Slide, Oy = Cr.Y + HeadH;
	// the door's dots: one per other node of the age, in rows
	int32 GateOthers = 0;
	for (const FWbNode& N : Nodes) { if (N.Index != PGate && N.Age == Page && N.State != EWbNodeState::Later) { ++GateOthers; } }
	const int32 DotsPerRow = FMath::Max(1, int32((GateW - 36.0f + 6.0f) / 28.0f));
	const float GateDots = GateOthers > 0 ? ((GateOthers + DotsPerRow - 1) / DotsPerRow) * 28.0f + 6.0f : 0.0f;
	auto NodeRect = [&](const FWbNode& N)
	{
		const FVector2f B = Base(N);
		// the gate is a door as tall as the whole tree
		// the gate is a door as tall as the whole tree (the age's tiles lead up to it; nothing beside it stands empty)
		if (N.Index == PGate) { return FWbRect(Ox + B.X, Oy, GateW, TreeH); }
		FWbRect R(Ox + B.X, Oy + B.Y, NodeW, NodeH);
		// a later node holds only its picture, name and what it opens: its tile is that tall, in the middle of its row
		if (N.State == EWbNodeState::Later)
		{
			const float Lh = FMath::Min(NodeH, 12.0f + PicH + 32.0f + (N.Opens.Num() > 0 ? 50.0f : 0.0f) + 6.0f);
			R = FWbRect(R.X, R.Y + (R.H - Lh) * 0.5f, R.W, Lh);
		}
		return R;
	};
	D.PushClip(Cr.Inset(2.0f));
	// the paths first, under the tiles: from the right edge of a node to the left edge of the one after it, turning in
	// the gap before the later node (each source row turns at its own place in the gap, so two paths never share a line)
	for (const FWbNode& N : Nodes)
	{
		if (!OnPage(N)) { continue; }
		const FWbRect B = NodeRect(N);
		const int32 Na = N.After.Num();
		int32 Slot = 0;
		for (int32 Ai : N.After)
		{
			if (!Nodes.IsValidIndex(Ai) || !OnPage(Nodes[Ai])) { continue; }
			const FWbNode& From = Nodes[Ai];
			const FWbRect A = NodeRect(From);
			// into a tile: spread over its left edge; into the gate: level with where each path comes from
			const float InY = N.Index == PGate ? FMath::Clamp(A.Y + A.H * 0.5f, B.Y + GateW * 0.5f + 64.0f, B.B() - 40.0f) : B.Y + B.H * 0.5f + (Slot - (Na - 1) * 0.5f) * 14.0f;
			const FVector2f P0(A.R(), A.Y + A.H * 0.5f), P3(B.X, InY);
			const float Mx = B.X - ColGap * (0.3f + 0.4f * ((CellOf(From).Y % 3) / 2.0f));
			const bool bLit = From.State == EWbNodeState::Open;
			const FWbCol C = bLit ? D.L.Accent : D.L.Ink3.MulA(0.75f);
			if (FMath::Abs(P0.Y - P3.Y) < 1.0f) { D.Lines({ P0, P3 }, C, 3.0f); }
			else { D.Lines({ P0, FVector2f(Mx, P0.Y), FVector2f(Mx, P3.Y), P3 }, C, 3.0f); }
			D.Fill(FWbRect(P0.X - 4.0f, P0.Y - 4.0f, 8.0f, 8.0f), C, 4.0f);
			// an arrowhead where the path enters the next node
			D.Lines({ FVector2f(P3.X - 8.0f, P3.Y - 6.0f), FVector2f(P3.X - 1.0f, P3.Y), FVector2f(P3.X - 8.0f, P3.Y + 6.0f) }, C, 3.0f);
			++Slot;
		}
	}
	for (const FWbNode& N : Nodes)
	{
		if (!OnPage(N)) { continue; }
		const FWbRect R = NodeRect(N);
		const bool bGate = N.Index == PGate;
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
		// the tile; the gate a door: an arched top. A tile that takes the click lifts under the pointer (ui-alive)
		if (bClick) { CtlBegin(R); }
		const float Arch = bGate ? R.W * 0.5f : D.L.Radius;
		const FVector4f Radii(Arch, Arch, D.L.Radius, D.L.Radius);
		const float Rad = bGate ? D.L.Radius : D.L.Radius;
		if (Glow > 0.0f && !bGate) { for (const FWbShadowLayer& L : D.L.PulseGlow) { FWbShadowLayer G = L; G.C = G.C.MulA(Glow); D.Shadow(R.Inset(-4.0f), G, Rad + 4.0f); } }
		if (!bGate) { for (const FWbShadowLayer& L : (bSel || bHover) ? D.L.ShadowLift : D.L.Shadow) { D.Shadow(R, L, Rad); } }
		else { for (const FWbShadowLayer& L : D.L.ShadowLift) { D.Shadow(FWbRect(R.X, R.Y + Arch * 0.5f, R.W, R.H - Arch * 0.5f), L, Rad); } }
		const FWbCol Face = bLater && !bGate ? D.L.Card : bHover ? D.L.WellHover : D.L.CardSolid;
		if (bGate)
		{
			// the door: a frame in the ink of the edge, the leaf inside it; teal once the age can be closed
			const FWbCol Frame = bOpen || bSel ? D.L.Accent : FWbCol::Mix(D.L.CardSolid, D.L.Ink3, 0.55f);
			D.FillR(R, Frame, Radii);
			const FWbRect In = R.Inset(6.0f, 6.0f, 6.0f, 0.0f);
			D.FillR(In, Face, FVector4f(Arch - 6.0f, Arch - 6.0f, 0.0f, 0.0f));
			if (bOpen) { D.FillR(In, D.L.AccentWash.MulA(0.6f), FVector4f(Arch - 6.0f, Arch - 6.0f, 0.0f, 0.0f)); }
			// the threshold
			D.FillR(FWbRect(R.X - 10.0f, R.B() - 8.0f, R.W + 20.0f, 8.0f), Frame, FVector4f(3.0f, 3.0f, D.L.Radius, D.L.Radius));
		}
		else if (GWbTicket)
		{
			// ticket: each node a ticket of its own, a printed rule inside; open, washed teal; being worked on, a teal
			// band along its top and a teal edge
			D.Ticket(R, Face, D.L.Notch, bOpen ? D.L.Accent.MulA(0.6f) : D.L.Edge, 1, 1.0f, 3.0f, 0.28f);
			D.Paper(R.Inset(1.0f));
			if (bOpen) { D.Fill(R.Inset(2.0f), D.L.AccentWash.MulA(0.45f)); }
			if (bSel)
			{
				D.Fill(FWbRect(R.X + 4.0f, R.Y + 4.0f, R.W - 8.0f, 5.0f), D.L.Accent);
				D.Stroke(R.Inset(-1.0f), D.L.Accent, 0.0f, 2.5f, false);
			}
		}
		else
		{
			D.Fill(R, Face, Rad);
			if (bOpen) { D.Fill(R, D.L.AccentWash.MulA(0.6f), Rad); }
			if (bSel)
			{
				D.FillR(FWbRect(R.X, R.Y, R.W, 7.0f), D.L.Accent, FVector4f(Rad, Rad, 0.0f, 0.0f));
				D.Stroke(R, D.L.Accent, Rad, 3.0f, false);
			}
			else { D.Stroke(R, bOpen ? D.L.Accent.MulA(0.6f) : D.L.Edge, Rad, 1.0f); }
		}
		float Y = R.Y + 12.0f;
		FWbRect Pr(R.X + 12.0f, Y, R.W - 24.0f, PicH);
		if (bGate)
		{
			// the next age over the door: its numeral in the arch, then the door's picture large
			const int32 Next = FMath::Clamp(Page + 1, 0, 5);
			const FWbRect Nr(R.X + R.W * 0.5f - 38.0f, R.Y + 40.0f, 76.0f, 76.0f);
			D.Fill(Nr, bOpen ? D.L.Accent : D.L.CardSolid, 38.0f);
			D.Stroke(Nr, bOpen || bSel ? D.L.Accent : D.L.Edge, 38.0f, 2.0f, false);
			D.TextBox(Nr.X, Nr.Y, Nr.H, Roman[Next], D.L.Number(32.0f), bOpen ? FWbCol(1, 1, 1, 1) : bSel ? D.L.Accent : D.L.Ink2, Nr.W, 0.5f);
			if (!bOpen) { D.Padlock(Nr.R() - 4.0f, Nr.Y + 6.0f, 18.0f); }
			// the picture fills the middle of the door: what is left between the numeral and the foot (name, what it
			// opens, the dots, the deeds)
			const float Foot = 32.0f + (N.Opens.Num() > 0 ? 50.0f : 0.0f) + GateDots + (N.Deeds.Num() > 0 ? 8.0f + FMath::Min(N.Deeds.Num(), 4) * 32.0f : 0.0f) + 22.0f;
			const float Room2 = R.B() - Foot - (Nr.B() + 10.0f);
			const float Ph = FMath::Clamp(Room2, 110.0f, R.W - 28.0f);
			Pr = FWbRect(R.X + 14.0f, Nr.B() + 10.0f + FMath::Max(0.0f, (Room2 - Ph) * 0.5f), R.W - 28.0f, Ph);
		}
		// the picture, large; pale with a padlock while later
		Pic(N.Picture, Pr, 1.0f, false, bLater && !bGate);
		if (bLater && !bGate) { D.Padlock(Pr.X + Pr.W * 0.5f, Pr.Y + Pr.H * 0.5f, 30.0f); }
		// the state badge: working on it (a stopwatch) or done (a tick), teal, in the top corner
		if ((bSel || bOpen) && !bGate)
		{
			const FWbRect Bd(R.R() - 40.0f, R.Y + 14.0f, 28.0f, 28.0f);
			if (bOpen && GWbTicket) { D.Stamp(Bd.X + 14.0f, Bd.Y + 14.0f, 32.0f); }     // ticket: done, stamped
			else
			{
				D.Fill(Bd, D.L.Accent, 14.0f);
				BoldIcon(bOpen ? FName(TEXT("check")) : FName(TEXT("time")), Bd.X + 5.0f, Bd.Y + 5.0f, 18.0f, FWbCol(1, 1, 1, 1));
			}
		}
		// the next thing to do for it, as pictures in the tile's top left corner (what to take in hand, then what it
		// is about): the core's next step, for the node being worked on
		{
			TArray<FName> Step;
			if (!bOpen && !bLater && !bGate && WbAge::NextStep(Ch, N.Index, Step))
			{
				const int32 Ns = FMath::Min(Step.Num(), 3);
				const float Sh = 30.0f, Sw = 22.0f + Ns * 28.0f + 4.0f;
				const FWbRect Sr(R.X + 10.0f, R.Y + 14.0f, Sw, Sh);
				const float Sq = GWbTicket ? 0.0f : Sh * 0.5f;     // ticket: a slip, square
				D.Fill(Sr, D.L.CardSolid, Sq);
				D.Fill(Sr, D.L.AccentWash, Sq);
				D.Stroke(Sr, D.L.Accent, Sq, 1.5f, false);
				BoldIcon(TEXT("arrow_right"), Sr.X + 6.0f, Sr.Y + 7.0f, 16.0f, D.L.Accent);
				for (int32 i = 0; i < Ns; ++i) { Pic(Step[i], FWbRect(Sr.X + 24.0f + i * 28.0f, Sr.Y + 2.0f, 26.0f, 26.0f)); }
			}
		}
		// its name (the door's: with everything under it, at the door's foot)
		float NameY = Pr.B() + 4.0f;
		if (bGate)
		{
			const float Foot = 32.0f + (N.Opens.Num() > 0 ? 50.0f : 0.0f) + GateDots + (N.Deeds.Num() > 0 ? 8.0f + FMath::Min(N.Deeds.Num(), 4) * 32.0f : 0.0f) + 22.0f;
			NameY = FMath::Max(NameY, R.B() - Foot);
		}
		{
			// a long name (Dutch runs longer) is set a little smaller rather than run over the tile's edge
			float Ns = bGate ? 16.5f : 15.0f;
			const float Nw = D.TextW(WbT(N.Name), D.L.Head(Ns));     // ticket: condensed capitals
			if (Nw > R.W - 16.0f) { Ns = FMath::Max(11.5f, Ns * (R.W - 16.0f) / Nw); }
			D.TextBox(R.X, NameY, 22.0f, N.Name, D.L.Head(Ns), bLater && !bGate ? D.L.Ink3 : D.L.Ink, R.W, 0.5f);
		}
		Y = NameY + 28.0f;
		// what it opens, small pictures in wells
		if (N.Opens.Num() > 0)
		{
			const float Ps = bTight ? 34.0f : 40.0f, G = 6.0f;
			const int32 Np = FMath::Min(N.Opens.Num(), 5);
			float Px = R.X + (R.W - (Np * Ps + (Np - 1) * G)) * 0.5f;
			for (int32 i = 0; i < Np; ++i)
			{
				const FWbRect Or(Px, Y, Ps, Ps);
				D.Label(Or);
				Pic(N.Opens[i], Or.Inset(3.0f), 1.0f, false, bLater && !bGate);
				Px += Ps + G;
			}
			Y += Ps + 10.0f;
		}
		if (bGate)
		{
			// every node of the age as a small dot in the door: teal once open (the gate asks for all of them)
			TArray<const FWbNode*> Others;
			for (const FWbNode& O : Nodes) { if (O.Index != PGate && O.Age == N.Age && O.State != EWbNodeState::Later) { Others.Add(&O); } }
			if (Others.Num() > 0)
			{
				const float Ds = 22.0f, G = 6.0f;
				const int32 PerRow = FMath::Max(1, FMath::Min(Others.Num(), int32((R.W - 36.0f + G) / (Ds + G))));
				const int32 NRows = (Others.Num() + PerRow - 1) / PerRow;
				for (int32 i = 0; i < Others.Num(); ++i)
				{
					const int32 Rw = i / PerRow, InRow = FMath::Min(PerRow, Others.Num() - Rw * PerRow);
					const float Dx = R.X + (R.W - (InRow * Ds + (InRow - 1) * G)) * 0.5f + (i % PerRow) * (Ds + G), Dy = Y + Rw * (Ds + G);
					const bool bOn = Others[i]->State == EWbNodeState::Open;
					const FWbRect Dr(Dx, Dy, Ds, Ds);
					if (GWbTicket && bOn) { D.Stamp(Dr.X + Ds * 0.5f, Dr.Y + Ds * 0.5f, Ds + 2.0f); }     // ticket: each node stamped done
					else
					{
						D.Fill(Dr, bOn ? D.L.Accent : D.L.Well, Ds * 0.5f);
						D.Stroke(Dr, bOn ? D.L.Accent : D.L.Edge, Ds * 0.5f, 1.0f);
					}
					if (bOn && !GWbTicket) { BoldIcon(TEXT("check"), Dr.X + 5.0f, Dr.Y + 5.0f, 12.0f, FWbCol(1, 1, 1, 1)); }
					else { Pic(Others[i]->Picture, Dr.Inset(2.0f), 0.8f, false, true); }
					Tip(FName(*FString::Printf(TEXT("gate_node_%d"), Others[i]->Index)), Dr, Others[i]->Name, FString());
				}
				Y += NRows * (Ds + G) + 6.0f;
			}
		}
		// the deeds: picture, bar, numbers
		if ((!bLater || bGate) && N.Deeds.Num() > 0)
		{
			const float In = bGate ? 20.0f : 14.0f;
			D.Leader(R.X + In, R.R() - In, Y - 4.0f);
			Y += 4.0f;
			const float Dh = bTight ? 22.0f : 26.0f;
			for (int32 Di = 0; Di < N.Deeds.Num() && Di < 4; ++Di)
			{
				if (Y + Dh > R.B() - 6.0f) { break; }
				const FWbDeed& Dd = N.Deeds[Di];
				Pic(Dd.Picture, FWbRect(R.X + In, Y, Dh, Dh));
				const bool bDone = bOpen || Dd.bDone;
				const FString Nums = bDone ? FWbDraw::Num(Dd.Need) : FString::Printf(TEXT("%s / %s"), *FWbDraw::Num(Dd.Have), *FWbDraw::Num(Dd.Need));
				const FWbFont Nf = D.L.Number(13.5f);
				const float Nw = D.TextW(Nums, Nf) + (bDone ? 20.0f : 0.0f);
				const float Bx = R.X + In + Dh + 8.0f, Bw = R.W - 2 * In - Dh - 8.0f - Nw - 8.0f;
				Bar(FWbRect(Bx, Y + (Dh - D.L.ProgressH) * 0.5f, Bw, D.L.ProgressH), bOpen ? 1.0f : Dd.Need > 0 ? float(Dd.Have) / float(Dd.Need) : 0.0f, TEXT("tree_deed"), N.Index, Di, bSel || bOpen || bDone ? 1.0f : 0.6f);
				D.TextBox(R.R() - In - Nw, Y, Dh, Nums, Nf, bDone ? D.L.Accent : D.L.Ink);
				if (bDone && GWbTicket) { if (!bOpen) { D.Stamp(R.R() - In - 8.0f, Y + Dh * 0.5f, 18.0f); } }     // ticket: a deed done, stamped (an open node has its one stamp at the top: red stays sparing)
				else if (bDone) { BoldIcon(TEXT("check"), R.R() - In - 16.0f, Y + (Dh - 16.0f) * 0.5f, 16.0f, D.L.Accent); }
				Tip(FName(*FString::Printf(TEXT("deed_%d_%d"), N.Index, Di)), FWbRect(R.X + 8.0f, Y, R.W - 16.0f, Dh), Dd.Text, Dd.bSinceAge ? FString(TEXT("Since this age began")) : FString());     // step 3
				Y += Dh + (bTight ? 4.0f : 6.0f);
			}
		}
		if (bClick) { CtlEnd(); }
		// step 3: the gate of an age that is done opens that age's card again (the end of the age, the turn's first page)
		if (bGate && bOpen && Page < Tree.Age)
		{
			const FName Cid(*FString::Printf(TEXT("age_card_open_%d"), Page));
			const EWbLook Cs = Hit(Cid, Pr, false, true);
			if (Cs == EWbLook::Hover) { D.Stroke(Pr.Inset(-3.0f), D.L.Accent, 4.0f, 2.0f, false); }
			Tip(Cid, Pr, Page == 0 ? TEXT("The first age is done") : TEXT("The second age is done"), FString());
		}
		else { Tip(FName(*FString::Printf(TEXT("node_%d"), N.Index)), Pr, N.Name, FString()); }
		// brought here by a locked thing's click: a teal ring that pulses round the tile
		if (bFocused)
		{
			const float A = 0.55f + 0.45f * FMath::Sin(float(NowS) * 7.0f);
			D.Stroke(R.Inset(-6.0f), D.L.Accent.MulA(A), GWbTicket ? 0.0f : Rad + 6.0f, 4.0f, false);
		}
	}
	D.PopClip();
	ArriveEnd();
}
