// The game side of the menus (the screens are WbUiScreens.cpp): the player's settings, kept in a file and
// applied at once; saved games with their picture and what the menus say about them; a new game from
// Marlvale or from a county made from a seed; the world under the main menu and its drifting camera.
#include "Ui/WbUiSubsystem.h"
#include "WbLoading.h"
#include "Ui/WbUiLang.h"
#if __has_include("WbRegionMaker.h")
#include "WbRegionMaker.h"      // perf-cpu: the region made for any year on its own thread
#define WB_UI_REGION_MAKER 1
#else
#define WB_UI_REGION_MAKER 0
#endif
#include "Ui/WbUi.h"
#include "Ui/WbUiWorldState.h"
#include "WbAudioEvents.h"
#include "WbCamera.h"
#include "WbCommon.h"
#include "WbGameMode.h"
#include "WbGroundCover.h"
#include "WbRailWorld.h"
#include "WbSimBridge.h"
#include "WbTune.h"
#include "WbUiSimHost.h"

#include "Async/Async.h"
#include "Dom/JsonObject.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/GameUserSettings.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "ImageUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/SecureHash.h"
#include "Modules/ModuleManager.h"
#include "HAL/PlatformProcess.h"
#include "RHI.h"
#include "Scalability.h"
#include "WbGraphics.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UnrealClient.h"

#include <string>

bool GWbUiInGame = false;
double GWbNewGameAt = -1.0;      // night 4: when a new game (county, region, showcase) was asked for: its world gets the crash rule
FString GWbUiNote;
bool GWbUiMenuFellBack = false;

namespace
{
	// ---- process-wide: what carries over a change of world ----
	struct FLoadedView { bool bOn = false; FVector2D Look = FVector2D::ZeroVector; double Bearing = 0.0, Pitch = 40.0, Dist = 640.0; };
	FLoadedView GWbLoadedView;
	FString GWbMapName = TEXT("Marlvale");      // the county of the game being played, as the saves name it

	FKey* CamKeys() { static FKey Keys[14]; return Keys; }      // NumWorldKeys
	// The world's keys, by the index the world reads them with (AWbCameraPawn::KeyFor(i, default)): 11 and 12 are the
	// building engineer's (night 3): go to the selection, and turn a station or depot before placing it.
	constexpr int32 NumWorldKeys = 14;      // 13: hold for a road with one corner (Engine A, night 3)
	const TCHAR* const CamKeyIds[NumWorldKeys] = { TEXT("cam.fwd"), TEXT("cam.back"), TEXT("cam.left"), TEXT("cam.right"), TEXT("cam.turn_left"), TEXT("cam.turn_right"),
		TEXT("cam.tilt_up"), TEXT("cam.tilt_down"), TEXT("cam.zoom_in"), TEXT("cam.zoom_out"), TEXT("cam.home"), TEXT("cam.focus"), TEXT("opt.rotate"), TEXT("opt.straight") };

	bool IsScriptRun() { FString V; return FParse::Value(FCommandLine::Get(), TEXT("wbuiscript="), V); }
	/** A scripted run starts from the default settings unless it is the test of keeping them (-wbkeepsettings). */
	bool ReadsSettings() { return !IsScriptRun() || FParse::Param(FCommandLine::Get(), TEXT("wbkeepsettings")); }
	FString UiDir() { return FPaths::ProjectSavedDir() / TEXT("Ui"); }

	/**
	 * The made counties' cache tag: which generator made a county. A county is kept by its seed, size and year and this
	 * tag, which hashes the content tables it is made from (content/*.wb*, not the maps) and the build of the core
	 * that made it (the WaybillCore module's binary, or the game's executable when the modules are built into it: its
	 * name, time and size). The first time in a session, every county in the cache made by another generator is deleted:
	 * after an update the same seed makes the county the new generator makes, never an old one kept from before.
	 * Game thread only (it runs before any county job starts).
	 */
	const FString& CountyCacheTag()
	{
		static FString Tag;
		if (!Tag.IsEmpty()) { return Tag; }
		FMD5 Md5;
		const FString ContentDir = Wb::DataDir() / TEXT("content");
		TArray<FString> Files;
		IFileManager::Get().FindFiles(Files, *(ContentDir / TEXT("*.wb*")), true, false);
		Files.Sort();
		for (const FString& F : Files)
		{
			TArray<uint8> Bytes;
			if (FFileHelper::LoadFileToArray(Bytes, *(ContentDir / F))) { Md5.Update(Bytes.GetData(), Bytes.Num()); }
		}
		FString Bin;
#if !IS_MONOLITHIC   // integration: a module's own file exists only in modular (editor) builds; the game target is one executable
		Bin = FModuleManager::Get().GetModuleFilename(TEXT("WaybillCore"));
#endif
		if (Bin.IsEmpty() || !FPaths::FileExists(Bin)) { Bin = FPlatformProcess::ExecutablePath(); }
		const FString Build = FString::Printf(TEXT("%s|%lld|%lld"), *FPaths::GetCleanFilename(Bin), IFileManager::Get().GetTimeStamp(*Bin).GetTicks(), IFileManager::Get().FileSize(*Bin));
		const FTCHARToUTF8 BuildUtf8(*Build);
		Md5.Update(reinterpret_cast<const uint8*>(BuildUtf8.Get()), BuildUtf8.Length());
		uint8 Digest[16];
		Md5.Final(Digest);
		Tag = BytesToHex(Digest, 4).ToLower();
		// Counties of any other generator go.
		const FString Counties = FPaths::ConvertRelativePathToFull(UiDir() / TEXT("counties"));
		TArray<FString> Made;
		IFileManager::Get().FindFiles(Made, *(Counties / TEXT("county_*.wbmap")), true, false);
		int32 Gone = 0;
		for (const FString& F : Made)
		{
			if (!F.EndsWith(TEXT("_") + Tag + TEXT(".wbmap")) && IFileManager::Get().Delete(*(Counties / F))) { ++Gone; }
		}
		UE_LOG(LogWb, Display, TEXT("LogWb: interface: made counties are kept for generator %s (%d files; %d from other generators deleted)"), *Tag, Made.Num() - Gone, Gone);
		return Tag;
	}
	/** Scripted runs keep their settings apart: a test never changes what the player chose. */
	FString SettingsPath() { return UiDir() / (IsScriptRun() ? TEXT("settings.script.json") : TEXT("settings.json")); }

	// ---- the settings file: every field by name ----
	struct FIntField { const TCHAR* Name; int32 FWbSettings::*Field; };
	struct FBoolField { const TCHAR* Name; bool FWbSettings::*Field; };
	const FIntField IntFields[] = {
		{ TEXT("windowMode"), &FWbSettings::WindowMode }, { TEXT("resX"), &FWbSettings::ResX }, { TEXT("resY"), &FWbSettings::ResY }, { TEXT("frameCap"), &FWbSettings::FrameCap },
		{ TEXT("shadows"), &FWbSettings::Shadows }, { TEXT("gi"), &FWbSettings::Gi }, { TEXT("cover"), &FWbSettings::Cover }, { TEXT("life"), &FWbSettings::Life },
		{ TEXT("aa"), &FWbSettings::Aa }, { TEXT("viewDistance"), &FWbSettings::ViewDist }, { TEXT("textures"), &FWbSettings::Textures }, { TEXT("scale"), &FWbSettings::ScalePct }, { TEXT("labels"), &FWbSettings::Labels },
		{ TEXT("panSpeed"), &FWbSettings::PanPct }, { TEXT("turnSpeed"), &FWbSettings::TurnPct }, { TEXT("zoomSpeed"), &FWbSettings::ZoomPct },
		{ TEXT("autosaveMonths"), &FWbSettings::AutosaveMonths }, { TEXT("startSpeed"), &FWbSettings::StartSpeed }, { TEXT("units"), &FWbSettings::Units },
		{ TEXT("master"), &FWbSettings::Master }, { TEXT("music"), &FWbSettings::Music }, { TEXT("effects"), &FWbSettings::Effects }, { TEXT("ambience"), &FWbSettings::Ambience },
		{ TEXT("chosen"), &FWbSettings::Chosen }, { TEXT("minScreen"), &FWbSettings::MinScreenPct }, { TEXT("lineBuilds"), &FWbSettings::LineBuilds }, { TEXT("language"), &FWbSettings::Language },
		{ TEXT("seeThrough"), &FWbSettings::SeeThrough } };   // see
	const FBoolField BoolFields[] = {
		{ TEXT("vsyncOn"), &FWbSettings::bVSync }, { TEXT("light"), &FWbSettings::bLight }, { TEXT("blur"), &FWbSettings::bBlur }, { TEXT("edgeScroll"), &FWbSettings::bEdgeScroll },
		{ TEXT("invertTurn"), &FWbSettings::bInvertTurn }, { TEXT("invertZoom"), &FWbSettings::bInvertZoom }, { TEXT("holdRefresh"), &FWbSettings::bHoldRefresh }, { TEXT("guide"), &FWbSettings::bGuide }, { TEXT("crashes"), &FWbSettings::bCrashes } };

