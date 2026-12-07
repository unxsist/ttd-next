#include "WbScript.h"
#include "WbWarmup.h"     // first-view
#include "WbAssets.h"
#include "WbBuildFx.h"
#include "WbCamera.h"
#include "WbCommon.h"
#include "WbFeedback.h"
#include "WbGame.h"
#include "WbLand.h"
#include "WbTools.h"
#include "WbTrains.h"
#include "WbWorld.h"     // world-game: `world`, site:, expect world
#include "WbSignals.h"     // 1c
#include "WbChain.h"     // 2a
#include "WbTune.h"     // tr-footage
#include "WbFrameGrab.h"     // s3b-sharp
#include "Ui/WbHud.h"
#include "Ui/WbSaveUi.h"

#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"     // tr-footage
#include "ImageUtils.h"
#include "Misc/App.h"
#include "Misc/FileHelper.h"
#include "RenderTimer.h"
#include "RHI.h"
#include "UnrealClient.h"

// tr-footage: a film's stills at a higher JPG quality (they are encoded again for the trailer); 0: as every still (88)
static TAutoConsoleVariable<int32> CVarWbFilmQuality(TEXT("wb.FilmQuality"), 0, TEXT("tr-footage: JPG quality of film stills (0: 88, as every still)."));

FWbScript::FWbScript(UWbGame* InGame, const FString& File) : Game(InGame)
{
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *File)) { UE_LOG(LogWb, Error, TEXT("LogWb: script %s cannot be read"), *File); return; }
	Text.ParseIntoArrayLines(Lines, false);
	IFileManager::Get().MakeDirectory(*(Wb::OutDir() / TEXT("ui")), true);
	bActive = true;
	Wait = 30;
	UE_LOG(LogWb, Display, TEXT("LogWb: script %s (%d lines)"), *File, Lines.Num());
}

bool FWbScript::IsHeld(const FKey& Key) const { return Holds.Contains(Key); }

bool FWbScript::Place(const FString& Tok, FVector2f& Out) const
{
	if (Tok.StartsWith(TEXT("tile:")))
	{
		TArray<FString> P;
		Tok.Mid(5).ParseIntoArray(P, TEXT(","));
		if (P.Num() < 2 || !Game->GetRig() || !Game->GetLand()) { return false; }
		const double X = FCString::Atod(*P[0]), Y = FCString::Atod(*P[1]);
		const double Z = Game->GetLand()->SurfaceLevel(X, Y);
		return Game->GetRig()->Project(Wb::ToUE(X, Y, Z), Out);
	}
	if (Tok.StartsWith(TEXT("ui:"))) { return Game->Hud().ControlAt(FName(*Tok.Mid(3)), Out); }
	// world-game: site:<what>[/<n>] (AWbWorld::ScriptSite), a tile of the scenery found on the map
	if (Tok.StartsWith(TEXT("site:")))
	{
		FVector2D M;
		if (!Game->GetRig() || !Game->GetLand() || !AWbWorld::ScriptSite(Game, Tok.Mid(5), M)) { return false; }
		return Game->GetRig()->Project(Wb::ToUE(M.X, M.Y, Game->GetLand()->SurfaceLevel(M.X, M.Y)), Out);
	}
	// 2a: camp:<n>, works:<n>, plan:<name>[+dx,dy] (FWbChain::ScriptTile)
	if (Tok.StartsWith(TEXT("camp:")) || Tok.StartsWith(TEXT("works:")) || Tok.StartsWith(TEXT("plan:")) || Tok.StartsWith(TEXT("ghost:")) || Tok.StartsWith(TEXT("station:")) || Tok.StartsWith(TEXT("ring:"))     // n5-first: ghost:, station:, ring:
		|| Tok.StartsWith(TEXT("hint:")) || Tok.StartsWith(TEXT("hintend:")) || Tok.StartsWith(TEXT("ghostend:")) || Tok.StartsWith(TEXT("hidden:")) || Tok.StartsWith(TEXT("hidhintend:")) || Tok.StartsWith(TEXT("hidcurve:")) || Tok.StartsWith(TEXT("hintcurve:")) || Tok.StartsWith(TEXT("givesst:")) || Tok.StartsWith(TEXT("takesst:")) || Tok.StartsWith(TEXT("depot:")) || Tok.StartsWith(TEXT("claypit:")) || Tok.StartsWith(TEXT("town:")) || Tok.StartsWith(TEXT("pit:")) || Tok.StartsWith(TEXT("mine:")) || Tok.StartsWith(TEXT("focus:")) || Tok.StartsWith(TEXT("log:")) || Tok.StartsWith(TEXT("ask")))     // step 3; step 4a: focus:; s3c-c: log:<key>
	{
		FVector2D M;
		if (!Game->GetRig() || !Game->GetLand() || !Game->Chain().ScriptTile(Tok, M)) { return false; }
		return Game->GetRig()->Project(Wb::ToUE(M.X, M.Y, Game->GetLand()->SurfaceLevel(M.X, M.Y)), Out);
	}
	if (Tok.StartsWith(TEXT("sign:"))) { return Game->Hud().SignAt(uint32(FCString::Atoi(*Tok.Mid(5))), Out); }
	if (Tok.StartsWith(TEXT("train:")))
	{
		FVector P;
		return Game->GetTrains() && Game->GetTrains()->EnginePos(uint32(FCString::Atoi(*Tok.Mid(6))), P) && Game->GetRig()->Project(P + FVector(0, 0, 150.0), Out);
	}
	return false;
}

void FWbScript::Send(int32 Kind, int32 Button, bool bCtrl)
{
	Game->bCtrlHeld = bCtrl;
	Game->OnMouse(Kind, Button, Game->Pointer, bCtrl, false);
}

void FWbScript::Check(bool bOk, const FString& What, const FString& Found)
{
	Log.Add(FString::Printf(TEXT("%s  line %d: %s (found %s)"), bOk ? TEXT("ok  ") : TEXT("FAIL"), LineNo, *What, *Found));
	if (!bOk) { ++Failed; UE_LOG(LogWb, Warning, TEXT("LogWb: expect FAILED at line %d: %s (found %s)"), LineNo, *What, *Found); }
	// game-age 2b: the checks so far are on disk after every failure and every tenth check, so a run that never reaches
	// its end (a crash, a kill) still says how far it came; Finish writes the file whole, with its last line
	if (!bOk || Log.Num() % 10 == 0)
	{
		FFileHelper::SaveStringToFile(FString::Join(Log, TEXT("\n")) + TEXT("\nUNFINISHED: the script did not reach its end\n"), *(Wb::OutDir() / TEXT("ui") / TEXT("expect.txt")));
	}
}

