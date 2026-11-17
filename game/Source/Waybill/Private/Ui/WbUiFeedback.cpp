// feedback (F8, Shift+F8): a note from a playtest.
//
// F8 takes the picture as seen (with the interface) and one without it, stops the game and opens a note over the frozen
// frame: drag to mark a part of the screen (a numbered box), right-click a box to remove it, type a note for each box and
// one for the whole; Enter saves, Escape throws it away. Shift+F8 saves the same files at once, without a note.
// One folder per note under Saved/Feedback/<yyyy-mm-dd_hh-mm-ss>/: shot.png, shot_clean.png, shot_marked.png, notes.md,
// debug.json (build, map, date, camera and a shot line for tools/rail/run.sh, what is under each box, frame times,
// graphics settings, tool, windows) and game.wbsave (the running game, for -load=). tools/feedback/pull.sh fetches them.

#include "Ui/WbUiSubsystem.h"
#include "Ui/WbUi.h"
#include "WbCamera.h"
#include "WbCommon.h"
#include "WbGameMode.h"
#include "WbSimBridge.h"
#include "WbTerrain.h"
#include "Async/Async.h"
#include "DynamicRHI.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformProcess.h"
#include "ImageUtils.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

namespace
{
	const FWbCol FbBox = FWbCol::Hex(0xFF2E63);       // the boxes: a clear red-pink that no world colour is
	const FWbCol FbBoxFocus = FWbCol::Hex(0xFFD23F);  // the box being typed into

	FString FbQ(const FString& S)
	{
		FString O = TEXT("\"");
		for (TCHAR C : S)
		{
			if (C == TEXT('"')) { O += TEXT("\\\""); }
			else if (C == TEXT('\\')) { O += TEXT("\\\\"); }
			else if (C == TEXT('\n')) { O += TEXT("\\n"); }
			else if (C < 32) { O += TEXT(" "); }
			else { O.AppendChar(C); }
		}
		return O + TEXT("\"");
	}

	FWbRect FbRect(const FWbFeedbackBox& B) { return FWbRect(FMath::Min(B.A.X, B.B.X), FMath::Min(B.A.Y, B.B.Y), FMath::Abs(B.B.X - B.A.X), FMath::Abs(B.B.Y - B.A.Y)); }

	bool FbSavePng(const FString& File, int32 W, int32 H, const TArray<FColor>& Px)
	{
		// perf (night 5): encoded and written on a worker (a 3440 x 1440 PNG held the game about 0.45 s, three a note)
		TSharedRef<TArray<FColor>, ESPMode::ThreadSafe> Opaque = MakeShared<TArray<FColor>, ESPMode::ThreadSafe>(Px);
		Async(EAsyncExecution::ThreadPool, [File, W, H, Opaque]()
		{
			for (FColor& C : *Opaque) { C.A = 255; }
			TArray64<uint8> Data;
			FImageUtils::PNGCompressImageArray(W, H, TArrayView64<const FColor>(Opaque->GetData(), Opaque->Num()), Data);
			FFileHelper::SaveArrayToFile(Data, *File);
		});
		return true;
	}
}

// ------------------------------------------------------------------------------------------------ input

bool UWbUiSubsystem::FeedbackKey(const FKey& Key, bool bShift, bool bCtrl, bool bAlt, uint32 CharCode)
{
	if (!Ui) { return false; }
	if (Fb.Stage == 0)
	{
		if (!Ui->KeyIs(Key, TEXT("game.feedback")) || bCtrl || bAlt) { return false; }
		StartFeedback(bShift);
		return true;
	}
	if (Fb.Stage != 3) { return true; }      // shots on the way: no key does anything until the note is up
	if (Key == EKeys::Escape) { FinishFeedback(false); return true; }
	if (Key == EKeys::Enter && !bShift) { FinishFeedback(true); return true; }
	if (Key == EKeys::Tab)
	{
		// Tab: the next note (the general note, then the boxes in order); Shift+Tab back
		const int32 N = Fb.Boxes.Num() + 1;
		Fb.Focus = ((Fb.Focus + 1 + (bShift ? N - 1 : 1)) % N) - 1;
		return true;
	}
	if (Key == EKeys::BackSpace)
	{
		FString& T = Fb.Boxes.IsValidIndex(Fb.Focus) ? Fb.Boxes[Fb.Focus].Note : Fb.General;
		if (bCtrl) { T.Reset(); } else if (T.Len() > 0) { T.LeftChopInline(1); }
		return true;
	}
	if (Key == EKeys::Delete && Fb.Boxes.IsValidIndex(Fb.Focus)) { Fb.Boxes.RemoveAt(Fb.Focus); Fb.Focus = Fb.Boxes.Num() - 1; return true; }
	// Every other key is the note's. Typing arrives as characters (FeedbackChar, the root widget has the keyboard); should
	// none come (the focus went elsewhere), the key's own character is typed on the next tick instead.
	if (!bCtrl && !bAlt && CharCode >= 32 && CharCode < 127)
	{
		TCHAR Ch = TCHAR(CharCode);
		if (FChar::IsAlpha(Ch)) { Ch = bShift ? FChar::ToUpper(Ch) : FChar::ToLower(Ch); }
		else if (bShift && FChar::IsDigit(Ch)) { Ch = TEXT(")!@#$%^&*(")[Ch - TEXT('0')]; }
		Fb.KeyChar = Ch;
	}
	return true;
}

