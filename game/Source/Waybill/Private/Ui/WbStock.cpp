// N4-stock (2026-11-23): the company's stock as a tray that never widens (the paintings art/2d/ui3/res_late and
// res_yard; a recessed well per good in play, the good lying in it as a pile that is larger when there is more
// (pile_<good>_1..3, thresholds ui.stock_pile_some / ui.stock_pile_much), the count rolling under it, beside the
// count a small mark and number for the net change a minute (green up, brick red down), under that a thin line for
// the selected node's deed of that good. A fuel that runs low: count and line amber (empty: the refusal colour) and
// the breath round its well. The next good still locked: a dimmed pile with the padlock in the last well. the limit
// at most ui.stock_slots goods (5). With more goods in play the last well is the store with "+N"; a click on it or C
// opens the stock panel. Which goods fill the tray: pinned, fuels, the selected node's deeds' goods, goods running
// low, then the most recently changed; a good keeps its well while it stays. the panel    every good by age (a roman
// numeral at the start of each row), picture and count, a dot on a fuel that runs low, a pin mark on the goods in the
// tray (teal: pinned), the present age's locked goods dimmed with a padlock. A click pins or unpins. Esc closes it
// first. the card     under the pointer on a well (or beside a good in the panel): the good larger and its count, a
// clock and minutes left for a fuel that shrinks, in and out a minute, where it comes from, what uses it. The net
// change a minute is measured here, in game ticks (30 a second at normal speed) over the last ui.stock_trend_minutes:
// payments for building and their refunds (game-age's Spent and Refund goods events) are kept out of it. Pins go into
// a save's facts (WbSave.cpp, "stock_pins"). Nothing here is game state.
#include "Ui/WbHud.h"
#include "Ui/WbUiLang.h"
#include "WbChain.h"
#include "WbCommon.h"
#include "WbGame.h"
#include "WbTune.h"

namespace
{
	const FWbCol ColUp = FWbCol::Hex(0x4C8A3C);       // a rising trend: muted green
	const FWbCol ColDown = FWbCol::Hex(0xA9442C);     // a falling trend: muted brick red
	const FWbCol ColAmber = FWbCol::Hex(0xCF8B1F);    // a fuel that runs low

	FString Roman(int32 N)
	{
		static const TCHAR* R[] = { TEXT("I"), TEXT("II"), TEXT("III"), TEXT("IV"), TEXT("V"), TEXT("VI"), TEXT("VII"), TEXT("VIII") };
		return N >= 1 && N <= 8 ? FString(R[N - 1]) : FString::FromInt(N);
	}

	/** A small solid mark pointing up or down, laid from device-pixel rows (interface styling, like a bar). */
	void Tri(FWbDraw& D, float Cx, float Cy, float Size, bool bUp, const FWbCol& C, float Scale)
	{
		const float Px = 1.0f / FMath::Max(Scale, 0.01f);
		const int32 Rows = FMath::Max(3, FMath::RoundToInt(Size * 0.8f * Scale));
		const float Top = FMath::RoundToFloat((Cy - Rows * Px * 0.5f) * Scale) / Scale;
		for (int32 r = 0; r < Rows; ++r)
		{
			const float F = (r + 0.75f) / Rows;
			const float Wd = FMath::Max(Px, Size * (bUp ? F : 1.0f - F + 0.5f / Rows));
			D.Fill(FWbRect(Cx - Wd * 0.5f, Top + r * Px, Wd, Px), C);
		}
	}

	bool IsAmountDeed(EWbDeedKind K) { return K == EWbDeedKind::Made || K == EWbDeedKind::Loaded || K == EWbDeedKind::Delivered; }

	/** The selected node's deed of a good (made, loaded, delivered), or null. */
	const FWbDeed* DeedOf(const FWbChain& Ch, int32 Good)
	{
		const FWbNode* N = Ch.SelectedNode();
		if (!N) { return nullptr; }
		for (const FWbDeed& Dd : N->Deeds) { if (Dd.Good == Good && IsAmountDeed(Dd.Kind)) { return &Dd; } }
		return nullptr;
	}

	const FWbStockChip* ChipOf(const FWbChain& Ch, int32 Good)
	{
		for (const FWbStockChip& C : Ch.Stock()) { if (C.Good == Good && !C.bLocked) { return &C; } }
		return nullptr;
	}
}

// ------------------------------------------------------------------------------------------------ pins and actions

void FWbHud::SetStockPins(const TArray<FName>& Pins)
{
	StockPinsV = Pins;
	PinsSeed = Game->GetSeed();
	StockSlotsV.Reset();     // a loaded game: the tray is chosen afresh
}

bool FWbHud::StockAction(const FString& Id)
{
	if (Id == TEXT("stock_more"))
	{
		// the store well only exists with more goods than wells; without it C does nothing
		if (bStockPanel || StockMoreN > 0) { bStockPanel = !bStockPanel; UiSound(bStockPanel ? WbUiSnd::TrayOpen : WbUiSnd::TrayClose, NAME_None, 1, StockMoreRect.X); }
		return true;
	}
	if (Id.StartsWith(TEXT("stock_pin_")))
	{
		const FWbGood* G = Game->Chain().Good(FCString::Atoi(*Id.RightChop(10)));
		if (!G) { return true; }
		if (StockPinsV.Contains(G->Id)) { StockPinsV.Remove(G->Id); }
		else { StockPinsV.Add(G->Id); }
		PinsSeed = Game->GetSeed();
		StockReslotAt = -1e9;
		UiSound(WbUiSnd::Button);
		return true;
	}
	return false;
}

// ------------------------------------------------------------------------------------------------ the change a minute

