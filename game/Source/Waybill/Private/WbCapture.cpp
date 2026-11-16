#include "WbCapture.h"
#include "WbProfile.h"
#include "EngineUtils.h"
#include "WbBuild.h"
#include "WbCamera.h"
#include "WbCommon.h"
#include "WbFuture.h"
#include "WbModes.h"
#include "WbGraphics.h"
#include "WbGameMode.h"
#include "WbRailWorld.h"
#include "WbSky.h"
#include "WbTrains.h"
#include "WbTune.h"

#include "Dom/JsonObject.h"
#include "DynamicRHI.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformProcess.h"
#include "HAL/Runnable.h"
#include "HAL/RunnableThread.h"
#include "ImageUtils.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "PipelineStateCache.h"
#include "RenderTimer.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "UnrealClient.h"
#if WITH_EDITOR
#include "ShaderCompiler.h"
#endif

/** Feeds raw frames to an ffmpeg process over its standard input, on its own thread. */
class FWbVideoEncoder : public FRunnable
{
public:
	~FWbVideoEncoder() { Close(); }

	bool Open(const FString& Ffmpeg, const FString& OutFile, int32 Width, int32 Height, int32 Fps)
	{
		FString Codec;
		if (!FParse::Value(FCommandLine::Get(), TEXT("wbcodec="), Codec) || Codec.IsEmpty())
		{
			// Visually lossless on the Radeon's encoder: constant quantiser, quality preset.
			Codec = TEXT("-c:v h264_amf -usage transcoding -quality quality -rc cqp -qp_i 14 -qp_p 16 -qp_b 18 -g 60");
		}
		else
		{
			Codec.ReplaceInline(TEXT("+"), TEXT(" "));
		}
		const FString Args = FString::Printf(
			TEXT("-y -loglevel error -f rawvideo -pix_fmt bgra -s %dx%d -r %d -i - ")
			TEXT("-vf scale=in_range=pc:out_range=tv:out_color_matrix=bt709,format=yuv420p %s ")
			TEXT("-colorspace bt709 -color_primaries bt709 -color_trc bt709 -movflags +frag_keyframe+empty_moov+default_base_moof \"%s\""),   // rail: fragmented, so a run that dies (out of memory, a GPU reset) leaves a film that plays up to that point
			Width, Height, Fps, *Codec, *OutFile);
		if (!FPlatformProcess::CreatePipe(PipeRead, PipeWrite, true))
		{
			return false;
		}
		Proc = FPlatformProcess::CreateProc(*Ffmpeg, *Args, false, true, true, nullptr, 0, nullptr, nullptr, PipeRead);
		if (!Proc.IsValid())
		{
			UE_LOG(LogWb, Error, TEXT("LogWb: could not start ffmpeg: %s"), *Ffmpeg);
			FPlatformProcess::ClosePipe(PipeRead, PipeWrite);
			PipeRead = PipeWrite = nullptr;
			return false;
		}
		UE_LOG(LogWb, Display, TEXT("LogWb: encoder: %s %s"), *Ffmpeg, *Args);
		Wake = FPlatformProcess::GetSynchEventFromPool(false);
		Thread = FRunnableThread::Create(this, TEXT("WbVideoEncoder"));
		return true;
	}

	/** Hands a frame over. Blocks while the encoder is more than a few frames behind. */
	void Push(TArray<FColor>&& Frame)
	{
		while (!bFailed)
		{
			{
				FScopeLock Lock(&Mutex);
				if (Queue.Num() < 4)
				{
					Queue.Add(MoveTemp(Frame));
					break;
				}
			}
			FPlatformProcess::Sleep(0.002f);
		}
		if (Wake) { Wake->Trigger(); }
	}

