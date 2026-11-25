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
#include "GenericPlatform/GenericPlatformFile.h"
#include "Subsystems/WorldSubsystem.h"
#include "WbAudio.generated.h"

class UAudioComponent;
class USoundAttenuation;
class USoundWave;
class UWbGame;
class FWbAudioTap;

namespace wbg { struct Cmd; struct Result; }

/** Step 2b (the notes of step 2b-sound): the interface's sounds, for UWbAudio::Ui. Each is barely there, varied, rate-limited
 *  by the audio itself: call on every event, never worry about too many. */
enum class EWbUiSound : uint8
{
	TrayOpen,      // a tray or menu folds out of the bar
	TrayClose,     // ... and folds back in
	Button,        // a picture button pressed (only for presses that do not go through UWbGame::Action: Action ticks already)
	Locked,        // a locked thing pressed (the padlock's shake)
	ChipIn,        // goods arrived in the stock: a chip ticks up (Good: which; Amount: how many, for the weight)
	ChipOut,       // goods spent from the stock: a chip ticks down
	BarFull,       // a deed's bar completes (its glint)
	DeedDone,      // a deed done (the flourish)
	NodeOpen,      // a research node opens (its picture travels to the bar)
	AgeClosed,     // the age's last node: the age closes (the music dips under it)
	LowCoal,       // the coal chip's low warning starts (call once when it begins; the audio keeps it from nagging)
	Saved,         // a save made (the autosave too: it is quieter, Amount = 0; by the player, Amount = 1)
	TownGrown,     // a town grew a size (the celebration's sound; a single house done is EWbWorldSound::HouseDone)
	First,         // the first of anything (first delivery, first works): a little brighter than DeedDone
	Count
};

/** Step 2b: the world's working sounds, for UWbAudio::Works. Placed, heard only zoomed in and near the view's middle,
 *  each with its own pause per place, so a works never loops in the ear (the lesson of the birds). */
enum class EWbWorldSound : uint8
{
	MillSaw,       // a sawmill's saw meets a log (call at each cut while it works)
	Axe,           // an axe strikes at a woodcutters' camp
	CampSaw,       // a hand saw at a camp (a log cut to length)
	TreeFall,      // a tree comes down at a camp (rare)
	PitWheel,      // a coal pit's winding wheel starts a wind (call when it starts turning)
	MineCart,      // an ore mine: a cart tipped / rock rumbles out
	Blast,         // the ironworks' furnace breathes / a cast pours
	Hammer,        // the ironworks' hammer strikes
	Crane,         // a crane swings or lifts (call when it starts a move)
	Load,          // goods land in a wagon while a train loads (Good: which good; at the wagon)
	Unload,        // goods come off a wagon onto a pile or into a works
	Site,          // a building site at work (a hammer, a saw, stones set)
	HouseDone,     // a house in a town is finished (a town growing)
	Count
};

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

	// ---- step 2b (the notes of step 2b-sound): the interface, the works, fuel, music. Safe to call from anywhere, any
	//      number of times: each rate-limits itself, plays nothing when the sound is off or missing. ----
	/** The interface: ui-alive (trays, buttons, locks, chips, bars, celebration), ui-age (saves), game-age (low coal).
	 *  Good: the good by name (logs, timber, coal, ore, iron, passengers; None: none) for the chips' and loads' timbre. Amount:
	 *  how much (a bigger delivery ticks a little fuller; Saved: 0 autosave, 1 by the player). At: optional, in device
	 *  ScreenX01: where on the screen it happens, 0 left .. 1 right (panned a little; 0.5 the middle). */
	static void Ui(EWbUiSound S, FName Good = NAME_None, int32 Amount = 1, float ScreenX01 = 0.5f);
	/** The world at work: life-works (camps, works, cranes, sites), game-age (loading, houses done). At: Unreal units.
	 *  Place: anything that tells one place from another (the works' or station's id, a tile's index) so each place
	 *  keeps its own pause; Good: as in Ui (for Load and Unload). */
	static void Works(EWbWorldSound S, const FVector& At, uint32 Place = 0, FName Good = NAME_None);
	/** game-age: a train crawls for want of coal (true) or has coal again (false). Call when it changes (calling every
	 *  frame is fine too); its chuff becomes a weak, wheezing one while it crawls. Trains gone are forgotten. */
	static void OnTrainCrawl(uint32 TrainId, bool bCrawl);
	/** Music (audio.music): it chooses itself what to play (the title tune on the title after the loading screen, the
	 *  game tune in a game) and fades under a crash and the age's close. Duck: anyone may lower it for a moment
	 *  (Seconds; Depth 0..1 how far down). */
	static void DuckMusic(float Seconds, float Depth = 0.8f);

	/** The player's volume and mute changed (or the settings were loaded). */
	void ApplyVolume();
	// ---- step 3 (game-age2): named cues for the second age's sounds (the notes of step 3, "Audio cues"). Each
	//      plays the SoundWave of its name under /Game/Sound when there is one, and nothing (silently) when not yet:
	//      the sounds are made by another helper. Every call is counted (CueCount), sound or not, so scripts can check.
	/** A one-shot cue: "age2/bells_town", "age2/pit_thump", "age2/whistle_express", "age2/steam_burst", "ui/well_new",
	 *  "ui/button_wake". At: Unreal units (null: the interface, not placed). Place: as in Works (its own pause). */
	static void Cue(const FString& Name, const FVector& At, float Vol = 1.0f, uint32 Place = 0);
	static void CueUi(const FString& Name, float Vol = 1.0f);
	/** The turn's music ("music/age_turn", ten seconds): on at the turn (the game tune fades out quickly under it),
	 *  off when it ends or is skipped (it fades in half a second). */
	static void TurnMusic(bool bOn);
	/** How many times a cue was asked for since the start (scripts: `expect cue NAME MIN`). */
	static int32 CueCount(const FString& Name);