	bool ReadSettings(FWbSettings& S)
	{
		FString Text;
		TSharedPtr<FJsonObject> R;
		if (!FFileHelper::LoadFileToString(Text, *SettingsPath()) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), R) || !R.IsValid()) { return false; }
		for (const FIntField& F : IntFields) { double V = 0.0; if (R->TryGetNumberField(F.Name, V)) { S.*F.Field = int32(V); } }
		for (const FBoolField& F : BoolFields) { R->TryGetBoolField(F.Name, S.*F.Field); }
		const TSharedPtr<FJsonObject>* Keys = nullptr;
		if (R->TryGetObjectField(TEXT("keys"), Keys))
		{
			for (const auto& KV : (*Keys)->Values)
			{
				const FKey Key(*KV.Value->AsString());
				if (Key.IsValid()) { S.Keys.Add(FName(*KV.Key), Key); }
			}
		}
		S.ScalePct = FMath::Clamp(S.ScalePct, 75, 150);
		return true;
	}

	// ---- values the game had before the settings touched them ----
	float TuneBase(const TCHAR* Key, float Default)
	{
		static TMap<FString, float> Base;
		if (const float* V = Base.Find(Key)) { return *V; }
		return Base.Add(Key, FWbTune::Get().F(Key, Default));
	}
	void SetTune(const TCHAR* Key, float Value) { FWbTune::Get().Set(Key, FString::SanitizeFloat(Value)); }
	/** A console variable at a level, or back at the value the game gave it (bMade). */
	void Cvar(const TCHAR* Name, float Value, bool bMade)
	{
		static TMap<FString, FString> Made;
		IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(Name);
		if (!V) { return; }
		if (!Made.Contains(Name)) { Made.Add(Name, V->GetString()); }
		if (bMade) { V->Set(*Made[Name], ECVF_SetByCode); }
		else { V->Set(Value, ECVF_SetByCode); }
	}
	/** The settings a world reads while it is built: the density of the ground cover. */
	void ApplyBuildTunes(const FWbSettings& S)
	{
		static const float Share[4] = { 0.3f, 0.55f, 0.8f, 1.0f };
		const float Base = TuneBase(TEXT("cover.density"), 1.0f);
		if ((S.Chosen & 2) != 0 || FWbTune::Get().F(TEXT("cover.density"), 1.0f) != Base) { SetTune(TEXT("cover.density"), Base * Share[FMath::Clamp(S.Cover, 0, 3)]); }
	}

	FString JStr(const TSharedPtr<FJsonObject>& O, const TCHAR* F) { FString S; if (O.IsValid()) { O->TryGetStringField(F, S); } return S; }
	double JNum(const TSharedPtr<FJsonObject>& O, const TCHAR* F, double D = 0.0) { double V = D; if (O.IsValid()) { O->TryGetNumberField(F, V); } return V; }
	TSharedPtr<FJsonObject> ReadJson(const FString& Path)
	{
		FString Text;
		TSharedPtr<FJsonObject> R;
		if (!FFileHelper::LoadFileToString(Text, *Path) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), R)) { return nullptr; }
		return R;
	}
	bool WriteJson(const TSharedRef<FJsonObject>& O, const FString& Path)
	{
		FString Json;
		FJsonSerializer::Serialize(O, TJsonWriterFactory<>::Create(&Json));
		return FFileHelper::SaveStringToFile(Json, *Path);
	}

	/** A saved game's file name from what the player called it. */
	FString Slug(const FString& Name)
	{
		FString Out;
		for (TCHAR C : Name)
		{
			if (FChar::IsAlnum(C)) { Out.AppendChar(FChar::ToLower(C)); }
			else if (Out.Len() > 0 && Out[Out.Len() - 1] != TEXT('_')) { Out.AppendChar(TEXT('_')); }
		}
		Out.RemoveFromEnd(TEXT("_"));
		Out = Out.Left(40);
		// Names the game keeps for its own saves are not the player's.
		if (Out.IsEmpty() || Out == TEXT("quicksave") || Out.StartsWith(TEXT("auto_"))) { Out = TEXT("save_") + Out; }
		return Out;
	}

	/** When a save was written, as a person says it: "Today, 23:40", "Yesterday, 21:02", "12 Nov, 19:30". */
	FString RealTime(const FDateTime& Utc)
	{
		const FDateTime Local = Utc + (FDateTime::Now() - FDateTime::UtcNow());
		const FDateTime Today = FDateTime::Now().GetDate();
		static const TCHAR* Months[] = { TEXT("Jan"), TEXT("Feb"), TEXT("Mar"), TEXT("Apr"), TEXT("May"), TEXT("Jun"), TEXT("Jul"), TEXT("Aug"), TEXT("Sep"), TEXT("Oct"), TEXT("Nov"), TEXT("Dec") };
		const FString Clock = FString::Printf(TEXT("%02d:%02d"), Local.GetHour(), Local.GetMinute());
		if (Local.GetDate() == Today) { return TEXT("Today, ") + Clock; }
		if (Local.GetDate() == Today - FTimespan::FromDays(1.0)) { return TEXT("Yesterday, ") + Clock; }
		if (Local.GetYear() == Today.GetYear()) { return FString::Printf(TEXT("%d %s, %s"), Local.GetDay(), Months[Local.GetMonth() - 1], *Clock); }
		return FString::Printf(TEXT("%d %s %d"), Local.GetDay(), Months[Local.GetMonth() - 1], Local.GetYear());
	}

	/**
	 * When a save was written: the exact moment its sidecar keeps (a file's time stamp can be a whole second, and
	 * a quick save and the autosave made on leaving can fall in the same one), else the file's time stamp.
	 */
	FDateTime SaveTime(const FString& Base)
	{
		FString Text, Ticks;
		TSharedPtr<FJsonObject> J;
		if (FFileHelper::LoadFileToString(Text, *(FWbSimBridge::SaveDir() / (Base + TEXT(".json")))) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), J) && J.IsValid()
			&& J->TryGetStringField(TEXT("savedAt"), Ticks) && !Ticks.IsEmpty())
		{
			return FDateTime(FCString::Strtoi64(*Ticks, nullptr, 10));
		}
		return IFileManager::Get().GetTimeStamp(*(FWbSimBridge::SaveDir() / (Base + TEXT(".wbsave"))));
	}

	/** The newest saved game that is there, or empty. */
	FString NewestSave()
	{
		TArray<FString> Files;
		IFileManager::Get().FindFiles(Files, *(FWbSimBridge::SaveDir() / TEXT("*.wbsave")), true, false);
		FString Best;
		FDateTime BestTime = FDateTime::MinValue();
		for (const FString& F : Files)
		{
			const FDateTime T = SaveTime(FPaths::GetBaseFilename(F));
			if (T > BestTime) { BestTime = T; Best = FPaths::GetBaseFilename(F); }
		}
		return Best;
	}

	/** Where the main menu stands: the world of the newest saved game, or Marlvale; the travel options for it. */
	FString MenuWorldOptions()
	{
		const FString Newest = NewestSave();
		if (!Newest.IsEmpty()) { return TEXT("load=") + Newest; }
		return FString(TEXT("map=")) + (FPaths::FileExists(Wb::DataDir() / TEXT("content") / TEXT("maps") / TEXT("marlvale.wbmap")) ? TEXT("marlvale") : TEXT("hollowbrook"));
	}

	UTexture2D* MakeTexture(const TArray<uint8>& Bgra, int32 W, int32 H)
	{
		UTexture2D* Tex = UTexture2D::CreateTransient(W, H, PF_B8G8R8A8, NAME_None, TConstArrayView64<uint8>(Bgra.GetData(), Bgra.Num()));
		if (!Tex) { return nullptr; }
		Tex->SRGB = true;
		Tex->Filter = TF_Trilinear;
		Tex->AddressX = TA_Clamp; Tex->AddressY = TA_Clamp;
		Tex->UpdateResource();
		return Tex;
	}
}

bool WbUiTakeLoadedView(FWbCamPose& Pose)
{
	if (!GWbLoadedView.bOn) { return false; }
	GWbLoadedView.bOn = false;
	Pose.Look = GWbLoadedView.Look; Pose.Bearing = GWbLoadedView.Bearing; Pose.Pitch = GWbLoadedView.Pitch; Pose.Dist = GWbLoadedView.Dist;
	return true;
}

bool UWbUiSubsystem::SetSettingByName(const FString& Name, int32 Value)
{
	for (const FIntField& F : IntFields) { if (Name == F.Name) { Ui->Set.*F.Field = Value; Ui->Set.Chosen |= 0x3F; ApplySettings(-1, false); return true; } }
	for (const FBoolField& F : BoolFields) { if (Name == F.Name) { Ui->Set.*F.Field = Value != 0; Ui->Set.Chosen |= 0x3F; ApplySettings(-1, false); return true; } }
	return false;
}

double UWbUiSubsystem::SpeedPerMs() const { return Ui && Ui->Set.Units == 1 ? 2.2369363 : 3.6; }

void UWbUiSubsystem::MenuWorld(FString& InOutMap, FString& OutSave)
{
	FWbSettings S;
	if (ReadsSettings()) { ReadSettings(S); }
	ApplyBuildTunes(S);
	const TCHAR* Cmd = FCommandLine::Get();
	FString V;
	// -wbplainstart: a scripted run that starts as the player's game does (the test of the main menu's world).
	const bool bScriptPlain = FParse::Param(Cmd, TEXT("wbplainstart"));
	const bool bNamed = FParse::Value(Cmd, TEXT("map="), V) || FParse::Value(Cmd, TEXT("load="), V) || (FParse::Value(Cmd, TEXT("wbuiscript="), V) && !bScriptPlain) || FParse::Value(Cmd, TEXT("wbmode="), V)
		|| FParse::Value(Cmd, TEXT("rail="), V) || FParse::Value(Cmd, TEXT("gallery="), V) || FParse::Param(Cmd, TEXT("gallery")) || FParse::Param(Cmd, TEXT("wxscene"))
		|| FParse::Param(Cmd, TEXT("wbdemo")) || FParse::Param(Cmd, TEXT("wbnostart")) || FParse::Param(Cmd, TEXT("standin"));
	if (bNamed || GWbUiInGame) { return; }
	const FString Options = MenuWorldOptions();
	if (Options.StartsWith(TEXT("load="))) { OutSave = Options.Mid(5); }
	else { InOutMap = Options.Mid(4); }
	UE_LOG(LogWb, Display, TEXT("LogWb: interface: the main menu stands over %s"), *Options);
}

// ------------------------------------------------------------------------------------------------ settings

void UWbUiSubsystem::LoadSettings()
{
	FWbSettings S;
	const bool bHave = ReadsSettings() && ReadSettings(S);
	// Display: what the window is now, until the player chooses otherwise.
	if (UGameUserSettings* Gus = GEngine ? GEngine->GetGameUserSettings() : nullptr; Gus && (S.Chosen & 1) == 0)
	{
		const EWindowMode::Type Wm = Gus->GetFullscreenMode();
		S.WindowMode = Wm == EWindowMode::Fullscreen ? 0 : Wm == EWindowMode::WindowedFullscreen ? 1 : 2;
		// (vsync is not taken from the window: builds before 2026-11-16 saved it off; FWbSettings has it on)
		const float Cap = Gus->GetFrameRateLimit();
		S.FrameCap = Cap <= 0.0f ? -1 : FMath::RoundToInt(Cap);
	}
	Ui->Set = S;
	// The window's vertical sync as the settings say, from the start (the setting is stored under a new name since
	// 2026-11-16, so an earlier build's "off" is not carried over: that one tore below the FreeSync range).
	if (UGameUserSettings* Gus = GEngine ? GEngine->GetGameUserSettings() : nullptr; Gus && Gus->IsVSyncEnabled() != S.bVSync && !FParse::Param(FCommandLine::Get(), TEXT("RenderOffscreen")))
	{
		Gus->SetVSyncEnabled(S.bVSync);
		Gus->ApplyNonResolutionSettings();
		Gus->SaveSettings();
	}
	// What the monitor offers, largest first.
	Ui->Resolutions.Reset();
	FScreenResolutionArray Modes;
	if (RHIGetAvailableResolutions(Modes, true))
	{
		for (const FScreenResolutionRHI& M : Modes)
		{
			const FIntPoint P(int32(M.Width), int32(M.Height));
			if (P.X >= 1280 && P.Y >= 720 && !Ui->Resolutions.Contains(P)) { Ui->Resolutions.Add(P); }
		}
		Ui->Resolutions.Sort([](const FIntPoint& A, const FIntPoint& B) { return A.X * A.Y > B.X * B.Y; });
	}
	UE_LOG(LogWb, Display, TEXT("LogWb: interface: settings %s (%s)"), bHave ? TEXT("read") : TEXT("at their defaults"), *SettingsPath());
}

