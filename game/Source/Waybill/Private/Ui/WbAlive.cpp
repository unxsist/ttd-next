// ui-alive (the night of 2026-11-23, the notes of step 2b-first-age section 5): the world and the interface answer each
// other. Goods made or unloaded fly as small pictures from their place on the map to their chip in the stock strip,
// which bumps and ticks as each lands; goods paid fly from the chip to the build. A deed done sparkles at its row; a
// node that opens grows into a medallion over the goal card, then travels to the bar button it unlocks, which wakes;
// the first of anything rings its tray icon; the age's close is the large one. Nothing here is a pane or takes a
// click, and with Motion off (FWbSettings::bUiMotion) none of it is drawn.
//
// What happened comes from the chain (WbChain.h): game-age's goods events (each with its place and count) and world
// events, and the views compared with last frame's for a node's state, a deed done and new news.
#include "Ui/WbHud.h"
#include "WbAudio.h"
#include "WbCamera.h"
#include "WbChain.h"
#include "WbCommon.h"
#include "WbGame.h"
#include "WbLand.h"
#include "WbTools.h"
#include "WbTrains.h"
#include "WbTune.h"

namespace
{
	// sound-3's hook, called only when the audio has it (UWbAudio::Ui, n3-sound): found at compile time, so this file
	// builds before and after that branch is merged, and the sounds play from the merge on.
	template <typename E, typename... A> void WbCallUi(void (*Fn)(E, A...), int32 S, A... Args) { Fn(static_cast<E>(S), Args...); }
	template <typename T> auto WbUi(int, int32 S, FName Good, int32 Amount, float X01) -> decltype((void)&T::Ui) { WbCallUi(&T::Ui, S, Good, Amount, X01); }
	template <typename T> void WbUi(long, int32, FName, int32, float) {}

	/** How many pictures stand for a count: one for a few, five for a wagon load and more. */
	int32 Pictures(int32 Count) { return Count <= 3 ? 1 : Count <= 8 ? 2 : Count <= 20 ? 3 : Count <= 50 ? 4 : 5; }

	/** The bar button a thing a node opens belongs to (FWbNode::Opens names pictures: tool_signal, sig_path,
	 *  veh_tender_engine, tool_tunnel, bridge_long, works_...). */
	FName BarButtonFor(FName Opens)
	{
		const FString S = Opens.ToString();
		if (S.Contains(TEXT("sig")) || S.Contains(TEXT("suggest"))) { return TEXT("tool_signal"); }
		if (S.Contains(TEXT("tunnel"))) { return TEXT("tool_tunnel"); }
		if (S.Contains(TEXT("bridge"))) { return TEXT("tool_bridge"); }
		if (S.Contains(TEXT("veh")) || S.Contains(TEXT("engine")) || S.Contains(TEXT("wagon"))) { return TEXT("trains"); }
		if (S.Contains(TEXT("station"))) { return TEXT("tool_station"); }
		if (S.Contains(TEXT("works")) || S.Contains(TEXT("mine")) || S.Contains(TEXT("pit")) || S.Contains(TEXT("good"))) { return TEXT("tool_works"); }
		if (S.Contains(TEXT("depot"))) { return TEXT("tool_depot"); }
		return TEXT("research_open");
	}
}

void FWbHud::UiSound(int32 Sound, FName Good, int32 Amount, float X)
{
	WbUi<UWbAudio>(0, Sound, Good, Amount, X < 0.0f || W <= 0.0f ? 0.5f : FMath::Clamp(X / W, 0.0f, 1.0f));
}

void FWbHud::Fly(FName Picture, const FVector2f& From, const FVector2f& To, float Size, float Delay, uint64 Bump)
{
	if (!D.M.bOn || Flies.Num() >= 48) { if (Bump) { D.M.Kick(Bump, 5.0f); } return; }
	FFly F;
	F.Picture = Picture; F.From = From; F.To = To; F.Size = Size; F.Age = -FMath::Max(0.0f, Delay); F.Bump = Bump;
	const float Dist = FVector2f::Distance(From, To);
	F.Dur = FMath::Clamp(0.34f + Dist / 3200.0f, 0.38f, 0.7f);
	F.Arc = FMath::Clamp(Dist * 0.14f, 18.0f, 110.0f);
	Flies.Add(F);
}

void FWbHud::FlyToStock(int32 Good, int32 Count, const FVector& World)
{
	// s3c-track (the M16 note): no flight from the place to the strip. The chip takes the count with a soft bump and its
	// tick; over the place a small tag (the good's picture, "+N") appears with the batch and fades where it is. A batch
	// at the same place within the tag's life adds to it.
	const FWbGood* G = Game->Chain().Good(Good);
	FWbRect Chip;
	if (!G || Count <= 0) { return; }
	if (StockChipRect(Good, Chip)) { D.M.Kick(StockBumpKey(Good), 3.5f); UiSound(WbUiSnd::ChipIn, G->Id, Count, Chip.X + Chip.W * 0.5f); }
	if (!D.M.bOn) { return; }
	for (FMadeTag& T : MadeTags)
	{
		if (T.Good == Good && FVector::DistSquared(T.World, World) < 400.0 * 400.0 && T.Age < 1.2f) { T.Count += Count; T.Age = FMath::Min(T.Age, 0.25f); return; }
	}
	if (MadeTags.Num() >= 24) { MadeTags.RemoveAt(0); }
	FMadeTag T; T.Good = Good; T.Picture = G->Picture; T.Count = Count; T.World = World;
	MadeTags.Add(T);
}