void FWbHud::StockFlow()
{
	const FWbChain& Ch = Game->Chain();
	const uint64 Tick = Game->Core().tick();
	const uint64 Seq = Ch.GoodsEventSeq();
	if (Game->GetSeed() != FlowSeed || Tick < FlowTick || Seq < FlowSeq || !Game->InGame())
	{
		StockFlowV.Reset();
		FlowSeed = Game->GetSeed();
		FlowSeq = Seq;
	}
	FlowTick = Tick;
	// payments for building and what undo gave back: kept out of the change a minute
	for (const FWbGoodsEvent& E : Ch.GoodsEvents())
	{
		if (E.Seq <= FlowSeq) { continue; }
		if (E.Kind == EWbGoodsEventKind::Spent || E.Kind == EWbGoodsEventKind::Refund)
		{
			FFlow& F = StockFlowV.FindOrAdd(E.Good);
			F.Paid += E.Stock;
			F.bSpent |= E.Kind == EWbGoodsEventKind::Spent;
		}
	}
	FlowSeq = Seq;
	const float Minutes = FMath::Clamp(FWbTune::Get().F(TEXT("ui.stock_trend_minutes"), 3.0f), 0.5f, 30.0f);
	const uint64 Window = uint64(Minutes * 1800.0f), Step = 150;     // a sample every five game seconds
	for (const FWbStockChip& C : Ch.Stock())
	{
		if (C.bLocked) { continue; }
		FFlow& F = StockFlowV.FindOrAdd(C.Good);
		const int64 Net = C.Count - F.Paid;
		if (!F.bHave) { F.bHave = true; F.LastNet = Net; }
		const int64 Dn = Net - F.LastNet;
		F.LastNet = Net;
		if (Dn > 0) { F.In += Dn; } else { F.Out -= Dn; }
		if (F.S.Num() == 0 || Tick >= F.S.Last().Tick + Step) { F.S.Add({ Tick, Net, F.In, F.Out }); }
		while (F.S.Num() >= 2 && Tick >= F.S[1].Tick + Window) { F.S.RemoveAt(0); }
		const FFlowSample& B = F.S[0];
		const uint64 Dt = Tick - B.Tick;
		F.bMeasured = Dt >= 600;     // twenty game seconds at least
		if (F.bMeasured)
		{
			const float K = 1800.0f / float(Dt);
			F.PerMin = float(Net - B.Net) * K;
			F.InPerMin = float(F.In - B.In) * K;
			F.OutPerMin = float(F.Out - B.Out) * K;
		}
		else { F.PerMin = F.InPerMin = F.OutPerMin = 0.0f; }
	}
}

// ------------------------------------------------------------------------------------------------ which goods fill the tray

void FWbHud::StockChoose(const TArray<int32>& InPlay, int32 Slots)
{
	const FWbChain& Ch = Game->Chain();
	if (InPlay.Num() <= Slots) { StockSlotsV = InPlay; return; }     // everything fits: in the stock's own order
	TArray<int32> Want;
	auto Add = [&](int32 G) { if (G >= 0 && InPlay.Contains(G) && !Want.Contains(G) && Want.Num() < Slots) { Want.Add(G); } };
	for (const FName& P : StockPinsV) { Add(Ch.GoodIndex(P)); }                                   // pinned
	for (const FWbStockChip& C : Ch.Stock()) { if (!C.bLocked && C.bFuel) { Add(C.Good); } }       // fuels
	// step 4a (section 17.1, decision 9): from the third age the tray's own list: timber, coal, diesel, steel, cement;
	// iron and bricks go to the store
	if (Ch.Age() >= 2)
	{
		static const TCHAR* const Order[] = { TEXT("timber"), TEXT("coal"), TEXT("diesel"), TEXT("steel"), TEXT("cement") };
		for (const TCHAR* O : Order) { Add(Ch.GoodIndex(FName(O))); }
	}
	if (const FWbNode* N = Ch.SelectedNode()) { for (const FWbDeed& Dd : N->Deeds) { if (IsAmountDeed(Dd.Kind)) { Add(Dd.Good); } } }     // the goal's goods
	for (const FWbStockChip& C : Ch.Stock()) { if (!C.bLocked && (C.bLow || C.bEmpty)) { Add(C.Good); } }     // running low
	// the rest by the most recent change; a good already in the tray stays while it changed in the last ui.stock_keep_s
	TArray<const FWbStockChip*> Rest;
	for (const FWbStockChip& C : Ch.Stock()) { if (!C.bLocked && InPlay.Contains(C.Good) && !Want.Contains(C.Good)) { Rest.Add(&C); } }
	Rest.Sort([](const FWbStockChip& A, const FWbStockChip& B) { return A.ChangedAt > B.ChangedAt; });
	const double Keep = FWbTune::Get().F(TEXT("ui.stock_keep_s"), 30.0f), NowS = FPlatformTime::Seconds();
	for (const int32 G : StockSlotsV)
	{
		const FWbStockChip* C = ChipOf(Ch, G);
		if (C && Rest.Contains(C) && NowS - C->ChangedAt < Keep) { Add(G); }
	}
	for (const FWbStockChip* C : Rest) { Add(C->Good); }
	// the wells: a good still wanted keeps its well; a new one takes a freed well, else the next one
	TArray<int32> Next = StockSlotsV;
	for (int32& G : Next) { if (!Want.Contains(G)) { G = -1; } }
	for (const int32 G : Want)
	{
		if (Next.Contains(G)) { continue; }
		const int32 Free = Next.Find(-1);
		if (Free != INDEX_NONE) { Next[Free] = G; } else { Next.Add(G); }
	}
	Next.Remove(-1);
	StockSlotsV = Next;
}

// ------------------------------------------------------------------------------------------------ the tray

