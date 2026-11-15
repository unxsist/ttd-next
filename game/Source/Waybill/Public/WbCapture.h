// Automated runs: capture (video), perf (frame statistics), shots (stills).
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WbDirector.h"
#include "WbCapture.generated.h"

class FWbVideoEncoder;

/**
 * Started by the game mode when -wbmode= is given. Plays the shot list and
 *   capture: runs at a fixed time step, reads every finished frame back in-engine and pipes it
 *            to ffmpeg (h264_amf) -> <out>/capture.mp4. Hard cuts get a few unrecorded frames
 *            so temporal effects have settled on the first frame of every shot.
 *   perf:    runs in real time, uncapped, and records frame, game thread, render thread and
 *            GPU time per frame -> <out>/report.json (average, 1 % low, per shot).
 *   shots:   one still per shot -> <out>/stills/still_NNN_<name>.png
 * Then quits. Without -wbmode the director can still be started with -shots=<file> or -director.
 */
UCLASS()
class WAYBILL_API AWbCapture : public AActor
{
	GENERATED_BODY()

public:
	AWbCapture();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	/** rail (building): true once this world's recording has taken its first frame (a script's clock waits for that). */
	static bool IsRecording(const UObject* WorldContext);
	/** sound: true in the frame whose picture is being recorded (its audio goes into capture.wav). */
	bool RecordsThisFrame() const { return bRecordThisFrame; }

private:
	enum class EMode : uint8 { None, Capture, Perf, Shots };

	void OnFrame(int32 Width, int32 Height, const TArray<FColor>& Pixels);
	void FireEvents(double UpTo, bool bStillsToo);
	void DoEvent(FWbDirector::FEvent& Event, bool bStillsToo);
	void RequestStill(const FString& Name);
	void Finish();
	bool StillLoading() const;

	EMode Mode = EMode::None;
	FWbDirector Director;
	bool bHaveDirector = false;
	double Time = 0.0;             // director clock
	double Seconds = 30.0;
	int32 Fps = 60;
	int32 WarmFrames = 0;          // frames to let pass before the clock starts
	int32 SettleFrames = 0;        // unrecorded frames after a hard cut
	int32 LastShot = INDEX_NONE;
	int32 FollowTrain = 0;
	FString FollowWhat;       // the director's follow=air|ship (perf gate)
	int32 FramesRecorded = 0;
	int32 StillCount = 0;
	bool bRecordThisFrame = false;
	bool bFinished = false;
	FString PendingStill;
	TArray<FString> StillNames;
	FDelegateHandle FrameHandle;
	FWbVideoEncoder* Encoder = nullptr;   // owned; deleted in EndPlay
	FIntPoint FrameSize = FIntPoint::ZeroValue;

	// aiming at a train (film shots)
	FVector TrackAim = FVector::ZeroVector;
	bool bHaveTrackAim = false;

	// shots mode
	int32 ShotCursor = 0;
	int32 ShotWait = 0;

	// perf mode
	struct FSample { float Frame, Game, Render, Gpu; int32 Shot; float ScreenPct = 100.0f; };
	TArray<FSample> Samples;
	double WallStart = 0.0;
};