bool UWbUiSubsystem::FeedbackChar(TCHAR Char)
{
	if (Fb.Stage == 0) { return false; }
	Fb.bCharsCome = true; Fb.KeyChar = 0;
	if (Fb.Stage != 3 || Char < 32 || Char == 127) { return true; }
	FString& T = Fb.Boxes.IsValidIndex(Fb.Focus) ? Fb.Boxes[Fb.Focus].Note : Fb.General;
	if (T.Len() < 2000) { T.AppendChar(Char); }
	return true;
}

bool UWbUiSubsystem::FeedbackMouse(int32 Kind, int32 Button, const FVector2f& DevicePx)
{
	if (Fb.Stage == 0 || !Ui) { return false; }
	Fb.Pointer = DevicePx;
	if (Fb.Stage != 3) { return true; }
	const FVector2f Ref = DevicePx / FMath::Max(Ui->Scale, 0.01f);
	if (Kind == 0) { if (Fb.bDrag) { Fb.DragB = DevicePx; } return true; }
	if (Kind == 1 && Button == 0)
	{
		if (Fb.SaveRect.Contains(Ref)) { FinishFeedback(true); return true; }
		if (Fb.CancelRect.Contains(Ref)) { FinishFeedback(false); return true; }
		for (int32 i = 0; i < Fb.FieldRects.Num(); ++i) { if (Fb.FieldRects[i].Contains(Ref)) { Fb.Focus = i - 1; return true; } }
		if (Fb.PanelRect.Contains(Ref)) { return true; }
		Fb.bDrag = true; Fb.DragA = Fb.DragB = DevicePx;
		return true;
	}
	if (Kind == 2 && Button == 0 && Fb.bDrag)
	{
		Fb.bDrag = false;
		Fb.DragB = DevicePx;
		FWbFeedbackBox B; B.A = Fb.DragA; B.B = Fb.DragB;
		const FWbRect R = FbRect(B);
		if (R.W >= 6.0f && R.H >= 6.0f) { Fb.Boxes.Add(B); Fb.Focus = Fb.Boxes.Num() - 1; return true; }
		// A click, not a drag: the smallest box under it takes the typing.
		int32 Best = -1; float BestA = TNumericLimits<float>::Max();
		for (int32 i = 0; i < Fb.Boxes.Num(); ++i) { const FWbRect Bi = FbRect(Fb.Boxes[i]); if (Bi.Contains(DevicePx) && Bi.W * Bi.H < BestA) { Best = i; BestA = Bi.W * Bi.H; } }
		if (Best >= 0) { Fb.Focus = Best; }
		return true;
	}
	if (Kind == 1 && Button == 1)
	{
		// Right-click: the smallest box under the pointer goes.
		int32 Best = -1; float BestA = TNumericLimits<float>::Max();
		for (int32 i = 0; i < Fb.Boxes.Num(); ++i) { const FWbRect Bi = FbRect(Fb.Boxes[i]); if (Bi.Contains(DevicePx) && Bi.W * Bi.H < BestA) { Best = i; BestA = Bi.W * Bi.H; } }
		if (Best >= 0) { Fb.Boxes.RemoveAt(Best); Fb.Focus = Fb.Focus == Best ? -1 : Fb.Focus > Best ? Fb.Focus - 1 : Fb.Focus; }
		return true;
	}
	return true;
}

// ------------------------------------------------------------------------------------------------ the flow

void UWbUiSubsystem::StartFeedback(bool bQuick)
{
	Fb.Boxes.Reset(); Fb.General.Reset(); Fb.Focus = -1; Fb.bDrag = false; Fb.KeyChar = 0; Fb.bCharsCome = false;
	Fb.bQuick = bQuick;
	Fb.Name = FDateTime::Now().ToString(TEXT("%Y-%m-%d_%H-%M-%S"));
	Fb.Dir = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Feedback") / Fb.Name);
	IFileManager::Get().MakeDirectory(*Fb.Dir, true);
	Fb.Context = FeedbackContext();       // the moment F8 was pressed: camera, frame times, settings
	Fb.ShotW = Fb.ShotH = 0;
	Fb.PrevSpeed = Ui->Model.Clock.Speed;
	if (!bQuick && Mode == 2 && !Ui->bStartScreen) { Ui->SetSpeed(0); }    // the game stands still under the note
	Fb.Stage = 1;
	Fb.Wait = 0;
	UE_LOG(LogWb, Display, TEXT("LogWb: feedback: %s note to %s"), bQuick ? TEXT("quick") : TEXT("a"), *Fb.Dir);
}

