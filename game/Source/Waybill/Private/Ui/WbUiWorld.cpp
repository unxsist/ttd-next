// The world layer: every label, tag, callout and marker that points at something in the world.
//
// The rule (docs/ui/design-system.md, "Anchored to the world"): such a thing has a place in the world,
// never a place on the screen. Its anchor is projected again every frame with the camera that draws
// that frame; the label stands above the anchor on a short leader, so it never covers what it names.
// Off screen it is put away, and only an alert leaves a small arrow at the screen edge. Labels thin out
// with distance (a town from far, a station nearer, a vehicle only under the pointer or while it is
// selected), give way to a more important label instead of overlapping it, and fade, never pop.
//
// Labels are part of the world for input too: they are not surfaces, never take the wheel or a drag,
// and a click on one is a click on the thing it names (UWbUiSubsystem::PickAt).
#include "Ui/WbUi.h"
#include "WbCommon.h"

namespace
{
	float RowText(FWbDraw& D, float X, float RowY, float RowH, const FString& S, const FWbFont& F, const FWbCol& C, float LineH = 20.0f)
	{
		return D.Text(X, FWbDraw::Baseline(RowY + (RowH - LineH) * 0.5f, LineH, F.Size), S, F, C);
	}
	bool Overlap(const FWbRect& A, const FWbRect& B, float Gap)
	{
		return A.X < B.R() + Gap && B.X < A.R() + Gap && A.Y < B.B() + Gap && B.Y < A.B() + Gap;
	}
}

bool FWbUi::IsSelected(const FWbWorldThing& T) const
{
	for (const FWbWindow& Win : Windows)
	{
		if (Win.bClosing) { continue; }
		if (Win.Kind == T.OpenKind && Win.Key == T.OpenKey) { return true; }
		if (T.Type == 2 && Win.Kind == TEXT("liveview") && Win.Key == T.OpenKey) { return true; }
	}
	return false;
}

uint32 FWbUi::PickLabel(const FVector2f& RefPx) const
{
	for (int32 i = LabelHits.Num() - 1; i >= 0; --i)
	{
		if (LabelHits[i].R.Contains(RefPx)) { return LabelHits[i].Thing; }
	}
	return 0;
}

void FWbUi::WorldClick(uint32 ThingId, int32 Button, bool bOnLabel)
{
	// With a build tool in hand a click on the world builds; it never opens a window.
	if (Button != 0 || !Tool.IsEmpty()) { return; }
	const FWbWorldThing* T = Thing(ThingId);
	if (!T || T->OpenKind.IsEmpty()) { return; }
	if (!LineEdit.IsEmpty())
	{
		// Drawing a line: a click on a station is its next stop; a click on anything else opens nothing.
		if (T->Type == 1)
		{
			FWbUiAction A;
			A.Type = EWbAct::LineAddStop; A.A = LineEdit; A.B = T->OpenKey;
			Act(A);
		}
		else { ShowSnack(TEXT("station"), 0, TEXT("Click a station: a line runs from station to station"), FString(), FString(), FString(), 4.0f); }
		return;
	}
	const FVector2f At = In.Mouse + FVector2f(14.0f, 14.0f);
	// A click on a callout asks what is wrong; a click on the thing itself opens it.
	if (bOnLabel && !T->Alert.IsEmpty() && !T->AlertWhy.IsEmpty() && !bWhyMode) { ShowWhy(T->AlertWhy, nullptr, &At); return; }
	if (bWhyMode)
	{
		bWhyMode = false;
		ShowWhy(T->Type == 2 ? TEXT("vehicle:") + T->OpenKey : bDemo ? T->OpenKind : T->OpenKind + TEXT(":") + T->OpenKey, nullptr, &At);
		return;
	}
	Open(T->OpenKind, T->OpenKey);
}