void UWbUiSubsystem::SaveSettings() const
{
	const FWbSettings& S = Ui->Set;
	TSharedRef<FJsonObject> R = MakeShared<FJsonObject>();
	for (const FIntField& F : IntFields) { R->SetNumberField(F.Name, S.*F.Field); }
	for (const FBoolField& F : BoolFields) { R->SetBoolField(F.Name, S.*F.Field); }
	TSharedRef<FJsonObject> Keys = MakeShared<FJsonObject>();
	for (const auto& KV : S.Keys) { Keys->SetStringField(KV.Key.ToString(), KV.Value.GetFName().ToString()); }
	R->SetObjectField(TEXT("keys"), Keys);
	IFileManager::Get().MakeDirectory(*UiDir(), true);
	WriteJson(R, SettingsPath());
}

void UWbUiSubsystem::ApplySettings(int32 Tab, bool bStart)
{
	const FWbSettings& S = Ui->Set;
	// As the game starts only what the player changed is applied: a tab left alone keeps the game as it was made.
	auto Wants = [&](int32 T) { return (Tab == -1 || Tab == T) && (!bStart || (S.Chosen & (1 << T)) != 0); };
	const bool bOffscreen = FParse::Param(FCommandLine::Get(), TEXT("RenderOffscreen"));
	if (Wants(0))
	{
		if (UGameUserSettings* Gus = GEngine ? GEngine->GetGameUserSettings() : nullptr)
		{
			Gus->SetFullscreenMode(S.WindowMode == 0 ? EWindowMode::Fullscreen : S.WindowMode == 1 ? EWindowMode::WindowedFullscreen : EWindowMode::Windowed);
			Gus->SetScreenResolution(S.ResX > 0 && S.ResY > 0 ? FIntPoint(S.ResX, S.ResY) : Gus->GetDesktopResolution());
			float Cap = S.FrameCap > 0 ? float(S.FrameCap) : 0.0f;
			if (S.FrameCap == 0)
			{
				// Match the monitor: its fastest refresh at the desktop's size.
				FScreenResolutionArray Modes;
				uint32 Hz = 0;
				const FIntPoint Desk = Gus->GetDesktopResolution();
				if (RHIGetAvailableResolutions(Modes, false)) { for (const FScreenResolutionRHI& M : Modes) { if (int32(M.Width) == Desk.X && int32(M.Height) == Desk.Y) { Hz = FMath::Max(Hz, M.RefreshRate); } } }
				// perf-gpu (night 4): without vsync one frame under the refresh keeps a FreeSync/G-Sync monitor in its range
				// (59 steady on the build PC, where vsync held 53); with vsync the refresh itself.
				Cap = Hz > 0 ? float(Hz) : 60.0f;
				if (!S.bVSync) { Cap -= 1.0f; }
			}
			Gus->SetFrameRateLimit(Cap);
			Gus->SetVSyncEnabled(S.bVSync);
			// An offscreen run has no window to change: the choice is kept and shown, not applied.
			if (!bOffscreen) { Gus->ApplySettings(false); }
			UE_LOG(LogWb, Display, TEXT("LogWb: interface: display: mode %d, %dx%d, cap %.0f, vsync %d%s"), S.WindowMode, S.ResX, S.ResY, Cap, S.bVSync ? 1 : 0, bOffscreen ? TEXT(" (offscreen: kept, not applied)") : TEXT(""));
		}
	}
	// Quality pass: the frame-time governor is on unless the player turned it off, so it is set at every start (perf-gpu
	// owns what it does: WbGraphics::SetGovernor).
	if (Tab == -1 || Tab == 0)
	{
		WbGraphics::SetGovernor(S.bHoldRefresh, 0.0f, S.MinScreenPct);
		// "No limit" means no limit: the governor puts a refresh - 1 cap wherever the limit is 0 (perf-gpu).
		if (S.FrameCap == -1 && Wants(0)) { if (IConsoleVariable* MaxFps = IConsoleManager::Get().FindConsoleVariable(TEXT("t.MaxFPS"))) { MaxFps->Set(0.0f, ECVF_SetByCode); } }
	}
	// big maps and memory: a player who never chose graphics gets the preset for the card's memory (an 8 GB card Medium,
	// 12 GB High); the game as it was made needs 14 GB or more. The settings screen then shows that preset.
	if (bStart && (S.Chosen & 2) == 0 && !bOffscreen)
	{
		const int32 R = WbGraphics::Recommended();
		if (R < 3)
		{
			FWbSettings& W = Ui->Set;
			W.Shadows = W.Gi = W.Cover = W.Life = W.Aa = W.ViewDist = W.Textures = R;
			UE_LOG(LogWb, Display, TEXT("LogWb: graphics: %lld MB of video memory: the %s preset until the player chooses"), WbGraphics::VideoMemoryMB(), R == 2 ? TEXT("High") : R == 1 ? TEXT("Medium") : TEXT("Low"));
			ApplySettings(1, false);
		}
	}
	if (Wants(1))
	{
		WbGraphics::Apply(S.Gi, S.Textures, S.ViewDist);   // big maps and memory: ray tracing, streaming pools, the land's detail
		// Shadows: the virtual shadow maps' resolution and the soft shadows' rays, the costliest part of the frame.
		const int32 Sh = FMath::Clamp(S.Shadows, 0, 3);
		static const float LodBias[3] = { 1.5f, 0.5f, -0.5f }, Rays[3] = { 2.0f, 4.0f, 8.0f }, Samples[3] = { 2.0f, 2.0f, 4.0f }, Pages[3] = { 4096.0f, 4096.0f, 8192.0f };
		Cvar(TEXT("r.Shadow.Virtual.ResolutionLodBiasDirectional"), Sh < 3 ? LodBias[Sh] : 0.0f, Sh == 3);
		Cvar(TEXT("r.Shadow.Virtual.SMRT.RayCountDirectional"), Sh < 3 ? Rays[Sh] : 0.0f, Sh == 3);
		Cvar(TEXT("r.Shadow.Virtual.SMRT.SamplesPerRayDirectional"), Sh < 3 ? Samples[Sh] : 0.0f, Sh == 3);
		Cvar(TEXT("r.Shadow.Virtual.MaxPhysicalPages"), Sh < 3 ? Pages[Sh] : 0.0f, Sh == 3);
		// Light that bounces, smooth edges and how far things are drawn: Unreal's own quality groups.
		static Scalability::FQualityLevels Made;
		static bool bMadeKnown = false;
		if (!bMadeKnown) { Made = Scalability::GetQualityLevels(); bMadeKnown = true; }
		Scalability::FQualityLevels Q = Scalability::GetQualityLevels();
		Q.GlobalIlluminationQuality = S.Gi >= 3 ? Made.GlobalIlluminationQuality : S.Gi;
		Q.AntiAliasingQuality = S.Aa >= 3 ? Made.AntiAliasingQuality : S.Aa;
		Q.ViewDistanceQuality = S.ViewDist >= 3 ? Made.ViewDistanceQuality : S.ViewDist;
		Scalability::SetQualityLevels(Q);
		// The temporal upscaler's history is perf-gpu's (WbGraphics): the settings leave r.TSR.History.ScreenPercentage alone.
		// Ground cover: the share of plants grown; the fields regrow at once.
		ApplyBuildTunes(S);
		for (TActorIterator<AWbGroundCover> It(GetWorld()); It; ++It) { It->SetDensity(FWbTune::Get().F(TEXT("cover.density"), 1.0f)); }
		// Life: how small a figure may be on screen and still move (the rest stand still), and its shadows.
		static const float MinPx[4] = { 16.0f, 10.0f, 6.0f, 0.0f };
		const int32 Li = FMath::Clamp(S.Life, 0, 3);
		SetTune(TEXT("life.min_px"), Li == 3 ? TuneBase(TEXT("life.min_px"), 3.0f) : MinPx[Li]);
		SetTune(TEXT("life.shadows"), Li == 0 ? 0.0f : TuneBase(TEXT("life.shadows"), 1.0f));
		UE_LOG(LogWb, Display, TEXT("LogWb: interface: graphics: shadows %d, light %d, cover %d (density %.2f), life %d, edges %d, distance %d"), S.Shadows, S.Gi, S.Cover, FWbTune::Get().F(TEXT("cover.density"), 1.0f), S.Life, S.Aa, S.ViewDist);
	}
	if (Tab == -1 || Tab == 2)
	{
		// Night 4: the language. Not chosen yet: the computer's (Dutch on a Dutch Windows), English otherwise.
		int32 Lang = S.Language;
		if (Lang < 0) { Lang = FPlatformMisc::GetDefaultLocale().StartsWith(TEXT("nl")) ? 1 : 0; }
		const TArray<TPair<FString, FString>>& Langs = WbLanguages();
		WbSetLanguage(Langs.IsValidIndex(Lang) ? Langs[Lang].Key : FString(TEXT("en")));
		Ui->ApplyInterfaceSettings();
		SetTune(TEXT("see.mode"), float(FMath::Clamp(S.SeeThrough, 0, 2)));   // see: the cutaway (WbCutaway.cpp)
	}
	if (Tab == -1 || Tab == 3)
	{
		// The camera reads its speeds every frame.
		SetTune(TEXT("cam.pan_speed"), TuneBase(TEXT("cam.pan_speed"), 0.55f) * S.PanPct / 100.0f);
		SetTune(TEXT("cam.rotate_speed"), TuneBase(TEXT("cam.rotate_speed"), 70.0f) * S.TurnPct / 100.0f);
		SetTune(TEXT("cam.mouse_rotate"), TuneBase(TEXT("cam.mouse_rotate"), 0.25f) * S.TurnPct / 100.0f * (S.bInvertTurn ? -1.0f : 1.0f));
		const float Step = FMath::Pow(TuneBase(TEXT("cam.zoom_step"), 0.84f), S.ZoomPct / 100.0f);
		SetTune(TEXT("cam.zoom_step"), S.bInvertZoom ? 1.0f / Step : Step);
		FKey* Keys = CamKeys();
		for (int32 i = 0; i < NumWorldKeys; ++i) { Keys[i] = Ui->KeyOf(FName(CamKeyIds[i])); }
		AWbCameraPawn::KeyFor = [](int32 I, const FKey& Def) { const FKey* K = CamKeys(); return I >= 0 && I < NumWorldKeys && K[I].IsValid() ? K[I] : Def; };
	}
	if (Tab == -1 || Tab == 4)
	{
		Ui->Model.SpeedUnit = S.Units == 1 ? TEXT("mph") : TEXT("km/h");
		if (Mode == 2) { Ui->Model.Stock.Reset(); }      // the roster again, in the new unit
	}
	if (Wants(5))
	{
		// The sound's buses (docs/audio.md): Effects carries the interface's own sounds too. Left alone, the tune
		// file's mix stands.
		auto Level = [](int32 Pct) { return FMath::Clamp(Pct, 0, 100) / 100.0f; };
		WbAudio::SetVolume(EWbAudioBus::Master, Level(S.Master));
		WbAudio::SetVolume(EWbAudioBus::Music, Level(S.Music));
		WbAudio::SetVolume(EWbAudioBus::Effects, Level(S.Effects));
		WbAudio::SetVolume(EWbAudioBus::Interface, Level(S.Effects));
		WbAudio::SetVolume(EWbAudioBus::Ambience, Level(S.Ambience));
	}
}

