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

bool FWbChain::ScriptRun3(const TArray<FString>& A, FString& OutError)
{
	const FString C = A.Num() > 0 ? A[0] : FString();
	const FString Arg = A.Num() > 1 ? A[1] : FString();
	if (C == TEXT("fixture") && (Arg == TEXT("age2gate") || Arg == TEXT("age3")))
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
	if (W == TEXT("turn3"))
	{
		// expect turn3 works|focus|signals|cut OP N: the third age's turn (the works it placed, a focus named, ...)
		const FString K = S(2);
		const int64 V = K == TEXT("works") ? TurnV.Works.Num() : K == TEXT("focus") ? (TurnV.FocusWorks || TurnV.FocusSource ? 1 : 0) : K == TEXT("signals") ? (TurnV.bSignals ? 1 : 0)
			: K == TEXT("cut") ? (TurnV.bCut ? 1 : 0) : -1;
		bOk = Cmp3(V, S(3), I(4)); Found = FString::Printf(TEXT("%lld"), (long long)V);
		return true;
	}
	if (W == TEXT("camfocus"))
	{
		// expect camfocus OP N: the camera's middle is within N tiles of the turn's focus (the focus refinery)
		const FWbSite* Fw = TurnV.FocusWorks ? Site(EWbSiteKind::Works, TurnV.FocusWorks) : nullptr;
		if (!Fw) { for (const FWbSite& X : SitesV) { if (X.KindId == TEXT("refinery")) { Fw = &X; break; } } }
		if (!Fw || !Game->GetRig()) { bOk = false; Found = TEXT("no focus"); return true; }
		const FVector M = Wb::ToMap(Game->GetRig()->Target().Focus);
		const double D = FVector2D::Distance(FVector2D(M.X, M.Y), FVector2D((Fw->Tiles.Min.X + Fw->Tiles.Max.X) * 0.5, (Fw->Tiles.Min.Y + Fw->Tiles.Max.Y) * 0.5));
		bOk = Cmp3(int64(D), S(2), I(3)); Found = FString::Printf(TEXT("%.1f tiles"), D);
		return true;
	}
	return false;
}
