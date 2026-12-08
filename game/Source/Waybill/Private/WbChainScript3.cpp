// Step 4a (game-age3): the third age's script words (the notes of step 4a-third-age section 15, "Script words"), for
// smoke_age3 and the films. FWbChain::ScriptRun and ScriptExpect ask these first; a word that is not one of them falls
// through to the older words. Kept in a file of its own so the first two ages' words (WbChainScript.cpp, the guide's)
// and these never touch.
#include "WbChain.h"
#include "WbCamera.h"
#include "WbCommon.h"
#include "WbCore.h"
#include "WbGame.h"
#include "WbLand.h"
#include "WbSignals.h"
#include "WbTools.h"
#include "WbTune.h"
#include "WbWorld.h"
#include "Ui/WbHud.h"

#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace
{
	bool Cmp3(int64 Have, const FString& Op, int64 Want)
	{
		if (Op == TEXT(">=")) { return Have >= Want; }
		if (Op == TEXT("<=")) { return Have <= Want; }
		if (Op == TEXT(">")) { return Have > Want; }
		if (Op == TEXT("<")) { return Have < Want; }
		return Have == Want;
	}

	/** A works kind in a script line: oil_well, refinery, cement_works (any core key; "well" and "cement" for short). */
	FName KindWord(const FString& S)
	{
		if (S == TEXT("well") || S == TEXT("oilwell")) { return TEXT("oil_well"); }
		if (S == TEXT("cement") || S == TEXT("cementworks")) { return TEXT("cement_works"); }
		return FName(*S);
	}
}

