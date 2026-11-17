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
#include "Ui/WbUiLang.h"
#include "Ui/WbUiEvents.h"
#include "WbCommon.h"

namespace
{
	float RowText(FWbDraw& D, float X, float RowY, float RowH, const FString& S, const FWbFont& F, const FWbCol& C, float LineH = 20.0f)
	{
		return D.Text(X, FWbDraw::Baseline(RowY + (RowH - LineH) * 0.5f, LineH, F.Size), S, F, C);
	}
	TArray<FString> WrapWords(FWbDraw& Dl, const FString& Text, const FWbFont& F, float MaxW)
	{
		TArray<FString> Words, Out;
		WbT(Text).ParseIntoArray(Words, TEXT(" "), true);      // night 5: translated whole, then wrapped
		FString Line;
		for (const FString& Word : Words)
		{
			const FString Try = Line.IsEmpty() ? Word : Line + TEXT(" ") + Word;
			if (!Line.IsEmpty() && Dl.TextW(Try, F) > MaxW) { Out.Add(Line); Line = Word; }
			else { Line = Try; }
		}
		if (!Line.IsEmpty()) { Out.Add(Line); }
		return Out;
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
		// The demand map mode names its own places; the world's labels give way (an alert still speaks).
		bool bWanted = bWorldLabels && (!bDemand || bAlert) && (!T.bOnDemand || It.bHot || It.bSel || bAlert) && (bNamed || It.bHot || It.bSel || bAlert);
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
			for (const FWbShadowLayer& L : P->Shadow) { D.Shadow(R, L, 12.0f); }
			D.Stroke(R.Inset(-1.0f), P->EdgeLo, 13.0f, 1.0f, false);
			if (bBlur) { D.Blur(R, 12.0f, Theme.Px(TEXT("blur"), 22.0f)); }
			D.Fill(R, bBlur ? P->Pane : P->PaneFlat, 12.0f);
			if (It.bHot) { D.Stroke(R, P->Accent, 12.0f, 1.0f, false); }
			Ico(TEXT("why"), R.X + 6.0f, R.Y + 4.0f, 16.0f, P->AccentText);
			RowText(D, R.X + 28.0f, R.Y + 1.0f, 22.0f, T.Alert, Fn, P->Text);
		}
		else
		{
			// .wlabel
			D.Shadow(R, FWbShadowLayer{ 0.0f, 2.0f, 6.0f, FWbCol(0, 0, 0, 0.25f) }, 3.0f);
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
	const FVector2f C(W * 0.5f, TopH + (DockTop - TopH) * 0.5f);
	FVector2f Dir = Toward - C;
	if (Dir.SizeSquared() < 1.0f) { return; }
	const FWbRect Box(22.0f, TopH + 16.0f, W - 44.0f, DockTop - 16.0f - TopH - 16.0f);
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
	for (const FWbShadowLayer& L : P->Shadow) { D.Shadow(R, L, 13.0f); }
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
		D.Shadow(R, FWbShadowLayer{ 0.0f, 2.0f, 6.0f, FWbCol(0, 0, 0, 0.25f) }, 3.0f);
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
		for (const FWbShadowLayer& L : P->Shadow) { D.Shadow(R, L, 12.0f); }
		D.Stroke(R.Inset(-1.0f), P->EdgeLo, 13.0f, 1.0f, false);
		if (bBlur) { D.Blur(R, 12.0f, Theme.Px(TEXT("blur"), 22.0f)); }
		D.Fill(R, bBlur ? P->Pane : P->PaneFlat, 12.0f);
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
	// Quality pass: the line's bridges and tunnels (and tall banks, deep cuttings) carry tags of the same kind, edged in
	// their part's colour, after the problems (docs/ui/building.md 3.2); the first problem names the fix and its key.
	struct FCand { FString Text, Fix; FVector World; int32 Part = -1; };
	TArray<FCand, TInlineAllocator<12>> Cands;
	for (int32 i = 0; i < ToolProblems.Num(); ++i)
	{
		FCand C{ ToolProblems[i].Text, FString(), ToolProblems[i].World, -1 };
		if (i == 0 && ToolLine.bOn && ToolLine.Fixes.Num() > 0) { C.Fix = ToolLine.Fixes[0].Key.IsEmpty() ? KeyText(TEXT("build.fix")) : ToolLine.Fixes[0].Key; }
		Cands.Add(C);
	}
	if (ToolLine.bOn)
	{
		for (int32 i = 0; i < ToolLine.Parts.Num(); ++i)
		{
			const FWbToolPart& Pt = ToolLine.Parts[i];
			if (!Pt.bTag || Pt.bBad) { continue; }
			FString Text = Pt.Label.IsEmpty() ? FString::Printf(TEXT("%s %d m"), PartName(Pt.Kind), FMath::RoundToInt32(Pt.LengthM)) : Pt.Label;
			if (Pt.Cost > 0 && (Pt.Kind == 3 || Pt.Kind == 4)) { Text += TEXT(" \u00B7 ") + WbFmt::Money(Pt.Cost); }
			Cands.Add({ Text, FString(), Pt.World, i });
		}
	}
	if (!Project || Tool.IsEmpty() || Cands.Num() == 0) { return; }
	const FWbFont Fn = FWbFont::W(500, 13.0f);
	const float MaxW = 380.0f, TagH = 22.0f;
	const FWbRect Safe(8.0f, TopH + 8.0f, W - 16.0f, StackTop - 8.0f - TopH - 8.0f);   // under the top strip, over the bottom stack (night 5: the profile too)
	const FWbRect MiniMap(MiniRect.X - 48.0f, MiniRect.Y - 8.0f, W - MiniRect.X + 48.0f, H - MiniRect.Y + 8.0f);
	TArray<FWbRect, TInlineAllocator<16>> Kept;
	for (const FLabelHit& Hit : LabelHits) { Kept.Add(Hit.R); }
	struct FTag { FWbRect R; FVector2f Foot; FString Text, Fix; int32 Part = -1; };
	TArray<FTag, TInlineAllocator<8>> Tags;
	for (const FCand& Pr : Cands)
	{
		if (Tags.Num() >= 6) { break; }
		FVector2f Foot;
		if (!Project(Pr.World, Foot)) { continue; }
		Foot = FVector2f(FMath::RoundToFloat(Foot.X * Scale) / Scale, FMath::RoundToFloat(Foot.Y * Scale) / Scale);
		if (!Safe.Inset(4.0f).Contains(Foot) || MiniMap.Contains(Foot)) { continue; }
		// The same sentence close by is said once.
		bool bSaid = false;
		for (const FTag& Tg : Tags) { if (Tg.Text == Pr.Text && FVector2f::Distance(Tg.Foot, Foot) < 280.0f) { bSaid = true; break; } }
		const float FixW = Pr.Fix.IsEmpty() ? 0.0f : 10.0f + KeyChipWidth(Pr.Fix) + 4.0f + D.TextW(TEXT("fixes it"), Fn);
		if (bSaid) { continue; }
		// A long reason is cut at its first full stop when that sentence fits (it says what is in the way), else to the
		// tag's width; the strip carries the first one whole.
		FString Text = WbT(Pr.Text);      // night 5: translated whole before it is shortened (a cut sentence is not in the table)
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
		const float Wd = FMath::CeilToFloat(6.0f + 6.0f + 6.0f + D.TextW(Text, Fn) + FixW + 8.0f);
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
			Tags.Add({ R, Foot, Text, Pr.Fix, Pr.Part });
			break;
		}
	}
	for (const FTag& Tg : Tags)
	{
		const FWbRect& R = Tg.R;
		const FWbCol Edge = Tg.Part >= 0 ? PartColour(ToolLine.Parts[Tg.Part].Kind) : P->Warn;
		// The leader from the tag's near edge to a small dot on the place, a hairline with a dark edge.
		const bool bAbove = R.B() <= Tg.Foot.Y;
		const float Lx = FMath::Clamp(Tg.Foot.X, R.X + 6.0f, R.R() - 6.0f);
		const float Y0 = bAbove ? R.B() + 1.0f : Tg.Foot.Y, Y1 = bAbove ? Tg.Foot.Y : R.Y - 1.0f;
		if (Y1 > Y0)
		{
			D.Fill(FWbRect(Lx - 1.0f, Y0, 3.0f, Y1 - Y0), P->EdgeLo.MulA(0.55f));
			D.Fill(FWbRect(Lx, Y0, 1.0f, Y1 - Y0), Edge.MulA(0.9f));
		}
		D.Fill(FWbRect(Tg.Foot.X - 3.0f, Tg.Foot.Y - 3.0f, 7.0f, 7.0f), P->EdgeLo, 3.5f);
		D.Fill(FWbRect(Tg.Foot.X - 2.0f, Tg.Foot.Y - 2.0f, 5.0f, 5.0f), Edge, 2.5f);
		// .wlabel, edged in the warning colour, a small warning dot before the words.
		D.Shadow(R, FWbShadowLayer{ 0.0f, 2.0f, 6.0f, FWbCol(0, 0, 0, 0.25f) }, 3.0f);
		D.Stroke(R.Inset(-1.0f), P->EdgeLo, 4.0f, 1.0f, false);
		if (bBlur) { D.Blur(R, 3.0f, 8.0f); }
		D.Fill(R, P->WorldLabel, 3.0f);
		D.Stroke(R, Edge.MulA(0.55f), 3.0f, 1.0f, false);
		D.Fill(FWbRect(R.X + 6.0f, R.Y + 8.0f, 6.0f, 6.0f), Edge, 3.0f);
		const float Tw = RowText(D, R.X + 18.0f, R.Y, TagH, Tg.Text, Fn, P->Text);
		if (!Tg.Fix.IsEmpty())
		{
			KeyChip(R.X + 18.0f + Tw + 10.0f, R.Y + 3.5f, Tg.Fix);
			RowText(D, R.X + 18.0f + Tw + 10.0f + KeyChipWidth(Tg.Fix) + 4.0f, R.Y, TagH, TEXT("fixes it"), Fn, P->AccentText);
		}
	}
	ToolProblemsDrawn = 0;
	for (const FTag& Tg : Tags) { if (Tg.Part < 0) { ++ToolProblemsDrawn; } }
}