void FWbScript::Expect(const TArray<FString>& A)
{
	const FString W = A.Num() > 1 ? A[1] : FString();
	auto I = [&](int32 k) { return A.Num() > k ? FCString::Atoi(*A[k]) : 0; };
	const FString Line = FString::Join(A, TEXT(" "));
	wbg::Core& C = Game->Core();
	FWbTools& T = Game->Tools();
	{ bool bChainOk = false; FString Found; if (Game->Chain().ScriptExpect(A, bChainOk, Found)) { Check(bChainOk, Line, Found); return; } }     // 2a
	if (W == TEXT("pins_safe")) { FString Why; const bool b = Game->Hud().PinsSafe(Why); Check(b, Line, Why); return; }     // 3b: every map pin whole and clear of the panels
	if (W == TEXT("pins_edge") && A.Num() > 2) { const int32 N = Game->Hud().PinsAtEdge(); Check(N == FCString::Atoi(*A[2]), Line, FString::Printf(TEXT("%d at the edge"), N)); return; }     // 3b: expect pins_edge N
	if (W == TEXT("control")) { FVector2f P; const bool bOn = A.Num() > 2 && Game->Hud().ControlAt(FName(*A[2]), P); Check(bOn, Line, bOn ? TEXT("on screen") : TEXT("not on screen")); return; }     // step 3 round 2: expect control ID
	if (W == TEXT("tick")) { Check(true, Line, FString::Printf(TEXT("tick %llu"), (unsigned long long)C.tick())); }     // playtest: the game's time (30 ticks a second) for pacing
	else if (W == TEXT("exec_ok")) { Check(T.bLastExecOk, Line, T.bLastExecOk ? TEXT("ok") : FString(UTF8_TO_TCHAR(T.LastExec.text.c_str()))); }
	else if (W == TEXT("ui_at"))     // s3c-track-d: expect ui_at ID: the control stands where `mark ui ID` found it (a pixel either way)
	{
		const FString Id = A.Num() > 2 ? A[2] : FString();
		FVector2f P;
		const bool bNow = Game->Hud().ControlAt(FName(*Id), P);
		const FVector2f* M = UiMarks.Find(Id);
		Check(bNow && M && FMath::Abs(P.X - M->X) <= 1.0f && FMath::Abs(P.Y - M->Y) <= 1.0f, Line, !bNow ? FString(TEXT("not on screen")) : !M ? FString(TEXT("never marked")) : FString::Printf(TEXT("at %.0f,%.0f (marked %.0f,%.0f)"), P.X, P.Y, M->X, M->Y));
	}
	else if (W == TEXT("saves_ui"))     // s3c-track-d: expect saves_ui open|closed|ask N|noask: the screen of saves and its question
	{
		bool bDel = false;
		const int32 Ask = FWbSaveUi::Asking(&bDel);
		const FString K = A.Num() > 2 ? A[2] : FString();
		const bool bOk = K == TEXT("open") ? FWbSaveUi::IsOpen() : K == TEXT("closed") ? !FWbSaveUi::IsOpen() : K == TEXT("ask") ? (Ask == I(3) && !bDel) : K == TEXT("noask") ? Ask < 0 : false;
		Check(bOk, Line, FString::Printf(TEXT("%s, %s"), FWbSaveUi::IsOpen() ? TEXT("open") : TEXT("closed"), Ask >= 0 ? *FString::Printf(TEXT("asking about %d%s"), Ask, bDel ? TEXT(" (delete)") : TEXT("")) : TEXT("no question")));
	}
	else if (W == TEXT("exec_loose") || W == TEXT("preview_loose"))     // s3c-track: expect exec_loose|preview_loose N: the added pieces' ends meeting nothing
	{
		const bool bEx = W == TEXT("exec_loose");
		const bool bHave = bEx ? T.bLastExecOk : (T.bHasPreview && T.bPreviewOk);
		const wbg::Result& R = bEx ? T.LastExec : T.Preview;
		const int32 N = bHave ? T.LooseEnds(R) : -1;
		FString Ps; for (const wbg::PieceRef& P : R.pieces_added) { Ps += FString::Printf(TEXT(" %d,%d:%d"), P.x, P.y, int32(P.piece)); }
		Check(bHave && N == I(2), Line, FString::Printf(TEXT("%d loose ends, added%s"), N, *Ps));
	}
	else if (W == TEXT("exec_refused")) { Check(!T.bLastExecOk, Line, T.bLastExecOk ? TEXT("ok") : FString(UTF8_TO_TCHAR(T.LastExec.text.c_str()))); }
	else if (W == TEXT("hash") || W == TEXT("hash_not"))
	{
		const uint64* H = Hashes.Find(A.Num() > 2 ? A[2] : FString());
		const bool bSame = H && *H == C.hash();
		Check(W == TEXT("hash") ? bSame : (H && !bSame), Line, FString::Printf(TEXT("%016llx vs %016llx"), (unsigned long long)C.hash(), H ? (unsigned long long)*H : 0ull));
	}
	else if (W == TEXT("trains_running"))     // s3b-game-c1: expect trains_running N: at least N engines out of their depots and not stopped
	{
		int32 N = 0;
		for (const wbg::TrainInfo& Ti : C.train_infos()) { N += Ti.has_engine && !Ti.depot && !Ti.stopped ? 1 : 0; }
		Check(N >= I(2), Line, FString::Printf(TEXT("%d running"), N));
	}
	else if (W == TEXT("trains")) { Check(C.train_count() == I(2), Line, FString::FromInt(C.train_count())); }
	else if (W == TEXT("bridges")) { Check(int32(C.bridges().size()) == I(2), Line, FString::FromInt(int32(C.bridges().size()))); }
	else if (W == TEXT("tunnels")) { Check(int32(C.tunnels().size()) == I(2), Line, FString::FromInt(int32(C.tunnels().size()))); }
	else if (W == TEXT("piece") || W == TEXT("nopiece"))
	{
		const bool bHas = (C.tile(I(2), I(3)).pieces & (1 << I(4))) != 0;
		Check(W == TEXT("piece") ? bHas : !bHas, Line, FString::Printf(TEXT("pieces mask %d"), int32(C.tile(I(2), I(3)).pieces)));
	}
	// land adjusts (docs/rules/13-land-adjusts.md): the last build moved land; a tile stands on a foundation or not
	else if (W == TEXT("land_moved")) { Check(T.bLastExecOk && T.LastExec.points_moved.size() > 0, Line, FString::Printf(TEXT("%d points moved"), int32(T.LastExec.points_moved.size()))); }
	else if (W == TEXT("foundation")) { const bool bF = C.tile(I(2), I(3)).foundation; Check(bF == (I(4) != 0), Line, bF ? TEXT("foundation") : TEXT("on the land")); }
	else if (W == TEXT("preview_land")) { Check(T.bHasPreview && T.bPreviewOk && T.Preview.price.land > 0, Line, FString::Printf(TEXT("land part %lld"), (long long)(T.bHasPreview ? T.Preview.price.land : 0))); }
	else if (W == TEXT("anypiece")) { Check(C.tile(I(2), I(3)).pieces != 0, Line, FString::Printf(TEXT("pieces mask %d"), int32(C.tile(I(2), I(3)).pieces))); }
	else if (W == TEXT("point")) { Check(C.point(I(2), I(3)) == I(4), Line, FString::FromInt(C.point(I(2), I(3)))); }
	else if (W == TEXT("train_moved"))
	{
		// Every train that was marked: the one that moved furthest (a train may stand at a buffer, turning round).
		double Dist = 0.0;
		for (const auto& KV : TrainMarks) { FVector Now; if (Game->GetTrains() && Game->GetTrains()->EnginePos(KV.Key, Now)) { Dist = FMath::Max(Dist, FVector::Dist(Now, KV.Value)); } }
		Check(Dist > 500.0, Line, FString::Printf(TEXT("%.0f cm, the furthest of %d trains"), Dist, TrainMarks.Num()));
	}
	else if (W == TEXT("can_undo")) { Check(C.can_undo(), Line, C.can_undo() ? TEXT("yes") : TEXT("no")); }
	else if (W == TEXT("tool")) { Check(FString(FWbTools::Name(T.GetTool())) == (A.Num() > 2 ? A[2] : FString()), Line, FWbTools::Name(T.GetTool())); }
	else if (W == TEXT("screen"))
	{
		const EWbScreen S = Game->GetScreen();
		const FString Name = S == EWbScreen::Menu ? TEXT("menu") : S == EWbScreen::Settings ? TEXT("settings") : TEXT("none");
		Check(Name == (A.Num() > 2 ? A[2] : FString()), Line, Name);
	}
	else if (W == TEXT("stand_ins_max")) { const int32 N = Game->Assets().StandInNames().Num(); Check(N <= I(2), Line, FString::FromInt(N)); }
	else if (W == TEXT("world")) { bool bOk = false; FString Found; AWbWorld::ScriptExpect(Game, A, bOk, Found); Check(bOk, Line, Found); }
	else if (W == TEXT("preview_ok")) { Check(T.bHasPreview && T.bPreviewOk, Line, T.bHasPreview ? (T.bPreviewOk ? TEXT("ok") : FString(UTF8_TO_TCHAR(T.Preview.text.c_str()))) : TEXT("no preview")); }
	else if (W == TEXT("preview_none")) { Check(!T.bHasPreview, Line, T.bHasPreview ? (T.bPreviewOk ? TEXT("a ghost") : FString(TEXT("a red ghost: ")) + UTF8_TO_TCHAR(T.Preview.text.c_str())) : TEXT("no ghost")); }     // 2b finding 8
	else if (W == TEXT("preview_refused")) { Check(T.bHasPreview && !T.bPreviewOk, Line, T.bHasPreview ? (T.bPreviewOk ? TEXT("ok") : FString(UTF8_TO_TCHAR(T.Preview.text.c_str()))) : TEXT("no preview")); }
	else if (W == TEXT("vehicles_min")) { const int32 N = Game->GetTrains() ? Game->GetTrains()->NumVehicles() : 0; Check(N >= I(2), Line, FString::FromInt(N)); }
	else if (W == TEXT("station_name") && A.Num() > 3)
	{
		const FString Want = FString::Join(TArray<FString>(A.GetData() + 3, A.Num() - 3), TEXT(" ")).Replace(TEXT("_"), TEXT(" "));
		const FString Name = Game->StationName(uint32(I(2)));
		Check(Name == Want, Line, Name);
	}
	// 1c
	else if (W == TEXT("signals")) { const int32 N = int32(C.signals().size()); Check(N == I(2), Line, FString::FromInt(N)); }
	else if (W == TEXT("signals_min")) { const int32 N = int32(C.signals().size()); Check(N >= I(2), Line, FString::FromInt(N)); }
	else if (W == TEXT("signal_at"))
	{
		// expect signal_at X Y KIND: a signal of that kind (number) on the tile
		bool bOk = false;
		for (const wbg::SignalAt& Sv : C.signals_on(I(2), I(3))) { if (int32(Sv.kind) == I(4)) { bOk = true; } }
		Check(bOk, Line, FString::Printf(TEXT("%d signals on the tile"), int32(C.signals_on(I(2), I(3)).size())));
	}
	else if (W == TEXT("crashes")) { const int32 N = Game->GetSignals() ? Game->GetSignals()->CrashesSeen() : 0; Check(N == I(2), Line, FString::FromInt(N)); }
	else if (W == TEXT("crashes_min")) { const int32 N = Game->GetSignals() ? Game->GetSignals()->CrashesSeen() : 0; Check(N >= I(2), Line, FString::FromInt(N)); }
	else if (W == TEXT("wrecks")) { const int32 N = int32(C.wrecks().size()); Check(N == I(2), Line, FString::FromInt(N)); }
	else if (W == TEXT("hints")) { const int32 N = int32(C.hints().size()); Check(N == I(2), Line, FString::FromInt(N)); }
	else if (W == TEXT("deadlocks")) { int32 N = 0; for (const wbg::Hint& H : C.hints()) { N += H.kind == 0 ? 1 : 0; } Check(N == I(2), Line, FString::FromInt(N)); }
	else if (W == TEXT("hints_min")) { const int32 N = int32(C.hints().size()); Check(N >= I(2), Line, FString::FromInt(N)); }
	else if (W == TEXT("cards_min")) { const int32 N = Game->Hud().Cards.Num(); Check(N >= I(2), Line, FString::FromInt(N)); }
	else if (W == TEXT("suggest_known")) { Check(T.Suggestion.known && T.Suggestion.signals.size() > 0, Line, FString::Printf(TEXT("%s, %d signals: %s"), T.Suggestion.known ? TEXT("known") : TEXT("unknown"), int32(T.Suggestion.signals.size()), UTF8_TO_TCHAR(T.Suggestion.text.c_str()))); }
	// signals-2 (2b): the helper's proposal in hand (platform tiles and track pieces at least), whether a tray icon's
	// suggestion is held on screen, a station's platform tiles
	else if (W == TEXT("suggest_builds_min")) { Check(T.Suggestion.known && T.Suggestion.builds && int32(T.Suggestion.platforms.size()) >= I(2) && int32(T.Suggestion.track.size()) >= I(3), Line, FString::Printf(TEXT("layout %d, %s, %d platform tiles, %d track pieces: %s"), int32(T.Suggestion.layout), T.Suggestion.known ? TEXT("known") : TEXT("unknown"), int32(T.Suggestion.platforms.size()), int32(T.Suggestion.track.size()), UTF8_TO_TCHAR(T.Suggestion.text.c_str()))); }
	else if (W == TEXT("suggest_layout")) { Check(int32(T.Suggestion.layout) == I(2), Line, FString::Printf(TEXT("layout %d: %s"), int32(T.Suggestion.layout), UTF8_TO_TCHAR(T.Suggestion.text.c_str()))); }
	else if (W == TEXT("pinned")) { Check((T.PinnedSuggest.X >= 0) == (I(2) != 0), Line, FString::Printf(TEXT("%d,%d"), T.PinnedSuggest.X, T.PinnedSuggest.Y)); }
	else if (W == TEXT("station_tiles")) { const int32 N = int32(C.station_view(uint32(I(2))).tiles.size()); Check(N == I(3), Line, FString::FromInt(N)); }
	else if (W == TEXT("stations")) { Check(int32(C.stations().size()) == I(2), Line, FString::FromInt(int32(C.stations().size()))); }
	else if (W == TEXT("depots")) { Check(int32(C.depots().size()) == I(2), Line, FString::FromInt(int32(C.depots().size()))); }
	else if (W == TEXT("orders")) { const int32 N = int32(C.orders(uint32(I(2))).size()); Check(N == I(3), Line, FString::FromInt(N)); }
	else if (W == TEXT("status"))
	{
		static const TCHAR* Keys[] = { TEXT("train_no_orders"), TEXT("train_heading"), TEXT("train_standing"), TEXT("train_stopped"), TEXT("train_in_depot"), TEXT("train_no_way"), TEXT("train_heading_depot"), TEXT("train_no_way_depot") };
		const wbg::TrainInfo T2 = C.train(uint32(I(2)));
		const FString K = T2.id ? Keys[FMath::Clamp(int32(T2.status), 0, 7)] : TEXT("no such train");
		Check(K == (A.Num() > 3 ? A[3] : FString()), Line, K + TEXT(": ") + Game->TrainStatusText(T2));
	}
	else if (W == TEXT("stops_min")) { const wbg::TrainInfo T2 = C.train(uint32(I(2))); Check(int32(T2.stops) >= I(3), Line, FString::FromInt(int32(T2.stops))); }
	else if (W == TEXT("stock_ui")) { FString Found; const bool bOk = Game->Hud().StockScriptExpect(A, Found); Check(bOk, Line, Found); }     // n4-stock
	else if (W == TEXT("panel"))
	{
		const EWbPanel P = Game->Panel;
		const FString Name = P == EWbPanel::Train ? TEXT("train") : P == EWbPanel::Depot ? TEXT("depot") : P == EWbPanel::Station ? TEXT("station") : P == EWbPanel::TrainList ? TEXT("trains") : P == EWbPanel::Works ? TEXT("works") : P == EWbPanel::Town ? TEXT("town") /* 2b ui-age */ : TEXT("none");
		Check(Name == (A.Num() > 2 ? A[2] : FString()), Line, Name + FString::Printf(TEXT(" %u"), Game->PanelId));
	}
	else { Check(false, Line, TEXT("unknown check")); }
}

