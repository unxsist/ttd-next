// Step 2b: saving in the game (the notes of step 2b-first-age sections 2 and 7; the views and actions are in WbChain.h,
// "saving"). The core gives the bytes (wbg::Core::save / load: every later build loads them); this file owns the
// files: the game's Saved/Games folder, an autosave every five minutes of play and at quit with three kept in
// rotation (auto_0 the newest), five slots by hand, a small picture of the map with each save, and "Continue" for the
// newest of all.
//
// Per save three files: <Id>.wbsave (the core's bytes, nothing else: any .wbsave dropped in loads), <Id>.json (the
// facts the save screen shows, and the camera) and <Id>.jpg (the picture). A scripted run (-wbscript=) keeps its saves
// under its own output folder (<out>/saves) and never saves by itself, so no test touches the player's games.
#include "WbChain.h"
#include "Ui/WbHud.h"     // n4-stock: the stock tray's pins go into the facts
#include "WbAudio.h"
#include "WbCamera.h"
#include "WbCommon.h"
#include "WbGame.h"
#include "WbTune.h"
#include "WbWarmup.h"

#include <initializer_list>

#include "Dom/JsonObject.h"
#include "Engine/Texture2D.h"
#include "HAL/FileManager.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "ImageUtils.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Async/Async.h"
#include "UObject/StrongObjectPtr.h"
#include "UnrealClient.h"

/** The version of the facts file (the core's bytes carry their own). */
static const int32 GWbSaveFacts = 1;

struct FWbSaveState
{
	bool bScanned = false;
	double SinceAuto = 0.0;         // seconds of play since the game last saved itself
	uint64 TickAtSave = 0;          // the core's tick at the last save or load (nothing played since: nothing to save)
	bool bHaveTick = false;
	int32 LastSlot = 0;             // Ctrl+S saves into the slot used last
	FString Names[5];               // names given to slots not saved into yet
	TMap<FName, TStrongObjectPtr<UTexture2D>> Pictures;     // held here: a plain class's objects are collected otherwise
	bool bAuto = true;              // the game saves itself (off in scripted runs until `save auto on`)
	bool bScript = false;
	FString Dir;
	uint64 LastTick = 0;            // the core's tick last frame (it falls back: a new map or a loaded game)
	FName PictureFor;               // a screenshot of the world is asked for this save's picture
	double PictureAsked = 0.0;
	double WarpDebt = 0.0;
	bool bQuitting = false;         // the save at quit: no frame follows, so no picture is asked
};

class FWbSaveImpl
{
public:
	static FWbSaveState& State(FWbChain& Ch)
	{
		if (!Ch.SaveState.IsValid())
		{
			Ch.SaveState = MakeShared<FWbSaveState>();
			FWbSaveState& S = *Ch.SaveState;
			const TCHAR* Cmd = FCommandLine::Get();
			S.bScript = FCString::Strifind(Cmd, TEXT("wbscript=")) != nullptr;
			S.bAuto = !S.bScript;
			if (!FParse::Value(Cmd, TEXT("wbsaves="), S.Dir) || S.Dir.IsEmpty())
			{
				S.Dir = S.bScript ? Wb::OutDir() / TEXT("saves") : FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Games"));
			}
			UE_LOG(LogWb, Display, TEXT("LogWb: saves in %s"), *S.Dir);
		}
		return *Ch.SaveState;
	}

	static FString Path(FWbChain& Ch, FName Id, const TCHAR* Ext) { return State(Ch).Dir / (Id.ToString() + Ext); }

	static FName SlotId(bool bAuto, int32 I) { return FName(*FString::Printf(TEXT("%s_%d"), bAuto ? TEXT("auto") : TEXT("slot"), I)); }