private:
	struct FEar
	{
		float LastTrav = -1.0f, Phase = 0.0f, JointAcc = 0.0f, LastSpeed = 0.0f, Gain = 0.0f;
		bool bStanding = false, bBraked = false, bKnown = false, bInDepot = false, bEngine = false;
		bool bDiesel = false, bCrawl = false;     // s3b: the third age's diesels (their engine note, their horn)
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
	void TickMusic(float Dt);
	/** A point the listener hears left or right of the view's middle (0 left .. 1 right), for the interface's pan. */
	bool ScreenAt(float X01, FVector& Out) const;
	/** The interface's and the works' names and levels (2b). */
	void PlayUi(EWbUiSound S, FName Good, int32 Amount, float X01);
	void PlayWorks(EWbWorldSound S, const FVector& At, uint32 Place, FName Good);

	UPROPERTY(Transient) TMap<FString, TObjectPtr<USoundWave>> Waves;
	TSet<FString> KnownSounds;     // fix-2a: the sounds in the package (asset registry), all loaded at start
	bool bKnowSounds = false;
	UPROPERTY(Transient) TObjectPtr<USoundAttenuation> Spatial;
	UPROPERTY(Transient) TArray<TObjectPtr<UAudioComponent>> BedComps;
	UPROPERTY(Transient) TArray<TObjectPtr<UAudioComponent>> Hiss;
	TArray<float> BedVol;
	TArray<float> HissVol;
	TArray<uint32> HissTrain;
	UPROPERTY(Transient) TArray<TObjectPtr<UAudioComponent>> Run;     // s3b: a diesel's engine note per voice
	TArray<float> RunVol;
	TArray<bool> RunCrawl;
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
	// 2b: trains crawling for want of coal; the music (one component, cross-faded by volume); the duck
	TSet<uint32> Crawling;
	TMap<FName, int64> StockSeen;     // 2b: the stock per good at the last chip (round numbers)
	UPROPERTY(Transient) TObjectPtr<UAudioComponent> MusicComp;
	FString MusicNow;
	float MusicVol = 0.0f;
	double MusicGapUntil = 0.0;
	double DuckUntil = 0.0;
	float DuckDepth = 0.0f;
	bool bTurnMusic = false;          // step 3: the turn's music is wanted
	// s3b: the playlists per age (PickTune); the tune last played (never twice running); the first tune after entering a
	// game is the age's own; when the tune started (measuring) and the next music line of the recording
	USoundWave* PickTune(int32 Age);
	FString LastTune;
	bool bMusicFirstDone = false;
	bool bMusicAwaitEnd = false;      // s3b: the rest begins when the tune has really ended
	bool bMusicSeenPlaying = false;   // ... and was seen playing first
	double MusicStartedAt = 0.0;
	double MusicLogAt = 0.0;
	double TurnMusicSince = 0.0;
	// -wbaudiotour (measuring, the notes of step 2b-sound): every new sound in turn at the view's middle, then two minutes of
	// simulated callers at busy cadences, each step marked in the recording's events
	void TickTour(float Dt);
	void TickListen();
	double TourT = -1.0;
	int32 TourStep = -1;
	TMap<FString, double> TourNext;

	// the recording (-wbaudiorec=)
	TSharedPtr<FWbAudioTap, ESPMode::ThreadSafe> Tap;
	FString TapFile;
	double TapStart = 0.0, TapUntil = 0.0;
	TArray<FString> Events;
	TUniquePtr<IFileHandle> TapHandle;     // 2b: written as it goes
	int64 TapBytes = 0;
	int32 TapCh = 0, TapRate = 0;
	double TapFlushAt = 0.0;
	float TapMark = 0.0f;
	bool bTapStarted = true;
	void FlushTap();
};