bool FWbScript::Run(const FString& Raw)
{
	TArray<FString> A;
	Raw.TrimStartAndEnd().ParseIntoArray(A, TEXT(" "), true);
	if (A.Num() == 0 || A[0].StartsWith(TEXT("#"))) { return true; }
	const FString& C = A[0];
	const FString Arg = A.Num() > 1 ? A[1] : FString();
	auto Has = [&](const TCHAR* Word) { return A.Contains(FString(Word)); };
	if (C == TEXT("wait")) { Wait = FMath::Max(1, FCString::Atoi(*Arg)); }
	else if (C == TEXT("waitsec")) { WaitUntil = FPlatformTime::Seconds() + FCString::Atof(*Arg); }
	else if (C == TEXT("world") && A.Num() > 2)
	{
		// world-game: `world towns 0|1`, `world rivers 0|1` (before `seed`); `world cam <site>` puts the camera over a site
		if (Arg == TEXT("towns")) { AWbWorld::ForceTowns = FCString::Atoi(*A[2]); }
		else if (Arg == TEXT("rivers")) { AWbWorld::ForceRivers = FCString::Atoi(*A[2]); }
		else if (Arg == TEXT("fields")) { AWbWorld::ForceFields = FCString::Atoi(*A[2]); }   // night-fields
		else if (Arg == TEXT("fake")) { AWbWorld::ForceFake = FCString::Atoi(*A[2]); }
		else if (Arg == TEXT("camps")) { AWbWorld::ForceCamps = FCString::Atoi(*A[2]); }     // 2a
		else if (Arg == TEXT("mines")) { AWbWorld::ForceMines = FCString::Atoi(*A[2]); }
		else if (Arg == TEXT("works")) { AWbWorld::ForceWorks = FCString::Atoi(*A[2]); }     // 3b: works on the map     // 2b: the first age (with camps)
		else if (Arg == TEXT("demand")) { AWbWorld::ForceDemand = FCString::Atoi(*A[2]); }     // 3d: towns ask (needs works)
		else if (Arg == TEXT("cam") && Game->GetRig())
		{
			FVector2D M;
			if (AWbWorld::ScriptSite(Game, A[2], M)) { Game->GetRig()->Place(M, A.Num() > 3 ? FCString::Atof(*A[3]) : -45.0, A.Num() > 4 ? FCString::Atof(*A[4]) : 26.0); Wait = 3; }
			else { Check(false, Raw.TrimStartAndEnd(), TEXT("no such site")); }
		}
	}
	else if (C == TEXT("load")) { Check(Game->LoadGame(Arg), FString::Printf(TEXT("load %s"), *Arg), TEXT("refused")); Wait = 2; }     // 1c: load demo.wbsave
	else if (C == TEXT("seed")) { Game->NewMap(FCString::Strtoui64(*Arg, nullptr, 10)); Wait = 2; }
	else if (C == TEXT("play")) { Game->EnterGame(); }
	else if (C == TEXT("screen")) { Game->SetScreen(Arg == TEXT("menu") ? EWbScreen::Menu : Arg == TEXT("settings") ? EWbScreen::Settings : EWbScreen::None); }
	else if (C == TEXT("tool")) { Game->Tools().SetTool(FWbTools::FromName(Arg)); }
	else if (C == TEXT("remove")) { Game->Tools().SetRemove(Arg == TEXT("on")); }
	else if (C == TEXT("cam") && A.Num() >= 5 && Game->GetRig())
	{
		if (Game->GetWarmup()) { Game->GetWarmup()->CancelEase(); }     // first-view: `cam` wins at once
		Game->GetRig()->Place(FVector2D(FCString::Atod(*A[1]), FCString::Atod(*A[2])), FCString::Atod(*A[3]), FCString::Atod(*A[4]));
		Wait = 2;
	}
	// first-view (WbWarmup.h): the frame log's phase name, its summary, the first view's ease
	else if (C == TEXT("phase") && Game->GetWarmup()) { Game->GetWarmup()->SetPhase(Arg); }
	else if (C == TEXT("frames") && Game->GetWarmup()) { Game->GetWarmup()->WriteFrames(Arg); }
	else if (C == TEXT("loading") && Game->GetWarmup()) { Game->GetWarmup()->HoldStill(Arg != TEXT("off"), FCString::Atof(*Arg), A.Num() > 2 ? A[2].Replace(TEXT("_"), TEXT(" ")) : FString()); }
	else if (C == TEXT("title") && Game->GetWarmup()) { Game->LeaveGame(); Game->GetWarmup()->FindBestPlace(); Game->GetWarmup()->PlaceTitle(); }
	else if (C == TEXT("firstview") && Game->GetWarmup()) { Game->GetWarmup()->BeginFirstView(); }
	else if (C == TEXT("titleshot") && Game->GetWarmup()) { Game->GetWarmup()->ForceShot(FCString::Atoi(*Arg)); }     // title-demo
	else if (C == TEXT("xmouse"))
	{
		FVector2f P;
		if (A.Num() > 2 && !Arg.Contains(TEXT(":"))) { P = FVector2f(FCString::Atof(*A[1]), FCString::Atof(*A[2])); }
		else if (!Place(Arg, P)) { Check(false, Raw, TEXT("no such place on screen")); return true; }
		Game->Pointer = P;
		Game->bPointerIn = true;
		Send(0, -1, Game->bCtrlHeld);
	}
	else if (C == TEXT("xglide") && A.Num() >= 2)
	{
		// tr-footage: the pointer glides to a place over some frames, eased, as a hand moves it
		FVector2f P;
		const bool bPx = A.Num() > 3 && !Arg.Contains(TEXT(":"));
		if (bPx) { P = FVector2f(FCString::Atof(*A[1]), FCString::Atof(*A[2])); }
		else if (!Place(Arg, P)) { Check(false, Raw, TEXT("no such place on screen")); return true; }
		GlideFrom = Game->bPointerIn ? Game->Pointer : P;
		GlideTo = P;
		GlideFrames = FMath::Max(1, FCString::Atoi(*A[bPx ? 3 : 2]));
		GlideFrame = 0;
		Wait = GlideFrames + 1;
	}
	else if (C == TEXT("xpress") || C == TEXT("xclick"))
	{
		const int32 B = Arg == TEXT("r") ? 1 : Arg == TEXT("m") ? 2 : 0;
		Send(1, B, Has(TEXT("ctrl")));
		if (C == TEXT("xclick")) { Send(2, B, Has(TEXT("ctrl"))); Game->bCtrlHeld = false; Wait = 3; }
	}
	else if (C == TEXT("xfollowshot") && A.Num() > 3)
	{
		// 3b: xfollowshot PREFIX STEP MAX: as xfollowto, a still (PREFIX_NN_<step>) before each step taken
		const int32 Left = FCString::Atoi(*A[3]);
		const FName Step = Game->Chain().GuideFull().Step;
		if (Step != FName(*A[2]) && Left > 0)
		{
			const int32 N = 99 - Left;
			Lines.Insert({ FString::Printf(TEXT("jshot %s_%02d_%s"), *A[1], N, *Step.ToString()), TEXT("xfollow"), FString::Printf(TEXT("xfollowshot %s %s %d"), *A[1], *A[2], Left - 1) }, At);
		}
	}
	else if (C == TEXT("xplanto") && A.Num() > 2)
	{
		// 3b: xplanto STEP MAX: the second and later lines show no ghost; a script builds where the guide's own (kept)
		// plan has it, with the real tools: the tool picked, a drag over the planned station, the way run by run (a drag a
		// run, a click a curve), a click on the depot's tile. Until the guide's step is STEP (at most MAX acts).
		const int32 Left = FCString::Atoi(*A[2]);
		const FWbGuide& Gd = Game->Chain().GuideFull();
		if (Gd.Step != FName(*A[1]) && Left > 0)
		{
			TArray<FString> Do;
			const wbg::CmdKind K = wbg::CmdKind(Gd.HidKind);
			if (Gd.HidKind != 0 && K == wbg::CmdKind::BuildStation) { Do = { TEXT("tool station"), TEXT("chain cam hidden:0 -40 34"), TEXT("waitsec 1"), TEXT("xdrag hidden:0 hidden:1 16"), TEXT("wait 8") }; }
			else if (Gd.HidKind != 0 && K == wbg::CmdKind::BuildDepot) { Do = { TEXT("tool depot"), TEXT("chain cam hidden:0 -40 26"), TEXT("waitsec 1"), TEXT("xmouse hidden:0"), TEXT("wait 4"), TEXT("xclick"), TEXT("wait 8") }; }
			else if (Gd.HidKind != 0) { Do = { TEXT("tool track"), TEXT("chain cam hidden:0 -40 40"), TEXT("waitsec 1"), TEXT("xdrag hidden:0 hidden:1 30"), TEXT("wait 8") }; }
			else if (Gd.HidHint.Num() > 0)
			{
				// s3b-game-c: the plan read against the map itself (the guide's kept plan need not have been refreshed since
				// the last piece): the first run with a bare tile, from its first bare tile to the end of that bare stretch,
				// the camera over the whole stretch so both ends are on screen (a run of 13 tiles collapsed to one before)
				const wbg::Core& Cr = Game->Core();
				bool bFound = false;
				for (const FWbGuideCmd& H : Gd.HidHint)
				{
					// s3b-game-c (smoke_age2 8b on the package): the core says whether the run still builds anything (a diagonal
					// run alternates two pieces, so "its piece on every tile" called it bare for ever); a diagonal run is
					// dragged whole, end to end
					{
						wbg::Cmd X; X.kind = wbg::CmdKind(H.Kind); X.x = H.X; X.y = H.Y; X.x1 = H.X1; X.y1 = H.Y1; X.piece = uint8(H.Piece);
						const wbg::Result Tr = Cr.test(X);
						if (!Tr.ok && Tr.pieces_added.empty() && Tr.missing.empty()) { continue; }     // laid (or nothing it could add)
						const FString Key = FString::Printf(TEXT("%d,%d,%d,%d,%d"), H.X, H.Y, H.X1, H.Y1, H.Piece);
						int32& Tries = PlanTries.FindOrAdd(Key);
						if (Tries >= 2) { continue; }     // the plan's own piece refused twice: passed (the guide plans again from the map)
						if ((H.X != H.X1 && H.Y != H.Y1) || Tries >= 1)
						{
							// a diagonal run, or one the tool's drag did not lay as planned (the drag picks its own pieces from where it
							// starts): the plan's own command (cmd track: the script's aid on a line the guide no longer draws)
							const FVector2D Qm((H.X + H.X1) * 0.5 + 0.5, (H.Y + H.Y1) * 0.5 + 0.5);
							Do = { TEXT("tool none"), FString::Printf(TEXT("chain cam tile:%.2f,%.2f -40 34"), Qm.X, Qm.Y), TEXT("waitsec 1"),
								FString::Printf(TEXT("cmd track %d %d %d %d %d"), H.X, H.Y, H.Piece, H.X1, H.Y1), TEXT("wait 8") };
							++Tries;
							bFound = true;
							break;
						}
						++Tries;
					}
					const int32 Dx = FMath::Sign(H.X1 - H.X), Dy = FMath::Sign(H.Y1 - H.Y), N = FMath::Max(FMath::Abs(H.X1 - H.X), FMath::Abs(H.Y1 - H.Y));
					int32 K0 = -1, K1 = -1;
					for (int32 k = 0; k <= N; ++k)
					{
						const bool bBare = !(Cr.tile(H.X + Dx * k, H.Y + Dy * k).pieces & (1 << H.Piece));
						if (bBare && K0 < 0) { K0 = k; }
						if (bBare) { K1 = k; } else if (K0 >= 0) { break; }
					}
					if (K0 < 0) { continue; }
					const FVector2D P0(H.X + Dx * K0 + 0.5, H.Y + Dy * K0 + 0.5), P1(H.X + Dx * K1 + 0.5, H.Y + Dy * K1 + 0.5);
					const bool bRun = K1 > K0 || H.Piece == wbg::PieceWE || H.Piece == wbg::PieceSN;
					const double Dist = FMath::Max(34.0, 2.6 * (K1 - K0) + 20.0);
					const FVector2D Mid = (P0 + P1) * 0.5;
					Do = { TEXT("tool track"), FString::Printf(TEXT("chain cam tile:%.2f,%.2f -40 %.0f"), Mid.X, Mid.Y, Dist), TEXT("waitsec 1") };
					if (bRun && K1 == K0)
					{
						const bool bWE = H.Piece == wbg::PieceWE;     // one tile: a drag across it along its axis
						Do.Append({ FString::Printf(TEXT("xdrag tile:%.2f,%.2f tile:%.2f,%.2f 16"), P0.X + (bWE ? -0.38 : 0.0), P0.Y + (bWE ? 0.0 : -0.38), P0.X + (bWE ? 0.38 : 0.0), P0.Y + (bWE ? 0.0 : 0.38)), TEXT("wait 8") });
					}
					else if (bRun) { Do.Append({ FString::Printf(TEXT("xdrag tile:%.2f,%.2f tile:%.2f,%.2f 16"), P0.X, P0.Y, P1.X, P1.Y), TEXT("wait 8") }); }
					else
					{
						const bool bE = H.Piece == wbg::PieceSE || H.Piece == wbg::PieceNE, bN = H.Piece == wbg::PieceNW || H.Piece == wbg::PieceNE;
						Do.Append({ FString::Printf(TEXT("xmouse tile:%.2f,%.2f"), H.X + Dx * K0 + (bE ? 0.75 : 0.25), H.Y + Dy * K0 + (bN ? 0.75 : 0.25)), TEXT("wait 4"), TEXT("xclick"), TEXT("wait 8") });
					}
					bFound = true;
					break;
				}
				if (!bFound) { Do = { TEXT("tool none"), TEXT("wait 4") }; }     // all laid: the guide moves on
			}
			else if (Gd.Step == FName(TEXT("wait_goods")) || Gd.Step == FName(TEXT("first_wait"))) { Do = { TEXT("tool none"), TEXT("speed 4"), TEXT("waitsec 6"), TEXT("speed 1") }; }     // the stock fills, the trains run: Fast
			else { Do = { TEXT("xfollow") }; }     // nothing planned: what glows (a works' ghost, a depot, a button)
			Do.Add(FString::Printf(TEXT("xplanto %s %d"), *A[1], Left - 1));
			Lines.Insert(Do, At);
		}
	}
	else if (C == TEXT("xfollowto") && A.Num() > 2)
	{
		// step 3 round 2: xfollowto STEP MAX: xfollow until the guide's step is STEP (at most MAX steps); 3b: an optional
		// PAUSE in seconds after each act (a film at a pace a viewer can follow)
		const int32 Left = FCString::Atoi(*A[2]);
		const FString Pause = A.Num() > 3 ? A[3] : FString();
		if (Game->Chain().GuideFull().Step != FName(*A[1]) && Left > 0)
		{
			if (Pause.IsEmpty()) { Lines.Insert({ TEXT("xfollow"), FString::Printf(TEXT("xfollowto %s %d"), *A[1], Left - 1) }, At); }
			else { Lines.Insert({ TEXT("xfollow"), FString::Printf(TEXT("waitsec %s"), *Pause), FString::Printf(TEXT("xfollowto %s %d %s"), *A[1], Left - 1, *Pause) }, At); }
		}
	}
	else if (C == TEXT("tune") && A.Num() > 2) { FWbTune::Get().Set(A[1], A[2]); }     // step 3 round 2: tune KEY VALUE for the rest of the run (turn.camera 0/1)
	else if (C == TEXT("xfollow"))
	{
		// step 3 round 2: one step of a newcomer who follows only what glows or stands as a ghost: the glowing button first
		// when the ghost's tool is not in hand, then the ghost (the camera brought to it, as the eye button does); a ring
		// on a train or a depot whose panel is not open is clicked; picking orders, the ringed stations not yet called
		// at. The step is written out as plain lines (xmouse, xclick) run next, so it is the real input.
		const FWbGuide& Gd = Game->Chain().GuideFull();
		const FWbTools& T = Game->Tools();
		const EWbTool Tool = T.GetTool();
		TArray<FString> Do;
		FString Why;
		auto World = [&Do](const FString& Tok) { Do.Append({ FString::Printf(TEXT("chain cam %s -40 34"), *Tok), TEXT("waitsec 1.5"), FString::Printf(TEXT("xmouse %s"), *Tok), TEXT("wait 6"), TEXT("xclick"), TEXT("wait 8") }); };
		auto Glowing = [&Do]() { Do.Append({ TEXT("xmouse ui:glowing"), TEXT("wait 3"), TEXT("xclick"), TEXT("wait 8") }); };
		int32 TrainRing = -1, DepotRing = -1;
		for (int32 i = 0; i < Gd.Rings.Num(); ++i)
		{
			if (Gd.Rings[i].Kind == FName(TEXT("train")) && TrainRing < 0) { TrainRing = i; }
			if (Gd.Rings[i].Kind == FName(TEXT("depot")) && DepotRing < 0) { DepotRing = i; }
		}
		if (Tool == EWbTool::Pick)
		{
			// picking: the ringed stations, in order, that the train does not call at yet
			TSet<uint32> Calls;
			for (const wbg::Order& O : Game->Core().orders(Game->PanelId)) { if (O.kind == wbg::OrderKind::Station) { Calls.Add(O.target); } }
			for (int32 i = 0; i < Gd.Rings.Num() && Do.Num() == 0; ++i) { if (Gd.Rings[i].Kind == FName(TEXT("station")) && !Calls.Contains(Gd.Rings[i].Id)) { World(FString::Printf(TEXT("ring:%d"), i)); Why = FString::Printf(TEXT("pick the ringed station %u"), Gd.Rings[i].Id); } }
			if (Do.Num() == 0) { Do.Add(TEXT("xkey Escape")); Why = TEXT("no ringed station left: Esc"); }
		}
		else if (Gd.bGhost && !Gd.bQuiet)
		{
			if (Tool != EWbTool::Works) { Glowing(); Why = TEXT("the works ghost: its glowing button"); }
			else { World(TEXT("ghost:0")); Why = TEXT("the works ghost"); }
		}
		else if (Gd.CmdKind != 0)
		{
			// 3b: the ghost never builds: with its tool in hand the newcomer builds it as the tool builds, over the ghost
			// s3c: the tools see no ghost now (the leads are off): its tool is the one its command needs
			const wbg::CmdKind Ck = wbg::CmdKind(Gd.CmdKind);
			const bool bGhostTool = (Ck == wbg::CmdKind::BuildStation && Tool == EWbTool::Station) || (Ck == wbg::CmdKind::BuildDepot && Tool == EWbTool::Depot) || (Ck == wbg::CmdKind::BuildTrack && Tool == EWbTool::Track);
			if (!bGhostTool) { Glowing(); Why = TEXT("the ghost: its glowing button"); }
			else if (wbg::CmdKind(Gd.CmdKind) == wbg::CmdKind::BuildDepot) { World(TEXT("ghost:0")); Why = TEXT("the depot's ghost: a click on its tile"); }
			else
			{
				Do.Append({ TEXT("chain cam ghost:0 -40 34"), TEXT("waitsec 1.5"), TEXT("xdrag ghostend:0 ghostend:1 16"), TEXT("wait 8") });
				Why = TEXT("the ghost: a drag over it, end to end");
			}
		}
		else if (Gd.HintCmds.Num() > 0)
		{
			if (Tool != EWbTool::Track) { Glowing(); Why = TEXT("the dotted way: the glowing Track button"); }
			else
			{
				const FWbGuideCmd& H0 = Gd.HintCmds[0];
				const bool bRun = H0.X != H0.X1 || H0.Y != H0.Y1 || H0.Piece == wbg::PieceWE || H0.Piece == wbg::PieceSN;
				if (bRun && H0.X == H0.X1 && H0.Y == H0.Y1)
				{
					// s3b-game-c: a straight run of one tile (the tile of air beside a platform): a drag across that tile along
					// its axis (a drag that never leaves the tile's middle lets the tool pick the piece across it)
					const bool bWE = H0.Piece == wbg::PieceWE;
					Do.Append({ TEXT("chain cam hint:0 -40 34"), TEXT("waitsec 1.5"), FString::Printf(TEXT("xdrag tile:%.2f,%.2f tile:%.2f,%.2f 16"), H0.X + (bWE ? 0.12 : 0.5), H0.Y + (bWE ? 0.5 : 0.12), H0.X + (bWE ? 0.88 : 0.5), H0.Y + (bWE ? 0.5 : 0.88)), TEXT("wait 8") });
					Why = TEXT("the dotted way: a drag across its one-tile run");
				}
				else if (bRun) { Do.Append({ TEXT("chain cam hint:0 -40 34"), TEXT("waitsec 1.5"), TEXT("xdrag hintend:0:0 hintend:0:1 16"), TEXT("wait 8") }); Why = TEXT("the dotted way: a drag along its first run"); }
				else { Do.Append({ TEXT("chain cam hint:0 -40 30"), TEXT("waitsec 1.5"), TEXT("xmouse hintcurve:0"), TEXT("wait 4"), TEXT("xclick"), TEXT("wait 8") }); Why = TEXT("the dotted way: a click on its curve"); }
			}
		}
		else if (Gd.Step == FName(TEXT("signal_line")) && Tool == EWbTool::Signal && T.bSuggest && Gd.Rings.Num() > 0)
		{
			// s3b-game-c1: the signals' helper in hand: a click on the pinned piece of the line places what it suggests
			World(TEXT("ring:0")); Why = TEXT("the signals' helper on the pinned line");
		}
		else if (Gd.Step == FName(TEXT("signal_line")) && Tool == EWbTool::Signal && !T.bSuggest)
		{
			Do.Append({ TEXT("xmouse ui:sig_suggest"), TEXT("wait 3"), TEXT("xclick"), TEXT("wait 8") }); Why = TEXT("the signals' helper in the fold-out");
		}
		else if (TrainRing >= 0 && !(Game->Panel == EWbPanel::Train && Game->PanelId == Gd.Rings[TrainRing].Id))
		{
			// a moving train: the engine where it is on the frame of the click (a ring's tiles were last fill's)
			const uint32 Tid = Gd.Rings[TrainRing].Id;
			Do.Append({ FString::Printf(TEXT("chain cam train:%u -40 30"), Tid), TEXT("waitsec 1"), TEXT("speed 0"), TEXT("wait 2"), FString::Printf(TEXT("xmouse train:%u"), Tid), TEXT("wait 2"), TEXT("xclick"), TEXT("wait 6"), TEXT("speed 1") });
			Why = TEXT("the ringed train");
		}
		else if (DepotRing >= 0 && !(Game->Panel == EWbPanel::Depot && Game->PanelId == Gd.Rings[DepotRing].Id)) { World(FString::Printf(TEXT("ring:%d"), DepotRing)); Why = TEXT("the ringed depot"); }
		else { FVector2f P; if (Game->Hud().ControlAt(FName(TEXT("glowing")), P)) { Glowing(); Why = TEXT("the glowing button"); } else { Why = TEXT("nothing glows"); } }
		UE_LOG(LogWb, Display, TEXT("LogWb: xfollow: guide %s (tool %d, panel %d): %s"), *Gd.Step.ToString(), int32(Tool), int32(Game->Panel), *Why);
		Lines.Insert(Do, At);
	}
	else if (C == TEXT("xrelease")) { Send(2, Arg == TEXT("r") ? 1 : Arg == TEXT("m") ? 2 : 0, Game->bCtrlHeld); Game->bCtrlHeld = false; Wait = 2; }
	else if (C == TEXT("xdrag") && A.Num() >= 3)
	{
		auto Tile = [this](const FString& Tok, FVector2D& Out)
		{
			if (Game->Chain().ScriptTile(Tok, Out)) { return true; }     // 2a: plan:, camp:, works:
			TArray<FString> P;
			Tok.RightChop(Tok.StartsWith(TEXT("tile:")) ? 5 : 0).ParseIntoArray(P, TEXT(","));
			if (P.Num() < 2) { return false; }
			Out = FVector2D(FCString::Atod(*P[0]), FCString::Atod(*P[1]));
			return true;
		};
		if (Tile(A[1], DragFrom) && Tile(A[2], DragTo))
		{
			DragFrames = A.Num() > 3 && FChar::IsDigit(A[3][0]) ? FMath::Max(2, FCString::Atoi(*A[3])) : 40;
			bDragCtrl = Has(TEXT("ctrl"));
			bDragEase = Has(TEXT("ease"));     // tr-footage
			DragFrame = 0;
			Wait = DragFrames + 8;
			const int32 Pk = A.IndexOfByKey(FString(TEXT("perf")));
			if (Pk != INDEX_NONE && A.Num() > Pk + 1)
			{
				// measured over the drag and the second after it (the ripple)
				PerfName = A[Pk + 1];
				PerfUntil = FPlatformTime::Seconds() + DragFrames / 60.0 + 1.0;
				PFrame.Reset(); PGame.Reset(); PRender.Reset(); PGpu.Reset();
			}
		}
	}
	else if (C == TEXT("xkey"))
	{
		const bool bCtrl = Has(TEXT("ctrl")), bShift = Has(TEXT("shift"));
		const FKey K(*Arg);
		if (!Game->Feedback().Key(K, bShift, bCtrl, false, 0)) { Game->OnKey(K, true, bCtrl, bShift, false, false); Game->OnKey(K, false, bCtrl, bShift, false, false); }
		Wait = 2;
	}
	else if (C == TEXT("keyhold") && A.Num() > 2) { Holds.Add(FKey(*Arg), FMath::Max(1, FCString::Atoi(*A[2]))); }
	else if (C == TEXT("xwheel")) { Game->OnWheel(FCString::Atof(*Arg), Game->Pointer); Wait = 2; }
	else if (C == TEXT("xtype"))
	{
		const FString Typed = Raw.TrimStartAndEnd().Mid(5).TrimStartAndEnd().Replace(TEXT("_"), TEXT(" "));
		for (TCHAR Ch : Typed) { if (Game->bRenaming) { Game->OnChar(Ch); } else { Game->Feedback().Char(Ch); } }
	}
	else if (C == TEXT("speed")) { Game->SetSpeed(FCString::Atoi(*Arg)); }
	else if (C == TEXT("undo")) { Game->Undo(); Wait = 2; }
	else if (C == TEXT("redo")) { Game->Redo(); Wait = 2; }
	else if ((C == TEXT("film") && A.Num() >= 12) || (C == TEXT("filmtrain") && A.Num() >= 13))
	{
		// tr-footage: filmtrain carries the train's id before the two views (their X Y are an offset from its engine)
		const int32 V0 = C == TEXT("filmtrain") ? 5 : 4;
		FilmTrain = C == TEXT("filmtrain") ? uint32(FCString::Atoi(*A[4])) : 0;
		FilmName = Arg;
		const double Fps = FMath::Max(1.0, FCString::Atod(*A[3]));
		FilmSeconds = FMath::Max(0.05, FCString::Atod(*A[2]));
		FilmFrames = FMath::Max(1, int32(FilmSeconds * Fps));
		for (int32 k = 0; k < 8; ++k) { FilmView[k / 4][k % 4] = FCString::Atod(*A[V0 + k]); }
		FilmFrame = 0;
		FilmStep = 1.0 / Fps;
		FilmClock = 0.0;
		FilmPhase = 1;
		if (bFilmSound) { SoundMarkFor(FilmName, FilmSeconds); FilmCamera(0.0); }
		else
		{
			// tr-footage: the first still is the moment the line runs: frozen until it is taken
			FApp::SetUseFixedTimeStep(true);
			FApp::SetFixedDeltaTime(1.0e-6);
		}
	}
	else if (C == TEXT("filmend")) { if (UiFilmFrame >= 0 || FilmFrame >= 0 || FPlatformTime::Seconds() < SoundUntil) { --At; Wait = 1; } }     // tr-footage: wait for the film to end
	else if (C == TEXT("uiscale")) { Game->Settings().UiScalePct = FMath::Clamp(FCString::Atoi(*Arg), 90, 140); Game->ApplySettings(); Wait = 3; }     // tr-footage: the player's interface size (Settings, 90..140 %)
	else if (C == TEXT("filmsound")) { bFilmSound = Arg != TEXT("off"); }
	// ui-alive: the flourishes and the flights by hand (films and measuring): `cheer deed|first|town|node|age`,
	// `fly in|out GOOD COUNT tile:X,Y`, `motion on|off` (the Motion setting, not saved)
	else if (C == TEXT("cheer")) { Game->Hud().ScriptCheer(Arg); }
	else if (C == TEXT("uibusy")) { Game->Hud().ScriptBusy(FCString::Atof(*Arg)); }
	else if (C == TEXT("motion")) { Game->Settings().bUiMotion = Arg != TEXT("off"); }
	else if (C == TEXT("fly") && A.Num() >= 5)
	{
		FVector2D Tl;
		TArray<FString> Pt;
		A[4].RightChop(A[4].StartsWith(TEXT("tile:")) ? 5 : 0).ParseIntoArray(Pt, TEXT(","));
		const bool bPlace = Game->Chain().ScriptTile(A[4], Tl);
		if (!bPlace && Pt.Num() >= 2) { Tl = FVector2D(FCString::Atod(*Pt[0]), FCString::Atod(*Pt[1])); }
		if (bPlace || Pt.Num() >= 2)
		{
			const FVector Where = Wb::ToUE(Tl.X, Tl.Y, Game->GetLand() ? Game->GetLand()->SurfaceLevel(Tl.X, Tl.Y) : 0.0);
			if (Arg == TEXT("out")) { Game->Hud().FlyFromStock(FCString::Atoi(*A[2]), FCString::Atoi(*A[3]), Where); }
			else { Game->Hud().FlyToStock(FCString::Atoi(*A[2]), FCString::Atoi(*A[3]), Where); }
		}
	}
	else if (C == TEXT("filmui") && A.Num() >= 4)
	{
		if (bFilmSound) { SoundMarkFor(Arg, FCString::Atod(*A[2])); return true; }     // tr-footage: the sound pass
		// ui-alive: a film of the interface: `filmui NAME SECONDS FPS`. The game runs on a fixed step of 1/FPS and a JPG
		// is saved every frame (<out>/film/NAME_0000.jpg ...) while the script goes on: hovers, clicks and waits are
		// filmed as they happen. The camera is left alone.
		UiFilmName = Arg;
		const double Fps = FMath::Max(1.0, FCString::Atod(*A[3]));
		UiFilmFrames = FMath::Max(1, int32(FCString::Atod(*A[2]) * Fps));
		UiFilmFrame = 0;
		UiFilmStep = 1.0 / Fps;
		bUiFilmWait = false;
		FApp::SetUseFixedTimeStep(true);
		FApp::SetFixedDeltaTime(UiFilmStep);
	}
	else if (C == TEXT("shot") || C == TEXT("jshot"))
	{
		PendingShot = Arg;
		bShotJpg = C == TEXT("jshot");
		bShotPending = true;
		FScreenshotRequest::RequestScreenshot(true);
		Wait = 2;
	}
	else if (C == TEXT("mark") && Arg == TEXT("hash") && A.Num() > 2) { Hashes.Add(A[2], Game->Core().hash()); }
	else if (C == TEXT("mark") && Arg == TEXT("ui") && A.Num() > 2) { FVector2f P; if (Game->Hud().ControlAt(FName(*A[2]), P)) { UiMarks.Add(A[2], P); } else { Check(false, Raw.TrimStartAndEnd(), TEXT("no such control on screen")); } }     // s3c-track-d
	else if (C == TEXT("mark") && Arg == TEXT("train"))
	{
		TrainMarks.Reset();
		for (const wbg::Train& Tr : Game->Core().trains()) { FVector P; if (Game->GetTrains() && Game->GetTrains()->EnginePos(Tr.id, P)) { TrainMarks.Add(Tr.id, P); } }
		bTrainMark = TrainMarks.Num() > 0;
	}
	else if (C == TEXT("expect")) { Expect(A); }
	else if (C == TEXT("perf") && A.Num() > 2)
	{
		PerfName = Arg;
		PerfUntil = FPlatformTime::Seconds() + FCString::Atof(*A[2]);
		PFrame.Reset(); PGame.Reset(); PRender.Reset(); PGpu.Reset();
		// perf NAME SECONDS tour: the camera pans, zooms and turns meanwhile; build: the pointer drags track back and
		// forth over the view (a preview every frame, a build every second and a half).
		if (A.Num() > 3 && A[3] == TEXT("tour")) { TourStart = FPlatformTime::Seconds(); TourUntil = PerfUntil; }
		if (A.Num() > 3 && A[3] == TEXT("build")) { BuildStart = FPlatformTime::Seconds(); BuildUntil = PerfUntil; Game->Tools().SetTool(EWbTool::Track); }
	}
	else if (C == TEXT("open") && Arg == TEXT("waiting"))
	{
		// 1c: the first train that waits at a signal (its panel, its mark and its reason over it)
		for (const wbg::TrainInfo& T : Game->Core().train_infos()) { if (T.has_engine && !Game->Core().wait_text(T.id).empty()) { Game->OpenPanel(EWbPanel::Train, T.id); break; } }
		Wait = 2;
	}
	else if (C == TEXT("open") && A.Num() > 2)
	{
		const uint32 Id = A[2] == TEXT("guide") ? Game->Chain().Guide().Train : uint32(FCString::Atoi(*A[2]));     // step 3: open train guide (the train the guide points at)
		Game->OpenPanel(Arg == TEXT("train") ? EWbPanel::Train : Arg == TEXT("depot") ? EWbPanel::Depot : Arg == TEXT("station") ? EWbPanel::Station : EWbPanel::TrainList, Id);
		Wait = 2;
	}
	else if (C == TEXT("close")) { Game->ClosePanel(); }
	else if (C == TEXT("action") && !Arg.IsEmpty()) { Game->Action(FName(*Arg)); Wait = 2; }     // 2a ui-panels: an action id as a click would send it
	else if (C == TEXT("cmd") && Arg == TEXT("clearsignals"))
	{
		// 1c: every signal taken off (straight to the core, one command each)
		for (const wbg::SignalAt& S : Game->Core().signals()) { wbg::Cmd X; X.kind = wbg::CmdKind::RemoveSignal; X.x = S.x; X.y = S.y; X.piece = S.piece; Game->Exec(X); }
	}
	else if (C == TEXT("cmd") && A.Num() > 2)
	{
		wbg::Cmd X;
		X.id = uint32(FCString::Atoi(*A[2]));
		if (Arg == TEXT("buy") && A.Num() > 3) { X.kind = wbg::CmdKind::BuyVehicle; X.target = uint32(FCString::Atoi(*A[3])); }
		else if (Arg == TEXT("order") && A.Num() > 4) { X.kind = wbg::CmdKind::AddOrder; X.flag = A[3] == TEXT("depot"); X.target = uint32(FCString::Atoi(*A[4])); }
		// n5-sharp: cmd unorder TRAIN INDEX (an order taken off) | cmd rename STATION NAME WORDS... (the route line's proofs)
		else if (Arg == TEXT("unorder") && A.Num() > 3) { X.kind = wbg::CmdKind::RemoveOrder; X.index = FCString::Atoi(*A[3]); }
		else if (Arg == TEXT("rename") && A.Num() > 3)
		{
			TArray<FString> Words(A.GetData() + 3, A.Num() - 3);
			X.kind = wbg::CmdKind::RenameStation; X.text = TCHAR_TO_UTF8(*FString::Join(Words, TEXT(" ")));
		}
		else if (Arg == TEXT("start")) { X.kind = wbg::CmdKind::StartStopTrain; X.flag = false; }
		else if (Arg == TEXT("stop")) { X.kind = wbg::CmdKind::StartStopTrain; X.flag = true; }
		else if (Arg == TEXT("senddepot")) { X.kind = wbg::CmdKind::SendToDepot; }
		// 1c setups: cmd track X Y PIECE X1 Y1 | cmd station X Y X1 Y1 AXIS | cmd depot X Y EXIT (pieces 0 WE 1 SN 2 SW 3 SE
		// 4 NW 5 NE; axis 0 W-E, 1 S-N; exit 0 W 1 E 2 S 3 N)
		else if (Arg == TEXT("track") && A.Num() > 6) { X.kind = wbg::CmdKind::BuildTrack; X.x = FCString::Atoi(*A[2]); X.y = FCString::Atoi(*A[3]); X.piece = uint8(FCString::Atoi(*A[4])); X.x1 = FCString::Atoi(*A[5]); X.y1 = FCString::Atoi(*A[6]); X.id = 0; }
		else if (Arg == TEXT("station") && A.Num() > 6) { X.kind = wbg::CmdKind::BuildStation; X.x = FCString::Atoi(*A[2]); X.y = FCString::Atoi(*A[3]); X.x1 = FCString::Atoi(*A[4]); X.y1 = FCString::Atoi(*A[5]); X.dir = uint8(FCString::Atoi(*A[6])); X.id = 0; }
		else if (Arg == TEXT("train") && A.Num() > 4) { X.kind = wbg::CmdKind::PlaceTrain; X.x = FCString::Atoi(*A[2]); X.y = FCString::Atoi(*A[3]); X.piece = uint8(FCString::Atoi(*A[4])); X.reverse = A.Num() > 5 && A[5] == TEXT("rev"); X.id = 0; }
		else if (Arg == TEXT("depot") && A.Num() > 4) { X.kind = wbg::CmdKind::BuildDepot; X.x = FCString::Atoi(*A[2]); X.y = FCString::Atoi(*A[3]); X.dir = uint8(FCString::Atoi(*A[4])); X.id = 0; }
		// 1c: cmd signal X Y PIECE DIR KIND (DIR 0 along, 1 against, 2 both) | cmd signals X Y X1 Y1 PIECE DIR KIND EVERY | cmd suggest X Y
		else if (Arg == TEXT("signal") && A.Num() > 6) { X.kind = wbg::CmdKind::BuildSignal; X.x = X.x1 = FCString::Atoi(*A[2]); X.y = X.y1 = FCString::Atoi(*A[3]); X.piece = uint8(FCString::Atoi(*A[4])); X.dir = uint8(FCString::Atoi(*A[5])); X.sig_kind = uint8(FCString::Atoi(*A[6])); X.id = 0; }
		else if (Arg == TEXT("signals") && A.Num() > 9) { X.kind = wbg::CmdKind::BuildSignals; X.x = FCString::Atoi(*A[2]); X.y = FCString::Atoi(*A[3]); X.x1 = FCString::Atoi(*A[4]); X.y1 = FCString::Atoi(*A[5]); X.piece = uint8(FCString::Atoi(*A[6])); X.dir = uint8(FCString::Atoi(*A[7])); X.sig_kind = uint8(FCString::Atoi(*A[8])); X.index = FCString::Atoi(*A[9]); X.id = 0; }
		else if (Arg == TEXT("suggest") && A.Num() > 3) { X.kind = wbg::CmdKind::PlaceSuggested; X.x = FCString::Atoi(*A[2]); X.y = FCString::Atoi(*A[3]); X.id = 0; }
		else { UE_LOG(LogWb, Warning, TEXT("LogWb: script: bad cmd '%s'"), *Raw); return true; }
		const wbg::Result R = Game->Exec(X);
		Game->Tools().LastExec = R; Game->Tools().bLastExecOk = R.ok;
		if (!R.ok) { UE_LOG(LogWb, Warning, TEXT("LogWb: script cmd refused: %s"), UTF8_TO_TCHAR(R.text.c_str())); }
	}
	else if (C == TEXT("until") && A.Num() == 4 && (Arg == TEXT("crash") || Arg == TEXT("wait") || Arg == TEXT("go") || Arg == TEXT("anywait")))
	{
		UntilWhat = Arg;
		UntilTrain = uint32(FCString::Atoi(*A[2]));
		UntilEnd = FPlatformTime::Seconds() + FCString::Atof(*A[3]);
	}
	else if (C == TEXT("until") && A.Num() > 4)
	{
		UntilWhat = Arg;
		UntilTrain = uint32(FCString::Atoi(*A[2]));
		UntilKey = A[3];
		UntilN = FCString::Atoi(*A[3]);
		UntilEnd = FPlatformTime::Seconds() + FCString::Atof(*A[4]);
	}
	else if (C == TEXT("animstep")) { AWbBuildFx::FixedStep = FCString::Atof(*Arg); }
	else if (C == TEXT("tour")) { TourStart = FPlatformTime::Seconds(); TourUntil = TourStart + FCString::Atof(*Arg); }
	else if (C == TEXT("preset")) { Game->Settings().Preset = FMath::Clamp(FCString::Atoi(*Arg), 0, 3); Game->ApplySettings(); Wait = 30; }
	else if (C == TEXT("grid")) { Game->SetGrid(Arg != TEXT("off")); }
	// 1c: the signal tool's kind and mode, the handbook
	// fakesig X Y PIECE KIND back|fwd red|green | fakesig green|red | fakesig clear: signals drawn without the core (looks)
	else if (C == TEXT("fakesig") && Game->GetSignals())
	{
		if (Arg == TEXT("green") || Arg == TEXT("red")) { Game->GetSignals()->SetFakeAspect(Arg == TEXT("green")); }
		else if (Arg == TEXT("clear")) { Game->GetSignals()->ClearFake(); }
		else if (A.Num() > 6) { Game->GetSignals()->AddFake(FCString::Atoi(*A[1]), FCString::Atoi(*A[2]), uint8(FCString::Atoi(*A[3])), uint8(FCString::Atoi(*A[4])), A[5] == TEXT("back"), A[6] == TEXT("green")); }
	}
	else if (C == TEXT("lang")) { Game->Settings().Language = Arg; Game->ApplySettings(); Wait = 3; }     // 1c: the language straight away (en, nl)
	else if (C == TEXT("sigkind")) { Game->Tools().SignalAction(TEXT("sig_kind_") + Arg); }
	else if (C == TEXT("suggest")) { if (Game->Tools().GetTool() != EWbTool::Signal) { Game->Tools().SetTool(EWbTool::Signal); } Game->Tools().bSuggest = Arg != TEXT("off"); Game->Tools().Invalidate(); }
	else if (C == TEXT("hud")) { Game->Hud().bHidden = Arg == TEXT("off"); }
	else if (C == TEXT("console")) { if (GEngine) { GEngine->Exec(Game->GetWorld(), *Raw.TrimStartAndEnd().Mid(8)); } }
	else if (C == TEXT("fps") && Arg == TEXT("free")) { if (GEngine) { GEngine->bSmoothFrameRate = false; GEngine->Exec(Game->GetWorld(), TEXT("t.MaxFPS 0")); GEngine->Exec(Game->GetWorld(), TEXT("r.VSync 0")); } }
	// s3b-sharp: real-time frames as the player sees them (WbFrameGrab.h): `grab NAME FRAMES W H`, `grabend` waits (60 s
	// at most) until they are written; `camtrain ID YAW TILES` puts the camera over a train's engine
	else if (C == TEXT("grab") && A.Num() >= 5) { FWbFrameGrab::Get().Start(Arg, FCString::Atoi(*A[2]), FIntPoint(FCString::Atoi(*A[3]), FCString::Atoi(*A[4]))); GrabSince = FPlatformTime::Seconds(); }
	else if (C == TEXT("grabend"))
	{
		if (FWbFrameGrab::IfAny() && FWbFrameGrab::IfAny()->IsBusy() && FPlatformTime::Seconds() - GrabSince < 60.0) { --At; Wait = 1; }
		else if (FWbFrameGrab::IfAny() && FWbFrameGrab::IfAny()->IsBusy()) { Check(false, TEXT("grabend"), TEXT("the grab did not finish in 60 s")); }
	}
	else if (C == TEXT("campan") && A.Num() >= 3) { PanTilesS = FVector2D(FCString::Atod(*A[1]), FCString::Atod(*A[2])); }     // tiles a second; campan 0 0 stops
	else if (C == TEXT("camtrain") && A.Num() >= 4 && Game->GetRig() && Game->GetTrains())
	{
		FVector P;
		if (Game->GetTrains()->EnginePos(uint32(FCString::Atoi(*Arg)), P)) { Game->GetRig()->Place(FVector2D(P.X / Wb::TileUU, -P.Y / Wb::TileUU), FCString::Atod(*A[2]), FCString::Atod(*A[3])); Wait = 2; }
		else { Check(false, Raw.TrimStartAndEnd(), TEXT("no such train drawn")); }
	}
	else if (C == TEXT("log")) { UE_LOG(LogWb, Display, TEXT("LogWb: script: %s"), *Raw.TrimStartAndEnd().Mid(4)); }
	else if (C == TEXT("quit")) { Finish(); return false; }
	else if (C == TEXT("bail")) { if (Failed > 0) { Log.Add(FString::Printf(TEXT("bail at line %d: %d failed so far"), LineNo, Failed)); Finish(); return false; } }     // 2a: stop early once something failed
	else if (FString ChainErr; Game->Chain().ScriptRun(A, ChainErr)) { if (!ChainErr.IsEmpty()) { Check(false, Raw.TrimStartAndEnd(), ChainErr); } Wait = FMath::Max(Wait, 2); }     // 2a
	else { UE_LOG(LogWb, Warning, TEXT("LogWb: script: unknown command '%s'"), *Raw); }
	return true;
}