	/** The list as the files say. */
	static void Scan(FWbChain& Ch)
	{
		FWbSaveState& St = State(Ch);
		St.bScanned = true;
		IFileManager& Fm = IFileManager::Get();
		TArray<FWbSaveSlot> Out;
		FDateTime Newest = FDateTime::MinValue();
		int32 NewestAt = -1;
		for (int32 K = 0; K < 8; ++K)
		{
			FWbSaveSlot S;
			S.bAuto = K < 3; S.Index = S.bAuto ? K : K - 3; S.Id = SlotId(S.bAuto, S.Index);
			S.File = Path(Ch, S.Id, TEXT(".wbsave"));
			S.bUsed = Fm.FileExists(*S.File);
			if (!S.bAuto) { S.Name = St.Names[S.Index]; }
			if (S.bUsed)
			{
				S.When = Fm.GetTimeStamp(*S.File);
				S.When += FDateTime::Now() - FDateTime::UtcNow();     // file times are UTC
				if (S.Name.IsEmpty()) { S.Name = S.bAuto ? TEXT("Autosave") : TEXT("Saved game"); }
				FString Text;
				TSharedPtr<FJsonObject> J;
				if (FFileHelper::LoadFileToString(Text, *Path(Ch, S.Id, TEXT(".json"))) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), J) && J.IsValid())
				{
					FString Str;
					if (J->TryGetStringField(TEXT("name"), Str) && !Str.IsEmpty()) { S.Name = Str; }
					if (J->TryGetStringField(TEXT("when"), Str)) { FDateTime::ParseIso8601(*Str, S.When); }
					J->TryGetNumberField(TEXT("age"), S.Age);
					J->TryGetStringField(TEXT("age_name"), S.AgeName);
					J->TryGetNumberField(TEXT("hours"), S.Hours);
					J->TryGetNumberField(TEXT("trains"), S.Trains);
					J->TryGetNumberField(TEXT("towns"), S.Towns);
					J->TryGetNumberField(TEXT("nodes_open"), S.NodesOpen);
					J->TryGetNumberField(TEXT("nodes_total"), S.NodesTotal);
					J->TryGetNumberField(TEXT("timber"), S.Stock[0]);
					J->TryGetNumberField(TEXT("coal"), S.Stock[1]);
					J->TryGetNumberField(TEXT("iron"), S.Stock[2]);
					J->TryGetNumberField(TEXT("facts"), S.Version);
					double Seed = 0.0;
					if (J->TryGetNumberField(TEXT("seed"), Seed)) { S.Seed = uint64(Seed); }
					S.bLoadable = S.Version <= GWbSaveFacts;
				}
				static const TCHAR* Months[12] = { TEXT("Jan"), TEXT("Feb"), TEXT("Mar"), TEXT("Apr"), TEXT("May"), TEXT("Jun"), TEXT("Jul"), TEXT("Aug"), TEXT("Sep"), TEXT("Oct"), TEXT("Nov"), TEXT("Dec") };
				S.WhenText = FString::Printf(TEXT("%d %s %02d:%02d"), S.When.GetDay(), Months[FMath::Clamp(S.When.GetMonth() - 1, 0, 11)], S.When.GetHour(), S.When.GetMinute());
				const FString Pic = Path(Ch, S.Id, TEXT(".jpg"));
				if (Fm.FileExists(*Pic)) { S.PictureFile = Pic; }
				if (const TStrongObjectPtr<UTexture2D>* T = St.Pictures.Find(S.Id)) { S.Picture = T->Get(); }
				if (S.When > Newest) { Newest = S.When; NewestAt = Out.Num(); }
			}
			Out.Add(S);
		}
		if (Out.IsValidIndex(NewestAt)) { Out[NewestAt].bLatest = true; }
		Ch.SavesV = MoveTemp(Out);
	}

	/** The facts beside a save. */
	static void WriteFacts(FWbChain& Ch, FName Id, const FString& Name)
	{
		UWbGame* G = Ch.Game;
		const wbg::Core& C = G->Core();
		TSharedRef<FJsonObject> J = MakeShared<FJsonObject>();
		J->SetNumberField(TEXT("facts"), GWbSaveFacts);
		J->SetStringField(TEXT("name"), Name);
		J->SetStringField(TEXT("when"), FDateTime::Now().ToIso8601());
		J->SetNumberField(TEXT("age"), Ch.AgeV);
		J->SetStringField(TEXT("age_name"), Ch.AgesV.IsValidIndex(Ch.AgeV) ? Ch.AgesV[Ch.AgeV].Name : FString());
		J->SetNumberField(TEXT("hours"), Ch.HoursV);
		int32 Trains = 0;
		for (const wbg::TrainInfo& I : C.train_infos()) { Trains += I.has_engine ? 1 : 0; }
		J->SetNumberField(TEXT("trains"), Trains);
		J->SetNumberField(TEXT("towns"), Ch.TownsV.Num());
		int32 Open = 0, Total = 0;
		for (const FWbNode& N : Ch.NodesV) { Open += N.State == EWbNodeState::Open ? 1 : 0; Total += N.State != EWbNodeState::Later ? 1 : 0; }     // of this age (a later age's node is not counted)
		J->SetNumberField(TEXT("nodes_open"), Open);
		J->SetNumberField(TEXT("nodes_total"), Total);
		J->SetNumberField(TEXT("timber"), double(Ch.StockOf(Ch.GoodIndex(TEXT("timber")))));
		J->SetNumberField(TEXT("coal"), double(Ch.StockOf(Ch.GoodIndex(TEXT("coal")))));
		J->SetNumberField(TEXT("iron"), double(Ch.StockOf(Ch.GoodIndex(TEXT("iron")))));
		J->SetNumberField(TEXT("seed"), double(G->GetSeed()));
		J->SetNumberField(TEXT("tick"), double(C.tick()));
		J->SetNumberField(TEXT("speed"), G->GetSpeed());
		J->SetNumberField(TEXT("selected"), Ch.SelectedV);
		{     // n4-stock: the goods pinned in the stock tray, by id (interface state the facts have room for)
			TArray<TSharedPtr<FJsonValue>> Pins;
			for (const FName& P : G->Hud().StockPins()) { Pins.Add(MakeShared<FJsonValueString>(P.ToString())); }
			J->SetArrayField(TEXT("stock_pins"), Pins);
		}
		if (G->GetRig())
		{
			const FWbView& V = G->GetRig()->Target();
			J->SetNumberField(TEXT("cam_x"), V.Focus.X); J->SetNumberField(TEXT("cam_y"), V.Focus.Y);
			J->SetNumberField(TEXT("cam_yaw"), V.Yaw); J->SetNumberField(TEXT("cam_dist"), V.Dist);
		}
		FString Text;
		FJsonSerializer::Serialize(J, TJsonWriterFactory<>::Create(&Text));
		FFileHelper::SaveStringToFile(Text, *Path(Ch, Id, TEXT(".json")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	}

	/** After a load: the camera and the hours as they were. */
	static void ReadFacts(FWbChain& Ch, FName Id)
	{
		UWbGame* G = Ch.Game;
		FString Text;
		TSharedPtr<FJsonObject> J;
		Ch.HoursV = 0.0;
		G->Hud().SetStockPins(TArray<FName>());     // n4-stock: a save without pins has none
		if (!FFileHelper::LoadFileToString(Text, *Path(Ch, Id, TEXT(".json"))) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), J) || !J.IsValid())
		{
			if (G->GetRig()) { G->GetRig()->Place(FVector2D(G->Core().width() * 0.5, G->Core().height() * 0.5), -45.0, 40.0); }
			return;
		}
		J->TryGetNumberField(TEXT("hours"), Ch.HoursV);
		const TArray<TSharedPtr<FJsonValue>>* Pins = nullptr;
		if (J->TryGetArrayField(TEXT("stock_pins"), Pins) && Pins)
		{
			TArray<FName> Ids;
			for (const TSharedPtr<FJsonValue>& V : *Pins) { FString Sv; if (V.IsValid() && V->TryGetString(Sv) && !Sv.IsEmpty()) { Ids.Add(FName(*Sv)); } }
			G->Hud().SetStockPins(Ids);
		}
		double X = 0, Y = 0, Yaw = -45.0, Dist = 0;
		if (G->GetRig() && J->TryGetNumberField(TEXT("cam_x"), X) && J->TryGetNumberField(TEXT("cam_y"), Y) && J->TryGetNumberField(TEXT("cam_yaw"), Yaw) && J->TryGetNumberField(TEXT("cam_dist"), Dist) && Dist > 0)
		{
			G->GetRig()->Place(FVector2D(X / Wb::TileUU, -Y / Wb::TileUU), Yaw, 40.0);
			G->GetRig()->Target().Dist = Dist;
		}
	}

	/** The picture of a save: the world as the camera sees it now, without the interface, asked of the engine (it
	 *  arrives a frame later: FWbChain::OnShot). */
	static void AskPicture(FWbChain& Ch, FName Id)
	{
		FWbSaveState& St = State(Ch);
		if (St.bQuitting || FWbTune::Get().F(TEXT("save.picture"), 1.0f) < 0.5f || FScreenshotRequest::IsScreenshotRequested()) { return; }
		St.PictureFor = Id; St.PictureAsked = FPlatformTime::Seconds();
		FScreenshotRequest::RequestScreenshot(false);
	}

	static void MoveFiles(FWbChain& Ch, FName From, FName To)
	{
		IFileManager& Fm = IFileManager::Get();
		for (const TCHAR* Ext : { TEXT(".wbsave"), TEXT(".json"), TEXT(".jpg") })
		{
			const FString A = Path(Ch, From, Ext), B = Path(Ch, To, Ext);
			Fm.Delete(*B, false, true, true);
			if (Fm.FileExists(*A)) { Fm.Move(*B, *A, true, true); }
		}
		FWbSaveState& St = State(Ch);
		St.Pictures.Remove(To);
		if (TStrongObjectPtr<UTexture2D>* T = St.Pictures.Find(From)) { TStrongObjectPtr<UTexture2D> Keep = *T; St.Pictures.Remove(From); St.Pictures.Add(To, Keep); }
	}
};

