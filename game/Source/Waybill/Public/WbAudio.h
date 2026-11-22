// The sound of the game (night of 2026-11-22): the land as the camera sees it, the steam trains, the building, the
// interface. Presentation only: it reads the core and the camera, never changes them.
//
// ambience four stereo beds (meadow, woods, lake shore, brook) and high air, mixed by what the view holds (how much
// wood and water) and by the zoom (close: the place; far: mostly air), cross-fading slowly; the game's wind gusts
// lift the breeze a little. One now and then, with long uneven pauses (audio.bird_every_s), quiet, left or right of
// the view, a field bird or a wood bird by what the view holds, only zoomed in over land; never two at once, never
// the same call twice running. trains the nearest few engines (audio.train_voices) by what the camera hears: exhaust
// beats at a rate that follows the speed, a hiss while standing, rail joints, a soft brake squeal into a platform, a
// whistle on leaving a station, the guard's whistle when started. Louder near the view's middle and zoomed in.
// signals step 1c (the notes of step 1c-sound): an arm moving, a short toot when a train starts from a signal, a
// crash, the hint card's chime; called by the signals' owners. building one short sound per piece as the build
// animation lands it (AWbBuildFx::Sound), rate-limited and varied in pitch so a ripple is a run of taps; a soft low
// tick for a refusal; money for buying and selling. interface one very soft tick per control used; nothing on hover.
//
// The sounds are SoundWaves under /Game/Sound (art/unreal/audio_assets.py imports them; tools/audio/ makes them). Missing
// ones are skipped. Tune keys audio.* (game/Content/Data/tune.txt); audio.on 0 turns it all off. The player's volume
// (0..100) and mute (M) are settings (FWbSettings).
//
// Measuring (no ears): -wbaudiorec=<file.wav> writes what the main mix renders (32-bit float) and <file>.csv the
// sounds played with their times; -wbaudioquiet=<dB> plays it that much quieter out of the speakers (the recording is
// scaled back), so a run on a shared PC stays silent.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "WbAudio.generated.h"

class UAudioComponent;
class USoundAttenuation;
class USoundWave;
class UWbGame;
class FWbAudioTap;
namespace wbg { struct Cmd; struct Result; }

UCLASS()
class WAYBILL_API UWbAudio : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override { return WorldType == EWorldType::Game || WorldType == EWorldType::PIE; }
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UWbAudio, STATGROUP_Tickables); }

	// ---- the hooks (one line each in the owners' files) ----
	/** AWbBuildFx::Sound: a piece landed or went (EWbFxSound as a number). At: Unreal units. */
	static void Build(uint8 Event, const FVector& At);
	/** UWbGame::Exec: a command ran (refusals, money, starting a train). */
	static void OnExec(const wbg::Cmd& Cmd, const wbg::Result& R);
	/** UWbGame::Undo and Redo. */
	static void OnUndo(bool bOk);
	/** UWbGame::Action: a control was used. True when it was the sound's own (mute, volume): nothing else to do. */
	static bool OnAction(UWbGame* Game, FName Id);

	// ---- step 1c (the notes of step 1c-sound): call for every event, each sets its own level and rate-limits itself ----
	/** A signal's arm (or lamp) changed aspect; bClear: to clear (off), else to danger. At: the signal, Unreal units. */
	static void OnSignalArm(const FVector& At, bool bClear);
	/** A train that stood waiting at a signal (or for a path) starts again. At: its engine, Unreal units. */
	static void OnTrainStart(uint32 TrainId, const FVector& At);
	/** Trains crashed (once per crash). At: where they met, Unreal units. */
	static void OnCrash(const FVector& At);
	/** A hint card appeared (not on an update of the same hint). */
	static void OnHint();

	/** The player's volume and mute changed (or the settings were loaded). */
	void ApplyVolume();

private:
	struct FEar
	{
		float LastTrav = -1.0f, Phase = 0.0f, JointAcc = 0.0f, LastSpeed = 0.0f, Gain = 0.0f;
		bool bStanding = false, bBraked = false, bKnown = false, bInDepot = false, bEngine = false;
		double WhistleAt = -100.0, TootAt = -100.0;
		int32 Beat = 0;
		FVector Pos = FVector::ZeroVector;
	};

	/** A sound by name, cached (null when missing; bProbe: missing is expected, say nothing). */
	USoundWave* Wave(const FString& Name, bool bProbe = false);
	/** One of a group name_01, name_02 ... (never the same twice running), or the name itself. */
	USoundWave* Pick(const FString& Name);
	void Play(const FString& Name, float Vol, float Pitch, const FVector* At, const TCHAR* Group);
	float GroupGain(const TCHAR* Group) const;
	void TickBeds(float Dt);
	void TickTrains(float Dt);
	void TickBirds(float Dt);
	/** How much of a sound at At the view hears (0..1): by the zoom and the distance to the view's middle, as trains. */
	float ViewGain(const FVector& At) const;
	/** True (and remembered) when Key last played at least Gap seconds ago. */
	bool Due(const FString& Key, double Gap);
	void Survey();
	void Log(const FString& What, float Vol, const TCHAR* Group);
	void StopTap();

	UPROPERTY(Transient) TMap<FString, TObjectPtr<USoundWave>> Waves;
	TSet<FString> KnownSounds;     // fix-2a: the sounds in the package (asset registry), all loaded at start
	bool bKnowSounds = false;
	UPROPERTY(Transient) TObjectPtr<USoundAttenuation> Spatial;
	UPROPERTY(Transient) TArray<TObjectPtr<UAudioComponent>> BedComps;
	UPROPERTY(Transient) TArray<TObjectPtr<UAudioComponent>> Hiss;
	TArray<float> BedVol;
	TArray<float> HissVol;
	TArray<uint32> HissTrain;
	TMap<FString, int32> LastPick;
	TMap<FString, double> LastPlayed;
	TMap<uint32, FEar> Ears;
	TWeakObjectPtr<UWbGame> Game;
	bool bOn = false;
	bool bHaveDevice = false;
	double Now = 0.0;
	double SurveyAt = -1.0;
	float Wood = 0.0f, Water = 0.0f, Brook = 0.0f, Open = 1.0f;
	FRandomStream Rng{ 1899 };
	float Quiet = 1.0f;
	double BirdAt = -1.0, BirdBusy = 0.0;
	FString LastBird;

	// the recording (-wbaudiorec=)
	TSharedPtr<FWbAudioTap, ESPMode::ThreadSafe> Tap;
	FString TapFile;
	double TapStart = 0.0, TapUntil = 0.0;
	TArray<FString> Events;
};