void FWbUi::DrawCursorChip()
{
	// The price at the pointer while a plan is in hand (night 3): what it costs (red when it cannot be built or paid), and
	// the big curve it makes. The strip above the bar says the same and why not; this is the glance at the work itself.
	if (Tool.IsEmpty() || (ToolCount <= 0 && !ToolLine.bOn) || bDemo || Pointer.X < 0.0f) { return; }
	for (const FSurface& Sf : PrevSurfaces) { if (Sf.R.Contains(Pointer)) { return; } }      // over a pane: the strip says it
	const FWbVmTool* T = nullptr;
	for (const FWbVmTool& Tl : Model.Tools) { if (Tl.Id == Tool) { T = &Tl; } }
	if (!T) { return; }
	int64 PartsCost = 0;
	for (const FWbToolPart& Pt : ToolLine.Parts) { PartsCost += Pt.Cost; }
	const int64 Cost = ToolCost != 0 ? ToolCost : ToolCount > 0 ? T->Price * ToolCount : PartsCost;
	const bool bRefused = !ToolWhyNot.IsEmpty(), bShort = Cost > Model.Company.Balance && Model.Company.bMoneyKnown;
	const bool bLine = ToolLine.bOn;      // quality pass: a line's chip is its price, large; the strip and the profile say the rest
	// Quality pass: while a line is dragged this is the most readable thing on the screen (the plan's ask at 3440 x 1440).
	const FWbFont F6 = FWbFont::W(600, bLine ? 17.0f : 12.0f), F4 = FWbFont::W(bLine ? 500 : 400, bLine ? 13.0f : 11.0f);
	const FString Price = Cost < 0 ? WbFmt::Money(-Cost) + TEXT(" back") : WbFmt::Money(Cost);
	FString Curve;
	bool bTight = false;
	if (ToolCurveNeedM > ToolCurveM) { Curve = FString::Printf(TEXT("curve too tight, %s m needed"), *WbFmt::Int(ToolCurveNeedM)); bTight = true; }
	else if (ToolCurveM > 0 && !bLine) { Curve = FString::Printf(TEXT("%s m, %d %s"), *WbFmt::Int(ToolCurveM), ToolCurveKmh, *Model.SpeedUnit); }
	if (bToolJoins && !bRefused && !bLine) { Curve = Curve.IsEmpty() ? FString(TEXT("joins")) : TEXT("joins \u00B7 ") + Curve; }
	FString FixKey;
	if (bRefused && bLine && ToolLine.Fixes.Num() > 0) { FixKey = ToolLine.Fixes[0].Key.IsEmpty() ? KeyText(TEXT("build.fix")) : ToolLine.Fixes[0].Key; Curve = TEXT("fixes it"); }
	// Quality pass (the plan's ask): one summary at the pointer for a line: length, climb, steepest, total, the fix key.
	FString Summary;
	if (bLine)
	{
		Summary = FString::Printf(TEXT("%s m"), *WbFmt::Int(FMath::RoundToInt64(ToolLine.LengthM)));
		const int32 Climb = FMath::RoundToInt32(FMath::Max(ToolLine.RiseM, ToolLine.FallM));
		if (Climb > 0) { Summary += FString::Printf(TEXT(" \u00B7 %s %d m"), ToolLine.RiseM >= ToolLine.FallM ? TEXT("climbs") : TEXT("falls"), Climb); }
		if (ToolLine.SteepOneIn > 0) { Summary += FString::Printf(TEXT(" \u00B7 1 in %d"), ToolLine.SteepOneIn); }
	}
	const FWbFont FS = FWbFont::W(500, 15.0f);
	const float SummaryW = Summary.IsEmpty() ? 0.0f : D.TextW(Summary, FS) + 10.0f;
	const float PriceW = D.TextW(Price, F6), CurveW = (Curve.IsEmpty() ? 0.0f : 8.0f + D.TextW(Curve, F4)) + (FixKey.IsEmpty() ? 0.0f : KeyChipWidth(FixKey) + 4.0f);
	const float Pad = bLine ? 12.0f : 8.0f;
	const float Wd = FMath::CeilToFloat(Pad + (bRefused ? 12.0f : 0.0f) + SummaryW + PriceW + CurveW + Pad);
	FWbRect R(FMath::RoundToFloat(Pointer.X + 20.0f), FMath::RoundToFloat(Pointer.Y + 20.0f), Wd, bLine ? 32.0f : 20.0f);
	if (R.R() > W - 8.0f) { R.X = FMath::RoundToFloat(Pointer.X - 12.0f - Wd); }
	if (R.B() > StripTop - 4.0f) { R.Y = FMath::RoundToFloat(Pointer.Y - 12.0f - R.H); }
	D.Shadow(R, FWbShadowLayer{ 0.0f, 2.0f, 6.0f, FWbCol(0, 0, 0, 0.25f) }, bLine ? 5.0f : 3.0f);
	D.Stroke(R.Inset(-1.0f), P->EdgeLo, 4.0f, 1.0f, false);
	if (bBlur) { D.Blur(R, 3.0f, 8.0f); }
	D.Fill(R, bLine ? P->PaneOver : P->WorldLabel, bLine ? 5.0f : 3.0f);
	if (bRefused || bShort) { D.Stroke(R, P->Neg.MulA(0.6f), 3.0f, 1.0f, false); }
	float X = R.X + Pad;
	if (bRefused) { D.Fill(FWbRect(X, R.Y + (R.H - 6.0f) * 0.5f, 6.0f, 6.0f), P->Neg, 3.0f); X += 12.0f; }
	if (!Summary.IsEmpty()) { X += RowText(D, X, R.Y, R.H, Summary, FS, P->Text2) + 10.0f; }
	X += RowText(D, X, R.Y, R.H, Price, F6, bRefused || bShort ? P->Neg : Cost < 0 ? P->Pos : P->Text);
	if (!FixKey.IsEmpty()) { KeyChip(X + 8.0f, R.Y + (R.H - 15.0f) * 0.5f, FixKey); X += 8.0f + KeyChipWidth(FixKey) - 4.0f; }
	if (!Curve.IsEmpty()) { RowText(D, X + 8.0f, R.Y, R.H, Curve, F4, !FixKey.IsEmpty() ? P->AccentText : bTight ? P->Warn : P->Text2); }
}

