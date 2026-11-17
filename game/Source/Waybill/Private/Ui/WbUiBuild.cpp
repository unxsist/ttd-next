// Quality pass: the strip above the build bar for the tools that lay a line (track, road), its side profile, and the
// building keys (docs/ui/building.md 3.2 to 3.5, build-lead's design). Everything here reads FWbUi::ToolLine, which
// the subsystem copies from the world's tool (FWbBuildState) every frame a plan is shown.
//
//   [shape: Straight first  W] [height: Follows the land  E] [gradient: 1 in 8  G] | Track 640 m · climbs 29 m · steepest
//   1 in 11 · ● cutting 120 m · ● viaduct 48 m · £12,400            (or: Why not? A house stands here.  [F] Stop before it)
//
// The side profile stands over the strip while the button is down: the land as a filled band, water, the line over it
// coloured by what carries it (bank, cutting, bridge with its piers, tunnel), the steepest stretch named, the heights
// at both ends and how far the player moved the end.
#include "Ui/WbUi.h"
#include "Ui/WbUiLang.h"
#include "WbCommon.h"

namespace
{
	/** Night 5: a sentence in the language in use, in lines no wider than MaxW (the first FirstIndent shorter). */
	TArray<FString> StripWrap(FWbDraw& D, const FString& Text, const FWbFont& F, float MaxW, float FirstIndent)
	{
		TArray<FString> Words, Out;
		WbT(Text).ParseIntoArray(Words, TEXT(" "), true);
		FString Line;
		float Limit = MaxW - FirstIndent;
		for (const FString& Word : Words)
		{
			const FString Try = Line.IsEmpty() ? Word : Line + TEXT(" ") + Word;
			if (!Line.IsEmpty() && D.TextW(Try, F) > Limit) { Out.Add(Line); Line = Word; Limit = MaxW; }
			else { Line = Try; }
		}
		if (!Line.IsEmpty()) { Out.Add(Line); }
		return Out;
	}
	float LineRowText(FWbDraw& D, float X, float RowY, float RowH, const FString& S, const FWbFont& F, const FWbCol& C, float LineH = 20.0f)
	{
		return D.Text(X, FWbDraw::Baseline(RowY + (RowH - LineH) * 0.5f, LineH, F.Size), S, F, C);
	}
	FString Metres(double M) { return FString::Printf(TEXT("%s m"), *WbFmt::Int(FMath::RoundToInt64(M))); }
	const TCHAR* const HeightNames[3] = { TEXT("Follows the land"), TEXT("Keeps level"), TEXT("No bridges or tunnels") };
	const TCHAR* const HeightDescs[3] = {
		TEXT("Climbs with the land as far as the gradient allows; banks, cuttings, bridges and tunnels where it cannot."),
		TEXT("Holds the starting height: bridges over the low ground, tunnels through the high."),
		TEXT("Banks and cuttings only: it climbs as it can and says where it falls short.") };
}

FWbCol FWbUi::PartColour(uint8 Kind)
{
	// Data colours shared with the world's ghost (build-lead): what carries the line. Never the accent.
	switch (Kind)
	{
	case 1: return FWbCol::Hex(0xC8964A);    // embankment: ochre
	case 2: return FWbCol::Hex(0x9C7653);    // cutting: umber
	case 3: return FWbCol::Hex(0x7FA7CF);    // bridge: steel blue
	case 4: return FWbCol::Hex(0x9B87D6);    // tunnel: violet
	case 6: return FWbCol::Hex(0x8F9AA6);    // a levelled site
	case 8: return FWbCol::Hex(0x3AA79F);    // the player's own line relaid to meet it: teal
	case 9: return FWbCol::Hex(0xB07A6A);    // houses bought and cleared: brick
	default: return FWbCol::Hex(0xA9B1BC);   // on the ground, a crossing, a road
	}
}

const TCHAR* FWbUi::PartName(uint8 Kind)
{
	static const TCHAR* const Names[] = { TEXT("on the ground"), TEXT("embankment"), TEXT("cutting"), TEXT("bridge"), TEXT("tunnel"), TEXT("level crossing"), TEXT("levelled site"), TEXT("road"), TEXT("relaid"), TEXT("houses cleared") };
	return Kind < UE_ARRAY_COUNT(Names) ? Names[Kind] : TEXT("");
}