void FWbHud::FlyFromStock(int32 Good, int32 Count, const FVector& World)
{
	const FWbGood* G = Game->Chain().Good(Good);
	FWbRect Chip;
	if (!G || Count <= 0 || !StockChipRect(Good, Chip)) { return; }
	D.M.Kick(StockBumpKey(Good), -4.0f);     // the chip gives: it dips
	UiSound(WbUiSnd::ChipOut, G->Id, Count, Chip.X);
	FVector2f P;
	if (!D.M.bOn || !Game->GetRig() || !Game->GetRig()->Project(World, P) || P.X < 0.0f || P.Y < 0.0f || P.X > W * Scale || P.Y > H * Scale) { return; }
	P /= Scale;
	const int32 N = Pictures(Count);
	const FVector2f From(Chip.X + Chip.W * 0.5f, Chip.Y + Chip.H * 0.5f);     // n4-stock: the good's well
	for (int32 i = 0; i < N; ++i)
	{
		const int32 Before = Flies.Num();
		Fly(G->Picture, From, P, 30.0f, 0.06f * float(i), 0);
		if (Flies.Num() == Before) { break; }
		FFly& F = Flies.Last();
		F.Good = Good; F.bIn = false; F.bWorldTo = true; F.World = World;
		F.Swoop = FMath::Clamp(FVector2f::Distance(F.From, F.To) * 0.28f, 70.0f, 210.0f);     // it drops out of the chip's underside
		F.To += FVector2f(float((i * 29) % 17) - 8.0f, float((i * 41) % 11) - 5.0f);
	}
}

void FWbHud::Cheer(EWbCheer Kind, FName Picture, const FWbRect& From)
{
	// the sound plays with motion off too: the deed is still done
	const float X = From.X + From.W * 0.5f;
	switch (Kind)
	{
	case EWbCheer::Deed: UiSound(WbUiSnd::DeedDone, NAME_None, 1, X); break;
	case EWbCheer::First: UiSound(WbUiSnd::First, NAME_None, 1, X); break;
	case EWbCheer::Town: UiSound(WbUiSnd::TownGrown, NAME_None, 1, X); break;
	case EWbCheer::Node: UiSound(WbUiSnd::NodeOpen, NAME_None, 1, X); break;
	case EWbCheer::Age: UiSound(WbUiSnd::AgeClosed, NAME_None, 1, X); break;
	}
	if (!D.M.bOn) { return; }
	FCheer C;
	C.Kind = Kind; C.Picture = Picture; C.From = From;
	if (Cheers.Num() >= 8) { Cheers.RemoveAt(0); }
	Cheers.Add(C);
}

// ------------------------------------------------------------------------------------------------ what happened