const FWbSaveSlot* FWbChain::Save(FName Id) const
{
	for (const FWbSaveSlot& S : SavesV) { if (S.Id == Id) { return &S; } }
	return nullptr;
}

const FWbSaveSlot* FWbChain::LatestSave() const
{
	for (const FWbSaveSlot& S : SavesV) { if (S.bUsed && S.bLatest && S.bLoadable) { return &S; } }
	return nullptr;
}

UTexture2D* FWbChain::SavePicture(FName Id)
{
	FWbSaveState& St = FWbSaveImpl::State(*this);
	if (const TStrongObjectPtr<UTexture2D>* T = St.Pictures.Find(Id)) { return T->Get(); }
	const FWbSaveSlot* S = Save(Id);
	if (!S || S->PictureFile.IsEmpty()) { return nullptr; }
	UTexture2D* Tex = FImageUtils::ImportFileAsTexture2D(S->PictureFile);
	St.Pictures.Add(Id, TStrongObjectPtr<UTexture2D>(Tex));
	for (FWbSaveSlot& X : SavesV) { if (X.Id == Id) { X.Picture = Tex; } }
	return Tex;
}

void FWbChain::SetSaveName(int32 Slot, const FString& Name)
{
	if (Slot < 0 || Slot >= 5) { return; }
	FWbSaveState& St = FWbSaveImpl::State(*this);
	St.Names[Slot] = Name.Left(40);
	const FName Id = FWbSaveImpl::SlotId(false, Slot);
	// a used slot is renamed at once: its facts are written again with the new name
	FString Text;
	TSharedPtr<FJsonObject> J;
	const FString File = FWbSaveImpl::Path(*this, Id, TEXT(".json"));
	if (FFileHelper::LoadFileToString(Text, *File) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), J) && J.IsValid())
	{
		J->SetStringField(TEXT("name"), St.Names[Slot]);
		FString Out;
		FJsonSerializer::Serialize(J.ToSharedRef(), TJsonWriterFactory<>::Create(&Out));
		FFileHelper::SaveStringToFile(Out, *File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	}
	FWbSaveImpl::Scan(*this);
}