bool FWbUi::BuildKey(const FKey& Key, bool bShift)
{
	// Night 4 (docs/ui/keys.md): a tool's keys are letters nothing else uses: T turn or shape, K height (Shift: gradient),
	// M double track (Shift: signals with it), Tab the tool's next choice, PgUp / PgDn the end, Enter the fix. The camera's
	// W A S D, Q E, R F, Z X and G are never taken, so it moves while a tool is in hand.
	if (Tool.IsEmpty() || !OnBuildKey || bDemo) { return false; }
	const bool bTrack = Tool == TEXT("track"), bRoad = Tool == TEXT("road");
	static const TCHAR* const Turnable[] = { TEXT("station"), TEXT("depot"), TEXT("road.stop"), TEXT("road.bay"), TEXT("road.depot"), TEXT("water.quay"), TEXT("water.shipyard"), TEXT("water.lock"), TEXT("air.airport") };
	bool bTurnable = false;
	for (const TCHAR* Tn : Turnable) { bTurnable |= Tool == Tn; }
	if (bTrack && bShift && KeyIs(Key, TEXT("build.shape"))) { OnBuildKey(TEXT("curves")); return true; }   // night 5: the curve size
	if (KeyIs(Key, TEXT("build.shape")))
	{
		if (bTrack) { SetTool(Tool, (FMath::Clamp(ToolOption, 0, 2) + 1) % 3); return true; }
		if (bRoad) { OnBuildKey(TEXT("shape")); return true; }
		if (bTurnable) { OnBuildKey(TEXT("turn")); return true; }
		return false;
	}
	if (bTrack && KeyIs(Key, TEXT("build.height"))) { OnBuildKey(bShift ? TEXT("grade") : TEXT("height")); return true; }
	if (bTrack && KeyIs(Key, TEXT("build.tracks")))
	{
		if (bShift && ToolLine.SignalEvery >= 0) { OnBuildKey(TEXT("signals")); return true; }
		if (!bShift && ToolLine.Tracks > 0) { OnBuildKey(TEXT("tracks")); return true; }
		return false;
	}
	if (KeyIs(Key, TEXT("build.option")))
	{
		for (const FWbVmTool& T : Model.Tools)
		{
			if (T.Id != Tool) { continue; }
			if (bTrack || T.Options.Num() < 2) { return false; }
			for (int32 Step = 1; Step <= T.Options.Num(); ++Step)
			{
				const int32 Next = (ToolOption + Step) % T.Options.Num();
				if (OptionShown(T, Next)) { if (Next != ToolOption) { SetTool(Tool, Next); } return true; }
			}
			return true;
		}
		return false;
	}
	if (ToolLine.bDragging && KeyIs(Key, TEXT("build.raise"))) { OnBuildKey(TEXT("raise")); return true; }
	if (ToolLine.bDragging && KeyIs(Key, TEXT("build.lower"))) { OnBuildKey(TEXT("lower")); return true; }
	if (ToolLine.bOn && ToolLine.Fixes.Num() > 0 && KeyIs(Key, TEXT("build.fix"))) { OnBuildKey(TEXT("fix")); return true; }
	return false;
}