void FWbScript::PerfFrame()
{
	PFrame.Add(float(FApp::GetDeltaTime() * 1000.0));
	PGame.Add(FPlatformTime::ToMilliseconds(GGameThreadTime));
	PRender.Add(FPlatformTime::ToMilliseconds(GRenderThreadTime));
	PGpu.Add(FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles(0)));
	if (FPlatformTime::Seconds() < PerfUntil) { return; }
	auto Stats = [](TArray<float> V, const TCHAR* Name)
	{
		if (V.Num() == 0) { return FString::Printf(TEXT("\"%s\":null"), Name); }
		V.Sort();
		double Sum = 0.0;
		for (float X : V) { Sum += X; }
		auto Pct = [&V](float P) { return V[FMath::Clamp(int32(V.Num() * P), 0, V.Num() - 1)]; };
		return FString::Printf(TEXT("\"%s\":{\"avg\":%.2f,\"p50\":%.2f,\"p95\":%.2f,\"p99\":%.2f,\"max\":%.2f}"), Name, Sum / V.Num(), Pct(0.5f), Pct(0.95f), Pct(0.99f), V.Last());
	};
	double Sum = 0.0;
	for (float X : PFrame) { Sum += X; }
	const double AvgFps = PFrame.Num() ? 1000.0 * PFrame.Num() / FMath::Max(Sum, 1.0) : 0.0;
	TArray<float> Sorted = PFrame; Sorted.Sort();
	const double Low1 = Sorted.Num() ? 1000.0 / FMath::Max(Sorted[FMath::Clamp(int32(Sorted.Num() * 0.99f), 0, Sorted.Num() - 1)], 0.01f) : 0.0;
	const FString Row = FString::Printf(TEXT("{\"name\":\"%s\",\"frames\":%d,\"fps_avg\":%.1f,\"fps_1pct_low\":%.1f,\"view\":[%.0f,%.0f],%s,%s,%s,%s}"),
		*PerfName, PFrame.Num(), AvgFps, Low1, Game->ViewSize.X, Game->ViewSize.Y, *Stats(PFrame, TEXT("frame_ms")), *Stats(PGame, TEXT("game_ms")), *Stats(PRender, TEXT("render_ms")), *Stats(PGpu, TEXT("gpu_ms")));
	PerfRows.Add(Row);
	UE_LOG(LogWb, Display, TEXT("LogWb: perf %s: %.1f fps average, %.1f fps 1%% low over %d frames at %.0f x %.0f"), *PerfName, AvgFps, Low1, PFrame.Num(), Game->ViewSize.X, Game->ViewSize.Y);
	PerfName.Reset();
}