bool FWbChain::PlanBetween(const FWbSite& Si, const FWbSite& Sj, const FString& Pre, FString& OutWhy)
{
	// As PlanPair (WbChainScript.cpp) between any two places: station A (W-E, four tiles) on a row beside I, track along
	// that row towards J, a corner, track along J's column into station B (S-N, four tiles) within reach of J, a depot
	// beside the row's track; A never reaches J nor B I. Every part asked of the core. Names <Pre>a0, a1, line0, line1,
	// corner, v0, v1, b0, b1, depot, mid.
	const wbg::Core& C = Game->Core();
	const int32 Reach = wbg::Core::reach();
	auto Ok = [&C](const wbg::Cmd& X) { return C.test(X).ok; };
	auto Gap = [](const FIntRect& A, const FIntRect& B)
	{
		const int32 Dx = FMath::Max3(0, B.Min.X - (A.Max.X - 1), A.Min.X - (B.Max.X - 1));
		const int32 Dy = FMath::Max3(0, B.Min.Y - (A.Max.Y - 1), A.Min.Y - (B.Max.Y - 1));
		return FMath::Max(Dx, Dy);
	};
	const FIntRect Fi = Si.Tiles, Fj = Sj.Tiles;
	int32 Rj[12] = { 0 };     // (s4a-game-c: why each layout was refused, said in OutWhy)
	auto Hits = [this](const FIntRect& R) { for (const FWbSite& W : SitesV) { if (W.Kind != EWbSiteKind::Station && W.Tiles.Intersect(R)) { return true; } } return false; };
	// (a new station never within two tiles of an old one: it would join it, and the old one may not reach the works)
	auto NearStation = [&C](const FIntRect& R)
	{
		for (int32 Y = R.Min.Y - 2; Y < R.Max.Y + 2; ++Y) { for (int32 X = R.Min.X - 2; X < R.Max.X + 2; ++X) { if (X >= 0 && Y >= 0 && X < C.width() && Y < C.height() && C.tile(X, Y).station) { return true; } } }
		return false;
	};
	const int32 ReachB = Reach;     // (the core's works_in_reach below decides)
	// the core's own reach decides (a footprint's distance alone let a station by a clay pit pass for the refinery's)
	auto Reaches = [&C](int32 X0, int32 Y0, int32 X1, int32 Y1, uint32 Id) { for (const uint32 W : C.works_in_reach(X0, Y0, X1, Y1)) { if (W == Id) { return true; } } return false; };
	const uint32 IdI = Si.Id, IdJ = Sj.Id;
	// first: a straight line, both stations on one row (or one column), no corner at all
	for (int32 Axis = 0; Axis < 2; ++Axis)
	{
		// (Axis 0: along x on a row; 1: along y on a column; U the long coordinate, W the row/column)
		auto U0 = [&](const FIntRect& R) { return Axis == 0 ? R.Min.X : R.Min.Y; };
		auto U1 = [&](const FIntRect& R) { return Axis == 0 ? R.Max.X : R.Max.Y; };
		auto W0 = [&](const FIntRect& R) { return Axis == 0 ? R.Min.Y : R.Min.X; };
		auto W1 = [&](const FIntRect& R) { return Axis == 0 ? R.Max.Y : R.Max.X; };
		const int32 D = (U0(Fj) + U1(Fj)) > (U0(Fi) + U1(Fi)) ? 1 : -1;
		for (int32 Wr = FMath::Max(W0(Fi), W0(Fj)) - Reach; Wr <= FMath::Min(W1(Fi), W1(Fj)) + Reach - 1; ++Wr)
		{
			for (int32 Ka = -2; Ka <= 2; ++Ka)
			{
				for (int32 Kb = -2; Kb <= 2; ++Kb)
				{
					// A's four tiles start beside I on J's side; B's four end beside J on I's side
					const int32 A0 = D > 0 ? U1(Fi) - 4 + Ka : U0(Fi) + Ka;
					const int32 B0 = D > 0 ? U0(Fj) + Kb : U1(Fj) - 4 + Kb;
					const int32 A1 = A0 + 3, B1 = B0 + 3;
					const int32 T0 = D > 0 ? A1 + 1 : B1 + 1, T1 = D > 0 ? B0 - 1 : A0 - 1;
					if (T1 - T0 < 3) { ++Rj[0]; continue; }
					auto Rect = [&](int32 Lo, int32 Hi) { return Axis == 0 ? FIntRect(Lo, Wr, Hi + 1, Wr + 1) : FIntRect(Wr, Lo, Wr + 1, Hi + 1); };
					const FIntRect Ra = Rect(A0, A1), Rb = Rect(B0, B1), Rt = Rect(T0, T1);
					if (Gap(Ra, Fi) > Reach || Gap(Rb, Fj) > ReachB || Gap(Ra, Fj) <= Reach || Gap(Rb, Fi) <= Reach) { ++Rj[1]; continue; }
					if (Hits(Ra) || Hits(Rb) || Hits(Rt)) { ++Rj[2]; continue; }
					if ((PlanJoin3 < 1 && NearStation(Ra)) || (PlanJoin3 < 2 && NearStation(Rb))) { ++Rj[3]; continue; }
					if (!Reaches(Ra.Min.X, Ra.Min.Y, Ra.Max.X - 1, Ra.Max.Y - 1, IdI) || !Reaches(Rb.Min.X, Rb.Min.Y, Rb.Max.X - 1, Rb.Max.Y - 1, IdJ)
						|| Reaches(Ra.Min.X, Ra.Min.Y, Ra.Max.X - 1, Ra.Max.Y - 1, IdJ) || Reaches(Rb.Min.X, Rb.Min.Y, Rb.Max.X - 1, Rb.Max.Y - 1, IdI)) { ++Rj[4]; continue; }
					bool bWet = false;
					// (nor across another line: joined to the company's busy network without signals the new train would wait
					// in its depot for ever for the one block to clear)
					for (int32 U = A0 - 1; U <= B1 + 1 && D > 0 && !bWet; ++U) { const wbg::Tile Tt = Axis == 0 ? C.tile(U, Wr) : C.tile(Wr, U); bWet = Tt.water || Tt.river || Tt.pieces != 0 || Tt.station != 0; }
					for (int32 U = B0 - 1; U <= A1 + 1 && D < 0 && !bWet; ++U) { const wbg::Tile Tt = Axis == 0 ? C.tile(U, Wr) : C.tile(Wr, U); bWet = Tt.water || Tt.river || Tt.pieces != 0 || Tt.station != 0; }
					if (bWet) { ++Rj[5]; continue; }
					wbg::Cmd Sa; Sa.kind = wbg::CmdKind::BuildStation; Sa.dir = uint8(Axis);
					wbg::Cmd Sb = Sa, Tr; Tr.kind = wbg::CmdKind::BuildTrack; Tr.piece = Axis == 0 ? wbg::PieceWE : wbg::PieceSN;
					if (Axis == 0) { Sa.x = A0; Sa.x1 = A1; Sa.y = Sa.y1 = Wr; Sb.x = B0; Sb.x1 = B1; Sb.y = Sb.y1 = Wr; Tr.x = T0; Tr.x1 = T1; Tr.y = Tr.y1 = Wr; }
					else { Sa.y = A0; Sa.y1 = A1; Sa.x = Sa.x1 = Wr; Sb.y = B0; Sb.y1 = B1; Sb.x = Sb.x1 = Wr; Tr.y = T0; Tr.y1 = T1; Tr.x = Tr.x1 = Wr; }
					if (!Ok(Sa) || !Ok(Sb) || !Ok(Tr)) { ++Rj[6]; continue; }
					FIntPoint Dp(-1, -1); int32 De = 3;
					for (int32 Side : { -1, 1 })
					{
						for (int32 U = T0 + 1; U <= T1 - 1 && Dp.X < 0; ++U)
						{
							wbg::Cmd Dc; Dc.kind = wbg::CmdKind::BuildDepot;
							if (Axis == 0) { Dc.x = U; Dc.y = Wr + Side; Dc.dir = uint8(Side < 0 ? 3 : 2); } else { Dc.x = Wr + Side; Dc.y = U; Dc.dir = uint8(Side < 0 ? 1 : 0); }
							if (Hits(FIntRect(Dc.x, Dc.y, Dc.x + 1, Dc.y + 1))) { continue; }
							if (Ok(Dc)) { Dp = FIntPoint(Dc.x, Dc.y); De = Dc.dir; }
						}
						if (Dp.X >= 0) { break; }
					}
					if (Dp.X < 0) { ++Rj[7]; continue; }
					auto Put = [&](const TCHAR* N, const FVector2D& P) { Plan.Add(FString(Pre) + N, P); };
					auto At = [&](int32 U) { return Axis == 0 ? FVector2D(U + 0.5, Wr + 0.5) : FVector2D(Wr + 0.5, U + 0.5); };
					Put(TEXT("a0"), At(A0)); Put(TEXT("a1"), At(A1)); Put(TEXT("b0"), At(B0)); Put(TEXT("b1"), At(B1));
					Put(TEXT("line0"), At(T0)); Put(TEXT("line1"), At(T1)); Put(TEXT("mid"), At((T0 + T1) / 2));
					const FVector2D Dd = De == 3 ? FVector2D(0.0, 0.3) : De == 2 ? FVector2D(0.0, -0.3) : De == 1 ? FVector2D(0.3, 0.0) : FVector2D(-0.3, 0.0);
					Put(TEXT("depot"), FVector2D(Dp.X + 0.5, Dp.Y + 0.5) + Dd);
					Put(TEXT("works"), FVector2D((Fj.Min.X + Fj.Max.X) * 0.5, (Fj.Min.Y + Fj.Max.Y) * 0.5));
					PlanCmds3.Add(Pre, {});     // (no corner: chain lay3 does nothing)
					PlanAxis3.Add(Pre + TEXT("a"), Axis); PlanAxis3.Add(Pre + TEXT("b"), Axis);
					UE_LOG(LogWb, Display, TEXT("LogWb: chain plan %s (straight, axis %d): %u to %u; station A %d..%d, B %d..%d on %d; track %d..%d; depot %d,%d"),
						*Pre, Axis, Si.Id, Sj.Id, A0, A1, B0, B1, Wr, T0, T1, Dp.X, Dp.Y);
					return true;
				}
			}
		}
	}
	const int32 Dir = (Fj.Min.X + Fj.Max.X) > (Fi.Min.X + Fi.Max.X) ? 1 : -1;
	for (int32 Ya : { Fi.Min.Y - 1, Fi.Max.Y, Fi.Min.Y - 2, Fi.Max.Y + 1, Fi.Min.Y - 3, Fi.Max.Y + 2 })
	{
		const int32 V = (Fj.Min.Y + Fj.Max.Y) > 2 * Ya ? 1 : -1;
		for (int32 Xa : { Fi.Min.X - 1, Fi.Min.X - 2, Fi.Min.X, Fi.Min.X + 1, Fi.Min.X - 3 })
		{
			const int32 A0 = Xa, A1 = Xa + 3;
			for (int32 Xb : { Fj.Min.X - 1, Fj.Max.X, Fj.Min.X - 2, Fj.Max.X + 1, Fj.Min.X - 3, Fj.Max.X + 2 })
			{
				if (Dir > 0 ? Xb - A1 < 4 : A0 - Xb < 4) { continue; }
				if (FMath::Abs(Xb - Xa) > 50) { continue; }
				for (int32 K = 0; K < 10; ++K)
				{
					const int32 B0 = V > 0 ? Fj.Min.Y - 4 - Reach + K : Fj.Max.Y + Reach - K;
					const int32 B1 = B0 + 3;
					if (V > 0 ? B0 < Ya + 3 : B1 > Ya - 3) { continue; }
					if (Gap(FIntRect(Xb, B0, Xb + 1, B1 + 1), Fj) > ReachB) { continue; }
					if ((PlanJoin3 < 2 && NearStation(FIntRect(Xb, B0, Xb + 1, B1 + 1))) || (PlanJoin3 < 1 && NearStation(FIntRect(A0, Ya, A1 + 1, Ya + 1)))) { ++Rj[8]; continue; }
					if (!Reaches(A0, Ya, A1, Ya, IdI) || !Reaches(Xb, B0, Xb, B1, IdJ) || Reaches(A0, Ya, A1, Ya, IdJ) || Reaches(Xb, B0, Xb, B1, IdI)) { ++Rj[9]; continue; }
					if (FMath::Abs(B0 - Ya) > 36) { continue; }
					wbg::Cmd Sa; Sa.kind = wbg::CmdKind::BuildStation; Sa.x = A0; Sa.y = Ya; Sa.x1 = A1; Sa.y1 = Ya; Sa.dir = 0;
					wbg::Cmd Sb; Sb.kind = wbg::CmdKind::BuildStation; Sb.x = Xb; Sb.y = B0; Sb.x1 = Xb; Sb.y1 = B1; Sb.dir = 1;
					wbg::Cmd Tx; Tx.kind = wbg::CmdKind::BuildTrack; Tx.piece = wbg::PieceWE; Tx.y = Tx.y1 = Ya;
					if (Dir > 0) { Tx.x = A1 + 1; Tx.x1 = Xb - 1; } else { Tx.x = A0 - 1; Tx.x1 = Xb + 1; }
					wbg::Cmd Ty; Ty.kind = wbg::CmdKind::BuildTrack; Ty.piece = wbg::PieceSN; Ty.x = Ty.x1 = Xb;
					if (V > 0) { Ty.y = Ya + 1; Ty.y1 = B0 - 1; } else { Ty.y = B1 + 1; Ty.y1 = Ya - 1; }
					wbg::Cmd Tc; Tc.kind = wbg::CmdKind::BuildTrack; Tc.x = Tc.x1 = Xb; Tc.y = Tc.y1 = Ya;
					Tc.piece = Dir > 0 ? (V > 0 ? wbg::PieceNW : wbg::PieceSW) : (V > 0 ? wbg::PieceNE : wbg::PieceSE);
					// (no water or river under the runs: a drag of the real tool stops at the shore)
					bool bWet = false;
					for (int32 X = FMath::Min(Tx.x, Tx.x1); X <= FMath::Max(Tx.x, Tx.x1) && !bWet; ++X) { const wbg::Tile Tt = C.tile(X, Ya); bWet = Tt.water || Tt.river || Tt.pieces != 0; }
					for (int32 Y = FMath::Min(Ty.y, Ty.y1); Y <= FMath::Max(Ty.y, Ty.y1) && !bWet; ++Y) { const wbg::Tile Tt = C.tile(Xb, Y); bWet = Tt.water || Tt.river || Tt.pieces != 0; }
					// (and clear of every source's and works' footprint: the core's test of one piece let a corner inside one)
					bWet = bWet || Hits(FIntRect(FMath::Min(Tx.x, Tx.x1), Ya, FMath::Max(Tx.x, Tx.x1) + 1, Ya + 1)) || Hits(FIntRect(Xb, FMath::Min(Ty.y, Ty.y1), Xb + 1, FMath::Max(Ty.y, Ty.y1) + 1))
						|| Hits(FIntRect(Xb, Ya, Xb + 1, Ya + 1)) || Hits(FIntRect(A0, Ya, A1 + 1, Ya + 1)) || Hits(FIntRect(Xb, B0, Xb + 1, B1 + 1));
					if (bWet) { ++Rj[10]; continue; }
					if (!Ok(Sa) || !Ok(Sb) || !Ok(Tx) || !Ok(Ty) || !Ok(Tc)) { ++Rj[11]; continue; }
					if (Gap(FIntRect(A0, Ya, A1 + 1, Ya + 1), Fi) > Reach) { continue; }
					if (Gap(FIntRect(A0, Ya, A1 + 1, Ya + 1), Fj) <= Reach || Gap(FIntRect(Xb, B0, Xb + 1, B1 + 1), Fi) <= Reach) { continue; }
					FIntPoint Dp(-1, -1); int32 De = 3;
					for (int32 Side : { -1, 1 })
					{
						for (int32 X = FMath::Min(Tx.x, Tx.x1) + 1; X <= FMath::Max(Tx.x, Tx.x1) - 1 && Dp.X < 0; ++X)
						{
							wbg::Cmd D; D.kind = wbg::CmdKind::BuildDepot; D.x = X; D.y = Ya + Side; D.dir = uint8(Side < 0 ? 3 : 2);
							if (Fi.Contains(FIntPoint(X, Ya + Side)) || Fj.Contains(FIntPoint(X, Ya + Side))) { continue; }
							if (Ok(D)) { Dp = FIntPoint(X, Ya + Side); De = D.dir; }
						}
						if (Dp.X >= 0) { break; }
					}
					if (Dp.X < 0) { continue; }
					auto Put = [&](const TCHAR* N, const FVector2D& P) { Plan.Add(FString(Pre) + N, P); };
					auto G = [](const wbg::Cmd& X) { FWbGuideCmd O; O.Kind = int32(X.kind); O.X = X.x; O.Y = X.y; O.X1 = X.x1; O.Y1 = X.y1; O.Piece = int32(X.piece); return O; };
					PlanCmds3.Add(Pre, { G(Tc), G(Ty) });
					PlanAxis3.Add(Pre + TEXT("a"), 0); PlanAxis3.Add(Pre + TEXT("b"), 1);     // (A along the row, B along the column)     // (chain lay3 PRE: the corner and the short leg by command)
					Put(TEXT("a0"), FVector2D(A0 + 0.5, Ya + 0.5)); Put(TEXT("a1"), FVector2D(A1 + 0.5, Ya + 0.5));
					Put(TEXT("line0"), FVector2D(Tx.x + 0.5, Ya + 0.5)); Put(TEXT("line1"), FVector2D(Tx.x1 + 0.5, Ya + 0.5));
					Put(TEXT("corner"), FVector2D(Xb + (Dir > 0 ? 0.25 : 0.75), Ya + (V > 0 ? 0.75 : 0.25)));
					Put(TEXT("v0"), FVector2D(Xb + 0.5, Ty.y + 0.5)); Put(TEXT("v1"), FVector2D(Xb + 0.5, Ty.y1 + 0.5));
					Put(TEXT("b0"), FVector2D(Xb + 0.5, B0 + 0.5)); Put(TEXT("b1"), FVector2D(Xb + 0.5, B1 + 0.5));
					Put(TEXT("depot"), FVector2D(Dp.X + 0.5, Dp.Y + (De == 3 ? 0.8 : 0.2)));
					Put(TEXT("mid"), FVector2D((A0 + Xb) * 0.5, (Ya + B0) * 0.5));
					Put(TEXT("works"), FVector2D((Fj.Min.X + Fj.Max.X) * 0.5, (Fj.Min.Y + Fj.Max.Y) * 0.5));     // (expect plan <Pre>)
					UE_LOG(LogWb, Display, TEXT("LogWb: chain plan %s: %u to %u; station A %d..%d row %d; corner %d,%d; station B column %d rows %d..%d; depot %d,%d"),
						*Pre, Si.Id, Sj.Id, A0, A1, Ya, Xb, Ya, Xb, B0, B1, Dp.X, Dp.Y);
					return true;
				}
			}
		}
	}
	OutWhy = FString::Printf(TEXT("no room for a line from %u (%d,%d-%d,%d) to %u (%d,%d-%d,%d): straight short %d reach %d footprint %d nearstation %d corereach %d wet/crossing %d coretest %d depot %d; L nearstation %d corereach %d wet/crossing %d coretest %d"),
		Si.Id, Fi.Min.X, Fi.Min.Y, Fi.Max.X, Fi.Max.Y, Sj.Id, Fj.Min.X, Fj.Min.Y, Fj.Max.X, Fj.Max.Y, Rj[0], Rj[1], Rj[2], Rj[3], Rj[4], Rj[5], Rj[6], Rj[7], Rj[8], Rj[9], Rj[10], Rj[11]);
	UE_LOG(LogWb, Display, TEXT("LogWb: chain plan %s: %s"), *Pre, *OutWhy);
	return false;
}

