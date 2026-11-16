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
#include "Ui/WbUi.h"

#include "wb/present/track_geom.h"
#include "wb/track.h"

#include "Async/Async.h"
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
		struct FSpaceEv { uint8 What; FVector Pos; };
		TArray<FSpaceEv> Space;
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

	enum EKeys : uint32 { KWind = 1, KBirds, KLeaves, KLark, KVillage, KStream, KWeir, KHens, KCart, KHooves, KCows,
		KTown = 40, KSea, KHigh, KRoad, KShip, KQuay, KAir };   // audio (night 4)

	/** The year in an asset's id ("lorry_1932_box_a" -> 1932), else 0. */
	int32 AssetYear(const FString& Name)
	{
		for (int32 i = 0; i + 4 <= Name.Len(); ++i)
		{
			if (FChar::IsDigit(Name[i]) && FChar::IsDigit(Name[i + 1]) && FChar::IsDigit(Name[i + 2]) && FChar::IsDigit(Name[i + 3]) && (i + 4 == Name.Len() || !FChar::IsDigit(Name[i + 4])) && (i == 0 || !FChar::IsDigit(Name[i - 1])))
			{
				return FCString::Atoi(*Name.Mid(i, 4));
			}
		}
		return 0;
	}

	/** A train's engine by its asset id: 0 steam, 1 diesel, 2 electric, 3 maglev. */
	uint8 TractionOf(const FString& N)
	{
		if (N.Contains(TEXT("maglev"))) { return 3; }
		if (N.Contains(TEXT("electric")) || N.StartsWith(TEXT("emu_")) || N.StartsWith(TEXT("hst_")) || N.Contains(TEXT("_auto_"))) { return 2; }
		if (N.Contains(TEXT("diesel")) || N.StartsWith(TEXT("dmu_")) || N.Contains(TEXT("shunter"))) { return 1; }
		return 0;
	}

	/** Recordings that are not loaded (kept for the film and for later): the music streams on its own. */
	bool SkipClip(const FString& Name)
	{
		static const TCHAR* Unused[] = { TEXT("amb/station_old_loop"), TEXT("amb/station_modern_loop"), TEXT("amb/rain_loop"),
			TEXT("amb/industry_loop"), TEXT("amb/country_evening_loop"), TEXT("road/car_pass_old_01"), TEXT("road/car_pass_modern_01") };
		if (Name.StartsWith(TEXT("music/")) || Name.StartsWith(TEXT("uigen/"))) { return true; }
		for (const TCHAR* U : Unused) { if (Name == U) { return true; } }
		return false;
	}
}

namespace
{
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

void WbAudio::Space(uint8 What, const FVector& MapPos) { if (Q().bActive && Q().Space.Num() < 16) { Q().Space.Add({ What, MapPos }); } }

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
		if (Name.StartsWith(TEXT("music/"))) { MusicFiles.Add(Name.Mid(6)); }
		if (SkipClip(Name)) { continue; }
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
	Q().Space.Reset();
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
	{ WB_SCOPE(AudioModes); Modes(Ear, Dt); }
	{ WB_SCOPE(AudioMusic); Music(); }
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
	if (TrainTraction.Num() > 64) { TrainTraction.Reset(); }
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
		In.traction = TractionOf(LocoName);   // audio: emu_, hst_, dmu_ and shunters are not steam either
		TrainTraction.Add(S.Id, LocoName.StartsWith(TEXT("hst_")) ? 5 : In.traction);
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