void FWbHud::Alive(float Dt)
{
	FWbChain& Ch = Game->Chain();
	const bool bFresh = !bAliveSeen || Game->GetSeed() != AliveSeed || !Game->InGame();
	if (bFresh)
	{
		// a new map, a loaded game, the title: learn the state without a word
		bAliveSeen = Game->InGame();
		AliveSeed = Game->GetSeed();
		SeenNode.Reset(); SeenDeed.Reset(); SeenNews.Reset(); SeenLow.Reset();
		StockHeld.Reset(); Flies.Reset(); Cheers.Reset(); WokeAt.Reset(); JustUnlocked.Reset();
		Unlocked.Reset(); PeopleSent.Reset();
		bAgeCard = false; bAgeCardPending = false;     // a loaded game after its gate: the mark, no card, no flourish
	}
	// measuring (`uibusy`): goods fly every third of a second from the middle of the view, a flourish every two seconds
	if (BusyLeft > 0.0f)
	{
		BusyLeft -= Dt;
		BusyClock += Dt;
		const int32 Step = int32(BusyClock / 0.33f);
		if (Step != BusyStep)
		{
			BusyStep = Step;
			const FVector2f Mid(W * (0.35f + 0.3f * FMath::Frac(Step * 0.37f)), H * (0.4f + 0.25f * FMath::Frac(Step * 0.61f)));
			for (int32 i = 0; i < 3; ++i) { Fly(Step % 2 == 0 ? FName(TEXT("good_timber")) : FName(TEXT("good_logs")), Mid, FVector2f(60.0f + 20.0f * i, 50.0f), 26.0f, 0.07f * i, StockBumpKey(Step % 2)); }
			if (Step % 6 == 0) { ScriptCheer(Step % 12 == 0 ? TEXT("node") : TEXT("deed")); }
			if (Step % 6 == 3) { ScriptCheer(TEXT("first")); }
		}
	}

	// goods on the move (game-age's events, each with its place and count): what raises the stock flies from its place
	// to the chip; what the stock pays flies from the chip to the place. Fuel burnt is a steady trickle: no flight, the
	// number just rolls. A busy works would send a picture every second or two for ever, so each place gathers what
	// it made for a moment and sends it together.
	const uint64 Seq = Ch.GoodsEventSeq();
	if (bFresh || Seq < AliveGoodsSeq) { AliveGoodsSeq = Seq; Pending.Reset(); }
	for (const FWbGoodsEvent& E : Ch.GoodsEvents())
	{
		if (E.Seq <= AliveGoodsSeq || E.Count <= 0) { continue; }
		if (E.Stock > 0)
		{
			const uint64 Key = (uint64(E.Good) << 48) ^ (uint64(E.Works) << 32) ^ (uint64(E.Station) << 16) ^ uint64(E.Train);
			FPending& Pn = Pending.FindOrAdd(Key);
			if (Pn.Count == 0) { Pn.Since = D.M.Now; }
			Pn.Good = E.Good; Pn.Count += E.Count; Pn.World = E.World;
		}
		else if (E.Stock < 0 && E.Kind != EWbGoodsEventKind::Burned) { FlyFromStock(E.Good, E.Count, E.World); }
		else if ((E.Kind == EWbGoodsEventKind::Boarded || E.Kind == EWbGoodsEventKind::Alighted) && D.M.bOn && E.Train && Game->GetRig() && Game->GetTrains())
		{
			// passengers are not stock: a few of their picture fly between the platform and the train's tag, so a
			// passenger train is as alive as a goods train (only in view; once a second for a train at a station)
			const uint64 Key = (uint64(E.Station) << 32) | uint64(E.Train);
			double& Sent = PeopleSent.FindOrAdd(Key, -100.0);
			FVector Tw;
			FVector2f Pp, Tp;
			if (D.M.Now - Sent >= 1.0 && Game->GetTrains()->EnginePos(E.Train, Tw) && Game->GetRig()->Project(E.World, Pp) && Game->GetRig()->Project(Tw + FVector(0.0, 0.0, 420.0), Tp))
			{
				Pp /= Scale; Tp /= Scale;
				const bool bIn = [&](const FVector2f& Q) { return Q.X > 0.0f && Q.Y > 0.0f && Q.X < W && Q.Y < H; }(Pp) && Tp.X > 0.0f && Tp.Y > 0.0f && Tp.X < W && Tp.Y < H;
				if (bIn)
				{
					Sent = D.M.Now;
					const bool bBoard = E.Kind == EWbGoodsEventKind::Boarded;
					const int32 Np = FMath::Min(3, Pictures(E.Count));
					for (int32 i = 0; i < Np; ++i)
					{
						const int32 Before = Flies.Num();
						const FVector2f Jit(float((i * 31) % 15) - 7.0f, float((i * 17) % 9) - 4.0f);
						Fly(E.Picture, (bBoard ? Pp : Tp) + Jit, bBoard ? Tp : Pp, 24.0f, 0.1f * float(i), 0);
						if (Flies.Num() == Before) { break; }
						FFly& F = Flies.Last();
						F.bIn = false; F.bWorldTo = true; F.World = bBoard ? Tw + FVector(0.0, 0.0, 420.0) : E.World;
					}
				}
			}
		}
	}
	AliveGoodsSeq = Seq;
	for (auto It = Pending.CreateIterator(); It; ++It)
	{
		FPending& Pn = It.Value();
		if (Pn.Count > 0 && D.M.Now - Pn.Sent >= 1.1 && D.M.Now - Pn.Since >= 0.12)
		{
			FlyToStock(Pn.Good, Pn.Count, Pn.World);
			Pn.Count = 0;
			Pn.Sent = D.M.Now;
		}
		else if (Pn.Count == 0 && D.M.Now - Pn.Sent > 10.0) { It.RemoveCurrent(); }
	}

	// what happened in the world: a town grew a tier (its tray icon rings; game-age draws the world's part)
	const uint64 Wseq = Ch.WorldEventSeq();
	if (bFresh || Wseq < AliveWorldSeq) { AliveWorldSeq = Wseq; }
	for (const FWbWorldEvent& E : Ch.WorldEvents())
	{
		if (E.Seq <= AliveWorldSeq) { continue; }
		if (E.Kind == EWbWorldEventKind::TownTier)
		{
			const float Ds = D.L.Round;
			Cheer(EWbCheer::Town, E.Picture, FWbRect(W - D.L.Margin - Ds, D.L.Margin, Ds, Ds));
		}
	}
	AliveWorldSeq = Wseq;

	// the coal chip's warning begins: its sound, once
	for (const FWbStockChip& C : Ch.Stock())
	{
		const bool bWarn = !C.bLocked && (C.bLow || C.bEmpty);
		bool& bWas = SeenLow.FindOrAdd(C.Good, false);
		if (bWarn && !bWas && !bFresh) { FWbRect R; UiSound(WbUiSnd::LowCoal, NAME_None, 1, StockChipRect(C.Good, R) ? R.X : -1.0f); }
		bWas = bWarn;
	}

	// research: a deed done, a node opened
	for (const FWbNode& N : Ch.Nodes())
	{
		const uint8* Was = SeenNode.Find(N.Index);
		const bool bOpened = Was && *Was != uint8(EWbNodeState::Open) && N.State == EWbNodeState::Open;
		SeenNode.Add(N.Index, uint8(N.State));
		bool bSelected = Ch.SelectedNode() == &N;
		for (int32 i = 0; i < N.Deeds.Num(); ++i)
		{
			const uint64 Key = (uint64(N.Index) << 8) | uint64(i);
			const uint8* WasDone = SeenDeed.Find(Key);
			const bool bNow = N.Deeds[i].bDone;
			if (WasDone && !*WasDone && bNow && !bFresh && bSelected && !bOpened && GoalDeedRects.IsValidIndex(i))
			{
				Cheer(EWbCheer::Deed, N.Deeds[i].Picture, GoalDeedRects[i]);
			}
			SeenDeed.Add(Key, bNow ? 1 : 0);
		}
		// step 3: the turn of an age plays its own beats (the ticket, the bar waking in time): the gate's card and the
		// nodes that open with the turn (Brick and stone) make no flourish of their own
		if (bOpened && !bFresh && Ch.Turn().bOn && Ch.Turn().T < 1.0f) { continue; }
		if (bOpened && !bFresh)
		{
			if (N.bGate) { bAgeCardPending = true; AgeCardAge = N.Age; }     // the end of the age: its card opens when the medallion lands
			const FName Pic = FWbUiPictures::Get().Has(N.Picture) || N.Opens.Num() == 0 ? N.Picture : N.Opens[0];
			Cheer(N.bGate ? EWbCheer::Age : EWbCheer::Node, Pic, GoalPicRect.W > 0.0f ? GoalPicRect : FWbRect(W * 0.5f - 40.0f, H * 0.6f, 80.0f, 80.0f));
			if (D.M.bOn && Cheers.Num() > 0)
			{
				// the bar buttons it wakes: game-age names them (FWbNode::Buttons); else by what it opens
				FCheer& C = Cheers.Last();
				for (const FName& B : N.Buttons) { C.Wake.AddUnique(B); }
				if (C.Wake.Num() == 0) { C.Wake.Add(N.Opens.Num() > 0 ? BarButtonFor(N.Opens[0]) : FName(TEXT("research_open"))); }
				C.WakeId = C.Wake[0];
				C.Opens = N.Opens;
			}
		}
	}

	// a button that lost its padlock without a node's flourish (a sandbox, a loaded game) just is unlocked
	bool bNodeCheer = false;
	for (const FCheer& C : Cheers) { bNodeCheer |= C.Kind == EWbCheer::Node || C.Kind == EWbCheer::Age; }
	if (!bNodeCheer) { JustUnlocked.Reset(); }

	// the tray: the first of anything rings its icon as it arrives
	for (const FWbNews& N : Ch.News())
	{
		if (SeenNews.Contains(N.Id)) { continue; }
		SeenNews.Add(N.Id);
		if (bFresh) { continue; }
		if (N.Kind == EWbNewsKind::FirstArrival || N.Kind == EWbNewsKind::FirstMade)
		{
			const float Ds = D.L.Round;
			Cheer(EWbCheer::First, N.Picture, FWbRect(W - D.L.Margin - Ds, D.L.Margin, Ds, Ds));     // it arrives on top
		}
	}
	if (SeenNews.Num() > 256) { SeenNews.Reset(); for (const FWbNews& N : Ch.News()) { SeenNews.Add(N.Id); } }
}