void FWbScript::Tick(float Dt)
{
	if (!bActive) { return; }
	++Frames;
	for (auto It = Holds.CreateIterator(); It; ++It) { if (--It.Value() <= 0) { It.RemoveCurrent(); } }
	if (!PerfName.IsEmpty()) { PerfFrame(); }
	// ui-alive: a film of the interface (filmui): a still every frame while the script's lines go on below
	if (UiFilmFrame >= 0)
	{
		// Every still is exactly one step of 1/FPS: after a still is asked for, frames pass no time (and no script
		// line runs) until it has arrived; then one step passes and the next still is taken. So the film shows every
		// step of the motion, however long a still takes to save.
		if (bUiFilmWait)
		{
			if (bShotPending) { return; }
			bUiFilmWait = false;
			FApp::SetFixedDeltaTime(UiFilmStep);
			return;
		}
		if (UiFilmFrame >= UiFilmFrames)
		{
			UiFilmFrame = -1;
			FApp::SetUseFixedTimeStep(false);
			UE_LOG(LogWb, Display, TEXT("LogWb: filmui %s: %d frames"), *UiFilmName, UiFilmFrames);
		}
		else if (!bShotPending)
		{
			PendingShot = FString::Printf(TEXT("%s_%04d"), *UiFilmName, UiFilmFrame);
			bShotJpg = true;
			bShotPending = true;
			bUiFilmShot = true;
			FScreenshotRequest::RequestScreenshot(true);
			++UiFilmFrame;
			bUiFilmWait = true;
			FApp::SetFixedDeltaTime(1.0e-6);
		}
	}
	// film (look-c), filmtrain (tr-footage): one still a step, the camera eased along its path. tr-footage: every still is
	// exactly one step of 1/FPS (it was a step a rendered frame, and a still can take more than one frame to arrive, so
	// the world ran ahead of the camera unevenly): a frame passes the step, the next ones are frozen while the camera is
	// placed and the still taken, then the next step.
	if (FilmFrame >= 0)
	{
		if (bFilmSound)
		{
			// the sound pass: real time, no stills, the same path by the game's own clock
			FilmClock += Dt;
			if (FilmClock >= FilmSeconds) { FilmFrame = -1; UE_LOG(LogWb, Display, TEXT("LogWb: film %s (sound pass): %.2f s"), *FilmName, FilmClock); }
			else { FilmCamera(FilmClock / FilmSeconds); }
			return;
		}
		if (FilmPhase == 0) { FApp::SetFixedDeltaTime(FilmStep); FilmPhase = 1; return; }
		if (FilmPhase == 1) { FApp::SetFixedDeltaTime(1.0e-6); FilmPhase = 2; return; }
		if (FilmPhase == 3) { if (!bShotPending) { FilmPhase = 0; } return; }
		if (FilmFrame >= FilmFrames)
		{
			FilmFrame = -1;
			FApp::SetUseFixedTimeStep(false);
			UE_LOG(LogWb, Display, TEXT("LogWb: film %s: %d frames"), *FilmName, FilmFrames);
		}
		else
		{
			FilmCamera(double(FilmFrame) / FMath::Max(1, FilmFrames - 1));
			PendingShot = FString::Printf(TEXT("%s_%04d"), *FilmName, FilmFrame);
			bShotJpg = true;
			bShotPending = true;
			FScreenshotRequest::RequestScreenshot(true);
			++FilmFrame;
			FilmPhase = 3;
		}
		return;
	}
	// s3b-sharp: campan, an even pan of the view (a standing train moved over the screen by the camera, as a moving one is)
	if (!PanTilesS.IsZero() && Game->GetRig())
	{
		AWbCameraRig* Rig = Game->GetRig();
		const FVector F = Rig->GetView().Focus;
		Rig->Place(FVector2D(F.X / Wb::TileUU, -F.Y / Wb::TileUU) + PanTilesS * Dt, Rig->GetView().Yaw, Rig->TilesAcross());
	}
	if (TourUntil > 0.0)
	{
		const double T = FPlatformTime::Seconds() - TourStart;
		if (FPlatformTime::Seconds() >= TourUntil) { TourUntil = 0.0; }
		else if (AWbCameraRig* Rig = Game->GetRig())
		{
			// Pans in a slow loop, zooms in and out every 1.5 s, turns every 4 s.
			Rig->PanKeys(FVector2D(FMath::Cos(T * 0.7), FMath::Sin(T * 0.45)), Dt);
			static int32 LastZoom = -1, LastTurn = -1;
			const int32 Zs = int32(T / 1.5), Ts = int32(T / 4.0);
			if (Zs != LastZoom) { LastZoom = Zs; Rig->ZoomAt((Zs % 4 < 2) ? -3.0f : 3.0f, Game->ViewSize * 0.5f); }
			if (Ts != LastTurn) { LastTurn = Ts; Rig->TurnStep(1); }
		}
	}
	if (BuildUntil > 0.0)
	{
		const double T = FPlatformTime::Seconds() - BuildStart;
		const int32 Cycle = int32(T / 1.5);
		const double F = FMath::Fmod(T, 1.5) / 1.5;
		const FVector2f Vs = Game->ViewSize;
		const float Y = Vs.Y * (0.3f + 0.08f * (Cycle % 6));
		Game->Pointer = FVector2f(Vs.X * (0.25f + 0.5f * float(F)), Y);
		Game->bPointerIn = true;
		if (Cycle != BuildCycle) { if (BuildCycle >= 0) { Send(2, 0, false); } BuildCycle = Cycle; Send(0, -1, false); Send(1, 0, false); }
		else { Send(0, -1, false); }
		if (FPlatformTime::Seconds() >= BuildUntil) { Send(2, 0, false); BuildUntil = 0.0; BuildCycle = -1; }
	}
	if (DragFrame >= 0)
	{
		// The drag: press at the start, glide (the world moves under a still camera), let go at the end.
		float A = float(DragFrame) / float(DragFrames);
		if (bDragEase) { A = FMath::SmoothStep(0.0f, 1.0f, FMath::Min(A, 1.0f)); }     // tr-footage
		const FVector2D P = FMath::Lerp(DragFrom, DragTo, FMath::Min(A, 1.0f));
		FVector2f Px;
		if (Place(FString::Printf(TEXT("tile:%f,%f"), P.X, P.Y), Px)) { Game->Pointer = Px; Game->bPointerIn = true; }
		if (DragFrame == 0) { Send(0, -1, bDragCtrl); Send(1, 0, bDragCtrl); }
		else if (DragFrame >= DragFrames) { Send(0, -1, bDragCtrl); Send(2, 0, bDragCtrl); Game->bCtrlHeld = false; DragFrame = -1; return; }
		else { Send(0, -1, bDragCtrl); }
		++DragFrame;
		return;
	}
	if (GlideFrame >= 0)
	{
		// tr-footage: xglide, a frame of the pointer's eased move (the script waits for it with Wait)
		const float U = FMath::SmoothStep(0.0f, 1.0f, float(GlideFrame + 1) / float(GlideFrames));
		Game->Pointer = FMath::Lerp(GlideFrom, GlideTo, U);
		Game->bPointerIn = true;
		Send(0, -1, Game->bCtrlHeld);
		if (++GlideFrame >= GlideFrames) { GlideFrame = -1; }
	}
	if ((bShotPending && !bUiFilmShot) || !PerfName.IsEmpty() || TourUntil > 0.0 || BuildUntil > 0.0) { return; }     // ui-alive: filmui's own still does not hold the script
	if (Wait > 0) { --Wait; return; }
	if (!UntilWhat.IsEmpty())
	{
		const bool bMet = UntilMet();
		if (!bMet && FPlatformTime::Seconds() < UntilEnd) { return; }
		Check(bMet, FString::Printf(TEXT("until %s %u %s"), *UntilWhat, UntilTrain, *UntilKey), bMet ? TEXT("reached") : Game->TrainStatusText(Game->Core().train(UntilTrain)) + FString::Printf(TEXT(", %u stops"), Game->Core().train(UntilTrain).stops));
		UntilWhat.Reset();
	}
	if (WaitUntil > 0.0) { if (FPlatformTime::Seconds() < WaitUntil) { return; } WaitUntil = 0.0; }
	while (At < Lines.Num())
	{
		LineNo = At + 1;
		const FString L = Lines[At++];
		if (!Run(L)) { return; }
		if (Wait > 0 || WaitUntil > 0.0 || (bShotPending && !bUiFilmShot) || !PerfName.IsEmpty() || DragFrame >= 0 || TourUntil > 0.0 || !UntilWhat.IsEmpty() || FilmFrame >= 0) { return; }
	}
	Finish();
}