bool FWbChain::SaveTo(FName Id, FString* Why)
{
	if (!Game) { return false; }
	FWbSaveState& St = FWbSaveImpl::State(*this);
	const FString IdS = Id.ToString();
	const bool bAuto = IdS.StartsWith(TEXT("auto"));
	const int32 Slot = bAuto ? 0 : FMath::Clamp(FCString::Atoi(*IdS.RightChop(5)), 0, 4);
	const FName To = FWbSaveImpl::SlotId(bAuto, Slot);
	const double T0 = FPlatformTime::Seconds();
	const std::vector<uint8> Bytes = Game->Core().save();
	if (Bytes.empty()) { if (Why) { *Why = TEXT("The game could not be saved."); } return false; }
	IFileManager& Fm = IFileManager::Get();
	Fm.MakeDirectory(*St.Dir, true);
	// written beside its place first, then moved: a save cut short never replaces a good one
	const FString Tmp = St.Dir / TEXT("saving.tmp");
	if (!FFileHelper::SaveArrayToFile(TArrayView<const uint8>(Bytes.data(), int32(Bytes.size())), *Tmp))
	{
		if (Why) { *Why = TEXT("The save could not be written."); }
		UE_LOG(LogWb, Warning, TEXT("LogWb: save %s: could not write %s"), *IdS, *Tmp);
		return false;
	}
	if (bAuto)
	{
		// three kept: the oldest goes, the others move down
		FWbSaveImpl::MoveFiles(*this, FWbSaveImpl::SlotId(true, 1), FWbSaveImpl::SlotId(true, 2));
		FWbSaveImpl::MoveFiles(*this, FWbSaveImpl::SlotId(true, 0), FWbSaveImpl::SlotId(true, 1));
	}
	const FString File = FWbSaveImpl::Path(*this, To, TEXT(".wbsave"));
	Fm.Delete(*File, false, true, true);
	Fm.Delete(*FWbSaveImpl::Path(*this, To, TEXT(".jpg")), false, true, true);
	St.Pictures.Remove(To);
	if (!Fm.Move(*File, *Tmp, true, true)) { if (Why) { *Why = TEXT("The save could not be written."); } return false; }
	// its name: the player's for the slot, else the largest town's
	FString Name = bAuto ? FString() : St.Names[Slot];
	if (Name.IsEmpty())
	{
		int32 Most = -1;
		for (const FWbTown& T : TownsV) { if (T.Houses > Most) { Most = T.Houses; Name = T.Name; } }
		if (Name.IsEmpty()) { Name = bAuto ? TEXT("Autosave") : TEXT("Saved game"); }
	}
	FWbSaveImpl::WriteFacts(*this, To, Name);
	if (!bAuto) { St.LastSlot = Slot; }
	St.SinceAuto = 0.0;
	St.TickAtSave = Game->Core().tick(); St.bHaveTick = true;
	LastSavedAtV = FPlatformTime::Seconds();
	bLastSaveAuto = bAuto;
	++SavesWritten;
	UWbAudio::Ui(EWbUiSound::Saved, NAME_None, bAuto ? 0 : 1);     // sound-3: the autosave is the quieter one
	FWbSaveImpl::AskPicture(*this, To);
	PostWorld(EWbWorldEventKind::Saved, bAuto ? 0u : 1u, TEXT("save"), FIntPoint(-1, -1), FVector::ZeroVector);
	FWbSaveImpl::Scan(*this);
	UE_LOG(LogWb, Display, TEXT("LogWb: saved %s (%d bytes) in %.1f ms"), *To.ToString(), int32(Bytes.size()), (FPlatformTime::Seconds() - T0) * 1000.0);
	return true;
}