	void Close()
	{
		if (Thread)
		{
			bStop = true;
			Wake->Trigger();
			Thread->WaitForCompletion();
			delete Thread;
			Thread = nullptr;
			FPlatformProcess::ReturnSynchEventToPool(Wake);
			Wake = nullptr;
		}
		if (PipeWrite || PipeRead)
		{
			// Closing our end is ffmpeg's end of input: it finishes the file and exits.
			FPlatformProcess::ClosePipe(PipeRead, PipeWrite);
			PipeRead = PipeWrite = nullptr;
		}
		if (Proc.IsValid())
		{
			for (int32 i = 0; i < 1200 && FPlatformProcess::IsProcRunning(Proc); ++i)
			{
				FPlatformProcess::Sleep(0.05f);
			}
			int32 Code = -1;
			FPlatformProcess::GetProcReturnCode(Proc, &Code);
			UE_LOG(LogWb, Display, TEXT("LogWb: encoder finished, exit %d, %d frames%s"), Code, Written, bFailed ? TEXT(" (WRITE FAILED)") : TEXT(""));
			FPlatformProcess::CloseProc(Proc);
		}
	}

	virtual uint32 Run() override
	{
		for (;;)
		{
			TArray<FColor> Frame;
			{
				FScopeLock Lock(&Mutex);
				if (Queue.Num() > 0)
				{
					Frame = MoveTemp(Queue[0]);
					Queue.RemoveAt(0);
				}
			}
			if (Frame.Num() == 0)
			{
				if (bStop) { break; }
				Wake->Wait(20);
				continue;
			}
			const uint8* Data = reinterpret_cast<const uint8*>(Frame.GetData());
			int64 Left = int64(Frame.Num()) * sizeof(FColor);
			while (Left > 0 && !bFailed)
			{
				const int32 Chunk = int32(FMath::Min<int64>(Left, 4 << 20));
				int32 Done = 0;
				if (!FPlatformProcess::WritePipe(PipeWrite, Data, Chunk, &Done) || Done <= 0)
				{
					bFailed = true;
					break;
				}
				Data += Done;
				Left -= Done;
			}
			++Written;
		}
		return 0;
	}

	bool HasFailed() const { return bFailed; }

private:
	void* PipeRead = nullptr;
	void* PipeWrite = nullptr;
	FProcHandle Proc;
	FRunnableThread* Thread = nullptr;
	FEvent* Wake = nullptr;
	FCriticalSection Mutex;
	TArray<TArray<FColor>> Queue;
	TAtomic<bool> bStop { false };
	TAtomic<bool> bFailed { false };
	int32 Written = 0;
};

AWbCapture::AWbCapture()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

// rail (building): a recording of an interface script (-wbuiscript=) or with -wbcaptureui shows the interface too:
// the frame is then taken through Slate, panes, cursor readouts and all. Otherwise the world alone, as before.
static bool WbCaptureShowsUi()
{
	static const bool bUi = FCString::Strifind(FCommandLine::Get(), TEXT("-wbuiscript=")) != nullptr || FParse::Param(FCommandLine::Get(), TEXT("wbcaptureui"));
	return bUi;
}

bool AWbCapture::IsRecording(const UObject* WorldContext)
{
	UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!World) { return false; }
	for (TActorIterator<AWbCapture> It(World); It; ++It) { return It->FramesRecorded > 0; }
	return false;
}

void AWbCapture::BeginPlay()
{
	Super::BeginPlay();
	const TCHAR* Cmd = FCommandLine::Get();
	FString ModeName;
	FParse::Value(Cmd, TEXT("wbmode="), ModeName);
	Mode = ModeName == TEXT("capture") ? EMode::Capture : ModeName == TEXT("perf") ? EMode::Perf : ModeName == TEXT("shots") ? EMode::Shots : EMode::None;
	float S = 30.0f;
	FParse::Value(Cmd, TEXT("wbseconds="), S);
	Seconds = S;
	FParse::Value(Cmd, TEXT("wbfps="), Fps);
	Fps = FMath::Clamp(Fps, 10, 240);

	FString ShotFile;
	bool bAsked = FParse::Value(Cmd, TEXT("shots="), ShotFile);
	if (!bAsked && !Wb::ShotListOverride().IsEmpty())
	{
		ShotFile = Wb::ShotListOverride();
		bAsked = Mode != EMode::None;
	}
	else if (!bAsked)
	{
		FString Name = TEXT("default");
		FParse::Value(Cmd, TEXT("shotlist="), Name);
		ShotFile = Wb::DataDir() / TEXT("shots") / (Name + TEXT(".txt"));
	}
	if (Mode != EMode::None || bAsked || FParse::Param(Cmd, TEXT("director")))
	{
		bHaveDirector = Director.LoadFile(ShotFile);
	}
	if (Mode == EMode::None && !bHaveDirector)
	{
		SetActorTickEnabled(false);
		return;
	}
	if (Seconds <= 0.0 || Mode == EMode::Shots)
	{
		Seconds = bHaveDirector ? Director.GetDuration() : 10.0;
	}
	WarmFrames = Mode == EMode::Capture ? 180 : Mode == EMode::Perf ? 240 : 30;
	FrameHandle = UGameViewportClient::OnScreenshotCaptured().AddUObject(this, &AWbCapture::OnFrame);
	IFileManager::Get().MakeDirectory(*(Wb::OutDir() / TEXT("stills")), true);
	UE_LOG(LogWb, Display, TEXT("LogWb: run mode=%s seconds=%.1f fps=%d out=%s"), *ModeName, Seconds, Fps, *Wb::OutDir());
}