// ------------------------------------------------------------------------------------------------ drawing them

void FWbHud::AliveDraw(float Dt)
{
	const FWbLook& L = D.L;
	AWbCameraRig* Rig = Game->GetRig();

	// ---- s3c-track: the tags of goods made, over their place (in at 0.25 s, held, out by 2.6 s; a few pixels' rise)
	{
		const float Life = FWbTune::Get().F(TEXT("alive.made_tag_s"), 2.6f);
		const float Lift = FWbTune::Get().F(TEXT("chips.lift_m"), 9.0f) * 100.0f;
		const FWbFont Nf = L.Number(12.0f);
		for (int32 i = MadeTags.Num() - 1; i >= 0; --i)
		{
			FMadeTag& T = MadeTags[i];
			T.Age += Dt;
			if (T.Age >= Life) { MadeTags.RemoveAt(i); continue; }
			FVector2f P;
			if (!Rig || !Rig->Project(T.World + FVector(0, 0, Lift), P)) { continue; }
			P /= Scale;
			const float In = FMath::Clamp(T.Age / 0.25f, 0.0f, 1.0f), Out = FMath::Clamp((Life - T.Age) / 0.8f, 0.0f, 1.0f);
			const float A = WbEase::Out(In) * Out;
			if (A <= 0.02f) { continue; }
			const FString Txt = TEXT("+") + FWbDraw::Num(T.Count);
			const float Ht = 20.0f, Pic = 15.0f;
			const float Wd = 4.0f + Pic + 3.0f + D.TextW(Txt, Nf) + 6.0f;
			// above the place's own chip (WbWorldChips: its top at P.Y - 28 - 6), with 2 px of air before it rises 6 px
			// (s3c-track-c: it had covered the chip's top border by about 3 px)
			const float ChipTop = P.Y - 28.0f - 6.0f;
			const FWbRect R(FMath::RoundToFloat(P.X - Wd * 0.5f), FMath::RoundToFloat(ChipTop - 2.0f - Ht - 6.0f * WbEase::Out(FMath::Clamp(T.Age / Life, 0.0f, 1.0f))), Wd, Ht);
			if (R.R() < 0.0f || R.X > W || R.B() < 0.0f || R.Y > H) { continue; }
			// s3d-b (the newcomer's stills: "+4" over the log): no world tag draws over a panel (the log, a card, the bar)
			bool bUnder = false;
			for (const FWbRect& Pn : PrevPanes) { if (R.X < Pn.R() && R.R() > Pn.X && R.Y < Pn.B() && R.B() > Pn.Y) { bUnder = true; break; } }
			if (bUnder) { continue; }
			D.PushXf(FVector2f(0, 0), 1.0f, FVector2f(0, 0), A);
			D.Fill(R, L.Card.WithA(0.88f), Ht * 0.5f);
			D.Stroke(R, L.Edge, Ht * 0.5f, 1.0f, true);
			D.Picture(T.Picture, FWbRect(R.X + 4.0f, R.Y + (Ht - Pic) * 0.5f, Pic, Pic));
			D.TextBox(R.X + 4.0f + Pic + 3.0f, R.Y, Ht, Txt, Nf, L.Ink);
			D.PopXf();
		}
	}

	// ---- the flights
	for (int32 i = 0; i < Flies.Num(); ++i)
	{
		FFly& F = Flies[i];
		F.Age += Dt;
		if (F.Age < 0.0f) { continue; }
		if (F.bWorldTo && Rig)
		{
			FVector2f P;
			if (Rig->Project(F.World, P)) { F.To = P / Scale; }     // the build stays where it is while the camera moves
		}
		const float T = F.Age / F.Dur;
		if (T >= 1.0f)
		{
			// landed: the chip bumps, ticks, and its number takes this picture's share
			if (F.bIn)
			{
				if (F.Bump) { D.M.Kick(F.Bump, 5.5f); }
				if (const FWbGood* G = Game->Chain().Good(F.Good)) { UiSound(WbUiSnd::ChipIn, G->Id, F.Amount, F.To.X); }
				D.M.Fire(WbKey(TEXT("stock_land"), F.Good));
			}
			else { D.M.Fire(WbKey(TEXT("fly_puff"), int64(F.To.X), int64(F.To.Y))); Puffs.Add({ F.To, 0.0f }); }
			Flies.RemoveAt(i--);
			continue;
		}
		// a soft arc, bowing upwards; quick off the mark, gentle into place
		const float E = WbEase::InOut(T);
		const FVector2f Dir = F.To - F.From;
		const float Len = FMath::Max(1.0f, Dir.Size());
		FVector2f Nrm(-Dir.Y / Len, Dir.X / Len);
		if (Nrm.Y > 0.0f) { Nrm = -Nrm; }
		FVector2f Mid = (F.From + F.To) * 0.5f + Nrm * F.Arc;
		// to or from a stock chip: the curve's turning point hangs under the chip, so the picture rises into it (or
		// drops out of it) from below
		if (F.Swoop > 0.0f) { const FVector2f Chip = F.bIn ? F.To : F.From, Far = F.bIn ? F.From : F.To; Mid = FVector2f(Chip.X + (Far.X - Chip.X) * 0.12f, Chip.Y + F.Swoop); }
		auto At = [&](float U) { const float V = 1.0f - U; return F.From * (V * V) + Mid * (2.0f * V * U) + F.To * (U * U); };
		// small where it leaves, largest on the way, a little smaller where it lands
		const float Grow = FMath::Clamp(T / 0.18f, 0.0f, 1.0f);
		// (into the chip: it shrinks and thins over the last stretch, so it is taken in and does not cover the number)
		const float End = WbEase::In(FMath::Clamp((T - 0.78f) / 0.22f, 0.0f, 1.0f));
		const float Sc = (0.55f + 0.45f * WbEase::Out(Grow)) * (1.0f + 0.22f * FMath::Sin(T * PI)) * (1.0f - (F.bIn ? 0.3f : 0.35f) * End);
		const float Al = FMath::Clamp(T / 0.1f, 0.0f, 1.0f) * (1.0f - (F.bIn ? 0.6f : 1.0f) * End);
		const FWbRect Base(0.0f, 0.0f, F.Size, F.Size);
		auto Draw = [&](const FVector2f& P, float S, float A)
		{
			// the resting picture, moved and scaled by the list (one size in the atlas, however it flies)
			D.PushXf(P - FVector2f(F.Size * 0.5f, F.Size * 0.5f), S, FVector2f(F.Size * 0.5f, F.Size * 0.5f), A);
			D.PictureOr(F.Picture, TEXT("goods"), Base);
			D.PopXf();
		};
		if (E > 0.08f) { Draw(At(FMath::Max(0.0f, E - 0.07f)), Sc * 0.9f, Al * 0.22f); }     // a short trail
		Draw(At(E), Sc, Al);
	}
	// a paid good's landing: a small ring where the build took it
	for (int32 i = Puffs.Num() - 1; i >= 0; --i)
	{
		FPuff& P = Puffs[i];
		P.Age += Dt;
		const float T = P.Age / 0.35f;
		if (T >= 1.0f) { Puffs.RemoveAt(i); continue; }
		D.Ripple(P.At.X, P.At.Y, 4.0f, 20.0f, T, L.CardSolid.WithA(0.9f));
	}

	// ---- the flourishes
	for (int32 i = 0; i < Cheers.Num(); ++i)
	{
		FCheer& C = Cheers[i];
		C.Age += Dt;
		const FVector2f O(C.From.X + C.From.W * 0.5f, C.From.Y + C.From.H * 0.5f);
		const FWbCol Gold = FWbCol::Hex(0xE2A93B), Teal = L.Accent;
		if (C.Kind == EWbCheer::Deed)
		{
			// a deed done: a ring and a sparkle at its picture, a light along its row
			const float T = C.Age / 0.7f;
			if (T >= 1.0f) { Cheers.RemoveAt(i--); continue; }
			const FVector2f P(C.From.X + 14.0f, O.Y);
			D.Ripple(P.X, P.Y, 8.0f, 30.0f, T, Teal);
			D.Sparkle(P.X, P.Y, 26.0f, FMath::Clamp(T * 1.15f, 0.0f, 0.999f), Gold, 8);
			D.Glint(C.From, FMath::Clamp(T * 1.4f, 0.0f, 1.0f), 0.5f);
		}
		else if (C.Kind == EWbCheer::First || C.Kind == EWbCheer::Town)
		{
			// the tray icon rings twice and sparkles
			const float T = C.Age / 1.0f;
			if (T >= 1.0f) { Cheers.RemoveAt(i--); continue; }
			const float R0 = C.From.W * 0.5f;
			D.Ripple(O.X, O.Y, R0, R0 + 26.0f, FMath::Clamp(T / 0.6f, 0.0f, 1.0f), Teal);
			D.Ripple(O.X, O.Y, R0, R0 + 34.0f, FMath::Clamp((T - 0.22f) / 0.7f, 0.0f, 1.0f), Gold);
			D.Sparkle(O.X, O.Y, R0 + 22.0f, FMath::Clamp((T - 0.05f) / 0.8f, 0.0f, 1.0f), Gold, C.Kind == EWbCheer::Town ? 14 : 10);
		}
		else
		{
			// a node opens (the age: the same, larger and longer): its picture rises out of the goal card into a round
			// medallion with a ring that draws shut and a turning sparkle, holds a breath, then travels to the bar
			// button it unlocks, which wakes
			const bool bAge = C.Kind == EWbCheer::Age;
			const float Rise = 0.32f, Hold = bAge ? 1.9f : 0.85f, Flight = 0.5f;
			const float Big = bAge ? 224.0f : 112.0f;
			const FVector2f Up = bAge ? FVector2f(W * 0.5f, H * 0.4f) : FVector2f(FMath::Max(O.X, Big * 0.5f + 20.0f), C.From.Y - Big * 0.5f - 34.0f);
			FVector2f To = Up;
			if (JustUnlocked.Num() > 0 && BarButtons.Contains(JustUnlocked[0]) && !C.Wake.Contains(JustUnlocked[0])) { C.WakeId = JustUnlocked[0]; }     // the bar button that lost its padlock
			if (bAge && AgeMarkRect.W > 0.0f) { To = FVector2f(AgeMarkRect.X + 38.0f, AgeMarkRect.Y + AgeMarkRect.H * 0.5f); }     // the age: its door lands where the closed-age mark comes
			else if (const FWbRect* B = BarButtons.Find(C.WakeId)) { To = FVector2f(B->X + B->W * 0.5f, B->Y + B->H * 0.5f); }
			else if (const FWbRect* B2 = BarButtons.Find(FName(TEXT("research_open")))) { To = FVector2f(B2->X + B2->W * 0.5f, B2->Y + B2->H * 0.5f); }
			const float A = C.Age;
			if (A >= Rise + Hold + Flight)
			{
				// landed: the button wakes (the bar draws it)
				const FName Id = BarButtons.Contains(C.WakeId) ? C.WakeId : FName(TEXT("research_open"));
				WokeAt.Add(Id, D.M.Now);
				for (const FName& J : JustUnlocked) { WokeAt.Add(J, D.M.Now); }     // every button it unlocked wakes
				for (const FName& J : C.Wake) { if (BarButtons.Contains(J)) { WokeAt.Add(J, D.M.Now); } }
				//: the things it opens pop over that button for a moment
				if (C.Opens.Num() > 0) { FUnlocked U; U.Button = Id; U.Pictures = C.Opens; Unlocked.Add(U); if (Unlocked.Num() > 3) { Unlocked.RemoveAt(0); } }
				JustUnlocked.Reset();
				Cheers.RemoveAt(i--);
				continue;
			}
			FVector2f P; float Size; float Ring = 0.0f, Shine = 0.0f;
			if (A < Rise) { const float U = WbEase::Out(A / Rise); P = FMath::Lerp(O, Up, U); Size = FMath::Lerp(FMath::Min(C.From.W, C.From.H) * 0.8f, Big, WbEase::Back(A / Rise)); Ring = A / Rise * 0.3f; }
			else if (A < Rise + Hold) { const float U = (A - Rise) / Hold; P = Up + FVector2f(0.0f, -3.0f * FMath::Sin(U * PI)); Size = Big * (1.0f + 0.03f * FMath::Sin(U * PI)); Ring = 0.3f + 0.7f * FMath::Clamp(U / 0.45f, 0.0f, 1.0f); Shine = U; }
			else
			{
				const float U = (A - Rise - Hold) / Flight, E = WbEase::InOut(U);
				const FVector2f Mid = (Up + To) * 0.5f + FVector2f(0.0f, -60.0f);
				P = Up * ((1.0f - E) * (1.0f - E)) + Mid * (2.0f * (1.0f - E) * E) + To * (E * E);
				Size = FMath::Lerp(Big, 40.0f, E); Ring = 1.0f;
			}
			if (bAge && A < Rise + Hold)
			{
				// the age's close: a soft light over the whole screen, breathing out
				const float V = FMath::Clamp(A / 0.4f, 0.0f, 1.0f) * FMath::Clamp((Rise + Hold - A) / 0.5f, 0.0f, 1.0f);
				D.Fill(FWbRect(0.0f, 0.0f, W, H), FWbCol::Hex(0xFFF6DC, 0.2f * V));
			}
			const FWbRect M(P.X - Size * 0.5f, P.Y - Size * 0.5f, Size, Size);
			const float Rd = Size * 0.5f;
			// rays behind, turning slowly
			if (A >= Rise * 0.6f && A < Rise + Hold)
			{
				const float U = (A - Rise * 0.6f) / (Hold + Rise * 0.4f);
				const int32 Rays = bAge ? 24 : 12;
				for (int32 k = 0; k < Rays; ++k)
				{
					const float Ang = float(k) * 2.0f * PI / float(Rays) + U * 0.5f;
					const float R0 = Rd + 6.0f, R1 = Rd + (k % 2 == 0 ? 0.42f : 0.26f) * Size * FMath::Sin(FMath::Clamp(U * 1.1f, 0.0f, 1.0f) * PI);
					const FVector2f Dir(FMath::Cos(Ang), FMath::Sin(Ang));
					if (R1 > R0) { D.Lines({ P + Dir * R0, P + Dir * R1 }, Gold.WithA(0.75f * FMath::Sin(FMath::Clamp(U, 0.0f, 1.0f) * PI)), k % 2 == 0 ? 2.2f : 1.4f); }
				}
			}
			D.Card(M, Rd, true);
			D.Fill(M.Inset(3.0f), L.CardSolid, Rd - 3.0f);
			// the picture, the resting one scaled by the list
			{
				const float Ps = Big * 0.72f;
				D.PushXf(P - FVector2f(Ps * 0.5f, Ps * 0.5f), Size / Big, FVector2f(Ps * 0.5f, Ps * 0.5f), 1.0f);
				D.PictureOr(C.Picture, TEXT("diagram"), FWbRect(0.0f, 0.0f, Ps, Ps));
				D.PopXf();
			}
			// the teal ring: opens as arcs of dots round the rim until it is whole
			if (Ring > 0.0f)
			{
				const int32 Dots = bAge ? 56 : 40;
				const int32 Lit = FMath::Clamp(FMath::RoundToInt(Ring * Dots), 0, Dots);
				TArray<FVector2f> Arc;
				for (int32 k = 0; k <= Lit; ++k) { const float Ang = -PI * 0.5f + float(k) * 2.0f * PI / float(Dots); Arc.Add(P + FVector2f(FMath::Cos(Ang), FMath::Sin(Ang)) * (Rd - 2.5f)); }
				D.Lines(Arc, Teal, FMath::Max(2.0f, Size * 0.028f));
			}
			if (Shine > 0.0f && Shine < 0.6f) { D.Glint(M.Inset(Size * 0.12f), Shine / 0.6f, 0.5f); }
			if (A > Rise && A < Rise + 0.6f) { D.Ripple(P.X, P.Y, Rd, Rd + (bAge ? 90.0f : 44.0f), (A - Rise) / 0.6f, Teal); }
			if (bAge)
			{
				// the age's close: two more rings going out wide, and a far ring of sparks
				if (A > Rise + 0.3f && A < Rise + 1.1f) { D.Ripple(P.X, P.Y, Rd, Rd + 170.0f, (A - Rise - 0.3f) / 0.8f, Gold); }
				if (A > Rise + 0.7f && A < Rise + 1.7f) { D.Ripple(P.X, P.Y, Rd, Rd + 260.0f, (A - Rise - 0.7f) / 1.0f, Teal); }
				if (A > Rise + 0.2f && A < Rise + 1.5f) { D.Sparkle(P.X, P.Y, Rd + 120.0f, (A - Rise - 0.2f) / 1.3f, Gold, 20); }
			}
		}
	}

	// ---- what a node just opened: its things pop one after another in a small tray over the button that woke, stay
	// a breath and leave (never a pane, no click)
	for (int32 i = 0; i < Unlocked.Num(); ++i)
	{
		FUnlocked& U = Unlocked[i];
		U.Age += Dt;
		const FWbRect* B = BarButtons.Find(U.Button);
		if (U.Age > U.Life || !B) { Unlocked.RemoveAt(i--); continue; }     // (the list takes the tray out softly)
		const int32 Np = FMath::Min(U.Pictures.Num(), 5);
		const float Ts = 50.0f, Gap = 5.0f, Pad = 7.0f;
		const float Wd = 2.0f * Pad + Np * Ts + (Np - 1) * Gap, Ht = Ts + 2.0f * Pad;
		const FWbRect R(FMath::Clamp(FMath::RoundToFloat(B->X + B->W * 0.5f - Wd * 0.5f), 8.0f, W - Wd - 8.0f), FMath::RoundToFloat(FMath::Min(TrayTop, BarRect.Y) - 8.0f - Ht), Wd, Ht);
		const FWbArrive Arrive(D, WbKey(U.Button, 77), R, EWbArrive::Rise);
		D.Card(R, -1.0f, true);
		for (int32 k = 0; k < Np; ++k)
		{
			const float T = FMath::Clamp((U.Age - 0.14f - 0.11f * float(k)) / 0.3f, 0.0f, 1.0f);
			if (T <= 0.0f) { continue; }
			const FWbRect Tr(R.X + Pad + k * (Ts + Gap), R.Y + Pad, Ts, Ts);
			D.PushXf(FVector2f(0.0f, 0.0f), 0.55f + 0.45f * WbEase::Back(T), FVector2f(Tr.X + Ts * 0.5f, Tr.Y + Ts * 0.5f), T);
			D.Well(Tr, EWbLook::Normal);
			D.PictureOr(U.Pictures[k], TEXT("diagram"), Tr.Inset(3.0f), U.bLocked);
			if (U.bLocked) { D.Padlock(Tr.R() - 9.0f, Tr.Y + 9.0f, 15.0f); }     // step 3: what the age brings later, shown locked
			D.PopXf();
			if (T > 0.0f && T < 1.0f) { D.Ripple(Tr.X + Ts * 0.5f, Tr.Y + Ts * 0.5f, Ts * 0.4f, Ts * 0.75f, T, L.Accent); }
		}
	}
}

