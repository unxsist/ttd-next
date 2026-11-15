// The sound of the game (WbAudio.h): what the ear is told every frame.
#include "WbAudio.h"
#include "WbProfile.h"
#include "WbAudioDsp.h"

#include "WbBuild.h"
#include "WbCamera.h"
#include "WbCapture.h"
#include "WbCommon.h"
#include "WbGameMode.h"
#include "WbLife.h"
#include "WbMapData.h"
#include "WbRailAssets.h"
#include "WbRailSite.h"
#include "WbRailWorld.h"
#include "WbSimBridge.h"
#include "WbTerrain.h"
#include "WbTune.h"
#include "Ui/WbUiSubsystem.h"

#include "wb/present/track_geom.h"
#include "wb/track.h"

#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformFileManager.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

// ================================================================================================ the doors in

namespace
{
	struct FSimEv { uint8 Type; uint32 A, B; int64 Value; };
	struct FQueue
	{
		TArray<EWbSound> Ui;
		TArray<FSimEv> Sim;
		uint32 HoverId = 0;
		uint64 HoverFrame = 0;
		float Volume[5] = { 1, 1, 1, 1, 1 };
		bool bVolumeSet[5] = { false, false, false, false, false };
		bool bActive = false;
	};
	FQueue& Q() { static FQueue Queue; return Queue; }

	wba::V3 V(const FVector& P) { return wba::V3(P.X, P.Y, P.Z); }
	float Smooth01(float A, float B, float X) { const float T = FMath::Clamp((X - A) / (B - A), 0.0f, 1.0f); return T * T * (3.0f - 2.0f * T); }
	uint64 Key(uint32 Kind, uint32 Id) { return (uint64(Kind) << 32) | uint64(Id); }

	enum EKeys : uint32 { KWind = 1, KBirds, KLeaves, KLark, KVillage, KStream, KWeir, KHens, KCart, KHooves, KCows };
}

void WbAudio::Ui(EWbSound Sound) { if (Q().bActive && Q().Ui.Num() < 64) { Q().Ui.Add(Sound); } }

void WbAudio::Hover(uint32 Id)
{
	FQueue& S = Q();
	if (!S.bActive) { return; }
	const bool bContinues = Id == S.HoverId && (GFrameCounter - S.HoverFrame) <= 1;
	S.HoverId = Id;
	S.HoverFrame = GFrameCounter;
	if (!bContinues && S.Ui.Num() < 64) { S.Ui.Add(EWbSound::Hover); }
}

void WbAudio::SimEvent(uint8 Type, uint32 A, uint32 B, int64 Value)
{
	if (Q().bActive && Q().Sim.Num() < 256) { Q().Sim.Add({ Type, A, B, Value }); }
}

void WbAudio::SetVolume(EWbAudioBus Bus, float Volume)
{
	const int32 I = int32(Bus);
	if (I < 0 || I >= 5) { return; }
	Q().Volume[I] = FMath::Clamp(Volume, 0.0f, 1.0f);
	Q().bVolumeSet[I] = true;
}

float WbAudio::GetVolume(EWbAudioBus Bus) { const int32 I = int32(Bus); return I >= 0 && I < 5 ? Q().Volume[I] : 1.0f; }

// ================================================================================================ the device

bool UWbAudioOut::Init(int32& SampleRate)
{
	NumChannels = 2;
	SampleRate = wba::kRate;
	return true;
}

int32 UWbAudioOut::OnGenerateAudio(float* OutAudio, int32 NumSamples)
{
	TSharedPtr<wba::Engine, ESPMode::ThreadSafe> M;
	{
		FScopeLock Guard(&Lock);
		M = Mixer;
	}
	if (M) { M->Render(OutAudio, NumSamples / 2); }
	else { FMemory::Memzero(OutAudio, sizeof(float) * NumSamples); }
	if (bTap)
	{
		FScopeLock Guard(&Lock);
		if (Tap.Num() < wba::kRate * 2 * 10) { Tap.Append(OutAudio, NumSamples); }
		++Pulls;
	}
	return NumSamples;
}

// ================================================================================================ the actor

AWbAudio::AWbAudio()
{
	PrimaryActorTick.bCanEverTick = true;
	// After everything that moves: the camera, the trains, the life, and the capture deciding whether this frame is recorded.
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
}

AWbAudio::~AWbAudio() = default;

AWbAudio* AWbAudio::Get(const UObject* WorldContext)
{
	UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!World) { return nullptr; }
	for (TActorIterator<AWbAudio> It(World); It; ++It) { return *It; }
	return nullptr;
}

bool AWbAudio::LoadClips()
{
	const FString Dir = Wb::DataDir() / TEXT("sound");
	TArray<FString> Files;
	IFileManager::Get().FindFilesRecursive(Files, *Dir, TEXT("*.wav"), true, false);
	Files.Sort();
	int32 Loaded = 0;
	for (const FString& File : Files)
	{
		FString Name = File;
		FPaths::MakePathRelativeTo(Name, *(Dir + TEXT("/")));
		Name = FPaths::ChangeExtension(Name, TEXT("")).Replace(TEXT("\\"), TEXT("/"));
		TArray<uint8> Bytes;
		if (!FFileHelper::LoadFileToArray(Bytes, *File)) { continue; }
		std::string Error;
		if (Mixer->AddWav(TCHAR_TO_UTF8(*Name), Bytes.GetData(), size_t(Bytes.Num()), &Error)) { ++Loaded; }
		else { UE_LOG(LogWb, Warning, TEXT("LogWb: audio: %s"), UTF8_TO_TCHAR(Error.c_str())); }
	}
	Mixer->Prepare(1857);
	UE_LOG(LogWb, Display, TEXT("LogWb: audio: %d recordings from %s; %s"), Loaded, *Dir, UTF8_TO_TCHAR(Mixer->Describe().c_str()));
	if (Loaded == 0) { UE_LOG(LogWb, Warning, TEXT("LogWb: audio: no recordings staged (Tools/Pc/stage-sound.ps1); only the synthesised sounds play")); }
	return true;
}

void AWbAudio::BeginPlay()
{
	Super::BeginPlay();
	const TCHAR* Cmd = FCommandLine::Get();
	bMuted = FParse::Param(Cmd, TEXT("nogamesound"));
	FString Mode;
	FParse::Value(Cmd, TEXT("wbmode="), Mode);
	bOffline = Mode == TEXT("capture");
	FParse::Value(Cmd, TEXT("wbfps="), OfflineFps);
	OfflineFps = FMath::Clamp(OfflineFps, 10, 240);
	if (bMuted) { return; }
	Mixer = MakeShared<wba::Engine, ESPMode::ThreadSafe>();
	LoadClips();
	ReadTune();
	Q().bActive = true;
	if (bOffline)
	{
		OpenWav(Wb::OutDir() / TEXT("capture.wav"));
		// The effects and the ambience on their own, headerless float stereo at 48 kHz (to tell the layers apart).
		for (const TCHAR* Name : { TEXT("stem_effects.f32"), TEXT("stem_ambience.f32") })
		{
			if (IFileHandle* H = FPlatformFileManager::Get().GetPlatformFile().OpenWrite(*(Wb::OutDir() / Name))) { StemFile.Add(H); }
		}
	}
	else if (GetWorld()->GetAudioDeviceRaw())
	{
		Out = NewObject<UWbAudioOut>(this, TEXT("WbAudioOut"));
		Out->Mixer = Mixer;
		Out->bAutoActivate = false;
		Out->bAllowSpatialization = false;
		FString TapFile;
		if (FParse::Value(Cmd, TEXT("wbaudiotap="), TapFile))
		{
			// A check of the device's own path: what it pulls is written to a file; -wbaudioquiet plays it at -60 dB.
			Out->bTap = true;
			OpenWav(TapFile);
			if (FParse::Param(Cmd, TEXT("wbaudioquiet"))) { Out->SetVolumeMultiplier(0.001f); }
		}
		Out->RegisterComponent();
		Out->Start();
		UE_LOG(LogWb, Display, TEXT("LogWb: audio: playing on the device"));
	}
	else
	{
		UE_LOG(LogWb, Display, TEXT("LogWb: audio: no audio device (-nosound?): nothing is heard"));
	}
	bReady = true;
}

