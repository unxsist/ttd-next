#include "WbAudio.h"
#include "WbCamera.h"
#include "WbChain.h"
#include "WbCommon.h"
#include "WbCore.h"
#include "WbGame.h"
#include "WbTune.h"
#include "WbWarmup.h"
#include "Ui/WbHud.h"

#include "AudioDevice.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "Components/AudioComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformFileManager.h"
#include "ISubmixBufferListener.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundSubmix.h"
#include "Sound/SoundWave.h"

/** What the main mix renders, kept for -wbaudiorec (the audio thread appends, the game thread writes the file). */
class FWbAudioTap : public ISubmixBufferListener
{
public:
	FCriticalSection Lock;
	TArray<float> Data;
	int32 Channels = 0, Rate = 0;
	float Scale = 1.0f;     // undoes the quiet (and the player's volume): the recording is the mix as designed
	bool bOn = true;
	virtual void OnNewSubmixBuffer(const USoundSubmix*, float* Audio, int32 NumSamples, int32 NumChannels, const int32 SampleRate, double) override
	{
		FScopeLock L(&Lock);
		if (!bOn) { return; }
		Channels = NumChannels; Rate = SampleRate;
		const int32 At = Data.Num();
		Data.AddUninitialized(NumSamples);
		for (int32 i = 0; i < NumSamples; ++i) { Data[At + i] = Audio[i] * Scale; }
	}
	virtual const FString& GetListenerName() const override { static const FString N(TEXT("WbAudioTap")); return N; }
};

namespace
{
	// s3b, stage c (the third age): a diesel engine. wbg::is_diesel (s4a-game's core) when the core has it, found by
	// argument-dependent lookup at compile time; else the kinds s4a-game gave (Wagtail 15, Swift 16 and 17, Godwit 18 and
	// 19). The Wagtail is the small one (its own short horn).
	template <typename K> auto WbDieselImpl(int, K Kind) -> decltype(bool(is_diesel(Kind))) { return is_diesel(Kind); }
	template <typename K> bool WbDieselImpl(long, K Kind) { const int32 N = int32(Kind); return N >= 15 && N <= 19; }
	bool WbIsDiesel(wbg::VehicleKind Kind) { return WbDieselImpl(0, Kind); }
	bool WbIsSmallDiesel(wbg::VehicleKind Kind) { return WbIsDiesel(Kind) && int32(Kind) == 15; }
}

namespace { TMap<FString, int32>& GCueCountsRef() { static TMap<FString, int32> M; return M; } int32& GCueCountsRef(const TCHAR* Name) { return GCueCountsRef().FindOrAdd(Name); } }     // step 3: the named cues asked for

namespace
{
	UWbAudio* GAudio = nullptr;

	// The beds, in this order (BedComps, BedVol).
	enum EBed { Meadow, Woods, Lake, BrookBed, Air, NumBeds };
	const TCHAR* const BedNames[NumBeds] = { TEXT("amb/meadow_loop"), TEXT("amb/woods_loop"), TEXT("amb/lake_loop"), TEXT("amb/brook_loop"), TEXT("amb/high_wind_loop") };

	float Smooth(float V, float Target, float Dt, float Tau) { return V + (Target - V) * (1.0f - FMath::Exp(-Dt / FMath::Max(Tau, 0.01f))); }

	/** The 44-byte header of a 32-bit float WAV holding Bytes of samples. */
	TArray<uint8> WavHeader(uint32 Bytes, int32 Channels, int32 Rate)
	{
		TArray<uint8> B;
		auto U32 = [&](uint32 V) { B.Append(reinterpret_cast<uint8*>(&V), 4); };
		auto U16 = [&](uint16 V) { B.Append(reinterpret_cast<uint8*>(&V), 2); };
		B.Append(reinterpret_cast<const uint8*>("RIFF"), 4); U32(36u + Bytes); B.Append(reinterpret_cast<const uint8*>("WAVE"), 4);
		B.Append(reinterpret_cast<const uint8*>("fmt "), 4); U32(16); U16(3); U16(uint16(Channels)); U32(uint32(Rate)); U32(uint32(Rate * Channels * 4)); U16(uint16(Channels * 4)); U16(32);
		B.Append(reinterpret_cast<const uint8*>("data"), 4); U32(Bytes);
		return B;
	}
}

// ------------------------------------------------------------------------------------------------ the listener (2b)
// The world's working sounds without anyone calling: WbAudio reads game-age's chain views (FWbChain: goods events,
// world events, the sites, the crawl) and calls its own hooks. Found at compile time, so this file builds before and
// after those views are in main. Off with audio.listen 0; a kind that another caller sends stands aside for a minute.
namespace
{
	// 2b: the listener (TickListen): true while it calls Works itself; when each kind last came from another caller
	bool GListening = false;
	double GExternalAt[int32(EWbWorldSound::Count)] = { -1e9, -1e9, -1e9, -1e9, -1e9, -1e9, -1e9, -1e9, -1e9, -1e9, -1e9, -1e9, -1e9 };

	template <typename T> auto ListenBuildSites(int, const T& C) -> decltype((void)C.BuildSites(), void())
	{
		for (const auto& B : C.BuildSites()) { if (B.Progress < 1.0f) { UWbAudio::Works(EWbWorldSound::Site, B.World, B.Id); } }
	}
	template <typename T> void ListenBuildSites(long, const T&) {}

	template <typename T> auto WbCrawls(int, const T& C, uint32 Train) -> decltype((void)C.IsCrawling(Train), bool()) { return C.IsCrawling(Train); }
	template <typename T> bool WbCrawls(long, const T&, uint32) { return false; }

	struct FWbListenState { uint64 Goods = 0, World = 0; bool bPrimed = false; double SitesAt = 0.0; TMap<uint32, TPair<int32, double>> Made; };
	FWbListenState GListen;

	FName WbGoodName(const FWbChain& C, int32 Good) { const FWbGood* G = C.Good(Good); return G ? G->Id : NAME_None; }

	template <typename T> auto WbListen(int, const T& C, double Now) -> decltype((void)C.GoodsEvents(), (void)C.WorldEvents(), (void)C.Sites()[0].LastMadeAt, (void)C.Sites()[0].KindId, void())
	{
		if (!GListen.bPrimed) { GListen.Goods = C.GoodsEventSeq(); GListen.World = C.WorldEventSeq(); GListen.bPrimed = true; return; }
		GListening = true;
		// goods moving between a wagon and a platform (kinds: 1 loaded, 2 unloaded, 6 delivered to a town)
		for (const auto& E : C.GoodsEvents())
		{
			if (E.Seq <= GListen.Goods) { continue; }
			const int32 K = int32(E.Kind);
			if (K == 1) { UWbAudio::Works(EWbWorldSound::Load, E.World, E.Station, WbGoodName(C, E.Good)); }
			else if (K == 2 || K == 6) { UWbAudio::Works(EWbWorldSound::Unload, E.World, E.Station, WbGoodName(C, E.Good)); }
		}
		GListen.Goods = FMath::Max(GListen.Goods, C.GoodsEventSeq());
		// the world (kinds: 4 a building site begun, 5 a house built, 9 saved: Id 1 by hand)
		for (const auto& E : C.WorldEvents())
		{
			if (E.Seq <= GListen.World) { continue; }
			const int32 K = int32(E.Kind);
			if (K == 4) { UWbAudio::Works(EWbWorldSound::Site, E.World, E.Id); }
			else if (K == 5) { UWbAudio::Works(EWbWorldSound::HouseDone, E.World, E.Id); }
			else if (K == 9) { UWbAudio::Ui(EWbUiSound::Saved, NAME_None, E.Id == 1 ? 1 : 0); }
		}
		GListen.World = FMath::Max(GListen.World, C.WorldEventSeq());
		// the places at work, four times a second (each place keeps its own pauses in PlayWorks)
		if (Now >= GListen.SitesAt)
		{
			GListen.SitesAt = Now + 0.25;
			const double Wall = FPlatformTime::Seconds();
			for (const auto& S : C.Sites())
			{
				// working: the view says so, or it made something in the last few seconds (Made rose; LastMadeAt when set)
				TPair<int32, double>& M = GListen.Made.FindOrAdd(S.Id * 8u + uint32(S.Source + 1), TPair<int32, double>(S.Made, -1e9));
				if (S.Made > M.Key) { M.Value = Now; }
				M.Key = S.Made;
				const bool bWorking = S.bWorking || Wall - S.LastMadeAt < 6.0 || Now - M.Value < 8.0;
				if (!bWorking) { continue; }
				const FString K = S.KindId.ToString();
				const uint32 P = S.Id * 8u + uint32(S.Source + 1);
				if (K == TEXT("camp")) { UWbAudio::Works(EWbWorldSound::Axe, S.Anchor, P); UWbAudio::Works(EWbWorldSound::CampSaw, S.Anchor, P); UWbAudio::Works(EWbWorldSound::TreeFall, S.Anchor, P); }
				else if (K == TEXT("pit") || K == TEXT("coal_pit")) { UWbAudio::Works(EWbWorldSound::PitWheel, S.Anchor, P); UWbAudio::Works(EWbWorldSound::Crane, S.Anchor, P); }
				else if (K == TEXT("mine") || K == TEXT("ore_mine")) { UWbAudio::Works(EWbWorldSound::MineCart, S.Anchor, P); UWbAudio::Works(EWbWorldSound::Crane, S.Anchor, P); }
				else if (K == TEXT("sawmill")) { UWbAudio::Works(EWbWorldSound::MillSaw, S.Anchor, P); }
				else if (K == TEXT("ironworks")) { UWbAudio::Works(EWbWorldSound::Blast, S.Anchor, P); UWbAudio::Works(EWbWorldSound::Hammer, S.Anchor, P); UWbAudio::Works(EWbWorldSound::Crane, S.Anchor, P); }
			}
			// building sites at work (kept sparse by Site's own pauses)
			ListenBuildSites(0, C);
		}
		GListening = false;
	}
	template <typename T> void WbListen(long, const T&, double) {}
}

// ------------------------------------------------------------------------------------------------ life

