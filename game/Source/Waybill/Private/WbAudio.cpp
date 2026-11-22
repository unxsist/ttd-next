#include "WbAudio.h"
#include "WbCamera.h"
#include "WbCommon.h"
#include "WbCore.h"
#include "WbGame.h"
#include "WbTune.h"
#include "Ui/WbHud.h"

#include "AudioDevice.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "Components/AudioComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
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
	UWbAudio* GAudio = nullptr;

	// The beds, in this order (BedComps, BedVol).
	enum EBed { Meadow, Woods, Lake, BrookBed, Air, NumBeds };
	const TCHAR* const BedNames[NumBeds] = { TEXT("amb/meadow_loop"), TEXT("amb/woods_loop"), TEXT("amb/lake_loop"), TEXT("amb/brook_loop"), TEXT("amb/high_wind_loop") };

	float Smooth(float V, float Target, float Dt, float Tau) { return V + (Target - V) * (1.0f - FMath::Exp(-Dt / FMath::Max(Tau, 0.01f))); }

	void WriteWav(const FString& File, const TArray<float>& Data, int32 Channels, int32 Rate)
	{
		TArray<uint8> B;
		auto U32 = [&](uint32 V) { B.Append(reinterpret_cast<uint8*>(&V), 4); };
		auto U16 = [&](uint16 V) { B.Append(reinterpret_cast<uint8*>(&V), 2); };
		const uint32 Bytes = uint32(Data.Num()) * 4u;
		B.Append(reinterpret_cast<const uint8*>("RIFF"), 4); U32(36u + Bytes); B.Append(reinterpret_cast<const uint8*>("WAVE"), 4);
		B.Append(reinterpret_cast<const uint8*>("fmt "), 4); U32(16); U16(3); U16(uint16(Channels)); U32(uint32(Rate)); U32(uint32(Rate * Channels * 4)); U16(uint16(Channels * 4)); U16(32);
		B.Append(reinterpret_cast<const uint8*>("data"), 4); U32(Bytes);
		B.Append(reinterpret_cast<const uint8*>(Data.GetData()), Bytes);
		FFileHelper::SaveArrayToFile(B, *File);
	}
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
		Events.Add(TEXT("t,what,vol,group"));
		UE_LOG(LogWb, Display, TEXT("LogWb: audio recording to %s (quiet %.1f dB)"), *TapFile, QuietDb);
	}
	ApplyVolume();
}

void UWbAudio::StopTap()
{
	if (!Tap.IsValid()) { return; }
	if (UWorld* W = GetWorld()) { if (FAudioDevice* Dev = W->GetAudioDeviceRaw()) { Dev->UnregisterSubmixBufferListener(Tap.ToSharedRef(), Dev->GetMainSubmixObject()); } }
	TArray<float> Data;
	int32 Ch = 2, Rate = 48000;
	{
		FScopeLock L(&Tap->Lock);
		Tap->bOn = false;
		Data = MoveTemp(Tap->Data);
		Ch = FMath::Max(1, Tap->Channels); Rate = FMath::Max(8000, Tap->Rate);
	}
	WriteWav(TapFile, Data, Ch, Rate);
	FFileHelper::SaveStringArrayToFile(Events, *FPaths::ChangeExtension(TapFile, TEXT("csv")));
	UE_LOG(LogWb, Display, TEXT("LogWb: audio recorded %.1f s (%d channels, %d Hz) to %s"), Data.Num() / double(Ch * Rate), Ch, Rate, *TapFile);
	Tap.Reset();
}

void UWbAudio::Deinitialize()
{
	StopTap();
	if (GAudio == this) { GAudio = nullptr; }
	for (UAudioComponent* C : BedComps) { if (C) { C->Stop(); } }
	for (UAudioComponent* C : Hiss) { if (C) { C->Stop(); } }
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
	if (S == TEXT("audio_mute") || S.StartsWith(TEXT("set_vol_")))
	{
		FWbSettings& Set = G->Settings();
		if (S == TEXT("audio_mute")) { Set.bMuted = !Set.bMuted; G->Hud().Toast(Set.bMuted ? TEXT("Sound off") : TEXT("Sound on"), 1.4f); }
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
		A->Play(TEXT("uigen/click_02"), FWbTune::Get().F(TEXT("audio.click"), 0.6f), A->Rng.FRandRange(0.97f, 1.03f), nullptr, TEXT("ui"));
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
	A->Play(TEXT("train/start_toot"), FWbTune::Get().F(TEXT("audio.start_toot"), 0.45f) * G, A->Rng.FRandRange(0.96f, 1.04f), &At, TEXT("trains"));
}

void UWbAudio::OnCrash(const FVector& At)
{
	UWbAudio* A = GAudio;
	if (!A || !A->bOn || !A->bHaveDevice || !A->Game.IsValid()) { return; }
	if (!A->Due(TEXT("train/crash"), 1.5)) { return; }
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
	TickBeds(Dt);
	TickBirds(Dt);
	TickTrains(Dt);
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
					Play(TEXT("train/steam_whistle"), 0.5f * E.Gain, Rng.FRandRange(0.97f, 1.03f), &E.Pos, TEXT("trains"));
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
		if (!bAudible || !bRunning || !bEngine || Speed < 0.03f) { continue; }
		// the exhaust: beats at a rate that follows the speed; hard pulling away, softer at speed
		const float Rate = FMath::Min(T.F(TEXT("audio.chuff_max"), 7.0f), T.F(TEXT("audio.chuff_min"), 1.6f) + T.F(TEXT("audio.chuff_per_tps"), 2.4f) * Speed);
		E.Phase += Rate * Dt;
		if (E.Phase >= 1.0f)
		{
			E.Phase = FMath::Fmod(E.Phase, 1.0f);
			const float Accent = (E.Beat++ % 4 == 0) ? 1.0f : 0.8f;
			Play(TEXT("train/chuff"), T.F(TEXT("audio.chuff"), 0.7f) * E.Gain * Accent * FMath::Lerp(1.0f, 0.55f, SpeedN), Rng.FRandRange(0.94f, 1.04f) * FMath::Lerp(0.95f, 1.08f, SpeedN), &E.Pos, TEXT("trains"));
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
			if (!E.bInDepot && E.bEngine) { Target = E.Gain * (E.LastSpeed < 0.05f ? 1.0f : T.F(TEXT("audio.hiss_running"), 0.15f)); }
		}
		HissVol[v] = Smooth(HissVol[v], Target, Dt, 0.4f);
		Hc->SetVolumeMultiplier(FMath::Max(0.001f, HissVol[v] * Gain));
		if (!Hc->IsPlaying()) { Hc->Play(); }
	}
}