void AWbAudio::EndPlay(const EEndPlayReason::Type Reason)
{
	Q().bActive = false;
	Q().Ui.Reset();
	Q().Sim.Reset();
	if (Out)
	{
		Out->Stop();
		FScopeLock Guard(&Out->Lock);
		Out->Mixer.Reset();
	}
	CloseWav();
	for (IFileHandle* H : StemFile) { H->Flush(); delete H; }
	StemFile.Reset();
	Super::EndPlay(Reason);
}

// ------------------------------------------------------------------------------------------------ the WAV beside the capture

namespace
{
	void Header(uint8* H, int64 Frames)
	{
		const uint32 Data = uint32(FMath::Min<int64>(Frames * 8, 0xFFFFFFF0ll));
		auto W32 = [&](int32 At, uint32 V) { FMemory::Memcpy(H + At, &V, 4); };
		auto W16 = [&](int32 At, uint16 V) { FMemory::Memcpy(H + At, &V, 2); };
		FMemory::Memcpy(H, "RIFF", 4); W32(4, 36 + Data); FMemory::Memcpy(H + 8, "WAVEfmt ", 8);
		W32(16, 16); W16(20, 3); W16(22, 2); W32(24, wba::kRate); W32(28, wba::kRate * 8); W16(32, 8); W16(34, 32);
		FMemory::Memcpy(H + 36, "data", 4); W32(40, Data);
	}
}

void AWbAudio::OpenWav(const FString& Path)
{
	IPlatformFile& PF = FPlatformFileManager::Get().GetPlatformFile();
	PF.CreateDirectoryTree(*FPaths::GetPath(Path));
	Wav = PF.OpenWrite(*Path);
	WavFrames = 0;
	if (!Wav) { UE_LOG(LogWb, Warning, TEXT("LogWb: audio: cannot write %s"), *Path); return; }
	uint8 H[44];
	Header(H, 0);
	Wav->Write(H, 44);
	UE_LOG(LogWb, Display, TEXT("LogWb: audio: writing the mix to %s"), *Path);
}

void AWbAudio::WriteWav(const float* Stereo, int32 Frames)
{
	if (!Wav || Frames <= 0) { return; }
	Wav->Write(reinterpret_cast<const uint8*>(Stereo), int64(Frames) * 8);
	WavFrames += Frames;
	// The header is kept true as it goes: a run that is cut short still leaves a file that plays.
	if (WavFrames - int64(WavFlushClock) >= wba::kRate)
	{
		WavFlushClock = double(WavFrames);
		uint8 H[44];
		Header(H, WavFrames);
		const int64 At = Wav->Tell();
		Wav->Seek(0);
		Wav->Write(H, 44);
		Wav->Seek(At);
		Wav->Flush();
	}
}

void AWbAudio::CloseWav()
{
	if (!Wav) { return; }
	uint8 H[44];
	Header(H, WavFrames);
	Wav->Seek(0);
	Wav->Write(H, 44);
	Wav->Flush();
	delete Wav;
	Wav = nullptr;
	UE_LOG(LogWb, Display, TEXT("LogWb: audio: wrote %.1f s of sound"), double(WavFrames) / wba::kRate);
}

// ------------------------------------------------------------------------------------------------ tuning

void AWbAudio::ReadTune()
{
	const FWbTune& T = FWbTune::Get();
	T.ForEachPrefixed(TEXT("audio."), [this](const FString& Name, float Value)
	{
		Mixer->SetTune(TCHAR_TO_UTF8(*Name), Value);
	});
}

// ------------------------------------------------------------------------------------------------ the land as the ear knows it