FWbRect FWbUi::DrawLineStrip(const FWbVmTool& T, float Show)
{
	const bool bTrack = T.Id == TEXT("track");
	const FWbToolLine& L = ToolLine;
	const FWbFont F6 = FWbFont::W(600, 13.0f), F5 = FWbFont::W(500, 13.0f), F4 = FWbFont::W(400, 13.0f);
	// ---- the settings, each a chip with its value and its key; a click steps it, its tooltip names every choice
	struct FChip { FString Icon, Value, Key, Title, Desc; const TCHAR* Do; };
	TArray<FChip, TInlineAllocator<3>> Chips;
	if (bTrack)
	{
		const int32 Sh = FMath::Clamp(ToolOption, 0, 2);
		static const TCHAR* const ShapeNames[3] = { TEXT("Straight first"), TEXT("Slant first"), TEXT("Find a way") };
		Chips.Add({ IconOr(Sh == 2 ? TEXT("smooth_curve") : Sh == 1 ? TEXT("bend_late") : TEXT("bend_first"), TEXT("track")), ShapeNames[Sh], KeyText(TEXT("build.shape")),
			TEXT("Shape of the route"), TEXT("Straight first runs straight on, then slants across to the pointer; slant first slants at once; find a way goes round houses, works and stations. The key steps through them, also while dragging."), TEXT("shape") });
	}
	else
	{
		// The road: what kind (the tool's option) and how it finds its way.
		const bool bMain = ToolOption == 1;
		Chips.Add({ IconOr(TEXT("road_piece"), TEXT("road")), bMain ? TEXT("Main road") : TEXT("Street"), KeyText(TEXT("build.option")),
			TEXT("Kind of road"), TEXT("A street is what towns build; a main road is wider, for traffic between towns."), TEXT("class") });
		Chips.Add({ IconOr(L.bBendLate ? TEXT("bend_late") : TEXT("bend_first"), TEXT("road")), L.bBendLate ? TEXT("Slant first") : TEXT("Straight first"), KeyText(TEXT("build.shape")),
			TEXT("Shape of the road"), TEXT("Straight first runs straight on, then turns toward the pointer; slant first turns at once. The road goes round houses and water and joins the streets either way."), TEXT("shape") });
	}
	if (bTrack)
	{
		const int32 Hm = FMath::Clamp(int32(L.HeightMode), 0, 2);
		Chips.Add({ IconOr(Hm == 1 ? TEXT("stay_level") : Hm == 2 ? TEXT("embankment") : TEXT("gradient"), TEXT("track")), HeightNames[Hm], KeyText(TEXT("build.height")),
			TEXT("Height"), FString::Printf(TEXT("%s The key steps through: follows the land, keeps level, no bridges or tunnels."), HeightDescs[Hm]), TEXT("height") });
		if (L.Tracks > 0)
		{
			Chips.Add({ IconOr(TEXT("track"), TEXT("track")), L.Tracks == 2 ? TEXT("Double") : TEXT("Single"), KeyText(TEXT("build.tracks")),
				TEXT("Single or double track"), TEXT("Double lays a second line on the left, level with the first and sharing its bridges and tunnels."), TEXT("tracks") });
		}
		if (L.SignalEvery >= 0)
		{
			Chips.Add({ IconOr(TEXT("signals"), TEXT("track")), L.SignalEvery > 0 ? FString::Printf(TEXT("Signals every %d"), L.SignalEvery) : FString(TEXT("No signals")), TEXT("Shift+") + KeyText(TEXT("build.tracks")),
				TEXT("Signals laid with the track"), TEXT("Every so many pieces a signal, so trains can follow each other; on double track each line runs one way, on the left. The key steps through none, 8, 4 and 16."), TEXT("signals") });
		}
		{   // night 5 (track): the big curves' size, Shift+T steps it
			static const TCHAR* const CurveNames[4] = { TEXT("Widest curves"), TEXT("Tight curves"), TEXT("Normal curves"), TEXT("Wide curves") };
			const int32 Cs = FMath::Clamp(L.CurveSize, 0, 3);
			Chips.Add({ IconOr(TEXT("smooth_curve"), TEXT("track")), CurveNames[Cs], TEXT("Shift+") + KeyText(TEXT("build.shape")),
				TEXT("Curve size"), TEXT("Where the line turns it takes a curve: the widest of three that fits, or always tight (100 m), normal (200 m) or wide (400 m); a guideway 400, 800 or 1,600 m. A chosen size runs the end on until it fits. Ctrl-drag beside a line lays a second track; Alt crosses a road on the level instead of bridging it."), TEXT("curves") });
		}
		const int32 OneIn = 8 * FMath::Max(L.GradeTiles, 1);
		Chips.Add({ IconOr(TEXT("gradient"), TEXT("track")), FString::Printf(TEXT("1 in %d"), OneIn), TEXT("Shift+") + KeyText(TEXT("build.height")),
			TEXT("Steepest gradient"), TEXT("How steep the line may climb: 1 in 8 is the steepest a train manages, 1 in 16 gentler, 1 in 32 gentle enough for any train at speed."), TEXT("grade") });
	}
	// ---- the readout as runs of text
	struct FRun { FString S; FWbFont F; FWbCol C; float Dot = 0.0f; FWbCol DotC; uint8 Kind = 0; };
	TArray<FRun> Runs;
	const auto Sep = [&]() { Runs.Add({ TEXT(" · "), F4, P->Text3 }); };
	int64 PartsCost = 0;
	for (const FWbToolPart& Pt : L.Parts) { PartsCost += Pt.Cost; }
	const int64 Cost = ToolCost != 0 ? ToolCost : ToolCount > 0 ? T.Price * ToolCount : PartsCost;
	if (!L.bDragging) { bTeachDrag = false; }
	if (L.bOn)
	{
		// What it is: "Track 640 m · climbs 29 m · steepest 1 in 11"
		Runs.Add({ FString::Printf(TEXT("%s %s"), bTrack ? TEXT("Track") : *T.Name, *Metres(L.LengthM)), F6, P->Text });
		const int32 Rise = FMath::RoundToInt32(L.RiseM), Fall = FMath::RoundToInt32(L.FallM);
		if (Rise > 0) { Sep(); Runs.Add({ FString::Printf(TEXT("climbs %d m"), Rise), F4, P->Text }); }
		if (Fall > 0) { Sep(); Runs.Add({ FString::Printf(TEXT("falls %d m"), Fall), F4, P->Text }); }
		if (Rise <= 0 && Fall <= 0) { Sep(); Runs.Add({ TEXT("level"), F4, P->Text2 }); }
		if (L.SteepOneIn > 0) { Sep(); Runs.Add({ FString::Printf(TEXT("steepest 1 in %d"), L.SteepOneIn), F4, L.SteepOneIn < 12 ? P->Warn : P->Text2 }); }
		if (!L.Joins.IsEmpty()) { Sep(); Runs.Add({ L.Joins, F4, P->Text2 }); }
		// What carries it, by kind (the profile shows them in order): "● cutting 120 m, 6 m deep"
		struct FKindSum { double M = 0.0, Ext = 0.0; int32 N = 0; bool bBad = false; };
		FKindSum Sum[10];
		for (const FWbToolPart& Pt : L.Parts) { if (Pt.Kind < 10) { FKindSum& K = Sum[Pt.Kind]; K.M += Pt.LengthM; K.Ext = FMath::Max(K.Ext, Pt.ExtentM); ++K.N; K.bBad |= Pt.bBad; } }
		static const uint8 Order[] = { 1, 2, 3, 4, 5, 6, 8, 9 };
		for (uint8 K : Order)
		{
			if (Sum[K].N == 0) { continue; }
			FString S = FString::Printf(TEXT("%s %s"), PartName(K), *Metres(Sum[K].M));
			if ((K == 1 || K == 3) && Sum[K].Ext >= 1.0) { S += FString::Printf(TEXT(", %d m high"), FMath::RoundToInt32(Sum[K].Ext)); }
			if (K == 2 && Sum[K].Ext >= 1.0) { S += FString::Printf(TEXT(", %d m deep"), FMath::RoundToInt32(Sum[K].Ext)); }
			if (K == 5) { S = Sum[K].N > 1 ? FString::Printf(TEXT("%d level crossings"), Sum[K].N) : FString(TEXT("level crossing")); }
			Runs.Add({ TEXT("   "), F4, P->Text3 });
			Runs.Add({ S, F4, Sum[K].bBad ? P->Neg : P->Text2, 6.0f, PartColour(K), K });
		}
		// The first builds teach: the first bank, cutting, bridge or tunnel of a drag says why the tool chose it (its dot
		// pulses once), until three lines have been built.
		TeachLine.Reset();
		if (Set.LineBuilds < 3 && ToolWhyNot.IsEmpty())
		{
			if (!bTeachDrag) { for (double& T0 : TeachSeen) { T0 = -1.0; } bTeachDrag = true; }
			for (const FWbToolPart& Pt : L.Parts)
			{
				if (Pt.Kind < 1 || Pt.Kind > 4 || Pt.bBad) { continue; }
				if (TeachSeen[Pt.Kind] < 0.0) { TeachSeen[Pt.Kind] = Now; }
				const FString Because = !Pt.Why.IsEmpty() ? Pt.Why
					: Pt.Kind == 1 ? FString(TEXT("the land falls away here: a bank keeps the line on its gradient"))
					: Pt.Kind == 2 ? FString(TEXT("the land rises here: a cutting keeps the line on its gradient"))
					: Pt.Kind == 3 ? FString(TEXT("the land is too low for a bank here"))
					: FString(TEXT("the land is too high for a cutting here"));
				TeachLine = FString::Printf(TEXT("%s: %s"), *FString(PartName(Pt.Kind)).Left(1).ToUpper().Append(FString(PartName(Pt.Kind)).Mid(1)), *Because);
				TeachKind = Pt.Kind;
				break;
			}
		}
		Runs.Add({ TEXT("    "), F4, P->Text3 });
		Runs.Add({ Cost < 0 ? WbFmt::Money(-Cost) + TEXT(" back") : WbFmt::Money(Cost), F6, !ToolWhyNot.IsEmpty() ? P->Neg : P->AccentText });
		if (!ToolWhyNot.IsEmpty()) { }      // night 5: the reason has its own row under the readout
		else if (Cost > Model.Company.Balance && Model.Company.bMoneyKnown) { Runs.Add({ TEXT("  not enough money"), F4, P->Neg }); }
	}
	else if (ToolCount > 0)
	{
		// A plan without a profile (the world's tool before the quality pass): pieces and price as before.
		Runs.Add({ FString::Printf(TEXT("%d %s%s"), ToolCount, *T.Unit, ToolCount > 1 ? TEXT("s") : TEXT("")), F6, P->Text });
		Sep();
		Runs.Add({ WbFmt::Money(Cost), F6, P->AccentText });
	}
	else
	{
		// At rest: the gesture, then the price per unit.
		Runs.Add({ ToolHint.IsEmpty() ? FString(TEXT("Press where the line starts and drag to where it goes")) : ToolHint, F4, P->Text2 });
		if (T.Price > 0) { Runs.Add({ TEXT("    "), F4, P->Text3 }); Runs.Add({ WbFmt::Money(T.Price), F6, P->Text }); Runs.Add({ TEXT(" per ") + T.Unit, F4, P->Text2 }); }
	}
	// Night 5: one way to build with every tool, said the same way: drag, see it and its price, release to build, Esc drops it.
	if (L.bDragging) { Runs.Add({ TEXT("    Esc"), F6, P->Text2 }); Runs.Add({ TEXT(" cancels"), F4, P->Text3 }); }
	// The fix, when the plan is refused and the tool found one: its key large, then what it does.
	const bool bFix = L.bOn && !ToolWhyNot.IsEmpty() && L.Fixes.Num() > 0;
	const FString FixKey = bFix ? (L.Fixes[0].Key.IsEmpty() ? KeyText(TEXT("build.fix")) : L.Fixes[0].Key) : FString();
	// ---- measure (night 5: the strip is never wider than MaxW: the chips, the readout under them when they do not fit
	// side by side, and the reason a plan is refused in its own row, wrapped;
	const float MaxW = FMath::RoundToFloat(FMath::Max(560.0f, FMath::Min(1000.0f, W - 2.0f * (MiniRect.W + 72.0f))));
	float ChipsW = 0.0f;
	TArray<float, TInlineAllocator<3>> ChipW;
	for (const FChip& C : Chips) { const float Wc = 6.0f + 16.0f + 6.0f + D.TextW(C.Value, F5) + 6.0f + KeyChipWidth(C.Key) + 6.0f; ChipW.Add(Wc); ChipsW += Wc + 2.0f; }
	float ReadW = 0.0f;
	for (const FRun& Ru : Runs) { ReadW += D.TextW(Ru.S, Ru.F) + (Ru.Dot > 0.0f ? Ru.Dot + 5.0f : 0.0f); }
	const bool bOneRow = 4.0f + ChipsW + 6.0f + 1.0f + 8.0f + ReadW + 12.0f <= MaxW;
	float Wd = bOneRow ? 4.0f + ChipsW + 6.0f + 1.0f + 8.0f + ReadW + 12.0f : FMath::Max(4.0f + ChipsW + 4.0f, 12.0f + ReadW + 12.0f);
	const FWbFont FWhy6 = FWbFont::W(600, 13.0f), FWhy4 = FWbFont::W(400, 13.0f);
	const FString WhyLead = WbT(TEXT("Why not?")) + TEXT(" ");
	const float LeadW = D.TextW(WhyLead, FWhy6);
	const float FixW = bFix ? KeyChipWidth(FixKey) + 6.0f + D.TextW(L.Fixes[0].Text, F5) + 4.0f + (L.Fixes.Num() > 1 ? 12.0f + D.TextW(TEXT("or: ") + L.Fixes[1].Text, F4) : 0.0f) : 0.0f;
	if (!ToolWhyNot.IsEmpty()) { Wd = FMath::Max(Wd, FMath::Min(MaxW, 24.0f + LeadW + D.TextW(WbT(ToolWhyNot), FWhy4))); Wd = FMath::Max(Wd, FMath::Min(MaxW, 24.0f + FixW)); }
	Wd = FMath::RoundToFloat(FMath::Clamp(Wd, 360.0f, MaxW));
	const TArray<FString> WhyLines = ToolWhyNot.IsEmpty() ? TArray<FString>() : StripWrap(D, ToolWhyNot, FWhy4, Wd - 24.0f, LeadW);
	const float Row1 = 38.0f, Row2 = bOneRow ? 0.0f : 28.0f;
	const float WhyH = WhyLines.Num() > 0 ? 6.0f + 20.0f * WhyLines.Num() + (bFix ? 28.0f : 0.0f) + 6.0f : 0.0f;
	const float Ht = Row1 + Row2 + WhyH;
	StripH = Ht;
	const FWbRect R(FMath::RoundToFloat((W - Wd) * 0.5f), StripTop, Wd, Ht);
	StripRect = R;
	const float E = Theme.Ease(TEXT("ease-out"), Show);
	if (E < 1.0f) { D.PushXf(FVector2f(0.0f, 6.0f * (1.0f - E)), 1.0f, FVector2f::ZeroVector, E); }
	BeginSurface(MakeId(TEXT("toolopts")), R);
	Pane(R, false, 12.0f);
	// ---- the chips (centred in their own row when the readout goes under them)
	float X = bOneRow ? R.X + 4.0f : FMath::RoundToFloat(R.X + (R.W - ChipsW) * 0.5f);
	for (int32 i = 0; i < Chips.Num(); ++i)
	{
		const FChip& C = Chips[i];
		const FWbRect B(X, R.Y + 4.0f, ChipW[i], 30.0f);
		bool bHover = false, bHeld = false;
		if (Click(MakeId(MakeId(TEXT("linechip")), uint32(i)), B, &bHover, &bHeld))
		{
			if (FCString::Strcmp(C.Do, TEXT("shape")) == 0 && bTrack) { SetTool(Tool, (FMath::Clamp(ToolOption, 0, 2) + 1) % 3); }
			else if (FCString::Strcmp(C.Do, TEXT("class")) == 0) { SetTool(Tool, ToolOption == 1 ? 0 : 1); }
			else if (OnBuildKey) { OnBuildKey(C.Do); }
		}
		if (bHover) { Tip(B, FWbTip{ C.Title, C.Key, C.Desc, FString(), 1 }); }
		D.Fill(B, bHeld ? P->Press : bHover ? P->Hover : P->Raise, 4.0f);
		Ico(C.Icon, B.X + 6.0f, B.Y + 7.0f, 16.0f, bHover ? P->Text : P->Text2);
		const float Tw = LineRowText(D, B.X + 28.0f, B.Y, B.H, C.Value, F5, P->Text);
		KeyChip(B.X + 28.0f + Tw + 6.0f, B.Y + 7.5f, C.Key);
		X += ChipW[i] + 2.0f;
	}
	FWbRect ReadRow;
	if (bOneRow)
	{
		X += 4.0f;
		VLine(X, R.Y + 7.0f, 24.0f, P->Line);
		X += 1.0f + 8.0f;
		ReadRow = FWbRect(X, R.Y, R.R() - X - 6.0f, Row1);
	}
	else
	{
		HLine(R.X + 10.0f, R.Y + Row1, R.W - 20.0f, P->Line);
		ReadRow = FWbRect(FMath::RoundToFloat(R.X + FMath::Max(12.0f, (R.W - ReadW) * 0.5f)), R.Y + Row1 - 4.0f, R.W - 24.0f, Row2 + 4.0f);
	}
	// ---- the readout
	D.PushClip(FWbRect(ReadRow.X, ReadRow.Y, FMath::Min(ReadRow.W, R.R() - 12.0f - ReadRow.X), ReadRow.H));
	float Tx = ReadRow.X;
	for (const FRun& Ru : Runs)
	{
		if (Ru.Dot > 0.0f)
		{
			const FWbRect Dot(Tx, ReadRow.Y + (ReadRow.H - Ru.Dot) * 0.5f, Ru.Dot, Ru.Dot);
			D.Fill(Dot, Ru.DotC, Ru.Dot * 0.5f);
			// The first-time pulse: a ring that grows and fades once (900 ms) when this kind first shows in a drag.
			if (Ru.Kind > 0 && Ru.Kind < 10 && TeachSeen[Ru.Kind] >= 0.0 && !bCapture)
			{
				const float U = float((Now - TeachSeen[Ru.Kind]) / 0.9);
				if (U < 1.0f) { const float G = 2.0f + 7.0f * U; D.Stroke(Dot.Inset(-G), Ru.DotC.MulA(1.0f - U), Ru.Dot * 0.5f + G, 1.5f, true); }
			}
			Tx += Ru.Dot + 5.0f;
		}
		Tx += LineRowText(D, Tx, ReadRow.Y, ReadRow.H, Ru.S, Ru.F, Ru.C);
	}
	D.PopClip();
	// ---- why not: the reason, wrapped, in its own tinted row; the fix under it
	if (WhyLines.Num() > 0)
	{
		const FWbRect Wr(R.X + 4.0f, R.Y + Row1 + Row2, R.W - 8.0f, WhyH - 4.0f);
		D.Fill(Wr, P->Warn.MulA(0.10f), 9.0f);
		float Wy = Wr.Y + 6.0f;
		for (int32 i = 0; i < WhyLines.Num(); ++i)
		{
			float Lx = R.X + 12.0f;
			if (i == 0) { Lx += LineRowText(D, Lx, Wy, 20.0f, WhyLead, FWhy6, P->Warn); }
			LineRowText(D, Lx, Wy, 20.0f, WhyLines[i], FWhy4, P->Text);
			Wy += 20.0f;
		}
		if (bFix)
		{
			float Fx = R.X + 12.0f;
			// The first builds: the fix's key stands out (an accent chip), so the first refusal teaches where the way out is.
			if (Set.LineBuilds < 3) { D.Fill(FWbRect(Fx - 3.0f, Wy + 3.5f, KeyChipWidth(FixKey) + 6.0f, 21.0f), P->Accent, 4.0f); KeyChip(Fx, Wy + 6.5f, FixKey, true); }
			else { KeyChip(Fx, Wy + 6.5f, FixKey); }
			Fx += KeyChipWidth(FixKey) + 6.0f;
			D.PushClip(FWbRect(Fx, Wy, R.R() - 12.0f - Fx, 28.0f));
			Fx += LineRowText(D, Fx, Wy, 28.0f, L.Fixes[0].Text, F5, P->Text);
			if (L.Fixes.Num() > 1) { LineRowText(D, Fx + 12.0f, Wy, 28.0f, TEXT("or: ") + L.Fixes[1].Text, F4, P->Text2); }
			D.PopClip();
		}
	}
	EndSurface();
	if (E < 1.0f) { D.PopXf(); }
	return R;
}

