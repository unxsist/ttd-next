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
	if (AWbCameraRig* Rig = Game->GetRig()) { const FVector M = Wb::ToMap(Rig->Target().Focus); Tn.Focus = FVector2D(M.X, M.Y); }
	// ---- the wave: every re-dressed house rebuilds from its town's centre outwards, a ring every 0.25 s, 2.0 to 6.0 s
	const float Wave0 = Tu.F(TEXT("turn.wave_at_s"), 2.0f), Ring = Tu.F(TEXT("turn.wave_ring_s"), 0.25f), WaveEnd = Tu.F(TEXT("turn.wave_end_s"), 6.0f);
	const int32 MaxRing = FMath::Max(1, FMath::FloorToInt((WaveEnd - Wave0) / FMath::Max(0.05f, Ring)));
	int32 Ti = 0;
	for (const FWbTown& T : TownsV)
	{
		const int32 Zones = RedressZones(T.Tier);
		bool bAny = false;
		for (int32 Y = T.Tiles.Min.Y; Y <= T.Tiles.Max.Y; ++Y)
		{
			for (int32 X = T.Tiles.Min.X; X <= T.Tiles.Max.X; ++X)
			{
				if (X < 0 || Y < 0 || X >= C.width() || Y >= C.height() || !C.tile(X, Y).house) { continue; }
				const wbg::House H = C.house(X, Y);
				if (H.site || H.town != T.Id) { continue; }
				const bool bKind = H.kind == wbg::HouseKind::Cottage || H.kind == wbg::HouseKind::Terrace || H.kind == wbg::HouseKind::Shop;
				// (the town hall of a town that re-dresses turns too: the stone one, the decision)
				const bool bTurns = (bReal ? H.age >= 2 : (bKind && int32(H.zone) < Zones)) || (H.kind == wbg::HouseKind::TownHall && Zones > 0);
				if (!bTurns) { continue; }
				const int32 D = FMath::Max(FMath::Abs(X - T.Centre.X), FMath::Abs(Y - T.Centre.Y));
				Tn.Houses.Add(FIntPoint(X, Y), Wave0 + Ring * float(FMath::Min(D, MaxRing)));
				bAny = true;
			}
		}
		if (bAny) { Tn.Towns.Add(T.Id, Wave0 + 0.35f * float(Ti++ % 6)); }     // (each town's peal heard on its own)
	}
	// ---- the new sources (the clay pits): 3.0 to 5.0 s, nearest the view first
	{
		const float S0 = Tu.F(TEXT("turn.sources_at_s"), 3.0f), S1 = Tu.F(TEXT("turn.sources_end_s"), 5.0f);
		TArray<TPair<double, uint32>> New;
		for (const FWbSite& S : SitesV)
		{
			if (S.Kind != EWbSiteKind::Source || S.KindId != TEXT("clay_pit")) { continue; }
			const FVector2D Mid((S.Tiles.Min.X + S.Tiles.Max.X) * 0.5, (S.Tiles.Min.Y + S.Tiles.Max.Y) * 0.5);
			New.Add({ FVector2D::Distance(Mid, Tn.Focus), S.Id });
		}
		New.Sort([](const TPair<double, uint32>& A, const TPair<double, uint32>& B) { return A.Key < B.Key; });
		// (the new pits' ground: the cover there drawn again, so no tree of before stands in a pit)
		if (bReal && Game->GetLand() && Game->GetLand()->GetCover()) { for (const FWbSite& S : SitesV) { if (S.Kind == EWbSiteKind::Source && S.KindId == TEXT("clay_pit")) { Game->GetLand()->GetCover()->RebuildArea(S.Tiles); } } }
		for (int32 I = 0; I < New.Num(); ++I) { Tn.Sources.Add(New[I].Value, New.Num() > 1 ? S0 + (S1 - S0) * float(I) / float(New.Num() - 1) : S0); }
	}
	UE_LOG(LogWb, Display, TEXT("LogWb: turn %llu into age %d (%s): %d houses in %d towns, %d new sources"), Tn.Serial, Tn.Age + 1, bReal ? TEXT("the core's") : TEXT("staged"),
		Tn.Houses.Num(), Tn.Towns.Num(), Tn.Sources.Num());
	// step 3 round 2 : with no tool in hand the camera glides to the nearest town that
	// re-dresses, a little closer than the view was, holds through the wave and glides back as the goal card returns
	if (Tu.F(TEXT("turn.camera"), 1.0f) > 0.5f && Game->Tools().GetTool() == EWbTool::None && Game->GetRig() && Tn.Towns.Num() > 0)
	{
		// the town the gate's wave is biggest in (the largest that re-dresses: the rings and the bells play there)
		const FWbTown* Best = nullptr; int32 Bh = -1;
		for (const auto& KV : Tn.Towns) { if (const FWbTown* T = Town(KV.Key)) { if (T->Houses > Bh) { Bh = T->Houses; Best = T; } } }
		if (Best)
		{
			AWbCameraRig* Rig = Game->GetRig();
			Tn.bCam = true;
			Tn.CamFocus0 = Rig->Target().Focus; Tn.CamDist0 = Rig->Target().Dist;
			Tn.CamFocus1 = Wb::ToUE(Best->Centre.X + 0.5, Best->Centre.Y + 0.5, 0.0); Tn.CamFocus1.Z = Tn.CamFocus0.Z;
			// about 16 tiles across for the wave (turn.camera_tiles), never further out than the view was
			const double Across0 = FMath::Max(1.0, Rig->TilesAcross());
			Tn.CamDist1 = FMath::Min(Tn.CamDist0, Tn.CamDist0 * Tu.F(TEXT("turn.camera_tiles"), 16.0f) / Across0);
			Tn.CamAcross0 = Across0;
			Tn.CamWrote = Tn.CamFocus0; Tn.CamWroteDist = Tn.CamDist0;
		}
	}
	UWbAudio::TurnMusic(true);
}