void UWbUiSubsystem::TickFeedback()
{
	// The last frames' times, always (a quick shot is usually about a stutter that just happened).
	if (Fb.FrameMs.Num() < 600) { Fb.FrameMs.Add(float(FApp::GetDeltaTime() * 1000.0)); }
	else { Fb.FrameMs[Fb.FrameAt] = float(FApp::GetDeltaTime() * 1000.0); }
	Fb.FrameAt = (Fb.FrameAt + 1) % 600;
	if (Fb.Stage == 0) { return; }
	if (Fb.KeyChar != 0) { const TCHAR Ch = Fb.KeyChar; Fb.KeyChar = 0; if (!Fb.bCharsCome) { FeedbackChar(Ch); Fb.bCharsCome = false; } }
	if (Fb.Wait > 0) { --Fb.Wait; return; }
	if (Fb.Wait == -1 && ++Fb.Waited > 240)
	{
		// A shot that never came (it should not happen): go on without that picture rather than hold the game.
		UE_LOG(LogWb, Warning, TEXT("LogWb: feedback: screenshot %d never arrived, going on without it"), Fb.Stage);
		Fb.Wait = 0; Fb.Waited = 0;
		if (Fb.Stage == 1) { Fb.Stage = 2; }
		else if (Fb.Stage == 2) { if (Fb.bQuick) { Fb.Stage = 0; FinishFeedback(true); } else { Fb.Stage = 3; if (Root.IsValid()) { FSlateApplication::Get().SetKeyboardFocus(Root, EFocusCause::SetDirectly); } } }
		else if (Fb.Stage == 4) { Fb.Stage = 0; FinishFeedback(true); }
		return;
	}
	// A shot is asked only when no other is on the way (a script's, a saved game's picture).
	if (bShotPending || bThumbPending) { return; }
	if (Fb.Wait != 0) { return; }
	if (Fb.Stage == 1 || Fb.Stage == 4) { FScreenshotRequest::RequestScreenshot(true); Fb.Wait = -1; Fb.Waited = 0; }
	else if (Fb.Stage == 2) { FScreenshotRequest::RequestScreenshot(false); Fb.Wait = -1; Fb.Waited = 0; }
}

bool UWbUiSubsystem::FeedbackShot(int32 Width, int32 Height, const TArray<FColor>& Pixels)
{
	if (Fb.Wait != -1 || (Fb.Stage != 1 && Fb.Stage != 2 && Fb.Stage != 4)) { return false; }
	Fb.Wait = 0;
	if (Fb.Stage == 1)
	{
		Fb.ShotW = Width; Fb.ShotH = Height;
		FbSavePng(Fb.Dir / TEXT("shot.png"), Width, Height, Pixels);
		Fb.Stage = 2;
	}
	else if (Fb.Stage == 2)
	{
		FbSavePng(Fb.Dir / TEXT("shot_clean.png"), Width, Height, Pixels);
		if (Fb.bQuick) { Fb.Stage = 0; FinishFeedback(true); }
		else { Fb.Stage = 3; if (Root.IsValid()) { FSlateApplication::Get().SetKeyboardFocus(Root, EFocusCause::SetDirectly); } }
	}
	else
	{
		FbSavePng(Fb.Dir / TEXT("shot_marked.png"), Width, Height, Pixels);
		Fb.Stage = 0;
		FinishFeedback(true);
	}
	return true;
}