bool FWbChain::ScriptRun3(const TArray<FString>& A, FString& OutError)
{
	const FString C = A.Num() > 0 ? A[0] : FString();
	const FString Arg = A.Num() > 1 ? A[1] : FString();
	if (C == TEXT("chain") && Arg == TEXT("plan") && A.Num() > 2 && (A[2] == TEXT("oil") || A[2] == TEXT("clay3") || A[2] == TEXT("coal3")))
	{
		// step 4a: `chain plan oil`: a line from the turn's focus well (else the well nearest a refinery) to its refinery
		// (names o<part>: plan:oa0, plan:odepot ...); `chain plan clay3` / `coal3`: from the clay pit with the most loaded
		// (any clay pit) / the nearest coal pit to the nearest cement works (names c<part>, k<part>)
		auto Mid = [](const FWbSite& X) { return FVector2D((X.Tiles.Min.X + X.Tiles.Max.X) * 0.5, (X.Tiles.Min.Y + X.Tiles.Max.Y) * 0.5); };
		const FWbSite* From = nullptr; const FWbSite* To = nullptr;
		if (A[2] == TEXT("oil"))
		{
			To = TurnV.FocusWorks ? Site(EWbSiteKind::Works, TurnV.FocusWorks) : nullptr;
			From = TurnV.FocusSource ? Site(EWbSiteKind::Source, TurnV.FocusSource) : nullptr;
			if (!To) { for (const FWbSite& X : SitesV) { if (X.KindId == TEXT("refinery")) { To = &X; break; } } }
			if (To && !From) { double Bd = 1e18; for (const FWbSite& X : SitesV) { if (X.KindId == TEXT("oil_well") && !X.bServed) { const double D = FVector2D::Distance(Mid(X), Mid(*To)); if (D < Bd) { Bd = D; From = &X; } } } }
		}
		else
		{
			const FName Src = A[2] == TEXT("clay3") ? FName(TEXT("clay_pit")) : FName(TEXT("pit"));
			double Bd = 1e18;
			for (const FWbSite& W : SitesV)
			{
				if (W.KindId != TEXT("cement_works")) { continue; }
				for (const FWbSite& X : SitesV) { if (X.Kind == EWbSiteKind::Source && X.KindId == Src && !X.bDormant) { const double D = FVector2D::Distance(Mid(X), Mid(W)); if (D < Bd && D > 6.0) { Bd = D; From = &X; To = &W; } } }
			}
		}
		if (!From || !To) { OutError = TEXT("chain plan: no such places"); return true; }
		FString Why;
		const FString Pre = A[2] == TEXT("oil") ? TEXT("o") : A[2] == TEXT("clay3") ? TEXT("c") : TEXT("k");
		if (PlanBetween(*From, *To, Pre, Why)) { return true; }
		// that one has no clear line: every other pair of a place of its kind and a works of the target's kind, nearest first
		TArray<TPair<const FWbSite*, const FWbSite*>> Pairs;
		for (const FWbSite& X : SitesV)
		{
			if (X.Kind != From->Kind || X.KindId != From->KindId || X.bDormant) { continue; }
			for (const FWbSite& W : SitesV) { if (W.Kind == To->Kind && W.KindId == To->KindId && FVector2D::Distance(Mid(X), Mid(W)) > 6.0) { Pairs.Add({ &X, &W }); } }
		}
		Pairs.Sort([&](const TPair<const FWbSite*, const FWbSite*>& P, const TPair<const FWbSite*, const FWbSite*>& Q) { return FVector2D::Distance(Mid(*P.Key), Mid(*P.Value)) < FVector2D::Distance(Mid(*Q.Key), Mid(*Q.Value)); });
		for (const auto& Pr : Pairs) { if ((Pr.Key != From || Pr.Value != To) && PlanBetween(*Pr.Key, *Pr.Value, Pre, Why)) { return true; } }
		// s4a-game-c (the re-made fixture: every clay pit by a cement works has its brick line's station): as a player
		// would, the source end joins the station there (its platform beside the old one), then both ends may
		if (A[2] != TEXT("oil"))
		{
			for (int32 J = 1; J <= 2; ++J)
			{
				PlanJoin3 = J;
				for (const auto& Pr : Pairs) { if (PlanBetween(*Pr.Key, *Pr.Value, Pre, Why)) { PlanJoin3 = 0; UE_LOG(LogWb, Display, TEXT("LogWb: chain plan %s: joins an old station (%d)"), *Pre, J); return true; } }
			}
			PlanJoin3 = 0;
		}
		OutError = Why;
		return true;
	}
	if (C == TEXT("chain") && Arg == TEXT("sideaxis3") && A.Num() > 2)
	{
		// `chain sideaxis3 well|refinery`: the Station tool turned (the player's Z) to the focus pair's station side's axis
		const bool bWell = A[2] == TEXT("well");
		const FWbSite* S = bWell ? (TurnV.FocusSource ? Site(EWbSiteKind::Source, TurnV.FocusSource) : nullptr) : (TurnV.FocusWorks ? Site(EWbSiteKind::Works, TurnV.FocusWorks) : nullptr);
		const FWbSite* O = bWell ? (TurnV.FocusWorks ? Site(EWbSiteKind::Works, TurnV.FocusWorks) : nullptr) : (TurnV.FocusSource ? Site(EWbSiteKind::Source, TurnV.FocusSource) : nullptr);
		if (!S) { OutError = TEXT("chain sideaxis3: no focus"); return true; }
		const FIntPoint Om = O ? FIntPoint((O->Tiles.Min.X + O->Tiles.Max.X) / 2, (O->Tiles.Min.Y + O->Tiles.Max.Y) / 2) : FIntPoint(0, 0);
		const wbg::Core::StationSideInfo Sd = Game->Core().station_side(S->Id, O != nullptr, Om.X, Om.Y);
		if (!Sd.ok) { OutError = TEXT("chain sideaxis3: no side"); return true; }
		if (Game->Tools().StationAxis != int32(Sd.axis)) { Game->Tools().Turn(); }
		return true;
	}
	if (C == TEXT("chain") && Arg == TEXT("axis3") && A.Num() > 2)
	{
		// `chain axis3 PREa|PREb`: with the Station tool in hand, turn its platforms (the player's Z) to the planned
		// station's axis
		const int32* Ax = PlanAxis3.Find(A[2]);
		if (!Ax) { OutError = TEXT("chain axis3: no such station in the plan"); return true; }
		if (Game->Tools().StationAxis != *Ax) { Game->Tools().Turn(); }
		return true;
	}
	if (C == TEXT("chain") && Arg == TEXT("opendepot3") && A.Num() > 2)
	{
		// `chain opendepot3 PRE`: the planned line's depot's panel (a click beside a works can land on the works)
		const FVector2D* P = Plan.Find(A[2] + TEXT("depot"));
		uint32 Best = 0; double Bd = 2.0;
		if (A[2] == TEXT("any") && !Game->Core().depots().empty()) { Best = Game->Core().depots().front().id; }     // (any depot: the first)
		if (P) { for (const wbg::DepotView& Dv : Game->Core().depots()) { const double D = FVector2D::Distance(FVector2D(Dv.x + 0.5, Dv.y + 0.5), *P); if (D < Bd) { Bd = D; Best = Dv.id; } } }
		if (!Best) { OutError = TEXT("chain opendepot3: no depot there"); return true; }
		Game->OpenPanel(EWbPanel::Depot, Best);
		return true;
	}
	if (C == TEXT("chain") && Arg == TEXT("lay3") && A.Num() > 2)
	{
		// `chain lay3 PRE`: the planned line's corner and its leg into station B, by the core's commands (a click on a
		// corner's quarter lands a tile off at a wide view; the stations and the long run stay real drags)
		const TArray<FWbGuideCmd>* Cs = PlanCmds3.Find(A[2]);
		if (!Cs) { OutError = TEXT("chain lay3: no such plan"); return true; }
		for (const FWbGuideCmd& G : *Cs)
		{
			wbg::Cmd X; X.kind = wbg::CmdKind(G.Kind); X.x = G.X; X.y = G.Y; X.x1 = G.X1; X.y1 = G.Y1; X.piece = uint8(G.Piece);
			const wbg::Result R = Game->Exec(X);
			if (!R.ok) { OutError = TEXT("chain lay3: refused"); }
		}
		return true;
	}
	if (C == TEXT("line3") && A.Num() > 4)
	{
		// `line3 PRE ENGINE WAGON N`: the train of a planned line straight through the core's commands (the smoke's second
		// and third lines, not the guide's first): a train in the depot at plan:<PRE>depot, ENGINE and N WAGONs (vehicle
		// kinds), orders: the station at plan:<PRE>a0, then plan:<PRE>b0; started. `train3 stop|start PRE` later
		const wbg::Core& Cc = Game->Core();
		auto Near = [&](const FString& Name, bool bDepot) -> uint32
		{
			const FVector2D* P = Plan.Find(Name);
			if (!P) { return 0; }
			uint32 Best = 0; double Bd = 4.0;
			if (bDepot) { for (const wbg::DepotView& Dv : Cc.depots()) { const double D = FVector2D::Distance(FVector2D(Dv.x + 0.5, Dv.y + 0.5), *P); if (D < Bd) { Bd = D; Best = Dv.id; } } }
			else { for (const FWbSite& S : SitesV) { if (S.Kind != EWbSiteKind::Station) { continue; } const FVector2D M((S.Tiles.Min.X + S.Tiles.Max.X) * 0.5, (S.Tiles.Min.Y + S.Tiles.Max.Y) * 0.5); const double D = FVector2D::Distance(M, *P); if (D < Bd + 2.0) { Bd = D - 2.0; Best = S.Id; } } }
			return Best;
		};
		const FString Pre = A[1];
		const uint32 Depot = Near(Pre + TEXT("depot"), true), Sa = Near(Pre + TEXT("a0"), false), Sb = Near(Pre + TEXT("b0"), false);
		if (!Depot || !Sa || !Sb) { OutError = FString::Printf(TEXT("line3: depot %u, stations %u and %u"), Depot, Sa, Sb); return true; }
		wbg::Cmd X; X.kind = wbg::CmdKind::BuyVehicle; X.id = Depot; X.target = uint32(FCString::Atoi(*A[2]));
		wbg::Result R = Game->Exec(X);
		const uint32 Tr = R.train;
		if (!R.ok || !Tr) { OutError = TEXT("line3: the engine was refused"); return true; }
		for (int32 k = 0; k < FCString::Atoi(*A[4]); ++k) { wbg::Cmd Wg; Wg.kind = wbg::CmdKind::BuyVehicle; Wg.id = Depot; Wg.target = uint32(FCString::Atoi(*A[3])); Game->Exec(Wg); }
		for (const uint32 St : { Sa, Sb }) { wbg::Cmd O; O.kind = wbg::CmdKind::AddOrder; O.id = Tr; O.flag = false; O.target = St; Game->Exec(O); }
		wbg::Cmd Go; Go.kind = wbg::CmdKind::StartStopTrain; Go.id = Tr; Go.flag = false; Game->Exec(Go);
		LineTrains3.Add(Pre, Tr);
		UE_LOG(LogWb, Display, TEXT("LogWb: script: line3 %s: train %u from depot %u, stations %u to %u"), *Pre, Tr, Depot, Sa, Sb);
		return true;
	}
	if (C == TEXT("orders3") && A.Num() > 1)
	{
		// `orders3 PRE`: the train last bought (its depot's) gets the planned line's two stations as its orders
		const wbg::Core& Cc = Game->Core();
		auto NearSt = [&](const FString& Name) -> uint32
		{
			const FVector2D* P = Plan.Find(Name);
			if (!P) { return 0; }
			uint32 Best = 0; double Bd = 1e9;
			for (const FWbSite& S : SitesV) { if (S.Kind != EWbSiteKind::Station) { continue; } for (int32 Y = S.Tiles.Min.Y; Y < S.Tiles.Max.Y; ++Y) { for (int32 X = S.Tiles.Min.X; X < S.Tiles.Max.X; ++X) { const double D = FVector2D::Distance(FVector2D(X + 0.5, Y + 0.5), *P); if (D < Bd) { Bd = D; Best = S.Id; } } } }
			return Bd < 1.5 ? Best : 0;
		};
		uint32 Tr = Game->Tools().LastExec.train;
		if (!Tr) { for (const wbg::TrainInfo& T : Cc.train_infos()) { Tr = FMath::Max(Tr, T.id); } }
		const uint32 Sa = NearSt(A[1] + TEXT("a0")), Sb = NearSt(A[1] + TEXT("b0"));
		if (!Tr || !Sa || !Sb) { OutError = FString::Printf(TEXT("orders3: train %u, stations %u and %u"), Tr, Sa, Sb); return true; }
		for (const wbg::Order& O : Cc.orders(Tr)) { (void)O; wbg::Cmd Rm; Rm.kind = wbg::CmdKind::RemoveOrder; Rm.id = Tr; Rm.index = 0; Game->Exec(Rm); }
		for (const uint32 St : { Sa, Sb }) { wbg::Cmd O; O.kind = wbg::CmdKind::AddOrder; O.id = Tr; O.flag = false; O.target = St; Game->Exec(O); }
		LineTrains3.Add(A.Num() > 2 ? A[2] : A[1], Tr);     // (orders3 PRE NAME: remembered under NAME)
		UE_LOG(LogWb, Display, TEXT("LogWb: script: orders3 %s: train %u to stations %u and %u"), *A[1], Tr, Sa, Sb);
		return true;
	}
	if (C == TEXT("train3") && A.Num() > 2)
	{
		// `train3 stop|start PRE`: the line's train (line3, or the first train calling at plan:<PRE>a0's station)
		uint32 Tr = LineTrains3.FindRef(A[2]);
		if (!Tr)
		{
			const FVector2D* P = Plan.Find(A[2] + TEXT("a0"));
			for (const wbg::TrainInfo& T : Game->Core().train_infos())
			{
				if (Tr || !P) { break; }
				for (const wbg::Order& O : Game->Core().orders(T.id))
				{
					const FWbSite* S = Site(EWbSiteKind::Station, O.target);
					if (S && FVector2D::Distance(FVector2D((S->Tiles.Min.X + S->Tiles.Max.X) * 0.5, (S->Tiles.Min.Y + S->Tiles.Max.Y) * 0.5), *P) < 4.0) { Tr = T.id; break; }
				}
			}
		}
		if (!Tr) { OutError = TEXT("train3: no such train"); return true; }
		if (Arg == TEXT("depot")) { wbg::Cmd Dp; Dp.kind = wbg::CmdKind::SendToDepot; Dp.id = Tr; Game->Exec(Dp); return true; }     // (train3 depot PRE)
		wbg::Cmd Go; Go.kind = wbg::CmdKind::StartStopTrain; Go.id = Tr; Go.flag = Arg == TEXT("stop"); Game->Exec(Go);
		return true;
	}
	if (C == TEXT("fixture") && (Arg == TEXT("age2gate") || Arg == TEXT("age3") || Arg == TEXT("jam")))
	{
		// `fixture age2gate`: the core's save of seed 1 in the second age a few hundred steel short of its gate (14)
		const std::vector<uint8> B = wbg::Core::test_fixture(TCHAR_TO_UTF8(*Arg));
		const FString Path = FPaths::ProjectSavedDir() / FString::Printf(TEXT("fixture_%s.wbsave"), *Arg);
		if (B.empty() || !FFileHelper::SaveArrayToFile(TArrayView<const uint8>(B.data(), int32(B.size())), *Path) || !Game->LoadGame(Path)) { OutError = TEXT("fixture: no such fixture, or it did not load (the core's third age not merged?)"); }
		return true;
	}
	if (C == TEXT("chain") && Arg == TEXT("cam") && A.Num() > 2 && A[2] == TEXT("focus") && Game->GetRig())
	{
		// `chain cam focus [tiles]`: the camera over the turn's focus, the first refinery and its well in one frame
		const FWbSite* W = TurnV.FocusWorks ? Site(EWbSiteKind::Works, TurnV.FocusWorks) : nullptr;
		const FWbSite* S = TurnV.FocusSource ? Site(EWbSiteKind::Source, TurnV.FocusSource) : nullptr;
		if (!W) { for (const FWbSite& X : SitesV) { if (X.KindId == TEXT("refinery")) { W = &X; break; } } }
		if (!W && !S) { OutError = TEXT("chain cam focus: no refinery"); return true; }
		auto Mid = [](const FWbSite* X) { return FVector2D((X->Tiles.Min.X + X->Tiles.Max.X) * 0.5, (X->Tiles.Min.Y + X->Tiles.Max.Y) * 0.5); };
		const FVector2D P = W && S ? (Mid(W) + Mid(S)) * 0.5 : Mid(W ? W : S);
		Game->GetRig()->Place(P, -40.0, A.Num() > 3 ? FCString::Atod(*A[3]) : 18.0);
		return true;
	}
	return false;
}