bool FWbChain::LoadFrom(FName Id, FString* Why)
{
	if (!Game) { return false; }
	FWbSaveState& St = FWbSaveImpl::State(*this);
	if (!St.bScanned) { FWbSaveImpl::Scan(*this); }
	FName From = Id;
	if (Id == TEXT("latest")) { const FWbSaveSlot* L = LatestSave(); if (!L) { if (Why) { *Why = TEXT("There is no saved game."); } return false; } From = L->Id; }
	const FString File = FWbSaveImpl::Path(*this, From, TEXT(".wbsave"));
	if (!IFileManager::Get().FileExists(*File)) { if (Why) { *Why = TEXT("There is no saved game there."); } return false; }
	// LoadGame resets the chain (Reset keeps the saves); a refused file leaves the game as it was
	if (!Game->LoadGame(File)) { if (Why) { *Why = TEXT("This save cannot be read."); } return false; }
	if (Game->GetWarmup()) { Game->GetWarmup()->EndTitle(); }     // from the title: its director lets the camera go
	FWbSaveImpl::ReadFacts(*this, From);
	St.SinceAuto = 0.0;
	St.TickAtSave = Game->Core().tick(); St.bHaveTick = true;
	bSaveOpen = false;
	Game->EnterGame();
	UE_LOG(LogWb, Display, TEXT("LogWb: loaded save %s"), *From.ToString());
	return true;
}

bool FWbChain::LoadReadyGate(FString* Why, bool bLate)
{
	if (!Game) { return false; }
	std::vector<uint8> B;
	// 3b: both kept as hex text in Content/Data, written by the core's headless on a map with works on it
	// (tools/game/saves/ready_gate.txt, age2_late.txt); the first falls back on step 2b's M11 game when its file is missing
	const FString HexName = bLate ? TEXT("save_s3b_age2_engines.hex") : TEXT("save_s3b_age1_gate.hex");
	if (!bLate && !FPaths::FileExists(Wb::DataDir() / HexName)) { B = wbg::Core::test_fixture("m11"); }
	else
	{
		FString Text;
		if (FFileHelper::LoadFileToString(Text, *(Wb::DataDir() / HexName)))
		{
			TArray<FString> Lines;
			Text.ParseIntoArrayLines(Lines);
			auto Nib = [](TCHAR Ch) { return uint8(Ch <= TEXT('9') ? Ch - TEXT('0') : (Ch | 0x20) - TEXT('a') + 10); };
			for (const FString& L : Lines) { if (L.StartsWith(TEXT("#"))) { continue; } for (int32 i = 0; i + 1 < L.Len(); i += 2) { B.push_back(uint8(Nib(L[i]) << 4 | Nib(L[i + 1]))); } }
		}
	}
	const FString File = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Ready") / (bLate ? TEXT("second_age_engines.wbsave") : TEXT("first_age_gate.wbsave")));
	if (B.empty() || !FFileHelper::SaveArrayToFile(TArrayView<const uint8>(B.data(), int32(B.size())), *File)) { if (Why) { *Why = TEXT("This save cannot be read."); } return false; }
	if (!Game->LoadGame(File)) { if (Why) { *Why = TEXT("This save cannot be read."); } return false; }
	if (Game->GetWarmup()) { Game->GetWarmup()->EndTitle(); }
	FWbSaveState& St = FWbSaveImpl::State(*this);
	St.SinceAuto = 0.0;
	St.TickAtSave = Game->Core().tick(); St.bHaveTick = true;
	bSaveOpen = false;
	bReadyCamPending = true;
	Game->EnterGame();
	UE_LOG(LogWb, Display, TEXT("LogWb: loaded the ready game: %s"), bLate ? TEXT("the second age, its engines") : TEXT("the first age, at its gate"));
	return true;
}