// ------------------------------------------------------------------------------------------------ saved games

void UWbUiSubsystem::ListSaves()
{
	Ui->Saves.Reset();
	if (WS) { WS->Thumbs.Reset(); }
	const FString Dir = FWbSimBridge::SaveDir();
	TArray<FString> Files;
	IFileManager::Get().FindFiles(Files, *(Dir / TEXT("*.wbsave")), true, false);
	for (const FString& F : Files)
	{
		FWbSaveInfo I;
		I.File = FPaths::GetBaseFilename(F);
		I.Time = SaveTime(I.File);
		const TSharedPtr<FJsonObject> J = ReadJson(Dir / (I.File + TEXT(".json")));
		I.Name = JStr(J, TEXT("name"));
		if (I.Name.IsEmpty()) { I.Name = I.File; }
		I.Date = JStr(J, TEXT("date"));
		I.Company = JStr(J, TEXT("company"));
		I.Money = int64(JNum(J, TEXT("money")));
		I.bMoneyKnown = J.IsValid() && JNum(J, TEXT("moneyKnown"), 1.0) > 0.5 && !I.Company.IsEmpty();
		I.Map = JStr(J, TEXT("map"));
		I.bAuto = JStr(J, TEXT("kind")) == TEXT("auto");
		if (I.Date.IsEmpty()) { I.Date = TEXT("Saved from the console"); }
		Ui->Saves.Add(I);
	}
	Ui->Saves.Sort([](const FWbSaveInfo& A, const FWbSaveInfo& B) { return A.Time > B.Time; });
	for (int32 i = 0; i < Ui->Saves.Num(); ++i)
	{
		FWbSaveInfo& I = Ui->Saves[i];
		I.Real = RealTime(I.Time);
		const FString Jpg = Dir / (I.File + TEXT(".jpg"));
		if (WS && i < 24 && FPaths::FileExists(Jpg))
		{
			if (UTexture2D* Tex = FImageUtils::ImportFileAsTexture2D(Jpg))
			{
				Tex->SRGB = true; Tex->Filter = TF_Trilinear; Tex->UpdateResource();
				WS->Thumbs.Add(I.File, TStrongObjectPtr<UTexture2D>(Tex));
				I.Thumb = Tex;
			}
		}
	}
}

bool UWbUiSubsystem::SaveGame(const FString& Name, const FString& Kind, const FString& Over, FString& OutProblem)
{
	FWbSimBridge* Bridge = AWbGameMode::GetSim(this);
	if (!Bridge || !Bridge->IsLoaded() || Mode != 2 || Ui->bStartScreen) { OutProblem = TEXT("There is no game to save."); return false; }
	const FString Dir = FWbSimBridge::SaveDir();
	IFileManager::Get().MakeDirectory(*Dir, true);
	FString Base, Shown = Name;
	if (Kind == TEXT("quick")) { Base = TEXT("quicksave"); Shown = TEXT("Quick save"); }
	else if (Kind == TEXT("auto"))
	{
		// Autosaves take turns in three files: the oldest is written over.
		Shown = TEXT("Autosave");
		FDateTime Oldest = FDateTime::MaxValue();
		for (int32 i = 1; i <= 3; ++i)
		{
			const FString B = FString::Printf(TEXT("auto_%d"), i);
			const FString P = Dir / (B + TEXT(".wbsave"));
			if (!FPaths::FileExists(P)) { Base = B; break; }
			const FDateTime T = IFileManager::Get().GetTimeStamp(*P);
			if (T < Oldest) { Oldest = T; Base = B; }
		}
	}
	else { Base = Over.IsEmpty() ? Slug(Name) : FPaths::GetBaseFilename(Over); }
	FString Error;
	// big maps and memory: an autosave is written off the game thread (seconds on a 32 km map); a player's save at once, so it
	// can be loaded straight away.
	const bool bSaved = Kind == TEXT("auto") ? Bridge->SaveInBackground(Base, Error) : Bridge->Save(Base, Error);
	if (!bSaved) { OutProblem = TEXT("The game could not be saved: ") + Error; return false; }
	// Beside it, what the menus say about it.
	const FWbUiModel& M = Ui->Model;
	TSharedRef<FJsonObject> J = MakeShared<FJsonObject>();
	J->SetStringField(TEXT("name"), Shown.IsEmpty() ? Base : Shown);
	J->SetStringField(TEXT("kind"), Kind.IsEmpty() ? TEXT("player") : Kind);
	J->SetStringField(TEXT("date"), WbFmt::Date(M.Clock.Day, M.Clock.Month, M.Clock.Year));
	J->SetStringField(TEXT("company"), M.Company.Name);
	J->SetNumberField(TEXT("money"), double(M.Company.Balance));
	J->SetNumberField(TEXT("moneyKnown"), M.Company.bMoneyKnown ? 1 : 0);
	J->SetStringField(TEXT("map"), GWbMapName);
	J->SetStringField(TEXT("savedAt"), FString::Printf(TEXT("%lld"), FDateTime::UtcNow().GetTicks()));   // to the tenth of a microsecond: the newest is the newest
	if (const AWbCameraPawn* Cam = AWbCameraPawn::Get(this))
	{
		const FWbCamPose& P = Cam->GetPose();
		TSharedRef<FJsonObject> C = MakeShared<FJsonObject>();
		C->SetNumberField(TEXT("x"), P.Look.X); C->SetNumberField(TEXT("y"), P.Look.Y);
		C->SetNumberField(TEXT("bearing"), P.Bearing); C->SetNumberField(TEXT("pitch"), P.Pitch); C->SetNumberField(TEXT("dist"), P.Dist);
		J->SetObjectField(TEXT("view"), C);
	}
	WriteJson(J, Dir / (Base + TEXT(".json")));
	// Its picture: the world as it is now, without the interface (taken on the next frame).
	ThumbFor = Dir / (Base + TEXT(".jpg"));
	ListSaves();
	UE_LOG(LogWb, Display, TEXT("LogWb: interface: saved \"%s\" as %s"), *Shown, *Base);
	return true;
}

void UWbUiSubsystem::WriteThumb(int32 Width, int32 Height, const TArray<FColor>& Pixels)
{
	// 384 x 216 from the middle of the frame, each pixel the average of the ones it covers.
	const int32 Tw = 384, Th = 216;
	int32 Cw = Width, Ch = Height;
	if (Width * 9 > Height * 16) { Cw = Height * 16 / 9; } else { Ch = Width * 9 / 16; }
	const int32 X0 = (Width - Cw) / 2, Y0 = (Height - Ch) / 2;
	TArray<FColor> Out;
	Out.SetNumUninitialized(Tw * Th);
	for (int32 y = 0; y < Th; ++y)
	{
		const int32 Sy0 = Y0 + y * Ch / Th, Sy1 = FMath::Max(Sy0 + 1, Y0 + (y + 1) * Ch / Th);
		for (int32 x = 0; x < Tw; ++x)
		{
			const int32 Sx0 = X0 + x * Cw / Tw, Sx1 = FMath::Max(Sx0 + 1, X0 + (x + 1) * Cw / Tw);
			uint32 R = 0, G = 0, B = 0, N = 0;
			for (int32 sy = Sy0; sy < Sy1; ++sy) { for (int32 sx = Sx0; sx < Sx1; ++sx) { const FColor& C = Pixels[sy * Width + sx]; R += C.R; G += C.G; B += C.B; ++N; } }
			Out[y * Tw + x] = FColor(uint8(R / N), uint8(G / N), uint8(B / N), 255);
		}
	}
	TArray64<uint8> Jpg;
	FImageUtils::CompressImage(Jpg, TEXT("jpg"), FImageView(Out.GetData(), Tw, Th), 88);
	FFileHelper::SaveArrayToFile(Jpg, *ThumbFor);
	ThumbFor.Reset();
	ListSaves();
}

bool UWbUiSubsystem::DeleteSave(const FString& File, FString& OutProblem)
{
	const FString Base = FWbSimBridge::SaveDir() / FPaths::GetBaseFilename(File);
	if (!IFileManager::Get().Delete(*(Base + TEXT(".wbsave")))) { OutProblem = TEXT("That saved game could not be deleted."); return false; }
	IFileManager::Get().Delete(*(Base + TEXT(".json")));
	IFileManager::Get().Delete(*(Base + TEXT(".jpg")));
	ListSaves();
	return true;
}