void FWbUi::DrawWorld()
{
	LabelHits.Reset();
	AnchorsDrawn.Reset();
	// The comparison captures against the HTML prototype show its still picture: no world, so its own places.
	if (bFlatBackground) { DrawProtoLabels(); return; }
	if (!Project) { return; }

	const FWbFont F = FWbFont::W(600, 12.0f), Fn = FWbFont::W(500, 12.0f);
	struct FItem
	{
		const FWbWorldThing* T = nullptr;
		FVector2f Foot = FVector2f::ZeroVector, Snap = FVector2f::ZeroVector;
		FWbRect R;
		FVector Anchor = FVector::ZeroVector;
		float Pri = 0.0f, Target = 0.0f, Dist = 0.0f, LeadW = 14.0f;
		bool bHot = false, bSel = false, bAlert = false;
		uint32 AnimId = 0;
	};
	TArray<FItem, TInlineAllocator<32>> Items;
	for (const FWbWorldThing& T : Things)
	{
		const uint32 AnimId = MakeId(MakeId(TEXT("wthing")), T.Id);
		const bool bAlert = !T.Alert.IsEmpty();
		// A train under the pointer carries its tag over the coach that is pointed at; a selected one over its engine.
		const bool bAtPointer = T.Id == HoverThing && bHoverAnchor && T.bOnDemand && !IsSelected(T);
		const FVector Anchor = bAtPointer ? HoverAnchor : T.Anchor;
		FVector2f Foot;
		const bool bFront = Project(Anchor, Foot);
		const bool bOn = bFront && Foot.X > -80.0f && Foot.X < W + 80.0f && Foot.Y > -10.0f && Foot.Y < H + 80.0f;
		if (!bOn)
		{
			// Off screen: put away at once (it comes back with a fade), and only an alert leaves an arrow.
			Anims.Add(AnimId, 0.0f);
			if (bAlert && bWorldLabels) { DrawEdgeArrow(T, Foot); }
			continue;
		}
		FItem It;
		It.T = &T; It.Foot = Foot; It.AnimId = AnimId; It.bAlert = bAlert; It.Anchor = Anchor;
		It.bHot = T.Id == HoverThing && Tool.IsEmpty();
		It.bSel = IsSelected(T);
		It.Dist = float(FVector::Dist(ViewOrigin, Anchor) / Wb::CmPerM);
		// While a line is being drawn every station shows its name, however far: they are what is clicked.
		const bool bLineStop = !LineEdit.IsEmpty() && T.Type == 1;
		if (bLineStop) { if (const FWbVmLine* Editing = Model.Line(LineEdit)) { It.bSel = Editing->StopIds.Contains(T.OpenKey); } }
		// Settings, Interface, Names in the world: towns and stations, towns only, or none (a tag under the pointer still comes).
		const bool bNamed = T.bOnDemand || Set.Labels == 0 || (Set.Labels == 1 && T.Type == 0);
		bool bWanted = bWorldLabels && (!T.bOnDemand || It.bHot || It.bSel || bAlert) && (bNamed || It.bHot || It.bSel || bAlert);
		if (bWanted && T.ShowWithin > 0.0f && It.Dist > T.ShowWithin && !It.bHot && !It.bSel && !bAlert && !bLineStop) { bWanted = false; }
		if (bLineStop) { bWanted = true; }
		It.Target = bWanted ? 1.0f : 0.0f;
		It.Pri = It.bHot ? 110.0f : bAlert ? 100.0f : It.bSel ? 90.0f : bLineStop ? 60.0f : T.Type == 0 ? 50.0f : T.Type == 1 ? 40.0f : T.Type == 3 ? 30.0f : 20.0f;
		// The foot of the leader is the anchor, on a whole device pixel; everything else hangs off it rigidly.
		It.Snap = FVector2f(FMath::RoundToFloat(Foot.X * Scale) / Scale, FMath::RoundToFloat(Foot.Y * Scale) / Scale);
		if (bAlert)
		{
			const float Wd = FMath::CeilToFloat(1.0f + 5.0f + 16.0f + 6.0f + D.TextW(T.Alert, Fn) + 8.0f + 1.0f);
			It.R = FWbRect(It.Snap.X - 16.0f, It.Snap.Y - 22.0f - 24.0f, Wd, 24.0f);
		}
		else
		{
			It.LeadW = Model.Line(T.LineId) ? 18.0f : 14.0f;
			const float Wd = FMath::CeilToFloat(5.0f + It.LeadW + 5.0f + D.TextW(T.Text, F) + (T.Note.IsEmpty() ? 0.0f : 6.0f + D.TextW(T.Note, Fn)) + 7.0f);
			It.R = FWbRect(It.Snap.X - FMath::RoundToFloat(Wd * 0.5f), It.Snap.Y - 10.0f - 20.0f, Wd, 20.0f);
		}
		Items.Add(It);
	}

	// Never overlap: the more important label stays, the other is put away. A label that is up keeps its
	// place until it is really covered; one that is away comes back only when there is clear room.
	TArray<int32, TInlineAllocator<32>> Order;
	for (int32 i = 0; i < Items.Num(); ++i) { Order.Add(i); }
	Order.Sort([&Items](int32 A, int32 B) { return Items[A].Pri != Items[B].Pri ? Items[A].Pri > Items[B].Pri : Items[A].Dist < Items[B].Dist; });
	TArray<FWbRect, TInlineAllocator<32>> Kept;
	for (int32 i : Order)
	{
		FItem& It = Items[i];
		if (It.Target <= 0.0f) { continue; }
		const float* Shown = Anims.Find(It.AnimId);
		const float Gap = (Shown && *Shown > 0.5f) ? 2.0f : 8.0f;
		bool bFree = true;
		for (const FWbRect& K : Kept) { if (Overlap(It.R, K, Gap)) { bFree = false; break; } }
		if (bFree) { Kept.Add(It.R); } else { It.Target = 0.0f; }
	}

	for (int32 k = Order.Num() - 1; k >= 0; --k)       // the most important last, on top
	{
		const FItem& It = Items[Order[k]];
		const FWbWorldThing& T = *It.T;
		const float A = Anim(It.AnimId, It.Target, 140.0f);
		if (A <= 0.004f) { continue; }
		const bool bMark = It.bHot || It.bSel || bWhyMode;
		if (A < 1.0f) { D.PushXf(FVector2f::ZeroVector, 1.0f, FVector2f::ZeroVector, A); }
		// The leader and its foot: a hairline with a dark edge so it reads on grass and on a roof alike.
		const float Lx = It.bAlert ? It.R.X + 16.0f : It.Snap.X;
		const float LeadTop = It.R.B() + 1.0f, LeadH = It.Snap.Y - LeadTop;
		D.Fill(FWbRect(Lx - 1.0f, LeadTop, 3.0f, LeadH), P->EdgeLo.MulA(0.55f));
		D.Fill(FWbRect(Lx, LeadTop, 1.0f, LeadH), bMark ? P->Accent : P->Text.MulA(0.8f));
		D.Fill(FWbRect(Lx - 3.0f, It.Snap.Y - 3.0f, 7.0f, 7.0f), P->EdgeLo, 3.5f);
		D.Fill(FWbRect(Lx - 2.0f, It.Snap.Y - 2.0f, 5.0f, 5.0f), bMark ? P->Accent : P->Text, 2.5f);
		const FWbRect& R = It.R;
		if (It.bAlert)
		{
			// .callout: what is wrong, in a sentence; a click explains it.
			for (const FWbShadowLayer& L : P->Shadow) { D.Shadow(R, L); }
			D.Stroke(R.Inset(-1.0f), P->EdgeLo, 13.0f, 1.0f, false);
			if (bBlur) { D.Blur(R, 12.0f, Theme.Px(TEXT("blur"), 22.0f)); }
			D.Fill(R, bBlur ? P->Pane : P->PaneFlat, 12.0f);
			D.Stroke(R, It.bHot ? P->Accent : P->LineStrong, 12.0f, 1.0f, false);
			Ico(TEXT("why"), R.X + 6.0f, R.Y + 4.0f, 16.0f, P->AccentText);
			RowText(D, R.X + 28.0f, R.Y + 1.0f, 22.0f, T.Alert, Fn, P->Text);
		}
		else
		{
			// .wlabel
			D.Shadow(R, FWbShadowLayer{ 0.0f, 2.0f, 6.0f, FWbCol(0, 0, 0, 0.25f) });
			D.Stroke(R.Inset(-1.0f), bMark ? P->Accent : P->EdgeLo, 4.0f, 1.0f, false);
			if (bBlur) { D.Blur(R, 3.0f, 8.0f); }
			D.Fill(R, P->WorldLabel, 3.0f);
			if (const FWbVmLine* Line = Model.Line(T.LineId)) { Code(R.X + 5.0f, R.Y + 3.0f, *Line); }
			else { Ico(T.Icon, R.X + 5.0f, R.Y + 3.0f, 14.0f, P->Text2); }
			float Tx = R.X + 5.0f + It.LeadW + 5.0f;
			Tx += RowText(D, Tx, R.Y, 20.0f, T.Text, F, P->Text);
			if (!T.Note.IsEmpty()) { RowText(D, Tx + 6.0f, R.Y, 20.0f, T.Note, Fn, T.bNoteWarn ? P->Warn : P->Text2); }
		}
		if (A < 1.0f) { D.PopXf(); }
		if (A > 0.5f) { LabelHits.Add(FLabelHit{ T.Id, R }); }
		AnchorsDrawn.Add(FAnchorDrawn{ It.Anchor, It.Foot, FVector2f(Lx, It.Snap.Y) * Scale, T.Id });
	}
}