void UWbUiSubsystem::FinishFeedback(bool bSave)
{
	if (!bSave)
	{
		IFileManager::Get().DeleteDirectory(*Fb.Dir, false, true);
		Fb.Stage = 0;
		FSlateApplication::Get().SetAllUserFocusToGameViewport();
		if (Mode == 2 && !Ui->bStartScreen && Ui->Model.Clock.Speed == 0) { Ui->SetSpeed(Fb.PrevSpeed); }
		Ui->ShowSnack(TEXT("save"), 0, TEXT("Note thrown away"), FString(), FString(), FString(), 2.0f);
		return;
	}
	if (Fb.Stage == 3)
	{
		// The marked picture first: the boxes and their numbers over the frozen frame, then the files (FeedbackShot).
		Fb.Stage = 4; Fb.Wait = 1; Fb.bDrag = false;
		return;
	}
	// Everything else, now that the pictures are written.
	const bool bQuick = Fb.bQuick;
	FString Boxes;
	FString BoxLines;
	for (int32 i = 0; i < Fb.Boxes.Num(); ++i)
	{
		const FWbFeedbackBox& B = Fb.Boxes[i];
		const FWbRect R = FbRect(B);
		const FString Centre = FeedbackPoint(FVector2f(R.X + R.W * 0.5f, R.Y + R.H * 0.5f));
		FString Corners;
		const FVector2f Cs[4] = { FVector2f(R.X, R.Y), FVector2f(R.R(), R.Y), FVector2f(R.R(), R.B()), FVector2f(R.X, R.B()) };
		for (int32 c = 0; c < 4; ++c) { Corners += (c ? TEXT(",") : TEXT("")) + FeedbackPoint(Cs[c]); }
		Boxes += FString::Printf(TEXT("%s\n    {\"n\":%d,\"note\":%s,\"rect_px\":[%.0f,%.0f,%.0f,%.0f],\"centre\":%s,\"corners_tl_tr_br_bl\":[%s]}"),
			i ? TEXT(",") : TEXT(""), i + 1, *FbQ(B.Note), R.X, R.Y, R.W, R.H, *Centre, *Corners);
		BoxLines += FString::Printf(TEXT("%d. %s\n   (screen x %.0f y %.0f, %.0f x %.0f px; what is under it: debug.json boxes[%d])\n"), i + 1, B.Note.IsEmpty() ? TEXT("(no note)") : *B.Note, R.X, R.Y, R.W, R.H, i);
	}
	// The running game, saved beside the pictures.
	FString SaveNote = TEXT("not saved: no game running");
	if (FWbSimBridge* Bridge = AWbGameMode::GetSim(this))
	{
		FString Err;
		if (Bridge->IsLoaded() && Mode == 2 && !Ui->bStartScreen)
		{
			// perf (night 5): written off the game thread (a 32 km game's save held the game 3 s, the 3.3-3.7 s frames in
			// the notes); at once only when a save is still being written.
			const FString GameFile = Fb.Dir / TEXT("game.wbsave");
			const bool bSaved = Bridge->SaveInBackground(GameFile, Err) || Bridge->Save(GameFile, Err);
			SaveNote = bSaved ? FString(TEXT("game.wbsave")) : TEXT("not saved: ") + Err;
		}
	}
	const FString Files = FString::Printf(TEXT("shot.png, shot_clean.png%s, debug.json, notes.md, %s"), bQuick ? TEXT("") : TEXT(", shot_marked.png"), *SaveNote);
	FString Json = TEXT("{\n  \"folder\": ") + FbQ(Fb.Name) + TEXT(",\n  \"kind\": ") + FbQ(bQuick ? TEXT("quick") : TEXT("note"))
		+ TEXT(",\n  \"note\": ") + FbQ(Fb.General) + TEXT(",\n  \"save\": ") + FbQ(SaveNote)
		+ FString::Printf(TEXT(",\n  \"shot_px\": [%d, %d]"), Fb.ShotW, Fb.ShotH)
		+ Fb.Context + TEXT(",\n  \"boxes\": [") + Boxes + TEXT("\n  ]\n}\n");
	FFileHelper::SaveStringToFile(Json, *(Fb.Dir / TEXT("debug.json")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	FString Md = FString::Printf(TEXT("# Feedback %s%s\n\n%s\n\n"), *Fb.Name, bQuick ? TEXT(" (quick shot)") : TEXT(""), Fb.General.IsEmpty() ? TEXT("(no general note)") : *Fb.General);
	if (!BoxLines.IsEmpty()) { Md += TEXT("## Marked\n\n") + BoxLines + TEXT("\n"); }
	Md += TEXT("## Context\n\n");
	Md += FString::Printf(TEXT("- Game date: %s\n- Camera, as a shot line for tools/rail/run.sh:\n  `%s`\n- Files: %s\n- Full data: debug.json\n"), *Fb.Date, *Fb.ShotLine, *Files);
	FFileHelper::SaveStringToFile(Md, *(Fb.Dir / TEXT("notes.md")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	Fb.Stage = 0;
	if (!bQuick) { FSlateApplication::Get().SetAllUserFocusToGameViewport(); }
	if (!bQuick && Mode == 2 && !Ui->bStartScreen && Ui->Model.Clock.Speed == 0) { Ui->SetSpeed(Fb.PrevSpeed); }
	Ui->ShowSnack(TEXT("save"), 2, TEXT("Saved"), Fb.Name, FString(), FString(), 4.0f);
	UE_LOG(LogWb, Display, TEXT("LogWb: feedback: saved %s (%d boxes, %s)"), *Fb.Dir, Fb.Boxes.Num(), *SaveNote);
}

// ------------------------------------------------------------------------------------------------ what is where

FString UWbUiSubsystem::FeedbackContext() const
{
	FString J;
	// Build: the executable's time, and the commit when the package left one beside it.
	const FString Exe = FPlatformProcess::ExecutablePath();
	FString Commit;
	for (const FString& F : { FPaths::ProjectDir() / TEXT("build-commit.txt"), FPaths::RootDir() / TEXT("build-commit.txt"), FPaths::ProjectSavedDir() / TEXT("Trust") / TEXT("game-exe-commit.txt") })
	{
		if (FFileHelper::LoadFileToString(Commit, *F)) { Commit.TrimStartAndEndInline(); break; }
	}
	J += FString::Printf(TEXT(",\n  \"build\": {\"exe\": %s, \"exe_time\": %s, \"commit\": %s, \"config\": %s}"), *FbQ(FPaths::GetCleanFilename(Exe)),
		*FbQ(IFileManager::Get().GetTimeStamp(*Exe).ToString(TEXT("%Y-%m-%d %H:%M:%S"))), *FbQ(Commit),
		*FbQ(LexToString(FApp::GetBuildConfiguration())));
	// The game: the map or saved game it came from, its date, the company.
	const UWorld* World = GetWorld();
	FString MapOpt, LoadOpt;
	FParse::Value(FCommandLine::Get(), TEXT("map="), MapOpt); FParse::Value(FCommandLine::Get(), TEXT("load="), LoadOpt);
	if (World) { if (const TCHAR* O = World->URL.GetOption(TEXT("map="), nullptr)) { MapOpt = O; } if (const TCHAR* O = World->URL.GetOption(TEXT("load="), nullptr)) { LoadOpt = O; } }
	const FWbVmClock& Ck = Ui->Model.Clock;
	FWbFeedbackState& F = const_cast<FWbFeedbackState&>(Fb);
	F.Date = WbFmt::Date(Ck.Day, Ck.Month, Ck.Year);
	const FWbSimBridge* Bridge = AWbGameMode::GetSim(this);
	J += FString::Printf(TEXT(",\n  \"game\": {\"map\": %s, \"load\": %s, \"from_save\": %s, \"date\": %s, \"year\": %d, \"month\": %d, \"day\": %d, \"speed\": %d, \"tick\": %u, \"company\": %s, \"money\": %lld, \"interface_mode\": %d, \"start_screen\": %s}"),
		*FbQ(MapOpt), *FbQ(LoadOpt), Bridge && Bridge->IsFromSave() ? TEXT("true") : TEXT("false"), *FbQ(F.Date), Ck.Year, Ck.Month, Ck.Day, Ck.Speed,
		Bridge ? Bridge->GetTick() : 0u, *FbQ(Ui->Model.Company.Name), (long long)Ui->Model.Company.Balance, Mode, Ui->bStartScreen ? TEXT("true") : TEXT("false"));
	// The camera, and the same as a line for tools/rail/run.sh (tools/roads/shots/*.txt).
	if (const AWbCameraPawn* Cam = AWbCameraPawn::Get(this))
	{
		const FWbCamPose& P = Cam->GetPose();
		F.ShotLine = FString::Printf(TEXT("shot fb1 dur=6 look=%.0f,%.0f dist=%.0f bearing=%.0f pitch=%.0f fov=%.0f blur=1"), P.Look.X, P.Look.Y, P.Dist, FMath::Fmod(P.Bearing + 360.0, 360.0), P.Pitch, P.Fov);
		J += FString::Printf(TEXT(",\n  \"camera\": {\"look_m\": [%.1f, %.1f], \"look_tile\": [%d, %d], \"dist_m\": %.1f, \"bearing\": %.1f, \"pitch\": %.1f, \"fov\": %.1f, \"blur\": %.2f},\n  \"shot_line\": %s"),
			P.Look.X, P.Look.Y, FMath::FloorToInt32(P.Look.X / Wb::TileM), FMath::FloorToInt32(P.Look.Y / Wb::TileM), P.Dist, P.Bearing, P.Pitch, P.Fov, P.Blur, *FbQ(F.ShotLine));
	}
	// Frame times of the last seconds (up to 600 frames, newest last).
	{
		TArray<float> Ms;
		const int32 N = Fb.FrameMs.Num();
		double Sum = 0.0, SecSum = 0.0;
		for (int32 k = 1; k <= N; ++k)
		{
			const float V = Fb.FrameMs[(Fb.FrameAt - k + N * 2) % FMath::Max(N, 1)];
			if (SecSum > 5000.0) { break; }
			Ms.Add(V); Sum += V; SecSum += V;
		}
		float Worst = 0.0f; int32 Over = 0, Over33 = 0;
		for (float V : Ms) { Worst = FMath::Max(Worst, V); Over += V > 20.8f ? 1 : 0; Over33 += V > 33.3f ? 1 : 0; }
		TArray<float> Sorted = Ms; Sorted.Sort();
		const float P99 = Sorted.Num() ? Sorted[FMath::Min(Sorted.Num() - 1, int32(Sorted.Num() * 0.99f))] : 0.0f;
		FString Last;
		for (int32 k = FMath::Min(Ms.Num(), 60) - 1; k >= 0; --k) { Last += FString::Printf(TEXT("%s%.1f"), Last.IsEmpty() ? TEXT("") : TEXT(","), Ms[k]); }
		J += FString::Printf(TEXT(",\n  \"frames\": {\"seconds\": %.1f, \"count\": %d, \"avg_ms\": %.2f, \"p99_ms\": %.2f, \"worst_ms\": %.2f, \"pct_over_20_8ms\": %.1f, \"pct_over_33_3ms\": %.1f, \"last_60_ms\": [%s]}"),
			SecSum / 1000.0, Ms.Num(), Ms.Num() ? Sum / Ms.Num() : 0.0, P99, Worst, Ms.Num() ? 100.0 * Over / Ms.Num() : 0.0, Ms.Num() ? 100.0 * Over33 / Ms.Num() : 0.0, *Last);
	}
	// Graphics as set, and as the renderer runs now.
	{
		const FWbSettings& S = Ui->Set;
		auto CVarF = [](const TCHAR* Name) { const IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(Name); return V ? V->GetFloat() : -1.0f; };
		auto CVarI = [](const TCHAR* Name) { const IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(Name); return V ? V->GetInt() : -1; };
		FIntPoint Vp(0, 0);
		if (GEngine && GEngine->GameViewport && GEngine->GameViewport->Viewport) { Vp = GEngine->GameViewport->Viewport->GetSizeXY(); }
		static const TCHAR* WinModes[] = { TEXT("fullscreen"), TEXT("borderless"), TEXT("window") };
		J += FString::Printf(TEXT(",\n  \"graphics\": {\"viewport\": [%d, %d], \"window_mode\": %s, \"res_setting\": [%d, %d], \"vsync\": %s, \"frame_cap\": %d, \"hold_refresh\": %s, \"min_screen_pct\": %d, \"shadows\": %d, \"gi\": %d, \"cover\": %d, \"life\": %d, \"aa\": %d, \"view_dist\": %d, \"textures\": %d, \"ui_scale_pct\": %d, \"r.ScreenPercentage\": %.1f, \"t.MaxFPS\": %.1f, \"r.VSync\": %d, \"rhi\": %s}"),
			Vp.X, Vp.Y, *FbQ(WinModes[FMath::Clamp(S.WindowMode, 0, 2)]), S.ResX, S.ResY, S.bVSync ? TEXT("true") : TEXT("false"), S.FrameCap, S.bHoldRefresh ? TEXT("true") : TEXT("false"), S.MinScreenPct,
			S.Shadows, S.Gi, S.Cover, S.Life, S.Aa, S.ViewDist, S.Textures, S.ScalePct, CVarF(TEXT("r.ScreenPercentage")), CVarF(TEXT("t.MaxFPS")), CVarI(TEXT("r.VSync")), *FbQ(GDynamicRHI ? FString(GDynamicRHI->GetName()) : FString()));
	}
	// The interface: the tool in hand and the windows open.
	{
		FString Wins;
		for (const FWbWindow& Win : Ui->Windows) { if (!Win.bClosing) { Wins += (Wins.IsEmpty() ? TEXT("") : TEXT(", ")) + FbQ(Win.Key.IsEmpty() ? Win.Kind : Win.Kind + TEXT(":") + Win.Key); } }
		FString Scr;
		for (EWbScreen Sc : Ui->Screens) { Scr += (Scr.IsEmpty() ? TEXT("") : TEXT(", ")) + FString::FromInt(int32(Sc)); }
		J += FString::Printf(TEXT(",\n  \"interface\": {\"tool\": %s, \"tool_option\": %d, \"windows\": [%s], \"screens\": [%s], \"demand_map\": %s, \"line_edit\": %s}"),
			*FbQ(GetTool()), GetToolOption(), *Wins, *Scr, Ui->bDemand ? TEXT("true") : TEXT("false"), *FbQ(Ui->LineEdit));
	}
	return J;
}

FString UWbUiSubsystem::FeedbackPoint(const FVector2f& DevicePx) const
{
	// The ground (or water) under a point of the screen, as the build tools find it (AWbBuild::RayAt, HitLand).
	FString Out = FString::Printf(TEXT("{\"px\":[%.0f,%.0f]"), DevicePx.X, DevicePx.Y);
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	const AWbTerrain* Terrain = AWbTerrain::Get(this);
	FVector Origin, Dir;
	bool bHit = false;
	FVector Hit = FVector::ZeroVector;
	if (PC && Terrain && PC->DeprojectScreenPositionToWorld(DevicePx.X, DevicePx.Y, Origin, Dir))
	{
		const FVector O = Wb::ToMap(Origin);
		const FVector D = FVector(Dir.X, -Dir.Y, Dir.Z).GetSafeNormal();
		const FWbLand& Land = Terrain->GetLand();
		const auto Surface = [&Land](double X, double Y)
		{
			double Z = Land.Height(X, Y);
			float SD = 0.0f, WZ = 0.0f;
			if (Land.Shore(X, Y, SD, WZ) && SD < 0.0f) { Z = FMath::Max(Z, double(WZ)); }
			return Z;
		};
		if (D.Z < -0.02)
		{
			double T0 = 0.0;
			const double Far = FMath::Min((O.Z + 200.0) / -D.Z, 20000.0);
			for (double T = 2.0; T < Far && !bHit; T += FMath::Max(1.0, T * 0.01))
			{
				const FVector Pm = O + D * T;
				if (Pm.Z <= Surface(Pm.X, Pm.Y))
				{
					double A = T0, B = T;
					for (int32 i = 0; i < 16; ++i) { const double M = 0.5 * (A + B); const FVector Qm = O + D * M; if (Qm.Z <= Surface(Qm.X, Qm.Y)) { B = M; } else { A = M; } }
					Hit = O + D * B; bHit = true;
				}
				T0 = T;
			}
		}
	}
	if (bHit)
	{
		Out += FString::Printf(TEXT(",\"map_m\":[%.1f,%.1f,%.1f],\"tile\":[%d,%d]"), Hit.X, Hit.Y, Hit.Z, FMath::FloorToInt32(Hit.X / Wb::TileM), FMath::FloorToInt32(Hit.Y / Wb::TileM));
		if (const FWbSimBridge* Bridge = AWbGameMode::GetSim(this)) { Out += TEXT(",\"at\":") + Bridge->DescribeAt(Hit.X, Hit.Y); }
	}
	else { Out += TEXT(",\"map_m\":null"); }
	// The thing the interface would pick there: a label, a train or road vehicle, a station, a building it names.
	if (Ui)
	{
		bool bLabel = false;
		const uint32 Id = PickAt(DevicePx / FMath::Max(Ui->Scale, 0.01f), &bLabel);
		if (const FWbWorldThing* T = Id ? Ui->Thing(Id) : nullptr)
		{
			static const TCHAR* Types[] = { TEXT("town"), TEXT("station"), TEXT("vehicle"), TEXT("landmark") };
			Out += FString::Printf(TEXT(",\"picked\":{\"type\":%s,\"text\":%s,\"open\":%s,\"line\":%s,\"label\":%s}"), *FbQ(T->Type < 4 ? Types[T->Type] : TEXT("?")), *FbQ(T->Text),
				*FbQ(T->OpenKind + TEXT(":") + T->OpenKey), *FbQ(T->LineId), bLabel ? TEXT("true") : TEXT("false"));
		}
	}
	return Out + TEXT("}");
}

// ------------------------------------------------------------------------------------------------ drawing

void UWbUiSubsystem::PaintFeedback()
{
	if (!Ui || (Fb.Stage != 3 && Fb.Stage != 4)) { return; }
	FWbDraw& D = Ui->D;
	const FWbPalette& P = *Ui->P;
	const float S = FMath::Max(Ui->Scale, 0.01f);
	const bool bMarked = Fb.Stage == 4;     // the marked picture: the boxes, their numbers and notes, nothing else
	if (!bMarked) { D.Fill(FWbRect(0.0f, 0.0f, Ui->W, 3.0f), FbBox); }     // a thin red edge: the game is stopped for a note
	auto DrawBox = [&](const FWbRect& Dev, int32 N, bool bFocus, const FString& Note)
	{
		const FWbRect R(Dev.X / S, Dev.Y / S, Dev.W / S, Dev.H / S);
		const FWbCol C = bFocus && !bMarked ? FbBoxFocus : FbBox;
		D.Stroke(R.Inset(-1.5f), FWbCol(0.0f, 0.0f, 0.0f, 0.55f), 2.0f, 1.5f);
		D.Stroke(R, C, 2.0f, 3.0f);
		if (N <= 0) { return; }
		const FString Num = FString::FromInt(N);
		const FWbFont F = FWbFont::W(700, 13.0f);
		const float Tw = FMath::Max(D.TextW(Num, F) + 12.0f, 20.0f);
		const FWbRect Tag(R.X, R.Y - 21.0f >= 0.0f ? R.Y - 21.0f : R.Y, Tw, 20.0f);
		D.Fill(Tag, C, 3.0f);
		D.TextBox(Tag.X, Tag.Y, 20.0f, Num, F, FWbCol(0.06f, 0.06f, 0.07f, 1.0f), Tw, 0.5f);
		if (bMarked && !Note.IsEmpty())
		{
			const FWbFont Fn = FWbFont::W(500, 12.0f);
			FString Shown = Note.Len() > 90 ? Note.Left(88) + TEXT("\u2026") : Note;
			const float Nw = D.TextW(Shown, Fn) + 12.0f;
			const FWbRect NoteR(Tag.R() + 2.0f, Tag.Y, Nw, 20.0f);
			D.Fill(NoteR, FWbCol(0.0f, 0.0f, 0.0f, 0.72f), 3.0f);
			D.TextBox(NoteR.X + 6.0f, NoteR.Y, 20.0f, Shown, Fn, FWbCol(1.0f, 1.0f, 1.0f, 1.0f));
		}
	};
	for (int32 i = 0; i < Fb.Boxes.Num(); ++i) { DrawBox(FbRect(Fb.Boxes[i]), i + 1, Fb.Focus == i, Fb.Boxes[i].Note); }
	if (Fb.bDrag) { FWbFeedbackBox B; B.A = Fb.DragA; B.B = Fb.DragB; DrawBox(FbRect(B), 0, true, FString()); }
	if (bMarked) { return; }

	// The note panel: docked right, compact, the design system's pane.
	const float Pw = 380.0f, Px = Ui->W - Pw - 16.0f, Py = Ui->TopH + 8.0f, Row = 28.0f;
	const int32 Rows = Fb.Boxes.Num();
	const float Ph = 92.0f + Row + 8.0f + (Rows > 0 ? 18.0f + Rows * (Row + 4.0f) : 22.0f) + 46.0f;
	Fb.PanelRect = FWbRect(Px, Py, Pw, Ph);
	D.Shadow(Fb.PanelRect, FWbShadowLayer{ 0.0f, 8.0f, 28.0f, FWbCol(0, 0, 0, 0.35f) }, 12.0f);
	D.Fill(Fb.PanelRect, P.PaneOver, 12.0f);
	float Y = Py + 12.0f;
	D.TextBox(Px + 14.0f, Y, 18.0f, TEXT("Note"), FWbFont::W(600, 14.0f), P.Text);
	D.TextBox(Px + 14.0f, Y, 18.0f, TEXT("game stopped"), FWbFont::W(500, 11.0f), FbBox, Pw - 28.0f, 1.0f);
	Y += 22.0f;
	D.TextBox(Px + 14.0f, Y, 16.0f, TEXT("Drag on the picture to mark a part. Right-click a box to remove it."), FWbFont::W(400, 11.0f), P.Text3);
	Y += 16.0f;
	D.TextBox(Px + 14.0f, Y, 16.0f, TEXT("Click a note or press Tab to type into it."), FWbFont::W(400, 11.0f), P.Text3);
	Y += 22.0f;
	Fb.FieldRects.Reset();
	auto Field = [&](const FWbRect& R, const FString& Value, const TCHAR* Placeholder, bool bOn)
	{
		D.Fill(R, P.Well, 6.0f);
		if (bOn) { D.Stroke(R, P.Accent, 6.0f, 1.5f, false); }
		const FWbFont F = FWbFont::W(400, 12.0f);
		// The end of a long note stays in view: the text is shown from where it still fits.
		FString Shown = Value;
		const float Room = R.W - 16.0f;
		while (Shown.Len() > 1 && D.TextW(Shown, F) > Room) { Shown.RightChopInline(FMath::Max(1, Shown.Len() / 12)); }
		if (Shown.Len() < Value.Len()) { Shown = TEXT("\u2026") + Shown; }
		D.TextBox(R.X + 7.0f, R.Y + (R.H - 20.0f) * 0.5f, 20.0f, Value.IsEmpty() ? FString(Placeholder) : Shown, F, Value.IsEmpty() ? P.Text3 : P.Text);
		if (bOn && FMath::Fmod(FPlatformTime::Seconds(), 1.0) < 0.55)
		{
			const float Tw = Value.IsEmpty() ? 0.0f : D.TextW(Shown, F);
			D.Fill(FWbRect(R.X + 8.0f + Tw, R.Y + 6.0f, 1.0f, R.H - 12.0f), P.Text);
		}
	};
	D.TextBox(Px + 14.0f, Y, 14.0f, TEXT("WHAT IS WRONG OR GOOD HERE"), FWbFont::W(600, 10.0f, 0.06f), P.Text2);
	Y += 16.0f;
	const FWbRect GeneralR(Px + 14.0f, Y, Pw - 28.0f, Row);
	Field(GeneralR, Fb.General, TEXT("A general note (optional)"), Fb.Focus < 0);
	Fb.FieldRects.Add(GeneralR);
	Y += Row + 8.0f;
	if (Rows == 0) { D.TextBox(Px + 14.0f, Y, 16.0f, TEXT("No boxes yet."), FWbFont::W(400, 11.0f), P.Text3); Y += 22.0f; }
	else
	{
		D.TextBox(Px + 14.0f, Y, 14.0f, TEXT("MARKED"), FWbFont::W(600, 10.0f, 0.06f), P.Text2);
		Y += 18.0f;
		for (int32 i = 0; i < Rows; ++i)
		{
			const bool bOn = Fb.Focus == i;
			const FWbRect Chip(Px + 14.0f, Y + 4.0f, 22.0f, Row - 8.0f);
			D.Fill(Chip, bOn ? FbBoxFocus : FbBox, 3.0f);
			D.TextBox(Chip.X, Chip.Y, Chip.H, FString::FromInt(i + 1), FWbFont::W(700, 12.0f), FWbCol(0.06f, 0.06f, 0.07f, 1.0f), Chip.W, 0.5f);
			const FWbRect R(Px + 42.0f, Y, Pw - 56.0f, Row);
			Field(R, Fb.Boxes[i].Note, TEXT("What is in this box?"), bOn);
			Fb.FieldRects.Add(R);
			Y += Row + 4.0f;
		}
	}
	Y += 6.0f;
	// Save (Enter) and Cancel (Esc), right-aligned.
	const FWbFont Fbt = FWbFont::W(600, 12.0f);
	Fb.SaveRect = FWbRect(Px + Pw - 14.0f - 110.0f, Y, 110.0f, 30.0f);
	Fb.CancelRect = FWbRect(Fb.SaveRect.X - 8.0f - 96.0f, Y, 96.0f, 30.0f);
	const FVector2f Ref = Fb.Pointer / S;
	D.Fill(Fb.SaveRect, Fb.SaveRect.Contains(Ref) ? P.AccentHi : P.Accent, 6.0f);
	D.TextBox(Fb.SaveRect.X, Y, 30.0f, TEXT("Save  Enter"), Fbt, P.TextOnAccent, Fb.SaveRect.W, 0.5f);
	D.Fill(Fb.CancelRect, Fb.CancelRect.Contains(Ref) ? P.Hover : P.Raise, 6.0f);
	D.TextBox(Fb.CancelRect.X, Y, 30.0f, TEXT("Cancel  Esc"), Fbt, P.Text, Fb.CancelRect.W, 0.5f);
	D.TextBox(Px + 14.0f, Y, 30.0f, FString::Printf(TEXT("%d marked"), Rows), FWbFont::W(400, 11.0f), P.Text3);
}