void FWbHud::ScriptCheer(const FString& Kind)
{
	const FWbNode* N = Game->Chain().SelectedNode();
	const FName Pic = N ? (FWbUiPictures::Get().Has(N->Picture) || N->Opens.Num() == 0 ? N->Picture : N->Opens[0]) : FName(TEXT("pic_research"));
	const float Ds = D.L.Round;
	const FWbRect Tray(W - D.L.Margin - Ds, D.L.Margin, Ds, Ds);
	if (Kind == TEXT("deed")) { Cheer(EWbCheer::Deed, Pic, GoalDeedRects.Num() > 0 ? GoalDeedRects[0] : GoalRect); }
	else if (Kind == TEXT("first")) { Cheer(EWbCheer::First, Pic, Tray); }
	else if (Kind == TEXT("town")) { Cheer(EWbCheer::Town, Pic, Tray); }
	else
	{
		Cheer(Kind == TEXT("age") ? EWbCheer::Age : EWbCheer::Node, Pic, GoalPicRect.W > 0.0f ? GoalPicRect : FWbRect(60.0f, H - 160.0f, 120.0f, 120.0f));
		if (Cheers.Num() > 0)
		{
			Cheers.Last().WakeId = N && N->Opens.Num() > 0 ? FName(TEXT("tool_signal")) : FName(TEXT("research_open"));
			if (N) { Cheers.Last().Opens = N->Opens; }
			// (a film on a map with every node open has no node to show: the signal kinds stand in)
			if (Cheers.Last().Opens.Num() == 0) { Cheers.Last().Opens = { FName(TEXT("pic_sig_path")), FName(TEXT("pic_sig_path_oneway")), FName(TEXT("pic_sig_block")), FName(TEXT("pic_suggest")) }; Cheers.Last().WakeId = FName(TEXT("tool_signal")); }
		}
	}
}