void AWbAudio::BuildMap()
{
	const AWbTerrain* Terrain = AWbTerrain::Get(this);
	if (!Terrain) { return; }
	const FWbMapData& Map = Terrain->GetLand().GetMap();
	GridW = Map.W; GridH = Map.H;
	const int32 N = GridW * GridH;
	Water.Init(0, N); Trees.Init(0, N); Village.Init(0, N); Open.Init(0, N); Hard.Init(0, N);
	WaterPoints.Reset(); WaterCells.Reset(); Weirs.Reset(); WeirPieces.Reset(); Smithies.Reset(); Churches.Reset();
	auto Add = [&](TArray<uint8>& Grid, int32 X, int32 Y, int32 Amount)
	{
		if (!Map.HasTile(X, Y)) { return; }
		uint8& C = Grid[Map.TileIndex(X, Y)];
		C = uint8(FMath::Min(255, int32(C) + Amount));
	};
	for (int32 Y = 0; Y < GridH; ++Y)
	{
		for (int32 X = 0; X < GridW; ++X)
		{
			const int32 I = Map.TileIndex(X, Y);
			const EWbGround G = EWbGround(Map.Ground[I]);
			if (Map.WaterLevel[I] != FWbMapData::NoWater)
			{
				Water[I] = 255;
				WaterCells.FindOrAdd(FIntPoint(X / 32, Y / 32)).Add(WaterPoints.Num());
				WaterPoints.Add(FVector((X + 0.5) * 8.0, (Y + 0.5) * 8.0, double(Map.WaterLevel[I]) - Map.WaterDrop));
			}
			if (G == EWbGround::ForestFloor) { Trees[I] = 200; }
			if (G == EWbGround::Meadow || G == EWbGround::Pasture || (G >= EWbGround::FieldCereal && G <= EWbGround::FieldPloughed)) { Open[I] = 255; }
			if (G == EWbGround::RoadCobble || G == EWbGround::Paving || G == EWbGround::Gravel) { Hard[I] = 255; }
		}
	}
	TMap<FString, int32> Kinds;
	for (const FWbMapObject& O : Map.Objects)
	{
		const FString Id = O.Asset.ToString();
		FString Prefix;
		Id.Split(TEXT("_"), &Prefix, nullptr);
		Kinds.FindOrAdd(Prefix.IsEmpty() ? Id : Prefix)++;
		const int32 X = FMath::FloorToInt32(O.Pos.X / 8.0), Y = FMath::FloorToInt32(O.Pos.Y / 8.0);
		if (Id.StartsWith(TEXT("tree")) || Id.StartsWith(TEXT("bush")) || Id.StartsWith(TEXT("hedge")) || Id.StartsWith(TEXT("shrub")))
		{
			Add(Trees, X, Y, 70);
		}
		else if (Id.StartsWith(TEXT("weir")))
		{
			// A weir is placed in pieces: one fall is one sound, from the middle of its pieces.
			const FVector P(O.Pos.X, O.Pos.Y, Terrain->HeightAt(O.Pos.X, O.Pos.Y));
			bool bJoined = false;
			for (int32 w = 0; w < Weirs.Num() && !bJoined; ++w)
			{
				if (FVector::Dist2D(Weirs[w] / FMath::Max(1.0, WeirPieces[w]), P) < 40.0) { Weirs[w] += P; WeirPieces[w] += 1.0; bJoined = true; }
			}
			if (!bJoined) { Weirs.Add(P); WeirPieces.Add(1.0); }
		}
		else if (Id.StartsWith(TEXT("house")) || Id.StartsWith(TEXT("cottage")) || Id.StartsWith(TEXT("shop")) || Id.StartsWith(TEXT("inn")) || Id.StartsWith(TEXT("pub"))
			|| Id.StartsWith(TEXT("church")) || Id.StartsWith(TEXT("smithy")) || Id.StartsWith(TEXT("terrace")) || Id.StartsWith(TEXT("market")) || Id.StartsWith(TEXT("stall"))
			|| Id.StartsWith(TEXT("building")) || Id.StartsWith(TEXT("school")) || Id.StartsWith(TEXT("chapel")) || Id.StartsWith(TEXT("farmhouse")) || Id.StartsWith(TEXT("barn")))
		{
			for (int32 Dy = -1; Dy <= 1; ++Dy) { for (int32 Dx = -1; Dx <= 1; ++Dx) { Add(Village, X + Dx, Y + Dy, (Dx == 0 && Dy == 0) ? 120 : 45); } }
			if (Id.StartsWith(TEXT("smithy"))) { Smithies.Add(FVector(O.Pos.X, O.Pos.Y, Terrain->HeightAt(O.Pos.X, O.Pos.Y))); }
			if (Id.StartsWith(TEXT("church"))) { Churches.Add(FVector(O.Pos.X, O.Pos.Y, Terrain->HeightAt(O.Pos.X, O.Pos.Y) + 18.0)); }
		}
	}
	for (int32 w = 0; w < Weirs.Num(); ++w) { Weirs[w] /= FMath::Max(1.0, WeirPieces[w]); }
	FString Seen;
	for (const auto& K : Kinds) { Seen += FString::Printf(TEXT(" %s x%d"), *K.Key, K.Value); }
	UE_LOG(LogWb, Display, TEXT("LogWb: audio: map %dx%d: %d water tiles, %d weirs, %d smithies; objects:%s"), GridW, GridH, WaterPoints.Num(), Weirs.Num(), Smithies.Num(), *Seen);
	bMapBuilt = true;
}

void AWbAudio::BuildDecks()
{
	AWbRailWorld* Rail = AWbRailWorld::Get(this);
	const wb::present::TrackGeometry* Geo = Rail ? Rail->GetTrackGeometry() : nullptr;
	if (!Geo) { return; }
	if (Rail->GetTrackRevision() == DeckRevision) { return; }
	DeckRevision = Rail->GetTrackRevision();
	Decks.Reset();
	const FWbSite Site = FWbSite::Of(AWbTerrain::Get(this), WbRail::Origin());
	const FVector Origin = WbRail::Origin();
	for (const wb::present::StructureRun& Run : Geo->structures)
	{
		const bool bEW = Run.axis == wb::kAxisEW;
		const FVector2D Along = bEW ? FVector2D(1, 0) : FVector2D(0, 1);
		const FVector2D Start = bEW ? FVector2D(Run.x * 8.0, (Run.y + 0.5) * 8.0) : FVector2D((Run.x + 0.5) * 8.0, Run.y * 8.0);
		FDeckRun D;
		D.A = Start + FVector2D(Origin.X, Origin.Y);
		D.B = D.A + Along * (Run.tiles * 8.0);
		D.Z = double(Run.level) + Origin.Z;
		D.Length = Run.tiles * 8.0;
		if (Run.layer == wb::kLayerTunnel) { D.Kind = uint8(wba::Deck::Tunnel); }
		else
		{
			const FWbBridgePlan Plan = WbBridge::Plan(Run, Site);
			const FString Kit = Plan.Kit ? Plan.Kit->Name.ToString() : FString();
			D.Kind = uint8(Kit.Contains(TEXT("girder")) ? wba::Deck::Girder : wba::Deck::Stone);
			UE_LOG(LogWb, Display, TEXT("LogWb: audio: %s bridge of %.0f m (%s)"), D.Kind == uint8(wba::Deck::Girder) ? TEXT("girder") : TEXT("stone"), D.Length, *Kit);
		}
		Decks.Add(D);
	}
}

uint8 AWbAudio::DeckAt(const FVector& P) const
{
	for (const FDeckRun& D : Decks)
	{
		const FVector2D Ab = D.B - D.A;
		const double L2 = FMath::Max(Ab.SizeSquared(), 1e-6);
		const FVector2D Q2(P.X, P.Y);
		const double U = FVector2D::DotProduct(Q2 - D.A, Ab) / L2;
		if (U < 0.0 || U > 1.0) { continue; }
		const double Off = (Q2 - (D.A + Ab * U)).Size();
		if (Off > 4.5) { continue; }
		if (D.Kind != uint8(wba::Deck::Tunnel) && FMath::Abs(P.Z - D.Z) > 3.5) { continue; }
		return D.Kind;
	}
	return uint8(wba::Deck::Ground);
}

// ------------------------------------------------------------------------------------------------ every frame

