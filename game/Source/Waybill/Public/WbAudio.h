// The sound of the game: the world as the camera hears it, the trains, the interface.
//
// Presentation only, like the life: the simulation knows nothing of it. One actor (spawned by the
// game mode) reads, once a frame, the camera, the trains as the railway draws them, the map (water,
// weirs, woods, the village, the fields), the life's figures near the ear, the build tools and the
// interface's events, and describes that frame to the mixer (Audio/WbAudioDsp.h), which runs on the
// audio device's thread and does everything faster than a frame (exhaust beats on the wheels, rail
// joints under every axle, distance, Doppler, the valley's reverb, the buses, the limiter).
//
// In a capture (-wbmode=capture) there is no device: the mixer is run on the game thread for exactly
// one frame of audio per frame of game time and every recorded frame's audio is written to
// capture.wav beside capture.mp4, so the two stay in step however slowly the frames render
// (tools/audio/clip.sh puts them together).
//
// The recordings are game/Content/Sound/Source/**.ogg (committed, CC0 or public domain:
// the working notes); staging decodes them to Content/Data/sound/**.wav (Tools/Pc/stage-sound.ps1).
//
// Command line: -nogamesound (silence, no device), -wbaudiotap=<file> (what the device pulls is also written to a WAV;
// -wbaudioquiet plays it at -60 dB: a check of the live path). Tuning: audio.* keys (docs/audio.md), live with wb.Set.
#pragma once

#include "CoreMinimal.h"
#include "Async/Future.h"
#include "Components/SynthComponent.h"
#include "GameFramework/Actor.h"
#include "WbAudioEvents.h"
#include <memory>
#include "WbAudio.generated.h"

namespace wba { class Engine; struct Track; }
struct FWbMapData;
class IFileHandle;

/** The mixer's output on the audio device: the device's thread pulls it. */
UCLASS()
class WAYBILL_API UWbAudioOut : public USynthComponent
{
	GENERATED_BODY()

public:
	TSharedPtr<wba::Engine, ESPMode::ThreadSafe> Mixer;   // read on the device's thread under Lock
	FCriticalSection Lock;
	/** -wbaudiotap=<file>: what the device pulls is also kept here (under Lock) for the game thread to write. */
	bool bTap = false;
	TArray<float> Tap;
	int32 Pulls = 0;

protected:
	virtual bool Init(int32& SampleRate) override;
	virtual int32 OnGenerateAudio(float* OutAudio, int32 NumSamples) override;
};

UCLASS()
class WAYBILL_API AWbAudio : public AActor
{
	GENERATED_BODY()

public:
	AWbAudio();
	virtual ~AWbAudio() override;
	static AWbAudio* Get(const UObject* WorldContext);

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	struct FDeckRun { FVector2D A = FVector2D::ZeroVector, B = FVector2D::ZeroVector; double Z = 0.0; uint8 Kind = 0; double Length = 0.0; };
	struct FWalker { double Phase = 0.0; double LastSeen = 0.0; };
	struct FCartState { double Rolled = 0.0; double Speed = 0.0; double LastSeen = 0.0; };

	bool LoadClips();
	void BuildMap();
	void BuildDecks();
	uint8 DeckAt(const FVector& MapPos) const;
	void Listen(double Dt, FVector& OutEar, FVector& OutLook, double& OutHeight);
	void Trains(const FVector& Ear, double Dt);
	void Beds(const FVector& Ear, const FVector& Look, double Height);
	void Life(const FVector& Ear, const FVector& Look, double Height, double Dt);
	void Interface(double Dt);
	void Building();
	// audio (night 4): music by era, the other modes (road vehicles, ships, aircraft), their events
	void Music();
	void Modes(const FVector& Ear, double Dt);
	void ModeEvent(uint8 Type, uint32 A, uint32 B, const FVector& Ear);
	bool VehiclePos(uint8 Type, uint32 Id, FVector& OutPos) const;
	int32 SoundYear() const;
	void ReadTune();
	void OpenWav(const FString& Path);
	void WriteWav(const float* Stereo, int32 Frames);
	void CloseWav();
	float Rand() { return Stream.FRand(); }

	TSharedPtr<wba::Engine, ESPMode::ThreadSafe> Mixer;
	UPROPERTY() TObjectPtr<UWbAudioOut> Out;
	bool bOffline = false;            // a capture: rendered here, a frame at a time
	bool bReady = false;
	bool bMuted = false;
	int32 OfflineFps = 60;
	TArray<float> OfflineBuffer;
	double OfflineCarry = 0.0;

	// the capture's WAV
	IFileHandle* Wav = nullptr;
	int64 WavFrames = 0;
	double WavFlushClock = 0.0;

	// the land as the ear knows it: per tile, what is there (0..255)
	int32 GridW = 0, GridH = 0;
	TArray<uint8> Water, Trees, Village, Open, Hard;
	TArray<FVector> WaterPoints, Weirs, Smithies;
	TMap<FIntPoint, TArray<int32>> WaterCells;   // perf-cpu: the water points by 256 m cell (a region has millions; the nearest was searched among all, every frame)
	TArray<double> WeirPieces;
	TArray<FVector> Churches;
	double BellClock = 0.0, GameClock = 0.0, LastBedClock = 0.0;
	TArray<IFileHandle*> StemFile;
	TArray<float> StemFx, StemAmb;
	FString BedLog;
	bool bMapBuilt = false;
	TArray<FDeckRun> Decks;
	uint32 DeckRevision = 0xFFFFFFFFu;

	// the frame before
	FVector LastEar = FVector::ZeroVector;
	bool bHaveEar = false;
	TMap<uint32, double> ViaductWhistled;      // train id -> game clock of its last whistle before a viaduct
	TMap<uint32, uint8> WasStill;
	TMap<uint32, FWalker> Walkers;
	TMap<uint32, FCartState> CartStates;
	TMap<uint32, float> FlockScare;
	TMap<uint32, double> DogTrain;             // dog -> clock of its last bark at a train
	double Clock = 0.0;
	double TalkClock = 0.0, AnvilClock = 0.0, LogClock = 0.0, TuneClock = 0.0;
	int32 AnvilLeft = 0;
	double AnimalClock[6] = { 0, 0, 0, 0, 0, 0 };

	// building
	bool bWasDragging = false;
	FVector DragFrom = FVector::ZeroVector, DragTo = FVector::ZeroVector;
	int32 DragItems = 0;
	bool bDragOk = false;
	uint8 DragTool = 0;
	bool bToolBound = false;

	FRandomStream Stream { 1857 };

	// music (audio, night 4): pieces of the era (or the main menu's), read off disk on a worker thread
	TArray<FString> MusicFiles;                       // the staged pieces (names without extension)
	FString MusicSet;                                 // "menu", "victorian", "wire", "mid", "late", "future"
	FString MusicLast;
	bool bMusicPlaying = false, bMusicLoading = false;
	double MusicNextAt = 0.0, MusicStartedAt = 0.0;
	TFuture<std::shared_ptr<const wba::Track>> MusicLoad;
	TArray<std::shared_ptr<const wba::Track>> MusicHeld;   // never freed on the device's thread
	// the other modes
	struct FMover { double Rolled = 0.0; double Speed = 0.0; double LastSeen = 0.0; };
	TMap<uint32, FMover> Movers;
	TMap<uint32, uint8> TrainTraction;                // train id -> 0 steam, 1 diesel, 2 electric, 3 maglev (this frame's)
};
