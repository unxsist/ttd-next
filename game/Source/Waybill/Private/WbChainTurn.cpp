// Step 3 (game-age2): the step into an age as the game plays it (FWbTurn in WbChain.h; the plan
// the notes of step 3-second-age section 8; the core's side docs/rules/23-the-step-into-an-age.md).
//
// The core turns the age in one tick: the age number, the clay pits, the re-dressed houses, the tree. The game draws it
// over ten seconds, second by second as the plan's table has it. This file holds the clock and decides when each
// thing in the world comes (every re-dressed house its moment, a ring every 0.25 s from its town's centre; every new
// source its moment, nearest the view first) and plays the sounds that belong to no one place: the music and the
// towns' bells. The drawers read FWbTurn: AWbWorld (the houses, WbWorld.cpp), AWbChainDraw (the pits, WbChainDraw.cpp),
// AWbTrains (the engines' whistles), the interface (Ui/WbAgeTurn.cpp: the ticket, the tray, the bar, the goal card).
// Nothing here is game state: the world and the bar stay live, and Esc or a click on the world skips to the end.
#include "WbAudio.h"
#include "WbCamera.h"
#include "WbChain.h"
#include "WbCommon.h"
#include "WbCore.h"
#include "WbCover.h"
#include "WbLand.h"
#include "WbGame.h"
#include "WbTune.h"
#include "WbTools.h"

namespace
{
	float WbTurnEase(float X) { return X * X * (3.0f - 2.0f * X); }     // smooth in and out

	/** How many inner rings of a town re-dress (rule 24: a village one, a town two, a city three; a hamlet none), as
	 *  the core's house zones count them (0 the centre). Used only by the staging (the core decides in a real turn). */
	int32 RedressZones(EWbTownTier Tier)
	{
		return Tier == EWbTownTier::City ? 3 : Tier == EWbTownTier::Town ? 2 : Tier == EWbTownTier::Village ? 1 : 0;
	}

	/** Step 4a: the moments of a turn into an age (Age: FWbAge::Index, 1 the second). The second age keeps step 3's
	 * (turn.*); the third and later follow the notes of step 4a-third-age section 10 (turn3.*). */
	FWbTurnBeats TurnBeats(int32 Age)
	{
		const FWbTune& Tu = FWbTune::Get();
		FWbTurnBeats B;
		if (Age <= 1)
		{
			B.WaveAt = Tu.F(TEXT("turn.wave_at_s"), 2.0f); B.WaveEnd = Tu.F(TEXT("turn.wave_end_s"), 6.0f); B.WaveRing = Tu.F(TEXT("turn.wave_ring_s"), 0.25f);
			B.SourcesAt = Tu.F(TEXT("turn.sources_at_s"), 3.0f); B.SourcesEnd = Tu.F(TEXT("turn.sources_end_s"), 5.0f);
			B.WhistleAt = Tu.F(TEXT("turn.whistle_at_s"), 4.0f); B.WhistleEnd = Tu.F(TEXT("turn.whistle_end_s"), 6.5f);
			B.Leg2S = Tu.F(TEXT("turn.camera_leg2_s"), 2.5f);
			B.TownTiles = Tu.F(TEXT("turn.camera_tiles"), 16.0f);
			return B;
		}
		auto K = [&Tu](const TCHAR* Key, float Def) { return Tu.F(*FString::Printf(TEXT("turn3.%s"), Key), Def); };
		B.Leg1S = K(TEXT("camera_leg1_s"), 2.5f);
		B.WaveAt = K(TEXT("wave_at_s"), 2.5f); B.WaveEnd = K(TEXT("wave_end_s"), 5.5f); B.WaveRing = K(TEXT("wave_ring_s"), 0.25f);
		B.SignalsAt = K(TEXT("signals_at_s"), 3.0f); B.SignalsEnd = K(TEXT("signals_end_s"), 4.5f);
		B.Leg2At = K(TEXT("camera_leg2_at_s"), 5.0f); B.Leg2S = K(TEXT("camera_leg2_s"), 2.5f);
		B.SourcesAt = K(TEXT("sources_at_s"), 5.2f); B.SourcesEnd = K(TEXT("sources_end_s"), 7.5f);
		B.WhistleAt = K(TEXT("whistle_at_s"), 6.0f); B.WhistleEnd = K(TEXT("whistle_end_s"), 7.5f);
		B.WellsAt = K(TEXT("wells_at_s"), 6.0f);
		B.WorksAt = -1.0f;
		B.DepotAt = K(TEXT("depot_at_s"), 7.0f); B.ResearchAt = K(TEXT("research_at_s"), 7.5f); B.BridgeAt = K(TEXT("bridge_at_s"), 8.0f);
		B.GoalAt = K(TEXT("goal_at_s"), 8.0f); B.GuideAt = K(TEXT("guide_at_s"), 9.0f); B.TicketGoneAt = K(TEXT("ticket_gone_at_s"), 9.0f);
		B.TownTiles = K(TEXT("camera_town_tiles"), 16.0f); B.FocusTiles = K(TEXT("camera_focus_tiles"), 14.0f);
		return B;
	}
}