void AWbAudio::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	WB_SCOPE(Audio);
	if (!bReady || !Mixer) { return; }
	const double Dt = bOffline ? 1.0 / double(OfflineFps) : double(DeltaTime);
	Clock += Dt;
	if (!bMapBuilt) { WB_SCOPE(AudioMap); BuildMap(); }
	{ WB_SCOPE(AudioDecks); BuildDecks(); }
	if (Clock - TuneClock > 0.5) { TuneClock = Clock; ReadTune(); }

	Mixer->Begin();
	FVector Ear, Look;
	double Height = 0.0;
	{ WB_SCOPE(AudioListen); Listen(Dt, Ear, Look, Height); }
	{ WB_SCOPE(AudioTrains); Trains(Ear, Dt); }
	{ WB_SCOPE(AudioBeds); Beds(Ear, Look, Height); }
	{ WB_SCOPE(AudioLife); Life(Ear, Look, Height, Dt); }
	Interface(Dt);
	Building();
	{ WB_SCOPE(AudioCommit); Mixer->Commit(); }

	if (bOffline)
	{
		// One frame of game time, one frame of sound; only the frames the capture records are kept.
		OfflineCarry += double(wba::kRate) / double(OfflineFps);
		const int32 Frames = int32(OfflineCarry);
		OfflineCarry -= Frames;
		OfflineBuffer.SetNumUninitialized(Frames * 2);
		StemFx.SetNumUninitialized(Frames * 2);
		StemAmb.SetNumUninitialized(Frames * 2);
		Mixer->RenderStems(OfflineBuffer.GetData(), StemFx.GetData(), StemAmb.GetData(), Frames);
		bool bRecorded = false;
		for (TActorIterator<AWbCapture> It(GetWorld()); It; ++It) { bRecorded = bRecorded || It->RecordsThisFrame(); }
		if (bRecorded)
		{
			WriteWav(OfflineBuffer.GetData(), Frames);
			if (StemFile.Num() == 2)
			{
				StemFile[0]->Write(reinterpret_cast<const uint8*>(StemFx.GetData()), int64(Frames) * 8);
				StemFile[1]->Write(reinterpret_cast<const uint8*>(StemAmb.GetData()), int64(Frames) * 8);
			}
		}
	}
	else if (Wav && Out && Out->bTap)
	{
		TArray<float> Taken;
		{
			FScopeLock Guard(&Out->Lock);
			Taken = MoveTemp(Out->Tap);
			Out->Tap.Reset();
		}
		WriteWav(Taken.GetData(), Taken.Num() / 2);
	}

	if (Clock - LogClock > 10.0)
	{
		LogClock = Clock;
		const wba::Engine::Stats S = Mixer->TakeStats();
		UE_LOG(LogWb, Display, TEXT("LogWb: audio: %d voices, %d loops, %d trains; peak %.2f, limiter %.2f, bend %.1f %%; ear %.0f m above the ground; %s; %.0f s rendered%s"),
			S.voices, S.loops, S.trains, S.peak, S.minLimiterGain, S.maxBend * 100.0f, Height, *BedLog, S.renderedSeconds, Out ? *FString::Printf(TEXT(", device pulls %d"), Out->Pulls) : TEXT(""));
	}
}

void AWbAudio::Listen(double Dt, FVector& OutEar, FVector& OutLook, double& OutHeight)
{
	const FWbTune& T = FWbTune::Get();
	wba::Listener L;
	AWbCameraPawn* Cam = AWbCameraPawn::Get(this);
	FWbCamPose P = Cam ? Cam->GetPose() : AWbCameraPawn::DefaultPose();
	FVector LookAt(P.Look.X, P.Look.Y, P.LookZ);
	if (P.LookZ == TNumericLimits<double>::Lowest()) { LookAt.Z = AWbCameraPawn::GroundHeight(P.Look.X, P.Look.Y); }
	const FVector Dir = Wb::ToMap(Wb::DirFromBearing(P.Bearing, -P.Pitch) * Wb::CmPerM).GetSafeNormal();
	// The ear: on the line from the look-at point back to the lens, a share of the way. Far out it hears the
	// valley; close in, the village. (A real microphone at the lens would hear nothing 900 m below it.)
	const double Back = FMath::Clamp(P.Dist * double(T.F(TEXT("audio.ear_share"), 0.3f)), double(T.F(TEXT("audio.ear_min"), 6.0f)), double(T.F(TEXT("audio.ear_max"), 320.0f)));
	FVector Ear = LookAt - Dir * Back;
	const double Ground = AWbCameraPawn::GroundHeight(Ear.X, Ear.Y);
	Ear.Z = FMath::Max(Ear.Z, Ground + 1.7);
	FVector Fwd(Dir.X, Dir.Y, 0.0);
	Fwd = Fwd.GetSafeNormal(1e-6, FVector(0, 1, 0));
	L.pos = V(Ear);
	L.fwd = V(Fwd);
	L.right = wba::V3(Fwd.Y, -Fwd.X, 0.0);
	const FVector Vel = (bHaveEar && Dt > 1e-6 && FVector::Dist(Ear, LastEar) < 40.0) ? (Ear - LastEar) / Dt : FVector::ZeroVector;
	L.vel = V(Vel);
	LastEar = Ear;
	bHaveEar = true;
	Mixer->SetListener(L);
	OutEar = Ear;
	OutLook = LookAt;
	OutHeight = Ear.Z - Ground;
}

void AWbAudio::Trains(const FVector& Ear, double Dt)
{
	AWbRailWorld* Rail = AWbRailWorld::Get(this);
	if (!Rail) { return; }
	const FWbTrainRender& Render = Rail->GetTrainRender();
	const TArray<FWbTrainState>& States = Render.GetTrains();
	const TArray<FWbRailFrame>& Bodies = Render.GetBodies();
	const FVector Origin = WbRail::Origin();
	struct FNear { int32 Index; double Dist; };
	TArray<FNear> Near;
	for (int32 i = 0; i < States.Num(); ++i)
	{
		const FWbTrainState& S = States[i];
		if (S.NumVehicles <= 0 || !Bodies.IsValidIndex(S.FirstVehicle)) { continue; }
		const double D = FVector::Dist(Bodies[S.FirstVehicle].O + Origin, Ear);
		if (D < 3200.0) { Near.Add({ i, D }); }
	}
	Near.Sort([](const FNear& A, const FNear& B) { return A.Dist < B.Dist; });
	for (int32 n = 0; n < Near.Num() && n < 5; ++n)
	{
		const FWbTrainState& S = States[Near[n].Index];
		const int32 First = S.FirstVehicle, Last = FMath::Min(S.FirstVehicle + S.NumVehicles, Bodies.Num()) - 1;
		const FWbRailFrame& Loco = Bodies[First];
		// The way it travels: from its second vehicle to its first (an engine running tender first faces backwards).
		FVector Fwd = -Loco.Y;
		if (Last > First && FVector::DistSquared(Bodies[First].O, Bodies[First + 1].O) > 1.0) { Fwd = (Bodies[First].O - Bodies[First + 1].O).GetSafeNormal(); }
		const FWbRailAssetDef& Def = WbRail::Asset(S.LocoAsset);
		const double LocoHalf = Def.bValid && Def.Length > 1.0 ? Def.Length * 0.5 : 5.5;
		wba::TrainIn In;
		In.id = S.Id;
		const FVector Head = Loco.O + Origin + Fwd * LocoHalf;
		In.head = V(Head);
		In.loco = V(Loco.O + Origin + Fwd * (LocoHalf * 0.45));
		In.dir = V(Fwd.GetSafeNormal());
		In.speed = FMath::Max(0.0, S.Speed);
		In.accel = S.Accel;
		In.rolled = S.Rolled;
		In.driverRadius = S.DriverRadius;
		In.state = wba::TrainState(S.State);
		const FString LocoName = S.LocoAsset.ToString();
		In.traction = LocoName.Contains(TEXT("maglev")) ? 3 : LocoName.Contains(TEXT("electric")) ? 2 : LocoName.Contains(TEXT("diesel")) ? 1 : 0;
		In.steam = In.traction == 0;
		// Where every axle, coupling and door is: the vehicles' half lengths follow from the spacing of their centres.
		double Behind = LocoHalf, Half = LocoHalf;
		FVector Tail = Head;
		for (int32 v = First; v <= Last; ++v)
		{
			const FWbRailFrame& B = Bodies[v];
			if (v > First)
			{
				const double Gap = FVector::Dist(Bodies[v - 1].O, B.O);
				const double NextHalf = FMath::Clamp(Gap - Half, 2.5, 12.0);
				In.couplings.push_back(float(Behind + Half));
				Behind += Half + NextHalf;
				Half = NextHalf;
			}
			const int32 Index = v - First;
			if (Index == 0) { for (double A : { 0.55, 0.2, -0.15, -0.5 }) { In.axles.push_back(float(Behind - A * Half)); } }
			else if (Index == 1 && In.steam) { for (double A : { 0.5, 0.0, -0.5 }) { In.axles.push_back(float(Behind - A * Half)); } }
			else
			{
				const double Pivot = FMath::Max(Half - 2.3, 1.0);
				for (double A : { Pivot + 1.2, Pivot - 1.2, -Pivot + 1.2, -Pivot - 1.2 }) { In.axles.push_back(float(Behind - A)); }
				for (double D : { 0.75, 0.3, -0.3, -0.75 }) { In.doors.push_back(float(Behind - D * Half)); }
			}
			const FVector Back = v > First ? (B.O - Bodies[v - 1].O).GetSafeNormal() : -Fwd;
			Tail = B.O + Origin + Back * Half;
		}
		In.tail = V(Tail);
		const FVector Mid = (Head + Tail) * 0.5;
		In.deckLoco = wba::Deck(DeckAt(Loco.O + Origin));
		In.deckTrain = wba::Deck(DeckAt(Bodies[(First + Last) / 2].O + Origin));
		(void)Mid;
		Mixer->SetTrain(In);

		// A whistle before a long bridge: the driver warns whoever may be on it.
		if (In.speed > 6.0 && In.deckLoco == wba::Deck::Ground)
		{
			const double* Last_ = ViaductWhistled.Find(S.Id);
			if (!Last_ || Clock - *Last_ > 45.0)
			{
				for (const FDeckRun& D : Decks)
				{
					if (D.Kind == uint8(wba::Deck::Tunnel) || D.Length < 24.0) { continue; }
					for (const FVector2D& End : { D.A, D.B })
					{
						const FVector Rel = FVector(End.X, End.Y, D.Z) - Head;
						const double Ahead = FVector::DotProduct(Rel, Fwd);
						const double Side = (Rel - Fwd * Ahead).Size2D();
						if (Ahead > 70.0 && Ahead < 200.0 && Side < 14.0)
						{
							ViaductWhistled.Add(S.Id, Clock);
							Mixer->Cue(S.Id, wba::TrainCue::Whistle);
							Rail->WhistleFx(S.Id);
							break;
						}
					}
					if (ViaductWhistled.Contains(S.Id) && ViaductWhistled[S.Id] == Clock) { break; }
				}
			}
		}
	}
	(void)Dt;
}

