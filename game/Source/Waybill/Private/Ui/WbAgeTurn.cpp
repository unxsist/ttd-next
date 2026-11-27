// Step 3 (game-age2): the turn of an age in the interface (the notes of step 3-second-age section 8, FWbTurn in WbChain.h).
//
// Second by second, in the ticket office character (art/2d/ui3/char_ticket), never a pop-up and never a dim over the
// world: the gate's medallion lifts from the goal card (0.0), becomes the closed age's ticket and its nodes print as
// stamps in one quick run (0.4 to 1.2), the ticket turns like a page and shows the new age, its numeral and its name in
// one line at the top centre (1.2 to 2.0); the stock tray grows the age's wells (4.0, WbStock.cpp holds them until
// then); the bar wakes (5.5 the Works button with what is in it, 6.0 the research button's numeral turns, 6.5 the
// bridge button shows the viaduct under its padlock); the goal card comes back as a page with the new node (7.0,
// WbTray.cpp); the guide's ghost and its ring on the Works button come at 9.0 (WbTray.cpp, WbFirst.cpp) while the
// ticket slides into the research button. The bar and the world take every click throughout; Esc or a click on the
// world skips to the end state (FWbChain::TurnSkip: no ticket, no ring left).
#include "Ui/WbHud.h"
#include "Ui/WbUiLang.h"
#include "WbAudio.h"
#include "WbChain.h"
#include "WbCommon.h"
#include "WbCore.h"
#include "WbGame.h"
#include "WbLand.h"
#include "WbCamera.h"
#include "WbTune.h"

namespace
{
	const TCHAR* GTurnRoman[] = { TEXT("I"), TEXT("II"), TEXT("III"), TEXT("IV"), TEXT("V"), TEXT("VI") };
	/** The line on the new age's ticket: its number and its name (English; the language table has the Dutch). */
	const TCHAR* GTurnName[] = { TEXT("The first age"), TEXT("The second age: steel"), TEXT("The third age: diesel"), TEXT("The fourth age"), TEXT("The fifth age"), TEXT("The sixth age") };

	/** The goods an age brings into the stock tray: their wells come in at 4.0 s (bricks to spend, steel locked). */
	void AgeGoods(int32 Age, TArray<FName>& Out)
	{
		if (Age == 1) { Out = { FName(TEXT("bricks")), FName(TEXT("steel")) }; }
		else if (Age == 2) { Out = { FName(TEXT("diesel")), FName(TEXT("cement")) }; }     // step 4a: cement's well waits under its padlock
	}
	/** Step 4a: the raw good an age brings, shown first on its ticket (clay, oil): never a well of the tray. */
	FName AgeRawGood(int32 Age) { return Age == 1 ? FName(TEXT("clay")) : Age == 2 ? FName(TEXT("oil")) : NAME_None; }
	/** Step 4a: the size of the goods on the new age's ticket (section 10: the third age's at least 64 px). */
	float AgeGoodPx(int32 Age) { return Age >= 2 ? 64.0f : 40.0f; }
}

bool FWbHud::TurnHidesGood(int32 Good) const
{
	return Game && Game->Chain().Turn().Before(Game->Chain().Turn().B.WellsAt) && TurnGoods.Contains(Good);
}