void FWbChain::TurnBegin(int32 NewAge, bool bReal)
{
	if (!Game) { return; }
	const wbg::Core& C = Game->Core();
	const FWbTune& Tu = FWbTune::Get();
	const uint64 Serial = TurnV.Serial + 1;
	TurnV = FWbTurn();
	FWbTurn& Tn = TurnV;
	Tn.bOn = true; Tn.Serial = Serial; Tn.Age = FMath::Clamp(NewAge, 1, 5); Tn.bReal = bReal; Tn.T = 0.0f;
	Tn.Length = Tu.F(TEXT("turn.length_s"), 10.0f);
	Tn.B = TurnBeats(Tn.Age);
	const FWbTurnBeats& Bt = Tn.B;
	const int32 NewNumber = Tn.Age + 1;     // the core's age number of the age it steps into (2, 3)
	Tn.bSignals = NewNumber >= 3;           // step 4a: every signal turns to a colour light (look only, rule 26)
	if (bReal && NewNumber >= 3) { const wbg::Core::TurnFocusInfo Fo = C.turn_focus(); Tn.FocusWorks = Fo.works; Tn.FocusSource = Fo.source; Tn.FocusTown = Fo.town; }
	if (AWbCameraRig* Rig = Game->GetRig()) { const FVector M = Wb::ToMap(Rig->Target().Focus); Tn.Focus = FVector2D(M.X, M.Y); }
	// ---- the wave: every re-dressed house rebuilds from its town's centre outwards, a ring every 0.25 s, 2.0 to 6.0 s
	const float Wave0 = Bt.WaveAt, Ring = Bt.WaveRing, WaveEnd = Bt.WaveEnd;
	const int32 MaxRing = FMath::Max(1, FMath::FloorToInt((WaveEnd - Wave0) / FMath::Max(0.05f, Ring)));
	int32 Ti = 0;
	for (const FWbTown& T : TownsV)
	{
		const int32 Zones = RedressZones(T.Tier);
		bool bAny = false;
		TArray<TPair<FIntPoint, int32>> Mine;
		int32 MinD = MAX_int32;
		for (int32 Y = T.Tiles.Min.Y; Y <= T.Tiles.Max.Y; ++Y)
		{
			for (int32 X = T.Tiles.Min.X; X <= T.Tiles.Max.X; ++X)
			{
				if (X < 0 || Y < 0 || X >= C.width() || Y >= C.height() || !C.tile(X, Y).house) { continue; }
				const wbg::House H = C.house(X, Y);
				if (H.site || H.town != T.Id) { continue; }
				const bool bKind = H.kind == wbg::HouseKind::Cottage || H.kind == wbg::HouseKind::Terrace || H.kind == wbg::HouseKind::Shop;
				// (the town hall of a town that re-dresses into the second age turns too: the stone one, the
				// decision). Step 4a: into the third age every first-age house of a village or larger turns (rule 26), the
				// brick ones of the second age stay; the staging takes the same houses
				bool bTurns;
				if (NewNumber <= 2) { bTurns = (bReal ? H.age >= 2 : (bKind && int32(H.zone) < Zones)) || (H.kind == wbg::HouseKind::TownHall && Zones > 0); }
				else { bTurns = bReal ? int32(H.age) == NewNumber && bKind : (bKind && H.age <= 1 && Zones > 0); }
				if (!bTurns) { continue; }
				const int32 D = FMath::Max(FMath::Abs(X - T.Centre.X), FMath::Abs(Y - T.Centre.Y));
				Mine.Add({ FIntPoint(X, Y), D });
				MinD = FMath::Min(MinD, D);
				bAny = true;
			}
		}
		// step 4a: into the third age the brick heart stays, so the wave starts at the brick edge (its first ring at
		// WaveAt) and runs outwards; into the second it starts at the centre as before
		for (const TPair<FIntPoint, int32>& Hm : Mine) { Tn.Houses.Add(Hm.Key, Wave0 + Ring * float(FMath::Min(NewNumber >= 3 ? Hm.Value - MinD : Hm.Value, MaxRing))); }
		if (bAny) { Tn.Towns.Add(T.Id, Wave0 + 0.35f * float(Ti++ % 6)); }     // (each town's peal heard on its own)
	}
	// ---- the new sources (the second age's clay pits, the third's oil wells) and the works the turn placed (the third
	// age's refineries and cement works): one after another between SourcesAt and SourcesEnd, nearest the focus first
	// (the focus: the view's middle, or in the third age the focus refinery the camera glides on to)
	{
		const float S0 = Bt.SourcesAt, S1 = Bt.SourcesEnd;
		FVector2D From = Tn.Focus;
		if (const FWbSite* Fw = Tn.FocusWorks ? Site(EWbSiteKind::Works, Tn.FocusWorks) : nullptr) { From = FVector2D((Fw->Tiles.Min.X + Fw->Tiles.Max.X) * 0.5, (Fw->Tiles.Min.Y + Fw->Tiles.Max.Y) * 0.5); }
		TArray<TPair<double, uint32>> New, NewWorks;
		for (const FWbSite& S : SitesV)
		{
			// a source of the new age; a works of the new age the turn placed on the map (works of the map, rule 25)
			const bool bSrc = S.Kind == EWbSiteKind::Source && (NewNumber <= 2 ? S.KindId == TEXT("clay_pit") : S.KindAge == NewNumber);
			const bool bWk = S.Kind == EWbSiteKind::Works && S.KindAge == NewNumber && (bReal ? S.PlacedAge == NewNumber : NewNumber >= 3);
			if (!bSrc && !bWk) { continue; }
			const FVector2D Mid((S.Tiles.Min.X + S.Tiles.Max.X) * 0.5, (S.Tiles.Min.Y + S.Tiles.Max.Y) * 0.5);
			(bSrc ? New : NewWorks).Add({ FVector2D::Distance(Mid, From), S.Id });
			// (the new ground: the cover there drawn again, so no tree of before stands in a pit or a refinery)
			if (bReal && Game->GetLand() && Game->GetLand()->GetCover()) { Game->GetLand()->GetCover()->RebuildArea(S.Tiles); }
		}
		auto Spread = [S0, S1](TArray<TPair<double, uint32>>& L, TMap<uint32, float>& Out, float Lag)
		{
			L.Sort([](const TPair<double, uint32>& A, const TPair<double, uint32>& B) { return A.Key < B.Key; });
			for (int32 I = 0; I < L.Num(); ++I) { Out.Add(L[I].Value, FMath::Min(S1, (L.Num() > 1 ? S0 + (S1 - S0) * float(I) / float(L.Num() - 1) : S0) + Lag)); }
		};
		Spread(New, Tn.Sources, 0.0f);
		Spread(NewWorks, Tn.Works, -0.2f);     // (a works a moment before the wells beside it)
	}
	UE_LOG(LogWb, Display, TEXT("LogWb: turn %llu into age %d (%s): %d houses in %d towns, %d new sources, %d new works, focus works %u source %u town %u"), Tn.Serial, Tn.Age + 1, bReal ? TEXT("the core's") : TEXT("staged"),
		Tn.Houses.Num(), Tn.Towns.Num(), Tn.Sources.Num(), Tn.Works.Num(), Tn.FocusWorks, Tn.FocusSource, Tn.FocusTown);
	// step 3 round 2 : with no tool in hand the camera glides to the nearest town that
	// re-dresses, a little closer than the view was, holds through the wave and glides back as the goal card returns
	if (Tu.F(TEXT("turn.camera"), 1.0f) > 0.5f && Game->Tools().GetTool() == EWbTool::None && Game->GetRig() && Tn.Towns.Num() > 0)
	{
		// the town the gate's wave is biggest in (the largest that re-dresses: the rings and the bells play there); step
		// 4a: the core's focus town (the served town nearest the focus refinery) when it names one
		const FWbTown* Best = Tn.FocusTown && Tn.Towns.Contains(Tn.FocusTown) ? Town(Tn.FocusTown) : nullptr;
		int32 Bh = -1;
		if (!Best) { for (const auto& KV : Tn.Towns) { if (const FWbTown* T = Town(KV.Key)) { if (T->Houses > Bh) { Bh = T->Houses; Best = T; } } } }
		if (Best)
		{
			AWbCameraRig* Rig = Game->GetRig();
			Tn.bCam = true;
			Tn.CamFocus0 = Rig->Target().Focus; Tn.CamDist0 = Rig->Target().Dist;
			Tn.CamFocus1 = Wb::ToUE(Best->Centre.X + 0.5, Best->Centre.Y + 0.5, 0.0); Tn.CamFocus1.Z = Tn.CamFocus0.Z;
			// about 16 tiles across for the wave (turn.camera_tiles), never further out than the view was
			const double Across0 = FMath::Max(1.0, Rig->TilesAcross());
			Tn.CamDist1 = FMath::Min(Tn.CamDist0, Tn.CamDist0 * Bt.TownTiles / Across0);
			Tn.CamAcross0 = Across0;
			Tn.CamWrote = Tn.CamFocus0; Tn.CamWroteDist = Tn.CamDist0;
		}
	}
	// step 4a (section 10): in the third age the camera goes to the event even when no town re-dresses in reach, and
	// its second leg ends on the core's focus (the first refinery and its well in one frame), known from the start
	if (NewNumber >= 3 && Tu.F(TEXT("turn.camera"), 1.0f) > 0.5f && Game->Tools().GetTool() == EWbTool::None && Game->GetRig())
	{
		AWbCameraRig* Rig = Game->GetRig();
		if (!Tn.bCam)
		{
			Tn.bCam = true;
			Tn.CamFocus0 = Rig->Target().Focus; Tn.CamDist0 = Rig->Target().Dist;
			Tn.CamFocus1 = Tn.CamFocus0; Tn.CamDist1 = Tn.CamDist0;
			Tn.CamAcross0 = FMath::Max(1.0, Rig->TilesAcross());
			Tn.CamWrote = Tn.CamFocus0; Tn.CamWroteDist = Tn.CamDist0;
		}
		const FWbSite* Fw = Tn.FocusWorks ? Site(EWbSiteKind::Works, Tn.FocusWorks) : nullptr;
		const FWbSite* Fs = Tn.FocusSource ? Site(EWbSiteKind::Source, Tn.FocusSource) : nullptr;
		if (!Fw && !Fs && Tn.Works.Num())
		{
			// (no focus named: the first works the turn placed, the one the wells come in nearest to)
			uint32 First = 0; float At = 1e9f;
			for (const auto& KV : Tn.Works) { if (KV.Value < At) { At = KV.Value; First = KV.Key; } }
			Fw = Site(EWbSiteKind::Works, First);
		}
		if (!Fs && Fw && Tn.Sources.Num())
		{
			const FVector2D Wm((Fw->Tiles.Min.X + Fw->Tiles.Max.X) * 0.5, (Fw->Tiles.Min.Y + Fw->Tiles.Max.Y) * 0.5);
			double Bd = 1e18;
			for (const auto& KV : Tn.Sources)
			{
				const FWbSite* S = Site(EWbSiteKind::Source, KV.Key);
				if (!S) { continue; }
				const double Dd = FVector2D::Distance(Wm, FVector2D((S->Tiles.Min.X + S->Tiles.Max.X) * 0.5, (S->Tiles.Min.Y + S->Tiles.Max.Y) * 0.5));
				if (Dd < Bd) { Bd = Dd; Fs = S; }
			}
		}
		if (Fw || Fs)
		{
			const FWbSite* A = Fw ? Fw : Fs;
			const FWbSite* Bs = Fs ? Fs : Fw;
			auto MidOf = [](const FWbSite* S) { return FVector2D((S->Tiles.Min.X + S->Tiles.Max.X) * 0.5, (S->Tiles.Min.Y + S->Tiles.Max.Y) * 0.5); };
			FVector2D M = (MidOf(A) + MidOf(Bs)) * 0.5;
			const double Span = FVector2D::Distance(MidOf(A), MidOf(Bs)) + 8.0;
			// (as close as keeps both in view: about 14 tiles, wider only as far as the two stand apart)
			double Across = FMath::Max(double(Bt.FocusTiles), FMath::Min(30.0, Span * 1.1));
			// s4a-game-c (the well at the screen's edge, the refinery at the other): a pair too far apart for one calm frame
			// ends on the well, where the first thing is built (the guide's pin), a little toward the refinery
			if (Fs && Fw && Span > double(Tu.F(TEXT("turn3.pair_tiles"), 22.0f)))
			{
				M = MidOf(Fs) + (MidOf(Fw) - MidOf(Fs)).GetSafeNormal() * 3.0;
				Across = FMath::Max(double(Bt.FocusTiles), 18.0);
			}
			Tn.bCam2 = true; Tn.bCam2Set = true;
			const FVector Ue = Wb::ToUE(M.X, M.Y, 0.0);
			Tn.CamFocus2 = FVector(Ue.X, Ue.Y, Tn.CamFocus0.Z);
			Tn.CamDist2 = Tn.CamDist0 * Across / Tn.CamAcross0;
			Tn.FocusWorks = Fw ? Fw->Id : 0; Tn.FocusSource = Fs ? Fs->Id : 0;
			// far from the town: a cut behind a short fade instead of a long glide (section 10)
			Tn.bCut = FVector::Dist2D(Tn.CamFocus1, Tn.CamFocus2) / Wb::TileUU > Tu.F(TEXT("turn3.camera_cut_tiles"), 60.0f);
		}
	}
	UE_LOG(LogWb, Display, TEXT("LogWb: turn: camera glide %d (town leg to %.0f,%.0f at %.0f), second leg %d%s"), Tn.bCam ? 1 : 0, Tn.CamFocus1.X, Tn.CamFocus1.Y, Tn.CamDist1, Tn.bCam2 ? 1 : 0, Tn.bCut ? TEXT(" (a cut)") : TEXT(""));
	UWbAudio::TurnMusic(true);     // (the piece by the turn's age: WbAudio reads Turn().Age, music/age_turn3 for the third)
}