void UWbAudio::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	GAudio = this;
	bOn = FWbTune::Get().F(TEXT("audio.on"), 1.0f) > 0.5f;
	FAudioDevice* Dev = InWorld.GetAudioDeviceRaw();
	bHaveDevice = Dev != nullptr && GEngine && GEngine->UseSound();
	UE_LOG(LogWb, Display, TEXT("LogWb: audio %s"), !bOn ? TEXT("off (audio.on 0)") : bHaveDevice ? TEXT("on") : TEXT("off: no audio device (-nosound)"));
	if (!bOn || !bHaveDevice) { return; }

	// Presentation only (never game state): a new session hears its birds at other times; a recording stays repeatable.
	if (!FCString::Strifind(FCommandLine::Get(), TEXT("wbaudiorec="))) { Rng.Initialize(int32(FPlatformTime::Cycles())); }

	// fix-2a (the hitches, 2026-11-22): every sound was loaded the first time it played, on the game thread
	// (FlushAsyncLoading in the log at the first arrival, a build, a click), and every missing variant of a name was
	// tried the same way. Now the sounds the package holds are listed once from the asset registry and all loaded here,
	// before the loading screen; a name not in the list is never looked for.
	{
		const double T0 = FPlatformTime::Seconds();
		TArray<FAssetData> Found;
		IAssetRegistry& Reg = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
		if (!FPlatformProperties::RequiresCookedData()) { Reg.ScanPathsSynchronous({ TEXT("/Game/Sound") }, false); }
		Reg.GetAssetsByPath(FName(TEXT("/Game/Sound")), Found, true);
		for (const FAssetData& A : Found)
		{
			if (A.AssetClassPath.GetAssetName() != TEXT("SoundWave")) { continue; }
			FString Name = A.PackageName.ToString();
			if (!Name.RemoveFromStart(TEXT("/Game/Sound/"))) { continue; }
			KnownSounds.Add(Name);
		}
		bKnowSounds = KnownSounds.Num() > 0;
		int32 Loaded = 0;
		for (const FString& N : KnownSounds) { Loaded += Wave(N, true) ? 1 : 0; }
		UE_LOG(LogWb, Display, TEXT("LogWb: audio: %d sounds loaded at start in %.0f ms"), Loaded, (FPlatformTime::Seconds() - T0) * 1000.0);
	}

	Spatial = NewObject<USoundAttenuation>(this);
	// Panned by where it is (left or right of the view) but never quieter with distance: the game sets every level
	// itself from the zoom and the distance to the view's middle (the camera is hundreds of metres up).
	Spatial->Attenuation.bAttenuate = false;
	Spatial->Attenuation.bSpatialize = true;
	Spatial->Attenuation.bAttenuateWithLPF = false;
	Spatial->Attenuation.bEnableOcclusion = false;
	Spatial->Attenuation.bEnableReverbSend = false;

	for (int32 b = 0; b < NumBeds; ++b)
	{
		UAudioComponent* C = nullptr;
		if (USoundWave* W = Wave(BedNames[b]))
		{
			C = UGameplayStatics::CreateSound2D(&InWorld, W, 0.001f, 1.0f, 0.0f, nullptr, false, false);
			if (C) { C->bIsUISound = false; C->Play(Rng.FRandRange(0.0f, FMath::Max(0.0f, W->Duration - 1.0f))); }
		}
		BedComps.Add(C);
		BedVol.Add(0.0f);
	}
	const int32 Voices = FMath::Clamp(int32(FWbTune::Get().F(TEXT("audio.train_voices"), 3.0f)), 1, 8);
	for (int32 v = 0; v < Voices; ++v)
	{
		UAudioComponent* C = nullptr;
		if (USoundWave* W = Wave(TEXT("train/hiss_loop")))
		{
			C = UGameplayStatics::CreateSound2D(&InWorld, W, 0.001f, Rng.FRandRange(0.96f, 1.04f), 0.0f, nullptr, false, false);
			if (C)
			{
				C->bIsUISound = false;
				C->bAllowSpatialization = true;
				C->AttenuationSettings = Spatial;
				C->Play(Rng.FRandRange(0.0f, 3.0f));
			}
		}
		Hiss.Add(C);
		HissVol.Add(0.0f);
		// s3b (the third age): a diesel's engine note, one loop per voice beside the hiss (made only when the sound exists)
		UAudioComponent* R = nullptr;
		if (USoundWave* RW = Wave(TEXT("age3/diesel_run_loop"), true))
		{
			R = UGameplayStatics::CreateSound2D(&InWorld, RW, 0.001f, 1.0f, 0.0f, nullptr, false, false);
			if (R) { R->bIsUISound = false; R->bAllowSpatialization = true; R->AttenuationSettings = Spatial; }
		}
		Run.Add(R);
		RunVol.Add(0.0f);
		RunCrawl.Add(false);
		HissTrain.Add(0);
	}

	// -wbaudiorec=<file.wav> [-wbaudiorecs=<seconds>]: record the main mix; -wbaudioquiet=<dB>: play it quieter.
	const TCHAR* Cmd = FCommandLine::Get();
	float QuietDb = 0.0f;
	if (FParse::Value(Cmd, TEXT("wbaudioquiet="), QuietDb)) { Quiet = FMath::Pow(10.0f, -FMath::Abs(QuietDb) / 20.0f); }
	if (FParse::Value(Cmd, TEXT("wbaudiorec="), TapFile))
	{
		float Secs = 0.0f;
		FParse::Value(Cmd, TEXT("wbaudiorecs="), Secs);
		// A run from a script has no window focus: Unreal would play it at the unfocused volume (none).
		FApp::SetUnfocusedVolumeMultiplier(1.0f);
		Tap = MakeShared<FWbAudioTap, ESPMode::ThreadSafe>();
		Dev->RegisterSubmixBufferListener(Tap.ToSharedRef(), Dev->GetMainSubmixObject());
		TapStart = FPlatformTime::Seconds();
		TapUntil = Secs > 0.0f ? TapStart + Secs : 0.0;
		bTapStarted = !FParse::Param(Cmd, TEXT("wbaudiorecmark"));
		if (!bTapStarted) { Tap->bOn = false; TapUntil = 0.0; }
		Events.Add(TEXT("t,what,vol,group"));
		UE_LOG(LogWb, Display, TEXT("LogWb: audio recording to %s (quiet %.1f dB)"), *TapFile, QuietDb);
	}
	ApplyVolume();
}

void UWbAudio::FlushTap()
{
	// 2b: the recording goes to disk every few seconds (a crash keeps what was recorded): the new samples are appended and
	// the header's sizes rewritten; the events file is rewritten whole
	if (!Tap.IsValid()) { return; }
	TArray<float> Data;
	int32 Ch = 0, Rate = 0;
	{
		FScopeLock L(&Tap->Lock);
		Data = MoveTemp(Tap->Data);
		Tap->Data.Reset();
		Ch = Tap->Channels; Rate = Tap->Rate;
	}
	if (Ch <= 0 || Rate <= 0) { return; }
	if (!TapHandle)
	{
		TapCh = Ch; TapRate = Rate; TapBytes = 0;
		TapHandle.Reset(FPlatformFileManager::Get().GetPlatformFile().OpenWrite(*TapFile, false, true));
		if (!TapHandle) { return; }
		const TArray<uint8> H = WavHeader(0, Ch, Rate);
		TapHandle->Write(H.GetData(), H.Num());
	}
	const int64 Bytes = int64(Data.Num()) * 4;
	TapHandle->SeekFromEnd(0);
	TapHandle->Write(reinterpret_cast<const uint8*>(Data.GetData()), Bytes);
	TapBytes += Bytes;
	const TArray<uint8> H = WavHeader(uint32(TapBytes), TapCh, TapRate);
	TapHandle->Seek(0);
	TapHandle->Write(H.GetData(), H.Num());
	TapHandle->Flush();
	FFileHelper::SaveStringArrayToFile(Events, *FPaths::ChangeExtension(TapFile, TEXT("csv")));
}

void UWbAudio::StopTap()
{
	if (!Tap.IsValid()) { return; }
	if (UWorld* W = GetWorld()) { if (FAudioDevice* Dev = W->GetAudioDeviceRaw()) { Dev->UnregisterSubmixBufferListener(Tap.ToSharedRef(), Dev->GetMainSubmixObject()); } }
	FlushTap();
	{ FScopeLock L(&Tap->Lock); Tap->bOn = false; }
	TapHandle.Reset();
	UE_LOG(LogWb, Display, TEXT("LogWb: audio recorded %.1f s (%d channels, %d Hz) to %s"), TapBytes / 4.0 / FMath::Max(1, TapCh * TapRate), TapCh, TapRate, *TapFile);
	Tap.Reset();
}

void UWbAudio::Deinitialize()
{
	StopTap();
	if (GAudio == this) { GAudio = nullptr; }
	for (UAudioComponent* C : BedComps) { if (C) { C->Stop(); } }
	for (UAudioComponent* C : Hiss) { if (C) { C->Stop(); } }
	for (UAudioComponent* C : Run) { if (C) { C->Stop(); } }
	if (MusicComp) { MusicComp->Stop(); }
	Super::Deinitialize();
}

void UWbAudio::ApplyVolume()
{
	if (!bOn || !bHaveDevice) { return; }
	float Player = 1.0f;
	bool bMuted = false;
	if (UWbGame* G = Game.Get()) { Player = G->Settings().VolumePct / 100.0f; bMuted = G->Settings().bMuted; }
	// A setting's 0..1 is squared: half way is about -12 dB, as the ear hears it.
	const float Primary = bMuted ? 0.0f : FMath::Square(FMath::Clamp(Player, 0.0f, 1.0f)) * FWbTune::Get().F(TEXT("audio.master"), 1.0f);
	if (UWorld* W = GetWorld()) { if (FAudioDevice* Dev = W->GetAudioDeviceRaw()) { Dev->SetTransientPrimaryVolume(FMath::Max(Primary * Quiet, 0.0f)); } }
	if (Tap.IsValid()) { FScopeLock L(&Tap->Lock); Tap->Scale = Primary * Quiet > 1e-6f ? 1.0f / (Primary * Quiet) : 0.0f; }
}

// ------------------------------------------------------------------------------------------------ sounds

