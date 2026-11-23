#include "WbFeedback.h"
#include "WbAssets.h"
#include "WbCamera.h"
#include "WbCommon.h"
#include "WbGame.h"
#include "WbLand.h"
#include "WbSettings.h"
#include "WbTools.h"
#include "Ui/WbHud.h"

#include "Async/Async.h"
#include "DynamicRHI.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "ImageUtils.h"
#include "Misc/App.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

namespace
{
	const FWbCol BoxCol = FWbCol::Hex(0xFF2E63);
	const FWbCol BoxFocus = FWbCol::Hex(0xFFD23F);

	FString Q(const FString& S)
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

	void SavePng(const FString& File, int32 W, int32 H, const TArray<FColor>& Px)
	{
		TSharedRef<TArray<FColor>, ESPMode::ThreadSafe> Copy = MakeShared<TArray<FColor>, ESPMode::ThreadSafe>(Px);
		Async(EAsyncExecution::ThreadPool, [File, W, H, Copy]()
		{
			for (FColor& C : *Copy) { C.A = 255; }
			TArray64<uint8> Data;
			FImageUtils::PNGCompressImageArray(W, H, TArrayView64<const FColor>(Copy->GetData(), Copy->Num()), Data);
			FFileHelper::SaveArrayToFile(Data, *File);
		});
	}
}

FWbRect FWbFeedback::RectOf(const FMark& B) { return FWbRect(FMath::Min(B.A.X, B.B.X), FMath::Min(B.A.Y, B.B.Y), FMath::Abs(B.B.X - B.A.X), FMath::Abs(B.B.Y - B.A.Y)); }

bool FWbFeedback::Key(const FKey& K, bool bShift, bool bCtrl, bool bAlt, uint32 CharCode)
{
	if (Stage == 0)
	{
		if (K != EKeys::F8 || bCtrl || bAlt) { return false; }
		Start(bShift);
		return true;
	}
	if (Stage != 3) { return true; }
	if (K == EKeys::Escape) { Finish(false); return true; }
	if (K == EKeys::Enter && !bShift) { Finish(true); return true; }
	if (K == EKeys::Tab) { const int32 N = Boxes.Num() + 1; Focus = ((Focus + 1 + (bShift ? N - 1 : 1)) % N) - 1; return true; }
	if (K == EKeys::BackSpace) { FString& T = Boxes.IsValidIndex(Focus) ? Boxes[Focus].Note : General; if (bCtrl) { T.Reset(); } else if (T.Len() > 0) { T.LeftChopInline(1); } return true; }
	if (K == EKeys::Delete && Boxes.IsValidIndex(Focus)) { Boxes.RemoveAt(Focus); Focus = Boxes.Num() - 1; return true; }
	return true;     // typing arrives as characters (Char)
}

bool FWbFeedback::Char(TCHAR Ch)
{
	if (Stage == 0) { return false; }
	if (Stage != 3 || Ch < 32 || Ch == 127) { return true; }
	FString& T = Boxes.IsValidIndex(Focus) ? Boxes[Focus].Note : General;
	if (T.Len() < 2000) { T.AppendChar(Ch); }
	return true;
}