namespace
{
	const TCHAR* Ready3Hex(int32 Which) { return Which == 3 ? TEXT("save_s4a_age3_turn.hex") : TEXT("save_s4a_age3_town.hex"); }
}

bool FWbChain::HasReady3(int32 Which) { return FPaths::FileExists(Wb::DataDir() / Ready3Hex(Which)); }

bool FWbChain::LoadReady3(int32 Which, FString* Why)
{
	// step 4a: a save kept as hex text in Content/Data (written by the core's pace model through wb_headless)
	if (!Game) { return false; }
	std::vector<uint8> B;
	FString Text;
	if (FFileHelper::LoadFileToString(Text, *(Wb::DataDir() / Ready3Hex(Which))))
	{
		TArray<FString> Lines;
		Text.ParseIntoArrayLines(Lines);
		auto Nib = [](TCHAR Ch) { return uint8(Ch <= TEXT('9') ? Ch - TEXT('0') : (Ch | 0x20) - TEXT('a') + 10); };
		for (const FString& L : Lines) { if (L.StartsWith(TEXT("#"))) { continue; } for (int32 i = 0; i + 1 < L.Len(); i += 2) { B.push_back(uint8(Nib(L[i]) << 4 | Nib(L[i + 1]))); } }
	}
	const FString File = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Ready") / (Which == 3 ? TEXT("third_age_begins.wbsave") : TEXT("third_age.wbsave")));
	if (B.empty() || !FFileHelper::SaveArrayToFile(TArrayView<const uint8>(B.data(), int32(B.size())), *File)) { if (Why) { *Why = TEXT("This save cannot be read."); } return false; }
	if (!Game->LoadGame(File)) { if (Why) { *Why = TEXT("This save cannot be read."); } return false; }
	if (Game->GetWarmup()) { Game->GetWarmup()->EndTitle(); }
	FWbSaveState& St = FWbSaveImpl::State(*this);
	St.SinceAuto = 0.0;
	St.TickAtSave = Game->Core().tick(); St.bHaveTick = true;
	bSaveOpen = false;
	bReadyCamPending = true; ReadyCamKind = Which;
	Game->EnterGame();
	UE_LOG(LogWb, Display, TEXT("LogWb: loaded the ready game: %s"), Which == 3 ? TEXT("the third age begins") : TEXT("the third age"));
	return true;
}

bool FWbChain::OnShot(int32 Width, int32 Height, const TArray<FColor>& Pixels)
{
	FWbSaveState& St = FWbSaveImpl::State(*this);
	if (St.PictureFor.IsNone()) { return false; }
	const FName Id = St.PictureFor;
	St.PictureFor = NAME_None;
	if (FPlatformTime::Seconds() - St.PictureAsked > 5.0 || Width < 8 || Height < 8) { return true; }
	// small: 480 across, the view's own shape. Made smaller, packed and written off the game thread (the frame is 20 MB
	// at the 3440 x 1440: the autosave must not be felt); the list is read again when the file stands.
	const int32 W = 480, H = FMath::Clamp(FMath::RoundToInt(480.0f * Height / Width), 120, 480);
	const FString File = FWbSaveImpl::Path(*this, Id, TEXT(".jpg"));
	const FString SaveFile = FWbSaveImpl::Path(*this, Id, TEXT(".wbsave"));
	TWeakPtr<FWbSaveState> Alive = SaveState;
	FWbChain* Self = this;
	Async(EAsyncExecution::ThreadPool, [Pixels, Width, Height, W, H, File, SaveFile, Id, Alive, Self]()
	{
		TArray<FColor> Small;
		FImageUtils::ImageResize(Width, Height, Pixels, W, H, Small, false, true);
		for (FColor& C : Small) { C.A = 255; }
		TArray64<uint8> Jpg;
		FImageUtils::CompressImage(Jpg, TEXT("jpg"), FImageView(Small.GetData(), W, H), 85);
		const bool bWritten = Jpg.Num() > 0 && IFileManager::Get().FileExists(*SaveFile) && FFileHelper::SaveArrayToFile(Jpg, *File);
		const int64 Bytes = Jpg.Num();
		AsyncTask(ENamedThreads::GameThread, [bWritten, Bytes, File, Id, Alive, Self]()
		{
			if (!bWritten || !Alive.IsValid()) { return; }     // the game is gone (quit) or the save was replaced meanwhile
			++Self->PicturesWritten;
			Alive.Pin()->Pictures.Remove(Id);
			FWbSaveImpl::Scan(*Self);
			UE_LOG(LogWb, Display, TEXT("LogWb: save picture %s (%lld bytes)"), *File, (long long)Bytes);
		});
	});
	return true;
}