USoundWave* UWbAudio::Wave(const FString& Name, bool bProbe)
{
	if (TObjectPtr<USoundWave>* Found = Waves.Find(Name)) { return *Found; }
	if (bKnowSounds && !KnownSounds.Contains(Name))     // fix-2a: not in the package; never a load on the game thread
	{
		Waves.Add(Name, nullptr);
		if (!bProbe) { UE_LOG(LogWb, Display, TEXT("LogWb: audio: no sound %s"), *Name); }
		return nullptr;
	}
	const FString Leaf = FPaths::GetCleanFilename(Name);
	USoundWave* W = LoadObject<USoundWave>(nullptr, *FString::Printf(TEXT("/Game/Sound/%s.%s"), *Name, *Leaf), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (W && Name.EndsWith(TEXT("_loop"))) { W->VirtualizationMode = EVirtualizationMode::PlayWhenSilent; }
	Waves.Add(Name, W);
	if (!W && !bProbe) { UE_LOG(LogWb, Display, TEXT("LogWb: audio: no sound %s"), *Name); }
	return W;
}

USoundWave* UWbAudio::Pick(const FString& Name)
{
	int32 N = 0;
	while (N < 12 && Wave(FString::Printf(TEXT("%s_%02d"), *Name, N + 1), true)) { ++N; }
	if (N == 0) { return Wave(Name); }
	int32& Last = LastPick.FindOrAdd(Name, -1);
	int32 K = Rng.RandRange(0, N - 1);
	if (N > 1 && K == Last) { K = (K + 1 + Rng.RandRange(0, N - 2)) % N; }
	Last = K;
	return Wave(FString::Printf(TEXT("%s_%02d"), *Name, K + 1));
}

float UWbAudio::GroupGain(const TCHAR* Group) const
{
	const FWbTune& T = FWbTune::Get();
	if (FCString::Strcmp(Group, TEXT("ambience")) == 0 || FCString::Strcmp(Group, TEXT("birds")) == 0) { return T.F(TEXT("audio.ambience"), 1.1f); }
	if (FCString::Strcmp(Group, TEXT("trains")) == 0) { return T.F(TEXT("audio.trains"), 1.0f); }
	if (FCString::Strcmp(Group, TEXT("building")) == 0) { return T.F(TEXT("audio.building"), 1.3f); }
	if (FCString::Strcmp(Group, TEXT("works")) == 0) { return T.F(TEXT("audio.works"), 1.0f); }
	return T.F(TEXT("audio.ui"), 0.45f);
}

void UWbAudio::Log(const FString& What, float Vol, const TCHAR* Group)
{
	if (!Tap.IsValid()) { return; }
	Events.Add(FString::Printf(TEXT("%.3f,%s,%.3f,%s"), FPlatformTime::Seconds() - TapStart, *What, Vol, Group));
}

void UWbAudio::Play(const FString& Name, float Vol, float Pitch, const FVector* At, const TCHAR* Group)
{
	if (!bOn || !bHaveDevice) { return; }
	USoundWave* W = Pick(Name);
	if (!W) { return; }
	const float V = Vol * GroupGain(Group);
	if (V <= 0.0005f) { return; }
	if (At) { UGameplayStatics::PlaySoundAtLocation(GetWorld(), W, *At, V, Pitch, 0.0f, Spatial); }
	else { UGameplayStatics::PlaySound2D(GetWorld(), W, V, Pitch); }
	Log(W->GetName(), V, Group);
}

// ------------------------------------------------------------------------------------------------ the hooks

void UWbAudio::Build(uint8 Event, const FVector& At)
{
	UWbAudio* A = GAudio;
	if (!A || !A->bOn || !A->bHaveDevice || !A->Game.IsValid()) { return; }
	const wbg::Core& C = A->Game->Core();
	const FVector M = Wb::ToMap(At);
	const int32 X = FMath::FloorToInt(M.X), Y = FMath::FloorToInt(M.Y);
	const bool bIn = X >= 0 && Y >= 0 && X < C.width() && Y < C.height();
	const wbg::Tile T = bIn ? C.tile(X, Y) : wbg::Tile();
	FString Name;
	float Gap = 0.05f, Vol = 1.0f;
	switch (Event)
	{
	case 0: Name = T.station ? TEXT("build/platform") : TEXT("build/tap"); Gap = FWbTune::Get().F(TEXT("audio.tap_gap"), 0.05f); break;
	case 1: Name = TEXT("build/depot_01"); Gap = 0.3f; break;
	case 2: Name = T.tunnel_mouth ? TEXT("build/tunnel_01") : TEXT("build/bridge_01"); Gap = 0.18f; Vol = 0.8f; break;
	case 3: Name = TEXT("build/pluck"); Gap = FWbTune::Get().F(TEXT("audio.tap_gap"), 0.05f); Vol = 0.8f; break;
	case 4: Name = TEXT("build/earth"); Gap = 0.08f; break;
	case 5: Name = TEXT("build/trees_01"); Gap = 0.4f; Vol = 0.7f; break;
	default: return;
	}
	double& Last = A->LastPlayed.FindOrAdd(Name, -10.0);
	const double Wall = FPlatformTime::Seconds();
	if (Wall - Last < Gap) { return; }
	Last = Wall;
	// Further out the taps are softer (they never vanish: the player made them).
	const float Zoom = A->Game->GetRig() ? float(A->Game->GetRig()->TilesAcross()) : 40.0f;
	Vol *= FMath::GetMappedRangeValueClamped(FVector2f(20.0f, 120.0f), FVector2f(1.0f, 0.6f), Zoom) * A->Rng.FRandRange(0.8f, 1.0f);
	A->Play(Name, Vol, A->Rng.FRandRange(0.93f, 1.08f), &At, TEXT("building"));
}

void UWbAudio::OnExec(const wbg::Cmd& Cmd, const wbg::Result& R)
{
	UWbAudio* A = GAudio;
	if (!A || !A->bOn || !A->bHaveDevice) { return; }
	using K = wbg::CmdKind;
	if (!R.ok)
	{
		switch (Cmd.kind)
		{
		case K::RenameStation: case K::AddOrder: case K::RemoveOrder: case K::SkipOrder: case K::SetOrderNonStop: return;
		default: A->Play(TEXT("build/refuse_01"), 0.9f, A->Rng.FRandRange(0.97f, 1.02f), nullptr, TEXT("ui")); return;
		}
	}
	switch (Cmd.kind)
	{
	case K::BuyVehicle: case K::CloneTrain: A->Play(TEXT("build/cash_out_01"), 0.8f, 1.0f, nullptr, TEXT("building")); break;
	case K::SellVehicle: A->Play(TEXT("build/cash_in_01"), 0.8f, 1.0f, nullptr, TEXT("building")); break;
	case K::StartStopTrain:
		if (!Cmd.flag)
		{
			// started: the guard's whistle, where the train is (else the middle of the view)
			FVector At = FVector::ZeroVector;
			bool bAt = false;
			if (A->Game.IsValid())
			{
				for (const wbg::Train& T : A->Game->Core().trains(0.0f))
				{
					if (T.id == Cmd.id && T.vehicles.size()) { At = Wb::ToUE(T.vehicles.back().x, T.vehicles.back().y, T.vehicles.back().z); bAt = true; }
				}
			}
			A->Play(TEXT("train/guard_whistle_01"), 0.55f, A->Rng.FRandRange(0.97f, 1.03f), bAt ? &At : nullptr, TEXT("trains"));
		}
		break;
	default: break;
	}
}

void UWbAudio::OnUndo(bool bOk)
{
	UWbAudio* A = GAudio;
	if (!A) { return; }
	A->Play(bOk ? TEXT("uigen/close_01") : TEXT("build/refuse_01"), 0.8f, A->Rng.FRandRange(0.97f, 1.03f), nullptr, TEXT("ui"));
}

bool UWbAudio::OnAction(UWbGame* G, FName Id)
{
	UWbAudio* A = GAudio;
	const FString S = Id.ToString();
	if (S == TEXT("audio_mute") || S.StartsWith(TEXT("set_vol_")) || S.StartsWith(TEXT("set_music_")))
	{
		FWbSettings& Set = G->Settings();
		if (S == TEXT("audio_mute")) { Set.bMuted = !Set.bMuted; G->Hud().Toast(Set.bMuted ? TEXT("Sound off") : TEXT("Sound on"), 1.4f); }
		else if (S.StartsWith(TEXT("set_music_"))) { Set.MusicPct = FMath::Clamp(FCString::Atoi(*S.RightChop(10)), 0, 100); }
		else { Set.VolumePct = FMath::Clamp(FCString::Atoi(*S.RightChop(8)), 0, 100); Set.bMuted = false; }
		G->SaveSettings();
		if (A) { A->ApplyVolume(); }
		if (A && !Set.bMuted) { A->Play(TEXT("uigen/click_02"), 1.0f, 1.0f, nullptr, TEXT("ui")); }
		return true;
	}
	// One very soft tick per control used; those with a sound of their own (money, a train started, undo) go without.
	if (A && !S.StartsWith(TEXT("buy_")) && !S.StartsWith(TEXT("depot_sell")) && !S.EndsWith(TEXT("_go")) && !S.EndsWith(TEXT("_clone"))
		&& S != TEXT("undo") && S != TEXT("redo"))
	{
		// 2b: the picture buttons' own small brass-and-wood click (three takes), else last night's tick
		if (A->Wave(TEXT("ui2/button_01"), true)) { A->PlayUi(EWbUiSound::Button, NAME_None, 1, 0.5f); }
		else { A->Play(TEXT("uigen/click_02"), FWbTune::Get().F(TEXT("audio.click"), 0.6f), A->Rng.FRandRange(0.97f, 1.03f), nullptr, TEXT("ui")); }
	}
	return false;
}

// ------------------------------------------------------------------------------------------------ step 1c: signals

float UWbAudio::ViewGain(const FVector& At) const
{
	if (!Game.IsValid() || !Game->GetRig()) { return 0.0f; }
	const FWbTune& T = FWbTune::Get();
	const AWbCameraRig* Rig = Game->GetRig();
	const FVector F = Wb::ToMap(Rig->GetView().Focus), M = Wb::ToMap(At);
	const float Zoom = float(Rig->TilesAcross());
	const float ZoomGain = FMath::Min(1.0f, FMath::Pow(T.F(TEXT("audio.train_near_tiles"), 14.0f) / FMath::Max(Zoom, 1.0f), T.F(TEXT("audio.train_zoom_exp"), 0.7f)));
	const float Radius = FMath::Max(6.0f, Zoom * T.F(TEXT("audio.train_radius"), 0.3f));
	const float D = FVector2f(M.X - F.X, M.Y - F.Y).Size();
	return ZoomGain / (1.0f + FMath::Square(D / Radius));
}

bool UWbAudio::Due(const FString& Key, double Gap)
{
	double& Last = LastPlayed.FindOrAdd(Key, -1000.0);
	if (Now - Last < Gap) { return false; }
	Last = Now;
	return true;
}

void UWbAudio::OnSignalArm(const FVector& At, bool bClear)
{
	UWbAudio* A = GAudio;
	if (!A || !A->bOn || !A->bHaveDevice || !A->Game.IsValid()) { return; }
	// A signal is small: heard only zoomed in and near the view's middle; a train passing a row of them is a few clunks.
	const float G = A->ViewGain(At);
	if (G < FWbTune::Get().F(TEXT("audio.signal_min_gain"), 0.08f) || !A->Due(TEXT("signal/arm"), 0.12)) { return; }
	A->Play(bClear ? TEXT("signal/arm_01") : TEXT("signal/arm_02"), FWbTune::Get().F(TEXT("audio.signals"), 0.6f) * G * A->Rng.FRandRange(0.85f, 1.0f),
		A->Rng.FRandRange(0.94f, 1.06f), &At, TEXT("trains"));
}

void UWbAudio::OnTrainStart(uint32 TrainId, const FVector& At)
{
	UWbAudio* A = GAudio;
	if (!A || !A->bOn || !A->bHaveDevice || !A->Game.IsValid()) { return; }
	FEar& E = A->Ears.FindOrAdd(TrainId);
	// once per train per 4 s, and not on top of the leaving-a-platform whistle
	if (A->Now - E.TootAt < 4.0 || A->Now - E.WhistleAt < 1.5) { return; }
	const float G = A->ViewGain(At);
	if (G < FWbTune::Get().F(TEXT("audio.train_min_gain"), 0.03f)) { return; }
	E.TootAt = A->Now;
	if (E.bDiesel)
	{
		// s3b (the third age): a diesel starting from a signal: its short horn, quietly (nothing until it exists)
		if (A->Wave(TEXT("age3/diesel_horn_small_01"), true)) { A->Play(TEXT("age3/diesel_horn_small"), FWbTune::Get().F(TEXT("audio.start_toot"), 0.45f) * FWbTune::Get().F(TEXT("audio.diesel_horn"), 0.5f) * G, A->Rng.FRandRange(0.97f, 1.03f), &At, TEXT("trains")); }
		return;
	}
	A->Play(TEXT("train/start_toot"), FWbTune::Get().F(TEXT("audio.start_toot"), 0.45f) * G, A->Rng.FRandRange(0.96f, 1.04f), &At, TEXT("trains"));
}

void UWbAudio::OnCrash(const FVector& At)
{
	UWbAudio* A = GAudio;
	if (!A || !A->bOn || !A->bHaveDevice || !A->Game.IsValid()) { return; }
	if (!A->Due(TEXT("train/crash"), 1.5)) { return; }
	DuckMusic(5.0f, 0.85f);
	// heard at every zoom and from anywhere on the map (quieter far out): the player must know
	const float G = FMath::Max(FWbTune::Get().F(TEXT("audio.crash_floor"), 0.3f), A->ViewGain(At));
	A->Play(TEXT("train/crash_01"), FWbTune::Get().F(TEXT("audio.crash"), 1.0f) * G, A->Rng.FRandRange(0.97f, 1.02f), &At, TEXT("trains"));
}

void UWbAudio::OnHint()
{
	UWbAudio* A = GAudio;
	if (!A || !A->bOn || !A->bHaveDevice || !A->Due(TEXT("ui/hint"), 3.0)) { return; }
	A->Play(TEXT("ui/hint_01"), FWbTune::Get().F(TEXT("audio.hint"), 0.7f), 1.0f, nullptr, TEXT("ui"));
}

// ------------------------------------------------------------------------------------------------ birds

void UWbAudio::TickBirds(float Dt)
{
	const FWbTune& T = FWbTune::Get();
	const float Every = FMath::Max(5.0f, T.F(TEXT("audio.bird_every_s"), 40.0f));
	// The pause before the next call: never shorter than half the mean, now and then much longer (uneven).
	auto NextGap = [&]() { return double(Every) * (0.5 + 0.5 * -FMath::Loge(FMath::Max(Rng.FRand(), 0.02f))); };
	if (BirdAt < 0.0) { BirdAt = Now + NextGap() * 0.6; return; }
	if (Now < BirdAt) { return; }
	const float Level = T.F(TEXT("audio.birds"), 0.055f);
	const float Zoom = float(Game->GetRig()->TilesAcross());
	// Land birds over land, zoomed in: the share of the view that is wood or open land (Open also counts towns and
	// track: close enough), fading out from audio.bird_near_tiles to audio.bird_far_tiles across.
	const float Land = FMath::Clamp(Wood + Open, 0.0f, 1.0f);
	const float ZoomG = FMath::GetMappedRangeValueClamped(FVector2f(T.F(TEXT("audio.bird_near_tiles"), 30.0f), T.F(TEXT("audio.bird_far_tiles"), 75.0f)), FVector2f(1.0f, 0.0f), Zoom);
	if (Level <= 0.0f || Now < BirdBusy || Land < 0.3f || ZoomG <= 0.05f)
	{
		BirdAt = Now + 3.0 + Rng.FRand() * 4.0;   // not here, not now: look again in a few seconds
		return;
	}
	// a wood bird where the view holds woods, else a field bird
	const bool bWood = Rng.FRand() < FMath::Clamp(Wood * 1.6f, 0.0f, 0.9f);
	const FString Group = bWood ? TEXT("bird/wood") : TEXT("bird/field");
	USoundWave* W = nullptr;
	for (int32 Try = 0; Try < 3 && (!W || W->GetName() == LastBird); ++Try) { W = Pick(Group); }
	BirdAt = Now + NextGap();
	if (!W) { return; }
	LastBird = W->GetName();
	BirdBusy = Now + W->Duration + 2.0;
	// to the left or the right of the view, at a random angle (the listener is the camera)
	FVector At = FVector::ZeroVector;
	bool bAt = false;
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		if (PC->PlayerCameraManager)
		{
			const FRotator R = PC->PlayerCameraManager->GetCameraRotation();
			const float Side = Rng.FRand() < 0.5f ? -1.0f : 1.0f;
			At = PC->PlayerCameraManager->GetCameraLocation() + R.Vector() * 1000.0f + FRotationMatrix(R).GetUnitAxis(EAxis::Y) * Side * Rng.FRandRange(500.0f, 1600.0f);
			bAt = true;
		}
	}
	const float Place = FMath::Lerp(0.5f, 1.0f, Land) * ZoomG;
	const float V = Level * Place * Rng.FRandRange(0.6f, 1.0f) * GroupGain(TEXT("birds"));
	if (V <= 0.0005f || !bOn || !bHaveDevice) { return; }
	if (bAt) { UGameplayStatics::PlaySoundAtLocation(GetWorld(), W, At, V, Rng.FRandRange(0.97f, 1.03f), 0.0f, Spatial); }
	else { UGameplayStatics::PlaySound2D(GetWorld(), W, V, Rng.FRandRange(0.97f, 1.03f)); }
	Log(W->GetName(), V, TEXT("birds"));
}