void UWbUiSubsystem::Travel(const FString& Options, const FString& What, const FString& Picture, const FString& Caption)
{
	Ui->bLoading = true;
	Ui->LoadingWhat = What;
	Ui->LoadingCaption = Caption;
	Ui->Screens.Reset();
	TravelOptions = Options;
	TravelIn = 3;      // the curtain and a save's picture are drawn first
	// Quality pass: the load is announced to the world (FWbLoading) and the movie player's screen is put up for the
	// level load that follows; the next world's interface keeps its own curtain until the world says it is ready.
	FWbLoading::Begin(What, Caption, Picture);
	FWbLoading::SetupScreen();
	Ui->SetLoadingPicture(Picture);
}

// ------------------------------------------------------------------------------------------------ a new game

bool FWbUi::bRegionMaker = WB_UI_REGION_MAKER != 0;

bool UWbUiSubsystem::StartNewGame(const FWbUiAction& A, FString& OutProblem)
{
	GWbNewGameAt = FPlatformTime::Seconds();
#if WB_UI_REGION_MAKER
	if (A.A == TEXT("region") && A.List.IsValidIndex(2))
	{
		// Quality pass: the region in the year chosen, made by the core's generator on a thread of its own (perf-cpu's
		// FWbRegionMaker); the curtain shows its stages and the game loads it when it is written. Every year, 1935 too: the
		// region made at package time (Region.wbsave) is only the fallback of a build without the maker.
		if (RegionJob.IsValid() && !RegionJob->bDone) { OutProblem = TEXT("The region is still being made."); return false; }
		const int32 Year = FMath::Clamp(A.List[2], 1850, 2050);
		const FString Base = FString::Printf(TEXT("Region_%d"), Year);
		const FString Out = FPaths::ConvertRelativePathToFull(FWbSimBridge::SaveDir() / (Base + TEXT(".wbsave")));
		RegionJob = FWbRegionMaker::Start(uint64(FMath::Max(A.List[0], 1)), 4096, Year, FPaths::ConvertRelativePathToFull(Wb::DataDir() / TEXT("content")), Out);
		RegionBase = Base; RegionCompany = A.Text; RegionYear = Year;
		Ui->bLoading = true;
		Ui->LoadingCaption = TEXT("MAKING THE REGION");
		Ui->LoadingWhat = FString::Printf(TEXT("The region as it stands in %d"), Year);
		Ui->Screens.Reset();
		FWbLoading::Begin(Ui->LoadingWhat, Ui->LoadingCaption, FWbLoading::EraPicture(Year));
		Ui->SetLoadingPicture(FWbLoading::EraPicture(Year));
		UE_LOG(LogWb, Display, TEXT("LogWb: interface: making the region as it stands in %d (seed %d)"), Year, A.List[0]);
		return true;
	}
#endif
	if (A.A == TEXT("region"))
	{
		// Night 3: the 32 km region is a game made at package time (core 5's `region --seed 3 --size 4096 --year 1935`),
		// shipped beside the maps as Region.wbsave: it is copied among the saves as "Region" and loaded.
		const FString From = Wb::DataDir() / TEXT("content") / TEXT("maps") / TEXT("Region.wbsave");
		if (!FPaths::FileExists(From)) { OutProblem = TEXT("The region is not in this build."); return false; }
		const FString Base = TEXT("Region");
		if (IFileManager::Get().Copy(*(FWbSimBridge::SaveDir() / (Base + TEXT(".wbsave"))), *From) != COPY_OK) { OutProblem = TEXT("The region could not be prepared."); return false; }
		FFileHelper::SaveStringToFile(TEXT("{\"name\":\"Region, 1935\",\"map\":\"Region\"}"), *(FWbSimBridge::SaveDir() / (Base + TEXT(".json"))));
		GWbLoadedView.bOn = false;
		GWbMapName = TEXT("Region");
		GWbUiInGame = true;
		Travel(TEXT("load=") + Base, TEXT("The region, 1935"), FWbLoading::EraPicture(1935), TEXT("NEW GAME \u00B7 ") + A.Text.ToUpper());
		return true;
	}
	const bool bCoast = A.A.StartsWith(TEXT("sallowwold"));      // night 3: the coastal county
	const bool bCounty = A.A == TEXT("county"), bDecades = A.A == TEXT("marlvale_512") || A.A == TEXT("sallowwold_512"), bHollow = A.A == TEXT("hollowbrook");
	// The tier the game is played at (A.B its id): its money goes on the company's line, and the map names it.
	const FWbVmTier* Tier = Ui->Tiers.FindByPredicate([&](const FWbVmTier& T) { return T.Id == A.B; });
	const bool bSandbox = A.B == TEXT("sandbox");
	// The decades: the year it begins and the calendar's pace (ticks a year; 0: the map's own).
	const int32 Year = A.List.IsValidIndex(2) ? FMath::Clamp(A.List[2], 1850, 2050) : 1905;
	const int32 PaceTicks = A.List.IsValidIndex(3) ? A.List[3] : 0;
	const FString MapsDir = Wb::DataDir() / TEXT("content") / TEXT("maps");
	FString Source = MapsDir / (A.A + TEXT(".wbmap")), Name = bHollow ? TEXT("Hollowbrook") : bCoast ? TEXT("Sallowwold") : TEXT("Marlvale");
	if (!bCoast && !bHollow) { Source = MapsDir / (bDecades ? TEXT("marlvale_512.wbmap") : TEXT("marlvale.wbmap")); }
	int32 Seed = bCoast ? 9 : 5;
	if (bCounty)
	{
		const TSharedPtr<FWbUiPreviewJob, ESPMode::ThreadSafe> Job = WS ? WS->Job[1] : nullptr;
		if (!Job.IsValid() || !Job->bDone || !Job->bOk) { OutProblem = TEXT("The county is still being made."); return false; }
		Source = Job->MapFile; Name = Job->Name; Seed = Job->UsedSeed;
	}
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *Source)) { OutProblem = TEXT("The county's map is not in this build."); return false; }
	// A start in another year than the map's: the county is made as it stands then (its towns grown, its roads
	// paved: docs/core/api.md 17.6), once, on a thread of its own, and kept for the next time.
	int32 MapYear = 1905;
	{
		const int32 At = Text.Find(TEXT("\ncalendar "));
		if (At >= 0) { MapYear = FCString::Atoi(*Text.Mid(At + 10, 6)); }
	}
	if (Year != MapYear && !bHollow)      // Hollowbrook is kept as it was made: spring 1905
	{
		const FString Counties = FPaths::ConvertRelativePathToFull(UiDir() / TEXT("counties"));
		const FString Made = Counties / FString::Printf(TEXT("county_%d%s_%d_%d_%s.wbmap"), Seed, bCoast ? TEXT("c") : TEXT(""), bDecades ? 512 : 256, Year, *CountyCacheTag());
		if (!FPaths::FileExists(Made))
		{
			if (WS && WS->MakeJob.IsValid() && !WS->MakeJob->bDone) { OutProblem = TEXT("The county is still being made."); return false; }
			TSharedPtr<FWbUiPreviewJob, ESPMode::ThreadSafe> Job = MakeShared<FWbUiPreviewJob, ESPMode::ThreadSafe>();
			Job->Seed = Seed; Job->Size = bDecades ? 512 : 0; Job->Year = Year; Job->MapFile = Made; Job->Name = Name; Job->bCoast = bCoast;
			if (WS) { WS->MakeJob = Job; }
			PendingNewGame = A;
			const FString Content = FPaths::ConvertRelativePathToFull(Wb::DataDir() / TEXT("content"));
			Async(EAsyncExecution::Thread, [Job, Content, Counties]()
			{
				IFileManager::Get().MakeDirectory(*Counties, true);
				std::string Err;
				Job->bOk = FWbUiSimHost::MakeCounty(uint64(Job->Seed), std::string(TCHAR_TO_UTF8(*Content)), std::string(TCHAR_TO_UTF8(*Job->MapFile)), Err, Job->Size, Job->Year, Job->bCoast);
				if (!Job->bOk) { Job->Error = UTF8_TO_TCHAR(Err.c_str()); }
				Job->bDone = true;
			});
			Ui->bLoading = true;
			Ui->LoadingCaption = TEXT("MAKING THE COUNTY");
			Ui->LoadingWhat = FString::Printf(TEXT("%s as it stands in %d"), *Name, Year);
			FWbLoading::Begin(Ui->LoadingWhat, Ui->LoadingCaption);
			Ui->Screens.Reset();
			UE_LOG(LogWb, Display, TEXT("LogWb: interface: making %s as it stands in %d (seed %d, %s)"), *Name, Year, Seed, bDecades ? TEXT("4 km") : TEXT("2 km"));
			return true;
		}
		if (!FFileHelper::LoadFileToString(Text, *Made)) { OutProblem = TEXT("The county could not be read."); return false; }
	}
	// The company: its name, and whether it keeps accounts (Cozy) or has money without end (Sandbox).
	TArray<FString> Lines;
	Text.ParseIntoArrayLines(Lines, false);
	const FString Company = A.Text.Replace(TEXT("\""), TEXT("'")).TrimStartAndEnd();
	bool bFound = false;
	for (FString& L : Lines)
	{
		if (!L.StartsWith(TEXT("company 0 "))) { continue; }
		const int32 Q1 = L.Find(TEXT("\"")), Q2 = Q1 >= 0 ? L.Find(TEXT("\""), ESearchCase::CaseSensitive, ESearchDir::FromStart, Q1 + 1) : -1;
		if (Q2 < 0) { continue; }
		TArray<FString> Rest;
		L.Mid(Q2 + 1).ParseIntoArrayWS(Rest);
		const FString Money = Tier ? FString::Printf(TEXT("%lld"), Tier->StartMoney) : Rest.Num() > 0 ? Rest[0] : FString(TEXT("300000"));
		L = FString::Printf(TEXT("company 0 \"%s\" %s %s"), *Company, *Money, bSandbox ? TEXT("unlimited") : TEXT("limited"));
		bFound = true;
	}
	if (!bFound) { OutProblem = TEXT("The county's map has no company in it."); return false; }
	// The pace: the calendar line's ticks a year (calendar <year> <day> <ticks>).
	if (PaceTicks > 0)
	{
		for (FString& L : Lines)
		{
			if (!L.StartsWith(TEXT("calendar "))) { continue; }
			TArray<FString> Parts;
			L.ParseIntoArrayWS(Parts);
			if (Parts.Num() >= 3) { L = FString::Printf(TEXT("calendar %s %s %d"), *Parts[1], *Parts[2], PaceTicks); }
		}
	}
	if (Tier)
	{
		// After the map's own rules: the core gives a tier named in the map the money its company line says.
		int32 At = Lines.IndexOfByPredicate([](const FString& L) { return L.StartsWith(TEXT("rules ")); });
		Lines.Insert(TEXT("rules tier ") + Tier->Id, At == INDEX_NONE ? Lines.Num() : At + 1);
	}
	const FString NewFile = UiDir() / TEXT("newgame.wbmap");
	IFileManager::Get().MakeDirectory(*UiDir(), true);
	if (!FFileHelper::SaveStringToFile(FString::Join(Lines, TEXT("\n")) + TEXT("\n"), *NewFile, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)) { OutProblem = TEXT("The new game could not be written."); return false; }
	// The game loads maps by name from content/maps: the new one is named by its way there from that folder.
	FString Rel = FPaths::ConvertRelativePathToFull(NewFile);
	if (!FPaths::MakePathRelativeTo(Rel, *(FPaths::ConvertRelativePathToFull(Wb::DataDir() / TEXT("content") / TEXT("maps")) + TEXT("/")))) { OutProblem = TEXT("The new game could not be found again."); return false; }
	Rel.RemoveFromEnd(TEXT(".wbmap"));
	GWbUiInGame = true;
	GWbMapName = Name;
	GWbLoadedView.bOn = false;
	Travel(TEXT("map=") + Rel, FString::Printf(TEXT("%s, %d"), *Name, Year), FWbLoading::EraPicture(Year), TEXT("NEW GAME \u00B7 ") + Company.ToUpper());
	UE_LOG(LogWb, Display, TEXT("LogWb: interface: new game in %s for \"%s\" (%s), map %s"), *Name, *Company, Tier ? *Tier->Name : TEXT("the map's tier"), *Rel);
	return true;
}