void FWbChain::SaveOnQuit()
{
	if (!Game) { return; }
	FWbSaveState& St = FWbSaveImpl::State(*this);
	if (!St.bAuto || !Game->InGame() || Game->IsDemo()) { return; }
	if (St.bHaveTick && St.TickAtSave == Game->Core().tick()) { return; }     // nothing played since the last save
	if (!St.bHaveTick && Game->Core().tick() < 30 * 20) { return; }           // a map hardly looked at
	// no frame comes after this one: the picture of the autosave before it stands in (a few minutes old at most)
	const FString Before = FWbSaveImpl::Path(*this, TEXT("auto_0"), TEXT(".jpg"));
	TArray<uint8> Old;
	const bool bHad = FFileHelper::LoadFileToArray(Old, *Before, FILEREAD_Silent);
	St.bQuitting = true;
	if (SaveTo(TEXT("auto_0")) && bHad) { FFileHelper::SaveArrayToFile(Old, *Before); }
	St.bQuitting = false;
}

void FWbChain::TickSaves(float Dt)
{
	if (!Game) { return; }
	FWbSaveState& St = FWbSaveImpl::State(*this);
	if (!St.bScanned) { FWbSaveImpl::Scan(*this); }
	// the ready game: once its towns are known, the camera on the largest (trains running through it)
	if (bReadyCamPending && TownsV.Num() > 0 && Game->GetRig())
	{
		bReadyCamPending = false;
		const FWbTown* Big = nullptr;
		for (const FWbTown& T : TownsV) { if (!Big || T.Houses > Big->Houses) { Big = &T; } }
		// step 4a: "The third age begins": over the town the turn will glide to (the served town nearest a refinery to
		// come is not known before the turn: the largest served town) at 30 tiles; "The third age": the largest city
		// and its station at 20 tiles
		if (Big && ReadyCamKind >= 3)
		{
			FVector2D P(Big->Centre.X + 0.5, Big->Centre.Y + 0.5);
			double Across = ReadyCamKind == 3 ? 30.0 : 20.0;
			bool bWorksView = false;
			if (ReadyCamKind == 4)
			{
				// s4a-game-c (the plan: "opens on a view with no diesel"): on the served refinery (else cement
				// works) nearest a town, its trains of oil and diesel in view, the town's 1950s ring behind it
				double Wd = 1e18;
				for (const FWbSite& S : SitesV)
				{
					const bool bRef = S.KindId == TEXT("refinery"), bCem = S.KindId == TEXT("cement_works");
					if (S.Kind != EWbSiteKind::Works || !(bRef || bCem) || !S.bServed) { continue; }
					const FVector2D M((S.Tiles.Min.X + S.Tiles.Max.X) * 0.5, (S.Tiles.Min.Y + S.Tiles.Max.Y) * 0.5);
					for (const FWbTown& T : TownsV)
					{
						const FVector2D Tc(T.Centre.X + 0.5, T.Centre.Y + 0.5);
						const double D = FVector2D::Distance(M, Tc) + (bRef ? 0.0 : 12.0) - FMath::Min(T.Houses, 60) * 0.2;
						if (D < Wd) { Wd = D; P = M + (Tc - M).GetSafeNormal() * FMath::Min(6.0, FVector2D::Distance(M, Tc) * 0.3); bWorksView = true; }
					}
				}
				if (bWorksView) { Across = 24.0; }
			}
			if (ReadyCamKind == 4 && !bWorksView)
			{
				double Bd = 1e18;
				for (const FWbSite& S : SitesV)
				{
					if (S.Kind != EWbSiteKind::Station) { continue; }
					const FVector2D M((S.Tiles.Min.X + S.Tiles.Max.X) * 0.5, (S.Tiles.Min.Y + S.Tiles.Max.Y) * 0.5);
					const double D = FVector2D::Distance(M, P);
					if (D < Bd && D < 14.0) { Bd = D; P = (FVector2D(Big->Centre.X + 0.5, Big->Centre.Y + 0.5) + M) * 0.5; }
				}
			}
			Game->GetRig()->Place(P, Game->GetRig()->GetView().Yaw, Across);
		}
		else if (Big) { const FVector F = Wb::ToUE(Big->Centre.X + 0.5, Big->Centre.Y + 0.5, 0.0); Game->GetRig()->Target().Focus.X = F.X; Game->GetRig()->Target().Focus.Y = F.Y; }
		ReadyCamKind = 0;
	}
	// a new map: nothing of it is saved yet
	const uint64 TickNow = Game->Core().tick();
	if (TickNow < St.LastTick && !(St.bHaveTick && St.TickAtSave == TickNow)) { St.bHaveTick = false; St.SinceAuto = 0.0; }
	St.LastTick = TickNow;
	// scripts: the clock run faster (`warp N`: N times Normal), in whole core ticks beside the game's own
	if (ScriptWarp > 1 && Game->GetSpeed() > 0)
	{
		St.WarpDebt += FMath::Clamp(double(Dt), 0.0, 0.1) * 30.0 * FMath::Max(0, ScriptWarp - Game->GetSpeed());
		int32 Steps = 0;
		while (St.WarpDebt >= 1.0 && Steps < 4000) { Game->Core().step(); St.WarpDebt -= 1.0; ++Steps; }
		if (Steps >= 4000) { St.WarpDebt = 0.0; }
	}
	const bool bPlaying = Game->InGame() && !Game->IsDemo() && Game->GetScreen() == EWbScreen::None;
	if (bPlaying && Game->GetSpeed() > 0) { HoursV += FMath::Clamp(double(Dt), 0.0, 0.25) / 3600.0; St.SinceAuto += FMath::Clamp(double(Dt), 0.0, 0.25); }
	const double Every = FWbTune::Get().F(TEXT("save.auto_s"), 300.0f);
	AutosaveInV = float(FMath::Max(0.0, Every - St.SinceAuto));
	if (St.bAuto && bPlaying && St.SinceAuto >= Every)
	{
		St.SinceAuto = 0.0;
		// not in the middle of a drag: the next quiet frame
		if (!St.bHaveTick || St.TickAtSave != Game->Core().tick()) { SaveTo(TEXT("auto_0")); }
	}
}