bool FWbChain::ScriptTile3(const FString& Tok, FVector2D& Out) const
{
	// focus:well | focus:refinery: the turn's focus well or refinery, its middle; focus:wellrow0/1 (refineryrow0/1): the
	// two ends of a four-tile row just south of its footprint, where a player would drag its station by eye;
	// focus:wellover0/1 (refineryover0/1): the same row moved one tile north, onto its own tiles (a drag a tile off)
	if (!Tok.StartsWith(TEXT("focus:"))) { return false; }
	const FString R = Tok.Mid(6);
	if (R.StartsWith(TEXT("pin")))
	{
		// focus:pin: the tile under the guide's pin foot; focus:pin0/pin1: the guide's station ghost's two ends
		if (GuideV.Rings.Num() == 0) { return false; }
		if (R == TEXT("pin0") || R == TEXT("pin1")) { Out = R == TEXT("pin1") ? FVector2D(GuideV.CmdX1 + 0.5, GuideV.CmdY1 + 0.5) : FVector2D(GuideV.CmdX + 0.5, GuideV.CmdY + 0.5); return GuideV.CmdKind != 0; }
		Out = FVector2D(FMath::FloorToDouble(GuideV.Rings[0].World.X / Wb::TileUU) + 0.5, FMath::FloorToDouble(-GuideV.Rings[0].World.Y / Wb::TileUU) + 0.5);
		return true;
	}
	const bool bWell = R.StartsWith(TEXT("well"));
	const FWbSite* S = bWell ? (TurnV.FocusSource ? Site(EWbSiteKind::Source, TurnV.FocusSource) : nullptr) : (TurnV.FocusWorks ? Site(EWbSiteKind::Works, TurnV.FocusWorks) : nullptr);
	if (!S) { for (const FWbSite& X : SitesV) { if (X.KindId == (bWell ? FName(TEXT("oil_well")) : FName(TEXT("refinery")))) { S = &X; break; } } }
	if (!S) { return false; }
	const FString Part = R.Mid(bWell ? 4 : 8);
	const int32 X0 = S->Tiles.Min.X, Y0 = S->Tiles.Min.Y;
	if (Part.StartsWith(TEXT("side")))
	{
		// focus:wellside0/1, refineryside0/1: the ends of the station side the core guarantees, facing the other one
		const FWbSite* O = bWell ? (TurnV.FocusWorks ? Site(EWbSiteKind::Works, TurnV.FocusWorks) : nullptr) : (TurnV.FocusSource ? Site(EWbSiteKind::Source, TurnV.FocusSource) : nullptr);
		const FIntPoint Om = O ? FIntPoint((O->Tiles.Min.X + O->Tiles.Max.X) / 2, (O->Tiles.Min.Y + O->Tiles.Max.Y) / 2) : FIntPoint(0, 0);
		const wbg::Core::StationSideInfo Sd = Game->Core().station_side(S->Id, O != nullptr, Om.X, Om.Y);
		if (!Sd.ok) { return false; }
		Out = Part.EndsWith(TEXT("1")) ? FVector2D(Sd.bx + 0.5, Sd.by + 0.5) : FVector2D(Sd.ax + 0.5, Sd.ay + 0.5);
		return true;
	}
	if (Part.IsEmpty()) { Out = FVector2D((S->Tiles.Min.X + S->Tiles.Max.X) * 0.5, (S->Tiles.Min.Y + S->Tiles.Max.Y) * 0.5); return true; }
	const int32 Y = Part.StartsWith(TEXT("over")) ? Y0 : Y0 - 1;
	Out = FVector2D((Part.EndsWith(TEXT("1")) ? X0 + 3 : X0) + 0.5, Y + 0.5);
	return true;
}