void FWbHud::StockStrip(float Dt)
{
	const FWbLook& L = D.L;
	FWbChain& Ch = Game->Chain();
	const TArray<FWbStockChip>& Stock = Ch.Stock();
	StockRects.Reset();
	StockCardGood = -1;
	StockMoreN = 0;
	StockLockedGood = -1;
	StockMoreRect = FWbRect();
	if (Game->GetSeed() != PinsSeed) { StockPinsV.Reset(); PinsSeed = Game->GetSeed(); StockSlotsV.Reset(); bStockPanel = false; }
	StockFlow();
	if (Stock.Num() == 0) { bStockPanel = false; return; }
	// ui-alive: what is still on its way to a well (pictures in the air, goods a place has made and not yet sent): the
	// count waits for it. Counted afresh every frame, so nothing can be held for ever.
	StockHeld.Reset();
	for (const FFly& F : Flies) { if (F.bIn && F.Good >= 0) { StockHeld.FindOrAdd(F.Good) += F.Amount; } }
	for (const auto& KV : Pending) { if (KV.Value.Count > 0) { StockHeld.FindOrAdd(KV.Value.Good) += KV.Value.Count; } }

	TArray<int32> InPlay;
	const FWbStockChip* NextLocked = nullptr;
	for (const FWbStockChip& C : Stock)
	{
		// ui-alive: a good that comes into play (its padlock goes) opens with a ring and a light
		if (D.M.Last(WbKey(TEXT("stock_locked"), C.Good), C.bLocked ? 1.0f : 0.0f) > 0.5f && !C.bLocked) { D.M.Fire(WbKey(TEXT("stock_open"), C.Good)); }
		if (TurnHidesGood(C.Good)) { continue; }     // step 3: the turn of an age brings its wells in at 4.0 s (Ui/WbAgeTurn.cpp)
		if (!C.bLocked) { InPlay.Add(C.Good); if (!StockAgeOf.Contains(C.Good)) { StockAgeOf.Add(C.Good, Ch.Age()); } }
		else
		{
			if (!NextLocked) { NextLocked = &C; }
			const bool bNextAge = C.LockedBy == FName(TEXT("next_age")) || C.LockedBy == FName(TEXT("brick"));
			if (!bNextAge && !StockAgeOf.Contains(C.Good)) { StockAgeOf.Add(C.Good, Ch.Age()); }
		}
	}
	// step 3 (the decision of 2026-11-24): six wells from the second age on, never more (ui.stock_slots_age2); the
	// rest one click away in the panel. The sixth well comes with the turn's new wells (4.0 s)
	const bool bAge2 = Ch.Age() >= 1 && !(Ch.Age() == 1 && Ch.Turn().Before(Ch.Turn().B.WellsAt));
	int32 Slots = FMath::Clamp(FMath::RoundToInt(FWbTune::Get().F(bAge2 ? TEXT("ui.stock_slots_age2") : TEXT("ui.stock_slots"), bAge2 ? 6.0f : 5.0f)), 1, 12);
	// step 4a (decision 9): the tray keeps six wells and never grows. When the goods in play do not fit, the last well
	// is the store (+N: a click opens the stock panel); a good of the present age still under its padlock (cement before
	// Cement) keeps a well of its own beside it
	const bool bAgeLocked = Ch.Age() >= 2 && NextLocked && NextLocked->LockedBy != FName(TEXT("next_age")) && StockAgeOf.FindRef(NextLocked->Good) == Ch.Age();
	if (Ch.Age() >= 2 && InPlay.Num() + (bAgeLocked ? 1 : 0) > Slots) { Slots = FMath::Max(1, Slots - 1 - (bAgeLocked ? 1 : 0)); }
	StockChoose(InPlay, Slots);
	StockMoreN = InPlay.Num() - StockSlotsV.Num();
	if (StockMoreN <= 0) { bStockPanel = false; StockMoreN = 0; }
	if ((StockMoreN == 0 || bAgeLocked) && NextLocked) { StockLockedGood = NextLocked->Good; }

	// the card and its wells
	const float Ws = 52.0f, Cw = 66.0f, Pad = 7.0f, CountH = 17.0f, LineH = 3.0f;
	const int32 Wells = StockSlotsV.Num() + (StockMoreN > 0 ? 1 : 0) + (StockLockedGood >= 0 ? 1 : 0);
	const float Th = Pad + Ws + 3.0f + CountH + 2.0f + LineH + Pad;
	const FWbRect Tray(L.Margin, L.Margin, Pad * 2.0f - (Cw - Ws) + Wells * Cw, Th);
	D.Card(Tray);
	Panes.Add(Tray);
	const float SomeAt = FWbTune::Get().F(TEXT("ui.stock_pile_some"), 100.0f), MuchAt = FWbTune::Get().F(TEXT("ui.stock_pile_much"), 800.0f);
	const FWbFont CountF = GWbTicket ? L.Number(14.0f) : FWbFont::W(700, 14.0f), TrendF = FWbFont::W(600, 10.5f);     // ticket round 2: stamped figures
	float X = Tray.X + Pad;
	const float Y = Tray.Y + Pad;
	auto PileName = [&](const FWbGood& G, int32 Size) -> FName
	{
		const FName P(*FString::Printf(TEXT("pile_%s_%d"), *G.Id.ToString(), Size));
		return FWbUiPictures::Get().Has(P) ? P : NAME_None;
	};
	for (const int32 Good : StockSlotsV)
	{
		const FWbStockChip* Cp = ChipOf(Ch, Good);
		const FWbGood* G = Ch.Good(Good);
		if (!Cp || !G) { X += Cw; continue; }
		const FWbStockChip& C = *Cp;
		const FWbRect Wr(X, Y, Ws, Ws);
		const FWbRect Col(X - (Cw - Ws) * 0.5f, Tray.Y, Cw, Tray.H);
		StockRects.Add(Good, Wr);
		// the shown count rolls to the real one, less what is still flying to the well (each picture brings its
		// share when it lands); the number is teal while it moves; the well bumps as goods land and dips as it pays
		const int64 Held = StockHeld.FindRef(Good);
		// 3d: a delivery to an ask may take the stock below nothing: the count shows what is owed, in the stamp's red
		const int64 Real = C.Owed > 0 ? C.Count : FMath::Max<int64>(0, C.Count - Held);
		const int64 Show = D.M.Roll(WbKey(TEXT("stock_roll"), Good), Real);
		const float Flash = D.M.To(WbKey(TEXT("stock_flash"), Good), Show != Real ? 1.0f : 0.0f, Show != Real ? 20.0f : 160.0f);
		// a fuel that runs low: a slow breath round the well, the count and line amber; empty (engines crawl): the
		// breath stronger and quicker, the refusal colour
		const bool bWarn = C.bLow || C.bEmpty;
		const float Warn = D.M.To(WbKey(TEXT("stock_warn"), Good), bWarn ? 1.0f : 0.0f, 120.0f);
		const FWbCol WarnC = C.bEmpty ? L.Neg : ColAmber;
		if (Warn > 0.0f)
		{
			const float Br = 0.5f + 0.5f * FMath::Sin(float(D.M.Now) * 2.0f * PI / (C.bEmpty ? 1.1f : 2.2f));
			D.Shadow(Wr, FWbShadowLayer{ 0.0f, 0.0f, 10.0f, WarnC.MulA(Warn * (C.bEmpty ? 0.4f + 0.4f * Br : 0.25f + 0.3f * Br)) }, L.RadiusWell);
		}
		// the pile: little, some, much (a new size gives the well a small bump)
		const int32 Size = Show >= int64(MuchAt) ? 3 : Show >= int64(SomeAt) ? 2 : 1;
		int32& WasSize = StockPileV.FindOrAdd(Good, Size);
		if (WasSize != Size) { D.M.Kick(StockBumpKey(Good), Size > WasSize ? 4.0f : -3.0f); WasSize = Size; }
		const float Bump = D.M.Spring(StockBumpKey(Good), 0.0f, 7.0f, 0.5f);
		const bool bBump = FMath::Abs(Bump) > 0.0005f;
		const bool bHov = Col.Contains(MouseRef);
		D.Touch(WbKey(TEXT("stock_chip"), Good), Wr, bHov, false, false);
		D.BeginControl(Wr);
		if (bBump) { D.PushXf(FVector2f(0.0f, 0.0f), 1.0f + FMath::Clamp(Bump, -0.12f, 0.16f), FVector2f(Wr.X + Wr.W * 0.5f, Wr.Y + Wr.H * 0.5f), 1.0f); }
		D.bEyelet = true;     // ticket: the tray's wells are luggage labels with an eyelet
		D.Well(Wr, bHov ? EWbLook::Hover : EWbLook::Normal);
		D.bEyelet = false;
		const FName Pile = PileName(*G, Size);
		const float Have = D.M.To(WbKey(TEXT("stock_have"), Good), Show > 0 ? 1.0f : 0.3f, 90.0f);     // nothing in stock: the little pile faint
		if (!Pile.IsNone()) { D.Picture(Pile, Wr.Inset(2.0f), FWbCol(1.0f, 1.0f, 1.0f, Have)); }
		else
		{
			// a good with no pile pictures yet: its own picture, smaller when there is less
			const float K = Size == 3 ? 1.0f : Size == 2 ? 0.82f : 0.64f;
			const float S = (Ws - 6.0f) * K;
			D.PictureOr(C.Picture, TEXT("goods"), FWbRect(Wr.X + (Ws - S) * 0.5f, Wr.B() - 3.0f - S, S, S), false, Have);
		}
		if (Warn > 0.0f) { D.Stroke(Wr, WarnC.MulA(0.8f * Warn), L.RadiusWell, 1.5f, false); }
		// step 3 round 2 (the second tester's moment 1): the good a purchase was refused for, or the one the guide's
		// next purchase lacks: the well pulses red
		{
			const double Ns = FPlatformTime::Seconds();
			const bool bShortNow = (Ns - ShortAt < 3.0 && ShortGoods.Contains(Good)) || Ch.ShortGoodV == Good;
			const float Sh = D.M.To(WbKey(TEXT("stock_short"), Good), bShortNow ? 1.0f : 0.0f, 120.0f);
			if (Sh > 0.0f)
			{
				const float Br = 0.5f + 0.5f * FMath::Sin(float(Ns) * 2.0f * PI / 0.8f);
				D.Shadow(Wr, FWbShadowLayer{ 0.0f, 0.0f, 10.0f, L.Neg.MulA(Sh * (0.3f + 0.4f * Br)) }, L.RadiusWell);
				D.Stroke(Wr.Inset(-1.0f), L.Neg.MulA(Sh), L.RadiusWell, 2.0f, false);
			}
		}
		// a picture landed: a light crosses the well and a ring leaves it; a good that came into play rings wider
		const float Land = D.M.Shot(WbKey(TEXT("stock_land"), Good), 380.0f);
		D.Glint(Wr.Inset(2.0f), Land, 0.5f);
		D.Ripple(Wr.X + Ws * 0.5f, Wr.Y + Ws * 0.5f, Ws * 0.3f, Ws * 0.7f, Land, L.Accent);
		const float Opened = D.M.Shot(WbKey(TEXT("stock_open"), Good), 900.0f);
		D.Glint(Wr.Inset(2.0f), FMath::Clamp(Opened * 1.6f, 0.0f, 1.0f), 0.7f);
		D.Ripple(Wr.X + Ws * 0.5f, Wr.Y + Ws * 0.5f, Ws * 0.5f, Ws * 1.3f, Opened, L.Accent);
		D.Ripple(Wr.X + Ws * 0.5f, Wr.Y + Ws * 0.5f, Ws * 0.5f, Ws * 1.7f, FMath::Clamp((Opened - 0.2f) / 0.8f, 0.0f, 1.0f), FWbCol::Hex(0xE2A93B));
		if (bBump) { D.PopXf(); }
		D.EndControl();
		// the count, and beside it the change a minute (nothing while it stands still)
		const FFlow* Fl = StockFlowV.Find(Good);
		const int32 Per = Fl && Fl->bMeasured ? FMath::RoundToInt(Fl->PerMin) : 0;
		const FString Text = FWbDraw::Num(Show);
		const float Tw = FMath::Max(D.TextW(FWbDraw::Num(C.Count), CountF), D.TextW(Text, CountF));     // the real count's width, or the rolling one's while it is wider
		FString PerText = Per != 0 ? FWbDraw::Num(FMath::Abs(Per)) : FString();
		const float TriW = 7.0f;
		float Pw = Per != 0 ? 3.0f + TriW + 2.0f + D.TextW(PerText, TrendF) : 0.0f;
		if (Tw + Pw > Cw - 2.0f && Per != 0) { PerText.Reset(); Pw = 3.0f + TriW; }     // too wide: the mark alone
		const float Gx = Col.X + (Cw - Tw - Pw) * 0.5f, Cy = Wr.B() + 3.0f;
		const FWbCol Ink = C.Owed > 0 ? L.Stamp : FWbCol::Mix(FWbCol::Mix(L.Ink, WarnC, Warn), L.Accent, Flash);
		D.TextBox(Gx, Cy, CountH, Text, CountF, Ink, Tw, 0.0f);
		if (Per != 0)
		{
			const FWbCol Tc = Per > 0 ? ColUp : ColDown;
			Tri(D, Gx + Tw + 3.0f + TriW * 0.5f, Cy + CountH * 0.5f + 0.5f, TriW, Per > 0, Tc, Scale);
			if (!PerText.IsEmpty()) { D.TextBox(Gx + Tw + 3.0f + TriW + 2.0f, Cy + 1.0f, CountH, PerText, TrendF, Tc); }
		}
		// the selected node's deed of this good: a thin line (none: no line)
		if (const FWbDeed* Dd = DeedOf(Ch, Good))
		{
			const FWbRect Lr(Wr.X, Cy + CountH + 2.0f, Ws, LineH);
			const float T = Dd->Need > 0 ? FMath::Clamp(float(Dd->Have) / float(Dd->Need), 0.0f, 1.0f) : 1.0f;
			const float Te = D.M.To(WbKey(TEXT("stock_deed"), Good), T, 60.0f);
			if (GWbTicket)
			{
				// ticket: a thin ruled track filled with ink
				D.Stroke(Lr.Inset(-1.0f), L.Rule.WithA(0.4f), 0.0f, 1.0f);
				if (Te > 0.0f) { D.Fill(FWbRect(Lr.X, Lr.Y, FMath::Max(1.0f, Lr.W * Te), LineH), FWbCol::Mix(L.Accent, WarnC, Warn)); }
			}
			else
			{
				D.Fill(Lr, L.Trough, LineH * 0.5f);
				if (Te > 0.0f) { D.Fill(FWbRect(Lr.X, Lr.Y, FMath::Max(LineH, Lr.W * Te), LineH), FWbCol::Mix(L.Accent, WarnC, Warn), LineH * 0.5f); }
			}
		}
		Panes.Add(Col);
		Ctls.Add({ FName(*FString::Printf(TEXT("stock_%d"), Good)), Col, false, true });     // hover only (scripts: ui:stock_<good>)
		if (bHov) { StockCardGood = Good; StockCardAnchor = Col; bStockCardSide = false; }
		X += Cw;
	}
	if (StockLockedGood >= 0)
	{
		// the next good still locked: a dimmed pile with the padlock (its node's picture on hover)
		const FWbStockChip& C = *NextLocked;
		const FWbGood* G = Ch.Good(C.Good);
		const FWbRect Wr(X, Y, Ws, Ws);
		const FWbRect Col(X - (Cw - Ws) * 0.5f, Tray.Y, Cw, Tray.H);
		const FName Id(*FString::Printf(TEXT("stock_lock_%d"), C.Good));
		const EWbLook S = Hit(Id, Col, false, true);
		D.BeginControl(Wr);
		D.Well(Wr, S);
		const FName Pile = G ? PileName(*G, 2) : NAME_None;
		D.PictureOr(Pile.IsNone() ? C.Picture : Pile, TEXT("goods"), Wr.Inset(Pile.IsNone() ? 8.0f : 3.0f), true);
		D.Padlock(Wr.R() - 11.0f, Wr.B() - 11.0f, 11.0f);
		D.EndControl();
		Panes.Add(Col);
		FName NodePic;
		for (const FWbNode& N : Ch.Nodes()) { if (N.Id == C.LockedBy) { NodePic = N.Picture; } }
		Tip(Id, Col, G ? G->Name : FString(), FString(), NodePic);
		HoverBelow(Col);
		X += Cw;
	}
	if (StockMoreN > 0)
	{
		// the store: every good in play that is not in the tray; a click (or C) opens the panel
		const FWbRect Wr(X, Y, Ws, Ws);
		const FWbRect Col(X - (Cw - Ws) * 0.5f, Tray.Y, Cw, Tray.H);
		StockMoreRect = Wr;
		for (const int32 G : InPlay) { if (!StockSlotsV.Contains(G)) { StockRects.Add(G, Wr); } }
		const FName Id(TEXT("stock_more"));
		const EWbLook S = Hit(Id, Col, bStockPanel);
		float Bump = 0.0f, Land = 0.0f;
		for (const int32 G : InPlay)
		{
			if (StockSlotsV.Contains(G)) { continue; }
			const float B = D.M.Spring(StockBumpKey(G), 0.0f, 7.0f, 0.5f);
			if (FMath::Abs(B) > FMath::Abs(Bump)) { Bump = B; }
			Land = FMath::Max(Land, D.M.Shot(WbKey(TEXT("stock_land"), G), 380.0f) < 1.0f ? D.M.Shot(WbKey(TEXT("stock_land"), G), 380.0f) : 0.0f);
		}
		D.BeginControl(Wr);
		if (FMath::Abs(Bump) > 0.0005f) { D.PushXf(FVector2f(0.0f, 0.0f), 1.0f + FMath::Clamp(Bump, -0.12f, 0.16f), FVector2f(Wr.X + Ws * 0.5f, Wr.Y + Ws * 0.5f), 1.0f); }
		D.Well(Wr, S == EWbLook::Active ? EWbLook::Pressed : S);
		D.PictureOr(FWbUiPictures::Get().Has(TEXT("store_well")) ? FName(TEXT("store_well")) : FName(TEXT("pic_store")), TEXT("goods"), Wr.Inset(3.0f));     // step 4a: the art's store well when it has one
		if (Land > 0.0f) { D.Glint(Wr.Inset(2.0f), Land, 0.5f); }
		// step 4a (decision 9, A2.4): a refusal for a good in the store, or the guide's next purchase lacking one, pulses
		// the store red (the pointer shows the good's picture and numbers, WbHud)
		{
			const double Ns = FPlatformTime::Seconds();
			bool bShortHere = false;
			for (const int32 G : InPlay) { if (!StockSlotsV.Contains(G) && ((Ns - ShortAt < 3.0 && ShortGoods.Contains(G)) || Ch.ShortGoodV == G)) { bShortHere = true; } }
			const float Sh = D.M.To(WbKey(TEXT("stock_store_short")), bShortHere ? 1.0f : 0.0f, 120.0f);
			if (Sh > 0.0f)
			{
				const float Br = 0.5f + 0.5f * FMath::Sin(float(Ns) * 2.0f * PI / 0.8f);
				D.Shadow(Wr, FWbShadowLayer{ 0.0f, 0.0f, 10.0f, L.Neg.MulA(Sh * (0.3f + 0.4f * Br)) }, L.RadiusWell);
				D.Stroke(Wr.Inset(-1.0f), L.Neg.MulA(Sh), L.RadiusWell, 2.0f, false);
			}
		}
		if (FMath::Abs(Bump) > 0.0005f) { D.PopXf(); }
		D.EndControl();
		const float Cy = Wr.B() + 3.0f;
		D.TextBox(Col.X, Cy, CountH, FString::Printf(TEXT("+%d"), StockMoreN), FWbFont::W(600, 12.5f), bStockPanel ? L.Accent : L.Ink2, Cw, 0.5f);
		if (bStockPanel) { D.Fill(FWbRect(Wr.X + 6.0f, Cy + CountH + 2.0f, Ws - 12.0f, LineH), L.Accent, LineH * 0.5f); }
		Panes.Add(Col);
		Tip(Id, Col, TEXT("Stock"), TEXT("C"));
		HoverBelow(Col);
		X += Cw;
	}
	if (bStockPanel) { StockPanelDraw(Tray, StockMoreRect); }
}