bool FWbChain::ActionSave(const FString& Id)
{
	if (!Game) { return false; }
	// a new map from the menu while a game is in play: the game played so far is kept as an autosave first
	if (Id == TEXT("menu_newmap") || Id == TEXT("newmap")) { SaveOnQuit(); return false; }
	if (Id == TEXT("save_open")) { bSaveOpen = !bSaveOpen; if (bSaveOpen) { FWbSaveImpl::Scan(*this); } return true; }
	if (Id == TEXT("save_close")) { bSaveOpen = false; return true; }
	if (Id == TEXT("save_quick")) { SaveTo(FWbSaveImpl::SlotId(false, FWbSaveImpl::State(*this).LastSlot)); return true; }
	if (Id == TEXT("save_auto")) { SaveTo(TEXT("auto_0")); return true; }
	if (Id.StartsWith(TEXT("save_slot_"))) { SaveTo(FName(*Id.RightChop(5))); return true; }
	if (Id == TEXT("save_continue")) { LoadFrom(TEXT("latest")); return true; }
	if (Id == TEXT("load_ready_gate")) { LoadReadyGate(); return true; }
	if (Id == TEXT("load_ready_late")) { LoadReadyGate(nullptr, true); return true; }
	if (Id == TEXT("load_ready_age3_turn")) { LoadReady3(3); return true; }     // step 4a
	if (Id == TEXT("load_ready_age3_town")) { LoadReady3(4); return true; }
	if (Id.StartsWith(TEXT("load_slot_")) || Id.StartsWith(TEXT("load_auto_"))) { LoadFrom(FName(*Id.RightChop(5))); return true; }
	if (Id.StartsWith(TEXT("save_delete_")))
	{
		const FName Which(*Id.RightChop(12));
		for (const TCHAR* Ext : { TEXT(".wbsave"), TEXT(".json"), TEXT(".jpg") }) { IFileManager::Get().Delete(*FWbSaveImpl::Path(*this, Which, Ext), false, true, true); }
		FWbSaveImpl::State(*this).Pictures.Remove(Which);
		FWbSaveImpl::Scan(*this);
		return true;
	}
	if (Id == TEXT("save_auto_on") || Id == TEXT("save_auto_off")) { FWbSaveImpl::State(*this).bAuto = Id == TEXT("save_auto_on"); return true; }
	return false;
}