void FWbScript::SoundMarkFor(const FString& Name, double Seconds)
{
	++SoundMark;
	FWbTune::Get().Set(TEXT("audio.mark"), FString::FromInt(SoundMark));
	SoundUntil = FPlatformTime::Seconds() + Seconds;
	UE_LOG(LogWb, Display, TEXT("LogWb: sound mark %d %s %.2f"), SoundMark, *Name, Seconds);
}

void FWbScript::FilmCamera(double T)
{
	// tr-footage: the view at the film's fraction T, eased in and out (the zoom in log space); filmtrain: around the
	// engine as it is drawn this frame
	AWbCameraRig* Rig = Game->GetRig();
	if (!Rig) { return; }
	const double U = FMath::SmoothStep(0.0, 1.0, FMath::Clamp(T, 0.0, 1.0));
	auto L = [&](int32 k) { return FMath::Lerp(FilmView[0][k], FilmView[1][k], U); };
	FVector2D Mid(L(0), L(1));
	if (FilmTrain)
	{
		FVector P;
		if (!Game->GetTrains() || !Game->GetTrains()->EnginePos(FilmTrain, P)) { return; }
		Mid += FVector2D(P.X / Wb::TileUU, -P.Y / Wb::TileUU);
	}
	Rig->Place(Mid, L(2), FMath::Exp(FMath::Lerp(FMath::Loge(FilmView[0][3]), FMath::Loge(FilmView[1][3]), U)));
}