	// audio (night 4): the town of its era (hooves and voices; motors; a modern hum; the quiet city), a soft bed from high up.
	// Levels: about -35 dBFS RMS at full share before the master trim, as the birds and the murmur above.
	{
		const int32 Year = SoundYear();
		const char* Town = Year < 1912 ? "amb/town_old_loop" : Year < 1965 ? "amb/town_mid_loop" : Year < 2030 ? "amb/town_modern_loop" : "amb/town_future_loop";
		if (Mixer->HasClip(Town))
		{
			wba::LoopIn L;
			L.clip = Town;
			L.gain = T.F(TEXT("audio.town"), 1.0f) * 0.1f / FMath::Max(Mixer->ClipRms(Town), 1e-4f) * 0.09f * FMath::Clamp(Vi * 1.3f, 0.0f, 1.0f) * (1.0f - 0.6f * Smooth01(30.0f, 500.0f, H));
			L.width = 1.0f;
			L.lowpass = 4000.0f + 12000.0f * (1.0f - High);
			L.attack = 3.0f;
			L.release = 4.0f;
			Mixer->SetLoop(Key(KTown, uint32(Year < 1912 ? 0 : Year < 1965 ? 1 : Year < 2030 ? 2 : 3)), L);
		}
		// Open water all round: waves and gulls.
		const float SeaShare = Smooth01(0.35f, 0.8f, W);
		if (SeaShare > 0.0f && Mixer->HasClip("amb/sea_loop"))
		{
			wba::LoopIn L;
			L.clip = "amb/sea_loop";
			L.gain = T.F(TEXT("audio.sea"), 1.0f) * 0.1f / FMath::Max(Mixer->ClipRms("amb/sea_loop"), 1e-4f) * 0.15f * SeaShare * (1.0f - 0.5f * High);
			L.width = 1.0f;
			L.attack = 3.0f;
			Mixer->SetLoop(Key(KSea, 0), L);
		}
		// From far up: a soft, wide air.
		if (High > 0.0f && Mixer->HasClip("amb/high_wind_loop"))
		{
			wba::LoopIn L;
			L.clip = "amb/high_wind_loop";
			L.gain = T.F(TEXT("audio.high"), 1.0f) * 0.1f / FMath::Max(Mixer->ClipRms("amb/high_wind_loop"), 1e-4f) * 0.12f * High;
			L.width = 1.0f;
			L.attack = 3.0f;
			Mixer->SetLoop(Key(KHigh, 0), L);
		}
	}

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
	// audio (night 4): the pieces are levelled at about -19 LUFS; in a game they sit a little under the world (which plays at
	// about -27 LUFS from the game camera), on the main menu, with nothing else to hear, a little higher.
	Mixer->SetBus(wba::Bus::Music, Curve(Vol[4]) * (MusicSet == TEXT("menu") ? T.F(TEXT("audio.music_menu"), 0.3f) : T.F(TEXT("audio.music_level"), 0.16f)));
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
		{
			const uint8* Tr = TrainTraction.Find(E.A);
			if (Tr && *Tr != 0) { ModeEvent(E.Type, E.A, E.B, LastEar); }   // audio: a diesel's or an electric's horn, a maglev's chime
			else { Mixer->Cue(E.A, E.B == 0 ? wba::TrainCue::Guard : wba::TrainCue::Whistle); }
			break;
		}
		case 7: case 60: case 120: case 140:   // a vehicle bought: its engine starts in the depot (heard as the company's own act)
		case 20: case 66:                      // broke down
		case 23:                               // two trains crashed (build-core: a ran into b)
		case 128:                              // a ship sounds its horn
		case 142: case 143:                    // an aircraft takes off, lands
			ModeEvent(E.Type, E.A, E.B, LastEar);
			break;
		case 6:   // CargoDelivered: money arrives
			if (E.Value > 0) { Mixer->Ui(wba::UiSound::Money, FMath::Clamp(0.55f + 0.15f * FMath::LogX(10.0f, float(FMath::Max<int64>(E.Value, 1))) / 3.0f, 0.5f, 1.0f)); }
			break;
		default: break;
		}
	}
	S.Sim.Reset();
	// space: the countdown and the launch
	for (const FQueue::FSpaceEv& E : S.Space)
	{
		if (E.What == 0)
		{
			for (int32 k = 0; k <= 10; ++k)
			{
				wba::ShotIn B;
				B.group = k < 10 ? "space/beep" : "space/beep_long";
				B.bus = wba::Bus::Effects;
				B.positional = false;
				B.gain = T.F(TEXT("audio.countdown"), 1.0f) * 0.5f;
				B.pitchJitter = 0.0f;
				B.gainJitter = 0.0f;
				B.send = 0.05f;
				B.delay = float(k);
				Mixer->Shot(B);
			}
		}
		else if (E.What == 1)
		{
			const double D = FVector::Dist(E.Pos, LastEar);
			wba::ShotIn R;
			R.group = "space/launch_";
			R.bus = wba::Bus::Effects;
			R.positional = true;
			R.pos = V(E.Pos + FVector(0, 0, 20.0));
			R.gain = T.F(TEXT("audio.launch"), 1.0f) * 1.0f;
			R.ref = 900.0f;           // a launch is heard across the whole county
			R.rolloff = 0.8f;
			R.maxDist = 40000.0f;
			R.lowpass = D > 4000.0 ? 900.0f : D > 1500.0 ? 2500.0f : 0.0f;
			R.send = 0.5f;
			R.pitchJitter = 0.0f;
			R.gainJitter = 0.0f;
			R.delay = float(D / 343.0);
			if (Mixer->HasGroup(R.group)) { Mixer->Shot(R); }
		}
	}
	S.Space.Reset();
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
			// audio (night 4): the recorded rail going down (or torn up) on the first piece and every fourth after
			if (k % 4 == 0)
			{
				wba::ShotIn R = S;
				R.group = Laid[k].bRemove ? "build/demolish_02" : "build/rail_lay_";
				R.gain = FWbTune::Get().F(TEXT("audio.build_rec"), 1.0f) * (Laid[k].bRemove ? 0.35f : 0.45f);
				R.maxLen = 1.6f;
				if (Laid[k].bRemove || Mixer->HasGroup(R.group)) { Mixer->Shot(R); }
			}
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