void FWbHud::TurnTicket(const FWbRect& R, int32 Face, float Stamps)
{
	const FWbLook& L = D.L;
	const FWbChain& Ch = Game->Chain();
	const FWbTurn& Tn = Ch.Turn();
	const int32 Age = FMath::Clamp(Face == 0 ? Tn.Age - 1 : Tn.Age, 0, 5);
	// the card: a ticket with its double rule and the paper's grain
	for (const FWbShadowLayer& Sl : L.ShadowLift) { D.Shadow(R, Sl, 4.0f); }
	D.Ticket(R, L.CardSolid, L.Notch, L.Edge, 2);
	D.Paper(R.Inset(2.0f));
	// the numeral in its ring at the left (the new age: teal, or the age's own printed ticket when the art has it)
	const float Rs = R.H - 26.0f;
	FWbRect Nr(R.X + 16.0f, R.Y + 13.0f, Rs, Rs);
	const FName Art(*FString::Printf(TEXT("age_ticket_%d"), Age + 1));
	if (Face == 1 && FWbUiPictures::Get().Has(Art))
	{
		// the art's own ticket of the age (s3-art-c), at its own shape and the card's height
		const float Ph = R.H - 16.0f, Pw = FMath::Min(R.W * 0.4f, Ph * FMath::Max(0.5f, FWbDraw::PictureAspect(Art)));
		Nr = FWbRect(R.X + 10.0f, R.Y + 8.0f, Pw, Ph);
		D.Picture(Art, Nr);
	}
	else
	{
		D.Fill(Nr, Face == 1 ? L.Accent : L.CardSolid, Rs * 0.5f);
		D.Stroke(Nr, Face == 1 ? L.Accent : L.Rule.MulA(0.8f), Rs * 0.5f, 2.0f, false);
		D.Stroke(Nr.Inset(3.5f), Face == 1 ? FWbCol::Hex(0xEEDFBC, 0.85f) : L.Rule.MulA(0.45f), Rs * 0.5f - 3.5f, 1.0f, false);
		D.TextBox(Nr.X, Nr.Y, Nr.H, GTurnRoman[Age], L.Number(Rs * 0.46f), Face == 1 ? FWbCol::Hex(0xF4E9CD) : L.Ink, Nr.W, 0.5f);
	}
	const float Tx = Nr.R() + 16.0f, Tw = R.R() - 18.0f - Tx;
	if (Face == 0)
	{
		// the closed age: its name in small capitals, its nodes in a row, each stamped as the run passes it
		D.TextBox(Tx, R.Y + 14.0f, 18.0f, GTurnName[Age], L.Label(12.0f), L.Ink2, Tw, 0.0f);
		TArray<const FWbNode*> Nodes;
		for (const FWbNode& N : Ch.Nodes()) { if (N.Age == Age && (N.State != EWbNodeState::Later || N.bGate)) { Nodes.Add(&N); } }
		const int32 Nn = Nodes.Num();
		if (Nn > 0)
		{
			const float Gap = 5.0f, Ds = FMath::Min(36.0f, (Tw - (Nn - 1) * Gap) / Nn);
			for (int32 i = 0; i < Nn; ++i)
			{
				const FWbRect Cr(Tx + i * (Ds + Gap), R.Y + 42.0f, Ds, Ds);
				D.Fill(Cr, L.Well, Ds * 0.5f);
				D.Stroke(Cr, L.Edge, Ds * 0.5f, 1.0f);
				D.Picture(Nodes[i]->Picture, Cr.Inset(2.5f), FWbCol(1, 1, 1, 0.6f));
				const float K = FMath::Clamp(Stamps * float(Nn + 2) - float(i), 0.0f, 1.0f);     // one after another
				if (K > 0.0f)
				{
					D.PushXf(FVector2f(0.0f, 0.0f), 1.6f - 0.6f * WbEase::Out(K), FVector2f(Cr.X + Ds * 0.5f, Cr.Y + Ds * 0.5f), K);
					D.Stamp(Cr.X + Ds * 0.5f, Cr.Y + Ds * 0.5f, Ds * 0.95f);
					D.PopXf();
				}
			}
		}
	}
	else
	{
		// the new age: its name in one line, the condensed capitals of a card's heading; a printed rule under it with
		// the goods the age brings, small
		D.TextBox(Tx, R.Y + 16.0f, 32.0f, GTurnName[Age], L.Head(25.0f), L.Ink, Tw, 0.0f);
		D.Leader(Tx, Tx + Tw, R.Y + 56.0f, 0.8f);
		TArray<FName> Goods;
		AgeGoods(Age, Goods);
		float Gx = Tx;
		const FName Raw = AgeRawGood(Age);
		if (!Raw.IsNone() && Ch.GoodIndex(Raw) >= 0) { Goods.Insert(Raw, 0); }
		const float Gp = AgeGoodPx(Age);
		for (const FName& G : Goods)
		{
			const int32 Gi = Ch.GoodIndex(G);
			const FWbGood* Gd = Ch.Good(Gi);
			if (!Gd) { continue; }
			D.Picture(Gd->Picture, FWbRect(Gx, R.Y + 64.0f, Gp, Gp));
			Gx += Gp + 8.0f;
		}
	}
}