// ------------------------------------------------------------------------------------------------ every frame

void UWbAudio::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (!bOn || !bHaveDevice) { return; }
	const float Dt = FMath::Clamp(DeltaTime, 0.0f, 0.1f);
	Now += Dt;
	if (!Game.IsValid())
	{
		UWbGame* G = UWbGame::Get(GetWorld());
		if (!G || !G->GetRig()) { return; }
		Game = G;
		ApplyVolume();
	}
	if (Tap.IsValid() && TapUntil > 0.0 && FPlatformTime::Seconds() >= TapUntil) { StopTap(); }
	if (Tap.IsValid())
	{
		// measuring: a script marks a stretch with `console wb.Set audio.mark <n>`; with -wbaudiorecmark the recording
		// starts at the first mark (a long smoke before it is not kept)
		const float Mk = FWbTune::Get().F(TEXT("audio.mark"), 0.0f);
		if (Mk != TapMark)
		{
			TapMark = Mk;
			if (!bTapStarted)
			{
				bTapStarted = true;
				{ FScopeLock L(&Tap->Lock); Tap->Data.Reset(); Tap->bOn = true; }
				TapStart = FPlatformTime::Seconds();
				Events.SetNum(1);
			}
			Events.Add(FString::Printf(TEXT("%.3f,mark m%g,0,mark"), FPlatformTime::Seconds() - TapStart, Mk));
		}
	}
	if (Tap.IsValid() && FPlatformTime::Seconds() >= TapFlushAt) { TapFlushAt = FPlatformTime::Seconds() + 5.0; FlushTap(); }
	TickBeds(Dt);
	TickBirds(Dt);
	TickTrains(Dt);
	TickMusic(Dt);
	TickTour(Dt);
	TickListen();
}

void UWbAudio::Survey()
{
	// What the view holds: tiles sampled on a grid over the part of the map in view (13 x 13 samples).
	const AWbCameraRig* Rig = Game->GetRig();
	const wbg::Core& C = Game->Core();
	const FVector F = Wb::ToMap(Rig->GetView().Focus);
	const double Half = FMath::Clamp(Rig->TilesAcross() * 0.4, 4.0, 64.0);
	int32 N = 0, Wd = 0, Wt = 0, Sh = 0;
	for (int32 j = 0; j < 13; ++j)
	{
		for (int32 i = 0; i < 13; ++i)
		{
			const int32 X = FMath::FloorToInt(F.X + (i / 6.0 - 1.0) * Half), Y = FMath::FloorToInt(F.Y + (j / 6.0 - 1.0) * Half);
			if (X < 0 || Y < 0 || X >= C.width() || Y >= C.height()) { continue; }
			const wbg::Tile T = C.tile(X, Y);
			++N;
			Wd += T.trees >= 2 ? 1 : 0;
			Wt += T.water ? 1 : 0;
			Sh += T.shore ? 1 : 0;
		}
	}
	if (N == 0) { Wood = 0; Water = 0; Brook = 0; Open = 1; return; }
	Wood = float(Wd) / N;
	const float Wet = float(Wt) / N, Shore = float(Sh) / N;
	// A narrow water (a stream, a pond's edge) has much shore for its water: a brook; a wide one laps.
	const float Narrow = FMath::Clamp(Shore / FMath::Max(Wet, 0.01f) - 0.6f, 0.0f, 1.0f);
	Water = FMath::Clamp((Wet + Shore * 0.5f) * FWbTune::Get().F(TEXT("audio.water_mul"), 2.0f), 0.0f, 1.0f) * (1.0f - Narrow * 0.6f);
	Brook = FMath::Clamp((Wet + Shore) * 4.0f, 0.0f, 1.0f) * Narrow;
	Open = FMath::Clamp(1.0f - Wood - Wet, 0.0f, 1.0f);
}

void UWbAudio::TickBeds(float Dt)
{
	if (Now >= SurveyAt) { Survey(); SurveyAt = Now + 0.3; }
	const FWbTune& T = FWbTune::Get();
	const float Zoom = float(Game->GetRig()->TilesAcross());
	// close (the place itself) .. far (mostly air)
	const float Far = FMath::GetMappedRangeValueClamped(FVector2f(T.F(TEXT("audio.near_tiles"), 18.0f), T.F(TEXT("audio.far_tiles"), 110.0f)), FVector2f(0.0f, 1.0f), Zoom);
	const float Place = FMath::Lerp(1.0f, T.F(TEXT("audio.place_far"), 0.12f), Far);
	// the wind's gusts (wind.* in tune.txt) lift the breeze a little
	const float Period = FMath::Max(2.0f, T.F(TEXT("wind.gust_m"), 55.0f) / FMath::Max(0.5f, T.F(TEXT("wind.gust_mps"), 9.0f)));
	const float G = FMath::Max(0.0f, FMath::Sin(float(Now) * 2.0f * PI / Period) * FMath::Sin(float(Now) * 2.0f * PI / (Period * 2.7f) + 1.3f));
	const float Gust = 1.0f + T.F(TEXT("wind.gust"), 0.5f) * T.F(TEXT("audio.gust"), 0.5f) * G;
	float Target[NumBeds];
	Target[Meadow] = Place * FMath::Clamp(Open * 1.2f, 0.0f, 1.0f) * T.F(TEXT("audio.meadow"), 1.0f) * FMath::Sqrt(Gust);
	Target[Woods] = Place * FMath::Clamp(Wood * 1.8f, 0.0f, 1.0f) * T.F(TEXT("audio.woods"), 0.9f);
	Target[Lake] = Place * Water * T.F(TEXT("audio.lake"), 0.6f);
	Target[BrookBed] = Place * Brook * T.F(TEXT("audio.brook"), 0.8f);
	Target[Air] = FMath::Lerp(T.F(TEXT("audio.air_near"), 0.2f), 1.0f, Far) * T.F(TEXT("audio.air"), 1.0f) * Gust;
	const float Tau = T.F(TEXT("audio.fade_s"), 2.5f), Amb = GroupGain(TEXT("ambience"));
	for (int32 b = 0; b < NumBeds; ++b)
	{
		BedVol[b] = Smooth(BedVol[b], Target[b], Dt, Tau);
		if (UAudioComponent* C = BedComps[b])
		{
			C->SetVolumeMultiplier(FMath::Max(0.001f, BedVol[b] * Amb));
			if (!C->IsPlaying()) { C->Play(); }
		}
	}
	if (Tap.IsValid() && FMath::Fmod(Now, 1.0) < Dt)
	{
		Events.Add(FString::Printf(TEXT("%.3f,beds %.2f %.2f %.2f %.2f %.2f zoom %.0f wood %.2f water %.2f brook %.2f,0,ambience"), FPlatformTime::Seconds() - TapStart,
			BedVol[0], BedVol[1], BedVol[2], BedVol[3], BedVol[4], Zoom, Wood, Water, Brook));
	}
}