void AWbCapture::EndPlay(const EEndPlayReason::Type Reason)
{
	UGameViewportClient::OnScreenshotCaptured().Remove(FrameHandle);
	delete Encoder;
	Encoder = nullptr;
	Super::EndPlay(Reason);
}

bool AWbCapture::StillLoading() const
{
#if WITH_EDITOR
	if (GShaderCompilingManager && GShaderCompilingManager->IsCompiling())
	{
		return true;
	}
#endif
	// A packaged build compiles its pipeline states in the background at first run; a mesh whose
	// state is not ready is not drawn (or hitches). A run must not start measuring or recording
	// before that is done: the first numbers taken without this check came from an empty frame.
	if (PipelineStateCache::NumActivePrecacheRequests() > 0)
	{
		return true;
	}
	return IsAsyncLoading();
}

void AWbCapture::DoEvent(FWbDirector::FEvent& Event, bool bStillsToo)
{
	Event.bFired = true;
	AWbSky* Sky = AWbSky::Get(this);
	if (Event.Verb == TEXT("season") && Event.Args.Num() >= 1 && Sky)
	{
		float Over = 0.0f;
		if (Event.Args.Num() >= 3 && Event.Args[1] == TEXT("over")) { Over = FCString::Atof(*Event.Args[2]); }
		Sky->SetSeasonRun(0.0f);
		Sky->SetSeason(FCString::Atof(*Event.Args[0]), Mode == EMode::Shots ? 0.0f : Over);
	}
	else if (Event.Verb == TEXT("seasonrun") && Event.Args.Num() >= 1 && Sky)
	{
		Sky->SetSeasonRun(Mode == EMode::Shots ? 0.0f : FCString::Atof(*Event.Args[0]));
	}
	else if (Event.Verb == TEXT("still") && Event.Args.Num() >= 1)
	{
		if (bStillsToo) { PendingStill = Event.Args[0]; }
	}
	else if (Event.Verb == TEXT("cmd") && GEngine)
	{
		GEngine->Exec(GetWorld(), *FString::Join(Event.Args, TEXT(" ")));
	}
}

void AWbCapture::FireEvents(double UpTo, bool bStillsToo)
{
	for (FWbDirector::FEvent& Event : Director.GetEvents())
	{
		if (!Event.bFired && Event.Time <= UpTo + 1e-6)
		{
			DoEvent(Event, bStillsToo);
		}
	}
}

void AWbCapture::RequestStill(const FString& Name)
{
	PendingStill = Name;
	FScreenshotRequest::RequestScreenshot(WbCaptureShowsUi());   // rail (building): with the interface when a script plays it
}