void FWbUi::DrawEdgeArrow(const FWbWorldThing& T, const FVector2f& Toward)
{
	// A small chip at the screen edge, on the line from the middle of the view to the thing. It is
	// interface chrome (a surface): a click takes the camera there.
	const FVector2f C(W * 0.5f, 36.0f + (H - 36.0f) * 0.5f);
	FVector2f Dir = Toward - C;
	if (Dir.SizeSquared() < 1.0f) { return; }
	const FWbRect Box(22.0f, 36.0f + 22.0f, W - 44.0f, H - 36.0f - 22.0f - 78.0f);
	float Tmax = TNumericLimits<float>::Max();
	if (Dir.X > 0.0f) { Tmax = FMath::Min(Tmax, (Box.R() - C.X) / Dir.X); } else if (Dir.X < 0.0f) { Tmax = FMath::Min(Tmax, (Box.X - C.X) / Dir.X); }
	if (Dir.Y > 0.0f) { Tmax = FMath::Min(Tmax, (Box.B() - C.Y) / Dir.Y); } else if (Dir.Y < 0.0f) { Tmax = FMath::Min(Tmax, (Box.Y - C.Y) / Dir.Y); }
	FVector2f At = C + Dir * Tmax;
	At = FVector2f(FMath::RoundToFloat(At.X), FMath::RoundToFloat(At.Y));
	Dir = Dir.GetSafeNormal();
	const FWbRect R(At.X - 13.0f, At.Y - 13.0f, 26.0f, 26.0f);
	const uint32 Id = MakeId(MakeId(TEXT("wedge")), T.Id);
	BeginSurface(Id, R);
	bool bHover = false;
	const bool bClicked = Click(Id, R, &bHover);
	for (const FWbShadowLayer& L : P->Shadow) { D.Shadow(R, L); }
	D.Stroke(R.Inset(-1.0f), P->EdgeLo, 14.0f, 1.0f, false);
	if (bBlur) { D.Blur(R, 13.0f, Theme.Px(TEXT("blur"), 22.0f)); }
	D.Fill(R, bBlur ? P->Pane : P->PaneFlat, 13.0f);
	D.Stroke(R, bHover ? P->Accent : P->Warn, 13.0f, 1.0f, false);
	const FVector2f Side(-Dir.Y, Dir.X);
	const FVector2f Head = At + Dir * 6.0f, Back = At - Dir * 3.0f;
	D.Lines({ Back + Side * 5.0f, Head, Back - Side * 5.0f }, P->Warn, 2.0f);
	if (bHover) { Tip(R, FWbTip{ T.Text, FString(), T.Alert + TEXT(" Click to go there.") }); }
	if (bClicked && OnGoTo) { OnGoTo(T.MapPos); }
	EndSurface();
}