void FWbChain::TurnSkip()
{
	FWbTurn& Tn = TurnV;
	if (!Tn.bOn || Tn.bSkipped) { return; }
	Tn.bSkipped = true;
	Tn.SkippedAt = FPlatformTime::Seconds();
	Tn.T = Tn.Length;
	// step 4a: the end state has the camera at the focus (the first refinery and its well), as the event would end
	// (the key or click that skips has already let the glide go, WbGame.cpp: the focus is landed on all the same)
	if (Tn.bCam2 && Tn.B.FocusTiles > 0.0f && Game && Game->GetRig())
	{
		FWbView& Tg = Game->GetRig()->Target(); Tg.Focus.X = Tn.CamFocus2.X; Tg.Focus.Y = Tn.CamFocus2.Y; Tg.Dist = Tn.CamDist2;
	}
	Tn.bCam = false;
	UWbAudio::TurnMusic(false);     // fades in half a second
	UE_LOG(LogWb, Display, TEXT("LogWb: turn %llu skipped"), Tn.Serial);
}

void FWbChain::TickTurn(float Dt)
{
	FWbTurn& Tn = TurnV;
	if (TurnPending > 0)
	{
		const int32 A = TurnPending; TurnPending = 0;
		const double B0 = FPlatformTime::Seconds();
		TurnBegin(A - 1, true);
		UE_LOG(LogWb, Display, TEXT("LogWb: turn: begun in %.1f ms"), (FPlatformTime::Seconds() - B0) * 1000.0);
	}
	if (!Tn.bOn) { return; }
	const float Was = Tn.T;
	// measuring: every slow frame of the turn, with its moment (turn.log_slow_ms; 0 off)
	if (const float SlowMs = FWbTune::Get().F(TEXT("turn.log_slow_ms"), 25.0f); SlowMs > 0.0f && Dt * 1000.0f > SlowMs) { UE_LOG(LogWb, Display, TEXT("LogWb: turn: slow frame %.1f ms at %.2f s"), Dt * 1000.0f, Tn.T); }
	Tn.T += FMath::Clamp(Dt, 0.0f, 0.5f);     // a long frame (a load) does not jump half the event (a film's step of 1/2 s still counts whole)
	// the towns' bells: one peal each, from the towns in view, as their wave begins
	if (!Tn.bSkipped && Game && Game->GetRig())
	{
		const double Across = Game->GetRig()->TilesAcross();
		for (const auto& KV : Tn.Towns)
		{
			if (!(Was < KV.Value && Tn.T >= KV.Value)) { continue; }
			const FWbTown* T = Town(KV.Key);
			if (!T || FVector2D::Distance(FVector2D(T->Centre.X, T->Centre.Y), Tn.Focus) > Across * 0.75) { continue; }
			UWbAudio::Cue(TEXT("age2/bells_town"), Wb::ToUE(T->Centre.X + 0.5, T->Centre.Y + 0.5, 1.0), 0.8f, KV.Key);
		}
	}
	// the camera's glide: out in 1.5 s, held through the wave, back from the goal card's return (7.0 s) in 1.5 s; the
	// player's own move (the target no longer where it was put) cancels it there
	if (Tn.bCam && Game && Game->GetRig())
	{
		FWbView& Tg = Game->GetRig()->Target();
		if (Tn.bSkipped || FVector::Dist2D(Tg.Focus, Tn.CamWrote) > 1.0 || FMath::Abs(Tg.Dist - Tn.CamWroteDist) > 1.0)
		{
			Tn.bCam = false;
			UE_LOG(LogWb, Display, TEXT("LogWb: turn: the camera's glide let go at %.2f s (%s; moved %.0f, dist %.0f -> %.0f)"), Tn.T, Tn.bSkipped ? TEXT("skipped") : TEXT("the view was moved"),
				FVector::Dist2D(Tg.Focus, Tn.CamWrote), Tn.CamWroteDist, Tg.Dist);
		}
		else
		{
			// at the goal card's return: on to the guide's first thing to build, the ghost and its source both in view,
			// and the camera stays there (none: back to where it was)
			if (!Tn.bCam2Set && Tn.T >= Tn.B.Leg2At - 0.1f)
			{
				Tn.bCam2Set = true;
				const FWbGuide& Gd = GuideV;
				// 3b (rule 25): on a map with works on it there is no ghost: the glide ends on the nearest works the turn
				// placed (the brickworks by a clay pit), with that pit in view
				FVector NewWorks = FVector::ZeroVector; bool bNewWorks = false;
				if (Game->Core().works_map())
				{
					double Bd = 1e30;
					for (const uint32 Wid : Game->Core().map_works(2))
					{
						for (const FWbSite& S : SitesV)
						{
							if (S.Kind != EWbSiteKind::Works || S.Id != Wid) { continue; }
							const double Dd = FVector::Dist2D(S.Anchor, Tn.CamFocus1);
							if (Dd < Bd) { Bd = Dd; NewWorks = S.Anchor; bNewWorks = true; }
						}
					}
				}
				if (bNewWorks)
				{
					Tn.bCam2 = true;
					Tn.CamFocus2 = FVector(NewWorks.X, NewWorks.Y, Tn.CamFocus0.Z);
					Tn.CamDist2 = FMath::Min(Tn.CamDist0, Tn.CamDist0 * 24.0 / FMath::Max(1.0, Tn.CamAcross0));
				}
				else if ((Gd.bGhost || Gd.CmdKind != 0) && Gd.bGoTo)
				{
					FVector C2 = Gd.GoTo;
					double Span = 10.0;     // tiles between what must be in view
					for (const FWbGuideRing& Rg : Gd.Rings)
					{
						if (Rg.Kind != FName(TEXT("source")) && Rg.Kind != FName(TEXT("works"))) { continue; }
						Span = FMath::Max(Span, FVector::Dist2D(Rg.World, Gd.GoTo) / Wb::TileUU + 8.0);
						C2 = (Gd.GoTo + Rg.World) * 0.5;
						break;
					}
					Tn.bCam2 = true;
					Tn.CamFocus2 = FVector(C2.X, C2.Y, Tn.CamFocus0.Z);
					Tn.CamDist2 = FMath::Min(Tn.CamDist0, Tn.CamDist0 * FMath::Clamp(Span * 1.6, 18.0, 40.0) / FMath::Max(1.0, Tn.CamAcross0));
				}
			}
			// (round 4: the second leg, town to the guide's ghost, is a long way: 2.5 s, turn.camera_leg2_s, so it does not
			// read as a quick pan; the way back when there is no ghost keeps its 1.5 s)
			const float Leg2 = Tn.bCam2 ? Tn.B.Leg2S : 1.5f;
			const float Out = WbTurnEase(FMath::Clamp(Tn.T / FMath::Max(0.1f, Tn.B.Leg1S), 0.0f, 1.0f));
			float Back = WbTurnEase(FMath::Clamp((Tn.T - Tn.B.Leg2At) / Leg2, 0.0f, 1.0f));
			if (Tn.bCut) { Back = Tn.T >= Tn.B.Leg2At + 0.15f ? 1.0f : 0.0f; }     // the cut, in the middle of the fade (WbAgeTurn.cpp)
			FVector F; double Dd;
			if (Tn.bCam2)
			{
				F = FMath::Lerp(FMath::Lerp(Tn.CamFocus0, Tn.CamFocus1, double(Out)), Tn.CamFocus2, double(Back));
				Dd = FMath::Lerp(FMath::Lerp(Tn.CamDist0, Tn.CamDist1, double(Out)), Tn.CamDist2, double(Back));
			}
			else
			{
				const float K = Out * (1.0f - Back);
				F = FMath::Lerp(Tn.CamFocus0, Tn.CamFocus1, double(K));
				Dd = FMath::Lerp(Tn.CamDist0, Tn.CamDist1, double(K));
			}
			// s4a-game-c (the blind tester: "three unrelated views in 1.5 s"): a long leg is a glide that rises: at its
			// middle the view is about as wide as the way is long, so the land passes at most a view's width a second
			// and reads as one journey, never as cuts (turn.camera_hop_k; 0 none)
			{
				const double HopK = double(FWbTune::Get().F(TEXT("turn.camera_hop_k"), 0.9f));
				const double TilesPerDist = Tn.CamAcross0 / FMath::Max(1.0, Tn.CamDist0);
				auto Hop = [&](const FVector& A, const FVector& Bv, float U)
				{
					const double Lt = FVector::Dist2D(A, Bv) / Wb::TileUU;
					const double Want = (Lt * HopK + 8.0) / FMath::Max(1e-6, TilesPerDist);
					return FMath::Max(0.0, Want - Dd) * FMath::Sin(PI * double(FMath::Clamp(U, 0.0f, 1.0f)));
				};
				if (HopK > 0.0 && Tn.T < Tn.B.Leg1S) { Dd += Hop(Tn.CamFocus0, Tn.CamFocus1, Tn.T / FMath::Max(0.1f, Tn.B.Leg1S)); }
				else if (HopK > 0.0 && Tn.bCam2 && !Tn.bCut && Tn.T > Tn.B.Leg2At && Tn.T < Tn.B.Leg2At + Leg2) { Dd += Hop(Tn.CamFocus1, Tn.CamFocus2, (Tn.T - Tn.B.Leg2At) / Leg2); }
			}
			Tg.Focus.X = F.X; Tg.Focus.Y = F.Y;
			Tg.Dist = Dd;
			Tn.CamWrote = Tg.Focus; Tn.CamWroteDist = Tg.Dist;
			if (Tn.T >= Tn.B.Leg2At + Leg2) { Tn.bCam = false; }
		}
	}
	if (Tn.T >= Tn.Length)
	{
		Tn.bOn = false;
		TurnEndedAt = FPlatformTime::Seconds();     // step 4a: the new age's first lead outranks old troubles a while
		TurnEndExec = Game ? Game->ExecSerial : 0;     // (... until the player's next command)
		UWbAudio::TurnMusic(false);
		UE_LOG(LogWb, Display, TEXT("LogWb: turn %llu done%s"), Tn.Serial, Tn.bSkipped ? TEXT(" (skipped)") : TEXT(""));
	}
}