void AWbCapture::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	WB_SCOPE(Capture);
	if (bFinished)
	{
		return;
	}
	// A film without the interface carries no heads-up drawing. The build tools' HUD draws a scripted pointer's
	// ring in every benchmark run whose viewport reports a pointer (AWbBuildHud::DrawHUD): it stood at one spot
	// of the screen through a whole shot. A recording whose tools follow a script keeps it (it shows the hand).
	if (bHaveDirector && FParse::Param(FCommandLine::Get(), TEXT("wbnoui")))
	{
		const AWbBuild* Build = AWbBuild::Get(this);
		if (!Build || !Build->IsScripted())
		{
			for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
			{
				if (APlayerController* PC = It->Get()) { if (AHUD* Hud = PC->GetHUD()) { Hud->bShowHUD = false; } }
			}
		}
	}
	AWbCameraPawn* Cam = AWbCameraPawn::Get(this);
	auto Place = [&](double At, bool bCut)
	{
		if (bHaveDirector && Cam)
		{
			FWbDirector::FFrame F;
			Director.EvaluateFrame(At, F);
			const int32 Index = Director.ShotIndexAt(At);
			const FWbDirector::FShot* Shot = Director.GetShots().IsValidIndex(Index) ? &Director.GetShots()[Index] : nullptr;
			AWbRailWorld* Rail = AWbRailWorld::Get(this);
			// A shot that names its moment in the express's lap: on the cut the railway runs forward to it.
			// (The frames that pass unrecorded after a cut are part of the run-up.)
			if (bCut && Shot && Shot->bHasLap && Rail)
			{
				const double RunUp = Mode == EMode::Capture ? FWbTune::Get().F(TEXT("capture.cut_settle_frames"), 40.0f) / Fps
					: Mode == EMode::Shots ? FWbTune::Get().F(TEXT("capture.still_settle_frames"), 120.0f) / Fps : 0.0;
				Rail->WarpToLap(Shot->Lap + (At - Shot->Start) - RunUp);
			}
			AWbFuture* Future = AWbFuture::Get(this);
			if (bCut && Shot && (Shot->bHasClock || Shot->bHasMag))
			{
				const double RunUp = Mode == EMode::Capture ? FWbTune::Get().F(TEXT("capture.cut_settle_frames"), 40.0f) / Fps
					: Mode == EMode::Shots ? FWbTune::Get().F(TEXT("capture.still_settle_frames"), 120.0f) / Fps : 0.0;
				if (Shot->bHasClock && Rail) { Rail->WarpToClock(Shot->Clock + (At - Shot->Start) - RunUp); }
				if (Shot->bHasMag && Future) { Future->SetMaglevTime(Shot->Mag + (At - Shot->Start) - RunUp); }
			}
			// Aiming at a train: where it is now, a little late if the shot says so.
			FWbRailVehicleInfo Vehicle;
			bool bTrack = false;
			if (F.Track == FWbDirector::MaglevTrack)
			{
				bTrack = Future && Future->GetMaglevCar(F.TrackVehicle, Vehicle.Position, Vehicle.Forward, Vehicle.Speed);
			}
			else { bTrack = F.Track > 0 && Rail && Rail->GetTrainVehicle(F.Track - 1, F.TrackVehicle, Vehicle); }
			FVector Aim(F.Pose.Look.X, F.Pose.Look.Y, F.Pose.LookZ);
			const bool bAutoZ = F.Pose.LookZ == TNumericLimits<double>::Lowest();
			if (bAutoZ) { Aim.Z = AWbCameraPawn::GroundHeight(Aim.X, Aim.Y); }
			if (bTrack)
			{
				const FVector Subject = Vehicle.Position + Vehicle.Forward * F.Lead + FVector(0, 0, F.Lift);
				if (bCut || !bHaveTrackAim || F.Lag <= 0.0) { TrackAim = Subject; }
				else { TrackAim = FMath::Lerp(TrackAim, Subject, 1.0 - FMath::Exp(-F.Lag * double(DeltaTime))); }
				bHaveTrackAim = true;
				Aim = FMath::Lerp(Aim, TrackAim, FMath::Clamp(F.Mix, 0.0, 1.0));
			}
			else { bHaveTrackAim = false; }
			FWbCamPose Pose = F.Pose;
			FVector CamPos;
			if (F.bCam)
			{
				// A camera that stands somewhere: distance, bearing and tilt follow from where it is and what it looks at.
				CamPos = F.Cam;
				if (F.bCamAboveGround) { CamPos.Z += AWbCameraPawn::GroundHeight(CamPos.X, CamPos.Y); }
				const FVector D = Aim - CamPos;
				Pose.Look = FVector2D(Aim.X, Aim.Y);
				Pose.LookZ = Aim.Z;
				Pose.Dist = FMath::Max(D.Size(), 0.5);
				Pose.Bearing = FMath::RadiansToDegrees(FMath::Atan2(D.X, D.Y));
				Pose.Pitch = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(-D.Z / Pose.Dist, -1.0, 1.0)));
				Pose.Clearance = 0.25;
			}
			else
			{
				if (bTrack) { Pose.Look = FVector2D(Aim.X, Aim.Y); Pose.LookZ = Aim.Z; }
				const FVector DirMap = Wb::ToMap(Wb::DirFromBearing(Pose.Bearing, -Pose.Pitch) * Wb::CmPerM);
				CamPos = FVector(Aim.X, Aim.Y, Aim.Z) - DirMap * Pose.Dist;
			}
			if (F.FocusMode == 1 && bTrack) { Pose.FocusM = FVector::Dist(CamPos, Vehicle.Position + Vehicle.Forward * F.Lead + FVector(0, 0, F.Lift)); }
			else if (F.FocusMode == 2) { Pose.FocusM = F.FocusM; }
			if (F.bUser) { Cam->ReleaseDirected(); Cam->SetTarget(Pose); }
			else { Cam->SetDirected(Pose, bCut); }
			const int32 Follow = Shot ? Shot->Follow : 0;
			const FString What = Shot ? Shot->FollowWhat : FString();
			if (Follow != FollowTrain || What != FollowWhat)
			{
				FollowTrain = Follow;
				FollowWhat = What;
				if (!What.IsEmpty())
				{
					Cam->SetFollow([What](FVector& Out) { return FWbModes::FollowPoint(What, Out); });
				}
				else if (Follow > 0)
				{
					TWeakObjectPtr<AWbTrains> Trains = AWbTrains::Get(this);
					Cam->SetFollow([Trains, Follow](FVector& Out) { return Trains.IsValid() && Trains->GetTrainPosition(Follow - 1, Out); });
				}
				else
				{
					Cam->SetFollow(nullptr);
				}
			}
		}
	};

	if (StillLoading())
	{
		WarmFrames = FMath::Max(WarmFrames, 60);
	}
	if (WarmFrames > 0)
	{
		// Let shaders, streaming, the surface cache and the temporal histories settle on the first view.
		const bool bFirst = LastShot == INDEX_NONE;
		LastShot = 0;
		if (Mode != EMode::Shots)
		{
			FireEvents(0.0, false);
			Place(0.0, bFirst);
		}
		--WarmFrames;
		WallStart = FPlatformTime::Seconds();
		// A recording whose first shot names its moment in the train's lap begins with a cut, so the
		// railway is put there now that everything has loaded (the trains ran on while it did).
		if (WarmFrames == 0 && Mode == EMode::Capture && bHaveDirector && (Director.GetShots()[0].bHasLap || Director.GetShots()[0].bHasMag || Director.GetShots()[0].bHasClock)) { LastShot = INDEX_NONE; }
		return;
	}

	if (Mode == EMode::Shots)
	{
		const TArray<FWbDirector::FShot>& Shots = Director.GetShots();
		if (ShotCursor >= Shots.Num())
		{
			if (PendingStill.IsEmpty()) { Finish(); }
			return;
		}
		const FWbDirector::FShot& Shot = Shots[ShotCursor];
		const double At = Shot.Start + Shot.Duration * FMath::Clamp(Shot.StillAt, 0.0, 1.0);
		const int32 Settle = FMath::RoundToInt32(FWbTune::Get().F(TEXT("capture.still_settle_frames"), 120.0f));
		if (ShotWait == 0)
		{
			FireEvents(At, false);
			Place(At, true);
			ShotWait = Settle;
		}
		else
		{
			Place(At, false);
			if (--ShotWait == 1)
			{
				RequestStill(Shot.Name);
			}
			else if (ShotWait == 0)
			{
				++ShotCursor;
			}
		}
		return;
	}

	// Capture and perf: the clock runs.
	const int32 Shot = bHaveDirector ? Director.ShotIndexAt(Time) : 0;
	bool bCut = false;
	if (Shot != LastShot)
	{
		LastShot = Shot;
		bCut = bHaveDirector && Director.GetShots()[Shot].bCut;
		if (bCut && Mode == EMode::Capture)
		{
			SettleFrames = FMath::RoundToInt32(FWbTune::Get().F(TEXT("capture.cut_settle_frames"), 40.0f));
		}
	}
	FireEvents(Time, Mode == EMode::Capture);
	Place(Time, bCut);

	if (Mode == EMode::Capture)
	{
		if (SettleFrames > 0)
		{
			--SettleFrames;       // rendered, not recorded; the clock holds
			return;
		}
		const int32 Wanted = FMath::RoundToInt32(Seconds * Fps);
		if (FramesRecorded >= Wanted || (Encoder && Encoder->HasFailed()))
		{
			Finish();
			return;
		}
		if (!bRecordThisFrame)
		{
			bRecordThisFrame = true;
			FScreenshotRequest::RequestScreenshot(WbCaptureShowsUi());   // rail (building): with the interface when a script plays it
			Time += 1.0 / Fps;
		}
	}
	else if (Mode == EMode::Perf)
	{
		FSample Sample;
		Sample.Frame = float(FApp::GetDeltaTime() * 1000.0);
		Sample.Game = FPlatformTime::ToMilliseconds(GGameThreadTime);
		Sample.Render = FPlatformTime::ToMilliseconds(GRenderThreadTime);
		Sample.Gpu = FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles(0));
		Sample.Shot = Shot;
		// the share of the screen rendered: the governor's when it is on, else the static screen percentage
		FWbGovernorNow Gov;
		static IConsoleVariable* Pct = IConsoleManager::Get().FindConsoleVariable(TEXT("r.ScreenPercentage"));
		Sample.ScreenPct = WbGraphics::GovernorNow(Gov) ? Gov.ScreenPct : (Pct ? Pct->GetFloat() : 100.0f);
		Samples.Add(Sample);
		Time += DeltaTime;
		if (FPlatformTime::Seconds() - WallStart >= Seconds)
		{
			Finish();
		}
	}
	else
	{
		// Interactive with -director: just play, then hand the camera back.
		Time += DeltaTime;
		if (Time >= Director.GetDuration() && Cam)
		{
			Cam->ReleaseDirected();
			bFinished = true;
		}
	}
}