void FWbUi::DrawProtoLabels()
{
	// Only for captures on a flat background, compared with the HTML prototype's still picture: its labels
	// at its screen fractions. The game never draws these over the world.
	const float Vw = FMath::Max(W, H * 16.0f / 9.0f), Vh = Vw * 9.0f / 16.0f;
	auto Place = [&](float U, float V) { return FVector2f((W - Vw) * 0.5f + U * Vw, (H - Vh) * 0.5f + V * Vh); };
	const FWbFont F = FWbFont::W(600, 12.0f), Fn = FWbFont::W(500, 12.0f);
	for (int32 i = 0; i < Model.Labels.Num(); ++i)
	{
		const FWbVmLabel& L = Model.Labels[i];
		const FVector2f At = Place(L.U, L.V);
		const FWbVmLine* Line = Model.Line(L.LineId);
		const float LeadW = Line ? 18.0f : 14.0f;
		const float Wd = 5.0f + LeadW + 5.0f + D.TextW(L.Text, F) + (L.N.IsEmpty() ? 0.0f : 5.0f + D.TextW(L.N, Fn)) + 7.0f;
		const FWbRect R(FMath::RoundToFloat(At.X) - Wd * 0.5f, FMath::RoundToFloat(At.Y) - 10.0f, Wd, 20.0f);
		D.Shadow(R, FWbShadowLayer{ 0.0f, 2.0f, 6.0f, FWbCol(0, 0, 0, 0.25f) });
		D.Stroke(R.Inset(-1.0f), bWhyMode ? P->Accent : P->EdgeLo, 4.0f, 1.0f, false);
		if (bBlur) { D.Blur(R, 3.0f, 8.0f); }
		D.Fill(R, P->WorldLabel, 3.0f);
		if (Line) { Code(R.X + 5.0f, R.Y + 3.0f, *Line); }
		else { Ico(L.Icon, R.X + 5.0f, R.Y + 3.0f, 14.0f, P->Text2); }
		float Tx = R.X + 5.0f + LeadW + 5.0f;
		Tx += RowText(D, Tx, R.Y, 20.0f, L.Text, F, P->Text);
		if (!L.N.IsEmpty()) { RowText(D, Tx + 5.0f, R.Y, 20.0f, L.N, Fn, L.bWarn ? P->Warn : P->Text2); }
	}
	if (Model.Callout.bValid)
	{
		const FVector2f At = Place(Model.Callout.U, Model.Callout.V);
		const FWbFont Fc = FWbFont::W(500, 12.0f);
		const float Wd = 1.0f + 5.0f + 16.0f + 6.0f + D.TextW(Model.Callout.Text, Fc) + 8.0f + 1.0f;
		const FWbRect R(FMath::RoundToFloat(At.X - 16.0f), FMath::RoundToFloat(At.Y - 24.0f - 30.0f), Wd, 24.0f);
		VLine(R.X + 16.0f, R.B() + 1.0f, 28.0f, P->Text.MulA(0.7f));
		D.Fill(FWbRect(R.X + 14.0f - 1.0f, R.B() + 28.0f - 1.0f, 7.0f, 7.0f), P->EdgeLo, 3.5f);
		D.Fill(FWbRect(R.X + 14.0f, R.B() + 28.0f, 5.0f, 5.0f), P->Text, 2.5f);
		for (const FWbShadowLayer& L : P->Shadow) { D.Shadow(R, L); }
		D.Stroke(R.Inset(-1.0f), P->EdgeLo, 13.0f, 1.0f, false);
		if (bBlur) { D.Blur(R, 12.0f, Theme.Px(TEXT("blur"), 22.0f)); }
		D.Fill(R, bBlur ? P->Pane : P->PaneFlat, 12.0f);
		D.Stroke(R, P->LineStrong, 12.0f, 1.0f, false);
		Ico(TEXT("why"), R.X + 6.0f, R.Y + 4.0f, 16.0f, P->AccentText);
		RowText(D, R.X + 28.0f, R.Y + 1.0f, 22.0f, Model.Callout.Text, Fc, P->Text);
	}
}

