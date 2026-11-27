// The scripted player (-wbscript=<file>): plays the game through the same input path as a hand, at tile coordinates,
// takes stills, measures frame times and checks the outcome with expect lines. One command a line:
//
//   wait N / waitsec S     frames / seconds                          seed N            a new map from seed N (128 x 128)
//   play                   into the game (no menu)         screen menu|settings|none
//   tool <name>|none       track bridge tunnel raise lower train            remove on|off
//   cam X Y YAW TILES      the view: map tile X Y in the middle, turned YAW degrees, TILES across
//   xmouse tile:X,Y        the pointer over a map position (tiles, fractions allowed); xmouse ui:<id>; xmouse PX PY
//   xpress [r|m] [ctrl]    a button down where the pointer is      xrelease [r|m]      xclick [r]
//   xdrag tile:X,Y tile:X,Y [frames] [ctrl]    press, glide, release
//   xkey KEY [ctrl] [shift]          keyhold KEY FRAMES           xwheel DELTA
//   xtype TEXT             typed into the F8 note (_ is a space)
//   speed 0|1|4            shot NAME / jshot NAME (PNG / JPG under <out>/ui)
//   mark hash NAME         remember the core's state hash      mark train      remember where the first train is
//   expect WHAT [ARGS]     a check, written to <out>/ui/expect.txt:
//       exec_ok | exec_refused | hash NAME | hash_not NAME | trains N | bridges N | tunnels N | piece X Y P
//       nopiece X Y P | point X Y H | train_moved | can_undo | tool NAME | screen NAME | stand_ins_max N
//       land adjusts: land_moved (the last build moved land) | foundation X Y 0|1 | preview_land (the preview's price has a land part)
//   perf NAME SECONDS [tour|build]   frame, game, render and GPU times over that time -> <out>/ui/perf.json; tour moves
//                          the camera meanwhile, build drags track over the view (a preview every frame)
//   tour SECONDS           pans, zooms and turns the camera along a fixed path while time runs (for perf)
//   1b: open train|depot|station ID | close          the dock (as a click would)
//   2a: action ID          sends an action id as its control would (research_open, research_select_0, ...)
//       cmd buy DEPOT KIND | order TRAIN station|depot ID | start TRAIN    straight to the core (perf setups)
//       until status TRAIN KEY SECONDS | until stops TRAIN N SECONDS      waits (a failed wait is a failed check)
//       expect stations N | depots N | orders TRAIN N | status TRAIN KEY | stops_min TRAIN N | panel NAME
//       xdrag A B FRAMES perf NAME      measures frame times during the drag and its animation
//       animstep SECONDS                every frame moves the build animation on by exactly that (0: real time)
//   film NAME SECONDS FPS X0 Y0 YAW0 TILES0 X1 Y1 YAW1 TILES1    (look-c) a clip: the game on a fixed time step of 1/FPS,
//                          a JPG every frame (<out>/film/NAME_0000.jpg ...), the camera eased from the first view to the second
//   filmtrain NAME SECONDS FPS TRAIN DX0 DY0 YAW0 TILES0 DX1 DY1 YAW1 TILES1    (tr-footage) a film riding with a train: the
//                          view's middle is the engine (as drawn) plus an offset in tiles, eased with the turn and zoom
//   xglide TARGET FRAMES   (tr-footage) the pointer glides to TARGET (as xmouse takes it) over FRAMES, eased in and out
//   xdrag A B FRAMES ease  (tr-footage) the drag eased in and out, as a hand drags
//   until at TRAIN X,Y,R SEC   (tr-footage) until the train's engine is within R tiles of X Y
//   filmend                (tr-footage) waits until the film running ends
//   uiscale PCT            (tr-footage) the interface size setting a player has (90..140 %)
//   filmsound on|off       (tr-footage) film and filmtrain run their camera in real time and take no stills (the sound pass)
//   filmui NAME SECONDS FPS  (ui-alive) a film of the interface: the game on a fixed step of 1/FPS, a JPG every frame
//                          (<out>/film/NAME_0000.jpg ...) while the script's next lines run (hovers, clicks, waits)
//   2a (the chain, FWbChain::ScriptRun / ScriptExpect / ScriptUntil, WbChainScript.cpp):
//       sandbox on|off | action ID (any interface action id) | works kind N | research select N | research open|close
//       fullload TRAIN ORDER on|off | chain plan (finds a line beside a camp: plan:camp a0 a1 line0 line1 b0 b1 works
//       depot mid bridge0 bridge1) | chain cam PLACE [YAW TILES]
//       places: camp:N | works:N | plan:NAME[+DX,DY]   (in xmouse and xdrag)
//       expect stock GOOD OP N | camps_min N | works N | waiting camp|works N GOOD OP V | waiting station ID GOOD OP V
//              load TRAIN GOOD OP N | cost free | cost GOOD OP N | missing GOOD | locked ID | unlocked ID
//              node N ready|selected|open|later | selected N | deed NODE I OP N | sandbox on|off | news_min N
//              news arrival|node|crash|wait|depot|made | fullload TRAIN ORDER 0|1 | landings_min N | node_events_min N
//              plan | standin on|off | pulse ID          (GOOD: logs, timber or its index; OP: = >= <= > <)
//       until stock GOOD_INDEX N SEC | until load TRAIN N SEC | until unload TRAIN 0 SEC | until waiting STATION N SEC
//             until node N 0 SEC | until camplogs N_TH COUNT SEC
//   bail                   (2a) stop here when a check has failed (no long waits after a broken setup)
//   quit
#pragma once