void AWbAudio::Beds(const FVector& Ear, const FVector& Look, double Height)
{
	const FWbTune& T = FWbTune::Get();
	const float H = float(Height);
	// What lies around the look-at point, wider the higher the ear.
	float W = 0, Tr = 0, Vi = 0, Op = 0;
	if (bMapBuilt && GridW > 0)
	{
		const double R = 30.0 + 0.8 * Height;
		int32 Count = 0;
		for (int32 j = -3; j <= 3; ++j)
		{
			for (int32 i = -3; i <= 3; ++i)
			{
				if (i * i + j * j > 10) { continue; }
				const double X = Look.X + i * R / 3.0, Y = Look.Y + j * R / 3.0;
				const int32 Tx = FMath::FloorToInt32(X / 8.0), Ty = FMath::FloorToInt32(Y / 8.0);
				++Count;
				if (Tx < 0 || Ty < 0 || Tx >= GridW || Ty >= GridH) { Op += 0.5f; continue; }
				const int32 I = Ty * GridW + Tx;
				W += Water[I] / 255.0f; Tr += Trees[I] / 255.0f; Vi += Village[I] / 255.0f; Op += Open[I] / 255.0f;
			}
		}
		if (Count > 0) { W /= Count; Tr /= Count; Vi /= Count; Op /= Count; }
	}
	Vi = FMath::Clamp(Vi * 2.2f, 0.0f, 1.0f);
	Tr = FMath::Clamp(Tr * 1.8f, 0.0f, 1.0f);
	const float High = Smooth01(25.0f, 300.0f, H);
	BedLog = FString::Printf(TEXT("around: water %.2f trees %.2f village %.2f open %.2f"), W, Tr, Vi, Op);

	wba::LoopIn Wind;
	Wind.clip = "synth:wind";
	Wind.gain = T.F(TEXT("audio.wind"), 1.0f) * (0.012f + 0.018f * High);
	Wind.width = 1.0f;
	Wind.attack = 2.0f;
	Mixer->SetLoop(Key(KWind, 0), Wind);
	wba::LoopIn Air;
	Air.clip = "world/wind_loop";
	Air.gain = T.F(TEXT("audio.wind"), 1.0f) * (0.04f + 0.09f * High);
	Air.width = 1.0f;
	Air.attack = 2.0f;
	Mixer->SetLoop(Key(KWind, 1), Air);

	wba::LoopIn Birds;
	Birds.clip = "world/country_day_loop";
	Birds.gain = T.F(TEXT("audio.birds"), 1.0f) * 0.28f * (0.5f + 0.5f * FMath::Clamp(Tr + Op * 0.6f, 0.0f, 1.0f)) * (1.0f - 0.68f * High) * (1.0f - 0.35f * Vi);
	Birds.width = 1.0f;
	Birds.lowpass = 9000.0f + 9000.0f * (1.0f - High);
	Mixer->SetLoop(Key(KBirds, 0), Birds);

	wba::LoopIn Leaves;
	Leaves.clip = "world/leaves_loop";
	// The leaves' recording has one gust in its cycle: a slow wander over it keeps the cycle from being heard.
	Leaves.gain = T.F(TEXT("audio.leaves"), 1.0f) * 0.17f * Tr * (1.0f - 0.7f * High) * (0.75f + 0.25f * FMath::PerlinNoise1D(float(Clock) * 0.043f + 3.1f));
	Leaves.width = 1.0f;
	Mixer->SetLoop(Key(KLeaves, 0), Leaves);

	wba::LoopIn Lark;
	Lark.clip = "world/skylark_loop";
	Lark.gain = T.F(TEXT("audio.lark"), 1.0f) * 0.09f * FMath::Clamp(Op * 1.4f - Vi, 0.0f, 1.0f) * Smooth01(8.0f, 60.0f, H) * (1.0f - 0.6f * Smooth01(150.0f, 400.0f, H));
	Lark.width = 0.7f;
	Lark.lowpass = 6500.0f;    // one close bird in the recording: it sings high up and far off
	Lark.send = 0.5f;
	Mixer->SetLoop(Key(KLark, 0), Lark);

	wba::LoopIn Murmur;
	Murmur.clip = "world/village_loop";
	Murmur.gain = T.F(TEXT("audio.village"), 1.0f) * 0.22f * Vi * (1.0f - 0.72f * Smooth01(20.0f, 260.0f, H));
	Murmur.width = 0.8f;
	Murmur.lowpass = 1800.0f + 1400.0f * (1.0f - High);   // a crowd far enough off that no word comes through
	Mixer->SetLoop(Key(KVillage, 0), Murmur);

	// The church tower's clock strikes now and then (game time: never while paused), heard over the village.
	{
		const FWbSimBridge* Bridge = AWbGameMode::GetSim(this);
		const double Rate = Bridge ? FMath::Min(Bridge->GetSpeed(), 4.0) : 1.0;
		GameClock += FMath::Max(0.0, Clock - LastBedClock) * Rate;
		LastBedClock = Clock;
		if (BellClock <= 0.0) { BellClock = GameClock + 60.0 + Rand() * 120.0; }
		if (GameClock >= BellClock && Churches.Num() > 0)
		{
			BellClock = GameClock + 240.0 + Rand() * 180.0;
			if (FVector::Dist(Churches[0], Ear) < 700.0)
			{
				wba::ShotIn Bell;
				Bell.group = "world/bell_hour";
				Bell.bus = wba::Bus::Ambience;
				Bell.pos = V(Churches[0]);
				Bell.gain = T.F(TEXT("audio.bell"), 1.0f) * 0.4f;
				Bell.ref = 40.0f;
				Bell.pitchJitter = 0.0f;
				Bell.gainJitter = 0.0f;
				Bell.lowpass = 7000.0f;
				Bell.send = 0.6f;
				Bell.maxDist = 900.0f;
				Mixer->Shot(Bell);
			}
		}
	}
	// Running water from its nearest point, the weirs from where they are.
	const FVector* Nearest = nullptr;
	double Best = 450.0 * 450.0;
	{
		// perf-cpu: only the cells (256 m) within the 450 m it is heard from
		const int32 CX0 = FMath::FloorToInt32((Ear.X - 450.0) / 256.0), CX1 = FMath::FloorToInt32((Ear.X + 450.0) / 256.0);
		const int32 CY0 = FMath::FloorToInt32((Ear.Y - 450.0) / 256.0), CY1 = FMath::FloorToInt32((Ear.Y + 450.0) / 256.0);
		for (int32 CY = CY0; CY <= CY1; ++CY)
		{
			for (int32 CX = CX0; CX <= CX1; ++CX)
			{
				const TArray<int32>* Cell = WaterCells.Find(FIntPoint(CX, CY));
				if (!Cell) { continue; }
				for (const int32 K : *Cell)
				{
					const double D2 = FVector::DistSquared(WaterPoints[K], Ear);
					if (D2 < Best) { Best = D2; Nearest = &WaterPoints[K]; }
				}
			}
		}
	}
	if (Nearest)
	{
		wba::LoopIn Brook;
		Brook.clip = "world/stream_loop";
		Brook.bus = wba::Bus::Ambience;
		Brook.positional = true;
		Brook.pos = V(*Nearest);
		Brook.gain = T.F(TEXT("audio.stream"), 1.0f) * 0.75f;
		Brook.ref = 9.0f;
		Brook.width = 0.8f;
		Brook.maxDist = 450.0f;
		Brook.attack = 0.8f;
		Mixer->SetLoop(Key(KStream, 0), Brook);
	}
	for (int32 i = 0; i < Weirs.Num(); ++i)
	{
		if (FVector::Dist(Weirs[i], Ear) > 900.0) { continue; }
		wba::LoopIn Weir;
		Weir.clip = "world/weir_loop";
		Weir.positional = true;
		Weir.pos = V(Weirs[i]);
		Weir.gain = T.F(TEXT("audio.weir"), 1.0f) * 0.9f;
		Weir.ref = 20.0f;
		Weir.width = 0.6f;
		Weir.maxDist = 900.0f;
		Weir.send = 0.3f;
		Mixer->SetLoop(Key(KWeir, uint32(i)), Weir);
	}
}