void FWbUi::DrawToolProblems()
{
	// Why a plan cannot be built, at the places it cannot: a red-edged tag on a short leader over each problem's
	// tile, anchored like every world label. A problem off the screen is not shown (the strip above the bar says
	// the first one in words), a tag never covers another tag or a world label, nor the bars, the strip or the
	// small map; where it finds no clear room it is left out. The world's tool draws none of its own (bDrawLabels).
	ToolProblemsDrawn = 0;
	if (!Project || Tool.IsEmpty() || ToolProblems.Num() == 0) { return; }
	const FWbFont Fn = FWbFont::W(500, 12.0f);
	const float MaxW = 360.0f, TagH = 20.0f;
	const FWbRect Safe(8.0f, 36.0f + 8.0f, W - 16.0f, H - 36.0f - 8.0f - 104.0f);   // under the top bar, over the strip
	const FWbRect MiniMap(0.0f, H - 190.0f, 190.0f, 190.0f);
	TArray<FWbRect, TInlineAllocator<16>> Kept;
	for (const FLabelHit& Hit : LabelHits) { Kept.Add(Hit.R); }
	struct FTag { FWbRect R; FVector2f Foot; FString Text; };
	TArray<FTag, TInlineAllocator<8>> Tags;
	for (const FWbToolProblem& Pr : ToolProblems)
	{
		if (Tags.Num() >= 5) { break; }
		FVector2f Foot;
		if (!Project(Pr.World, Foot)) { continue; }
		Foot = FVector2f(FMath::RoundToFloat(Foot.X * Scale) / Scale, FMath::RoundToFloat(Foot.Y * Scale) / Scale);
		if (!Safe.Inset(4.0f).Contains(Foot) || MiniMap.Contains(Foot)) { continue; }
		// The same sentence close by is said once.
		bool bSaid = false;
		for (const FTag& Tg : Tags) { if (Tg.Text == Pr.Text && FVector2f::Distance(Tg.Foot, Foot) < 280.0f) { bSaid = true; break; } }
		if (bSaid) { continue; }
		// A long reason is cut at its first full stop when that sentence fits (it says what is in the way), else to the
		// tag's width; the strip carries the first one whole.
		FString Text = Pr.Text;
		if (D.TextW(Text, Fn) > MaxW)
		{
			const int32 Stop = Text.Find(TEXT(". "));
			if (Stop > 0 && D.TextW(Text.Left(Stop + 1), Fn) <= MaxW) { Text = Text.Left(Stop + 1); }
		}
		if (D.TextW(Text, Fn) > MaxW)
		{
			int32 Lo = 8, Hi = Text.Len();
			while (Lo < Hi) { const int32 Mid = (Lo + Hi + 1) / 2; if (D.TextW(Text.Left(Mid) + TEXT("…"), Fn) <= MaxW) { Lo = Mid; } else { Hi = Mid - 1; } }
			Text = Text.Left(Lo).TrimEnd() + TEXT("…");
		}
		const float Wd = FMath::CeilToFloat(6.0f + 6.0f + 6.0f + D.TextW(Text, Fn) + 8.0f);
		// Above the place first (centred, then hanging right or left of it), then below it, then higher above.
		const FVector2f Try[] = { { -Wd * 0.5f, -30.0f }, { -12.0f, -30.0f }, { -Wd + 12.0f, -30.0f }, { -Wd * 0.5f, 10.0f }, { -12.0f, 10.0f }, { -Wd + 12.0f, 10.0f }, { -Wd * 0.5f, -54.0f } };
		for (const FVector2f& O : Try)
		{
			const FWbRect R(FMath::RoundToFloat(Foot.X + O.X), FMath::RoundToFloat(Foot.Y + O.Y), Wd, TagH);
			if (R.X < Safe.X || R.Y < Safe.Y || R.R() > Safe.R() || R.B() > Safe.B() || Overlap(R, MiniMap, 4.0f)) { continue; }
			bool bFree = true;
			for (const FWbRect& K : Kept) { if (Overlap(R, K, 4.0f)) { bFree = false; break; } }
			if (!bFree) { continue; }
			Kept.Add(R);
			Tags.Add({ R, Foot, Text });
			break;
		}
	}
	for (const FTag& Tg : Tags)
	{
		const FWbRect& R = Tg.R;
		// The leader from the tag's near edge to a small dot on the place, a hairline with a dark edge.
		const bool bAbove = R.B() <= Tg.Foot.Y;
		const float Lx = FMath::Clamp(Tg.Foot.X, R.X + 6.0f, R.R() - 6.0f);
		const float Y0 = bAbove ? R.B() + 1.0f : Tg.Foot.Y, Y1 = bAbove ? Tg.Foot.Y : R.Y - 1.0f;
		if (Y1 > Y0)
		{
			D.Fill(FWbRect(Lx - 1.0f, Y0, 3.0f, Y1 - Y0), P->EdgeLo.MulA(0.55f));
			D.Fill(FWbRect(Lx, Y0, 1.0f, Y1 - Y0), P->Warn.MulA(0.9f));
		}
		D.Fill(FWbRect(Tg.Foot.X - 3.0f, Tg.Foot.Y - 3.0f, 7.0f, 7.0f), P->EdgeLo, 3.5f);
		D.Fill(FWbRect(Tg.Foot.X - 2.0f, Tg.Foot.Y - 2.0f, 5.0f, 5.0f), P->Warn, 2.5f);
		// .wlabel, edged in the warning colour, a small warning dot before the words.
		D.Shadow(R, FWbShadowLayer{ 0.0f, 2.0f, 6.0f, FWbCol(0, 0, 0, 0.25f) });
		D.Stroke(R.Inset(-1.0f), P->EdgeLo, 4.0f, 1.0f, false);
		if (bBlur) { D.Blur(R, 3.0f, 8.0f); }
		D.Fill(R, P->WorldLabel, 3.0f);
		D.Stroke(R, P->Warn.MulA(0.55f), 3.0f, 1.0f, false);
		D.Fill(FWbRect(R.X + 6.0f, R.Y + 7.0f, 6.0f, 6.0f), P->Warn, 3.0f);
		RowText(D, R.X + 18.0f, R.Y, TagH, Tg.Text, Fn, P->Text);
	}
	ToolProblemsDrawn = Tags.Num();
}