// ================================================================================================ audio (night 4)

int32 AWbAudio::SoundYear() const
{
	// The game's year as the look publishes it (AWbRailWorld::ApplyEraLook sets wx.year).
	const int32 Year = FMath::RoundToInt32(FWbTune::Get().F(TEXT("wx.year"), 0.0f));
	return Year > 1000 ? Year : 1905;
}

// ------------------------------------------------------------------------------------------------ music

void AWbAudio::Music()
{
	const FWbTune& T = FWbTune::Get();
	// A capture has no music unless asked (the film lays its own); nor does a game without staged pieces.
	if (MusicFiles.Num() == 0 || (bOffline && T.F(TEXT("audio.music_capture"), 0.0f) <= 0.0f)) { return; }
	bool bMenu = false;
	if (UWbUiSubsystem* UiSys = GetWorld()->GetSubsystem<UWbUiSubsystem>())
	{
		if (const FWbUi* Ui = UiSys->GetUi()) { bMenu = Ui->bStartScreen; }
	}
	// A game's first piece waits for its year (the look publishes it once the world is up), else a 2050 game could open on 1905.
	if (!bMenu && !T.Has(TEXT("wx.year")) && Clock < 12.0) { return; }   // (only the traffic publishes it: without traffic, 1905 after 12 s)
	const int32 Year = SoundYear();
	const FString Set = bMenu ? TEXT("menu") : Year < 1900 ? TEXT("victorian") : Year < 1950 ? TEXT("wire") : Year < 1980 ? TEXT("mid") : Year < 2020 ? TEXT("late") : TEXT("future");
	auto InSet = [](const FString& Piece, const FString& S)
	{
		if (S == TEXT("menu")) { return Piece.StartsWith(TEXT("menu_")); }
		if (S == TEXT("victorian")) { return Piece.StartsWith(TEXT("victorian_")); }
		if (S == TEXT("wire")) { return Piece.StartsWith(TEXT("edwardian_")) || Piece.StartsWith(TEXT("interwar_")); }
		if (S == TEXT("mid")) { return Piece.StartsWith(TEXT("midcentury_")); }
		if (S == TEXT("late")) { return Piece.StartsWith(TEXT("late_")); }
		return Piece.StartsWith(TEXT("future_"));
	};
	if (Set != MusicSet)
	{
		const bool bWasMenu = MusicSet == TEXT("menu") || MusicSet.IsEmpty();
		const bool bToMenu = Set == TEXT("menu");
		if (bWasMenu || bToMenu)
		{
			// From the menu into a game (or back): the piece playing fades, the new one comes after a breath.
			if (bMusicPlaying) { Mixer->PlayMusic(nullptr, 4.0f); }
			bMusicPlaying = false;
			MusicNextAt = Clock + (MusicSet.IsEmpty() ? 1.5 : bToMenu ? 2.0 : 6.0);
		}
		// From one era into the next: the piece playing ends as written; the next one is of the new era.
		MusicSet = Set;
	}
	// The piece read off disk: it plays (unless the set changed while it was read).
	if (bMusicLoading && MusicLoad.IsReady())
	{
		bMusicLoading = false;
		std::shared_ptr<const wba::Track> Track = MusicLoad.Get();
		MusicLoad = TFuture<std::shared_ptr<const wba::Track>>();
		if (Track && InSet(UTF8_TO_TCHAR(Track->name.c_str()), MusicSet))
		{
			Mixer->PlayMusic(Track, 3.0f, 0.0f);
			MusicHeld.Add(Track);
			bMusicPlaying = true;
			MusicStartedAt = Clock;
			UE_LOG(LogWb, Display, TEXT("LogWb: audio: music %s (%.0f s)"), UTF8_TO_TCHAR(Track->name.c_str()), double(Track->Frames()) / wba::kRate);
		}
		else { MusicNextAt = Clock + 1.0; }
		// The pieces before last are let go on a worker thread (each is some 20 MB).
		while (MusicHeld.Num() > 2)
		{
			std::shared_ptr<const wba::Track> Old = MusicHeld[0];
			MusicHeld.RemoveAt(0);
			Async(EAsyncExecution::ThreadPool, [Old]() mutable { Old.reset(); });
		}
	}
	// A piece ended: a rest, then the next (the menu's theme comes round again sooner).
	if (bMusicPlaying && Clock - MusicStartedAt > 2.0 && Mixer->MusicLeft() <= 0.0)
	{
		bMusicPlaying = false;
		const bool bMenuSet = MusicSet == TEXT("menu");
		MusicNextAt = Clock + (bMenuSet ? 4.0 : double(T.F(TEXT("audio.music_rest_min"), 30.0f)) + Rand() * double(T.F(TEXT("audio.music_rest_more"), 60.0f)));
	}
	if (!bMusicPlaying && !bMusicLoading && Clock >= MusicNextAt)
	{
		TArray<FString> Pick;
		for (const FString& F : MusicFiles) { if (InSet(F, MusicSet) && F != MusicLast) { Pick.Add(F); } }
		if (Pick.Num() == 0) { for (const FString& F : MusicFiles) { if (InSet(F, MusicSet)) { Pick.Add(F); } } }
		if (Pick.Num() == 0) { MusicNextAt = Clock + 30.0; return; }
		// The menu opens on its theme; a game picks among its era's pieces.
		FString Name = Pick[FMath::Min(int32(Rand() * Pick.Num()), Pick.Num() - 1)];
		if (MusicSet == TEXT("menu") && MusicLast.IsEmpty() && Pick.Contains(TEXT("menu_theme"))) { Name = TEXT("menu_theme"); }
		MusicLast = Name;
		const FString Path = Wb::DataDir() / TEXT("sound") / TEXT("music") / (Name + TEXT(".wav"));
		bMusicLoading = true;
		MusicLoad = Async(EAsyncExecution::ThreadPool, [Path, Name]() -> std::shared_ptr<const wba::Track>
		{
			TArray<uint8> Bytes;
			if (!FFileHelper::LoadFileToArray(Bytes, *Path)) { return nullptr; }
			std::shared_ptr<wba::Track> Track = std::make_shared<wba::Track>();
			Track->name = TCHAR_TO_UTF8(*Name);
			std::string Error;
			if (!wba::ParseTrack(Bytes.GetData(), size_t(Bytes.Num()), *Track, &Error)) { return nullptr; }
			return Track;
		});
	}
}