bool FWbScript::UntilMet() const
{
	static const TCHAR* Keys[] = { TEXT("train_no_orders"), TEXT("train_heading"), TEXT("train_standing"), TEXT("train_stopped"), TEXT("train_in_depot"), TEXT("train_no_way"), TEXT("train_heading_depot"), TEXT("train_no_way_depot") };
	// 1c: until crash N SEC (crashes seen reach N), until wait TRAIN SEC (the train waits at a signal), until go TRAIN SEC
	{ bool bMet = false; if (Game->Chain().ScriptUntil(UntilWhat, UntilTrain, UntilN, bMet)) { return bMet; } }     // 2a: stock, load, unload, waiting, node, camplogs
	if (UntilWhat == TEXT("crash")) { return Game->GetSignals() && Game->GetSignals()->CrashesSeen() >= int32(UntilTrain); }
	if (UntilWhat == TEXT("wait")) { return !Game->Core().wait_text(UntilTrain).empty(); }
	if (UntilWhat == TEXT("go")) { return Game->Core().wait_text(UntilTrain).empty(); }
	if (UntilWhat == TEXT("at"))     // tr-footage: until at TRAIN X,Y,R SEC: the engine (as drawn) within R tiles of X Y
	{
		TArray<FString> P;
		UntilKey.ParseIntoArray(P, TEXT(","));
		FVector E;
		if (P.Num() < 3 || !Game->GetTrains() || !Game->GetTrains()->EnginePos(UntilTrain, E)) { return false; }
		return FVector2D(E.X / Wb::TileUU - FCString::Atod(*P[0]), -E.Y / Wb::TileUU - FCString::Atod(*P[1])).Size() <= FCString::Atod(*P[2]);
	}
	if (UntilWhat == TEXT("anywait")) { for (const wbg::TrainInfo& T : Game->Core().train_infos()) { if (!Game->Core().wait_text(T.id).empty()) { return true; } } return false; }
	const wbg::TrainInfo T = Game->Core().train(UntilTrain);
	if (!T.id) { return false; }
	if (UntilWhat == TEXT("stops")) { return int32(T.stops) >= UntilN; }
	return UntilKey == Keys[FMath::Clamp(int32(T.status), 0, 7)];
}