void FWbUi::RefreshDemandStandIn()
{
	// Until core 2's flows land (Snapshot::flows, docs/core/api.md 19.3), the overlay reads demand the way the core will:
	// bigger and nearer towns more (a gravity rule), served where a line of yours stops in both, carried as those lines
	// carried last month. A stand-in, named in the report; the drawing is the one the real flows will use.
	if (bFlowsReal) { return; }
	Flows.Reset();
	struct FTownAt { FString Id, Name; FVector A; FVector2f Map; int32 People = 0; };
	TArray<FTownAt> Towns;
	for (const FWbWorldThing& T : Things)
	{
		if (T.Type != 0 || T.OpenKind != TEXT("town")) { continue; }
		const FWbVmTown* Tv = nullptr;
		for (const FWbVmTown& Tw : Model.Towns) { if (Tw.Id == T.OpenKey) { Tv = &Tw; } }
		if (!Tv || !Tv->bReal) { continue; }
		Towns.Add({ Tv->Id, Tv->Name, T.Anchor, T.MapPos, Tv->Population });
	}
	auto TownOf = [this](const FString& StationId) { const FWbVmStation* S = Model.RealStation(StationId); return S ? S->Town : FString(); };
	for (int32 i = 0; i < Towns.Num(); ++i)
	{
		for (int32 j = 0; j < Towns.Num(); ++j)
		{
			if (i == j) { continue; }
			const float Km = FMath::Max(0.5f, FVector2f::Distance(Towns[i].Map, Towns[j].Map) / 1000.0f);
			const int32 Potential = FMath::RoundToInt32(0.0009f * float(Towns[i].People) * float(Towns[j].People) / FMath::Pow(Km, 1.4f) / FMath::Max(1.0f, float(Towns[i].People) / 400.0f));
			if (Potential < 3) { continue; }
			FWbVmFlow F;
			F.From = Towns[i].Id; F.To = Towns[j].Id; F.FromName = Towns[i].Name; F.ToName = Towns[j].Name;
			F.A = Towns[i].A; F.B = Towns[j].A; F.Potential = Potential;
			for (const FWbVmLine& L : Model.Lines)
			{
				bool bFrom = false, bTo = false;
				for (const FString& S : L.StopIds) { const FString Tw = TownOf(S); bFrom |= Tw == F.From; bTo |= Tw == F.To; }
				if (bFrom && bTo && L.Vehicles > 0) { F.State = 1; F.CarriedLast += FMath::Min(Potential, L.CarriedLast / 2); }
			}
			F.CarriedLast = FMath::Min(F.CarriedLast, Potential);
			F.Why = F.State == 1
				? FString::Printf(TEXT("About %s people a month would travel from %s to %s. You carried %s of them last month."), *WbFmt::Int(Potential), *F.FromName, *F.ToName, *WbFmt::Int(F.CarriedLast))
				: FString::Printf(TEXT("About %s people a month would travel from %s to %s. You carry none of them: no line of yours connects the two."), *WbFmt::Int(Potential), *F.FromName, *F.ToName);
			Flows.Add(F);
		}
	}
}