// ------------------------------------------------------------------------------------------------ the other modes

void AWbAudio::Modes(const FVector& Ear, double Dt)
{
	AWbRailWorld* Rail = AWbRailWorld::Get(this);
	if (!Rail) { return; }
	const FWbTune& T = FWbTune::Get();
	auto Norm = [this](const char* Clip) { const float R = Mixer->ClipRms(Clip); return R > 1e-5f ? 0.1f / R : 0.0f; };   // to -20 dBFS RMS, as the steam recordings
	auto Track = [this, Dt](uint32 Id, double Rolled) -> double
	{
		FMover& M = Movers.FindOrAdd(Id);
		const double Step = Rolled - M.Rolled;
		const double Vel = (M.LastSeen > 0.0 && Dt > 1e-4 && FMath::Abs(Step) < 200.0) ? FMath::Abs(Step) / Dt : 0.0;
		M.Speed += (Vel - M.Speed) * FMath::Clamp(Dt * 3.0, 0.0, 1.0);
		M.Rolled = Rolled;
		M.LastSeen = Clock;
		return M.Speed;
	};
	struct FNear { int32 Index; double Dist; };

	// The company's road vehicles: the nearest four, each its engine (or a horse's hooves and wheels).
	{
		const TArray<FWbTraffic::FFleetCar>& Fleet = Rail->GetSoundTraffic().GetFleet();
		TArray<FNear> Near;
		for (int32 i = 0; i < Fleet.Num(); ++i)
		{
			const double D = FVector::Dist(Fleet[i].Pos, Ear);
			if (D < 450.0 && Fleet[i].bVisible) { Near.Add({ i, D }); }
		}
		Near.Sort([](const FNear& A, const FNear& B) { return A.Dist < B.Dist; });
		for (int32 n = 0; n < Near.Num() && n < 4; ++n)
		{
			const FWbTraffic::FFleetCar& C = Fleet[Near[n].Index];
			const double Speed = Track(0x10000000u ^ C.Id, C.Rolled);
			const FString A = C.Asset.ToString();
			const int32 Y = AssetYear(A);
			const bool bHorse = A.Contains(TEXT("horse"));
			const char* Clip = bHorse ? "road/horse_cart_loop" : (A.Contains(TEXT("_ev")) || Y >= 2024) ? "road/ev_loop" : A.StartsWith(TEXT("bus")) || A.StartsWith(TEXT("coach")) ? (Y < 1940 ? "road/lorry_early_loop" : "road/bus_loop") : Y < 1950 ? "road/lorry_early_loop" : "road/lorry_modern_loop";   // car_old_loop is not even enough to loop under a moving vehicle
			if (!Mixer->HasClip(Clip)) { continue; }
			const float Run = FMath::Clamp(float(Speed) / 12.0f, 0.0f, 1.0f);
			wba::LoopIn L;
			L.clip = Clip;
			L.bus = wba::Bus::Effects;
			L.positional = true;
			L.pos = V(C.Pos + FVector(0, 0, 1.0));
			L.gain = T.F(TEXT("audio.road"), 1.0f) * Norm(Clip) * (bHorse ? 0.7f * FMath::Clamp(float(Speed) / 1.2f, 0.0f, 1.0f) : (FCStringAnsi::Strstr(Clip, "ev_") ? 0.25f : 0.55f) * (0.35f + 0.65f * Run));
			L.rate = bHorse ? FMath::Clamp(float(Speed) / 1.6f, 0.7f, 1.3f) : 0.85f + 0.3f * Run;
			L.ref = 10.0f;
			L.maxDist = 450.0f;
			L.width = 0.2f;
			L.send = 0.15f;
			L.attack = 0.4f;
			L.release = 0.8f;
			Mixer->SetLoop(Key(KRoad, C.Id), L);
		}
	}

	// Ships: the engine (a steamer's beat, a motor barge's thud), and the water at the quay while it lies there.
	{
		const TArray<FWbShipView>& Ships = Rail->GetSoundShips();
		TArray<FNear> Near;
		for (int32 i = 0; i < Ships.Num(); ++i)
		{
			const FVector P(Ships[i].Pos.X, Ships[i].Pos.Y, Ships[i].WaterZ + 2.0);
			const double D = FVector::Dist(P, Ear);
			if (D < 900.0 && Ships[i].bVisible) { Near.Add({ i, D }); }
		}
		Near.Sort([](const FNear& A, const FNear& B) { return A.Dist < B.Dist; });
		for (int32 n = 0; n < Near.Num() && n < 3; ++n)
		{
			const FWbShipView& Sh = Ships[Near[n].Index];
			const FVector P(Sh.Pos.X, Sh.Pos.Y, Sh.WaterZ + 2.0);
			const FString A = Sh.Asset.ToString();
			const int32 Y = AssetYear(A);
			const char* Clip = (Y > 0 && Y < 1950) || A.Contains(TEXT("steamer")) ? "ship/steamer_loop" : "ship/diesel_boat_loop";
			const float Run = FMath::Clamp(float(FMath::Abs(Sh.Speed)) / 5.0f, 0.0f, 1.0f);
			if (Mixer->HasClip(Clip))
			{
				wba::LoopIn L;
				L.clip = Clip;
				L.bus = wba::Bus::Effects;
				L.positional = true;
				L.pos = V(P);
				L.gain = T.F(TEXT("audio.ship"), 1.0f) * Norm(Clip) * 0.6f * (Sh.bBerthed ? 0.3f : 0.4f + 0.6f * Run);
				L.rate = 0.9f + 0.18f * Run;
				L.ref = 18.0f;
				L.maxDist = 900.0f;
				L.width = 0.4f;
				L.send = 0.25f;
				Mixer->SetLoop(Key(KShip, Sh.Id), L);
			}
			if (Sh.bBerthed && Mixer->HasClip("ship/water_quay_loop") && Near[n].Dist < 250.0)
			{
				wba::LoopIn W;
				W.clip = "ship/water_quay_loop";
				W.bus = wba::Bus::Ambience;
				W.positional = true;
				W.pos = V(P);
				W.gain = T.F(TEXT("audio.quay"), 1.0f) * Norm("ship/water_quay_loop") * 0.4f;
				W.ref = 8.0f;
				W.maxDist = 250.0f;
				W.width = 0.8f;
				Mixer->SetLoop(Key(KQuay, Sh.Id), W);
			}
		}
	}

	// Aircraft: the engines as they work (taxiing low, the climb full), heard far.
	{
		const TArray<FWbAircraftView>& Air = Rail->GetSoundAircraft();
		TArray<FNear> Near;
		for (int32 i = 0; i < Air.Num(); ++i)
		{
			const double D = FVector::Dist(Air[i].Pos, Ear);
			if (D < 4000.0 && Air[i].bVisible && !Air[i].bAtStand && Air[i].Phase != 0) { Near.Add({ i, D }); }
		}
		Near.Sort([](const FNear& A, const FNear& B) { return A.Dist < B.Dist; });
		for (int32 n = 0; n < Near.Num() && n < 3; ++n)
		{
			const FWbAircraftView& Ac = Air[Near[n].Index];
			const char* Clip = Ac.bJet ? "air/jet_far_loop" : "air/prop_loop";
			if (!Mixer->HasClip(Clip)) { continue; }
			const float Power = FMath::Clamp(float(Ac.Power), 0.0f, 1.0f);
			wba::LoopIn L;
			L.clip = Clip;
			L.bus = wba::Bus::Effects;
			L.positional = true;
			L.pos = V(Ac.Pos + FVector(0, 0, 3.0));
			L.gain = T.F(TEXT("audio.air"), 1.0f) * Norm(Clip) * 0.8f * (0.25f + 0.75f * Power);
			L.rate = 0.88f + 0.2f * Power;
			L.ref = 60.0f;
			L.maxDist = 4000.0f;
			L.lowpass = Near[n].Dist > 900.0 ? 2500.0f : 0.0f;
			L.width = 0.3f;
			L.send = 0.3f;
			L.attack = 1.0f;
			L.release = 2.5f;
			Mixer->SetLoop(Key(KAir, Ac.Id), L);
		}
	}
	// Forget whoever has gone.
	if (Movers.Num() > 64)
	{
		for (auto It = Movers.CreateIterator(); It; ++It) { if (Clock - It->Value.LastSeen > 5.0) { It.RemoveCurrent(); } }
	}
}