void UWbUiSubsystem::AskPreview(int32 Seed)
{
	// -1: the 4 km Marlvale, the decades county; -2: Hollowbrook; -3, -4: Sallowwold on the coast, 2 and 4 km
	const int32 Slot = Seed == 0 ? 0 : Seed == -1 ? 2 : Seed == -2 ? 3 : Seed == -3 ? 4 : Seed == -4 ? 5 : 1;
	if (!WS || (Slot != 1 && WS->Preview[Slot].IsValid())) { return; }
	TSharedPtr<FWbUiPreviewJob, ESPMode::ThreadSafe> Job = MakeShared<FWbUiPreviewJob, ESPMode::ThreadSafe>();
	Job->Slot = Slot; Job->Seed = Seed;
	WS->Job[Slot] = Job;
	if (Slot == 1) { Ui->bNgBusy = true; }
	const FString Content = FPaths::ConvertRelativePathToFull(Wb::DataDir() / TEXT("content"));
	const FString Counties = FPaths::ConvertRelativePathToFull(UiDir() / TEXT("counties"));
	const FString Tag = CountyCacheTag();      // on this thread: it may delete counties of another generator
	Async(EAsyncExecution::Thread, [Job, Content, Counties, Tag]()
	{
		// The county a seed makes (cached for this generator: the same seed is the same county), or a map as it ships.
		if (Job->Slot == 0) { Job->MapFile = Content / TEXT("maps") / TEXT("marlvale.wbmap"); Job->UsedSeed = 0; }
		else if (Job->Slot == 2) { Job->MapFile = Content / TEXT("maps") / TEXT("marlvale_512.wbmap"); Job->UsedSeed = 5; }
		else if (Job->Slot == 3) { Job->MapFile = Content / TEXT("maps") / TEXT("hollowbrook.wbmap"); Job->UsedSeed = 0; }
		else if (Job->Slot == 4) { Job->MapFile = Content / TEXT("maps") / TEXT("sallowwold.wbmap"); Job->UsedSeed = 9; }
		else if (Job->Slot == 5) { Job->MapFile = Content / TEXT("maps") / TEXT("sallowwold_512.wbmap"); Job->UsedSeed = 9; }
		else
		{
			IFileManager::Get().MakeDirectory(*Counties, true);
			for (int32 Try = 0; Try < 6 && Job->MapFile.IsEmpty(); ++Try)
			{
				const int32 S = Job->Seed + Try;
				const FString File = Counties / FString::Printf(TEXT("county_%d_%s.wbmap"), S, *Tag);
				std::string Err;
				if (FPaths::FileExists(File) || FWbUiSimHost::MakeCounty(uint64(S), std::string(TCHAR_TO_UTF8(*Content)), std::string(TCHAR_TO_UTF8(*File)), Err)) { Job->MapFile = File; Job->UsedSeed = S; }
			}
		}
		FString Text;
		if (Job->MapFile.IsEmpty() || !FFileHelper::LoadFileToString(Text, *Job->MapFile)) { Job->Error = TEXT("No county could be made from that seed."); Job->bDone = true; return; }
		{
			const int32 At = Text.Find(TEXT("\nname \""));
			if (At >= 0) { const int32 E = Text.Find(TEXT("\""), ESearchCase::CaseSensitive, ESearchDir::FromStart, At + 7); Job->Name = Text.Mid(At + 7, E - At - 7); }
		}
		FWbUiSimHost Host;
		FString Dir = Content;
		std::string Err;
		if (!Host.Start(&WbReadContentFile, &Dir, std::string(TCHAR_TO_UTF8(*Text)), Err)) { Job->Error = UTF8_TO_TCHAR(Err.c_str()); Job->bDone = true; return; }
		const std::shared_ptr<const wb::Snapshot> S = Host.Snapshot();
		if (!S || !S->map) { Job->Error = TEXT("The county did not start."); Job->bDone = true; return; }
		const wb::Map& Map = S->map->map;
		if (const wb::Content* C = S->map->content.get())
		{
			for (const wb::EraDef& E : C->eras) { FWbUiPreviewJob::FEra Era; Era.Id = UTF8_TO_TCHAR(E.id.c_str()); Era.Name = UTF8_TO_TCHAR(E.name.c_str()); Era.From = E.from_year; Job->Eras.Add(Era); }
			for (int32 i = 0; i < int32(C->paces.size()); ++i)
			{
				FWbUiPreviewJob::FPace Pc;
				Pc.Id = UTF8_TO_TCHAR(C->paces[i].id.c_str()); Pc.Name = UTF8_TO_TCHAR(C->paces[i].name.c_str()); Pc.Ticks = C->paces[i].ticks_per_year; Pc.bDefault = i == C->default_pace;
				Job->Paces.Add(Pc);
			}
			for (int32 i = 0; i < int32(C->tiers.size()); ++i)
			{
				const wb::TierRules& R = C->tiers[i];
				FWbUiPreviewJob::FTier T;
				T.Id = UTF8_TO_TCHAR(R.id.c_str()); T.Name = UTF8_TO_TCHAR(R.name.c_str());
				T.Start = R.start_money; T.Build = R.build_permille; T.Running = R.running_permille; T.Upkeep = R.upkeep_permille; T.Income = R.income_permille;
				T.Recall = R.recall_fee_permille; T.bAuto = R.auto_resolve; T.bDefault = i == C->default_tier;
				Job->Tiers.Add(T);
			}
		}
		// The 4 km county is drawn a pixel a tile and halved (averaged) for its card; the 2 km ones at two pixels a tile,
		// Hollowbrook (half a kilometre) at four.
		const bool bBig = Map.width() > 300;
		const int32 K = bBig ? 1 : Map.width() <= 96 ? 4 : 2;
		Job->W = Map.width() * K; Job->H = Map.height() * K;
		WbUiMapPixels(Map, K, Job->Px, true);
		// The buildings, as on the mini-map: a light speck each.
		if (const wb::Content* C = S->map->content.get())
		{
			for (wb::u32 I = 0; I < Map.objects.slot_count(); ++I)
			{
				if (!Map.objects.alive_at(I)) { continue; }
				const wb::MapObject& O = Map.objects.at(I);
				if (O.type >= C->objects.size() || C->objects[O.type].category != wb::ObjCategory::Building) { continue; }
				const int32 X = int32(O.x_mm / 8000.0 * K), Y = Job->H - 1 - int32(O.y_mm / 8000.0 * K);
				for (int32 dy = -1; dy < 1; ++dy)
				{
					for (int32 dx = -1; dx < 1; ++dx)
					{
						if (X + dx < 0 || Y + dy < 0 || X + dx >= Job->W || Y + dy >= Job->H) { continue; }
						uint8* P = &Job->Px[((Y + dy) * Job->W + X + dx) * 4];
						P[0] = uint8(P[0] * 0.1f + 208 * 0.9f); P[1] = uint8(P[1] * 0.1f + 224 * 0.9f); P[2] = uint8(P[2] * 0.1f + 232 * 0.9f);
					}
				}
			}
		}
		if (bBig)
		{
			const int32 W2 = Job->W / 2, H2 = Job->H / 2;
			TArray<uint8> Half;
			Half.SetNumUninitialized(W2 * H2 * 4);
			for (int32 y = 0; y < H2; ++y)
			{
				for (int32 x = 0; x < W2; ++x)
				{
					for (int32 c = 0; c < 4; ++c)
					{
						const int32 Sum = Job->Px[((2 * y) * Job->W + 2 * x) * 4 + c] + Job->Px[((2 * y) * Job->W + 2 * x + 1) * 4 + c] + Job->Px[((2 * y + 1) * Job->W + 2 * x) * 4 + c] + Job->Px[((2 * y + 1) * Job->W + 2 * x + 1) * 4 + c];
						Half[(y * W2 + x) * 4 + c] = uint8(Sum / 4);
					}
				}
			}
			Job->Px = MoveTemp(Half); Job->W = W2; Job->H = H2;
		}
		// The towns: where they are, and which is the market town.
		uint32 Most = 0;
		FString Market;
		for (const wb::TownStatus& T : S->towns)
		{
			const FString TName = UTF8_TO_TCHAR(T.name.c_str());
			Job->Towns.Add(TPair<FString, FVector2f>(TName, FVector2f((T.cx + 0.5f) / Map.width(), 1.0f - (T.cy + 0.5f) / Map.height())));
			if (T.population > Most) { Most = T.population; Market = TName; }
		}
		const int32 Villages = FMath::Max(0, Job->Towns.Num() - 1);
		static const TCHAR* Count[] = { TEXT("no"), TEXT("one"), TEXT("two"), TEXT("three"), TEXT("four"), TEXT("five") };
		if (Job->Slot == 1 && !Market.IsEmpty())
		{
			Job->Note = FString::Printf(TEXT("The market town of %s and %s village%s, from seed %d."), *Market, Count[FMath::Min(Villages, 5)], Villages == 1 ? TEXT("") : TEXT("s"), Job->UsedSeed);
		}
		Job->bOk = true;
		Job->bDone = true;
	});
}