// ------------------------------------------------------------------------------------------------ the stock panel

void FWbHud::StockPanelDraw(const FWbRect& Tray, const FWbRect& MoreWell)
{
	const FWbLook& L = D.L;
	const FWbChain& Ch = Game->Chain();
	// the rows: every age up to the present one, each good in the stock's order
	const int32 Ages = FMath::Max(0, Ch.Age()) + 1;
	TArray<TArray<const FWbStockChip*>> Rows;
	Rows.SetNum(Ages);
	for (const FWbStockChip& C : Ch.Stock())
	{
		const int32* A = StockAgeOf.Find(C.Good);
		if (!A || !Rows.IsValidIndex(*A)) { continue; }
		if (C.bLocked && *A != Ch.Age()) { continue; }
		Rows[*A].Add(&C);
	}
	const float Cell = 48.0f, Wc = 40.0f, NumW = 26.0f, Pad = 10.0f, RowH = Wc + 3.0f + 14.0f + 8.0f;
	int32 MaxN = 1, NRows = 0;
	for (const TArray<const FWbStockChip*>& R : Rows) { if (R.Num()) { MaxN = FMath::Max(MaxN, R.Num()); ++NRows; } }
	const float Pw = FMath::Max(Tray.W, Pad + NumW + MaxN * Cell + Pad - (Cell - Wc));
	const float Ph = Pad + FMath::Max(1, NRows) * RowH - 8.0f + Pad;
	const FWbRect P(Tray.X, Tray.B() + 8.0f, Pw, Ph);
	const FWbArrive Arrive(D, WbKey(TEXT("stock_panel")), P, EWbArrive::Drop);
	D.Card(P, -1.0f, true);
	// a small notch joins it to the store well
	if (MoreWell.W > 0.0f)
	{
		const float Nx = MoreWell.X + MoreWell.W * 0.5f;
		for (int32 r = 0; r < 5; ++r) { D.Fill(FWbRect(Nx - (5 - r), P.Y - 5.0f + r, 2.0f * (5 - r), 1.0f), L.Card); }
	}
	Panes.Add(P);
	float Y = P.Y + Pad;
	int32 Drawn = 0;
	const FWbFont NumF = FWbFont::W(600, 11.5f);
	for (int32 A = 0; A < Rows.Num(); ++A)
	{
		if (Rows[A].Num() == 0) { continue; }
		if (Drawn++ > 0) { D.Leader(P.X + Pad, P.R() - Pad, Y - 5.0f); }
		D.TextBox(P.X + Pad, Y, Wc, Roman(A + 1), FWbFont::W(600, 12.0f), L.Ink3, NumW - 4.0f, 0.0f);
		float X = P.X + Pad + NumW;
		for (const FWbStockChip* Cp : Rows[A])
		{
			const FWbStockChip& C = *Cp;
			const FWbGood* G = Ch.Good(C.Good);
			const FWbRect Wr(X, Y, Wc, Wc);
			const FWbRect Cr(X - (Cell - Wc) * 0.5f, Y - 3.0f, Cell, RowH - 2.0f);
			const FName Id(*(FString(C.bLocked ? TEXT("stock_lock_panel_") : TEXT("stock_pin_")) + FString::FromInt(C.Good)));
			const EWbLook S = Hit(Id, Cr, false, C.bLocked);
			D.BeginControl(Wr);
			D.Well(Wr, S);
			const FName Pile = G ? FName(*FString::Printf(TEXT("pile_%s_%d"), *G->Id.ToString(), C.bLocked ? 2 : StockPileV.FindRef(C.Good) > 0 ? StockPileV.FindRef(C.Good) : 2)) : NAME_None;
			const bool bPile = FWbUiPictures::Get().Has(Pile);
			D.PictureOr(bPile ? Pile : C.Picture, TEXT("goods"), Wr.Inset(bPile ? 2.0f : 6.0f), C.bLocked);
			if (C.bLocked) { D.Padlock(Wr.R() - 9.0f, Wr.B() - 9.0f, 9.0f); }
			D.EndControl();
			if (!C.bLocked)
			{
				// in the tray: a pin mark at the well's corner, teal when pinned
				const bool bPinned = G && StockPinsV.Contains(G->Id);
				if (bPinned || StockSlotsV.Contains(C.Good))
				{
					const float Ps = 12.0f;
					D.Fill(FWbRect(Wr.R() - Ps + 1.0f, Wr.Y - 3.0f, Ps + 2.0f, Ps + 2.0f), L.CardSolid.MulA(0.9f), (Ps + 2.0f) * 0.5f);
					D.IconBold(TEXT("pin"), Wr.R() - Ps + 2.0f, Wr.Y - 2.0f, Ps, bPinned ? L.Accent : L.Ink3, bPinned ? 0.5f : 0.2f);
				}
				const FString Num = FWbDraw::Num(D.M.Roll(WbKey(TEXT("stock_roll"), C.Good), C.Owed > 0 ? C.Count : FMath::Max<int64>(0, C.Count - StockHeld.FindRef(C.Good))));
				const float Tw = D.TextW(Num, NumF), Dot = (C.bLow || C.bEmpty) ? 6.0f : 0.0f;
				const float Tx = Cr.X + (Cell - Tw - Dot) * 0.5f;
				D.TextBox(Tx, Wr.B() + 2.0f, 14.0f, Num, NumF, C.Owed > 0 ? L.Stamp : C.bEmpty ? L.Neg : C.bLow ? ColAmber : L.Ink, Tw, 0.0f);     // 3d: owed in the stamp's red
				if (Dot > 0.0f) { D.Fill(FWbRect(Tx + Tw + 2.0f, Wr.B() + 2.0f + 6.0f, 4.0f, 4.0f), C.bEmpty ? L.Neg : ColAmber, 2.0f); }
				if (Cr.Contains(MouseRef)) { StockCardGood = C.Good; StockCardAnchor = FWbRect(P.X, Cr.Y, P.W, Cr.H); bStockCardSide = true; }     // beside the panel, level with the good
			}
			else
			{
				FName NodePic;
				for (const FWbNode& N : Ch.Nodes()) { if (N.Id == C.LockedBy) { NodePic = N.Picture; } }
				Tip(Id, Cr, G ? G->Name : FString(), FString(), NodePic);
			}
			X += Cell;
		}
		Y += RowH;
	}
}