void FWbUi::DrawDemand()
{
	// The demand map mode (N). The world recedes (UWbUiSubsystem::UpdateDemandLook) and the county shows who wants to
	// go where: an arc from place to place, bowing to its right (each direction its own, a pair makes a lens), as thick
	// as the people (or tonnes) a month on a log scale. Not served: a white dashed band; carried: a warm solid core in
	// it, as thick as what was carried; waiting and cannot get there: red. A ring and a name at each place, sized by its
	// demand; the biggest flows carry their number. The arc under the pointer lights and says it in a sentence; a click
	// opens its card. All anchored to the world, projected every frame.
	HoverFlow = INDEX_NONE;
	if (!bDemand || !Project || bDemo) { DemandCard.Reset(); return; }
	if (Now - FlowsAt > 2.0) { RefreshDemandStandIn(); FlowsAt = Now; }
	auto Width = [](int32 N) { return N <= 0 ? 0.0f : FMath::Clamp(1.5f + 1.5f * FMath::LogX(10.0f, 1.0f + float(N)), 1.5f, 8.0f); };      // night 5: thinner, one place's flows read
	struct FArc { TArray<FVector2f> Pts; int32 Flow = 0; float Band = 2.0f, Core = 0.0f; FVector2f Mid; };
	TArray<FArc> Arcs;
	struct FNode { FVector At; FString Name, Key; int32 Total = 0; };
	TArray<FNode> Nodes;
	// Quality pass: a region has hundreds of places and a thousand flows; the places by key once a frame (was a search
	// per flow), and only the biggest flows drawn (MaxArcs, by how many want to go), the one under the card always.
	TMap<FString, int32> NodeAt;
	NodeAt.Reserve(256);
	auto Node = [&Nodes, &NodeAt](const FString& Key, const FString& Name, const FVector& At, int32 N)
	{
		if (const int32* I = NodeAt.Find(Key)) { Nodes[*I].Total += N; return; }
		NodeAt.Add(Key, Nodes.Num());
		Nodes.Add(FNode{ At, Name, Key, N });
	};
	int32 Best = INDEX_NONE;
	float BestD = 1e9f;
	// Night 5: the flows of one place only, the town or industry whose card is open (a click on a ring opens
	// it). With none chosen the map shows the places and how much each wants, and says to pick one.
	FString Focus;
	for (int32 i = Windows.Num() - 1; i >= 0; --i)
	{
		const FWbWindow& Win = Windows[i];
		if (!Win.bClosing && (Win.Kind == TEXT("town") || Win.Kind == TEXT("industry"))) { Focus = Win.Key; break; }
	}
	if (Focus != DemandFocusWas) { DemandCard.Reset(); DemandFocusWas = Focus; }
	const bool bFocus = !Focus.IsEmpty();
	const int32 MaxArcs = bFocus ? 14 : 0;
	struct FOther { int32 N = 0, Carried = 0; };
	TMap<FString, FOther> Others;      // the chosen place's partners: how many a month both ways, how many carried
	TArray<int32, TInlineAllocator<512>> Order;
	for (int32 f = 0; f < Flows.Num(); ++f) { if ((Flows[f].Cargo == TEXT("passengers")) != bDemandFreight) { Order.Add(f); } }
	Order.Sort([this](int32 X, int32 Y) { return Flows[X].Potential > Flows[Y].Potential; });
	const FString CardKey = DemandCard.IsSet() ? DemandCard->Key : FString();
	const FWbRect Screen(-200.0f, -200.0f, W + 400.0f, H + 400.0f);
	int32 Drawn = 0;
	for (int32 f : Order)
	{
		const FWbVmFlow& Fl = Flows[f];
		Node(Fl.From, Fl.FromName, Fl.A, Fl.Potential);
		Node(Fl.To, Fl.ToName, Fl.B, Fl.Potential);
		if (bFocus && Fl.From != Focus && Fl.To != Focus) { continue; }
		if (bFocus)
		{
			FOther& O = Others.FindOrAdd(Fl.From == Focus ? Fl.To : Fl.From);
			O.N += Fl.Potential; O.Carried += Fl.CarriedLast;
		}
		const bool bCard = !CardKey.IsEmpty() && CardKey == Fl.From + TEXT(">") + Fl.To;
		if (Drawn >= MaxArcs && !bCard) { continue; }
		const FVector Ab = Fl.B - Fl.A;
		const double Len = Ab.Size2D();
		if (Len < 1.0) { continue; }
		const FVector Side = FVector(Ab.Y, -Ab.X, 0.0).GetSafeNormal() * Len * 0.18;
		const FVector MidW = (Fl.A + Fl.B) * 0.5 + FVector(0.0, 0.0, Len * 0.06) + Side;
		FArc Arc;
		Arc.Flow = f;
		Arc.Band = Width(Fl.Potential);
		Arc.Core = Fl.CarriedLast > 0 ? FMath::Min(Width(Fl.CarriedLast), Arc.Band - 1.0f) : 0.0f;
		// The ends and the middle first: an arc wholly off the screen is not drawn; a short one on screen needs few pieces.
		FVector2f Pa, Pm, Pb;
		if (!Project(Fl.A, Pa) || !Project(MidW, Pm) || !Project(Fl.B, Pb)) { continue; }
		const FWbRect Box(FMath::Min3(Pa.X, Pm.X, Pb.X), FMath::Min3(Pa.Y, Pm.Y, Pb.Y), 0.0f, 0.0f);
		const float Bx1 = FMath::Max3(Pa.X, Pm.X, Pb.X), By1 = FMath::Max3(Pa.Y, Pm.Y, Pb.Y);
		if (Bx1 < Screen.X || By1 < Screen.Y || Box.X > Screen.R() || Box.Y > Screen.B()) { continue; }
		const int32 Pieces = FMath::Clamp(int32((FVector2f::Distance(Pa, Pm) + FVector2f::Distance(Pm, Pb)) / 18.0f) / 2 * 2, 6, 32);
		bool bOk = true;
		Arc.Pts.Reserve(Pieces + 1);
		for (int32 k = 0; k <= Pieces && bOk; ++k)
		{
			const double U = double(k) / Pieces;
			const FVector Pw = Fl.A * (1.0 - U) * (1.0 - U) + MidW * 2.0 * U * (1.0 - U) + Fl.B * U * U;
			FVector2f Px;
			bOk = Project(Pw, Px);
			Arc.Pts.Add(Px);
		}
		for (const FVector2f& Q : Arc.Pts) { if (!FMath::IsFinite(Q.X) || !FMath::IsFinite(Q.Y) || FMath::Abs(Q.X) > 20000.0f || FMath::Abs(Q.Y) > 20000.0f) { bOk = false; break; } }
		if (!bOk) { continue; }
		Arc.Mid = Arc.Pts[Pieces / 2];
		++Drawn;
		for (int32 k = 1; k < Arc.Pts.Num(); ++k)
		{
			const FVector2f P0 = Arc.Pts[k - 1], P1 = Arc.Pts[k], Dv = P1 - P0;
			const float T = FMath::Clamp(FVector2f::DotProduct(In.Mouse - P0, Dv) / FMath::Max(Dv.SizeSquared(), 1.0f), 0.0f, 1.0f);
			const float Dist = FVector2f::Distance(In.Mouse, P0 + Dv * T) - Arc.Band * 0.5f;
			if (Dist < 6.0f && Dist < BestD) { BestD = Dist; Best = f; }
		}
		Arcs.Add(MoveTemp(Arc));
	}
	// Thin first, the thick ones over them, the one under the pointer last.
	Arcs.Sort([](const FArc& X, const FArc& Y) { return X.Band < Y.Band; });
	auto Dashed = [this](const TArray<FVector2f>& Pts, const FWbCol& C, float Wd)
	{
		const float On = 3.0f * Wd + 14.0f, Off = Wd + 8.0f, Period = On + Off;      // longer dashes: fewer pieces to draw
		float Run = 0.0f;
		TArray<FVector2f> Seg;
		for (int32 k = 1; k < Pts.Num(); ++k)
		{
			const FVector2f P0 = Pts[k - 1], P1 = Pts[k];
			const float L = FVector2f::Distance(P0, P1);
			// A piece far off the screen (or a projection gone wild) is not dashed: it once grew a dash list past 2^31
			// points on the region (the busy save) and crashed the game.
			if (!FMath::IsFinite(L) || L > 4000.0f) { if (Seg.Num() > 1) { D.Lines(Seg, P->EdgeLo.MulA(0.5f), Wd + 2.0f); D.Lines(Seg, C, Wd); } Seg.Reset(); Run = 0.0f; continue; }
			float S0 = 0.0f;
			while (S0 < L)
			{
				const float Phase = FMath::Fmod(Run + S0, Period);
				const bool bOnNow = Phase < On;
				const float Step = FMath::Min(L - S0, bOnNow ? On - Phase : Period - Phase);
				const FVector2f Q0 = P0 + (P1 - P0) * (S0 / FMath::Max(L, 0.001f)), Q1 = P0 + (P1 - P0) * ((S0 + Step) / FMath::Max(L, 0.001f));
				if (bOnNow) { if (Seg.Num() == 0) { Seg.Add(Q0); } Seg.Add(Q1); }
				else if (Seg.Num() > 1) { D.Lines(Seg, P->EdgeLo.MulA(0.5f), Wd + 2.0f); D.Lines(Seg, C, Wd); Seg.Reset(); }
				else { Seg.Reset(); }
				S0 += FMath::Max(Step, 0.5f);
			}
			Run = FMath::Fmod(Run + L, Period);
		}
		if (Seg.Num() > 1) { D.Lines(Seg, P->EdgeLo.MulA(0.5f), Wd + 2.0f); D.Lines(Seg, C, Wd); }
	};
	const FWbCol Warm = P->Accent, Unserved = FWbCol(1.0f, 1.0f, 1.0f, 0.82f), Stuck = P->Neg;
	for (const FArc& Arc : Arcs)
	{
		const FWbVmFlow& Fl = Flows[Arc.Flow];
		const bool bHot = Arc.Flow == Best || (DemandCard.IsSet() && DemandCard->Key == Fl.From + TEXT(">") + Fl.To);
		const float Lift = bHot ? 1.5f : 0.0f;
		if (Fl.State == 2)
		{
			D.Lines(Arc.Pts, P->EdgeLo.MulA(0.55f), Arc.Band + 2.0f + Lift);
			D.Lines(Arc.Pts, Stuck, Arc.Band + Lift);
		}
		else
		{
			Dashed(Arc.Pts, Fl.State == 1 ? Unserved.MulA(0.45f) : Unserved.MulA(bHot ? 1.15f : 1.0f), Arc.Band + Lift);
			if (Arc.Core > 0.0f) { D.Lines(Arc.Pts, P->EdgeLo.MulA(0.55f), Arc.Core + 2.0f); D.Lines(Arc.Pts, Warm, Arc.Core + Lift); }
		}
		// the arrow, two thirds along, as wide as the band
		const int32 K = Arc.Pts.Num() * 2 / 3;
		const FVector2f Dir = (Arc.Pts[K] - Arc.Pts[K - 1]).GetSafeNormal(), Sd(-Dir.Y, Dir.X);
		const float S = 5.0f + Arc.Band * 0.9f;
		const FWbCol Ac = Fl.State == 2 ? Stuck : Arc.Core > 0.0f ? Warm : Unserved;
		D.Lines({ Arc.Pts[K] - Dir * S + Sd * S * 0.75f, Arc.Pts[K], Arc.Pts[K] - Dir * S - Sd * S * 0.75f }, Ac, FMath::Clamp(Arc.Band * 0.45f, 2.0f, 5.0f));
	}
	// The places: a ring sized by what leaves and arrives there, and the name beside it. With a place chosen: it and its
	// partners (each with how many a month go between them), the rest small and quiet. A click on a ring opens its card.
	const FWbFont FName6 = FWbFont::W(700, 13.0f), F4 = FWbFont::W(400, 11.0f);
	Nodes.Sort([](const FNode& X, const FNode& Y) { return X.Total > Y.Total; });
	if (bFocus)
	{
		// the chosen one first, then its partners by size, then the rest: names are given out in that order
		Nodes.StableSort([&](const FNode& X, const FNode& Y)
		{
			const int32 Rx = X.Key == Focus ? 0 : Others.Contains(X.Key) ? 1 : 2, Ry = Y.Key == Focus ? 0 : Others.Contains(Y.Key) ? 1 : 2;
			if (Rx != Ry) { return Rx < Ry; }
			if (Rx == 1) { return Others[X.Key].N > Others[Y.Key].N; }
			return X.Total > Y.Total;
		});
	}
	TArray<FWbRect, TInlineAllocator<64>> NameBoxes;
	NameBoxes.Add(FWbRect(16.0f, TopH + 8.0f, 230.0f, 138.0f));       // the legend
	NameBoxes.Add(BottomBand);
	int32 Named = 0;
	for (const FNode& Nd : Nodes)
	{
		FVector2f Px;
		if (!Project(Nd.At, Px) || Px.X < -40.0f || Px.X > W + 40.0f || Px.Y < 30.0f || Px.Y > H + 40.0f) { continue; }
		const bool bIt = bFocus && Nd.Key == Focus;
		const FOther* Partner = bFocus ? Others.Find(Nd.Key) : nullptr;
		const bool bQuiet = bFocus && !bIt && !Partner;
		const float R = bQuiet ? 5.0f : bIt ? 16.0f : FMath::Clamp(7.0f + 4.0f * FMath::LogX(10.0f, 1.0f + float(Partner ? Partner->N : Nd.Total)), 7.0f, 20.0f);
		const FWbRect Ring(Px.X - R - 2.0f, Px.Y - R - 2.0f, 2.0f * R + 4.0f, 2.0f * R + 4.0f);
		const uint32 RingId = MakeId(MakeId(TEXT("demand.place")), GetTypeHash(Nd.Key));
		bool bRingHover = false;
		BeginSurface(RingId, Ring.Inset(-3.0f));
		if (Click(RingId, Ring.Inset(-3.0f), &bRingHover) && Nd.Key.Len() > 1)
		{
			if (bIt) { for (FWbWindow& Win : Windows) { if (Win.Key == Focus && (Win.Kind == TEXT("town") || Win.Kind == TEXT("industry"))) { Close(Win); } } }
			else { Open(Nd.Key[0] == TEXT('i') ? TEXT("industry") : TEXT("town"), Nd.Key); }
		}
		if (bRingHover) { Cursor = EWbCursor::Hand; }
		Mark(TEXT("demand.place:") + Nd.Name, Ring);
		EndSurface();
		const float Dim = bQuiet ? 0.45f : 1.0f;
		D.Fill(Ring, P->EdgeLo.MulA(0.6f * Dim), R + 2.0f);
		D.Fill(FWbRect(Px.X - R, Px.Y - R, 2.0f * R, 2.0f * R), (bIt ? P->Accent : FWbCol(1.0f, 1.0f, 1.0f, 0.95f)).MulA(Dim), R);
		if (R > 5.0f) { D.Fill(FWbRect(Px.X - R + 3.0f, Px.Y - R + 3.0f, 2.0f * R - 6.0f, 2.0f * R - 6.0f), P->EdgeLo.MulA(0.85f), R - 3.0f); }
		if (bRingHover && !bIt) { D.Stroke(Ring.Inset(-2.0f), P->Accent, R + 4.0f, 2.0f, false); }
		if (bQuiet || (!bFocus && Named >= 40)) { continue; }
		// the name and its figure in a dark pill, so it reads over snow, town and arcs alike; beside the ring where there is room
		const FString Fig = FString::Printf(TEXT("%s a month"), *WbFmt::Int(Partner ? Partner->N : Nd.Total));
		const float Nw = D.TextW(Nd.Name, FName6), Fw = D.TextW(Fig, F4);
		const float Bw = FMath::CeilToFloat(FMath::Max(Nw, Fw) + 16.0f), Bh = 36.0f;
		const FVector2f Try[] = { { R + 6.0f, -Bh * 0.5f }, { -R - 6.0f - Bw, -Bh * 0.5f }, { -Bw * 0.5f, R + 6.0f }, { -Bw * 0.5f, -R - 6.0f - Bh } };
		bool bPlaced = false;
		FWbRect NameBox;
		for (const FVector2f& O : Try)
		{
			NameBox = FWbRect(FMath::RoundToFloat(Px.X + O.X), FMath::RoundToFloat(Px.Y + O.Y), Bw, Bh);
			bool bRoom = NameBox.X > 4.0f && NameBox.R() < W - 4.0f && NameBox.Y > TopH && NameBox.B() < H - 4.0f;
			for (const FWbRect& Kb : NameBoxes) { if (!bRoom) { break; } if (Overlap(NameBox, Kb, 4.0f)) { bRoom = false; } }
			if (bRoom) { bPlaced = true; break; }
		}
		if (!bPlaced) { continue; }
		NameBoxes.Add(NameBox);
		NameBoxes.Add(Ring);
		++Named;
		D.Fill(NameBox, FWbCol(0.07f, 0.075f, 0.085f, bIt ? 0.94f : 0.84f), 7.0f);
		if (bIt) { D.Stroke(NameBox, P->Accent.MulA(0.8f), 7.0f, 1.0f, false); }
		D.Text(NameBox.X + 8.0f, NameBox.Y + 16.0f, Nd.Name, FName6, FWbCol(1.0f, 1.0f, 1.0f, 1.0f));
		D.Text(NameBox.X + 8.0f, NameBox.Y + 30.0f, Fig, F4, Partner && Partner->Carried > 0 ? Warm : FWbCol(1.0f, 1.0f, 1.0f, 0.78f));
	}
	if (!bFocus)
	{
		// Nothing chosen: one calm line under the top strip says what to do.
		const FString Say = bDemandFreight ? TEXT("Click a town or an industry to see where its goods want to go") : TEXT("Click a town or an industry to see where its people want to go");
		const FWbFont Fs = FWbFont::W(500, 13.0f);
		const float Sw = FMath::CeilToFloat(D.TextW(Say, Fs) + 24.0f + 22.0f);
		const FWbRect Sr(FMath::RoundToFloat((W - Sw) * 0.5f), TopH + 14.0f, Sw, 32.0f);
		BeginSurface(MakeId(TEXT("demand.say")), Sr);
		Pane(Sr, false, 16.0f);
		Ico(TEXT("demand"), Sr.X + 12.0f, Sr.Y + 8.0f, 16.0f, P->AccentText);
		D.TextBox(Sr.X + 34.0f, Sr.Y + 6.0f, 20.0f, Say, Fs, P->Text);
		Mark(TEXT("demand.say"), Sr);
		EndSurface();
	}
	// Under the pointer: the arc takes the click (a small surface at the pointer, so the world does not), and its tag.
	if (Best != INDEX_NONE)
	{
		HoverFlow = Best;
		const FWbVmFlow& Fl = Flows[Best];
		const uint32 Id = MakeId(TEXT("demand.arc"));
		const FWbRect Grab(In.Mouse.X - 12.0f, In.Mouse.Y - 12.0f, 24.0f, 24.0f);
		BeginSurface(Id, Grab);
		if (Click(Id, Grab)) { DemandCard = FDemandCard{ Fl.From + TEXT(">") + Fl.To, Now }; }
		EndSurface();
		Cursor = EWbCursor::Hand;
		if (!DemandCard.IsSet() || DemandCard->Key != Fl.From + TEXT(">") + Fl.To)
		{
			const FString Head = Fl.FromName + TEXT(" \u2192 ") + Fl.ToName;
			const FString Fig = Fl.CarriedLast > 0 ? FString::Printf(TEXT("%s a month · %s carried"), *WbFmt::Int(Fl.Potential), *WbFmt::Int(Fl.CarriedLast)) : FString::Printf(TEXT("%s a month"), *WbFmt::Int(Fl.Potential));
			const FWbFont F6 = FWbFont::W(600, 12.0f);
			const float Wd = FMath::CeilToFloat(D.TextW(Head, F6) + 14.0f + D.TextW(Fig, F4) + 20.0f);
			FWbRect R(FMath::RoundToFloat(In.Mouse.X + 16.0f), FMath::RoundToFloat(In.Mouse.Y + 16.0f), Wd, 26.0f);
			if (R.R() > W - 8.0f) { R.X = In.Mouse.X - 12.0f - Wd; }
			D.Shadow(R, FWbShadowLayer{ 0.0f, 2.0f, 8.0f, FWbCol(0, 0, 0, 0.35f) }, 6.0f);
			D.Fill(R, bBlur ? P->Pane : P->PaneFlat, 6.0f);
			if (Fl.State == 2 || Fl.CarriedLast > 0) { D.Stroke(R, Fl.State == 2 ? Stuck : Warm, 6.0f, 1.0f, false); }
			const float Hw = RowText(D, R.X + 10.0f, R.Y + 3.0f, 20.0f, Head, F6, P->Text);
			RowText(D, R.X + 10.0f + Hw + 14.0f, R.Y + 3.0f, 20.0f, Fig, F4, P->Text2);
		}
	}
	// The card of the flow last clicked: at its arc's middle, what it is in a sentence; a click elsewhere puts it away.
	if (DemandCard.IsSet())
	{
		const FWbVmFlow* Fl = Flows.FindByPredicate([&](const FWbVmFlow& X) { return X.From + TEXT(">") + X.To == DemandCard->Key; });
		const FArc* Arc = Fl ? Arcs.FindByPredicate([&](const FArc& X) { return &Flows[X.Flow] == Fl; }) : nullptr;
		if (!Fl || !Arc) { DemandCard.Reset(); }
		else
		{
			const FWbFont F6 = FWbFont::W(600, 13.0f), FBig = FWbFont::W(700, 22.0f), F5 = FWbFont::W(500, 12.0f);
			const float Wd = 320.0f;
			TArray<FString> WhyLines = WrapWords(D, Fl->Why, F4, Wd - 24.0f);
			const float Ht = 12.0f + 20.0f + 30.0f + 18.0f + (Fl->Waiting > 0 ? 18.0f : 0.0f) + 8.0f + 15.0f * WhyLines.Num() + 12.0f;
			FWbRect R(FMath::RoundToFloat(Arc->Mid.X - Wd * 0.5f), FMath::RoundToFloat(Arc->Mid.Y - Ht - 16.0f), Wd, Ht);
			R.X = FMath::Clamp(R.X, 8.0f, W - 8.0f - Wd); R.Y = FMath::Clamp(R.Y, TopH + 6.0f, CardsTop - 8.0f - Ht);
			const uint32 Id = MakeId(TEXT("demand.card"));
			BeginSurface(Id, R);
			for (const FWbShadowLayer& L : P->Shadow) { D.Shadow(R, L, 10.0f); }
			D.Stroke(R.Inset(-1.0f), P->EdgeLo, 9.0f, 1.0f, false);
			if (bBlur) { D.Blur(R, 10.0f, Theme.Px(TEXT("blur"), 22.0f)); }
			D.Fill(R, bBlur ? P->Pane : P->PaneFlat, 10.0f);
			if (Fl->State == 2 || Fl->CarriedLast > 0) { D.Stroke(R, Fl->State == 2 ? Stuck : Warm, 10.0f, 1.0f, false); }
			float Y = R.Y + 10.0f;
			D.TextBox(R.X + 12.0f, Y, 20.0f, Fl->FromName + TEXT(" \u2192 ") + Fl->ToName, F6, P->Text);
			const FWbRect Close(R.R() - 26.0f, R.Y + 8.0f, 18.0f, 18.0f);
			bool bCloseHover = false;
			if (Click(MakeId(TEXT("demand.card.close")), Close, &bCloseHover)) { DemandCard.Reset(); }
			Ico(TEXT("close"), Close.X + 3.0f, Close.Y + 3.0f, 12.0f, bCloseHover ? P->Text : P->Text3);
			Y += 22.0f;
			const FString Big = WbFmt::Int(Fl->Potential);
			const float Bw = D.TextBox(R.X + 12.0f, Y, 30.0f, Big, FBig, Fl->CarriedLast > 0 ? Warm : P->Text);
			D.TextBox(R.X + 12.0f + Bw + 8.0f, Y + 6.0f, 20.0f, bDemandFreight ? TEXT("a month to move") : TEXT("a month want to go"), F5, P->Text2);
			Y += 30.0f;
			D.TextBox(R.X + 12.0f, Y, 18.0f, Fl->CarriedLast > 0 ? FString::Printf(TEXT("You carried %s last month."), *WbFmt::Int(Fl->CarriedLast)) : FString(TEXT("You carry none of them yet.")), F5, Fl->CarriedLast > 0 ? P->AccentText : P->Text2);
			Y += 18.0f;
			if (Fl->Waiting > 0) { D.TextBox(R.X + 12.0f, Y, 18.0f, FString::Printf(TEXT("%s are waiting at your stations."), *WbFmt::Int(Fl->Waiting)), F5, Fl->State == 2 ? Stuck : P->Text2); Y += 18.0f; }
			Y += 8.0f;
			for (const FString& Ln : WhyLines) { D.TextBox(R.X + 12.0f, Y, 15.0f, Ln, F4, P->Text3); Y += 15.0f; }
			if (DemandCard.IsSet() && In.Pressed[0] && !R.Contains(In.Mouse) && Best == INDEX_NONE && Now - DemandCard->At > 0.2) { DemandCard.Reset(); }
			Mark(TEXT("demand.card"), R);
			EndSurface();
		}
	}
	// The legend, quiet, under the top bar on the left: what the arcs mean, people or freight, and the key.
	{
		const FWbFont F6 = FWbFont::W(600, 11.0f);
		const FWbRect R(16.0f, TopH + 8.0f, 230.0f, 138.0f);
		BeginSurface(MakeId(TEXT("demand.legend")), R);
		Pane(R);
		Ico(TEXT("demand"), R.X + 10.0f, R.Y + 8.0f, 16.0f, P->Text);
		D.TextBox(R.X + 32.0f, R.Y + 6.0f, 20.0f, bFlowsReal ? TEXT("Demand") : TEXT("Demand (an estimate)"), F6, P->Text);
		KeyChip(R.R() - 10.0f - KeyChipWidth(KeyText(TEXT("view.demand"))), R.Y + 8.0f, KeyText(TEXT("view.demand")));
		if (Arcs.Num() == 0 && !bFocus) { D.TextBox(R.X + 10.0f, R.Y + 34.0f, 18.0f, TEXT("Click a town or an industry."), F4, P->Text2); }
		else if (Arcs.Num() == 0) { D.TextBox(R.X + 10.0f, R.Y + 34.0f, 18.0f, bDemandFreight ? TEXT("No freight to move yet.") : TEXT("No one would travel yet."), F4, P->Text3); }
		else
		{
			const float Y0 = R.Y + 34.0f;
			D.Lines({ { R.X + 10.0f, Y0 + 9.0f }, { R.X + 30.0f, Y0 + 9.0f } }, Warm, 4.0f);
			D.TextBox(R.X + 40.0f, Y0, 18.0f, TEXT("Carried by your lines"), F4, P->Text2);
			D.Lines({ { R.X + 10.0f, Y0 + 27.0f }, { R.X + 17.0f, Y0 + 27.0f } }, Unserved, 4.0f);
			D.Lines({ { R.X + 22.0f, Y0 + 27.0f }, { R.X + 30.0f, Y0 + 27.0f } }, Unserved, 4.0f);
			D.TextBox(R.X + 40.0f, Y0 + 18.0f, 18.0f, TEXT("Would travel, not served"), F4, P->Text2);
			D.Lines({ { R.X + 10.0f, Y0 + 45.0f }, { R.X + 30.0f, Y0 + 45.0f } }, Stuck, 4.0f);
			D.TextBox(R.X + 40.0f, Y0 + 36.0f, 18.0f, TEXT("Waiting, cannot get there"), F4, P->Text2);
			D.TextBox(R.X + 10.0f, Y0 + 54.0f, 18.0f, TEXT("Thicker: more a month. Click a flow."), F4, P->Text3);
		}
		const TCHAR* const FlowKinds[2] = { TEXT("People"), TEXT("Freight") };
		float Cx = R.X + 10.0f;
		for (int32 k = 0; k < 2; ++k)
		{
			const float Cw = D.TextW(FlowKinds[k], F6) + 18.0f;
			const FWbRect C(Cx, R.B() - 28.0f, Cw, 20.0f);
			const uint32 Id = MakeId(MakeId(TEXT("demand.kind")), uint32(k));
			bool bHover = false;
			const bool bOn = (k == 1) == bDemandFreight;
			if (Click(Id, C, &bHover)) { bDemandFreight = k == 1; DemandCard.Reset(); }
			Mark(FString(TEXT("demand:")) + FlowKinds[k], C);
			D.Fill(C, bOn ? P->Select : bHover ? P->Hover : P->Raise, 10.0f);
			D.TextBox(C.X, C.Y, 20.0f, FlowKinds[k], F6, bOn ? P->AccentText : P->Text2, C.W, 0.5f);
			Cx += Cw + 6.0f;
		}
		EndSurface();
	}
}