#include "CoreMinimal.h"

class UWbGame;

class WAYBILL_API FWbScript
{
public:
	FWbScript(UWbGame* InGame, const FString& File);
	bool IsActive() const { return bActive; }
	/** One frame. */
	void Tick(float Dt);
	/** A screenshot arrived; true when it was the script's. */
	bool OnShot(int32 Width, int32 Height, const TArray<FColor>& Pixels);
	/** Keys the script holds down this frame (keyhold). */
	bool IsHeld(const FKey& Key) const;

private:
	bool Run(const FString& Line);
	void Expect(const TArray<FString>& A);
	void Check(bool bOk, const FString& What, const FString& Found);
	void Finish();
	bool Place(const FString& Tok, FVector2f& OutPx) const;
	void Send(int32 Kind, int32 Button, bool bCtrl);
	void PerfFrame();

	UWbGame* Game = nullptr;
	TArray<FString> Lines;
	int32 At = 0;
	int32 Wait = 0;
	TMap<FString, int32> PlanTries;     // s3b-game-c: xplanto's acts per planned run (a run its drag cannot reproduce falls back, then is passed)
	double WaitUntil = 0.0;
	double GrabSince = 0.0;     // s3b-sharp: grabend gives up after 60 s
	FVector2D PanTilesS = FVector2D::ZeroVector;     // s3b-sharp: campan
	bool bActive = false;
	int32 LineNo = 0;
	FString PendingShot;
	bool bShotJpg = false;
	bool bShotPending = false;
	TArray<FString> Log;
	int32 Failed = 0;
	TMap<FString, uint64> Hashes;
	TMap<FString, FVector2f> UiMarks;     // s3c-track-d: `mark ui ID` (a control's place on screen) for `expect ui_at ID`
	TMap<uint32, FVector> TrainMarks;
	bool bTrainMark = false;
	// a drag in progress
	int32 DragFrame = -1, DragFrames = 0;
	FVector2D DragFrom, DragTo;
	bool bDragCtrl = false;
	bool bDragEase = false;     // tr-footage: xdrag ... ease (a hand's drag: slow, fast, slow)
	// tr-footage: xglide TARGET FRAMES, the pointer moved like a hand (eased), no button
	int32 GlideFrame = -1, GlideFrames = 0;
	FVector2f GlideFrom, GlideTo;
	// keys held
	TMap<FKey, int32> Holds;
	// measurement
	FString PerfName;
	double PerfUntil = 0.0;
	TArray<float> PFrame, PGame, PRender, PGpu;
	TArray<FString> PerfRows;
	double TourUntil = 0.0, TourStart = 0.0, BuildUntil = 0.0, BuildStart = 0.0;
	int32 BuildCycle = -1;
	int32 Frames = 0;
	// 1b: wait until a train's status or stops count (until status T KEY SEC / until stops T N SEC)
	FString UntilWhat, UntilKey;
	uint32 UntilTrain = 0;
	int32 UntilN = 0;
	double UntilEnd = 0.0;
	bool UntilMet() const;
	// film (look-c)
	FString FilmName;
	int32 FilmFrame = -1, FilmFrames = 0;
	double FilmView[2][4] = {};
	// tr-footage (the trailer): every still exactly one step (advance, freeze, place the camera, shoot); filmtrain rides
	// with a train (the view is the engine plus an eased offset); filmsound on: the same paths in real time, no stills,
	// for recording the game's sound of the same moment
	void FilmCamera(double U);
	uint32 FilmTrain = 0;
	int32 FilmPhase = 0;
	double FilmStep = 1.0 / 60.0, FilmSeconds = 1.0, FilmClock = 0.0;
	bool bFilmSound = false;
	// tr-footage: in the sound pass every film, filmtrain and filmui sets the next audio mark (`audio.mark`, the recording's
	// csv) and logs "sound mark N NAME SECONDS"; filmend waits for the clip's seconds of real time
	int32 SoundMark = 0;
	double SoundUntil = 0.0;
	void SoundMarkFor(const FString& Name, double Seconds);
	// ui-alive: filmui (a film of the interface while the script goes on)
	FString UiFilmName;
	int32 UiFilmFrame = -1, UiFilmFrames = 0;
	bool bUiFilmShot = false, bUiFilmWait = false;
	double UiFilmStep = 1.0 / 60.0;
};