void FWbHud::AgeTurn(float Dt)
{
	FWbChain& Ch = Game->Chain();
	const FWbTurn& Tn = Ch.Turn();
	const FWbLook& L = D.L;
	if (Tn.Serial != TurnSeen)
	{
		// a turn began: learn what it brings; the closed age's card no longer pops (it is the ticket's first face, and the
		// tree's page I keeps it), and the gate's medallion is the ticket's
		TurnSeen = Tn.Serial; TurnShownT = -1.0f; TurnGoods.Reset(); TurnRingAt.Reset();
		TArray<FName> Ids;
		AgeGoods(Tn.Age, Ids);
		for (const FName& Id : Ids) { const int32 G = Ch.GoodIndex(Id); if (G >= 0) { TurnGoods.Add(G); } }
		if (Tn.bOn)
		{
			bAgeCard = false; bAgeCardPending = false; Cheers.RemoveAll([](const FCheer& C) { return C.Kind == EWbCheer::Age; });
			// the gate's chord is the turn's first beat (the medallion lifting); the music does not duck under it while
			// the turn's own piece plays (WbAudio.cpp)
			if (!Tn.bSkipped) { UiSound(WbUiSnd::AgeClosed); }
		}
	}
	// each new source a teal ring on the ground as it appears, breathing for turn.ring_s (30 s); a skip takes them away
	if (Tn.bSkipped) { TurnRingAt.Reset(); }
	else if (Tn.bOn)
	{
		// step 4a (section 10): in the third age one pin only, over the focus well, from the guide's moment (9.0 s)
		for (const auto& KV : Tn.Sources)
		{
			// s4a-game-c: in the third age the guide's one pin (the well's station place, FWbChain::TurnOilLead) is the turn's
			// pin; a second one on the well itself drew over the research page (the blind tester: a pin on Elektriciteit)
			if (Tn.Age >= 2) { continue; }
			const float At = Tn.Age >= 2 ? Tn.B.GuideAt : KV.Value;
			if (Tn.T >= At && !TurnRingAt.Contains(KV.Key)) { TurnRingAt.Add(KV.Key, D.M.Now); }
		}
	}
	TurnRings();
	if (!Tn.bOn || !Game->InGame()) { TurnShownT = -1.0f; return; }
	const float T = Tn.T;
	auto Passed = [&](float At) { return !Tn.bSkipped && TurnShownT < At && T >= At; };
	// ---- the beats that start something elsewhere, each once as the clock passes it
	const FWbTurnBeats& Bt = Tn.B;
	if (Passed(Bt.WellsAt))
	{
		// the tray grows its new wells (WbStock.cpp shows them from now): each bumps as it comes
		for (int32 G : TurnGoods) { D.M.Kick(StockBumpKey(G), 320.0f); }
		UiSound(WbUiSnd::TrayOpen);
		UWbAudio::CueUi(TEXT("ui/well_new"));
	}
	if (Bt.WorksAt >= 0.0f && Passed(Bt.WorksAt))
	{
		// the Works button wakes: it lifts, rings spread, and what the age put in it pops over it
		WokeAt.Add(TEXT("tool_works"), D.M.Now);
		FUnlocked U; U.Button = TEXT("tool_works");
		for (const FWbWorksKind& K : Ch.WorksKinds()) { if (!K.bLocked && (K.Id == TEXT("brickworks"))) { U.Pictures.Add(K.Picture); } }
		if (U.Pictures.Num() == 0) { U.Pictures.Add(TEXT("works_brickworks")); }
		U.Life = 3.2f;
		Unlocked.Add(U);
		UWbAudio::CueUi(TEXT("ui/button_wake"));
	}
	if (Bt.DepotAt >= 0.0f && Passed(Bt.DepotAt))
	{
		// step 4a: the depot button lifts with the age's first engine in it, under its padlock (the Wagtail)
		WokeAt.Add(TEXT("tool_depot"), D.M.Now);
		FUnlocked U; U.Button = TEXT("tool_depot");
		U.Pictures.Add(FWbUiPictures::Get().Has(TEXT("pic_veh_wagtail")) ? FName(TEXT("pic_veh_wagtail")) : FName(TEXT("veh_wagtail")));
		U.bLocked = true; U.Life = 3.0f;
		Unlocked.Add(U);
		UWbAudio::CueUi(TEXT("ui/button_wake"));
	}
	if (Passed(Bt.ResearchAt)) { UWbAudio::CueUi(TEXT("ui/button_wake"), 0.7f); }     // the research button's numeral turns (WbBar.cpp draws it)
	if (Passed(Bt.BridgeAt))
	{
		// the bridge button: the bridge the age brings (the brick viaduct, step 4a the concrete one), under its padlock
		const FName Want = Tn.Age >= 2 ? FName(TEXT("pic_bridge_concrete")) : FName(TEXT("pic_viaduct"));
		FUnlocked U; U.Button = TEXT("tool_bridge"); U.Pictures.Add(FWbUiPictures::Get().Has(Want) ? Want : FName(TEXT("pic_bridge"))); U.bLocked = true; U.Life = 2.4f;
		Unlocked.Add(U);
		UWbAudio::CueUi(TEXT("ui/button_wake"), 0.7f);
	}
	if (Passed(Bt.GoalAt)) { UiSound(WbUiSnd::TrayOpen); }     // the goal card comes back as a page (WbTray.cpp)
	TurnShownT = T;
	if (Tn.bSkipped) { return; }
	// step 4a: a focus far from the town is reached by a cut behind a short fade (FWbTurn::bCut; the camera jumps at
	// its middle, WbChainTurn.cpp)
	if (Tn.bCut && Tn.bCam)
	{
		const float Fd = 1.0f - FMath::Clamp(FMath::Abs(T - (Bt.Leg2At + 0.15f)) / 0.15f, 0.0f, 1.0f);
		if (Fd > 0.0f) { D.Fill(FWbRect(0.0f, 0.0f, W, H), FWbCol::Hex(0x1A1C16, Fd)); }
	}

	// ---- the ticket
	const float Tw = 560.0f, Th = 54.0f + AgeGoodPx(Tn.Age) + 14.0f;     // round 2 (the second tester): room for the goods at 40 px; step 4a: 64 px
	const FVector2f Home(FMath::RoundToFloat(W * 0.5f), FMath::RoundToFloat(L.Margin + Th * 0.5f));
	const FWbNode* GateN = nullptr;
	if (Ch.Ages().IsValidIndex(Tn.Age - 1)) { const int32 Gi = Ch.Ages()[Tn.Age - 1].Gate; if (Ch.Nodes().IsValidIndex(Gi)) { GateN = &Ch.Nodes()[Gi]; } }
	if (T < 0.45f)
	{
		// the gate's medallion lifts from where the goal card stood to the top centre
		const float U = WbEase::InOut(FMath::Clamp(T / 0.45f, 0.0f, 1.0f));
		const FVector2f From = GoalPicRect.W > 0.0f ? FVector2f(GoalPicRect.X + GoalPicRect.W * 0.5f, GoalPicRect.Y + GoalPicRect.H * 0.5f) : FVector2f(L.Margin + 70.0f, H - L.BarBottom - 70.0f);
		const FVector2f To(Home.X - Tw * 0.5f + 16.0f + (Th - 26.0f) * 0.5f, Home.Y);
		const FVector2f Mid = (From + To) * 0.5f + FVector2f(0.0f, -80.0f);
		const FVector2f P = From * ((1.0f - U) * (1.0f - U)) + Mid * (2.0f * (1.0f - U) * U) + To * (U * U);
		const float Size = FMath::Lerp(96.0f, Th - 26.0f, U);
		const FWbRect M(P.X - Size * 0.5f, P.Y - Size * 0.5f, Size, Size);
		for (const FWbShadowLayer& Sl : L.ShadowLift) { D.Shadow(M, Sl, Size * 0.5f); }
		D.Fill(M, L.CardSolid, Size * 0.5f);
		D.Stroke(M, L.Rule.MulA(0.8f), Size * 0.5f, 2.0f, false);
		if (GateN) { D.Picture(GateN->Picture, M.Inset(Size * 0.16f)); }
		return;
	}
	// the ticket unfolds from the medallion (0.45 to 0.75), its stamps print (0.6 to 1.2), it turns (1.2 to 2.0)
	float Wn = Tw;
	if (T < 0.75f) { Wn = FMath::Lerp(Th, Tw, WbEase::Out((T - 0.45f) / 0.3f)); }
	int32 Face = 0;
	float Squash = 1.0f;
	if (T >= 1.2f)
	{
		const float U = FMath::Clamp((T - 1.2f) / 0.8f, 0.0f, 1.0f);
		Face = U < 0.5f ? 0 : 1;
		Squash = FMath::Max(0.02f, FMath::Abs(FMath::Cos(U * PI)));
	}
	const FWbRect Full(Home.X - Tw * 0.5f, Home.Y - Th * 0.5f, Tw, Th);
	// 9.0 to 10.0: it slides into the research button and is gone
	float Alpha = 1.0f, Shrink = 1.0f;
	FVector2f Off(0.0f, 0.0f);
	if (T >= Bt.TicketGoneAt)
	{
		const float U = WbEase::InOut(FMath::Clamp((T - Bt.TicketGoneAt) / 0.9f, 0.0f, 1.0f));
		const FWbRect* Rb = BarButtons.Find(TEXT("research_open"));
		const FVector2f To = Rb ? FVector2f(Rb->X + Rb->W * 0.5f, Rb->Y + Rb->H * 0.5f) : FVector2f(W * 0.5f, H - 40.0f);
		Off = (To - Home) * U;
		Shrink = FMath::Lerp(1.0f, 0.1f, U);
		Alpha = 1.0f - FMath::Clamp((U - 0.75f) / 0.25f, 0.0f, 1.0f);
		if (Alpha <= 0.0f) { return; }
	}
	D.PushXf(Off, Shrink, Home, Alpha);
	// the turn: the card narrows to its edge and opens again on its other face (the content is cut by its edges)
	const float Vw = Wn * Squash;
	const FWbRect Vis(Home.X - Vw * 0.5f, Full.Y, Vw, Th);
	FWbRect Draw = Full;
	if (T < 0.75f) { Draw = FWbRect(Home.X - Wn * 0.5f, Full.Y, Wn, Th); }
	if (Squash < 1.0f || T < 0.75f)
	{
		D.PushClip(FWbRect(Vis.X, Vis.Y - 24.0f, Vis.W, Vis.H + 48.0f));
	}
	TurnTicket(Draw, Face, FMath::Clamp((T - 0.6f) / 0.6f, 0.0f, 1.0f));
	if (Squash < 1.0f)
	{
		// the edge that turns catches the light
		const float Shade = 1.0f - Squash;
		D.Fill(FWbRect(Vis.X, Vis.Y, Vis.W, Vis.H), FWbCol::Hex(0x34372A, 0.25f * Shade));
	}
	if (Squash < 1.0f || T < 0.75f) { D.PopClip(); }
	D.PopXf();
}