// ------------------------------------------------------------------------------------------------ the card under the pointer

void FWbHud::StockCard()
{
	if (StockCardGood < 0) { return; }
	const FWbLook& L = D.L;
	FWbChain& Ch = Game->Chain();
	const FWbGood* G = Ch.Good(StockCardGood);
	const FWbStockChip* C = ChipOf(Ch, StockCardGood);
	if (!G || !C) { return; }
	const FFlow* Fl = StockFlowV.Find(StockCardGood);
	// what the game truly knows; a row that would be empty is left out
	float InM = 0.0f, OutM = 0.0f;
	bool bFlow = false;
	// measured from the stock itself, as the tray's mark is (the two never disagree); a fuel before it is measured: the
	// core's figures (what came in over its last minutes, what the engines in steam burn)
	if (Fl && Fl->bMeasured) { InM = Fl->InPerMin; OutM = Fl->OutPerMin; bFlow = InM >= 0.5f || OutM >= 0.5f; }
	else if (C->bFuel && (C->BurnPerMinute >= 0.5f || C->MadePerMinute >= 0.5f)) { InM = C->MadePerMinute; OutM = C->BurnPerMinute; bFlow = true; }
	const bool bShrinks = C->bFuel && C->MinutesLeft > 0.0f && C->BurnPerMinute > C->MadePerMinute;
	TArray<FName> Steps;
	TArray<bool> Plus;
	RecipeSteps(StockCardGood, Steps, Plus);
	if (Steps.Num() < 2) { Steps.Reset(); }
	// what uses it: engines that burn it, works that take it, towns that want it, building it paid for
	TArray<FName> Users;
	if (C->bFuel)
	{
		for (const wbg::VehicleModel& M : wbg::Core::vehicle_models())
		{
			if (!wbg::is_engine(M.kind) || wbg::Core::fuel_per_minute(M.kind, 1) <= 0) { continue; }
			FString Key = UTF8_TO_TCHAR(M.key.c_str());
			Key.RemoveFromStart(TEXT("vehicle_"));
			Users.AddUnique(FName(*(TEXT("pic_veh_") + Key)));
		}
	}
	for (const FWbWorksKind& K : Ch.WorksKinds()) { if (K.Takes.Contains(StockCardGood)) { Users.AddUnique(K.Picture); } }
	for (const FWbTown& T : Ch.Towns())
	{
		bool bWants = false;
		for (const FWbTownWant& Wt : T.Wants) { bWants |= Wt.Good == StockCardGood && Wt.bOpen; }
		if (bWants) { Users.AddUnique(TEXT("pic_town")); break; }
	}
	if (Fl && Fl->bSpent) { Users.AddUnique(TEXT("pic_track")); }
	for (uint8 K = 0; K < uint8(FMath::Min(int32(wbg::VehicleKind::Count), wbg::Core::vehicle_kind_count())); ++K)
	{
		const FWbCost Cost = Ch.VehicleCost(K);
		bool bNeeds = false;
		for (const FWbGoodCount& N : Cost.Needs) { bNeeds |= N.Good == StockCardGood && N.Count > 0; }
		if (bNeeds) { Users.AddUnique(TEXT("pic_depot")); break; }
	}
	Users.RemoveAll([](const FName& N) { return !FWbUiPictures::Get().Has(N); });
	if (Users.Num() > 5) { Users.SetNum(5); }

	const float Pad = 10.0f, HeadH = 44.0f, FlowH = 20.0f, RowPic = 34.0f, RowH = RowPic + 8.0f;
	// as wide as its longest row of pictures (an ironworks' two inputs make a long one), never narrower than 236
	const float StepsW = Steps.Num() ? Steps.Num() * RowPic + (Steps.Num() - 1) * 16.0f : 0.0f, UsersW = Users.Num() ? Users.Num() * RowPic + (Users.Num() - 1) * 6.0f : 0.0f;
	const float Wd = FMath::Max(236.0f, 2.0f * Pad + FMath::Max(StepsW, UsersW));
	float Ht = Pad + HeadH;
	if (bFlow) { Ht += 6.0f + FlowH; }
	if (Steps.Num()) { Ht += 8.0f + RowH; }
	if (Users.Num()) { Ht += 8.0f + RowH; }
	Ht += Pad - 4.0f;
	const FWbRect& A = StockCardAnchor;
	const float X = bStockCardSide ? FMath::Min(A.R() + 8.0f, W - Wd - 8.0f) : FMath::Clamp(A.X, 8.0f, W - Wd - 8.0f);
	const float Y = bStockCardSide ? FMath::Clamp(A.Y - 4.0f, 8.0f, H - Ht - 8.0f) : A.B() + 6.0f;
	const FWbRect R(X, Y, Wd, Ht);
	const FWbArrive Arrive(D, WbKey(TEXT("stock_card"), StockCardGood), R, bStockCardSide ? EWbArrive::FromLeft : EWbArrive::Drop);
	D.Card(R, -1.0f, true);
	if (!GWbTicket) { D.Fill(R, L.CardSolid.WithA(0.5f), L.Radius); }     // ticket: the card is solid enough
	if (!bStockCardSide)
	{
		const float Nx = FMath::Clamp(A.X + A.W * 0.5f, R.X + 12.0f, R.R() - 12.0f);
		for (int32 r = 0; r < 5; ++r) { D.Fill(FWbRect(Nx - (5 - r), R.Y - 5.0f + r, 2.0f * (5 - r), 1.0f), L.CardSolid); }
	}
	// the head: the good larger, its count, and for a fuel that shrinks a clock and the minutes it lasts
	float Cy = R.Y + Pad;
	D.PictureOr(G->Picture, TEXT("goods"), FWbRect(R.X + Pad, Cy, HeadH, HeadH));     // the good's own picture, filling its square
	const FString Num = FWbDraw::Num(C->Owed > 0 ? C->Count : FMath::Max<int64>(0, C->Count - StockHeld.FindRef(StockCardGood)));     // 3d: owed shows below nothing
	D.TextBox(R.X + Pad + HeadH + 8.0f, Cy, HeadH, Num, GWbTicket ? L.Number(16.0f) : FWbFont::W(700, 16.0f), C->bEmpty ? L.Neg : C->bLow ? ColAmber : L.Ink);
	if (bShrinks)
	{
		const int32 Mn = FMath::Max(1, FMath::RoundToInt(C->MinutesLeft));
		const FString Eta = (Mn > 999 ? FString(TEXT("999+")) : FString::FromInt(Mn)) + TEXT(" min");
		const FWbFont Ef = L.Number(L.FsNum - 1.0f);
		const float Ew = D.TextW(Eta, Ef);
		D.TextBox(R.R() - Pad - Ew, Cy, HeadH, Eta, Ef, C->bEmpty ? L.Neg : C->bLow ? ColAmber : L.Ink2, Ew + 2.0f, 0.0f);
		D.Icon(TEXT("time"), R.R() - Pad - Ew - 19.0f, Cy + (HeadH - 15.0f) * 0.5f, 15.0f, L.Ink2);
	}
	Cy += HeadH;
	auto Rule = [&]() { D.Leader(R.X + Pad, R.R() - Pad, Cy + 3.0f); };     // ticket: a dotted rule
	// in and out a minute
	if (bFlow)
	{
		Rule();
		Cy += 6.0f;
		const FWbFont Ff = L.Number(L.FsNum - 1.0f);
		float Fx = R.X + Pad + 2.0f;
		const FString InT = FWbDraw::Num(FMath::RoundToInt(InM)), OutT = FWbDraw::Num(FMath::RoundToInt(OutM));
		if (InM >= 0.5f) { Tri(D, Fx + 4.0f, Cy + FlowH * 0.5f, 8.0f, true, ColUp, Scale); Fx += 12.0f; Fx += D.TextW(InT, Ff); D.TextBox(Fx - D.TextW(InT, Ff), Cy, FlowH, InT, Ff, ColUp); Fx += 18.0f; }
		if (OutM >= 0.5f) { Tri(D, Fx + 4.0f, Cy + FlowH * 0.5f, 8.0f, false, ColDown, Scale); Fx += 12.0f; Fx += D.TextW(OutT, Ff); D.TextBox(Fx - D.TextW(OutT, Ff), Cy, FlowH, OutT, Ff, ColDown); Fx += 14.0f; }
		D.Icon(TEXT("time"), Fx, Cy + (FlowH - 13.0f) * 0.5f, 13.0f, L.Ink3);     // a minute
		Cy += FlowH;
	}
	auto PicRow = [&](const TArray<FName>& Pics, const TArray<bool>* Joins)
	{
		Rule();
		Cy += 8.0f;
		float Px = R.X + Pad;
		for (int32 i = 0; i < Pics.Num(); ++i)
		{
			if (Joins && i > 0)
			{
				D.IconBold(FName((*Joins).IsValidIndex(i) && (*Joins)[i] ? TEXT("plus") : TEXT("arrow_right")), Px + 2.0f, Cy + (RowH - 12.0f) * 0.5f, 12.0f, L.Ink3, 0.3f);
				Px += 16.0f;
			}
			else if (i > 0) { Px += 6.0f; }
			D.PictureOr(Pics[i], TEXT("goods"), FWbRect(Px, Cy + (RowH - RowPic) * 0.5f, RowPic, RowPic));
			Px += RowPic;
		}
		Cy += RowH;
	};
	if (Steps.Num()) { PicRow(Steps, &Plus); }     // where it comes from
	if (Users.Num()) { PicRow(Users, nullptr); }  // what uses it
}