bool AWbAudio::VehiclePos(uint8 Type, uint32 Id, FVector& OutPos) const
{
	const AWbRailWorld* Rail = AWbRailWorld::Get(this);
	if (!Rail) { return false; }
	switch (Type)
	{
	case 3: case 7: case 20: case 23:
	{
		const FWbTrainRender& Render = Rail->GetTrainRender();
		const TArray<FWbRailFrame>& Bodies = Render.GetBodies();
		for (const FWbTrainState& S : Render.GetTrains())
		{
			if (S.Id == Id && S.NumVehicles > 0 && Bodies.IsValidIndex(S.FirstVehicle)) { OutPos = Bodies[S.FirstVehicle].O + WbRail::Origin() + FVector(0, 0, 3.0); return true; }
		}
		return false;
	}
	case 60: case 66:
		for (const FWbTraffic::FFleetCar& C : Rail->GetSoundTraffic().GetFleet()) { if (C.Id == Id) { OutPos = C.Pos + FVector(0, 0, 1.0); return true; } }
		return false;
	case 120: case 128:
		for (const FWbShipView& Sh : Rail->GetSoundShips()) { if (Sh.Id == Id) { OutPos = FVector(Sh.Pos.X, Sh.Pos.Y, Sh.WaterZ + 4.0); return true; } }
		return false;
	case 140: case 142: case 143:
		for (const FWbAircraftView& Ac : Rail->GetSoundAircraft()) { if (Ac.Id == Id) { OutPos = Ac.Pos + FVector(0, 0, 3.0); return true; } }
		return false;
	default:
		return false;
	}
}