void UWbAudio::TickTrains(float Dt)
{
	const FWbTune& T = FWbTune::Get();
	const AWbCameraRig* Rig = Game->GetRig();
	const wbg::Core& C = Game->Core();
	const FVector F = Wb::ToMap(Rig->GetView().Focus);
	const float Zoom = float(Rig->TilesAcross());
	const float ZoomGain = FMath::Min(1.0f, FMath::Pow(T.F(TEXT("audio.train_near_tiles"), 14.0f) / FMath::Max(Zoom, 1.0f), T.F(TEXT("audio.train_zoom_exp"), 0.7f)));
	const float Radius = FMath::Max(6.0f, Zoom * T.F(TEXT("audio.train_radius"), 0.3f));
	const int32 Voices = Hiss.Num();
	const bool bRunning = Game->GetSpeed() > 0;

	TSet<uint32> Seen;
	TArray<TPair<float, uint32>> Order;
	for (const wbg::Train& Tr : C.trains(0.0f))
	{
		if (Tr.vehicles.empty()) { continue; }
		Seen.Add(Tr.id);
		FEar& E = Ears.FindOrAdd(Tr.id);
		const wbg::Vehicle& V = Tr.vehicles[0];
		E.Pos = Wb::ToUE(V.x, V.y, V.z) + FVector(0, 0, 300.0);
		E.bInDepot = V.in_depot && Tr.depot != 0;
		const float D = FVector2f(V.x - F.X, V.y - F.Y).Size();
		E.Gain = ZoomGain / (1.0f + FMath::Square(D / Radius));
		Order.Add({ E.Gain, Tr.id });
		// distance run since the last frame (tiles; the counter wraps at 4096)
		float Moved = E.LastTrav < 0.0f ? 0.0f : FMath::Abs(V.travelled - E.LastTrav);
		if (Moved > 100.0f) { Moved = 0.0f; }
		E.LastTrav = V.travelled;
		const float Speed = Tr.speed_tiles_per_s;
		const bool bEngine = wbg::is_engine(V.kind);
		E.bEngine = bEngine;
		const bool bDiesel = bEngine && WbIsDiesel(V.kind);
		E.bDiesel = bDiesel;
		const wbg::TrainInfo Info = C.train(Tr.id);
		const bool bStanding = Info.standing;
		const bool bAudible = E.Gain > T.F(TEXT("audio.train_min_gain"), 0.03f) && !E.bInDepot;
		if (E.bKnown && bAudible && bEngine)
		{
			// leaving a station: the engine's whistle
			// braking into a platform: a soft squeal, once
			const wbg::Tile Ht = C.tile(FMath::Clamp(Tr.head_x, 0, C.width() - 1), FMath::Clamp(Tr.head_y, 0, C.height() - 1));
			// (a start from a signal away from a platform gets OnTrainStart's short toot instead, called by the signals)
			if (E.bStanding && !bStanding)
			{
				if (Ht.station && Now - E.TootAt > 1.5)
				{
					// step 3: the Lapwing's own higher whistle (age2/whistle_express) when it is made
					const bool bExpress = V.kind == wbg::VehicleKind::ExpressEngine && Wave(TEXT("age2/whistle_express"), true);
					if (V.kind == wbg::VehicleKind::ExpressEngine) { ++GCueCountsRef(TEXT("age2/whistle_express")); }
					if (bDiesel)
					{
						// s3b (the third age): a diesel's horn, the Wagtail's short one; nothing until the horns exist (never a
						// steam whistle on a diesel)
						const TCHAR* Horn = WbIsSmallDiesel(V.kind) ? TEXT("age3/diesel_horn_small") : TEXT("age3/diesel_horn");
						++GCueCountsRef(Horn);
						if (Wave(FString(Horn) + TEXT("_01"), true) || Wave(Horn, true)) { Play(Horn, T.F(TEXT("audio.diesel_horn"), 0.5f) * E.Gain, Rng.FRandRange(0.98f, 1.02f), &E.Pos, TEXT("trains")); }
					}
					else { Play(bExpress ? TEXT("age2/whistle_express") : TEXT("train/steam_whistle"), 0.5f * E.Gain, Rng.FRandRange(0.97f, 1.03f), &E.Pos, TEXT("trains")); }
					E.WhistleAt = Now;
				}
				E.bBraked = false;
			}
			if (!E.bBraked && !bStanding && Ht.station && Speed > 0.15f && Speed < E.LastSpeed - 0.002f && Info.status == wbg::TrainStatus::Heading && Info.status_station == Ht.station)
			{
				Play(TEXT("train/brake_01"), 0.45f * E.Gain, Rng.FRandRange(0.95f, 1.05f), &E.Pos, TEXT("trains"));
				E.bBraked = true;
			}
		}
		E.bStanding = bStanding;
		E.bKnown = true;
		const float SpeedN = FMath::Clamp(Speed / T.F(TEXT("audio.train_fast_tps"), 3.0f), 0.0f, 1.0f);
		E.LastSpeed = Speed;
		E.bCrawl = bEngine && (Crawling.Contains(Tr.id) || WbCrawls(0, Game->Chain(), Tr.id));
		if (!bAudible || !bRunning || !bEngine || Speed < 0.03f) { continue; }
		// the exhaust: beats at a rate that follows the speed; hard pulling away, softer at speed (s3b: a diesel has no
		// beats: its engine note is a loop of the voices below; only the wheels over the joints)
		const float Rate = FMath::Min(T.F(TEXT("audio.chuff_max"), 7.0f), T.F(TEXT("audio.chuff_min"), 1.6f) + T.F(TEXT("audio.chuff_per_tps"), 2.4f) * Speed);
		E.Phase += bDiesel ? 0.0f : Rate * Dt;
		if (E.Phase >= 1.0f)
		{
			E.Phase = FMath::Fmod(E.Phase, 1.0f);
			const float Accent = (E.Beat++ % 4 == 0) ? 1.0f : 0.8f;
			if (Crawling.Contains(Tr.id) || WbCrawls(0, Game->Chain(), Tr.id))
			{
				// 2b: no coal: a weak, wheezing beat (its own sound when made, else the normal one, low and thin), now and then
				// a beat missing
				if (Rng.FRand() < T.F(TEXT("audio.crawl_skip"), 0.25f)) { continue; }
				const bool bOwn = Wave(TEXT("train/chuff_weak_01"), true) != nullptr || Wave(TEXT("train/chuff_weak"), true) != nullptr;
				Play(bOwn ? TEXT("train/chuff_weak") : TEXT("train/chuff"), T.F(TEXT("audio.chuff"), 0.7f) * T.F(TEXT("audio.crawl"), 0.6f) * E.Gain * Accent,
					Rng.FRandRange(0.9f, 1.0f) * (bOwn ? 1.0f : 0.82f), &E.Pos, TEXT("trains"));
				continue;
			}
			// step 3: the Heron's deep slow chuff (age2/chuff_heavy) when it is made, else the chuff a little lower
			const bool bHeavy = V.kind == wbg::VehicleKind::HeavyEngine;
			if (bHeavy) { ++GCueCountsRef(TEXT("age2/chuff_heavy")); }
			const bool bHeavyOwn = bHeavy && Wave(TEXT("age2/chuff_heavy"), true);
			Play(bHeavyOwn ? TEXT("age2/chuff_heavy") : TEXT("train/chuff"), T.F(TEXT("audio.chuff"), 0.7f) * E.Gain * Accent * FMath::Lerp(1.0f, 0.55f, SpeedN), Rng.FRandRange(0.94f, 1.04f) * FMath::Lerp(0.95f, 1.08f, SpeedN) * (bHeavy && !bHeavyOwn ? 0.88f : 1.0f), &E.Pos, TEXT("trains"));
		}
		// the wheels over the rail joints
		E.JointAcc += Moved;
		const float JointTiles = T.F(TEXT("audio.joint_tiles"), 0.75f);
		if (E.JointAcc >= JointTiles)
		{
			E.JointAcc = FMath::Fmod(E.JointAcc, JointTiles);
			if (Speed > 0.3f) { Play(TEXT("train/joint"), T.F(TEXT("audio.joint"), 0.35f) * E.Gain * FMath::Lerp(0.5f, 1.0f, SpeedN), Rng.FRandRange(0.95f, 1.05f), &E.Pos, TEXT("trains")); }
		}
	}
	for (auto It = Ears.CreateIterator(); It; ++It) { if (!Seen.Contains(It.Key())) { It.RemoveCurrent(); } }
	for (auto It = Crawling.CreateIterator(); It; ++It) { if (!Seen.Contains(*It)) { It.RemoveCurrent(); } }

	// the hiss: the nearest few engines, louder standing
	Order.Sort([](const TPair<float, uint32>& A, const TPair<float, uint32>& B) { return A.Key > B.Key || (A.Key == B.Key && A.Value < B.Value); });
	const float Gain = GroupGain(TEXT("trains")) * T.F(TEXT("audio.hiss"), 0.3f);
	for (int32 v = 0; v < Voices; ++v)
	{
		UAudioComponent* Hc = Hiss[v];
		if (!Hc) { continue; }
		float Target = 0.0f;
		if (v < Order.Num())
		{
			const FEar& E = Ears.FindChecked(Order[v].Value);
			if (HissTrain[v] != Order[v].Value) { HissTrain[v] = Order[v].Value; }
			Hc->SetWorldLocation(E.Pos);
			if (!E.bInDepot && E.bEngine && !E.bDiesel) { Target = E.Gain * (E.LastSpeed < 0.05f ? 1.0f : T.F(TEXT("audio.hiss_running"), 0.15f)); }
			// s3b (the third age): a diesel's engine note: idling standing, rising in pitch and level with the speed; a low
			// uneven labouring idle while it crawls for want of diesel
			if (v < Run.Num() && Run[v])
			{
				UAudioComponent* Rc = Run[v];
				float RT = 0.0f, Pitch = 1.0f;
				if (!E.bInDepot && E.bDiesel && bRunning)
				{
					const float SpeedN = FMath::Clamp(E.LastSpeed / T.F(TEXT("audio.train_fast_tps"), 3.0f), 0.0f, 1.0f);
					RT = E.Gain * (E.LastSpeed < 0.05f ? T.F(TEXT("audio.diesel_idle"), 0.5f) : FMath::Lerp(0.75f, 1.0f, SpeedN)) * (E.bCrawl ? T.F(TEXT("audio.crawl"), 0.6f) : 1.0f);
					Pitch = E.bCrawl ? 0.9f : (E.LastSpeed < 0.05f ? 0.85f : FMath::Lerp(0.9f, 1.3f, SpeedN));
				}
				const bool bWantCrawl = E.bCrawl && Wave(TEXT("age3/diesel_crawl_loop"), true);
				if (bWantCrawl != RunCrawl[v] && RunVol[v] < 0.01f)
				{
					RunCrawl[v] = bWantCrawl;
					if (USoundWave* W = Wave(bWantCrawl ? TEXT("age3/diesel_crawl_loop") : TEXT("age3/diesel_run_loop"), true)) { Rc->Stop(); Rc->SetSound(W); }
				}
				if (bWantCrawl != RunCrawl[v]) { RT = 0.0f; }     // fade out, then the other loop
				Rc->SetWorldLocation(E.Pos);
				RunVol[v] = Smooth(RunVol[v], RT, Dt, 0.5f);
				Rc->SetPitchMultiplier(Pitch);
				Rc->SetVolumeMultiplier(FMath::Max(0.001f, RunVol[v] * GroupGain(TEXT("trains")) * T.F(TEXT("audio.diesel_run"), 0.3f)));
				if (RunVol[v] > 0.002f && !Rc->IsPlaying()) { Rc->Play(Rng.FRandRange(0.0f, 2.0f)); }
				else if (RunVol[v] <= 0.002f && Rc->IsPlaying()) { Rc->Stop(); }
			}
		}
		else if (v < Run.Num() && Run[v])
		{
			RunVol[v] = Smooth(RunVol[v], 0.0f, Dt, 0.5f);
			Run[v]->SetVolumeMultiplier(FMath::Max(0.001f, RunVol[v] * GroupGain(TEXT("trains")) * T.F(TEXT("audio.diesel_run"), 0.3f)));
			if (RunVol[v] <= 0.002f && Run[v]->IsPlaying()) { Run[v]->Stop(); }
		}
		HissVol[v] = Smooth(HissVol[v], Target, Dt, 0.4f);
		Hc->SetVolumeMultiplier(FMath::Max(0.001f, HissVol[v] * Gain));
		if (!Hc->IsPlaying()) { Hc->Play(); }
	}
}