// ------------------------------------------------------------------------------------------------ scripts

bool FWbHud::StockScriptExpect(const TArray<FString>& A, FString& Found) const
{
	// expect stock_ui slots OP N | more OP N | panel 0|1 | intray GOOD 0|1 | pinned GOOD 0|1 | card GOOD | pile GOOD N |
	//        trend GOOD up|down|none | locked GOOD
	auto S = [&](int32 i) { return A.IsValidIndex(i) ? A[i] : FString(); };
	auto I = [&](int32 i) { return A.IsValidIndex(i) ? FCString::Atoi(*A[i]) : 0; };
	auto Cmp = [](int64 V, const FString& Op, int64 N) { return Op == TEXT("=") ? V == N : Op == TEXT(">=") ? V >= N : Op == TEXT("<=") ? V <= N : Op == TEXT(">") ? V > N : Op == TEXT("<") ? V < N : false; };
	const FWbChain& Ch = Game->Chain();
	auto GoodOf = [&](const FString& T) -> int32
	{
		if (T.IsNumeric()) { return FCString::Atoi(*T); }
		for (const FWbGood& G : Ch.Goods()) { if (G.Id.ToString() == T) { return G.Index; } }
		return -1;
	};
	const FString Wh = S(2);
	if (Wh == TEXT("slots")) { Found = FString::FromInt(StockSlotsV.Num()); return Cmp(StockSlotsV.Num(), S(3), I(4)); }
	if (Wh == TEXT("more")) { Found = FString::FromInt(StockMoreN); return Cmp(StockMoreN, S(3), I(4)); }
	if (Wh == TEXT("panel")) { Found = bStockPanel ? TEXT("open") : TEXT("shut"); return bStockPanel == (I(3) != 0); }
	const int32 G = GoodOf(S(3));
	const FWbGood* Gd = Ch.Good(G);
	if (Wh == TEXT("intray")) { const bool b = StockSlotsV.Contains(G); Found = b ? TEXT("in the tray") : TEXT("not in the tray"); return Gd && b == (I(4) != 0); }
	if (Wh == TEXT("pinned")) { const bool b = Gd && StockPinsV.Contains(Gd->Id); Found = b ? TEXT("pinned") : TEXT("not pinned"); return Gd && b == (I(4) != 0); }
	if (Wh == TEXT("card")) { const FWbGood* Cg = Ch.Good(StockCardGood); Found = Cg ? Cg->Id.ToString() : FString(TEXT("no card")); return Gd && StockCardGood == G; }
	if (Wh == TEXT("pile")) { const int32 P = StockPileV.FindRef(G); Found = FString::FromInt(P); return Gd && Cmp(P, S(4), I(5)); }
	if (Wh == TEXT("locked")) { Found = StockLockedGood >= 0 && Ch.Good(StockLockedGood) ? Ch.Good(StockLockedGood)->Id.ToString() : FString(TEXT("none")); return Gd && StockLockedGood == G; }
	if (Wh == TEXT("trend"))
	{
		const FFlow* F = StockFlowV.Find(G);
		const int32 P = F && F->bMeasured ? FMath::RoundToInt(F->PerMin) : 0;
		const FString Is = P > 0 ? TEXT("up") : P < 0 ? TEXT("down") : TEXT("none");
		Found = FString::Printf(TEXT("%s (%d a minute)"), *Is, P);
		return Gd && Is == S(4);
	}
	Found = TEXT("unknown stock_ui check");
	return false;
}