void AWbAudio::ModeEvent(uint8 Type, uint32 A, uint32 B, const FVector& Ear)
{
	const FWbTune& T = FWbTune::Get();
	wba::ShotIn S;
	S.bus = wba::Bus::Effects;
	FVector P;
	const bool bAt = VehiclePos(Type, A, P);
	S.pos = V(bAt ? P : Ear);
	S.positional = bAt;
	S.gainJitter = 0.1f;
	switch (Type)
	{
	case 3:   // a train that is not steam, leaving or warning: its horn (a maglev chimes at the platform)
	{
		const uint8* Tr = TrainTraction.Find(A);
		const uint8 K = Tr ? *Tr : 1;
		if (K == 3) { if (B != 0) { return; } S.group = "train/chime_maglev_"; S.ref = 25.0f; }
		else { S.group = K == 5 ? "train/horn_hst_" : "train/horn_diesel_"; S.ref = 45.0f; }
		S.gain = T.F(TEXT("audio.horn"), 1.0f) * 0.55f;
		S.maxDist = 2500.0f;
		S.send = 0.4f;
		S.pitchJitter = 0.02f;
		break;
	}
	case 7: case 60: case 120: case 140:   // bought: the company's own act, heard whatever the camera
		S.group = "build/new_vehicle_";
		S.positional = false;
		S.bus = wba::Bus::Ui;
		S.gain = T.F(TEXT("audio.bought"), 1.0f) * 0.35f;
		S.maxLen = 2.5f;
		break;
	case 20: case 66:   // broke down
		if (!bAt) { return; }
		S.group = "road/breakdown_";
		S.gain = T.F(TEXT("audio.breakdown"), 1.0f) * 0.6f;
		S.ref = 25.0f;
		S.maxDist = 900.0f;
		break;
	case 23:   // a crash: steel into steel where the trains met
		if (!bAt) { return; }
		S.group = "train/crash_";
		S.gain = T.F(TEXT("audio.crash"), 1.0f) * 0.9f;
		S.ref = 40.0f;
		S.maxDist = 3000.0f;
		S.send = 0.45f;
		S.gainJitter = 0.0f;
		break;
	case 128:   // a ship's horn: a steam whistle before 1950
	{
		if (!bAt) { return; }
		int32 Y = 0;
		for (const FWbShipView& Sh : AWbRailWorld::Get(this)->GetSoundShips()) { if (Sh.Id == A) { Y = AssetYear(Sh.Asset.ToString()); break; } }
		S.group = Y > 0 && Y < 1950 ? "ship/steamer_whistle_" : "ship/horn_";
		S.gain = T.F(TEXT("audio.horn"), 1.0f) * 0.6f;
		S.ref = 90.0f;
		S.maxDist = 3000.0f;
		S.send = 0.5f;
		break;
	}
	case 142: case 143:   // take-off and landing
	{
		if (!bAt) { return; }
		bool bJet = true;
		for (const FWbAircraftView& Ac : AWbRailWorld::Get(this)->GetSoundAircraft()) { if (Ac.Id == A) { bJet = Ac.bJet; break; } }
		if (Type == 143 && !bJet) { return; }
		S.group = Type == 142 ? (bJet ? "air/jet_takeoff_" : "air/prop_takeoff_") : "air/jet_landing_";
		S.gain = T.F(TEXT("audio.air"), 1.0f) * 0.7f;
		S.ref = 120.0f;
		S.maxDist = 5000.0f;
		S.send = 0.35f;
		S.pitchJitter = 0.02f;
		break;
	}
	default:
		return;
	}
	if (Mixer->HasGroup(S.group)) { Mixer->Shot(S); }
}