bool FWbChain::ScriptUntil3(const FString& What, uint32 A, int32 N, bool& bMet) const
{
	// step 4a: until dieselow 0 1 SEC (the diesel well warns) | until dieselout 0 1 SEC (it is empty, diesels crawl) |
	// until cementlacks 0 GOOD_INDEX SEC (a cement works names that good missing)
	if (What == TEXT("dieselow")) { const wbg::FuelInfo F = Game->Core().fuel_of(1); bMet = F.low || F.out; return true; }
	if (What == TEXT("dieselout")) { const wbg::FuelInfo F = Game->Core().fuel_of(1); bMet = F.out || F.crawling > 0; return true; }
	if (What == TEXT("cementlacks")) { bMet = false; for (const FWbSite& S : SitesV) { if (S.KindId == TEXT("cement_works") && S.Lacks.Contains(N)) { bMet = true; } } return true; }
	return false;
}

bool FWbChain::ScriptExpect3(const TArray<FString>& A, bool& bOk, FString& Found) const
{
	const FString W = A.Num() > 1 ? A[1] : FString();
	auto S = [&](int32 k) { return A.Num() > k ? A[k] : FString(); };
	auto I = [&](int32 k) { return A.Num() > k ? FCString::Atoi64(*A[k]) : 0; };
	const wbg::Core& Cc = Game->Core();
	if (W == TEXT("works") && (S(3) == TEXT("count") || S(3) == TEXT("asleep")))     // (the older `expect works N` falls through)
	{
		// expect works KIND count OP N | works KIND asleep 0|1 (every one of the kind asleep, or none)
		const FName Kind = KindWord(S(2));
		int32 N = 0, Asleep = 0;
		for (const FWbSite& X : SitesV) { if (X.Kind != EWbSiteKind::Station && X.KindId == Kind) { ++N; Asleep += X.bDormant ? 1 : 0; } }
		if (S(3) == TEXT("count")) { bOk = Cmp3(N, S(4), I(5)); Found = FString::FromInt(N); return true; }
		if (S(3) == TEXT("asleep")) { const bool bAll = N > 0 && Asleep == N, bNone = Asleep == 0; bOk = I(4) ? bAll : bNone; Found = FString::Printf(TEXT("%d of %d asleep"), Asleep, N); return true; }
	}
	if (W == TEXT("fuel") && (S(2) == TEXT("diesel") || S(2) == TEXT("coal")))
	{
		// expect fuel diesel|coal stock|burn|minutes_left|low|crawling|engines|burnt OP N (the core's view of that fuel)
		const wbg::FuelInfo F = Cc.fuel_of(S(2) == TEXT("diesel") ? 1 : 0);
		const FString K = S(3);
		const int64 V = K == TEXT("stock") ? F.coal : K == TEXT("burn") ? F.burn_per_minute : K == TEXT("minutes_left") ? F.minutes_left : K == TEXT("low") ? (F.low ? 1 : 0)
			: K == TEXT("out") ? (F.out ? 1 : 0) : K == TEXT("crawling") ? F.crawling : K == TEXT("engines") ? F.engines : K == TEXT("burnt") ? F.burnt_recent : -1;
		bOk = Cmp3(V, S(4), I(5)); Found = FString::Printf(TEXT("%lld"), (long long)V);
		return true;
	}
	if (W == TEXT("lasttrain") && (S(2) == TEXT("halves") || S(2) == TEXT("stall")))
	{
		// expect lasttrain halves 1: every twin unit's rear half right behind its front | lasttrain stall no_diesel|no_coal|none
		wbg::TrainInfo Last = Game->Tools().LastExec.train ? Cc.train(Game->Tools().LastExec.train) : wbg::TrainInfo();
		if (!Last.id) { for (const wbg::TrainInfo& T : Cc.train_infos()) { if (T.id > Last.id) { Last = T; } } }
		if (S(2) == TEXT("halves"))
		{
			int32 Twins = 0, Right = 0;
			for (int32 i = 0; i < int32(Last.vehicles.size()); ++i)
			{
				const wbg::VehicleKind K = Last.vehicles[i];
				if (K != wbg::VehicleKind::Swift && K != wbg::VehicleKind::Godwit) { continue; }
				++Twins;
				const wbg::VehicleKind Want = K == wbg::VehicleKind::Swift ? wbg::VehicleKind::SwiftRear : wbg::VehicleKind::GodwitRear;
				Right += i + 1 < int32(Last.vehicles.size()) && Last.vehicles[i + 1] == Want ? 1 : 0;
			}
			bOk = (Twins > 0 && Right == Twins) == (I(3) != 0); Found = FString::Printf(TEXT("%d of %d twin units whole (train %u)"), Right, Twins, Last.id);
			return true;
		}
		const wbg::TrainFuelInfo F = Cc.train_fuel(Last.id);
		const bool bDiesel = int32(F.good) == wbg::Core::fuel_good(1);
		const FString Is = !F.crawling ? TEXT("none") : bDiesel ? TEXT("no_diesel") : TEXT("no_coal");
		bOk = Is == S(3); Found = FString::Printf(TEXT("%s (train %u)"), *Is, Last.id);
		return true;
	}
	if (W == TEXT("signals") && S(2) == TEXT("light"))
	{
		// expect signals light 0|1: every signal drawn as a colour light (the third age)
		const bool bL = Game->GetSignals() && Game->GetSignals()->LightsNow();
		bOk = bL == (I(3) != 0); Found = bL ? TEXT("colour lights") : TEXT("semaphores");
		return true;
	}
	if (W == TEXT("houses") || W == TEXT("flats"))
	{
		// expect houses age3 OP N (houses of the third age's look) | expect flats OP N (blocks of flats drawn)
		int32 Age3 = 0, Flats = 0;
		for (const FWbTown& T : TownsV)
		{
			for (int32 Y = T.Tiles.Min.Y; Y <= T.Tiles.Max.Y; ++Y)
			{
				for (int32 X = T.Tiles.Min.X; X <= T.Tiles.Max.X; ++X)
				{
					if (X < 0 || Y < 0 || X >= Cc.width() || Y >= Cc.height() || !Cc.tile(X, Y).house) { continue; }
					const wbg::House H = Cc.house(X, Y);
					if (H.town != T.Id || H.site || H.age < 3) { continue; }
					++Age3;
					Flats += H.kind == wbg::HouseKind::Terrace && Game->GetScenery() && Game->GetScenery()->IsFlats(H) ? 1 : 0;
				}
			}
		}
		const int32 V = W == TEXT("flats") ? Flats : Age3;
		const int32 Op = W == TEXT("flats") ? 2 : 3;
		bOk = Cmp3(V, S(Op), I(Op + 1)); Found = FString::FromInt(V);
		return true;
	}
	if (W == TEXT("tray") && S(2) == TEXT("store"))
	{
		// expect tray store N: the store well holds N goods (0: no store well)
		const TArray<FString> B = { TEXT("expect"), TEXT("stock_ui"), TEXT("more"), TEXT("="), S(3) };
		bOk = Game->Hud().StockScriptExpect(B, Found);
		return true;
	}
	if (W == TEXT("turn3") && S(2) == TEXT("lead"))
	{
		// expect turn3 lead 1: the guide is the turn's oil lead whole (s4a-game-c): step, caption (by the step), the Station
		// button, the one pin on the strip's middle tile at the focus well, the ghost exactly that strip, the row's station
		const FWbGuide& Gd = GuideV;
		const bool bLead = Gd.Step == FName(TEXT("serve_oil")) && Gd.Button == FName(TEXT("tool_station")) && Gd.Rings.Num() == 1
			&& Gd.Rings[0].Tiles == Gd.CmdTiles && wbg::CmdKind(Gd.CmdKind) == wbg::CmdKind::BuildStation && Gd.CmdTiles.Width() * Gd.CmdTiles.Height() >= 2
			&& (TurnV.FocusSource == 0 || Gd.Rings[0].Id == TurnV.FocusSource) && Gd.Links.IsValidIndex(Gd.Present) && Gd.Links[Gd.Present].Id == FName(TEXT("camp_station"));
		const FIntPoint Pf(FMath::FloorToInt(Gd.Rings.Num() ? Gd.Rings[0].World.X / Wb::TileUU : -1.0), FMath::FloorToInt(Gd.Rings.Num() ? -Gd.Rings[0].World.Y / Wb::TileUU : -1.0));
		const bool bFoot = Gd.CmdTiles.Contains(Pf);
		bOk = (bLead && bFoot) == (I(3) != 0);
		Found = FString::Printf(TEXT("step %s, button %s, %d pins (foot %d,%d), ghost %d,%d-%d,%d, link %s"), *Gd.Step.ToString(), *Gd.Button.ToString(), Gd.Rings.Num(), Pf.X, Pf.Y,
			Gd.CmdX, Gd.CmdY, Gd.CmdX1, Gd.CmdY1, Gd.Links.IsValidIndex(Gd.Present) ? *Gd.Links[Gd.Present].Id.ToString() : TEXT("none"));
		return true;
	}
	if (W == TEXT("turn3"))
	{
		// expect turn3 works|focus|signals|cut OP N: the third age's turn (the works it placed, a focus named, ...)
		const FString K = S(2);
		const int64 V = K == TEXT("works") ? TurnV.Works.Num() : K == TEXT("focus") ? (TurnV.FocusWorks || TurnV.FocusSource ? 1 : 0) : K == TEXT("signals") ? (TurnV.bSignals ? 1 : 0)
			: K == TEXT("cut") ? (TurnV.bCut ? 1 : 0) : -1;
		bOk = Cmp3(V, S(3), I(4)); Found = FString::Printf(TEXT("%lld"), (long long)V);
		return true;
	}
	if (W == TEXT("concrete"))
	{
		// expect concrete bridges|piers OP N: the concrete viaducts built (kind 2) and their piers
		int32 N = 0, P = 0;
		for (const wbg::Bridge& B : Cc.bridges()) { if (B.kind == 2) { ++N; P += int32(Cc.bridge_view(B.id).piers.size()); } }
		const int64 V = S(2) == TEXT("piers") ? P : N;
		bOk = Cmp3(V, S(3), I(4)); Found = FString::Printf(TEXT("%d concrete viaducts, %d piers"), N, P);
		return true;
	}
	if (W == TEXT("focus3"))
	{
		// expect focus3 wellserved|refineryserved 0|1: the turn's focus well / refinery is in reach of a station
		const bool bWell = S(2) == TEXT("wellserved");
		const FWbSite* X = bWell ? (TurnV.FocusSource ? Site(EWbSiteKind::Source, TurnV.FocusSource) : nullptr) : (TurnV.FocusWorks ? Site(EWbSiteKind::Works, TurnV.FocusWorks) : nullptr);
		bOk = X && X->bServed == (I(3) != 0); Found = X ? (X->bServed ? TEXT("served") : TEXT("not served")) : TEXT("no focus");
		return true;
	}
	if (W == TEXT("camfocus"))
	{
		// expect camfocus OP N: the camera's middle is within N tiles of the turn's focus (the focus refinery)
		const FWbSite* Fw = TurnV.FocusWorks ? Site(EWbSiteKind::Works, TurnV.FocusWorks) : nullptr;
		if (!Fw) { for (const FWbSite& X : SitesV) { if (X.KindId == TEXT("refinery")) { Fw = &X; break; } } }
		if (!Fw || !Game->GetRig()) { bOk = false; Found = TEXT("no focus"); return true; }
		const FVector M = Wb::ToMap(Game->GetRig()->Target().Focus);
		double D = FVector2D::Distance(FVector2D(M.X, M.Y), FVector2D((Fw->Tiles.Min.X + Fw->Tiles.Max.X) * 0.5, (Fw->Tiles.Min.Y + Fw->Tiles.Max.Y) * 0.5));
		// (s4a-game-c: a pair far apart ends on the well: the nearer of the two counts)
		if (const FWbSite* Fs = TurnV.FocusSource ? Site(EWbSiteKind::Source, TurnV.FocusSource) : nullptr) { D = FMath::Min(D, FVector2D::Distance(FVector2D(M.X, M.Y), FVector2D((Fs->Tiles.Min.X + Fs->Tiles.Max.X) * 0.5, (Fs->Tiles.Min.Y + Fs->Tiles.Max.Y) * 0.5))); }
		bOk = Cmp3(int64(D), S(2), I(3)); Found = FString::Printf(TEXT("%.1f tiles"), D);
		return true;
	}
	return false;
}