void UWbUiSubsystem::PollPreview()
{
	if (!WS) { return; }
	for (int32 Slot = 0; Slot < 6; ++Slot)
	{
		TSharedPtr<FWbUiPreviewJob, ESPMode::ThreadSafe>& Job = WS->Job[Slot];
		if (!Job.IsValid() || !Job->bDone || Job->W == -1) { continue; }
		if (Job->bOk)
		{
			WS->Preview[Slot].Reset(MakeTexture(Job->Px, Job->W, Job->H));
			Ui->NgPreview[Slot] = WS->Preview[Slot].Get();
			Ui->NgTowns[Slot].Reset();
			for (const TPair<FString, FVector2f>& T : Job->Towns) { FWbUi::FNgTown Town; Town.Name = T.Key; Town.At = T.Value; Ui->NgTowns[Slot].Add(Town); }
			Ui->NgNote[Slot] = Job->Note;
			if (Ui->Eras.Num() == 0) { for (const FWbUiPreviewJob::FEra& E : Job->Eras) { FWbUi::FNgEra V; V.Id = E.Id; V.Name = E.Name; V.From = E.From; Ui->Eras.Add(V); } }
			if (Ui->Paces.Num() == 0) { for (const FWbUiPreviewJob::FPace& Pc : Job->Paces) { FWbUi::FNgPace V; V.Id = Pc.Id; V.Name = Pc.Name; V.Ticks = Pc.Ticks; V.bDefault = Pc.bDefault; Ui->Paces.Add(V); } }
			if (Ui->Tiers.Num() == 0 && Job->Tiers.Num() > 0)
			{
				for (const FWbUiPreviewJob::FTier& T : Job->Tiers)
				{
					FWbVmTier V;
					V.Id = T.Id; V.Name = T.Name; V.StartMoney = T.Start; V.Build = T.Build; V.Running = T.Running; V.Upkeep = T.Upkeep; V.Income = T.Income;
					V.RecallFee = T.Recall; V.bAutoResolve = T.bAuto; V.bDefault = T.bDefault;
					if (V.bDefault) { Ui->NgMode = Ui->Tiers.Num(); }
					Ui->Tiers.Add(V);
				}
			}
			if (Slot == 1)
			{
				Ui->NgCountyName = Job->Name;
				if (Job->UsedSeed != Ui->NgSeed) { Ui->NgSeed = Job->UsedSeed; Ui->NgSeedText = FString::FromInt(Job->UsedSeed); }
			}
		}
		else
		{
			Ui->ScreenNote = Job->Error; Ui->ScreenNoteAt = Ui->Now;
		}
		if (Slot == 1) { Ui->bNgBusy = false; }
		Job->Px.Empty();
		Job->W = -1;      // taken
	}
}

// ------------------------------------------------------------------------------------------------ what the menus ask for

bool UWbUiSubsystem::HandleGameAction(const FWbUiAction& Action, FString& OutProblem)
{
	auto Find = [this](const FString& File) -> const FWbSaveInfo* { for (const FWbSaveInfo& S : Ui->Saves) { if (S.File == File) { return &S; } } return nullptr; };
	auto Load = [&](const FWbSaveInfo* S) -> bool
	{
		if (!S) { OutProblem = TEXT("There is no saved game yet."); return false; }
		// Where the player was looking, and the county's name, travel with the game.
		const TSharedPtr<FJsonObject> J = ReadJson(FWbSimBridge::SaveDir() / (S->File + TEXT(".json")));
		const TSharedPtr<FJsonObject>* View = nullptr;
		GWbLoadedView.bOn = J.IsValid() && J->TryGetObjectField(TEXT("view"), View);
		if (GWbLoadedView.bOn)
		{
			GWbLoadedView.Look = FVector2D(JNum(*View, TEXT("x")), JNum(*View, TEXT("y")));
			GWbLoadedView.Bearing = JNum(*View, TEXT("bearing")); GWbLoadedView.Pitch = JNum(*View, TEXT("pitch"), 40.0); GWbLoadedView.Dist = JNum(*View, TEXT("dist"), 640.0);
		}
		GWbMapName = S->Map.IsEmpty() ? FString(TEXT("Marlvale")) : S->Map;
		GWbUiInGame = true;
		Travel(TEXT("load=") + S->File, S->Name, FWbSimBridge::SaveDir() / (S->File + TEXT(".jpg")));
		return true;
	};
	switch (Action.Type)
	{
	case EWbAct::Quit:
		Ui->bLoading = true; Ui->LoadingWhat.Reset(); Ui->Screens.Reset();
		TravelOptions = TEXT("<quit>"); TravelIn = 3;
		return true;
	case EWbAct::NewGame: return StartNewGame(Action, OutProblem);
	case EWbAct::MainMenu:
		GWbUiInGame = false;
		GWbLoadedView.bOn = false;
		Travel(MenuWorldOptions(), TEXT("Main menu"), FWbLoading::EraPicture(1905));
		return true;
	case EWbAct::Continue:
	case EWbAct::QuickLoad:
		GWbNewGameAt = -1.0;
		return Load(Ui->Saves.Num() > 0 ? &Ui->Saves[0] : nullptr);
	case EWbAct::Load:
		if (Action.A == TEXT("showcase"))
		{
			// Night 4: a showcase game (fleet's, content/showcase) is copied among the player's saves, with its view and
			// name, and loaded like any other: the player plays on in the copy, the showcase stays as it was.
			const TSharedPtr<FJsonObject> J = ReadJson(Action.Text);
			FString Save;
			if (!J.IsValid() || !J->TryGetStringField(TEXT("save"), Save)) { OutProblem = TEXT("That showcase game could not be read."); return false; }
			const int32 Year = int32(J->GetNumberField(TEXT("year")));
			const FString Base = FString::Printf(TEXT("Showcase_%d"), Year);
			const FString From = FPaths::GetPath(Action.Text) / Save;
			if (IFileManager::Get().Copy(*(FWbSimBridge::SaveDir() / (Base + TEXT(".wbsave"))), *From) != COPY_OK) { OutProblem = TEXT("That showcase game could not be copied."); return false; }
			FString Title, Map;
			J->TryGetStringField(TEXT("title"), Title);
			if (!J->TryGetStringField(TEXT("map"), Map)) { Map = TEXT("Region"); }
			const TSharedPtr<FJsonObject> Side = MakeShared<FJsonObject>();
			Side->SetStringField(TEXT("name"), FString::Printf(TEXT("Showcase, %d"), Year));
			Side->SetStringField(TEXT("map"), Map);
			const TSharedPtr<FJsonObject>* View = nullptr;
			if (J->TryGetObjectField(TEXT("view"), View)) { Side->SetObjectField(TEXT("view"), *View); }
			FString Out;
			FJsonSerializer::Serialize(Side.ToSharedRef(), TJsonWriterFactory<>::Create(&Out));
			FFileHelper::SaveStringToFile(Out, *(FWbSimBridge::SaveDir() / (Base + TEXT(".json"))));
			FString Pic;
			if (J->TryGetStringField(TEXT("picture"), Pic) && FPaths::FileExists(FPaths::GetPath(Action.Text) / Pic)) { IFileManager::Get().Copy(*(FWbSimBridge::SaveDir() / (Base + TEXT(".jpg"))), *(FPaths::GetPath(Action.Text) / Pic)); }
			else if (!Action.B.IsEmpty() && FPaths::FileExists(Action.B)) { IFileManager::Get().Copy(*(FWbSimBridge::SaveDir() / (Base + TEXT(".jpg"))), *Action.B); }
			ListSaves();
			// v0.6 (integrator): a showcase keeps its own rule (off). Its lines were checked in the core without crashes;
			// started with crashes on, trains collided within seconds of loading ("Train 24 crashed into Train 32", 1943 and 2004).
			GWbNewGameAt = -1.0;
			const FWbSaveInfo* Copy = Find(Base);
			if (!Copy) { OutProblem = TEXT("That showcase game could not be copied."); return false; }
			// Load() below clears nothing of this; a plain load of a save clears it (case Continue/Load)
			return Load(Copy);
		}
		GWbNewGameAt = -1.0;      // a saved game keeps its own rules
		return Load(Find(Action.Text));
	case EWbAct::Save: return SaveGame(Action.Text, Action.A, Action.B, OutProblem);
	case EWbAct::DeleteSave: return DeleteSave(Action.Text, OutProblem);
	case EWbAct::Preview: AskPreview(Action.List.Num() > 0 ? Action.List[0] : 0); return true;
	default: break;
	}
	OutProblem = TEXT("The game cannot do this yet.");
	return false;
}

// ------------------------------------------------------------------------------------------------ every frame

void UWbUiSubsystem::TickLoading()
{
	// The curtain of a level that has loaded stays until the world says it is ready (FWbLoading::End, perf-cpu's
	// stages). A world that reports no stages of its own is taken as ready once its simulation is in and it has drawn
	// a few frames; nothing keeps the curtain up for more than two minutes.
	if (!Ui->bLoading || TravelIn > 0 || (WS && WS->MakeJob.IsValid()) || RegionJob.IsValid()) { return; }
	const FWbLoading::FView L = FWbLoading::Read();
	if (L.Serial != LoadingSerial) { return; }      // a load of the menus' own (a county being made) or none
	++LoadingFrames;
	const FWbSimBridge* Bridge = AWbGameMode::GetSim(this);
	const bool bWorldIn = Bridge && Bridge->IsLoaded();
	const double Age = FPlatformTime::Seconds() - L.Since;
	if (L.bActive && ((!L.bStepped && bWorldIn && LoadingFrames > 20) || Age > 120.0)) { FWbLoading::End(); }
	if (!FWbLoading::IsActive())
	{
		Ui->bLoading = false;
		UE_LOG(LogWb, Display, TEXT("LogWb: interface: the curtain is lifted %.1f s after the load began (%d frames here; stages %s)"), Age, LoadingFrames, L.bStepped ? TEXT("reported") : TEXT("not reported"));
	}
}