bool FWbFeedback::Mouse(int32 Kind, int32 Button, const FVector2f& Px)
{
	if (Stage == 0) { return false; }
	Pointer = Px;
	if (Stage != 3) { return true; }
	const FVector2f Ref = Px / FMath::Max(LastScale, 0.01f);
	if (Kind == 0) { if (bDrag) { DragB = Px; } return true; }
	auto Smallest = [&]()
	{
		int32 Best = -1; float BestA = TNumericLimits<float>::Max();
		for (int32 i = 0; i < Boxes.Num(); ++i) { const FWbRect R = RectOf(Boxes[i]); if (R.Contains(Px) && R.W * R.H < BestA) { Best = i; BestA = R.W * R.H; } }
		return Best;
	};
	if (Kind == 1 && Button == 0)
	{
		if (SaveR.Contains(Ref)) { Finish(true); return true; }
		if (CancelR.Contains(Ref)) { Finish(false); return true; }
		for (int32 i = 0; i < Fields.Num(); ++i) { if (Fields[i].Contains(Ref)) { Focus = i - 1; return true; } }
		if (PanelR.Contains(Ref)) { return true; }
		bDrag = true; DragA = DragB = Px;
		return true;
	}
	if (Kind == 2 && Button == 0 && bDrag)
	{
		bDrag = false;
		FMark B; B.A = DragA; B.B = Px;
		const FWbRect R = RectOf(B);
		if (R.W >= 6.0f && R.H >= 6.0f) { Boxes.Add(B); Focus = Boxes.Num() - 1; return true; }
		const int32 Best = Smallest();
		if (Best >= 0) { Focus = Best; }
		return true;
	}
	if (Kind == 1 && Button == 1)
	{
		const int32 Best = Smallest();
		if (Best >= 0) { Boxes.RemoveAt(Best); Focus = Focus == Best ? -1 : Focus > Best ? Focus - 1 : Focus; }
		return true;
	}
	return true;
}

void FWbFeedback::Start(bool bInQuick)
{
	Boxes.Reset(); General.Reset(); Focus = -1; bDrag = false;
	bQuick = bInQuick;
	Name = FDateTime::Now().ToString(TEXT("%Y-%m-%d_%H-%M-%S"));
	Dir = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Feedback") / Name);
	IFileManager::Get().MakeDirectory(*Dir, true);
	Json = Context();
	ShotW = ShotH = 0;
	PrevSpeed = Game->GetSpeed();
	if (!bQuick) { Game->SetSpeed(0); }
	Stage = 1;
	Wait = 0;
	UE_LOG(LogWb, Display, TEXT("LogWb: feedback: %s note to %s"), bQuick ? TEXT("quick") : TEXT("a"), *Dir);
}

void FWbFeedback::Tick()
{
	if (Stage == 0) { return; }
	if (Wait > 0) { --Wait; return; }
	if (Wait == -1)
	{
		if (++Waited > 240)
		{
			UE_LOG(LogWb, Warning, TEXT("LogWb: feedback: screenshot %d never arrived, going on without it"), Stage);
			Wait = 0; Waited = 0;
			if (Stage == 1) { Stage = 2; }
			else if (Stage == 2) { if (bQuick) { Stage = 0; Finish(true); } else { Stage = 3; } }
			else if (Stage == 4) { Stage = 0; Finish(true); }
		}
		return;
	}
	if (Stage == 1 || Stage == 4) { FScreenshotRequest::RequestScreenshot(true); Wait = -1; Waited = 0; }
	else if (Stage == 2) { Wait = 1; Stage = 5; }      // one frame with the interface hidden, then the clean shot
	else if (Stage == 5) { Stage = 2; FScreenshotRequest::RequestScreenshot(true); Wait = -1; Waited = 0; }
}

bool FWbFeedback::OnShot(int32 Width, int32 Height, const TArray<FColor>& Pixels)
{
	if (Wait != -1 || (Stage != 1 && Stage != 2 && Stage != 4)) { return false; }
	Wait = 0;
	if (Stage == 1) { ShotW = Width; ShotH = Height; SavePng(Dir / TEXT("shot.png"), Width, Height, Pixels); Stage = 5; Wait = 1; }
	else if (Stage == 2)
	{
		SavePng(Dir / TEXT("shot_clean.png"), Width, Height, Pixels);
		if (bQuick) { Stage = 0; Finish(true); }
		else { Stage = 3; if (Game->GetRoot().IsValid()) { FSlateApplication::Get().SetKeyboardFocus(Game->GetRoot(), EFocusCause::SetDirectly); } }
	}
	else { SavePng(Dir / TEXT("shot_marked.png"), Width, Height, Pixels); Stage = 0; Finish(true); }
	return true;
}