// ------------------------------------------------------------------------------------------------ the third age's goal row

void FWbChain::FillAge3Row(FWbGuide& Gd) const
{
	if (!Game) { return; }
	const wbg::Core& C = Game->Core();
	const int32 Oil = GoodIndex(TEXT("oil")), Diesel = GoodIndex(TEXT("diesel")), Clay = GoodIndex(TEXT("clay")), Coal = GoodIndex(TEXT("coal")), Cement = GoodIndex(TEXT("cement"));
	if (Oil < 0 || Diesel < 0) { return; }
	auto Link = [&Gd](const TCHAR* Id, const TCHAR* Pic, bool bDone, bool bTrouble = false) { FWbChainLink L; L.Id = Id; L.Picture = Pic; L.bDone = bDone; L.bTrouble = bTrouble; Gd.Links.Add(L); };
	// what stands: a served well, a train carrying oil with two stops, a served refinery, diesel made, a Wagtail
	bool bWell = false, bRefServed = false, bDiesel = false, bOilTrain = false, bWagtail = false;
	bool bCementOpen = false, bClayServed = false, bCementServed = false, bClayTrain = false, bCoalIn = false, bCementMade = false, bCementWorks = false;
	for (const FWbSite& S : SitesV)
	{
		if (S.KindId == TEXT("oil_well")) { bWell |= S.bServed; }
		else if (S.KindId == TEXT("refinery")) { bRefServed |= S.bServed; bDiesel |= S.Made > 0; }
		else if (S.KindId == TEXT("cement_works"))
		{
			bCementWorks = true; bCementOpen |= !S.bDormant; bCementServed |= S.bServed && !S.bDormant; bCementMade |= S.Made > 0;
			for (const FWbGoodCount& G : S.Inputs) { bCoalIn |= G.Good == Coal && G.Count > 0; }
		}
		else if (S.KindId == TEXT("clay_pit")) { bClayServed |= S.bServed; }
	}
	bDiesel |= StockOf(Diesel) > 0;
	for (const wbg::TrainInfo& I : C.train_infos())
	{
		if (!I.has_engine) { continue; }
		bool bOilW = false, bClayW = false;
		for (const wbg::VehicleKind K : I.vehicles)
		{
			bWagtail |= K == wbg::VehicleKind::Wagtail || K == wbg::VehicleKind::Swift || K == wbg::VehicleKind::Godwit;
			uint8 G = 0; int32 Cap = 0;
			if (C.vehicle_carries_now(K, G, Cap)) { bOilW |= int32(G) == Oil; bClayW |= int32(G) == Clay; }
		}
		const bool bLine = C.orders(I.id).size() >= 2 && !I.depot;
		bOilTrain |= bOilW && bLine;
		bClayTrain |= bClayW && bLine;
	}
	const bool bOilRow = !(bWagtail && bDiesel);
	if (bOilRow)
	{
		Link(TEXT("camp"), TEXT("works_oil_well"), true);
		Link(TEXT("camp_station"), TEXT("pic_station"), bWell);
		Link(TEXT("train"), TEXT("pic_veh_tank_wagon"), bOilTrain);
		Link(TEXT("works_station"), TEXT("pic_station"), bRefServed);
		Link(TEXT("works"), TEXT("works_refinery"), bDiesel);
		Link(TEXT("timber"), TEXT("good_diesel"), bDiesel);
		Link(TEXT("wagtail"), TEXT("pic_veh_wagtail"), bWagtail);
	}
	else if (bCementWorks && bCementOpen && !bCementMade && Cement >= 0)
	{
		Link(TEXT("camp"), TEXT("works_clay_pit"), bClayServed);
		Link(TEXT("train"), TEXT("pic_veh_open_wagon_clay"), bClayTrain);
		Link(TEXT("works"), TEXT("works_cement_works"), bCementServed);
		Link(TEXT("coal"), TEXT("good_coal"), bCoalIn, bCementServed && !bCoalIn && bClayTrain);
		Link(TEXT("timber"), TEXT("good_cement"), false);
	}
	if (Gd.Links.Num() == 0) { return; }
	Gd.bFirst = true;
	// the link in hand: the first not yet done
	for (int32 i = 0; i < Gd.Links.Num(); ++i) { if (!Gd.Links[i].bDone) { Gd.Present = i; break; } }
}