void UWbUiSubsystem::TickMenus(float DeltaTime)
{
	if (TravelIn > 0 && --TravelIn == 0)
	{
		if (TravelOptions == TEXT("<quit>")) { FPlatformMisc::RequestExit(false); return; }
		if (UWorld* World = GetWorld())
		{
			UE_LOG(LogWb, Display, TEXT("LogWb: interface: travel %s"), *TravelOptions);
			UGameplayStatics::OpenLevel(World, FName(*UGameplayStatics::GetCurrentLevelName(World, true)), true, TravelOptions);
		}
		return;
	}
	PollPreview();
	TickLoading();
#if WB_UI_REGION_MAKER
	if (RegionJob.IsValid())
	{
		FWbLoading::Step(*RegionJob->StageName(), float(RegionJob->Permille.load()) / 1000.0f);
		if (RegionJob->bDone)
		{
			const TSharedPtr<FWbRegionJob, ESPMode::ThreadSafe> Job = RegionJob;
			RegionJob.Reset();
			if (Job->bOk)
			{
				FFileHelper::SaveStringToFile(FString::Printf(TEXT("{\"name\":\"Region, %d\",\"map\":\"Region\"}"), RegionYear), *(FWbSimBridge::SaveDir() / (RegionBase + TEXT(".json"))));
				GWbLoadedView.bOn = false;
				GWbMapName = TEXT("Region");
				GWbUiInGame = true;
				UE_LOG(LogWb, Display, TEXT("LogWb: interface: the region of %d was made in %.1f s"), RegionYear, Job->Seconds);
				Travel(TEXT("load=") + RegionBase, FString::Printf(TEXT("The region, %d"), RegionYear), FWbLoading::EraPicture(RegionYear), TEXT("NEW GAME \u00B7 ") + RegionCompany.ToUpper());
			}
			else
			{
				FWbLoading::End();
				Ui->bLoading = false;
				Ui->bStartScreen = true;
				Ui->PushScreen(EWbScreen::NewGame);
				Ui->ScreenNote = FString::Printf(TEXT("The region could not be made as it stands in %d."), RegionYear);
				Ui->ScreenNoteAt = Ui->Now;
				UE_LOG(LogWb, Warning, TEXT("LogWb: interface: the region of %d could not be made: %s"), RegionYear, *Job->Error);
			}
		}
	}
#endif
	// A new game's county, made in its year: start the game when it is there.
	if (WS && WS->MakeJob.IsValid() && WS->MakeJob->bDone)
	{
		const TSharedPtr<FWbUiPreviewJob, ESPMode::ThreadSafe> Job = WS->MakeJob;
		WS->MakeJob.Reset();
		FString Problem;
		if (!Job->bOk || !StartNewGame(PendingNewGame, Problem))
		{
			Ui->bLoading = false;
			Ui->bStartScreen = true;
			Ui->PushScreen(EWbScreen::NewGame);
			Ui->ScreenNote = Job->bOk ? Problem : FString::Printf(TEXT("The county could not be made as it stands in %d."), Job->Year);
			Ui->ScreenNoteAt = Ui->Now;
		}
	}
	// A saved game's picture: the next frame, with nothing of the interface on it.
	if (!ThumbFor.IsEmpty() && !bThumbPending && !bShotPending) { bThumbPending = true; FScreenshotRequest::RequestScreenshot(false); }
	FWbSimBridge* Bridge = AWbGameMode::GetSim(this);
	Ui->bCanSave = Mode == 2 && !Ui->bStartScreen && Bridge && Bridge->IsLoaded();
	DriftCamera(DeltaTime);
	EdgeScroll(DeltaTime);
	// Autosave: every so many months of the game, not behind a menu.
	if (Ui->bCanSave && Ui->Model.bFromSimulation && !Ui->bLoading)
	{
		const int32 Month = Ui->Model.Company.EconomyMonth;
		if (AutosaveMonth < 0 || Month < AutosaveMonth) { AutosaveMonth = Month; }
		else if (Ui->Set.AutosaveMonths > 0 && Month - AutosaveMonth >= Ui->Set.AutosaveMonths)
		{
			AutosaveMonth = Month;
			FString Problem;
			if (SaveGame(TEXT("Autosave"), TEXT("auto"), FString(), Problem)) { Ui->SavedAt = Ui->Now; }
		}
	}
}

void UWbUiSubsystem::DriftCamera(float DeltaTime)
{
	AWbCameraPawn* Cam = AWbCameraPawn::Get(this);
	if (!Cam || !WS) { return; }
	const bool bMenu = Ui->bStartScreen && Mode == 2 && WS->bHaveMainPlace;
	if (!bMenu)
	{
		if (bDirectedByMenu) { bDirectedByMenu = false; Cam->ReleaseDirected(); Cam->SetTarget(Cam->GetPose()); }
		return;
	}
	// The main menu: the camera turns slowly about the county's largest town, which stands in the part of the
	// screen the menu leaves free. A turn takes about four minutes; height and distance breathe a little.
	// Night 5: when the game behind has trains running, the camera rides along with one instead, low and
	// close, turning slowly round it; every half minute it cuts to another. The menu's foot names it.
	bool bFirst = !bDirectedByMenu;
	bDirectedByMenu = true;
	DriftT += FMath::Min(DeltaTime, 0.1f);
	{
		const double NowS = FPlatformTime::Seconds();
		FWbRailVehicleInfo Info;
		const bool bHaveTrain = MenuTrain != 0xFFFFFFFFu && TrainVehicle(MenuTrain, 0, Info) && !FVector2D(Info.Position.X, Info.Position.Y).IsNearlyZero(1.0);
		if (!bHaveTrain || NowS - MenuTrainAt > 32.0)
		{
			// The next train that is out on the line and moving (any out on the line when none moves).
			TArray<const FWbVmVehicle*> Moving, Out;
			for (const FWbVmVehicle& V : Ui->Model.Vehicles)
			{
				if (!V.bInWorld || V.bInDepot || V.SimTrain == 0xFFFFFFFFu || V.Kind == TEXT("bus") || V.Kind == TEXT("lorry")) { continue; }
				(V.Speed > 15 ? Moving : Out).Add(&V);
			}
			const TArray<const FWbVmVehicle*>& Pool = Moving.Num() > 0 ? Moving : Out;
			const uint32 Was = MenuTrain;
			MenuTrain = 0xFFFFFFFFu;
			if (Pool.Num() > 0)
			{
				const FWbVmVehicle* Pick = Pool[(MenuTrainPick++) % Pool.Num()];
				MenuTrain = Pick->SimTrain;
				const FWbVmLine* Line = Ui->Model.Line(Pick->LineId);
				Ui->MenuCaption = Pick->Name + (Line ? TEXT(" \u00B7 ") + Line->Name : FString());
			}
			MenuTrainAt = NowS;
			bFirst |= MenuTrain != Was;
			DriftT = (MenuTrainPick % 4) * 25.0;
		}
		if (MenuTrain != 0xFFFFFFFFu && TrainVehicle(MenuTrain, 0, Info) && !FVector2D(Info.Position.X, Info.Position.Y).IsNearlyZero(1.0))
		{
			FWbCamPose Ride = AWbCameraPawn::DefaultPose();
			Ride.Bearing = 140.0 + DriftT * 1.6;
			Ride.Pitch = 24.0 + 2.0 * FMath::Sin(DriftT * 0.05);
			Ride.Dist = 520.0 + 60.0 * FMath::Sin(DriftT * 0.037 + 1.0);
			const double Rb = FMath::DegreesToRadians(Ride.Bearing);
			const FVector2D RRight(FMath::Cos(Rb), -FMath::Sin(Rb));
			const double RWide = 2.0 * Ride.Dist * FMath::Tan(FMath::DegreesToRadians(Ride.Fov * 0.5));
			Ride.Look = FVector2D(Info.Position.X, Info.Position.Y) - RRight * (0.14 * RWide);
			Ride.LookZ = Info.Position.Z;
			Cam->SetDirected(Ride, bFirst);
			return;
		}
		Ui->MenuCaption.Reset();
	}
	FWbCamPose Pose = AWbCameraPawn::DefaultPose();
	Pose.Bearing = 205.0 + DriftT * 1.5;
	Pose.Pitch = 30.0 + 3.0 * FMath::Sin(DriftT * 0.045);
	Pose.Dist = 1050.0 + 90.0 * FMath::Sin(DriftT * 0.031 + 1.0);
	const double B = FMath::DegreesToRadians(Pose.Bearing);
	const FVector2D Right(FMath::Cos(B), -FMath::Sin(B));
	const double Wide = 2.0 * Pose.Dist * FMath::Tan(FMath::DegreesToRadians(Pose.Fov * 0.5));
	Pose.Look = WS->MainPlace - Right * (0.11 * Wide);
	Cam->SetDirected(Pose, bFirst);
}

void UWbUiSubsystem::EdgeScroll(float DeltaTime)
{
	// The view moves while the pointer rests on an edge of the screen (Settings, Controls), never behind a menu.
	if (!Ui->Set.bEdgeScroll || Ui->MenuUp() || Mode != 2 || !GEngine || !GEngine->GameViewport || !FSlateApplication::Get().IsActive()) { return; }
	FVector2D Mouse;
	if (!GEngine->GameViewport->GetMousePosition(Mouse)) { return; }
	FVector2D Size;
	GEngine->GameViewport->GetViewportSize(Size);
	const double Edge = 3.0;
	const double Sx = Mouse.X <= Edge ? -1.0 : Mouse.X >= Size.X - 1.0 - Edge ? 1.0 : 0.0, Sy = Mouse.Y <= Edge ? 1.0 : Mouse.Y >= Size.Y - 1.0 - Edge ? -1.0 : 0.0;
	if (Sx == 0.0 && Sy == 0.0) { return; }
	AWbCameraPawn* Cam = AWbCameraPawn::Get(this);
	if (!Cam || Cam->IsFollowing()) { return; }
	FWbCamPose T = Cam->GetTarget();
	const double Speed = T.Dist * FWbTune::Get().F(TEXT("cam.pan_speed"), 0.55f) * DeltaTime;
	const double B = FMath::DegreesToRadians(T.Bearing);
	const FVector2D Fwd(FMath::Sin(B), FMath::Cos(B)), Side(FMath::Cos(B), -FMath::Sin(B));
	T.Look += (Fwd * Sy + Side * Sx) * Speed;
	Cam->SetTarget(T);
}