void AWbCapture::OnFrame(int32 Width, int32 Height, const TArray<FColor>& Pixels)
{
	FrameSize = FIntPoint(Width, Height);
	if (!PendingStill.IsEmpty())
	{
		// Numbered for the contact sheet; stills.txt maps the numbers to names.
		const FString File = FString::Printf(TEXT("still_%03d.png"), StillCount++);
		TArray64<uint8> Png;
		FImageUtils::PNGCompressImageArray(Width, Height, TArrayView64<const FColor>(Pixels.GetData(), Pixels.Num()), Png);
		FFileHelper::SaveArrayToFile(Png, *(Wb::OutDir() / TEXT("stills") / File));
		StillNames.Add(FPaths::GetBaseFilename(File) + TEXT(" ") + PendingStill);
		UE_LOG(LogWb, Display, TEXT("LogWb: still %s %s (%dx%d)"), *File, *PendingStill, Width, Height);
		PendingStill.Reset();
	}
	if (Mode == EMode::Capture && bRecordThisFrame)
	{
		bRecordThisFrame = false;
		if (!Encoder)
		{
			FString Ffmpeg = TEXT("ffmpeg");
			FParse::Value(FCommandLine::Get(), TEXT("wbffmpeg="), Ffmpeg);
			Encoder = new FWbVideoEncoder();
			if (!Encoder->Open(Ffmpeg, Wb::OutDir() / TEXT("capture.mp4"), Width, Height, Fps))
			{
				UE_LOG(LogWb, Error, TEXT("LogWb: capture cannot start the encoder; stopping"));
				Finish();
				return;
			}
			WallStart = FPlatformTime::Seconds();
		}
		TArray<FColor> Copy(Pixels);
		Encoder->Push(MoveTemp(Copy));
		++FramesRecorded;
	}
}