void FWbUi::DrawToolProfile(const FWbRect& Strip)
{
	// The side view of the line in hand, over the strip while the button is down (docs/ui/building.md 3.2): what makes
	// "high differences" readable from a camera that looks down on the land.
	const FWbToolLine& L = ToolLine;
	const uint32 AnimId = MakeId(TEXT("profile.anim"));
	const bool bWant = L.bOn && L.bDragging && L.Profile.Num() >= 2 && L.LengthM > 1.0;
	const float Show = Anim(AnimId, bWant ? 1.0f : 0.0f, Theme.Ms(TEXT("t-open"), 140.0f));
	bProfileUp = bWant;
	if (!bWant) { ProfileRect = FWbRect(); return; }
	const TArray<FWbToolProfilePt>& Pr = L.Profile;
	const float Wd = FMath::RoundToFloat(FMath::Clamp(Strip.W, 520.0f, 760.0f)), Ht = ProfileH;
	const FWbRect R(FMath::RoundToFloat((W - Wd) * 0.5f), Strip.Y - 6.0f - Ht, Wd, Ht);
	ProfileRect = R;
	const float E = Theme.Ease(TEXT("ease-out"), Show);
	if (E < 1.0f) { D.PushXf(FVector2f(0.0f, 6.0f * (1.0f - E)), 1.0f, FVector2f::ZeroVector, E); }
	BeginSurface(MakeId(TEXT("profile")), R);
	Pane(R);
	const FWbRect Plot(R.X + 52.0f, R.Y + 16.0f, R.W - 52.0f - 52.0f, R.H - 16.0f - 22.0f);
	// Heights to fit: the land, the water and the line, with a little air; at least 12 m tall so a gentle slope stays gentle.
	float Lo = TNumericLimits<float>::Max(), Hi = TNumericLimits<float>::Lowest();
	for (const FWbToolProfilePt& Pt : Pr)
	{
		Lo = FMath::Min3(Lo, Pt.Ground, Pt.Track); Hi = FMath::Max3(Hi, Pt.Ground, Pt.Track);
		if (Pt.Water > -1.0e8f) { Lo = FMath::Min(Lo, Pt.Water - 1.0f); Hi = FMath::Max(Hi, Pt.Water); }
	}
	if (Hi - Lo < 12.0f) { const float Mid = 0.5f * (Hi + Lo); Lo = Mid - 6.0f; Hi = Mid + 6.0f; }
	Lo -= 2.0f; Hi += 2.0f;
	const float Len = FMath::Max(float(L.LengthM), Pr.Last().D);
	const auto Xof = [&](float Dm) { return Plot.X + Plot.W * FMath::Clamp(Dm / FMath::Max(Len, 1.0f), 0.0f, 1.0f); };
	const auto Yof = [&](float M) { return Plot.B() - Plot.H * (M - Lo) / (Hi - Lo); };
	// The height is drawn taller than it is (a hill is tens of metres over hundreds): say how much.
	const float Exag = (Plot.H / (Hi - Lo)) / (Plot.W / FMath::Max(Len, 1.0f));
	// Value along the route at a distance, from the profile's points.
	int32 Seg = 0;
	const auto At = [&](float Dm, float FWbToolProfilePt::* Field) -> float
	{
		while (Seg + 1 < Pr.Num() - 1 && Pr[Seg + 1].D < Dm) { ++Seg; }
		while (Seg > 0 && Pr[Seg].D > Dm) { --Seg; }
		const FWbToolProfilePt& A = Pr[Seg];
		const FWbToolProfilePt& B = Pr[FMath::Min(Seg + 1, Pr.Num() - 1)];
		const float T = B.D > A.D ? FMath::Clamp((Dm - A.D) / (B.D - A.D), 0.0f, 1.0f) : 0.0f;
		return FMath::Lerp(A.*Field, B.*Field, T);
	};
	const auto PartAt = [&](float Dm) -> const FWbToolPart*
	{
		for (const FWbToolPart& Pt : L.Parts) { if (Dm >= Pt.FromM && Dm <= Pt.ToM) { return &Pt; } }
		return nullptr;
	};
	// ---- the land, water and the earthworks, in columns 2 px wide
	const FWbCol Earth = FWbCol::Hex(0x4B463F), EarthLine = FWbCol::Hex(0x8C8478), Water = FWbCol::Hex(0x3D6F9F, 0.85f);
	D.PushClip(Plot.Inset(-1.0f));
	for (float Cx = Plot.X; Cx < Plot.R(); Cx += 2.0f)
	{
		const float Dm = (Cx + 1.0f - Plot.X) / Plot.W * Len;
		const float G = At(Dm, &FWbToolProfilePt::Ground), Tk = At(Dm, &FWbToolProfilePt::Track);
		const float Wt = At(Dm, &FWbToolProfilePt::Water);
		const float Yg = Yof(G);
		D.Fill(FWbRect(Cx, Yg, 2.0f, Plot.B() - Yg + 1.0f), Earth);
		if (Wt > -1.0e8f && Wt > G) { const float Yw = Yof(Wt); D.Fill(FWbRect(Cx, Yw, 2.0f, Yg - Yw), Water); }
		const FWbToolPart* Pt = PartAt(Dm);
		const uint8 K = Pt ? Pt->Kind : 0;
		const float Yt = Yof(Tk);
		if (K == 1 && Yt < Yg) { D.Fill(FWbRect(Cx, Yt, 2.0f, Yg - Yt), PartColour(1).WithA(0.55f)); }         // the bank
		else if (K == 2 && Yt > Yg) { D.Fill(FWbRect(Cx, Yg, 2.0f, Yt - Yg), FWbCol::Hex(0x12151B, 0.75f)); }   // the cut: the land taken away
	}
	// The ground's top edge
	{
		TArray<FVector2f> Line;
		for (const FWbToolProfilePt& Pt : Pr) { Line.Add(FVector2f(Xof(Pt.D), Yof(Pt.Ground))); }
		D.Lines(Line, EarthLine, 1.0f);
	}
	// Bridges: piers every 8 m down to the ground or the river bed; tunnels: the bore as a dashed line under the hill.
	for (const FWbToolPart& Pt : L.Parts)
	{
		if (Pt.Kind == 3)
		{
			for (double Dm = Pt.FromM + 4.0; Dm < Pt.ToM - 2.0; Dm += 8.0)
			{
				const float Px = FMath::RoundToFloat(Xof(float(Dm))), Yt = Yof(At(float(Dm), &FWbToolProfilePt::Track)), Yg = Yof(At(float(Dm), &FWbToolProfilePt::Ground));
				if (Yg - Yt > 2.0f) { D.Fill(FWbRect(Px, Yt, 1.0f, Yg - Yt), PartColour(3).WithA(0.75f)); }
			}
		}
	}
	// ---- the line itself, by what carries it; refused stretches in red. Runs of one colour are one polyline (joined
	// corners, no gaps where the gradient changes); a tunnel is dashed.
	TArray<FVector2f> Run;
	FWbCol RunC;
	const auto FlushRun = [&]() { if (Run.Num() > 1) { D.Lines(Run, RunC, 2.0f); } Run.Reset(); };
	for (int32 i = 0; i + 1 < Pr.Num(); ++i)
	{
		const FWbToolProfilePt& A = Pr[i];
		const FWbToolProfilePt& B = Pr[i + 1];
		const FWbToolPart* Pt = PartAt(0.5f * (A.D + B.D));
		const uint8 K = Pt ? Pt->Kind : (B.Layer == 1 ? 3 : B.Layer == 2 ? 4 : 0);
		const bool bBad = B.bBad || (Pt && Pt->bBad && B.bBad);
		const FWbCol C = bBad ? P->Neg : K == 0 || K == 5 || K == 7 ? P->Text : PartColour(K);
		const FVector2f P0(Xof(A.D), Yof(A.Track)), P1(Xof(B.D), Yof(B.Track));
		if (K == 4)
		{
			// dashed through the hill
			const float SegLen = FVector2f::Distance(P0, P1);
			for (float T0 = 0.0f; T0 < SegLen; T0 += 6.0f)
			{
				const float T1 = FMath::Min(T0 + 3.5f, SegLen);
				D.Lines({ FMath::Lerp(P0, P1, T0 / FMath::Max(SegLen, 0.01f)), FMath::Lerp(P0, P1, T1 / FMath::Max(SegLen, 0.01f)) }, C, 2.0f);
			}
		}
		else
		{
			const bool bSame = Run.Num() > 0 && RunC.R == C.R && RunC.G == C.G && RunC.B == C.B && RunC.A == C.A && Run.Last().Equals(P0, 0.01f);
			if (!bSame) { FlushRun(); Run.Add(P0); RunC = C; }
			Run.Add(P1);
			continue;
		}
		FlushRun();
	}
	FlushRun();
	// The steepest stretch, named where it is.
	if (L.SteepOneIn > 0)
	{
		int32 Best = INDEX_NONE; float BestG = 0.0f;
		for (int32 i = 0; i + 1 < Pr.Num(); ++i)
		{
			const float Dd = Pr[i + 1].D - Pr[i].D;
			if (Dd <= 0.1f) { continue; }
			const float G = FMath::Abs(Pr[i + 1].Track - Pr[i].Track) / Dd;
			if (G > BestG + 1e-4f) { BestG = G; Best = i; }
		}
		if (Best != INDEX_NONE)
		{
			const float Mx = Xof(0.5f * (Pr[Best].D + Pr[Best + 1].D)), My = Yof(0.5f * (Pr[Best].Track + Pr[Best + 1].Track));
			const FString S = FString::Printf(TEXT("1 in %d"), L.SteepOneIn);
			const FWbFont Fs = FWbFont::W(500, 11.0f);
			const float Sw = D.TextW(S, Fs);
			const float Ty = FMath::Max(Plot.Y - 2.0f, My - 22.0f);
			D.Text(FMath::Clamp(Mx - Sw * 0.5f, Plot.X, Plot.R() - Sw), Ty + 11.0f, S, Fs, L.SteepOneIn < 12 ? P->Warn : P->Text2);
		}
	}
	D.PopClip();
	// ---- the heights at the ends, and how far the player moved the end
	const FWbFont Fh = FWbFont::W(600, 12.0f), Fn = FWbFont::W(400, 11.0f);
	const float Ys = Yof(Pr[0].Track), Ye = Yof(Pr.Last().Track);
	D.Fill(FWbRect(Xof(0.0f) - 3.0f, Ys - 3.0f, 6.0f, 6.0f), P->Text, 3.0f);
	D.Fill(FWbRect(Xof(Len) - 3.0f, Ye - 3.0f, 6.0f, 6.0f), P->Text, 3.0f);
	D.Text(Plot.X - 8.0f, FMath::Clamp(Ys + 4.0f, R.Y + 14.0f, R.B() - 8.0f), FString::Printf(TEXT("%d m"), FMath::RoundToInt32(L.StartM)), Fh, P->Text, 1.0f);
	D.Text(Plot.R() + 8.0f, FMath::Clamp(Ye + 4.0f, R.Y + 14.0f, R.B() - 8.0f), FString::Printf(TEXT("%d m"), FMath::RoundToInt32(L.EndM)), Fh, P->Text);
	if (L.EndNudge != 0)
	{
		D.Text(Plot.R() + 8.0f, FMath::Clamp(Ye + 18.0f, R.Y + 28.0f, R.B() - 6.0f), FString::Printf(TEXT("end %s%d m"), L.EndNudge > 0 ? TEXT("+") : TEXT("−"), FMath::Abs(L.EndNudge)), Fn, P->AccentText);
	}
	// ---- the foot: the keys that change it, and how much taller it is drawn
	const float Fy = R.B() - 7.0f;
	float Kx = Plot.X;
	const FString Raise = KeyText(TEXT("build.raise")), Lower = KeyText(TEXT("build.lower"));
	KeyChip(Kx, Fy - 11.5f, Raise); Kx += KeyChipWidth(Raise) + 3.0f;
	KeyChip(Kx, Fy - 11.5f, Lower); Kx += KeyChipWidth(Lower) + 6.0f;
	D.Text(Kx, Fy, TEXT("raise or lower the end"), Fn, P->Text3);
	D.Text(Plot.R(), Fy, FString::Printf(TEXT("heights ×%d"), FMath::Max(1, FMath::RoundToInt32(Exag))), Fn, P->Text3, 1.0f);
	if (L.bPlanning) { D.Text(Plot.X + Plot.W * 0.5f, Fy, TEXT("working it out"), Fn, P->Text3, 0.5f); }
	// The first builds: why the tool chose the first bank, cutting, bridge or tunnel, over the profile's top edge.
	if (!TeachLine.IsEmpty())
	{
		const FWbFont Ft = FWbFont::W(500, 11.0f);
		D.Fill(FWbRect(Plot.X, R.Y + 6.0f, 6.0f, 6.0f), PartColour(TeachKind), 3.0f);
		D.PushClip(FWbRect(Plot.X, R.Y, Plot.W, 16.0f));
		D.Text(Plot.X + 10.0f, R.Y + 13.0f, TeachLine, Ft, P->Text2);
		D.PopClip();
	}
	EndSurface();
	if (E < 1.0f) { D.PopXf(); }
}