void FWbChain::TurnSkip()
{
	FWbTurn& Tn = TurnV;
	if (!Tn.bOn || Tn.bSkipped) { return; }
	Tn.bSkipped = true;
	Tn.SkippedAt = FPlatformTime::Seconds();
	Tn.T = Tn.Length;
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
		if (Tn.bSkipped || FVector::Dist2D(Tg.Focus, Tn.CamWrote) > 1.0 || FMath::Abs(Tg.Dist - Tn.CamWroteDist) > 1.0) { Tn.bCam = false; }
		else
		{
			// at the goal card's return: on to the guide's first thing to build, the ghost and its source both in view,
			// and the camera stays there (none: back to where it was)
			if (!Tn.bCam2Set && Tn.T >= 6.9f)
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
			const float Leg2 = Tn.bCam2 ? FWbTune::Get().F(TEXT("turn.camera_leg2_s"), 2.5f) : 1.5f;
			const float Out = WbTurnEase(FMath::Clamp(Tn.T / 1.5f, 0.0f, 1.0f)), Back = WbTurnEase(FMath::Clamp((Tn.T - 7.0f) / Leg2, 0.0f, 1.0f));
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
			Tg.Focus.X = F.X; Tg.Focus.Y = F.Y;
			Tg.Dist = Dd;
			Tn.CamWrote = Tg.Focus; Tn.CamWroteDist = Tg.Dist;
			if (Tn.T >= 7.0f + Leg2) { Tn.bCam = false; }
		}
	}
	if (Tn.T >= Tn.Length)
	{
		Tn.bOn = false;
		UWbAudio::TurnMusic(false);
		UE_LOG(LogWb, Display, TEXT("LogWb: turn %llu done%s"), Tn.Serial, Tn.bSkipped ? TEXT(" (skipped)") : TEXT(""));
	}
}