void AWbCapture::Finish()
{
	if (bFinished)
	{
		return;
	}
	bFinished = true;
	const double Wall = FPlatformTime::Seconds() - WallStart;
	if (Encoder)
	{
		Encoder->Close();
	}

	TSharedRef<FJsonObject> Report = MakeShared<FJsonObject>();
	Report->SetStringField(TEXT("mode"), Mode == EMode::Capture ? TEXT("capture") : Mode == EMode::Perf ? TEXT("perf") : TEXT("shots"));
	Report->SetNumberField(TEXT("width"), FrameSize.X > 0 ? FrameSize.X : (GEngine && GEngine->GameViewport && GEngine->GameViewport->Viewport ? GEngine->GameViewport->Viewport->GetSizeXY().X : 0));
	Report->SetNumberField(TEXT("height"), FrameSize.Y > 0 ? FrameSize.Y : (GEngine && GEngine->GameViewport && GEngine->GameViewport->Viewport ? GEngine->GameViewport->Viewport->GetSizeXY().Y : 0));
	Report->SetNumberField(TEXT("wall_seconds"), Wall);
	if (Mode == EMode::Capture)
	{
		Report->SetNumberField(TEXT("frames"), FramesRecorded);
		Report->SetNumberField(TEXT("fps"), Fps);
		Report->SetNumberField(TEXT("video_seconds"), double(FramesRecorded) / Fps);
		Report->SetNumberField(TEXT("capture_speed_fps"), Wall > 0.0 ? FramesRecorded / Wall : 0.0);
		Report->SetBoolField(TEXT("encoder_ok"), Encoder && !Encoder->HasFailed());
	}
	if (Mode == EMode::Perf && Samples.Num() > 0)
	{
		auto Stats = [&](TFunctionRef<float(const FSample&)> Get, const TCHAR* Prefix)
		{
			TArray<float> V;
			V.Reserve(Samples.Num());
			double Sum = 0.0;
			for (const FSample& X : Samples) { V.Add(Get(X)); Sum += Get(X); }
			V.Sort();
			const int32 N = V.Num();
			const int32 Worst = FMath::Max(1, N / 100);
			double WorstSum = 0.0;
			for (int32 i = N - Worst; i < N; ++i) { WorstSum += V[i]; }
			Report->SetNumberField(FString(Prefix) + TEXT("_ms_avg"), Sum / N);
			Report->SetNumberField(FString(Prefix) + TEXT("_ms_p50"), V[N / 2]);
			Report->SetNumberField(FString(Prefix) + TEXT("_ms_p99"), V[FMath::Min(N - 1, int32(N * 0.99))]);
			Report->SetNumberField(FString(Prefix) + TEXT("_ms_max"), V[N - 1]);
			Report->SetNumberField(FString(Prefix) + TEXT("_ms_worst1pct_avg"), WorstSum / Worst);
			return TPair<double, double>(Sum / N, WorstSum / Worst);
		};
		const TPair<double, double> Frame = Stats([](const FSample& X) { return X.Frame; }, TEXT("frame"));
		Stats([](const FSample& X) { return X.Game; }, TEXT("game"));
		Stats([](const FSample& X) { return X.Render; }, TEXT("render"));
		Stats([](const FSample& X) { return X.Gpu; }, TEXT("gpu"));
		Report->SetNumberField(TEXT("frames"), Samples.Num());
		Report->SetNumberField(TEXT("avg_fps"), 1000.0 / Frame.Key);
		Report->SetNumberField(TEXT("one_percent_low_fps"), 1000.0 / Frame.Value);
		int32 Hitches = 0;
		for (const FSample& X : Samples) { Hitches += X.Frame > 25.0f ? 1 : 0; }
		Report->SetNumberField(TEXT("frames_over_25ms"), Hitches);
		if (bHaveDirector)
		{
			// Per shot (perf gate, tools/perf/report.py): the mean, the 99th percentile, the worst and the frames over 25 ms,
			// for the whole frame and each thread.
			TArray<TSharedPtr<FJsonValue>> PerShot;
			for (int32 i = 0; i < Director.GetShots().Num(); ++i)
			{
				TArray<float> F, G, R, U;
				for (const FSample& X : Samples) { if (X.Shot == i) { F.Add(X.Frame); G.Add(X.Game); R.Add(X.Render); U.Add(X.Gpu); } }
				const int32 N = F.Num();
				if (N > 0)
				{
					TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
					O->SetStringField(TEXT("shot"), Director.GetShots()[i].Name);
					O->SetNumberField(TEXT("index"), i);
					O->SetNumberField(TEXT("frames"), N);
					auto Put = [&](TArray<float>& V, const TCHAR* Prefix)
					{
						double Sum = 0.0;
						for (float X : V) { Sum += X; }
						V.Sort();
						O->SetNumberField(FString(Prefix) + TEXT("_ms_avg"), Sum / N);
						O->SetNumberField(FString(Prefix) + TEXT("_ms_p99"), V[FMath::Min(N - 1, int32(N * 0.99))]);
						O->SetNumberField(FString(Prefix) + TEXT("_ms_max"), V.Last());
						return Sum / N;
					};
					int32 Over25 = 0;
					for (float X : F) { Over25 += X > 25.0f ? 1 : 0; }
					const double Fa = Put(F, TEXT("frame"));
					Put(G, TEXT("game")); Put(R, TEXT("render")); Put(U, TEXT("gpu"));
					O->SetNumberField(TEXT("avg_fps"), 1000.0 / FMath::Max(Fa, 0.001));
					O->SetNumberField(TEXT("frames_over_25ms"), Over25);
					PerShot.Add(MakeShared<FJsonValueObject>(O));
				}
			}
			Report->SetArrayField(TEXT("shots"), PerShot);
		}
		// Every frame, for the gate's own statistics and plots (tools/perf/report.py).
		{
			FString Csv = TEXT("frame_ms,game_ms,render_ms,gpu_ms,shot,screen_pct\n");
			Csv.Reserve(Samples.Num() * 40);
			for (const FSample& X : Samples) { Csv += FString::Printf(TEXT("%.3f,%.3f,%.3f,%.3f,%d,%.1f\n"), X.Frame, X.Game, X.Render, X.Gpu, X.Shot, X.ScreenPct); }
			FFileHelper::SaveStringToFile(Csv, *(Wb::OutDir() / TEXT("frames.csv")));
		}
	}
	FString Json;
	const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Json);
	FJsonSerializer::Serialize(Report, Writer);
	FFileHelper::SaveStringToFile(Json, *(Wb::OutDir() / TEXT("report.json")));
	FFileHelper::SaveStringToFile(FString::Join(StillNames, TEXT("\n")) + TEXT("\n"), *(Wb::OutDir() / TEXT("stills.txt")));
	FFileHelper::SaveStringToFile(FWbTune::Get().Dump(), *(Wb::OutDir() / TEXT("tune-used.txt")));
	if (FWbSimBridge* Bridge = AWbGameMode::GetSim(this))
	{
		Report->SetNumberField(TEXT("sim_tick"), Bridge->GetTick());
		Report->SetNumberField(TEXT("sim_tick_ms_avg"), Bridge->GetAverageTickMs());
		Report->SetNumberField(TEXT("sim_tick_ms_worst"), Bridge->GetWorstTickMs());
		Report->SetStringField(TEXT("sim_state_hash"), FString::Printf(TEXT("%016llx"), Bridge->GetStateHash()));
		Json.Reset();
		const TSharedRef<TJsonWriter<>> Writer2 = TJsonWriterFactory<>::Create(&Json);
		FJsonSerializer::Serialize(Report, Writer2);
		FFileHelper::SaveStringToFile(Json, *(Wb::OutDir() / TEXT("report.json")));
	}
	UE_LOG(LogWb, Display, TEXT("LogWb: run finished: %s"), *Json.Replace(TEXT("\n"), TEXT(" ")).Replace(TEXT("\t"), TEXT("")));
	FPlatformMisc::RequestExit(false);
}