void AWbAudio::Life(const FVector& Ear, const FVector& Look, double Height, double Dt)
{
	AWbLife* LifeActor = AWbLife::Get(this);
	if (!LifeActor || Height > 420.0) { return; }
	// Paused, the life stands still: nobody calls, walks or hammers (the beds go on, behind the muffle).
	if (const FWbSimBridge* Bridge = AWbGameMode::GetSim(this); Bridge && Bridge->GetSpeed() <= 0.0) { return; }
	const FWbTune& T = FWbTune::Get();
	TArray<FWbLifeSound> Sources;
	LifeActor->GetSoundSources(FVector2D(Look.X, Look.Y), 140.0 + Height * 0.8, Sources);
	const float Near = 1.0f - Smooth01(40.0f, 220.0f, float(Height));     // how much of the small sounds carry up
	const AWbTerrain* Terrain = AWbTerrain::Get(this);
	auto HardAt = [&](const FVector& P)
	{
		const int32 Tx = FMath::FloorToInt32(P.X / 8.0), Ty = FMath::FloorToInt32(P.Y / 8.0);
		return Tx >= 0 && Ty >= 0 && Tx < GridW && Ty < GridH && Hard[Ty * GridW + Tx] > 128;
	};
	auto Shot = [&](const char* Group, const FVector& At, float Gain, float Ref, float Lowpass = 0.0f, float Delay = 0.0f, wba::Bus Bus = wba::Bus::Ambience)
	{
		wba::ShotIn S;
		S.group = Group;
		S.bus = Bus;
		S.pos = V(At + FVector(0, 0, 1.0));
		S.gain = Gain;
		S.ref = Ref;
		S.lowpass = Lowpass;
		S.delay = Delay;
		S.send = 0.25f;
		Mixer->Shot(S);
	};
	// Nearest first: only the closest few of each kind are heard in detail.
	Sources.Sort([&](const FWbLifeSound& A, const FWbLifeSound& B) { return FVector::DistSquared(A.Pos, Ear) < FVector::DistSquared(B.Pos, Ear); });
	int32 Steps = 0, Talks = 0, Carts = 0;
	FVector Crowd = FVector::ZeroVector;
	int32 CrowdCount = 0;
	bool bHens = false, bSmith = false;
	FVector SmithAt = FVector::ZeroVector;
	TArray<const FWbLifeSound*> Animals[6];
	const bool bTrainNear = [&]()
	{
		const AWbRailWorld* Rail = AWbRailWorld::Get(this);
		if (!Rail) { return false; }
		for (const FWbTrainState& S : Rail->GetTrainRender().GetTrains()) { if (S.Speed > 4.0) { return true; } }
		return false;
	}();
	for (const FWbLifeSound& S : Sources)
	{
		const double D = FVector::Dist(S.Pos, Ear);
		switch (S.What)
		{
		case EWbLifeSound::Walk:
			if (Steps < 5 && D < 70.0 && Near > 0.05f)
			{
				++Steps;
				FWalker& Wk = Walkers.FindOrAdd(S.Key);
				Wk.LastSeen = Clock;
				// A step every 0.7 m or so, left and right.
				const double Before = Wk.Phase;
				Wk.Phase += Dt * FMath::Max(0.2, double(S.Speed)) / 0.72;
				if (FMath::FloorToDouble(Wk.Phase) > FMath::FloorToDouble(Before))
				{
					Shot(HardAt(S.Pos) ? "world/step_cobble_" : "world/step_dirt_", S.Pos - FVector(0, 0, 0.9), T.F(TEXT("audio.steps"), 1.0f) * 0.4f * Near, 2.5f, 7000.0f);
				}
			}
			break;
		case EWbLifeSound::Stand:
			if (D < 120.0) { Crowd += S.Pos; ++CrowdCount; }
			break;
		case EWbLifeSound::Talk:
			if (D < 120.0) { Crowd += S.Pos; ++CrowdCount; }
			if (Talks < 3 && D < 90.0 && Near > 0.05f) { ++Talks; }
			if (Talks > 0 && Talks <= 3 && Clock > TalkClock)
			{
				TalkClock = Clock + 1.6 + Rand() * 3.5;
				Shot("world/chatter_", S.Pos + FVector(0, 0, 0.6), T.F(TEXT("audio.voices"), 1.0f) * 0.35f * Near, 3.0f, 3200.0f);
			}
			break;
		case EWbLifeSound::Smith:
			if (!bSmith && D < 220.0) { bSmith = true; SmithAt = S.Pos; }
			break;
		case EWbLifeSound::Cattle: Animals[0].Add(&S); break;
		case EWbLifeSound::Sheep: Animals[1].Add(&S); break;
		case EWbLifeSound::Horse: Animals[2].Add(&S); break;
		case EWbLifeSound::Dog:
			Animals[3].Add(&S);
			// A dog barks at a train going by.
			if (bTrainNear && D < 260.0)
			{
				const double* LastBark = DogTrain.Find(S.Key);
				if (!LastBark || Clock - *LastBark > 40.0)
				{
					DogTrain.Add(S.Key, Clock);
					if (Rand() < 0.5f)
					{
						for (int32 k = 0; k < 2 + int32(Rand() * 3.0f); ++k) { Shot("world/dog_", S.Pos, 0.55f, 6.0f, 0.0f, 0.4f + k * (0.45f + Rand() * 0.3f)); }
					}
				}
			}
			break;
		case EWbLifeSound::Duck: Animals[4].Add(&S); break;
		case EWbLifeSound::Hen:
			if (!bHens && D < 160.0)
			{
				bHens = true;
				wba::LoopIn Hens;
				Hens.clip = "world/hens_loop";
				Hens.positional = true;
				Hens.pos = V(S.Pos + FVector(0, 0, 0.3));
				Hens.gain = 0.5f;
				Hens.ref = 5.0f;
				Hens.maxDist = 200.0f;
				Hens.width = 0.5f;
				Mixer->SetLoop(Key(KHens, 0), Hens);
			}
			break;
		case EWbLifeSound::Flock:
		{
			float& Was = FlockScare.FindOrAdd(S.Key);
			if (S.Scare > 0.5f && Was <= 0.5f && D < 300.0) { Shot("world/wings_", S.Pos, 0.6f, 12.0f, 0.0f, 0.0f); }
			Was = S.Scare;
			break;
		}
		case EWbLifeSound::Cart:
		{
			FCartState& C = CartStates.FindOrAdd(S.Key);
			const double Moved = S.Rolled - C.Rolled;
			C.Speed = (C.LastSeen > 0.0 && Dt > 1e-6 && FMath::Abs(Moved) < 5.0) ? FMath::Lerp(C.Speed, FMath::Abs(Moved) / Dt, 0.2) : 0.0;
			C.Rolled = S.Rolled;
			C.LastSeen = Clock;
			if (Carts < 3 && D < 200.0 && C.Speed > 0.2)
			{
				++Carts;
				wba::LoopIn Wheels;
				Wheels.clip = "world/cart_loop";
				Wheels.bus = wba::Bus::Ambience;
				Wheels.positional = true;
				Wheels.pos = V(S.Pos + FVector(0, 0, 0.5));
				Wheels.gain = 0.6f * FMath::Clamp(float(C.Speed) / 1.2f, 0.0f, 1.0f);
				Wheels.rate = FMath::Clamp(float(C.Speed) / 1.3f, 0.75f, 1.3f);
				Wheels.ref = 5.0f;
				Wheels.maxDist = 220.0f;
				Wheels.attack = 0.4f;
				Wheels.release = 0.6f;
				Mixer->SetLoop(Key(KCart, S.Key), Wheels);
				wba::LoopIn Hooves = Wheels;
				Hooves.clip = "world/hooves_loop";
				Hooves.gain = 0.55f * FMath::Clamp(float(C.Speed) / 1.2f, 0.0f, 1.0f);
				Mixer->SetLoop(Key(KHooves, S.Key), Hooves);
			}
			break;
		}
		default: break;
		}
	}
	// Where people stand about in numbers (a platform, the market) they murmur.
	if (CrowdCount >= 4 && Near > 0.05f)
	{
		wba::LoopIn Murmur;
		Murmur.clip = "world/village_loop";
		Murmur.positional = true;
		Murmur.pos = V(Crowd / double(CrowdCount) + FVector(0, 0, 1.5));
		Murmur.gain = T.F(TEXT("audio.crowd"), 1.0f) * 0.35f * FMath::Min(1.0f, FMath::Sqrt(float(CrowdCount) / 12.0f)) * Near;
		Murmur.ref = 8.0f;
		Murmur.width = 0.9f;
		Murmur.maxDist = 220.0f;
		Murmur.lowpass = 2400.0f;
		Murmur.attack = 2.0f;
		Murmur.release = 2.0f;
		Mixer->SetLoop(Key(KCows, 1), Murmur);
	}
	// The smithy: a few blows, a pause, a few more.
	if (bSmith && Clock > AnvilClock)
	{
		if (AnvilLeft <= 0) { AnvilLeft = 2 + int32(Rand() * 4.0f); AnvilClock = Clock + 1.5 + Rand() * 3.0; }
		else
		{
			--AnvilLeft;
			// Full blows and light taps between them, never twice the same.
			const bool bTap = Rand() < 0.35f;
			wba::ShotIn Blow;
			Blow.group = "world/anvil_";
			Blow.bus = wba::Bus::Ambience;
			Blow.pos = V(SmithAt + FVector(0, 0, 1.0));
			Blow.gain = T.F(TEXT("audio.anvil"), 1.0f) * 0.55f * FMath::Max(Near, 0.25f) * (bTap ? 0.3f : 1.0f);
			Blow.pitch = bTap ? 1.06f : 1.0f;
			Blow.pitchJitter = 0.05f;
			Blow.gainJitter = 0.3f;
			Blow.ref = 5.0f;
			Blow.send = 0.3f;
			Mixer->Shot(Blow);
			AnvilClock = Clock + 0.42 + Rand() * 0.25;
		}
	}
	// Now and then one of a kind calls: the nearer ones more often.
	static const char* Calls[6] = { "world/moo_", "world/sheep_", "world/horse_", "world/dog_", "world/duck_", nullptr };
	static const float Every[6] = { 16.0f, 11.0f, 45.0f, 30.0f, 9.0f, 0.0f };
	static const float Gains[6] = { 0.7f, 0.5f, 0.55f, 0.5f, 0.45f, 0.0f };
	static const float Refs[6] = { 12.0f, 6.0f, 8.0f, 6.0f, 4.0f, 0.0f };
	for (int32 k = 0; k < 5; ++k)
	{
		if (Animals[k].Num() == 0 || !Calls[k]) { continue; }
		const float Rate = float(Dt) / Every[k] * FMath::Min(3.0f, 0.6f + 0.4f * FMath::Sqrt(float(Animals[k].Num())));
		if (Rand() < Rate)
		{
			const int32 Pick = FMath::Min(Animals[k].Num() - 1, int32(Rand() * Rand() * Animals[k].Num()));
			Shot(Calls[k], Animals[k][Pick]->Pos + FVector(0, 0, 0.4), T.F(TEXT("audio.animals"), 1.0f) * Gains[k], Refs[k]);
		}
	}
	// Forget whoever has gone.
	for (auto It = Walkers.CreateIterator(); It; ++It) { if (Clock - It->Value.LastSeen > 5.0) { It.RemoveCurrent(); } }
	for (auto It = CartStates.CreateIterator(); It; ++It) { if (Clock - It->Value.LastSeen > 5.0) { It.RemoveCurrent(); } }
	(void)Terrain;
}