void FWbFeedback::Finish(bool bSave)
{
	if (!bSave)
	{
		IFileManager::Get().DeleteDirectory(*Dir, false, true);
		Stage = 0;
		FSlateApplication::Get().SetAllUserFocusToGameViewport();
		Game->SetSpeed(PrevSpeed);
		Game->Hud().Toast(TEXT("Note thrown away"));
		return;
	}
	if (Stage == 3) { Stage = 4; Wait = 1; bDrag = false; return; }      // the marked picture first
	FString BoxJson, BoxLines;
	for (int32 i = 0; i < Boxes.Num(); ++i)
	{
		const FWbRect R = RectOf(Boxes[i]);
		FString Corners;
		const FVector2f Cs[4] = { FVector2f(R.X, R.Y), FVector2f(R.R(), R.Y), FVector2f(R.R(), R.B()), FVector2f(R.X, R.B()) };
		for (int32 c = 0; c < 4; ++c) { Corners += (c ? TEXT(",") : TEXT("")) + Point(Cs[c]); }
		BoxJson += FString::Printf(TEXT("%s\n    {\"n\":%d,\"note\":%s,\"rect_px\":[%.0f,%.0f,%.0f,%.0f],\"centre\":%s,\"corners_tl_tr_br_bl\":[%s]}"),
			i ? TEXT(",") : TEXT(""), i + 1, *Q(Boxes[i].Note), R.X, R.Y, R.W, R.H, *Point(FVector2f(R.X + R.W * 0.5f, R.Y + R.H * 0.5f)), *Corners);
		BoxLines += FString::Printf(TEXT("%d. %s\n   (screen x %.0f y %.0f, %.0f x %.0f px; what is under it: debug.json boxes[%d])\n"), i + 1, Boxes[i].Note.IsEmpty() ? TEXT("(no note)") : *Boxes[i].Note, R.X, R.Y, R.W, R.H, i);
	}
	// The running game, saved by the core beside the pictures.
	const std::vector<uint8> Bytes = Game->Core().save();
	TArray<uint8> Data;
	Data.Append(Bytes.data(), int32(Bytes.size()));
	const bool bSaved = Data.Num() > 0 && FFileHelper::SaveArrayToFile(Data, *(Dir / TEXT("game.wbsave")));
	const FString SaveNote = bSaved ? FString(TEXT("game.wbsave")) : FString(TEXT("not saved (the core returned no bytes)"));
	const FString Out = TEXT("{\n  \"folder\": ") + Q(Name) + TEXT(",\n  \"kind\": ") + Q(bQuick ? TEXT("quick") : TEXT("note"))
		+ TEXT(",\n  \"note\": ") + Q(General) + TEXT(",\n  \"save\": ") + Q(SaveNote)
		+ FString::Printf(TEXT(",\n  \"shot_px\": [%d, %d]"), ShotW, ShotH)
		+ Json + TEXT(",\n  \"boxes\": [") + BoxJson + TEXT("\n  ]\n}\n");
	FFileHelper::SaveStringToFile(Out, *(Dir / TEXT("debug.json")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	FString Md = FString::Printf(TEXT("# Feedback %s%s\n\n%s\n\n"), *Name, bQuick ? TEXT(" (quick shot)") : TEXT(""), General.IsEmpty() ? TEXT("(no general note)") : *General);
	if (!BoxLines.IsEmpty()) { Md += TEXT("## Marked\n\n") + BoxLines + TEXT("\n"); }
	Md += FString::Printf(TEXT("## Context\n\n- Seed %llu, tick %llu\n- Camera, as a script line: `%s`\n- Files: shot.png, shot_clean.png%s, debug.json, notes.md, %s\n"),
		(unsigned long long)Game->GetSeed(), (unsigned long long)Game->Core().tick(), *ShotLine, bQuick ? TEXT("") : TEXT(", shot_marked.png"), *SaveNote);
	FFileHelper::SaveStringToFile(Md, *(Dir / TEXT("notes.md")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	Stage = 0;
	if (!bQuick) { FSlateApplication::Get().SetAllUserFocusToGameViewport(); Game->SetSpeed(PrevSpeed); }
	Game->Hud().Toast(TEXT("Saved"), 3.0f);
	UE_LOG(LogWb, Display, TEXT("LogWb: feedback: saved %s (%d boxes, %s)"), *Dir, Boxes.Num(), *SaveNote);
}

FString FWbFeedback::Context()
{
	FString J;
	FString Commit;
	for (const FString& F : { FPaths::ProjectDir() / TEXT("build-commit.txt"), FPaths::RootDir() / TEXT("build-commit.txt"), FPaths::ProjectSavedDir() / TEXT("Trust") / TEXT("game-exe-commit.txt") })
	{
		if (FFileHelper::LoadFileToString(Commit, *F)) { Commit.TrimStartAndEndInline(); break; }
	}
	const FString Exe = FPlatformProcess::ExecutablePath();
	J += FString::Printf(TEXT(",\n  \"build\": {\"exe\": %s, \"exe_time\": %s, \"commit\": %s, \"config\": %s}"), *Q(FPaths::GetCleanFilename(Exe)),
		*Q(IFileManager::Get().GetTimeStamp(*Exe).ToString(TEXT("%Y-%m-%d %H:%M:%S"))), *Q(Commit), *Q(LexToString(FApp::GetBuildConfiguration())));
	J += FString::Printf(TEXT(",\n  \"game\": {\"seed\": %llu, \"tick\": %llu, \"hash\": \"%016llx\", \"speed\": %d, \"trains\": %d, \"bridges\": %d, \"tunnels\": %d}"),
		(unsigned long long)Game->GetSeed(), (unsigned long long)Game->Core().tick(), (unsigned long long)Game->Core().hash(), Game->GetSpeed(),
		Game->Core().train_count(), int32(Game->Core().bridges().size()), int32(Game->Core().tunnels().size()));
	if (const AWbCameraRig* Rig = Game->GetRig())
	{
		const FWbView& V = Rig->GetView();
		const FVector M = Wb::ToMap(V.Focus);
		ShotLine = FString::Printf(TEXT("cam %.2f %.2f %.1f %.1f"), M.X, M.Y, V.Yaw, Rig->TilesAcross());
		J += FString::Printf(TEXT(",\n  \"camera\": {\"focus_tiles\": [%.2f, %.2f], \"yaw\": %.1f, \"tiles_across\": %.1f, \"tilt\": %.1f, \"fov\": %.1f},\n  \"cam_line\": %s"),
			M.X, M.Y, V.Yaw, Rig->TilesAcross(), -V.Pitch, V.Fov, *Q(ShotLine));
	}
	{
		TArray<float> Ms = Game->FrameMs;
		Ms.Sort();
		double Sum = 0.0; for (float V : Ms) { Sum += V; }
		J += FString::Printf(TEXT(",\n  \"frames\": {\"count\": %d, \"avg_ms\": %.2f, \"p99_ms\": %.2f, \"worst_ms\": %.2f}"), Ms.Num(), Ms.Num() ? Sum / Ms.Num() : 0.0,
			Ms.Num() ? Ms[FMath::Min(Ms.Num() - 1, int32(Ms.Num() * 0.99f))] : 0.0f, Ms.Num() ? Ms.Last() : 0.0f);
	}
	{
		FIntPoint Vp(0, 0);
		if (GEngine && GEngine->GameViewport && GEngine->GameViewport->Viewport) { Vp = GEngine->GameViewport->Viewport->GetSizeXY(); }
		const FWbSettings& S = Game->Settings();
		J += FString::Printf(TEXT(",\n  \"graphics\": {\"viewport\": [%d, %d], \"preset\": %s, \"language\": %s, \"allow_90\": %s, \"rhi\": %s}"), Vp.X, Vp.Y,
			*Q(WbGraphics::PresetName(S.Preset)), *Q(S.EffectiveLanguage()), S.bAllow90 ? TEXT("true") : TEXT("false"), *Q(GDynamicRHI ? FString(GDynamicRHI->GetName()) : FString()));
	}
	{
		FString Stand;
		for (const FName& N : Game->Assets().StandInNames()) { Stand += (Stand.IsEmpty() ? TEXT("") : TEXT(", ")) + Q(N.ToString()); }
		J += FString::Printf(TEXT(",\n  \"interface\": {\"tool\": %s, \"remove\": %s, \"hint\": %s, \"stand_ins\": [%s]}"), *Q(FWbTools::Name(Game->Tools().GetTool())),
			Game->Tools().IsRemove() ? TEXT("true") : TEXT("false"), *Q(Game->Tools().Hint), *Stand);
		// 1b: which panel was open, and the selected train with its status and orders
		const EWbPanel P = Game->Panel;
		const TCHAR* PanelName = P == EWbPanel::Train ? TEXT("train") : P == EWbPanel::Depot ? TEXT("depot") : P == EWbPanel::Station ? TEXT("station") : P == EWbPanel::TrainList ? TEXT("trains") : P == EWbPanel::Works ? TEXT("works") : P == EWbPanel::Town ? TEXT("town") : TEXT("none");
		J += FString::Printf(TEXT(",\n  \"panel\": {\"open\": \"%s\", \"id\": %u, \"order_line\": %d}"), PanelName, Game->PanelId, Game->SelOrder);
		if (P == EWbPanel::Train)
		{
			const wbg::TrainInfo T = Game->Core().train(Game->PanelId);
			FString Orders;
			for (const wbg::Order& O : Game->Core().orders(T.id))
			{
				Orders += FString::Printf(TEXT("%s{\"kind\": \"%s\", \"target\": %u, \"non_stop\": %s}"), Orders.IsEmpty() ? TEXT("") : TEXT(", "),
					O.kind == wbg::OrderKind::Depot ? TEXT("depot") : TEXT("station"), O.target, O.non_stop ? TEXT("true") : TEXT("false"));
			}
			J += FString::Printf(TEXT(",\n  \"selected_train\": {\"id\": %u, \"status\": %s, \"stopped\": %s, \"depot\": %u, \"current_order\": %d, \"stops\": %u, \"vehicles\": %d, \"orders\": [%s]}"),
				T.id, *Q(Game->TrainStatusText(T)), T.stopped ? TEXT("true") : TEXT("false"), T.depot, T.current_order, T.stops, int32(T.vehicles.size()), *Orders);
		}
	}
	return J;
}

FString FWbFeedback::Point(const FVector2f& Px) const
{
	FString Out = FString::Printf(TEXT("{\"px\":[%.0f,%.0f]"), Px.X, Px.Y);
	FVector O, D, Hit;
	if (Game->GetRig() && Game->GetLand())
	{
		Game->GetRig()->Ray(Px, O, D);
		if (Game->GetLand()->Trace(O, D, Hit))
		{
			const FVector M = Wb::ToMap(Hit);
			Out += FString::Printf(TEXT(",\"map\":[%.2f,%.2f,%.2f],\"at\":%s"), M.X, M.Y, M.Z, UTF8_TO_TCHAR(Game->Core().describe(FMath::FloorToInt32(M.X), FMath::FloorToInt32(M.Y)).c_str()));
			return Out + TEXT("}");
		}
	}
	return Out + TEXT(",\"map\":null}");
}

void FWbFeedback::Paint(FWbDraw& D, float Scale, float W, float H)
{
	LastScale = Scale;
	if (Stage != 3 && Stage != 4) { return; }
	const float S = FMath::Max(Scale, 0.01f);
	const bool bMarked = Stage == 4;
	if (!bMarked) { D.Fill(FWbRect(0.0f, 0.0f, W, 3.0f), BoxCol); }
	auto DrawBox = [&](const FWbRect& Dev, int32 N, bool bOn, const FString& Note)
	{
		const FWbRect R(Dev.X / S, Dev.Y / S, Dev.W / S, Dev.H / S);
		const FWbCol C = bOn && !bMarked ? BoxFocus : BoxCol;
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
			const FString Shown = Note.Len() > 90 ? Note.Left(88) + TEXT("…") : Note;
			const FWbRect NoteR(Tag.R() + 2.0f, Tag.Y, D.TextW(Shown, Fn) + 12.0f, 20.0f);
			D.Fill(NoteR, FWbCol(0.0f, 0.0f, 0.0f, 0.72f), 3.0f);
			D.TextBox(NoteR.X + 6.0f, NoteR.Y, 20.0f, Shown, Fn, FWbCol(1.0f, 1.0f, 1.0f, 1.0f));
		}
	};
	for (int32 i = 0; i < Boxes.Num(); ++i) { DrawBox(RectOf(Boxes[i]), i + 1, Focus == i, Boxes[i].Note); }
	if (bDrag) { FMark B; B.A = DragA; B.B = DragB; DrawBox(RectOf(B), 0, true, FString()); }
	if (bMarked) { return; }

	// 2a ui-shell: the note's card in the look (FWbLook); the marking colours stay loud on purpose
	const FWbCol PaneC = D.L.CardSolid, Text1 = D.L.Ink, Text3 = D.L.Ink3, Accent = D.L.Accent, Well = D.L.Well;
	const float Pw = 380.0f, Px0 = W - Pw - 20.0f, Py = 20.0f, Row = 28.0f;
	const int32 Rows = Boxes.Num();
	const float Ph = 92.0f + Row + 8.0f + (Rows > 0 ? 18.0f + Rows * (Row + 4.0f) : 22.0f) + 46.0f;
	PanelR = FWbRect(Px0, Py, Pw, Ph);
	D.Card(PanelR, -1.0f, true);
	if (!GWbTicket) { D.Fill(PanelR, PaneC, D.L.Radius); }     // ticket: the card is solid enough
	float Y = Py + 12.0f;
	D.TextBox(Px0 + 14.0f, Y, 18.0f, TEXT("Note"), GWbTicket ? D.L.Head(14.0f) : FWbFont::W(600, 14.0f), Text1);
	D.TextBox(Px0 + 14.0f, Y, 18.0f, TEXT("game stopped"), FWbFont::W(500, 11.0f), BoxCol, Pw - 28.0f, 1.0f);
	Y += 22.0f;
	D.TextBox(Px0 + 14.0f, Y, 16.0f, TEXT("Drag on the picture to mark a part. Right-click a box to remove it."), FWbFont::W(400, 11.0f), Text3);
	Y += 16.0f;
	D.TextBox(Px0 + 14.0f, Y, 16.0f, TEXT("Click a note or press Tab to type into it."), FWbFont::W(400, 11.0f), Text3);
	Y += 22.0f;
	Fields.Reset();
	auto Field = [&](const FWbRect& R, const FString& Value, const TCHAR* Placeholder, bool bOn)
	{
		if (GWbTicket) { D.Ticket(R, Well, D.L.NotchWell, D.L.WellEdge, 0); }     // ticket: a label to write on
		else { D.Fill(R, Well, 4.0f); D.Stroke(R, D.L.WellEdge, 4.0f, 1.0f); }
		if (bOn) { D.Stroke(R, Accent, GWbTicket ? 0.0f : 4.0f, 1.5f, false); }
		const FWbFont F = FWbFont::W(400, 12.0f);
		FString Shown = Value;
		while (Shown.Len() > 1 && D.TextW(Shown, F) > R.W - 16.0f) { Shown.RightChopInline(FMath::Max(1, Shown.Len() / 12)); }
		if (Shown.Len() < Value.Len()) { Shown = TEXT("…") + Shown; }
		D.TextBox(R.X + 7.0f, R.Y + (R.H - 20.0f) * 0.5f, 20.0f, Value.IsEmpty() ? FString(Placeholder) : Shown, F, Value.IsEmpty() ? Text3 : Text1);
		if (bOn && FMath::Fmod(FPlatformTime::Seconds(), 1.0) < 0.55)
		{
			const float Tw = Value.IsEmpty() ? 0.0f : D.TextW(Shown, F);
			D.Fill(FWbRect(R.X + 8.0f + Tw, R.Y + 6.0f, 1.0f, R.H - 12.0f), Text1);
		}
	};
	D.TextBox(Px0 + 14.0f, Y, 14.0f, TEXT("WHAT IS WRONG OR GOOD HERE"), GWbTicket ? D.L.Label(10.0f) : FWbFont::W(600, 10.0f, 0.06f), Text3);
	Y += 16.0f;
	const FWbRect GeneralR(Px0 + 14.0f, Y, Pw - 28.0f, Row);
	Field(GeneralR, General, TEXT("A general note (optional)"), Focus < 0);
	Fields.Add(GeneralR);
	Y += Row + 8.0f;
	if (Rows == 0) { D.TextBox(Px0 + 14.0f, Y, 16.0f, TEXT("No boxes yet."), FWbFont::W(400, 11.0f), Text3); Y += 22.0f; }
	else
	{
		D.TextBox(Px0 + 14.0f, Y, 14.0f, TEXT("MARKED"), GWbTicket ? D.L.Label(10.0f) : FWbFont::W(600, 10.0f, 0.06f), Text3);
		Y += 18.0f;
		for (int32 i = 0; i < Rows; ++i)
		{
			const FWbRect Chip(Px0 + 14.0f, Y + 4.0f, 22.0f, Row - 8.0f);
			D.Fill(Chip, Focus == i ? BoxFocus : BoxCol, 3.0f);
			D.TextBox(Chip.X, Chip.Y, Chip.H, FString::FromInt(i + 1), FWbFont::W(700, 12.0f), FWbCol(0.06f, 0.06f, 0.07f, 1.0f), Chip.W, 0.5f);
			const FWbRect R(Px0 + 42.0f, Y, Pw - 56.0f, Row);
			Field(R, Boxes[i].Note, TEXT("What is in this box?"), Focus == i);
			Fields.Add(R);
			Y += Row + 4.0f;
		}
	}
	Y += 6.0f;
	const FWbFont Fbt = FWbFont::W(600, 12.0f);
	SaveR = FWbRect(Px0 + Pw - 14.0f - 110.0f, Y, 110.0f, 30.0f);
	CancelR = FWbRect(SaveR.X - 8.0f - 96.0f, Y, 96.0f, 30.0f);
	if (GWbTicket)
	{
		// ticket: a teal slip and a label, cut as the cards are
		const FWbCol Cream = FWbCol::Hex(0xF3EAD6);
		D.Ticket(SaveR, Accent, 3.0f, Accent, 1, 1.0f, 2.0f, 0.45f, &Cream);
		D.TextBox(SaveR.X, Y, 30.0f, TEXT("Save  Enter"), Fbt, Cream, SaveR.W, 0.5f);
		D.Label(CancelR);
	}
	else
	{
		D.Fill(SaveR, Accent, 4.0f);
		D.TextBox(SaveR.X, Y, 30.0f, TEXT("Save  Enter"), Fbt, FWbCol(1, 1, 1, 1), SaveR.W, 0.5f);
		D.Fill(CancelR, Well, 4.0f); D.Stroke(CancelR, D.L.WellEdge, 4.0f, 1.0f);
	}
	D.TextBox(CancelR.X, Y, 30.0f, TEXT("Cancel  Esc"), Fbt, Text1, CancelR.W, 0.5f);
	D.TextBox(Px0 + 14.0f, Y, 30.0f, FString::Printf(TEXT("%d marked"), Rows), FWbFont::W(400, 11.0f), Text3);
	(void)H;
}