bool FWbScript::OnShot(int32 Width, int32 Height, const TArray<FColor>& Pixels)
{
	if (!bShotPending) { return false; }
	bShotPending = false;
	TArray<FColor> Opaque(Pixels);
	for (FColor& Cl : Opaque) { Cl.A = 255; }
	TArray64<uint8> Data;
	const int32 FilmQ = CVarWbFilmQuality.GetValueOnGameThread();     // tr-footage
	const bool bFilmStill = FilmFrame >= 0 || bUiFilmShot;
	if (bShotJpg) { FImageUtils::CompressImage(Data, TEXT("jpg"), FImageView(Opaque.GetData(), Width, Height), bFilmStill && FilmQ > 0 ? FilmQ : 88); }
	else { FImageUtils::PNGCompressImageArray(Width, Height, TArrayView64<const FColor>(Opaque.GetData(), Opaque.Num()), Data); }
	// a film's frames go to <out>/film (run.sh fetches <out>/ui only)
	const bool bFilm = FilmFrame >= 0 || bUiFilmShot;     // ui-alive: filmui's frames too
	bUiFilmShot = false;
	const FString File = Wb::OutDir() / (bFilm ? TEXT("film") : TEXT("ui")) / (PendingShot + (bShotJpg ? TEXT(".jpg") : TEXT(".png")));
	FFileHelper::SaveArrayToFile(Data, *File);
	if (!bFilm) { UE_LOG(LogWb, Display, TEXT("LogWb: still %s (%d x %d), animation clock %.3f s"), *File, Width, Height, AWbBuildFx::Clock); }
	return true;
}

void FWbScript::Finish()
{
	if (!bActive) { return; }
	bActive = false;
	FFileHelper::SaveStringToFile(TEXT("[\n") + FString::Join(PerfRows, TEXT(",\n")) + TEXT("\n]\n"), *(Wb::OutDir() / TEXT("ui") / TEXT("perf.json")));
	Log.Add(FString::Printf(TEXT("%d checks, %d failed"), Log.Num(), Failed));
	FFileHelper::SaveStringToFile(FString::Join(Log, TEXT("\n")) + TEXT("\n"), *(Wb::OutDir() / TEXT("ui") / TEXT("expect.txt")));
	const TArray<FName> Stand = Game->Assets().StandInNames();
	FString StandList;
	for (const FName& N : Stand) { StandList += N.ToString() + TEXT("\n"); }
	FFileHelper::SaveStringToFile(StandList, *(Wb::OutDir() / TEXT("ui") / TEXT("standins.txt")));
	UE_LOG(LogWb, Display, TEXT("LogWb: script finished: %s"), *Log.Last());
	FPlatformMisc::RequestExit(false);
}