void AWbAudio::Interface(double Dt)
{
	FQueue& S = Q();
	// The settings (the interface's sliders), else the tune file.
	const FWbTune& T = FWbTune::Get();
	static const TCHAR* Names[5] = { TEXT("audio.master"), TEXT("audio.effects"), TEXT("audio.ambience"), TEXT("audio.interface"), TEXT("audio.music") };
	float Vol[5];
	for (int32 i = 0; i < 5; ++i) { Vol[i] = S.bVolumeSet[i] ? S.Volume[i] : T.F(Names[i], 1.0f); }
	// The settings' sliders are linear 0..1; the ear hears in decibels: a slider at half is about -12 dB.
	auto Curve = [](float X) { return X <= 0.0f ? 0.0f : FMath::Pow(X, 2.0f); };
	Mixer->SetMaster(Curve(Vol[0]) * T.F(TEXT("audio.trim"), 2.0f));
	Mixer->SetBus(wba::Bus::Effects, Curve(Vol[1]));
	Mixer->SetBus(wba::Bus::Ambience, Curve(Vol[2]));
	Mixer->SetBus(wba::Bus::Ui, Curve(Vol[3]));
	Mixer->SetBus(wba::Bus::Music, Curve(Vol[4]));
	// Paused: the game's clock stands.
	const FWbSimBridge* Bridge = AWbGameMode::GetSim(this);
	Mixer->SetPaused(Bridge && Bridge->GetSpeed() <= 0.0);
	if (!bToolBound)
	{
		if (UWbUiSubsystem* UiSys = GetWorld()->GetSubsystem<UWbUiSubsystem>())
		{
			TWeakObjectPtr<AWbAudio> Self(this);
			UiSys->OnToolChanged.AddLambda([Self](const FString& Tool, int32)
			{
				if (Self.IsValid() && !Tool.IsEmpty()) { WbAudio::Ui(EWbSound::Tool); }
			});
		}
		bToolBound = true;
	}
	// A click that takes a tool is the tool's sound, not a click and a tool on top of each other.
	const bool bTool = S.Ui.Contains(EWbSound::Tool);
	for (const EWbSound Sound : S.Ui) { if (!(bTool && Sound == EWbSound::Click)) { Mixer->Ui(wba::UiSound(uint8(Sound))); } }
	S.Ui.Reset();
	for (const FSimEv& E : S.Sim)
	{
		switch (E.Type)
		{
		case 3:   // TrainWhistle: b 0 = about to depart: the guard, then the engine's answer
			Mixer->Cue(E.A, E.B == 0 ? wba::TrainCue::Guard : wba::TrainCue::Whistle);
			break;
		case 6:   // CargoDelivered: money arrives
			if (E.Value > 0) { Mixer->Ui(wba::UiSound::Money, FMath::Clamp(0.55f + 0.15f * FMath::LogX(10.0f, float(FMath::Max<int64>(E.Value, 1))) / 3.0f, 0.5f, 1.0f)); }
			break;
		default: break;
		}
	}
	S.Sim.Reset();
	(void)Dt;
}