void FWbHud::TurnRings()
{
	if (TurnRingAt.Num() == 0 || !Game->GetRig() || !Game->InGame() || Game->Chain().IsResearchOpen()) { return; }
	if (FWbTune::Get().F(TEXT("guide.leads"), 0.0f) < 0.5f) { return; }     // s3c: no pins on the map (the log names the new places)
	const float Life = FWbTune::Get().F(TEXT("turn.ring_s"), 30.0f);
	const FWbLook& L = D.L;
	for (auto It = TurnRingAt.CreateIterator(); It; ++It)
	{
		const float Age = float(D.M.Now - It.Value());
		const FWbSite* S = Game->Chain().Site(EWbSiteKind::Source, It.Key());
		if (Age > Life || !S) { It.RemoveCurrent(); continue; }
		// lying on the ground round its footprint (its four corners projected), breathing slowly; it widens in as it
		// comes and fades over its last five seconds
		const FIntRect& T = S->Tiles;
		FVector2f Lo(1e9f, 1e9f), Hi(-1e9f, -1e9f);
		int32 In = 0;
		for (const FIntPoint& Cn : { T.Min, FIntPoint(T.Max.X, T.Min.Y), T.Max, FIntPoint(T.Min.X, T.Max.Y) })
		{
			FVector2f Q;
			const FVector At = Wb::ToUE(Cn.X, Cn.Y, Game->GetLand() ? Game->GetLand()->SurfaceLevel(Cn.X, Cn.Y) : 0.0);
			if (Game->GetRig()->Project(At, Q)) { Q /= Scale; Lo = FVector2f(FMath::Min(Lo.X, Q.X), FMath::Min(Lo.Y, Q.Y)); Hi = FVector2f(FMath::Max(Hi.X, Q.X), FMath::Max(Hi.Y, Q.Y)); ++In; }
		}
		const float B = 0.5f + 0.5f * FMath::Sin(float(D.M.Now) * 2.0f * PI / 2.2f + float(It.Key() % 7));
		// step 3 round 2: a pit that landed off the screen: a small mark at the screen's edge, its picture and a chevron
		// pointing at it, for its ring's time
		const bool bOff = In < 4 || Hi.X < 0.0f || Lo.X > W || Hi.Y < 0.0f || Lo.Y > H;
		if (bOff)
		{
			FVector2f P;
			const FVector Mid = S->Anchor;
			const FVector2f C(W * 0.5f, H * 0.5f);
			FVector2f Dir(0.0f, 1.0f);
			if (Game->GetRig()->Project(Mid, P)) { Dir = P / Scale - C; }
			else { const FVector2f Q = Game->GetRig()->Project(Mid, P) ? P : FVector2f(0.0f, 0.0f); Dir = C - Q; }
			if (Dir.SizeSquared() < 1.0f) { continue; }
			const float Mx = W * 0.5f - 46.0f, My = H * 0.5f - 46.0f - L.BarBottom;
			const float Kd = FMath::Min(Mx / FMath::Max(1e-3f, FMath::Abs(Dir.X)), My / FMath::Max(1e-3f, FMath::Abs(Dir.Y)));
			const FVector2f E = C + Dir * Kd;
			const float Fade = FMath::Clamp((Life - Age) / 5.0f, 0.0f, 1.0f) * WbEase::Out(FMath::Clamp(Age / 0.4f, 0.0f, 1.0f));
			const FWbRect Mk(E.X - 22.0f, E.Y - 22.0f, 44.0f, 44.0f);
			// the nearest pit off the screen is where the guide's eye button flies (and a click on its mark)
			const float Dd = FVector::Dist2D(Mid, Game->GetRig()->Target().Focus);
			{ const double Tn0 = FPlatformTime::Seconds(); if (Tn0 - TurnPitGoAt > 0.05 || Dd < TurnPitGoDist) { TurnPitGo = Mid; TurnPitGoDist = Dd; TurnPitGoAt = Tn0; } }
			Hit(FName(*FString::Printf(TEXT("pit_go_%d_%d"), FMath::RoundToInt(Mid.X), FMath::RoundToInt(Mid.Y))), Mk);
			D.PushXf(FVector2f(0.0f, 0.0f), 1.0f, FVector2f(E.X, E.Y), Fade);
			for (const FWbShadowLayer& Sl : L.ShadowTight) { D.Shadow(Mk, Sl, 22.0f); }
			D.Fill(Mk, L.CardSolid, 22.0f);
			D.Stroke(Mk, L.Accent.WithA(0.6f + 0.35f * B), 22.0f, 2.0f, false);
			D.Picture(S->Picture, Mk.Inset(6.0f));
			// the chevron: two strokes pointing along Dir, just outside the mark
			const FVector2f Un = Dir.GetSafeNormal(), Pr(-Un.Y, Un.X);
			const FVector2f Tip = E + Un * 34.0f, Bk = E + Un * 26.0f;
			D.Lines({ Bk + Pr * 7.0f, Tip, Bk - Pr * 7.0f }, L.Accent, 3.0f);
			D.PopXf();
			continue;
		}
		const float Come = WbEase::Out(FMath::Clamp(Age / 0.6f, 0.0f, 1.0f));
		const float Fade = FMath::Clamp((Life - Age) / 5.0f, 0.0f, 1.0f) * Come;
		const float Grow = (16.0f + 6.0f * B) + 40.0f * (1.0f - Come);
		// 3b: no ring on the ground: the pin over the new pit (the guide's one sign)
		(void)Grow; (void)B;
		Pin(FVector2f((Lo.X + Hi.X) * 0.5f, Lo.Y - 6.0f), int32(It.Key() % 5), Fade);
	}
}