bool FWbChain::TurnOilLead(FWbGuide& Gd) const
{
	// s4a-game-c (the blind tester, the ready save "Het derde tijdperk begint": after the turn the caption read "Stuur de
	// kopie uit", the pin stood on grass by the lake, Enter did nothing): the turn's lead owns the card whole. From the
	// turn until the player has acted (any command), while the focus well has no station: the well's station place (the
	// side the core guarantees, facing the refinery) outlined with its ghost, the pin on its middle tile, the Station
	// button lit, the row's station link the one in hand. No other lead writes any of it meanwhile.
	if (!Game || bSandbox || TurnV.Serial == 0 || TurnV.Age < 2 || AgeV < 2) { return false; }
	// (a refused try at the strip is part of acting on it: the lead lets go once the well has its station, or once the
	// player has gone on to other building, turn3.lead_cmds commands since the turn)
	if (!TurnV.bOn && (Game->ExecSerial - TurnEndExec > int32(FWbTune::Get().F(TEXT("turn3.lead_cmds"), 6.0f)))) { return false; }
	const wbg::Core& C = Game->Core();
	const FWbSite* Well = nullptr;
	for (const FWbSite& S : SitesV) { if (S.KindId == TEXT("oil_well") && (TurnV.FocusSource == 0 || S.Id == TurnV.FocusSource) && !Well) { Well = &S; } }
	if (!Well || Well->bServed) { return false; }
	const FWbSite* Ref = nullptr;
	for (const FWbSite& S : SitesV) { if (S.Kind == EWbSiteKind::Works && S.KindId == TEXT("refinery") && (TurnV.FocusWorks == 0 || S.Id == TurnV.FocusWorks) && !Ref) { Ref = &S; } }
	const FIntPoint Tm = Ref ? FIntPoint((Ref->Tiles.Min.X + Ref->Tiles.Max.X) / 2, (Ref->Tiles.Min.Y + Ref->Tiles.Max.Y) / 2) : FIntPoint(0, 0);
	const wbg::Core::StationSideInfo Sd = C.station_side(Well->Id, Ref != nullptr, Tm.X, Tm.Y);
	if (!Sd.ok) { return false; }
	const FIntRect Strip(FMath::Min(Sd.ax, Sd.bx), FMath::Min(Sd.ay, Sd.by), FMath::Max(Sd.ax, Sd.bx) + 1, FMath::Max(Sd.ay, Sd.by) + 1);
	Gd.Step = TEXT("serve_oil"); Gd.Button = TEXT("tool_station"); Gd.Tile = NAME_None; Gd.Glow.Reset(); Gd.Rings.Reset();
	Gd.Train = 0; Gd.bQuiet = false; Gd.bGhost = false; Gd.HintCmds.Reset(); Gd.bHintLine = false;
	// the pin: its foot on the strip's middle tile
	const FIntPoint Mid(Strip.Min.X + Strip.Width() / 2, Strip.Min.Y + Strip.Height() / 2);
	FWbGuideRing R; R.Kind = TEXT("source"); R.Picture = Well->Picture; R.Id = Well->Id; R.Tiles = Strip;
	R.World = Wb::ToUE(Mid.X + 0.5, Mid.Y + 0.5, Game->GetLand() ? Game->GetLand()->SurfaceLevel(Mid.X + 0.5, Mid.Y + 0.5) : 0.0);
	R.RadiusUU = float(Wb::TileUU * 2.5);
	Gd.Rings.Add(R);
	Gd.GoTo = R.World; Gd.bGoTo = true;
	// the ghost: exactly the strip (the Station tool's drag over most of it builds it, FWbTools::CommandNow)
	Gd.CmdGhost = TEXT("station"); Gd.CmdKind = int32(wbg::CmdKind::BuildStation);
	Gd.CmdX = Strip.Min.X; Gd.CmdY = Strip.Min.Y; Gd.CmdX1 = Strip.Max.X - 1; Gd.CmdY1 = Strip.Max.Y - 1; Gd.CmdDir = int32(Sd.axis); Gd.CmdPiece = 0;
	Gd.CmdTiles = Strip;
	// the row: the oil row's station link in hand
	for (int32 i = 0; i < Gd.Links.Num(); ++i) { if (Gd.Links[i].Id == FName(TEXT("camp_station"))) { Gd.Present = i; break; } }
	return true;
}