void AWbAudio::Building()
{
	AWbBuild* Build = AWbBuild::Get(this);
	if (!Build) { return; }
	const FWbBuildState& St = Build->GetState();
	// Engine A: a plan laid (or lifted) piece by piece: a thump for each piece where it goes down, in time with the
	// picture (the build tool hands the pieces and their delays); the release below then stays silent.
	TArray<FWbLayEvent> Laid;
	if (Build->TakeLayEvents(Laid))
	{
		for (int32 k = 0; k < Laid.Num(); ++k)
		{
			wba::ShotIn S;
			S.group = Laid[k].bRemove ? "build/remove_" : "build/thump_";
			S.bus = wba::Bus::Effects;
			S.pos = V(Laid[k].MapPos + FVector(0, 0, 0.3));
			S.gain = FWbTune::Get().F(TEXT("audio.build"), 1.0f) * (k == 0 ? 0.9f : 0.72f);
			S.ref = 60.0f;      // the player's own act: heard from the game camera
			S.rolloff = 0.7f;
			S.delay = Laid[k].Delay;
			S.send = 0.12f;
			Mixer->Shot(S);
		}
		Mixer->Ui(wba::UiSound::Confirm, 0.6f);
		bDragOk = false;    // the release that started it makes no second sound
	}
	const bool bDragging = St.bDragging && St.Tool != EWbBuildTool::None;
	if (bDragging)
	{
		if (!bWasDragging) { DragFrom = St.PointerMap; DragItems = 0; }
		if (St.bPointerOnLand) { DragTo = St.PointerMap; }
		// A soft tick each time the plan grows or shrinks by a piece.
		if (St.bHasPlan && St.Items != DragItems && DragItems >= 0) { Mixer->Ui(wba::UiSound::Tick, 0.8f); }
		DragItems = St.bHasPlan ? St.Items : DragItems;
		bDragOk = St.bHasPlan && St.bOk;
		DragTool = uint8(St.Tool);
	}
	else if (bWasDragging && bDragOk && DragItems > 0 && !St.bLaying)
	{
		// Released on a good plan: it is built. Rails go down on the ballast along the way, one after another.
		const bool bRemove = DragTool == uint8(EWbBuildTool::Remove);
		const int32 Count = FMath::Clamp(DragItems, 1, 9);
		const FVector A = DragFrom, B = DragTo;
		for (int32 k = 0; k < Count; ++k)
		{
			const float U = Count > 1 ? float(k) / float(Count - 1) : 0.5f;
			wba::ShotIn S;
			S.group = bRemove ? "build/remove_" : "build/thump_";
			S.bus = wba::Bus::Effects;
			S.pos = V(FMath::Lerp(A, B, double(U)) + FVector(0, 0, 0.3));
			S.gain = FWbTune::Get().F(TEXT("audio.build"), 1.0f) * (k == 0 ? 0.9f : 0.75f);
			S.ref = 60.0f;      // the player's own act: heard from the game camera
			S.rolloff = 0.7f;
			S.delay = 0.055f * float(k);
			S.send = 0.12f;
			Mixer->Shot(S);
		}
		Mixer->Ui(wba::UiSound::Confirm, 0.6f);
	}
	bWasDragging = bDragging;
}