// ------------------------------------------------------------------------------------------------ step 2b

namespace
{
	// The interface (the notes of step 2b-sound): sound name (a group name_01.. when several takes), its level key and
	// default, the shortest gap between two (seconds). All of them barely there: an interface sound plays hundreds of
	// times an hour.
	struct FUiDef { const TCHAR* Name; const TCHAR* Key; float Vol; float Gap; };
	const FUiDef UiDefs[int32(EWbUiSound::Count)] =
	{
		{ TEXT("ui2/tray_open"),  TEXT("audio.ui_tray"),   0.31f,  0.08f },
		{ TEXT("ui2/tray_close"), TEXT("audio.ui_tray"),   0.31f, 0.08f },
		{ TEXT("ui2/button"),     TEXT("audio.ui_button"), 0.55f, 0.05f },
		{ TEXT("ui2/locked"),     TEXT("audio.ui_locked"), 0.55f,  0.35f },
		{ TEXT("ui2/chip_in"),    TEXT("audio.ui_chip"),   0.62f, 0.2f },
		{ TEXT("ui2/chip_out"),   TEXT("audio.ui_chip"),   0.62f, 0.2f },
		{ TEXT("ui2/bar_full"),   TEXT("audio.ui_bar"),    0.4f,  0.6f },
		{ TEXT("ui2/deed"),       TEXT("audio.ui_deed"),   0.56f,  1.2f },
		{ TEXT("ui2/node"),       TEXT("audio.ui_node"),   0.63f,  1.5f },
		{ TEXT("ui2/age"),        TEXT("audio.ui_age"),    1.0f,  8.0f },
		{ TEXT("ui2/low_coal"),   TEXT("audio.ui_low"),    0.87f,  90.0f },
		{ TEXT("ui2/saved"),      TEXT("audio.ui_saved"),  0.4f,  2.0f },
		{ TEXT("ui2/town"),       TEXT("audio.ui_town"),   0.5f,  3.0f },
		{ TEXT("ui2/first"),      TEXT("audio.ui_first"),  0.56f, 2.0f },
	};
	// The world at work: name, level key and default, the pause per place, the pause between any two of the kind.
	struct FWorksDef { const TCHAR* Name; const TCHAR* Key; float Vol; float PlaceGap; float KindGap; };
	const FWorksDef WorksDefs[int32(EWbWorldSound::Count)] =
	{
		{ TEXT("works/mill_saw"),   TEXT("audio.w_mill_saw"),   0.2f,  7.0f,  3.0f },
		{ TEXT("works/axe"),        TEXT("audio.w_axe"),        0.28f,  9.0f,  3.0f },
		{ TEXT("works/camp_saw"),   TEXT("audio.w_camp_saw"),   0.18f, 12.0f, 5.0f },
		{ TEXT("works/tree_fall"),  TEXT("audio.w_tree_fall"),  0.26f, 45.0f, 20.0f },
		{ TEXT("works/pit_wheel"),  TEXT("audio.w_pit_wheel"),  0.39f, 14.0f, 5.0f },
		{ TEXT("works/mine_cart"),  TEXT("audio.w_mine_cart"),  0.2f, 12.0f, 5.0f },
		{ TEXT("works/blast"),      TEXT("audio.w_blast"),      0.23f,  16.0f, 6.0f },
		{ TEXT("works/hammer"),     TEXT("audio.w_hammer"),     0.21f, 7.0f,  2.5f },
		{ TEXT("works/crane"),      TEXT("audio.w_crane"),      0.28f,  8.0f,  3.0f },
		{ TEXT("works/load"),       TEXT("audio.w_load"),       0.31f, 2.0f,  0.7f },
		{ TEXT("works/unload"),     TEXT("audio.w_unload"),     0.22f,  2.0f,  0.7f },
		{ TEXT("works/site"),       TEXT("audio.w_site"),       0.54f, 9.0f,  3.5f },
		{ TEXT("works/house_done"), TEXT("audio.w_house_done"), 0.84f, 4.0f,  2.0f },
	};
	float GoodPitch(FName Good)
	{
		if (Good == TEXT("coal")) { return 0.9f; }
		if (Good == TEXT("iron")) { return 1.1f; }
		if (Good == TEXT("ore")) { return 0.94f; }
		if (Good == TEXT("logs")) { return 0.96f; }
		return 1.0f;
	}
}

bool UWbAudio::ScreenAt(float X01, FVector& Out) const
{
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (!PC || !PC->PlayerCameraManager) { return false; }
	const FRotator R = PC->PlayerCameraManager->GetCameraRotation();
	const float Pan = FMath::Clamp(X01 - 0.5f, -0.5f, 0.5f) * FWbTune::Get().F(TEXT("audio.ui_pan"), 0.6f);
	Out = PC->PlayerCameraManager->GetCameraLocation() + R.Vector() * 1000.0f + FRotationMatrix(R).GetUnitAxis(EAxis::Y) * Pan * 2000.0f;
	return true;
}

void UWbAudio::Ui(EWbUiSound S, FName Good, int32 Amount, float ScreenX01)
{
	UWbAudio* A = GAudio;
	if (!A || !A->bOn || !A->bHaveDevice || int32(S) >= int32(EWbUiSound::Count)) { return; }
	A->PlayUi(S, Good, Amount, ScreenX01);
}

void UWbAudio::PlayUi(EWbUiSound S, FName Good, int32 Amount, float X01)
{
	const FUiDef& D = UiDefs[int32(S)];
	const bool bChip = S == EWbUiSound::ChipIn || S == EWbUiSound::ChipOut;
	const FWbTune& Tn = FWbTune::Get();
	if (!bChip && !Due(FString(D.Name), D.Gap)) { return; }
	float Vol = Tn.F(D.Key, D.Vol);
	float Pitch = Rng.FRandRange(0.97f, 1.03f);
	if (bChip)
	{
		// 2b, last round (the lesson of the birds): a chip sounds once when a batch lands, the first good after a pause
		// (audio.ui_chip_pause_s without a call for that good), then stays silent for that good while the stream goes
		// on, at most one tick in audio.ui_chip_stream_s; a round number in the stock (100s, then 500s, then 1000s)
		// gets one slightly richer tick (the chip with a small soft ting) whenever it is crossed
		const FString GoodKey = FString::Printf(TEXT("%s:%s"), D.Name, *Good.ToString());
		double& LastCall = LastPlayed.FindOrAdd(GoodKey + TEXT("#call"), -1000.0);
		double& LastTick = LastPlayed.FindOrAdd(GoodKey + TEXT("#tick"), -1000.0);
		const bool bBatch = Now - LastCall >= Tn.F(TEXT("audio.ui_chip_pause_s"), 4.0f);
		const bool bLong = Now - LastTick >= Tn.F(TEXT("audio.ui_chip_stream_s"), 30.0f);
		LastCall = Now;
		bool bRound = false;
		if (S == EWbUiSound::ChipIn && Game.IsValid() && !Good.IsNone())
		{
			const int32 Gi = Game->Chain().GoodIndex(Good);
			if (Gi >= 0)
			{
				const int64 Have = Game->Chain().StockOf(Gi);
				int64& Was = StockSeen.FindOrAdd(Good, Have);
				const int64 Step = Have < 1000 ? 100 : Have < 5000 ? 500 : 1000;
				bRound = Was >= 0 && Have > Was && (Have / Step) > (Was / Step) && Have >= 100;
				Was = Have;
			}
		}
		if (!bBatch && !bLong && !bRound) { return; }
		LastTick = Now;
		// a bigger delivery ticks a little fuller; each good its own pitch (a good's own takes when made: ui2/chip_in_coal)
		Vol *= FMath::Lerp(0.75f, 1.0f, FMath::Clamp(FMath::LogX(10.0f, float(FMath::Max(Amount, 1))) / 2.0f, 0.0f, 1.0f));
		if (bRound) { Play(TEXT("ui2/bar_full"), Tn.F(TEXT("audio.ui_bar"), 0.4f) * Tn.F(TEXT("audio.ui_chip_round"), 0.35f), 1.12f, nullptr, TEXT("ui")); }
		const FString Own = FString::Printf(TEXT("%s_%s"), D.Name, *Good.ToString().ToLower());
		const bool bOwn = !Good.IsNone() && (Wave(Own + TEXT("_01"), true) != nullptr || Wave(Own, true) != nullptr);
		if (!bOwn) { Pitch *= GoodPitch(Good); }
		FVector At;
		const bool bAt = ScreenAt(X01, At);
		Play(bOwn ? Own : FString(D.Name), Vol, Pitch, bAt ? &At : nullptr, TEXT("ui"));
		return;
	}
	if (S == EWbUiSound::Saved && Amount == 0) { Vol *= 0.5f; }
	if (S == EWbUiSound::AgeClosed) { DuckMusic(8.0f, 0.9f); }
	if (S == EWbUiSound::NodeOpen || S == EWbUiSound::DeedDone || S == EWbUiSound::First) { DuckMusic(2.0f, 0.4f); }
	FVector At;
	const bool bAt = FMath::Abs(X01 - 0.5f) > 0.05f && ScreenAt(X01, At);
	Play(D.Name, Vol, Pitch, bAt ? &At : nullptr, TEXT("ui"));
}

void UWbAudio::Works(EWbWorldSound S, const FVector& At, uint32 Place, FName Good)
{
	UWbAudio* A = GAudio;
	if (!A || !A->bOn || !A->bHaveDevice || !A->Game.IsValid() || int32(S) >= int32(EWbWorldSound::Count)) { return; }
	// a caller of its own (life-works' animations): the listener below stands aside for this kind for a minute
	if (!GListening) { GExternalAt[int32(S)] = A->Now; }
	else if (A->Now - GExternalAt[int32(S)] < 60.0) { return; }
	A->PlayWorks(S, At, Place, Good);
}