void FWbUi::DrawCursorChip()
{
	// The price at the pointer while a plan is in hand (night 3): what it costs (red when it cannot be built or paid), and
	// the big curve it makes. The strip above the bar says the same and why not; this is the glance at the work itself.
	if (Tool.IsEmpty() || ToolCount <= 0 || bDemo || Pointer.X < 0.0f) { return; }
	for (const FSurface& Sf : PrevSurfaces) { if (Sf.R.Contains(Pointer)) { return; } }      // over a pane: the strip says it
	const FWbVmTool* T = nullptr;
	for (const FWbVmTool& Tl : Model.Tools) { if (Tl.Id == Tool) { T = &Tl; } }
	if (!T) { return; }
	const int64 Cost = ToolCost != 0 ? ToolCost : T->Price * ToolCount;
	const bool bRefused = !ToolWhyNot.IsEmpty(), bShort = Cost > Model.Company.Balance && Model.Company.bMoneyKnown;
	const FWbFont F6 = FWbFont::W(600, 12.0f), F4 = FWbFont::W(400, 11.0f);
	const FString Price = Cost < 0 ? WbFmt::Money(-Cost) + TEXT(" back") : WbFmt::Money(Cost);
	FString Curve;
	bool bTight = false;
	if (ToolCurveNeedM > ToolCurveM) { Curve = FString::Printf(TEXT("curve too tight, %s m needed"), *WbFmt::Int(ToolCurveNeedM)); bTight = true; }
	else if (ToolCurveM > 0) { Curve = FString::Printf(TEXT("%s m, %d %s"), *WbFmt::Int(ToolCurveM), ToolCurveKmh, *Model.SpeedUnit); }
	const float PriceW = D.TextW(Price, F6), CurveW = Curve.IsEmpty() ? 0.0f : 8.0f + D.TextW(Curve, F4);
	const float Wd = FMath::CeilToFloat(8.0f + (bRefused ? 12.0f : 0.0f) + PriceW + CurveW + 8.0f);
	FWbRect R(FMath::RoundToFloat(Pointer.X + 18.0f), FMath::RoundToFloat(Pointer.Y + 18.0f), Wd, 20.0f);
	if (R.R() > W - 8.0f) { R.X = FMath::RoundToFloat(Pointer.X - 12.0f - Wd); }
	if (R.B() > H - 104.0f) { R.Y = FMath::RoundToFloat(Pointer.Y - 12.0f - R.H); }
	D.Shadow(R, FWbShadowLayer{ 0.0f, 2.0f, 6.0f, FWbCol(0, 0, 0, 0.25f) });
	D.Stroke(R.Inset(-1.0f), P->EdgeLo, 4.0f, 1.0f, false);
	if (bBlur) { D.Blur(R, 3.0f, 8.0f); }
	D.Fill(R, P->WorldLabel, 3.0f);
	if (bRefused || bShort) { D.Stroke(R, P->Neg.MulA(0.6f), 3.0f, 1.0f, false); }
	float X = R.X + 8.0f;
	if (bRefused) { D.Fill(FWbRect(X, R.Y + 7.0f, 6.0f, 6.0f), P->Neg, 3.0f); X += 12.0f; }
	X += RowText(D, X, R.Y, 20.0f, Price, F6, bRefused || bShort ? P->Neg : Cost < 0 ? P->Pos : P->Text);
	if (!Curve.IsEmpty()) { RowText(D, X + 8.0f, R.Y, 20.0f, Curve, F4, bTight ? P->Warn : P->Text2); }
}