namespace WbUiEvents
{
	namespace { TArray<FEvent>& Queue() { static TArray<FEvent> Q; return Q; } TArray<FEvent>& NewsQueue() { static TArray<FEvent> Q; return Q; } }
	void Push(uint8 Type, uint32 A, uint32 B, uint32 C, uint32 D, int64 Value)
	{
		// Only what the interface answers: money at a station (CargoDelivered 6, CargoTransferred 80), first arrivals (81).
		if (Type == 81 || Type == 23 || Type == 24) { if (NewsQueue().Num() < 32) { NewsQueue().Add(FEvent{ Type, A, B, C, D, Value }); } return; }
		if (Type != 6 && Type != 80) { return; }
		TArray<FEvent>& Q = Queue();
		if (Q.Num() < 256) { Q.Add(FEvent{ Type, A, B, C, D, Value }); }
	}
	void Drain(TArray<FEvent>& Out) { Out = MoveTemp(Queue()); Queue().Reset(); }
	void DrainNews(TArray<FEvent>& Out) { Out = MoveTemp(NewsQueue()); NewsQueue().Reset(); }
}

void FWbUi::DrawPops()
{
	// What a delivery paid rises from the station, in the money colour, and fades: the game answers the moment it pays.
	// A change to another line says so. Several at once at one station add up into one. Only stations on the screen.
	TArray<WbUiEvents::FEvent> Got;
	WbUiEvents::Drain(Got);
	if (bDemo || !bWorldLabels) { Pops.Reset(); return; }
	for (const WbUiEvents::FEvent& E : Got)
	{
		if (E.Value <= 0) { continue; }
		const FString Key = FString::Printf(TEXT("s%u"), E.B);
		const FWbWorldThing* St = nullptr;
		for (const FWbWorldThing& T : Things) { if (T.Type == 1 && T.OpenKey == Key) { St = &T; } }
		if (!St) { continue; }
		const bool bChange = E.Type == 80;
		FWbPop* Same = Pops.FindByPredicate([&](const FWbPop& Pp) { return Pp.Station == Key && Pp.bChange == bChange && Now - Pp.Born < 0.4; });
		if (Same) { Same->Value += E.Value; continue; }
		if (Pops.Num() >= 12) { Pops.RemoveAt(0); }
		Pops.Add(FWbPop{ St->Anchor, E.Value, Now, bChange, Key });
	}
	const FWbFont F6 = FWbFont::W(600, 13.0f), F4 = FWbFont::W(400, 11.0f);
	for (int32 i = Pops.Num() - 1; i >= 0; --i)
	{
		const FWbPop& Pp = Pops[i];
		const float Age = float(Now - Pp.Born);
		if (Age > 2.4f) { Pops.RemoveAt(i); continue; }
		FVector2f Px;
		if (!Project || !Project(Pp.At, Px) || Px.X < 0.0f || Px.X > W || Px.Y < 40.0f || Px.Y > H - 60.0f) { continue; }
		const float Rise = 34.0f * (1.0f - FMath::Pow(1.0f - FMath::Min(Age / 2.4f, 1.0f), 2.0f));
		const float A = Age < 0.15f ? Age / 0.15f : Age > 1.5f ? FMath::Max(0.0f, 1.0f - (Age - 1.5f) / 0.9f) : 1.0f;
		const FString Money = TEXT("+") + WbFmt::Money(Pp.Value);
		const float Mw = D.TextW(Money, F6), Cw = Pp.bChange ? 6.0f + D.TextW(TEXT("change"), F4) : 0.0f;
		const float X0 = FMath::RoundToFloat(Px.X - (Mw + Cw) * 0.5f), Y0 = FMath::RoundToFloat(Px.Y - 46.0f - Rise);
		// a dark halo under the figure so it reads on any roof
		D.Text(X0 + 1.0f, Y0 + 1.0f, Money, F6, P->EdgeLo.MulA(0.7f * A));
		D.Text(X0, Y0, Money, F6, P->Pos.MulA(A));
		if (Pp.bChange) { D.Text(X0 + Mw + 6.0f + 1.0f, Y0 + 1.0f, TEXT("change"), F4, P->EdgeLo.MulA(0.7f * A)); D.Text(X0 + Mw + 6.0f, Y0, TEXT("change"), F4, P->Text.MulA(A)); }
	}
}