void UWbAudio::PlayWorks(EWbWorldSound S, const FVector& At, uint32 Place, FName Good)
{
	const FWbTune& T = FWbTune::Get();
	const FWorksDef& D = WorksDefs[int32(S)];
	// heard only zoomed in and near the view's middle (as the signals); far out the world works in silence
	const float G = ViewGain(At);
	if (G < T.F(TEXT("audio.works_min_gain"), 0.06f)) { return; }
	// silence between events: a pause per place (uneven, so two works never fall into step), one per kind, and at most
	// one works sound in audio.works_gap seconds over all
	double& PlaceNext = LastPlayed.FindOrAdd(FString::Printf(TEXT("%s#%u"), D.Name, Place), -1000.0);
	if (Now < PlaceNext) { return; }
	if (!Due(FString::Printf(TEXT("%s#kind"), D.Name), D.KindGap * T.F(TEXT("audio.works_gap_mul"), 1.0f))) { return; }
	if (!Due(TEXT("works#any"), T.F(TEXT("audio.works_gap"), 0.6f))) { return; }
	PlaceNext = Now + D.PlaceGap * T.F(TEXT("audio.works_gap_mul"), 1.0f) * Rng.FRandRange(1.0f, 1.7f);
	FString Name = D.Name;
	float Pitch = Rng.FRandRange(0.94f, 1.05f);
	if ((S == EWbWorldSound::Load || S == EWbWorldSound::Unload) && !Good.IsNone())
	{
		const FString Own = FString::Printf(TEXT("%s_%s"), D.Name, *Good.ToString().ToLower());
		if (Wave(Own + TEXT("_01"), true) || Wave(Own, true)) { Name = Own; }
		else { Pitch *= GoodPitch(Good); }
	}
	Play(Name, T.F(D.Key, D.Vol) * G * Rng.FRandRange(0.8f, 1.0f), Pitch, &At, TEXT("works"));
}

void UWbAudio::OnTrainCrawl(uint32 TrainId, bool bCrawl)
{
	UWbAudio* A = GAudio;
	if (!A) { return; }
	if (bCrawl) { A->Crawling.Add(TrainId); } else { A->Crawling.Remove(TrainId); }
}

void UWbAudio::DuckMusic(float Seconds, float Depth)
{
	UWbAudio* A = GAudio;
	if (!A) { return; }
	const bool bDucking = A->Now < A->DuckUntil;
	A->DuckDepth = FMath::Max(bDucking ? A->DuckDepth : 0.0f, FMath::Clamp(Depth, 0.0f, 1.0f));
	A->DuckUntil = FMath::Max(A->DuckUntil, A->Now + double(Seconds));
}

USoundWave* UWbAudio::PickTune(int32 Age)
{
	// s3b (the notes of step 3b-early-game A3): each age plays its own upbeat tunes most (music/age<N>_01, _02...), the calm
	// game_01 and game_02 now and then as the quieter ones, an earlier age's tunes now and then after it; never the same
	// tune twice running. The first tune after entering a game (a new game, a load, the turn's piece) is one of the
	// age's own, so the first thing heard is the catchy one. An age without tunes of its own plays the latest age that has.
	const FWbTune& T = FWbTune::Get();
	auto Tunes = [&](int32 A) { TArray<FString> L; for (int32 k = 1; k <= 9; ++k) { const FString N = FString::Printf(TEXT("music/age%d_%02d"), A + 1, k); if (!Wave(N, true)) { break; } L.Add(N); } return L; };
	int32 Own = FMath::Clamp(Age, 0, 9);
	while (Own > 0 && Tunes(Own).Num() == 0) { --Own; }
	TArray<TPair<FString, float>> C;
	for (const FString& N : Tunes(Own)) { C.Add({ N, T.F(TEXT("audio.music_own_w"), 3.0f) }); }
	if (!bMusicFirstDone || C.Num() == 0)
	{
		if (C.Num() == 0) { for (const TCHAR* N : { TEXT("music/game_01"), TEXT("music/game_02") }) { if (Wave(N, true)) { C.Add({ N, 1.0f }); } } }
	}
	else
	{
		for (const TCHAR* N : { TEXT("music/game_01"), TEXT("music/game_02") }) { if (Wave(N, true)) { C.Add({ N, T.F(TEXT("audio.music_calm_w"), 1.0f) }); } }
		for (int32 A = 0; A < Own; ++A) { for (const FString& N : Tunes(A)) { C.Add({ N, T.F(TEXT("audio.music_earlier_w"), 0.75f) }); } }
	}
	if (C.Num() > 1) { C.RemoveAll([&](const TPair<FString, float>& P) { return P.Key == LastTune; }); }
	float Sum = 0.0f;
	for (const auto& P : C) { Sum += P.Value; }
	if (C.Num() == 0 || Sum <= 0.0f) { return Pick(TEXT("music/game")); }
	float R = Rng.FRandRange(0.0f, Sum);
	FString Chosen = C.Last().Key;
	for (const auto& P : C) { if (R < P.Value) { Chosen = P.Key; break; } R -= P.Value; }
	LastTune = Chosen;
	bMusicFirstDone = true;
	return Wave(Chosen, true);
}

void UWbAudio::TickMusic(float Dt)
{
	const FWbTune& T = FWbTune::Get();
	UWbGame* G = Game.Get();
	// what should play: nothing behind the loading screen, the title tune on the title, the age's playlist in a game
	// (s3b: "game@<age>", so the turn changes the list)
	FString Want;
	if (T.F(TEXT("audio.music"), 1.0f) > 0.5f && G && G->Settings().MusicPct > 0 && !(G->GetWarmup() && G->GetWarmup()->IsBusy()))
	{
		Want = G->InGame() ? FString::Printf(TEXT("game@%d"), G->Chain().Age()) : FString(TEXT("music/title"));
		// step 3: the turn's own short piece over the game tune while it plays (only when the piece exists: else the
		// game tune goes on as it was)
		// s3b (s4a-game's ask): the piece of the age turned into, music/age_turn<N> (age_turn3 for the third), when made;
		// else the second age's music/age_turn
		if (bTurnMusic && G->InGame())
		{
			const FString Own = FString::Printf(TEXT("music/age_turn%d"), G->Chain().Turn().Age + 1);
			if (G->Chain().Turn().Age >= 2 && Wave(Own, true)) { Want = Own; }
			else if (Wave(TEXT("music/age_turn"), true)) { Want = TEXT("music/age_turn"); }
		}
	}
	if (!Want.StartsWith(TEXT("game@"))) { bMusicFirstDone = false; }     // s3b: back in a game, an own tune first
	const bool bList = Want.StartsWith(TEXT("game@"));
	const int32 Age = bList ? FCString::Atoi(*Want.RightChop(5)) : 0;
	if (Now >= DuckUntil) { DuckDepth = 0.0f; }
	const float Set = G ? FMath::Square(G->Settings().MusicPct / 100.0f) : 0.0f;     // 60 % (the default): 0.36
	const float Level = Want == TEXT("music/title") ? T.F(TEXT("audio.music_title_level"), T.F(TEXT("audio.music_level"), 0.5f)) : T.F(TEXT("audio.music_level"), 0.5f);
	float Target = Want.IsEmpty() ? 0.0f : Level * Set * (1.0f - (bTurnMusic ? 0.0f : DuckDepth));     // step 3: no duck under the turn's piece
	if (Want != MusicNow) { Target = 0.0f; }
	// fades: out quickly when the tune changes or under a duck, in slowly
	const bool bTurnPiece = Want.StartsWith(TEXT("music/age_turn")) || MusicNow.StartsWith(TEXT("music/age_turn"));
	MusicVol = Smooth(MusicVol, Target, Dt, Target < MusicVol ? (Want != MusicNow ? (bTurnPiece ? 0.15f : 0.6f) : 0.35f) : (bTurnPiece ? 0.1f : T.F(TEXT("audio.music_fade_in_s"), 2.0f)));
	auto Rest = [&]() { return MusicNow.EndsWith(TEXT("title")) ? T.F(TEXT("audio.music_title_rest_s"), 25.0f) : T.F(TEXT("audio.music_rest_s"), 40.0f); };
	auto Next = [&]() { return bList ? PickTune(Age) : Pick(Want); };
	// s3b: a new game or a load leaves the title quickly (its fade was 0.6 s and waited for silence; now the switch
	// happens from a quieter level, so the age's first tune begins about a second after the map is up)
	if (Want != MusicNow && MusicVol < (bTurnPiece ? 0.005f : 0.02f))
	{
		if (MusicComp) { MusicComp->Stop(); }
		MusicNow = Want;
		MusicGapUntil = 0.0;
		MusicVol = 0.0f;
		bMusicAwaitEnd = false;
		if (!Want.IsEmpty())
		{
			if (USoundWave* W = Next())
			{
				// each tune plays through to its end, then the world alone for a moment (the title audio.music_title_rest_s,
				// the game's tunes audio.music_rest_s; s3b: seconds, no longer 40), then the next
				W->bLooping = Rest() <= 0.0f;
				if (!MusicComp) { MusicComp = UGameplayStatics::CreateSound2D(GetWorld(), W, 0.001f, 1.0f, 0.0f, nullptr, true, false); }
				if (MusicComp) { MusicComp->bIsUISound = true; MusicComp->SetSound(W); MusicComp->Play(); Log(W->GetName(), Level * Set, TEXT("music")); }
				MusicGapUntil = W->bLooping ? 0.0 : Now + W->Duration + Rest();
				MusicStartedAt = Now;
				bMusicAwaitEnd = !W->bLooping;
				bMusicSeenPlaying = false;
			}
		}
	}
	else if (MusicComp && bMusicAwaitEnd && MusicComp->IsPlaying())
	{
		bMusicSeenPlaying = true;
	}
	else if (MusicComp && bMusicAwaitEnd && bMusicSeenPlaying && Now - MusicStartedAt > 1.0 && !MusicComp->IsPlaying())
	{
		// (only after it was seen playing: a stalled audio device reports a tune just started as not playing, and the
		// piece of the turn was started twice in a recording on the build PC)
		// s3b: the rest counts from the tune's real end: the game's clock may run ahead of the music when the audio
		// stalls (a hitch, a loading screen), and the next tune then cut the last ten seconds of the one playing
		bMusicAwaitEnd = false;
		MusicGapUntil = Now + Rest();
	}
	else if (MusicComp && !Want.IsEmpty() && MusicGapUntil > 0.0 && Now >= MusicGapUntil && (!bMusicAwaitEnd || Now >= MusicGapUntil + 60.0))
	{
		// the rest is over: the next tune of the list (the title again)
		if (USoundWave* W = Next())
		{
			W->bLooping = false;
			MusicComp->SetSound(W);
			MusicComp->Play();
			Log(W->GetName(), Target, TEXT("music"));
			MusicGapUntil = Now + W->Duration + Rest();
			MusicStartedAt = Now;
			bMusicAwaitEnd = true;
			bMusicSeenPlaying = false;
		}
	}
	if (MusicComp) { MusicComp->SetVolumeMultiplier(FMath::Max(0.001f, MusicVol)); }
	// measuring (s3b): the music's own level once a second in the recording's events, so a measure can tell the music
	// from the world in the mix (tools/audio/measure_newgame.py): what plays, how far into it, at what volume
	if (Tap.IsValid() && Now >= MusicLogAt)
	{
		MusicLogAt = Now + 0.5;
		const bool bPlaying = MusicComp && MusicComp->IsPlaying() && MusicComp->Sound;
		// the recording's own clock too (seconds of samples so far): an offscreen run starves the mixer now and then, so
		// the samples run behind the wall clock that times the events
		double RecS = 0.0;
		{ FScopeLock L(&Tap->Lock); const int32 Ch = FMath::Max(1, Tap->Channels), Rt = FMath::Max(1, Tap->Rate); RecS = (double(TapBytes) / 4.0 + Tap->Data.Num()) / double(Ch * Rt); }
		Events.Add(FString::Printf(TEXT("%.3f,musicvol %s %.3f %.3f,%.4f,musicvol"), FPlatformTime::Seconds() - TapStart,
			bPlaying ? *MusicComp->Sound->GetName() : TEXT("-"), bPlaying ? float(Now - MusicStartedAt) : 0.0f, RecS, bPlaying ? MusicVol : 0.0f));
	}
}

// ------------------------------------------------------------------------------------------------ step 3: named cues


void UWbAudio::Cue(const FString& Name, const FVector& At, float Vol, uint32 Place)
{
	++GCueCountsRef().FindOrAdd(Name);
	UWbAudio* A = GAudio;
	if (!A || !A->bOn || !A->bHaveDevice || !A->Wave(Name, true)) { return; }
	if (!A->Due(FString::Printf(TEXT("%s#%u"), *Name, Place), 0.25)) { return; }
	const float Heard = A->ViewGain(At);
	if (Heard <= 0.01f) { return; }
	A->Play(Name, Vol * Heard, A->Rng.FRandRange(0.96f, 1.04f), &At, TEXT("works"));
}

void UWbAudio::CueUi(const FString& Name, float Vol)
{
	++GCueCountsRef().FindOrAdd(Name);
	UWbAudio* A = GAudio;
	if (!A || !A->bOn || !A->bHaveDevice || !A->Wave(Name, true)) { return; }
	if (!A->Due(Name, 0.08)) { return; }
	A->Play(Name, Vol, A->Rng.FRandRange(0.97f, 1.03f), nullptr, TEXT("ui"));
}

void UWbAudio::TurnMusic(bool bOn)
{
	if (bOn) { ++GCueCountsRef().FindOrAdd(TEXT("music/age_turn")); }
	UWbAudio* A = GAudio;
	if (!A) { return; }
	// s3b: also counted by the age turned into (`expect cue music/age_turn3 >= 1` for the third)
	if (bOn && A->Game.IsValid() && A->Game->Chain().Turn().Age >= 2) { ++GCueCountsRef().FindOrAdd(FString::Printf(TEXT("music/age_turn%d"), A->Game->Chain().Turn().Age + 1)); }
	A->bTurnMusic = bOn;
	A->TurnMusicSince = FPlatformTime::Seconds();
}

int32 UWbAudio::CueCount(const FString& Name)
{
	const int32* N = GCueCountsRef().Find(Name);
	return N ? *N : 0;
}

// ------------------------------------------------------------------------------------------------ the tour (measuring)

void UWbAudio::TickTour(float Dt)
{
	static const bool bTour = FParse::Param(FCommandLine::Get(), TEXT("wbaudiotour"));
	UWbGame* G = Game.Get();
	if (!bTour || !G || !G->InGame() || (G->GetWarmup() && G->GetWarmup()->IsBusy())) { return; }
	if (FParse::Param(FCommandLine::Get(), TEXT("wbaudiorecmark")) && TapMark < 10.0f) { return; }     // a chain first: the tour from mark 10
	if (TourStep < 0) { TourStep = 0; TourT = -5.0; }     // five seconds in the game first
	TourT += Dt;
	if (TourT < 0.0) { return; }
	auto Mark = [&](const TCHAR* What) { if (Tap.IsValid()) { Events.Add(FString::Printf(TEXT("%.3f,mark %s,0,mark"), FPlatformTime::Seconds() - TapStart, What)); } };
	const FVector F = Wb::ToMap(G->GetRig()->GetView().Focus);
	auto AtTile = [&](float Dx, float Dy) { return Wb::ToUE(F.X + Dx, F.Y + Dy, F.Z); };
	const EWbUiSound UiOrder[] = { EWbUiSound::TrayOpen, EWbUiSound::TrayClose, EWbUiSound::Button, EWbUiSound::Locked, EWbUiSound::ChipIn,
		EWbUiSound::ChipIn, EWbUiSound::ChipIn, EWbUiSound::ChipOut, EWbUiSound::BarFull, EWbUiSound::DeedDone, EWbUiSound::NodeOpen,
		EWbUiSound::AgeClosed, EWbUiSound::LowCoal, EWbUiSound::Saved, EWbUiSound::TownGrown, EWbUiSound::First };
	const TCHAR* UiGood[] = { nullptr, nullptr, nullptr, nullptr, TEXT("timber"), TEXT("coal"), TEXT("iron"), TEXT("timber"), nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr };
	const int32 NumUi = UE_ARRAY_COUNT(UiOrder);
	const int32 NumW = int32(EWbWorldSound::Count) + 2;     // + load_coal, load_iron
	const double UiAt = 26.0, WAt = UiAt + NumUi * 3.0 + 2.0, CrawlAt = WAt + NumW * 4.0 + 2.0, BusyAt = CrawlAt + 40.0, EndAt = BusyAt + 120.0;
	// the steps, each once, in time order
	if (TourStep == 0) { Mark(TEXT("nomusic")); DuckMusic(12.0f, 1.0f); ++TourStep; }
	if (TourStep == 1 && TourT >= 12.0) { Mark(TEXT("music")); ++TourStep; }
	if (TourStep >= 2 && TourStep < 2 + NumUi && TourT >= UiAt + (TourStep - 2) * 3.0)
	{
		const int32 i = TourStep - 2;
		Mark(*FString::Printf(TEXT("ui %d"), i));
		LastPlayed.Empty();     // the tour plays each once, whatever was before
		PlayUi(UiOrder[i], UiGood[i] ? FName(UiGood[i]) : FName(), 20, 0.5f);
		++TourStep;
	}
	if (TourStep >= 2 + NumUi && TourStep < 2 + NumUi + NumW && TourT >= WAt + (TourStep - 2 - NumUi) * 4.0)
	{
		const int32 i = TourStep - 2 - NumUi;
		Mark(*FString::Printf(TEXT("works %d"), i));
		LastPlayed.Empty();
		if (i < int32(EWbWorldSound::Count)) { PlayWorks(EWbWorldSound(i), AtTile(0, 0), 1, FName()); }
		else { PlayWorks(EWbWorldSound::Load, AtTile(0, 0), 1, FName(i == int32(EWbWorldSound::Count) ? TEXT("coal") : TEXT("iron"))); }
		++TourStep;
	}
	if (TourStep == 2 + NumUi + NumW && TourT >= CrawlAt)
	{
		// the nearest moving train crawls for 20 s, then runs normally for 20 s
		uint32 Best = 0; float BestG = 0.0f;
		for (const TPair<uint32, FEar>& E : Ears) { if (E.Value.bEngine && E.Value.LastSpeed > 0.1f && E.Value.Gain > BestG) { BestG = E.Value.Gain; Best = E.Key; } }
		Mark(*FString::Printf(TEXT("crawl %u"), Best));
		if (Best) { Crawling.Add(Best); }
		++TourStep;
	}
	if (TourStep == 3 + NumUi + NumW && TourT >= CrawlAt + 20.0) { Mark(TEXT("nocrawl")); Crawling.Empty(); ++TourStep; }
	if (TourStep == 4 + NumUi + NumW && TourT >= BusyAt) { Mark(TEXT("busy")); LastPlayed.Empty(); ++TourStep; }
	if (TourStep == 5 + NumUi + NumW)
	{
		if (TourT >= EndAt) { Mark(TEXT("end")); ++TourStep; return; }
		// simulated callers: every animation's moment at a busy cadence (seconds), at places around the view's middle
		struct FCall { int32 Kind; float Every; float Dx, Dy; uint32 Place; };
		const FCall Calls[] = {
			{ int32(EWbWorldSound::MillSaw), 0.7f, 2, 1, 1 }, { int32(EWbWorldSound::Axe), 1.5f, -3, 2, 2 }, { int32(EWbWorldSound::Axe), 1.3f, -4, -2, 3 },
			{ int32(EWbWorldSound::CampSaw), 3.0f, -3, 2, 2 }, { int32(EWbWorldSound::TreeFall), 20.0f, -4, -2, 3 }, { int32(EWbWorldSound::PitWheel), 8.0f, 5, -3, 4 },
			{ int32(EWbWorldSound::MineCart), 6.0f, 6, 3, 5 }, { int32(EWbWorldSound::Blast), 3.0f, 3, 4, 6 }, { int32(EWbWorldSound::Hammer), 2.0f, 3, 4, 6 },
			{ int32(EWbWorldSound::Crane), 5.0f, 1, -2, 7 }, { int32(EWbWorldSound::Load), 0.5f, 0, -1, 8 }, { int32(EWbWorldSound::Unload), 0.5f, 2, 1, 1 },
			{ int32(EWbWorldSound::Site), 1.0f, -1, 4, 9 }, { int32(EWbWorldSound::HouseDone), 15.0f, -1, 4, 9 },
			{ 100 + int32(EWbUiSound::ChipIn), 0.3f, 0, 0, 0 }, { 100 + int32(EWbUiSound::ChipOut), 2.0f, 0, 0, 0 }, { 100 + int32(EWbUiSound::TrayOpen), 6.0f, 0, 0, 0 },
			{ 100 + int32(EWbUiSound::TrayClose), 6.0f, 0, 0, 0 }, { 100 + int32(EWbUiSound::Button), 2.0f, 0, 0, 0 } };
		for (int32 c = 0; c < int32(UE_ARRAY_COUNT(Calls)); ++c)
		{
			const FCall& K = Calls[c];
			double& Next = TourNext.FindOrAdd(FString::Printf(TEXT("%d"), c), TourT + Rng.FRand() * K.Every);
			if (TourT < Next) { continue; }
			Next = TourT + K.Every * Rng.FRandRange(0.8f, 1.2f);
			if (K.Kind >= 100) { PlayUi(EWbUiSound(K.Kind - 100), FName(TEXT("timber")), 10, 0.5f); }
			else { PlayWorks(EWbWorldSound(K.Kind), AtTile(K.Dx, K.Dy), K.Place, FName(TEXT("timber"))); }
		}
	}
}

void UWbAudio::TickListen()
{
	if (!Game.IsValid() || !Game->InGame() || FWbTune::Get().F(TEXT("audio.listen"), 1.0f) <= 0.5f) { return; }
	WbListen(0, Game->Chain(), Now);
}
