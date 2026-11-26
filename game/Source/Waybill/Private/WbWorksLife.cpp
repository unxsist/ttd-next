// Life at the works (WbWorksLife.h). For show only: reads FWbChain's views, writes nothing back.
#include "WbWorksLife.h"
#include "WbAssets.h"
#include "WbCamera.h"
#include "WbChain.h"
#include "WbCommon.h"
#include "WbGame.h"
#include "WbLand.h"
#include "WbMotion.h"
#include "WbTune.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "EngineUtils.h"

namespace
{
	TWeakObjectPtr<AWbWorksLife> GWorksLife;

	// art/blender/tiles/life_works.py (the figures), art/blender/tiles/life.py (the two walkers a working man turns into
	// when he walks off), then art-age's moving parts (the notes of step 2b-assets on n3-art)
	enum EMesh : int32
	{
		Axeman, SawyerA, SawyerB, Crosscut, Lifter, Shoveler, Hammerer, Poler, Carrier, Porter, Barrow, Horse, DragLog, ManB, ManD, NFig,
		CraneJib = NFig, CraneChain, CraneHook, LoadLogs, LoadTimber, LoadCoal, LoadOre, LoadIron, MillSaw, MillWheel, PitWheel, MineTub, IronSkip,
		OilBeam, KilnDrum, LoadOil, LoadCement, NMesh     // step 4a: the pump jack's beam, the cement kiln's drum, the crane's oil drums and cement sacks
	};
	const TCHAR* GNames[NMesh] = {
		TEXT("lf_wk_axeman"), TEXT("lf_wk_sawyer_a"), TEXT("lf_wk_sawyer_b"), TEXT("lf_wk_crosscut"), TEXT("lf_wk_lifter"), TEXT("lf_wk_shoveler"), TEXT("lf_wk_hammerer"),
		TEXT("lf_wk_poler"), TEXT("lf_wk_carrier"), TEXT("lf_wk_porter"), TEXT("lf_wk_barrow"), TEXT("lf_wk_horse"), TEXT("lf_wk_draglog"), TEXT("lf_man_b"), TEXT("lf_man_d"),
		TEXT("wk_crane_jib"), TEXT("wk_crane_chain"), TEXT("wk_crane_hook"), TEXT("wk_crane_load_logs"), TEXT("wk_crane_load_timber"), TEXT("wk_crane_load_coal"),
		TEXT("wk_crane_load_ore"), TEXT("wk_crane_load_iron"), TEXT("wk_sawmill_saw"), TEXT("wk_sawmill_wheel"), TEXT("wk_pit_wheel"), TEXT("wk_mine_tub"), TEXT("wk_ironworks_skip"),
		TEXT("wk_oilwell_beam"), TEXT("wk_cementworks_drum"), TEXT("wk_crane_load_oil"), TEXT("wk_crane_load_cement") };
	bool IsBig(int32 M) { return M == Horse || M == DragLog; }
	bool IsMan(int32 M) { return M < NFig && M != Crosscut && M != Horse && M != DragLog; }

	float WrapDeg(float A) { A = FMath::Fmod(A + 180.0f, 360.0f); if (A < 0.0f) { A += 360.0f; } return A - 180.0f; }
	float YawOf(const FVector2f& D) { return FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X)); }
	FVector2f DirOf(float Deg) { const float A = FMath::DegreesToRadians(Deg); return FVector2f(FMath::Cos(A), FMath::Sin(A)); }

	// Everything below is in a works' own frame as its model is made (the notes of step 2a-assets, 2b-assets.md): Blender
	// metres, +X along, +Y left, +Z up, yaw in degrees counter-clockwise seen from above.

	/** A man who works on the spot. */
	struct FSpot
	{
		int32 Mesh = Lifter;
		FVector3f Anchor = FVector3f::ZeroVector;   // what he works at
		FVector2f Off = FVector2f::ZeroVector;      // where he stands from it, times the size he is drawn at (so a saw still reaches both sawyers)
		float Yaw = 0.0f;
		float Rate = 0.5f, Phase0 = 0.0f;           // strokes a second
		uint8 Group = 0;                            // 0: works while the place works; 1: while its crane swings (his stroke follows the crane)
		int32 With0 = -1, With1 = -1;               // works only while these spots are at their places (the saw between two sawyers)
		int32 WalkMesh = -1;                        // leaves when the work stops: this walker, along Home (from the spot to where he goes in)
		TArray<FVector3f> Home;
		float Delay = 3.0f;
		// state
		float Amt = 0.0f, Away = 0.0f, Idle = 0.0f, WalkPhase = 0.0f, WalkAmt = 0.0f, FadeWork = 1.0f, FadeWalk = 0.0f, WalkYaw = 0.0f;
		bool bStarted = false;
	};

	/** A stop on a round: what changes on arriving there, and how long he stands. */
	struct FStop
	{
		int32 At = 0;
		float Pause = 2.0f;
		int8 Mesh = -1;         // from here on drawn as model 0 or 1 (-1: as before)
		int8 Trailer = -1;      // 1: the trailer is hooked on here, 0: left here (-1: as before)
		bool bIdle = false;     // where he waits while the place does not work
	};

	/** A man or a horse who walks a round (a closed line of points), stopping here and there. */
	struct FLoop
	{
		TArray<FVector3f> Pts;
		TArray<FStop> Stops;
		int32 MeshA = ManD, MeshB = -1, Trailer = -1, Companion = -1;
		FVector2f CompOff = FVector2f(0.9f, -0.8f);     // the companion: metres ahead and to the left
		float Speed = 1.1f, Stride = 1.5f, Turn = 7.0f, Hitch = 1.45f, TrailLen = 5.6f;
		// state
		int32 Seg = 0, Cur = 0, Mode = 0;       // mode 0 holding at the idle stop, 1 standing at a stop, 2 walking
		float U = 0.0f, Pause = 0.0f, FadeA = 1.0f, FadeB = 0.0f, TrailFade = 0.0f, Phase = 0.0f, CompPhase = 0.0f, Amt = 0.0f, Yaw = 0.0f;
		bool bTrailer = false, bStarted = false;
		FVector3f Pos = FVector3f::ZeroVector, TrailPos = FVector3f::ZeroVector;
		FVector2f Rear = FVector2f::ZeroVector;
		float TrailYaw = 0.0f;
	};

	/** A rigid part the game moves. Kind 0: turns about its own axle (along Y) at At. 1: slides, made in place, to and fro
	 *  along Travel as a sine. 2: slides from its place to + Travel and back, waiting at both ends. 3: turns to and fro.
	 *  Step 4a: 4: turns about the axis Travel (Blender, unit) through At, its origin (the kiln drum). */
	struct FPart
	{
		int32 Mesh = MillWheel, Kind = 0;
		FVector3f At = FVector3f::ZeroVector, Travel = FVector3f::ZeroVector;
		float Rate = 1.0f;
		bool bAlways = false;   // step 4a: moves whenever its place is awake, not only while it works (the oil wells nod)
		float Phase = 0.0f;     // step 4a: where in its stroke it begins (two pump jacks never nod in step)
		// state
		float Speed = 0.0f, T = 0.0f;
	};

	struct FCrane
	{
		bool bHas = false;
		FVector3f Pivot = FVector3f::ZeroVector;
		float Out = 0.0f, Rest = 150.0f, Bank = 90.0f;      // the jib's yaw over the bank's edge, at rest, and along the bank (where an unloaded load is put down)
		// state
		int32 Mode = 0;         // 0 at rest, 1 turning to the pick, 2 swinging
		float Yaw = 150.0f, Drop = 2.5f, U = 0.0f, Load = 0.0f;
		float PickYaw = 0.0f, PlaceYaw = 0.0f, DPick = 4.5f, DPlace = 3.0f;
		int32 Good = 0, Want = 0, WantGood = 0;     // want: 1 a train loads, -1 a train unloads, 0 nothing
		double WantUntil = -1e9;
		bool bInit = false;
	};

	struct FCrew
	{
		uint64 Key = 0;
		FName Model;
		EWbSiteKind Kind = EWbSiteKind::Camp;
		uint32 Id = 0;
		int32 Site = -1;        // index into FWbChain::Sites()
		FTransform Xf;
		float SiteYaw = 0.0f;   // Unreal degrees
		bool bWork = false;
		float PileTop = 0.0f;   // metres: how high its pile stands (where the crane's hook goes down to)
		float Fade = 1.0f, FadeTo = 1.0f;   // a building site's men come with the site and go when the house stands
		bool bNear = true;                  // in or near the view: only then are its men drawn and its parts moved on screen
		TArray<FTransform> PartXf;          // its parts as last drawn (kept while it is out of view, so nothing is touched)
		TArray<FSpot> Spots;
		TArray<FLoop> Loops;
		TArray<FPart> Parts;
		FCrane Crane;

		FVector W(const FVector3f& L) const { return Xf.TransformPosition(FVector(L.X * 100.0, -L.Y * 100.0, L.Z * 100.0)); }
		float WYaw(float Deg) const { return SiteYaw - Deg; }
	};

	FSpot Spot(int32 Mesh, FVector3f Anchor, FVector2f Off, float Yaw, float Rate, float Phase0 = 0.0f, uint8 Group = 0)
	{
		FSpot S; S.Mesh = Mesh; S.Anchor = Anchor; S.Off = Off; S.Yaw = Yaw; S.Rate = Rate; S.Phase0 = Phase0; S.Group = Group;
		return S;
	}
	FStop Stop(int32 At, float Pause, int8 Mesh, int8 Trailer, bool bIdle = false)
	{
		FStop S; S.At = At; S.Pause = Pause; S.Mesh = Mesh; S.Trailer = Trailer; S.bIdle = bIdle;
		return S;
	}

	// ---- the woodcutters' camp (wk_camp, art/blender/tiles/works.py camp()): the wood at -X, the pile and the bank at +X;
	// a felled trunk lies from (-14.5, -6.5) to (-5, -7.5); the hut's door at (-4.5, 9) ----
	void BuildCamp(FCrew& C)
	{
		// two sawyers across the trunk, the saw between them
		const FVector3f Cut(-12.0f, -6.76f, 0.0f);
		FSpot A = Spot(SawyerA, Cut, FVector2f(0.0f, -1.58f), 90.0f, 0.75f);
		A.WalkMesh = ManB;
		A.Home = { FVector3f(-12.0f, -8.8f, 0), FVector3f(-8.5f, -8.9f, 0), FVector3f(-4.6f, -8.9f, 0), FVector3f(-4.4f, -6.2f, 0), FVector3f(-5.5f, 2.0f, 0), FVector3f(-4.6f, 5.0f, 0),
			FVector3f(-4.0f, 7.2f, 0), FVector3f(-4.35f, 9.0f, 0) };
		A.Delay = 2.5f;
		FSpot B = Spot(SawyerB, Cut, FVector2f(0.0f, 1.58f), -90.0f, 0.75f, 0.5f);
		B.WalkMesh = ManD;
		B.Home = { FVector3f(-12.0f, -4.9f, 0), FVector3f(-7.4f, -4.6f, 0), FVector3f(-6.6f, 2.0f, 0), FVector3f(-4.8f, 5.0f, 0), FVector3f(-4.0f, 7.2f, 0), FVector3f(-4.35f, 9.0f, 0) };
		B.Delay = 4.5f;
		FSpot Saw = Spot(Crosscut, FVector3f(Cut.X, Cut.Y, -0.1f), FVector2f::ZeroVector, 90.0f, 0.75f);
		Saw.With0 = 0; Saw.With1 = 1;
		C.Spots.Add(A); C.Spots.Add(B); C.Spots.Add(Saw);
		// an axeman limbing the same trunk further along
		C.Spots.Add(Spot(Axeman, FVector3f(-7.5f, -7.24f, 0.0f), FVector2f(0.0f, 1.0f), -90.0f, 0.5f, 0.3f));
		// a man on the bank rolling logs up the skids
		C.Spots.Add(Spot(Lifter, FVector3f(13.6f, -3.0f, 1.12f), FVector2f::ZeroVector, 180.0f, 0.22f, 0.1f));
		// a man on the bank at the crane, working with it
		C.Spots.Add(Spot(Lifter, FVector3f(14.7f, 3.4f, 1.12f), FVector2f::ZeroVector, 0.0f, 0.2f, -0.25f, 1));
		// the horse: hitched at the wood's edge, drags the log along the camp's south side (clear of the hut, the cart and
		// the saw bench) to the pile's end, leaves it there, turns and comes back; its man walks at its head
		FLoop H;
		H.MeshA = Horse; H.Trailer = DragLog; H.Companion = ManB;
		H.Speed = 0.95f; H.Stride = 1.9f; H.Turn = 3.5f;
		H.Pts = { FVector3f(-14.0f, -12.6f, 0), FVector3f(-2.0f, -12.6f, 0), FVector3f(5.0f, -12.3f, 0), FVector3f(9.0f, -12.2f, 0), FVector3f(10.6f, -12.4f, 0), FVector3f(11.1f, -13.2f, 0),
			FVector3f(10.4f, -13.9f, 0), FVector3f(-13.5f, -13.8f, 0), FVector3f(-15.2f, -13.7f, 0), FVector3f(-15.7f, -13.1f, 0), FVector3f(-15.2f, -12.6f, 0) };
		H.Stops = { Stop(0, 4.0f, -1, 1, true), Stop(3, 4.5f, -1, 0) };
		C.Loops.Add(H);
		C.Crane.bHas = true; C.Crane.Pivot = FVector3f(14.0f, 6.0f, 1.1f); C.Crane.Out = 0.0f; C.Crane.Rest = 150.0f; C.Crane.Bank = 90.0f;
	}

	// ---- the sawmill (wk_sawmill, works.py sawmill()): the pond and the log deck at -X, the shed in the middle (floor
	// 0.9), the timber yard at +X, the bank along -Y ----
	void BuildMill(FCrew& C)
	{
		// poling logs to the slip from the pond's kerb
		C.Spots.Add(Spot(Poler, FVector3f(-12.25f, 3.4f, 0.35f), FVector2f::ZeroVector, 180.0f, 0.3f));
		// at the log deck
		C.Spots.Add(Spot(Lifter, FVector3f(-10.4f, -7.6f, 0.0f), FVector2f::ZeroVector, 180.0f, 0.2f, 0.4f));
		// stacking in the yard
		C.Spots.Add(Spot(Lifter, FVector3f(15.0f, -5.8f, 0.0f), FVector2f::ZeroVector, -90.0f, 0.24f, 0.7f));
		// on the bank at the crane
		C.Spots.Add(Spot(Lifter, FVector3f(11.7f, -14.3f, 1.12f), FVector2f::ZeroVector, -90.0f, 0.2f, -0.25f, 1));
		// planks from the shed's end to the yard and back
		FLoop L;
		L.MeshA = ManD; L.MeshB = Carrier;
		L.Speed = 1.15f;
		L.Pts = { FVector3f(9.8f, -3.0f, 0), FVector3f(10.5f, -4.4f, 0), FVector3f(10.5f, -8.2f, 0), FVector3f(11.0f, -8.6f, 0), FVector3f(10.0f, -8.0f, 0), FVector3f(9.9f, -4.2f, 0) };
		L.Stops = { Stop(0, 2.5f, 1, -1, true), Stop(3, 2.5f, 0, -1) };
		C.Loops.Add(L);
		// the saw's sash and its flywheel (art-age)
		FPart Saw; Saw.Mesh = MillSaw; Saw.Kind = 1; Saw.Travel = FVector3f(0, 0, 0.30f); Saw.Rate = 2.0f;
		FPart Wheel; Wheel.Mesh = MillWheel; Wheel.Kind = 0; Wheel.At = FVector3f(-0.1f, -4.75f, 1.9f); Wheel.Rate = 1.0f;
		C.Parts.Add(Saw); C.Parts.Add(Wheel);
		C.Crane.bHas = true; C.Crane.Pivot = FVector3f(14.0f, -13.9f, 1.1f); C.Crane.Out = -90.0f; C.Crane.Rest = 60.0f; C.Crane.Bank = -180.0f;
	}

	// ---- the coal pit, the ore mine, the ironworks (the notes of step 2b-assets on n3-art): their moving parts and cranes ----
	void BuildPit(FCrew& C)
	{
		// the winding wheel over the shaft: to and fro as the cage goes down and comes up
		FPart Wheel; Wheel.Mesh = PitWheel; Wheel.Kind = 3; Wheel.At = FVector3f(-2.0f, -3.0f, 11.2f); Wheel.Travel = FVector3f(4.0f * PI, 0, 0); Wheel.Rate = 0.08f;
		C.Parts.Add(Wheel);
		C.Crane.bHas = true; C.Crane.Pivot = FVector3f(13.4f, -12.6f, 0.0f); C.Crane.Out = 0.0f; C.Crane.Rest = 150.0f; C.Crane.Bank = 90.0f;
		// a man shovelling at the heap's edge, one with a barrow along the yard's way, one at the crane
		C.Spots.Add(Spot(Shoveler, FVector3f(0.0f, 8.0f, 0.0f), FVector2f::ZeroVector, 0.0f, 0.4f));
		C.Spots.Add(Spot(Lifter, FVector3f(11.6f, -12.0f, 0.0f), FVector2f::ZeroVector, 0.0f, 0.2f, -0.25f, 1));
		FLoop B;
		B.MeshA = Barrow; B.Speed = 1.0f;
		B.Pts = { FVector3f(-3.0f, -7.6f, 0), FVector3f(4.0f, -8.4f, 0), FVector3f(9.6f, -8.8f, 0), FVector3f(9.8f, -10.4f, 0), FVector3f(4.0f, -10.4f, 0), FVector3f(-2.6f, -9.6f, 0), FVector3f(-3.6f, -8.6f, 0) };
		B.Stops = { Stop(0, 3.0f, -1, -1, true), Stop(3, 2.5f, -1, -1) };
		C.Loops.Add(B);
	}
	void BuildMine(FCrew& C)
	{
		// a tub out of the adit along the tramway to the bin and back
		FPart Tub; Tub.Mesh = MineTub; Tub.Kind = 2; Tub.Travel = FVector3f(13.5f, 0, 0); Tub.Rate = 0.07f;
		C.Parts.Add(Tub);
		C.Crane.bHas = true; C.Crane.Pivot = FVector3f(13.4f, 12.6f, 0.0f); C.Crane.Out = 0.0f; C.Crane.Rest = 210.0f; C.Crane.Bank = 270.0f;
		// the smith at his anvil outside the smithy, a man at the crane
		C.Spots.Add(Spot(Hammerer, FVector3f(3.55f, -11.4f, 0.0f), FVector2f::ZeroVector, 180.0f, 0.9f));
		C.Spots.Add(Spot(Lifter, FVector3f(14.8f, 14.2f, 0.0f), FVector2f::ZeroVector, -90.0f, 0.2f, -0.25f, 1));
	}
	void BuildIron(FCrew& C)
	{
		// the furnace hoist's skip up the incline and down again
		FPart Skip; Skip.Mesh = IronSkip; Skip.Kind = 2; Skip.Travel = FVector3f(13.0f, 0, 16.4f); Skip.Rate = 0.05f;
		C.Parts.Add(Skip);
		C.Crane.bHas = true; C.Crane.Pivot = FVector3f(25.0f, -21.9f, 1.1f); C.Crane.Out = -90.0f; C.Crane.Rest = 60.0f; C.Crane.Bank = -180.0f;
		// men shovelling at the mouths of the ore and the coal bay, one with a barrow between the coal bay and the skip's
		// foot, one stacking in the iron yard, one before the casting shed's arches, one on the bank at the crane
		C.Spots.Add(Spot(Shoveler, FVector3f(-18.6f, 14.5f, 0.0f), FVector2f::ZeroVector, 180.0f, 0.4f));
		C.Spots.Add(Spot(Shoveler, FVector3f(-18.6f, -10.5f, 0.0f), FVector2f::ZeroVector, 180.0f, 0.36f, 0.5f));
		C.Spots.Add(Spot(Lifter, FVector3f(21.6f, -2.0f, 0.0f), FVector2f::ZeroVector, 0.0f, 0.22f, 0.3f));
		C.Spots.Add(Spot(Hammerer, FVector3f(10.0f, -6.6f, 0.0f), FVector2f::ZeroVector, 90.0f, 0.8f, 0.2f));
		C.Spots.Add(Spot(Lifter, FVector3f(22.6f, -21.6f, 1.12f), FVector2f::ZeroVector, -90.0f, 0.2f, -0.25f, 1));
		FLoop B;
		B.MeshA = Barrow; B.Speed = 1.0f;
		B.Pts = { FVector3f(-18.1f, -6.0f, 0), FVector3f(-18.1f, 0.0f, 0), FVector3f(-18.5f, 0.6f, 0), FVector3f(-18.9f, 0.0f, 0), FVector3f(-18.9f, -6.0f, 0), FVector3f(-18.5f, -6.6f, 0) };
		B.Stops = { Stop(0, 3.0f, -1, -1, true), Stop(2, 2.5f, -1, -1) };
		C.Loops.Add(B);
	}

	// ---- step 4a: the third age's works (the notes of step 4a-third-age section 15; the art's pivots in 4a-status-art.md,
	// read through life.oil_beam_* and life.kiln_* until they are known: Blender metres in the works' frame) ----
	void BuildOilWell(FCrew& C)
	{
		// two pump jacks, each beam rocking about its A-frame's top, about 6 s a nod, never in step
		const FWbTune& T = FWbTune::Get();
		// (s4a-art's sidecar wk_oilwell.json: the beams' pivots, swing 11 degrees: more and the horse head dips into the wellhead)
		const FLinearColor A = T.C(TEXT("life.oil_beam_a_m"), FLinearColor(-5.5f, 7.0f, 7.02f)), B = T.C(TEXT("life.oil_beam_b_m"), FLinearColor(-5.5f, -7.5f, 7.02f));
		const float Swing = FMath::DegreesToRadians(T.F(TEXT("life.oil_beam_deg"), 11.0f)), Rate = 1.0f / FMath::Max(1.0f, T.F(TEXT("life.oil_nod_s"), 6.0f));
		for (int32 k = 0; k < 2; ++k)
		{
			const FLinearColor& P = k == 0 ? A : B;
			FPart Beam; Beam.Mesh = OilBeam; Beam.Kind = 3; Beam.At = FVector3f(P.R, P.G, P.B); Beam.Travel = FVector3f(Swing, 0, 0); Beam.Rate = Rate * (k == 0 ? 1.0f : 1.07f);
			Beam.bAlways = true; Beam.Phase = k == 0 ? 0.0f : 0.37f + 0.1f * float(C.Id % 5u);
			C.Parts.Add(Beam);
		}
		// a man at the rack while a train loads (the crane contract's rack at +X)
		C.Crane.bHas = true; C.Crane.Pivot = FVector3f(13.4f, 12.6f, 0.0f); C.Crane.Out = 0.0f; C.Crane.Rest = 210.0f; C.Crane.Bank = 270.0f;     // (s4a-art: as the ore mine's)
		C.Spots.Add(Spot(Lifter, FVector3f(14.8f, 14.2f, 0.0f), FVector2f::ZeroVector, -90.0f, 0.2f, -0.25f, 1));
	}
	void BuildRefinery(FCrew& C)
	{
		// men on the loading bank along -Y and at the control house; the crane at the bank
		C.Crane.bHas = true; C.Crane.Pivot = FVector3f(25.0f, -21.9f, 1.1f); C.Crane.Out = -90.0f; C.Crane.Rest = 60.0f; C.Crane.Bank = -180.0f;
		C.Spots.Add(Spot(Lifter, FVector3f(22.6f, -21.6f, 1.12f), FVector2f::ZeroVector, -90.0f, 0.2f, -0.25f, 1));
		C.Spots.Add(Spot(Hammerer, FVector3f(-8.0f, -12.0f, 0.0f), FVector2f::ZeroVector, 90.0f, 0.5f, 0.3f));
	}
	void BuildCement(FCrew& C)
	{
		// the kiln drum turns slowly while it works; men shovelling at the clay and the coal bay; the crane at the shed
		const FWbTune& T = FWbTune::Get();
		// (s4a-art's contract: the drum at (-4, 4, 4.6), along +Y rising about 5 degrees; about 20 s a round)
		const FLinearColor K = T.C(TEXT("life.kiln_m"), FLinearColor(-4.0f, 4.0f, 4.6f));
		FPart Drum; Drum.Mesh = KilnDrum; Drum.Kind = 4; Drum.At = FVector3f(K.R, K.G, K.B); Drum.Travel = FVector3f(0.0f, 0.9961f, 0.0885f); Drum.Rate = 1.0f / FMath::Max(1.0f, T.F(TEXT("life.kiln_turn_s"), 20.0f));
		C.Parts.Add(Drum);
		C.Crane.bHas = true; C.Crane.Pivot = FVector3f(19.0f, -29.9f, 1.1f); C.Crane.Out = -90.0f; C.Crane.Rest = 60.0f; C.Crane.Bank = -180.0f;
		C.Spots.Add(Spot(Shoveler, FVector3f(-18.6f, 14.5f, 0.0f), FVector2f::ZeroVector, 180.0f, 0.4f));
		C.Spots.Add(Spot(Shoveler, FVector3f(-18.6f, -10.5f, 0.0f), FVector2f::ZeroVector, 180.0f, 0.36f, 0.5f));
		C.Spots.Add(Spot(Lifter, FVector3f(16.6f, -29.6f, 1.12f), FVector2f::ZeroVector, -90.0f, 0.2f, -0.25f, 1));
	}

	// ---- step 3: the second age's works (s3-art's contract, the notes of step 3: cranes and bays) ----
	void BuildClay(FCrew& C)
	{
		// the clay pit: the crane at the loading stage (as the ore mine's), a man digging on the clay face, one at the crane
		C.Crane.bHas = true; C.Crane.Pivot = FVector3f(13.4f, 12.6f, 0.0f); C.Crane.Out = 0.0f; C.Crane.Rest = 210.0f; C.Crane.Bank = 270.0f;
		C.Spots.Add(Spot(Shoveler, FVector3f(-8.0f, 4.0f, 0.0f), FVector2f::ZeroVector, 180.0f, 0.4f));
		C.Spots.Add(Spot(Shoveler, FVector3f(-6.5f, -5.0f, 0.0f), FVector2f::ZeroVector, 200.0f, 0.36f, 0.5f));
		C.Spots.Add(Spot(Lifter, FVector3f(14.8f, 14.2f, 0.0f), FVector2f::ZeroVector, -90.0f, 0.2f, -0.25f, 1));
	}
	void BuildBrick(FCrew& C)
	{
		// the brickworks: the crane on the loading bank, men at the clay bay and stacking the fired bricks
		C.Crane.bHas = true; C.Crane.Pivot = FVector3f(19.0f, -21.9f, 1.1f); C.Crane.Out = -90.0f; C.Crane.Rest = 60.0f; C.Crane.Bank = -180.0f;
		C.Spots.Add(Spot(Shoveler, FVector3f(-13.2f, -14.0f, 0.0f), FVector2f::ZeroVector, 180.0f, 0.4f));
		C.Spots.Add(Spot(Lifter, FVector3f(14.2f, -6.0f, 0.0f), FVector2f::ZeroVector, 0.0f, 0.22f, 0.3f));
		C.Spots.Add(Spot(Lifter, FVector3f(16.6f, -21.6f, 1.12f), FVector2f::ZeroVector, -90.0f, 0.2f, -0.25f, 1));
	}
	void BuildSteel(FCrew& C)
	{
		// the steelworks: the gantry crane's place on the bank (the ironworks'), men at the iron and the coal bay, one at
		// the converter's pit
		C.Crane.bHas = true; C.Crane.Pivot = FVector3f(25.0f, -21.9f, 1.1f); C.Crane.Out = -90.0f; C.Crane.Rest = 60.0f; C.Crane.Bank = -180.0f;
		C.Spots.Add(Spot(Shoveler, FVector3f(-18.6f, 12.5f, 0.0f), FVector2f::ZeroVector, 180.0f, 0.4f));
		C.Spots.Add(Spot(Shoveler, FVector3f(-18.6f, -10.5f, 0.0f), FVector2f::ZeroVector, 180.0f, 0.36f, 0.5f));
		C.Spots.Add(Spot(Hammerer, FVector3f(3.0f, -13.6f, 0.0f), FVector2f::ZeroVector, 90.0f, 0.8f, 0.2f));
		C.Spots.Add(Spot(Lifter, FVector3f(22.6f, -21.6f, 1.12f), FVector2f::ZeroVector, -90.0f, 0.2f, -0.25f, 1));
	}

	// ---- a town's building site (tw_site_s, tw_site_l: the places are their sidecars' "workers"; a piece of street has
	// no model): a few men until the house stands ----
	void BuildSite(FCrew& C, int32 Kind, int32 Size)
	{
		if (Kind == 2)
		{
			C.Spots.Add(Spot(Shoveler, FVector3f(-2.0f, 1.5f, 0.0f), FVector2f::ZeroVector, 30.0f, 0.4f));
			C.Spots.Add(Spot(Shoveler, FVector3f(2.0f, -1.5f, 0.0f), FVector2f::ZeroVector, 200.0f, 0.36f, 0.4f));
		}
		else if (Size == 0)
		{
			C.Spots.Add(Spot(Hammerer, FVector3f(6.48f, -1.6f, 1.97f), FVector2f::ZeroVector, 180.0f, 0.9f));
			C.Spots.Add(Spot(Lifter, FVector3f(3.95f, -5.1f, 1.97f), FVector2f::ZeroVector, 90.0f, 0.22f, 0.3f));
			C.Spots.Add(Spot(Shoveler, FVector3f(-0.2f, -0.4f, 0.0f), FVector2f::ZeroVector, 180.0f, 0.4f, 0.6f));
			// a man with a barrow between the gap in the road's rail and the sand, along the plot's free side
			FLoop B;
			B.MeshA = Barrow; B.Speed = 1.0f;
			B.Pts = { FVector3f(7.0f, 5.9f, 0), FVector3f(0.0f, 5.9f, 0), FVector3f(-2.6f, 5.6f, 0), FVector3f(-2.0f, 6.3f, 0), FVector3f(0.0f, 6.45f, 0), FVector3f(6.6f, 6.45f, 0) };
			B.Stops = { Stop(0, 3.0f, -1, -1, true), Stop(2, 3.0f, -1, -1) };
			C.Loops.Add(B);
		}
		else
		{
			C.Spots.Add(Spot(Hammerer, FVector3f(6.5f, -4.0f, 5.08f), FVector2f::ZeroVector, 180.0f, 0.9f));
			C.Spots.Add(Spot(Lifter, FVector3f(6.5f, 3.0f, 3.08f), FVector2f::ZeroVector, 180.0f, 0.22f, 0.3f));
			C.Spots.Add(Spot(Shoveler, FVector3f(-1.0f, -1.2f, 0.0f), FVector2f::ZeroVector, 180.0f, 0.4f, 0.6f));
			C.Spots.Add(Spot(Lifter, FVector3f(6.3f, 1.6f, 0.0f), FVector2f::ZeroVector, 0.0f, 0.2f, 0.8f));
		}
		C.bWork = true;
	}

	/** Which model a site is (game-age's FWbSite::KindId: camp, pit, mine, sawmill, ironworks). */
	FName ModelOf(const FWbSite& S)
	{
		if (S.KindId == TEXT("coal_pit")) { return TEXT("pit"); }
		if (S.KindId == TEXT("ore_mine")) { return TEXT("mine"); }
		if (!S.KindId.IsNone()) { return S.KindId; }
		return S.Kind == EWbSiteKind::Works ? FName(TEXT("sawmill")) : FName(TEXT("camp"));
	}

	/** The crane's swing: u 0..1 gives how far it has turned from the pick to the place (0..1), the chain's drop in
	 *  metres and how much of the load hangs on the hook (0..1). Down at the pick, hook on, up, turn, down, let go, up,
	 *  turn back. */
	void CraneAt(float U, float DPick, float DPlace, float Up, float& F, float& Drop, float& Load)
	{
		auto S = [](float A, float B, float X) { return FMath::SmoothStep(A, B, X); };
		F = S(0.30f, 0.56f, U) - S(0.84f, 1.0f, U);
		if (U < 0.20f) { Drop = FMath::Lerp(Up, DPick, S(0.0f, 0.12f, U)); }
		else if (U < 0.56f) { Drop = FMath::Lerp(DPick, Up, S(0.20f, 0.34f, U)); }
		else if (U < 0.78f) { Drop = FMath::Lerp(Up, DPlace, S(0.56f, 0.70f, U)); }
		else { Drop = FMath::Lerp(DPlace, Up, S(0.78f, 0.88f, U)); }
		Load = S(0.12f, 0.17f, U) * (1.0f - S(0.70f, 0.76f, U));
	}
}

struct FWbWorksLifeState
{
	TArray<FCrew> Crews;
	TArray<FCrew> Builds;                   // a town's building sites, by FWbBuildSite::Id (Key)
	uint32 SitesKey = 0;
	bool bBuilt = false;
	TArray<uint8> Tried;                    // per mesh: looked for
	TArray<FWbMotion> Motion;
	TArray<TArray<FTransform>> X;
	TArray<TArray<float>> Cd;
	TArray<TArray<FTransform>> LastParts;      // per mesh: what was last handed to the component (figures and parts)
	TArray<TArray<float>> LastCd;
	double MatTime = 0.0;                       // the materials' clock (the world's seconds, every 240 s again)
	TMap<uint32, TMap<int32, int32>> TrainTotals;   // per train, per good: aboard at the last look
	float PollClock = 0.0f;
	double Clock = 0.0;
	FString Settings;
	FIntVector4 Counts = FIntVector4(0, 0, 0, 0);
	bool bFiguresCleared = false;
	float SMan = 1.3f, SBig = 1.15f, ZMan = 1.0f, ZBig = 1.0f;
	FVector Focus = FVector::ZeroVector;    // where the camera looks (Unreal units)
	double NearUU = 1e9;                    // how far from it a place still counts as in view
};

AWbWorksLife::AWbWorksLife()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	St = new FWbWorksLifeState();
}

void AWbWorksLife::BeginDestroy()
{
	delete St;
	St = nullptr;
	Super::BeginDestroy();
}

AWbWorksLife* AWbWorksLife::Get(UWorld* World)
{
	if (!World) { return nullptr; }
	if (GWorksLife.IsValid() && GWorksLife->GetWorld() == World) { return GWorksLife.Get(); }
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AWbWorksLife* L = World->SpawnActor<AWbWorksLife>(FVector::ZeroVector, FRotator::ZeroRotator, P);
	GWorksLife = L;
	return L;
}

FIntVector4 AWbWorksLife::Counts() const
{
	return St ? St->Counts : FIntVector4(0, 0, 0, 0);
}

UInstancedStaticMeshComponent* AWbWorksLife::Comp(int32 Mesh)
{
	if (Ism.Num() != NMesh) { Ism.SetNum(NMesh); St->Tried.Init(0, NMesh); St->Motion.SetNum(NMesh); St->X.SetNum(NMesh); St->Cd.SetNum(NMesh); St->LastParts.SetNum(NMesh); St->LastCd.SetNum(NMesh); }
	if (Ism[Mesh] || St->Tried[Mesh]) { return Ism[Mesh]; }
	St->Tried[Mesh] = 1;
	const FWbTune& T = FWbTune::Get();
	FWbAssets& Assets = Game->Assets();
	UStaticMesh* SM = nullptr;
	if (Assets.HasArt(GNames[Mesh])) { SM = Assets.Mesh(GNames[Mesh]); }
	else if (Mesh >= NFig && T.F(TEXT("life.works_standins"), 0.0f) > 0.5f)
	{
		// plain shapes of our own for filming the motion before the art is in (never in a package: off by default)
		FWbKit K;
		const FColor Timber(120, 92, 62), Iron(58, 60, 66), Steel(170, 174, 180), Bark(96, 72, 50), Plank(200, 168, 120), Coal(40, 40, 44), Ore(140, 84, 62);
		switch (Mesh)
		{
		case CraneJib:
			K.Box(FVector3f(0, 0, 2.6f), FVector3f(0.5f, 0.5f, 5.2f), Timber);
			for (int32 i = 0; i < 8; ++i) { K.Box(FVector3f(0.3f + i * 0.575f, 0, 5.0f + i * 0.075f), FVector3f(0.62f, 0.26f, 0.26f), Timber); }
			K.Box(FVector3f(-1.0f, 0, 1.4f), FVector3f(1.2f, 0.9f, 0.9f), Iron);
			break;
		case CraneChain: K.Box(FVector3f(0, 0, -0.5f), FVector3f(0.06f, 0.06f, 1.0f), Iron); break;
		case CraneHook: K.Box(FVector3f(0, 0, -0.3f), FVector3f(0.22f, 0.12f, 0.6f), Iron); break;
		case LoadLogs: K.Box(FVector3f(0, -0.22f, -0.9f), FVector3f(2.4f, 0.4f, 0.4f), Bark); K.Box(FVector3f(0, 0.22f, -0.9f), FVector3f(2.4f, 0.4f, 0.4f), Bark); break;
		case LoadTimber: K.Box(FVector3f(0, 0, -0.9f), FVector3f(2.4f, 0.7f, 0.5f), Plank); break;
		case LoadCoal: K.Box(FVector3f(0, 0, -0.9f), FVector3f(1.1f, 0.9f, 0.8f), Coal); break;
		case LoadOre: K.Box(FVector3f(0, 0, -0.9f), FVector3f(1.1f, 0.9f, 0.8f), Ore); break;
		case LoadIron: K.Box(FVector3f(0, 0, -0.9f), FVector3f(2.2f, 0.5f, 0.3f), Iron); break;
		case MillSaw: K.Box(FVector3f(-1.0f, 1.0f, 2.6f), FVector3f(0.2f, 1.7f, 1.85f), Steel); break;
		case MillWheel: case PitWheel:
			K.Box(FVector3f(0, 0, 0), FVector3f(Mesh == PitWheel ? 3.0f : 2.8f, 0.12f, 0.14f), Iron);
			K.Box(FVector3f(0, 0, 0), FVector3f(0.14f, 0.12f, Mesh == PitWheel ? 3.0f : 2.8f), Iron);
			break;
		case MineTub: K.Box(FVector3f(-3.0f, -2.0f, 4.5f), FVector3f(1.4f, 0.9f, 1.0f), Iron); break;
		case IronSkip: K.Box(FVector3f(-17.0f, 2.0f, 1.6f), FVector3f(2.0f, 1.6f, 1.4f), Iron); break;
		default: break;
		}
		SM = K.Build(GetTransientPackage(), Assets.LitMaterial());
		OwnMeshes.Add(SM);
	}
	if (!SM) { return nullptr; }
	UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(this);
	C->SetupAttachment(RootComponent);
	C->SetStaticMesh(SM);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetMobility(EComponentMobility::Movable);
	if (Mesh < NFig)
	{
		C->SetCastShadow(T.F(TEXT("life.people_shadows"), 1.0f) > 0.5f);
		C->NumCustomDataFloats = 4;
		C->bAffectDistanceFieldLighting = false;
	}
	C->RegisterComponent();
	if (IsMan(Mesh))
	{
		// working clothes are dull: lifted a little, as the people's (life.people_vcpow)
		if (UMaterialInstanceDynamic* Mid = C->CreateDynamicMaterialInstance(0)) { Mid->SetScalarParameterValue(TEXT("VcPow"), T.F(TEXT("life.people_vcpow"), 0.8f)); }
	}
	Ism[Mesh] = C;
	return C;
}

// ------------------------------------------------------------------------------------------------------ the crews

void AWbWorksLife::Rebuild()
{
	const FWbChain& Ch = Game->Chain();
	const FWbTune& T = FWbTune::Get();
	uint32 Key = 17u;
	for (const FWbSite& S : Ch.Sites())
	{
		if (S.Kind == EWbSiteKind::Station) { continue; }
		Key = HashCombineFast(Key, GetTypeHash(S.Tiles.Min) ^ (uint32(S.Kind) << 28) ^ (uint32(S.Turn) << 24) ^ (S.Id * 2654435761u) ^ uint32(S.WorksKind + 1) * 977u ^ GetTypeHash(S.KindId));
	}
	const FString Sig = FString::Printf(TEXT("%g %g %g %g %g %g %g"), T.F(TEXT("life.works"), 1.0f), T.F(TEXT("life.works_camp"), 1.0f), T.F(TEXT("life.works_mill"), 1.0f), T.F(TEXT("life.works_standins"), 0.0f),
		T.F(TEXT("life.works_pit"), 1.0f), T.F(TEXT("life.works_mine"), 1.0f), T.F(TEXT("life.works_iron"), 1.0f));
	if (St->bBuilt && Key == St->SitesKey && Sig == St->Settings)
	{
		// the sites' order may shift: find each crew's site again
		for (FCrew& C : St->Crews)
		{
			if (Ch.Sites().IsValidIndex(C.Site) && Ch.Sites()[C.Site].Kind == C.Kind && Ch.Sites()[C.Site].Id == C.Id) { continue; }
			C.Site = -1;
			for (int32 i = 0; i < Ch.Sites().Num(); ++i) { if (Ch.Sites()[i].Kind == C.Kind && Ch.Sites()[i].Id == C.Id) { C.Site = i; break; } }
		}
		return;
	}
	const bool bSwitched = Sig != St->Settings;
	if (bSwitched && St->Tried.Num()) { for (int32 m = NFig; m < NMesh; ++m) { if (!Ism[m]) { St->Tried[m] = 0; } } }     // stand-ins switched: look again
	St->bBuilt = true;
	St->SitesKey = Key;
	St->Settings = Sig;
	TArray<FCrew> Old = MoveTemp(St->Crews);
	if (bSwitched) { Old.Reset(); }      // a switch changed: every crew made again
	St->Crews.Reset();
	const bool bOn = T.F(TEXT("life.works"), 1.0f) > 0.5f;
	const AWbLand* Land = Game->GetLand();
	int32 Figures = 0;
	for (int32 i = 0; i < Ch.Sites().Num(); ++i)
	{
		const FWbSite& S = Ch.Sites()[i];
		if (S.Kind == EWbSiteKind::Station) { continue; }
		const uint64 CrewKey = (uint64(S.Kind) << 60) ^ (uint64(S.Id) << 24) ^ (uint64(uint32(S.Tiles.Min.X) & 0x3FFu) << 14) ^ (uint64(uint32(S.Tiles.Min.Y) & 0x3FFu) << 4) ^ uint64(S.Turn & 3);
		const double Cx = (S.Tiles.Min.X + S.Tiles.Max.X) * 0.5, Cy = (S.Tiles.Min.Y + S.Tiles.Max.Y) * 0.5;
		const float Yaw = float(Wb::YawFromMapDeg(90.0 * (S.Turn & 3)));
		const FTransform Xf(FRotator(0.0, Yaw, 0.0), Wb::ToUE(Cx, Cy, Land->SurfaceLevel(Cx, Cy)));
		if (FCrew* Was = Old.FindByPredicate([CrewKey](const FCrew& C) { return C.Key == CrewKey; }))
		{
			// it stands as it stood: its men carry on where they were
			Was->Site = i; Was->Xf = Xf; Was->SiteYaw = Yaw;
			St->Crews.Add(MoveTemp(*Was));
		}
		else
		{
			FCrew C;
			C.Key = CrewKey; C.Kind = S.Kind; C.Id = S.Id; C.Site = i; C.Xf = Xf; C.SiteYaw = Yaw;
			C.Model = ModelOf(S);
			if (C.Model == TEXT("camp")) { BuildCamp(C); }
			else if (C.Model == TEXT("sawmill")) { BuildMill(C); }
			else if (C.Model == TEXT("pit")) { BuildPit(C); }
			else if (C.Model == TEXT("mine")) { BuildMine(C); }
			else if (C.Model == TEXT("ironworks")) { BuildIron(C); }
			else if (C.Model == TEXT("clay_pit")) { BuildClay(C); }     // step 3
			else if (C.Model == TEXT("brickworks")) { BuildBrick(C); }
			else if (C.Model == TEXT("steelworks")) { BuildSteel(C); }
			else if (C.Model == TEXT("oil_well")) { BuildOilWell(C); }     // step 4a
			else if (C.Model == TEXT("refinery")) { BuildRefinery(C); }
			else if (C.Model == TEXT("cement_works")) { BuildCement(C); }
			C.Fade = C.FadeTo = S.bDormant ? 0.0f : 1.0f;      // a source asleep: nobody there
			St->Crews.Add(MoveTemp(C));
		}
		FCrew& C = St->Crews.Last();
		// the switches take the men away; the parts stay (they are part of the building), only their motion stops
		const TCHAR* Switch = C.Model == TEXT("camp") ? TEXT("life.works_camp") : C.Model == TEXT("sawmill") ? TEXT("life.works_mill") : C.Model == TEXT("pit") ? TEXT("life.works_pit")
			: C.Model == TEXT("mine") ? TEXT("life.works_mine") : TEXT("life.works_iron");
		const bool bMen = bOn && T.F(Switch, 1.0f) > 0.5f;
		if (!bMen) { C.Spots.Reset(); C.Loops.Reset(); }
		Figures += C.Spots.Num() + C.Loops.Num();
	}
	UE_LOG(LogWb, Display, TEXT("LogWb: works life: %d places with a crew, %d men and horses"), St->Crews.Num(), Figures);
}

/** Which trains load and unload where, five times a second: a works' crane swings while a train at a station that
 *  serves it takes on what the works gives or hands over what it takes, and for every change of the counts. */
void AWbWorksLife::Activity()
{
	const FWbChain& Ch = Game->Chain();
	const wbg::Core& Core = Game->Core();
	TMap<uint32, TMap<int32, int32>> Now;
	for (const wbg::Train& Tr : Core.trains(0.0f))
	{
		const FWbTrainCargo Cargo = Ch.TrainCargo(Tr.id);
		if (Cargo.Vehicles.Num() == 0) { continue; }
		TMap<int32, int32>& Tot = Now.Add(Tr.id);
		for (const FWbVehicleLoad& V : Cargo.Vehicles) { if (V.Capacity > 0 && V.Good >= 0) { Tot.FindOrAdd(V.Good) += V.Amount; } }
		if (!Cargo.AtStation) { continue; }
		const FWbSite* Stn = Ch.Site(EWbSiteKind::Station, Cargo.AtStation);
		if (!Stn) { continue; }
		const TMap<int32, int32>* Was = St->TrainTotals.Find(Tr.id);
		for (const TPair<int32, int32>& G : Tot)
		{
			const int32 Before = Was && Was->Contains(G.Key) ? (*Was)[G.Key] : G.Value;
			int32 Dir = G.Value > Before ? 1 : G.Value < Before ? -1 : 0;
			if (Dir == 0 && Cargo.State == EWbCargoState::Loading) { Dir = 1; }
			if (Dir == 0 && Cargo.State == EWbCargoState::Unloading && G.Value > 0) { Dir = -1; }
			if (Dir == 0) { continue; }
			for (FCrew& C : St->Crews)
			{
				if (!C.Crane.bHas || !Ch.Sites().IsValidIndex(C.Site)) { continue; }
				const FWbSite& S = Ch.Sites()[C.Site];
				// does this station serve the place?
				bool bServes = false;
				for (int32 L : S.Linked) { if (Ch.Sites().IsValidIndex(L) && Ch.Sites()[L].Kind == EWbSiteKind::Station && Ch.Sites()[L].Id == Stn->Id) { bServes = true; break; } }
				if (!bServes) { continue; }
				// does the place give (a train loads) or take (a train unloads) this good?
				bool bFits = false;
				if (S.Kind == EWbSiteKind::Works)
				{
					for (const FWbWorksKind& K : Ch.WorksKinds())
					{
						if (K.Index != S.WorksKind) { continue; }
						bFits = Dir > 0 ? K.Makes.Contains(G.Key) : K.Takes.Contains(G.Key);
					}
				}
				else if (Dir > 0) { for (const FWbGoodCount& W : S.Waiting) { bFits |= W.Good == G.Key; } }
				if (!bFits) { continue; }
				C.Crane.Want = Dir; C.Crane.WantGood = G.Key; C.Crane.WantUntil = St->Clock + 1.2;
			}
		}
	}
	St->TrainTotals = MoveTemp(Now);
	// game-age's own list of trains taking goods on or setting them down, with the place they belong to
	for (const FWbLoadingAt& A : Ch.Loading())
	{
		for (FCrew& C : St->Crews)
		{
			if (C.Site != A.Site || !C.Crane.bHas) { continue; }
			C.Crane.Want = A.bLoading ? 1 : -1; C.Crane.WantGood = A.Good; C.Crane.WantUntil = St->Clock + 1.2;
		}
	}
	// a town's building sites: a crew comes with each and goes when its house stands
	const bool bSites = FWbTune::Get().F(TEXT("life.works"), 1.0f) > 0.5f && FWbTune::Get().F(TEXT("life.works_sites"), 1.0f) > 0.5f;
	for (FCrew& B : St->Builds) { B.FadeTo = 0.0f; }
	if (bSites)
	{
		for (const FWbBuildSite& B : Ch.BuildSites())
		{
			if (B.Progress >= 1.0f) { continue; }
			FCrew* Was = St->Builds.FindByPredicate([&B](const FCrew& X) { return X.Key == B.Id; });
			if (!Was)
			{
				FCrew N;
				N.Key = B.Id; N.Model = TEXT("site");
				N.SiteYaw = float(Wb::YawFromMapDeg(B.YawDeg));
				N.Xf = FTransform(FRotator(0.0, N.SiteYaw, 0.0), B.World);
				N.Fade = 0.0f;
				BuildSite(N, B.Kind, B.Size);
				for (FSpot& S : N.Spots) { S.bStarted = true; S.Amt = 1.0f; }
				Was = &St->Builds.Add_GetRef(MoveTemp(N));
			}
			Was->FadeTo = 1.0f;
		}
	}
	St->Builds.RemoveAll([](const FCrew& X) { return X.FadeTo <= 0.0f && X.Fade <= 0.001f; });
	// what each place does now
	for (FCrew& C : St->Crews)
	{
		if (!Ch.Sites().IsValidIndex(C.Site)) { C.bWork = false; continue; }
		const FWbSite& S = Ch.Sites()[C.Site];
		const TArray<FWbGoodCount>& Pile = S.Outputs.Num() ? S.Outputs : S.Waiting;
		const int32 Count = Pile.Num() ? Pile[0].Count : 0, Cap = Pile.Num() ? FMath::Max(1, Pile[0].Cap) : 1;
		const bool bSource = S.Kind == EWbSiteKind::Camp;
		// a works works when the game says so; a source cuts or digs while its pile has room; a source asleep (its node
		// not open) stands still, crane and all
		C.bWork = !S.bDormant && !S.bQuiet && (S.bWorking || (bSource && Count < Cap));
		if (S.bDormant || S.bQuiet) { C.Crane.Want = 0; }
		C.FadeTo = S.bDormant || S.bQuiet ? 0.0f : 1.0f;     // 3b: a works of the map nobody has fed yet: no crew
		// life.works_force 1 (measuring and filming only): every place at work and every crane swinging
		if (FWbTune::Get().F(TEXT("life.works_force"), 0.0f) > 0.5f)
		{
			C.bWork = true; C.FadeTo = 1.0f;
			if (C.Crane.bHas) { C.Crane.Want = 1; C.Crane.WantGood = Pile.Num() ? Pile[0].Good : 0; C.Crane.WantUntil = St->Clock + 1.2; }
		}
		const float Full = C.Model == TEXT("camp") ? 3.3f : C.Model == TEXT("ironworks") ? 2.4f : C.Model == TEXT("sawmill") ? 2.6f : 3.1f;
		C.PileTop = Full * (bSource ? FMath::Clamp(float(Count) / float(Cap), 0.0f, 1.0f) : FMath::Clamp(S.Stack / 4.0f, 0.0f, 1.0f));
	}
}

// ------------------------------------------------------------------------------------------------------ the motion

namespace
{
	float PathLen(const TArray<FVector3f>& P) { float L = 0.0f; for (int32 i = 1; i < P.Num(); ++i) { L += FVector3f::Dist(P[i - 1], P[i]); } return L; }
	FVector3f PathAt(const TArray<FVector3f>& P, float S, FVector2f& Dir)
	{
		for (int32 i = 1; i < P.Num(); ++i)
		{
			const float L = FVector3f::Dist(P[i - 1], P[i]);
			if (S <= L || i == P.Num() - 1)
			{
				const FVector3f D = P[i] - P[i - 1];
				Dir = FVector2f(D.X, D.Y).GetSafeNormal();
				return P[i - 1] + D * (L > 1e-4f ? FMath::Clamp(S / L, 0.0f, 1.0f) : 0.0f);
			}
			S -= L;
		}
		Dir = FVector2f(1, 0);
		return P.Num() ? P[0] : FVector3f::ZeroVector;
	}

	/** bBusy: he works. bHere: he is at his place although he does not work (a man who comes out for a look while the
	 *  place rests). */
	void StepSpot(FCrew& C, FSpot& S, bool bBusy, float Dt, float SMan, bool bHere = false)
	{
		const bool bLeaves = S.WalkMesh >= 0 && S.Home.Num() >= 2;
		const float Len = bLeaves ? PathLen(S.Home) : 0.0f;
		if (!S.bStarted)
		{
			// a place that does not work when the map opens: its leavers are already indoors
			S.bStarted = true;
			if (bLeaves && !bBusy && !bHere) { S.Away = Len; S.FadeWork = 0.0f; S.Idle = 1e3f; }
			S.Amt = bBusy && !bLeaves ? 1.0f : 0.0f;
		}
		bool bAtWork = true, bWalking = false;
		if (bLeaves)
		{
			S.Idle = (bBusy || bHere) ? 0.0f : S.Idle + Dt;
			const float Goal = (!bBusy && !bHere && S.Idle > S.Delay) ? Len : 0.0f;
			const float Before = S.Away;
			S.Away = FMath::FInterpConstantTo(S.Away, Goal, Dt, 1.25f);
			bWalking = FMath::Abs(S.Away - Before) > 1e-5f;
			bAtWork = S.Away <= 0.001f;
			const bool bHidden = S.Away >= Len - 0.001f;
			if (bWalking)
			{
				S.WalkPhase += FMath::Abs(S.Away - Before) / (1.5f * SMan / 1.3f);
				FVector2f Dir;
				PathAt(S.Home, S.Away, Dir);
				const float To = YawOf(S.Away > Before ? Dir : -Dir);
				S.WalkYaw += WrapDeg(To - S.WalkYaw) * FMath::Min(1.0f, Dt * 7.0f);
			}
			S.FadeWork = FMath::FInterpConstantTo(S.FadeWork, bAtWork ? 1.0f : 0.0f, Dt, 1.25f);
			// the walker: there between the spot and the door, gone over the last metre before it
			S.FadeWalk = FMath::FInterpConstantTo(S.FadeWalk, (!bAtWork && !bHidden && S.Away < Len - 0.9f) ? 1.0f : 0.0f, Dt, 1.25f);
			S.WalkAmt = FMath::FInterpConstantTo(S.WalkAmt, bWalking ? 1.0f : 0.0f, Dt, 3.0f);
		}
		bool bWith = true;
		for (int32 W : { S.With0, S.With1 }) { if (C.Spots.IsValidIndex(W)) { bWith &= C.Spots[W].Away <= 0.001f && C.Spots[W].FadeWork > 0.9f; } }
		S.Amt = FMath::FInterpConstantTo(S.Amt, (bBusy && bAtWork && bWith && S.FadeWork > 0.9f) ? 1.0f : 0.0f, Dt, 1.6f);
	}

	void StepLoop(FLoop& L, bool bBusy, float Dt, float Scale)
	{
		const int32 N = L.Pts.Num();
		if (N < 2) { return; }
		auto StopAt = [&L](int32 V) -> const FStop* { for (const FStop& S : L.Stops) { if (S.At == V) { return &S; } } return nullptr; };
		auto Arrive = [&L](const FStop& S)
		{
			if (S.Mesh >= 0) { L.Cur = S.Mesh; }
			if (S.Trailer == 1)
			{
				L.bTrailer = true;
				const FVector2f F = DirOf(L.Yaw);
				L.Rear = FVector2f(L.Pos.X, L.Pos.Y) - F * (L.Hitch + L.TrailLen);
			}
			else if (S.Trailer == 0) { L.bTrailer = false; }
			L.Pause = S.Pause;
			L.Mode = 1;
		};
		if (!L.bStarted)
		{
			L.bStarted = true;
			L.Seg = 0;
			for (const FStop& S : L.Stops) { if (S.bIdle) { L.Seg = S.At; } }
			L.U = 0.0f; L.Mode = 0;
			L.Pos = L.Pts[L.Seg];
			const FVector3f D = L.Pts[(L.Seg + 1) % N] - L.Pts[L.Seg];
			L.Yaw = YawOf(FVector2f(D.X, D.Y));
		}
		bool bWalking = false;
		if (L.Mode == 0)
		{
			if (bBusy) { if (const FStop* S = StopAt(L.Seg)) { Arrive(*S); } else { L.Mode = 2; } }
		}
		else if (L.Mode == 1)
		{
			L.Pause -= Dt;
			if (L.Pause <= 0.0f) { L.Mode = 2; }
		}
		if (L.Mode == 2)
		{
			float Left = L.Speed * Dt;
			bWalking = true;
			while (Left > 0.0f)
			{
				const FVector3f A = L.Pts[L.Seg], B = L.Pts[(L.Seg + 1) % N];
				const float Len = FMath::Max(1e-3f, FVector3f::Dist(A, B));
				if (L.U + Left < Len) { L.U += Left; Left = 0.0f; }
				else
				{
					Left -= Len - L.U;
					L.Seg = (L.Seg + 1) % N; L.U = 0.0f;
					if (const FStop* S = StopAt(L.Seg))
					{
						L.Pos = L.Pts[L.Seg];
						if (S->bIdle && !bBusy) { L.Mode = 0; }
						else { Arrive(*S); }
						Left = 0.0f; bWalking = false;
					}
				}
			}
			const FVector3f A = L.Pts[L.Seg], B = L.Pts[(L.Seg + 1) % N];
			const float Len = FMath::Max(1e-3f, FVector3f::Dist(A, B));
			const FVector3f Was = L.Pos;
			L.Pos = FMath::Lerp(A, B, L.U / Len);
			const float Walked = FVector3f::Dist(Was, L.Pos);
			L.Phase += Walked / (L.Stride * Scale);
			L.CompPhase += Walked / 1.5f;
			const float To = YawOf(FVector2f(B.X - A.X, B.Y - A.Y));
			L.Yaw += WrapDeg(To - L.Yaw) * FMath::Min(1.0f, Dt * L.Turn);
		}
		L.Amt = FMath::FInterpConstantTo(L.Amt, bWalking ? 1.0f : 0.0f, Dt, 3.0f);
		L.FadeA = FMath::FInterpConstantTo(L.FadeA, L.Cur == 0 ? 1.0f : 0.0f, Dt, 1.25f);
		L.FadeB = FMath::FInterpConstantTo(L.FadeB, L.Cur == 1 ? 1.0f : 0.0f, Dt, 1.25f);
		L.TrailFade = FMath::FInterpConstantTo(L.TrailFade, L.bTrailer ? 1.0f : 0.0f, Dt, L.bTrailer ? 0.4f : 0.5f);
		if (L.bTrailer)
		{
			// the log follows its hook as a trailer does
			const FVector2f F = DirOf(L.Yaw);
			const FVector2f Hook = FVector2f(L.Pos.X, L.Pos.Y) - F * (L.Hitch * Scale);
			FVector2f D = Hook - L.Rear;
			if (D.SizeSquared() < 1e-6f) { D = F; }
			D.Normalize();
			L.Rear = Hook - D * (L.TrailLen * Scale);
			L.TrailPos = FVector3f(Hook.X, Hook.Y, L.Pos.Z);
			L.TrailYaw = YawOf(D);
		}
	}

	void StepPart(FPart& P, bool bBusy, float Dt)
	{
		if (P.Kind == 3 && P.bAlways && bBusy) { P.Speed = 1.0f; P.T += P.Rate * Dt; return; }     // step 4a: a pump jack nods steadily
		// machines run up and run down
		P.Speed = FMath::FInterpConstantTo(P.Speed, bBusy ? 1.0f : 0.0f, Dt, 0.5f);
		if (P.Kind == 2 || P.Kind == 3)
		{
			// a trip there and back: it finishes the one it is on, then waits at its place
			if (bBusy || FMath::Frac(P.T) > 0.001f) { const float Was = P.T; P.T += P.Rate * Dt; if (!bBusy && FMath::FloorToInt(P.T) != FMath::FloorToInt(Was)) { P.T = FMath::FloorToFloat(P.T); } }
		}
		else { P.T += P.Rate * P.Speed * Dt; }
	}

	void StepCrane(FCrew& C, float Dt, double Clock, float Cycle)
	{
		FCrane& K = C.Crane;
		if (!K.bInit) { K.bInit = true; K.Yaw = K.Rest; K.Drop = FMath::Min(2.5f, K.Pivot.Z + 2.4f); }
		const bool bWant = K.Want != 0 && Clock < K.WantUntil;
		const float Up = 1.2f;
		// the jib's tip stands 5.6 m over the crane's foot; a hook is 0.6 m, a load hangs up to 1.5 m under it
		const float H = K.Pivot.Z + 5.6f;
		auto Plan = [&]()
		{
			K.Good = K.WantGood;
			if (K.Want > 0)
			{
				// from the pile (the other way from the track) out over the bank's edge; the hook goes down to the pile's top
				K.PickYaw = K.Out + 180.0f; K.PlaceYaw = K.Out + (K.Rest - K.Out < 180.0f ? 0.0f : 360.0f);
				K.DPick = FMath::Clamp(H - 2.2f - C.PileTop, Up + 0.3f, H - 2.2f); K.DPlace = H - 3.7f;
			}
			else
			{
				// off the wagon and down onto the bank
				K.PickYaw = K.Out; K.PlaceYaw = K.Bank;
				K.DPick = H - 3.7f; K.DPlace = H - 3.3f;
			}
		};
		if (K.Mode == 0)
		{
			K.Yaw += FMath::Clamp(WrapDeg(K.Rest - K.Yaw), -30.0f * Dt, 30.0f * Dt);
			K.Drop = FMath::FInterpConstantTo(K.Drop, FMath::Min(2.5f, H - 3.2f), Dt, 1.0f);
			K.Load = 0.0f;
			if (bWant) { Plan(); K.Mode = 1; }
		}
		else if (K.Mode == 1)
		{
			const float D = WrapDeg(K.PickYaw - K.Yaw);
			K.Yaw += FMath::Clamp(D, -45.0f * Dt, 45.0f * Dt);
			K.Drop = FMath::FInterpConstantTo(K.Drop, Up, Dt, 1.5f);
			if (FMath::Abs(D) < 0.5f && FMath::Abs(K.Drop - Up) < 0.02f) { K.Yaw = K.PickYaw; K.Mode = 2; K.U = 0.0f; }
		}
		else
		{
			K.U += Dt / FMath::Max(1.0f, Cycle);
			if (K.U >= 1.0f)
			{
				if (bWant) { K.U -= 1.0f; Plan(); }
				else { K.U = 0.0f; K.Mode = 0; K.Yaw = K.PickYaw; K.Drop = Up; K.Load = 0.0f; return; }
			}
			float F = 0.0f;
			CraneAt(K.U, K.DPick, K.DPlace, Up, F, K.Drop, K.Load);
			K.Yaw = FMath::Lerp(K.PickYaw, K.PlaceYaw, F);
		}
	}
}

void AWbWorksLife::Step(float Dt)
{
	const FWbTune& T = FWbTune::Get();
	const bool bOn = T.F(TEXT("life.works"), 1.0f) > 0.5f;
	const bool bCranes = bOn && T.F(TEXT("life.works_crane"), 1.0f) > 0.5f;
	const float Cycle = T.F(TEXT("life.works_crane_s"), 5.0f);
	int32 Working = 0, Swinging = 0;
	for (FCrew& C : St->Crews)
	{
		const bool bBusy = bOn && C.bWork;
		C.Fade = FMath::FInterpConstantTo(C.Fade, C.FadeTo, Dt, 0.8f);
		if (C.Crane.bHas)
		{
			if (!bCranes) { C.Crane.Want = 0; }
			StepCrane(C, Dt, St->Clock, Cycle);
			if (C.Crane.Mode == 2) { ++Swinging; }
		}
		// a place at rest is not dead: about once a minute its second leaver (a camp's second sawyer) comes out of the hut,
		// walks to his place, stands there a while and goes back in
		const bool bStroll = bOn && !bBusy && C.Fade > 0.5f && FMath::Fmod(float(St->Clock) + float(C.Key % 53u), 58.0f) < 16.0f;
		int32 Leaver = 0;
		for (FSpot& S : C.Spots)
		{
			const bool bHere = bStroll && S.WalkMesh >= 0 && Leaver++ == 1;
			StepSpot(C, S, S.Group == 1 ? C.Crane.Mode == 2 : bBusy, Dt, St->SMan, bHere);
			if (S.Amt > 0.5f && S.Mesh != Crosscut) { ++Working; }
		}
		for (FLoop& L : C.Loops)
		{
			StepLoop(L, bBusy, Dt, IsBig(L.MeshA) ? St->SBig : 1.0f);
			if (L.Mode != 0) { ++Working; }
		}
		for (FPart& P : C.Parts) { StepPart(P, P.bAlways ? (bOn && C.FadeTo > 0.5f) || bBusy : bBusy, Dt); }
	}
	for (FCrew& C : St->Builds)
	{
		C.Fade = FMath::FInterpConstantTo(C.Fade, C.FadeTo, Dt, 0.8f);
		for (FSpot& S : C.Spots) { StepSpot(C, S, C.FadeTo > 0.5f, Dt, St->SMan); if (S.Amt > 0.5f) { ++Working; } }
		for (FLoop& L : C.Loops) { StepLoop(L, C.FadeTo > 0.5f, Dt, 1.0f); }
	}
	St->Counts.Z = Working;
	St->Counts.W = Swinging;
}

// ------------------------------------------------------------------------------------------------------ drawing

void AWbWorksLife::Draw()
{
	const FWbTune& T = FWbTune::Get();
	for (int32 m = 0; m < NMesh; ++m) { St->X[m].Reset(); St->Cd[m].Reset(); }
	auto Fig = [this](int32 Mesh, const FVector& P, float YawUE, float Scale, float Phase, float Amt, float Extra, float Fade)
	{
		if (Mesh < 0 || !Comp(Mesh)) { return; }
		const bool bShown = Fade > 0.003f;
		St->X[Mesh].Add(FTransform(FRotator(0.0f, YawUE, 0.0f), bShown ? P : FVector(P.X, P.Y, P.Z - 20000.0), FVector(bShown ? Scale : 0.01f)));
		St->Cd[Mesh].Append({ FMath::Frac(Phase), Amt, Extra, FMath::Clamp(Fade, 0.0f, 1.0f) });
	};
	FCrew* Cur = nullptr;
	auto Part = [this, &Cur](int32 Mesh, const FTransform& Xf)
	{
		if (Cur) { Cur->PartXf.Add(Xf); }
		if (!Comp(Mesh)) { return; }
		St->X[Mesh].Add(Xf);
	};
	const float SMan = St->SMan, SBig = St->SBig;
	const bool bFigures = St->ZMan > 0.0f || St->ZBig > 0.0f;
	const float RateMul = T.F(TEXT("life.works_rate"), 1.0f);
	const bool bGpuPhase = T.F(TEXT("life.works_gpu_phase"), 1.0f) > 0.5f;
	St->MatTime = FMath::Fmod(GetWorld()->GetTimeSeconds(), 240.0);
	int32 Figures = 0;
	for (int32 Ci = 0; Ci < St->Crews.Num() + St->Builds.Num(); ++Ci)
	{
		FCrew& C = Ci < St->Crews.Num() ? St->Crews[Ci] : St->Builds[Ci - St->Crews.Num()];
		const float ZMan = St->ZMan * C.Fade, ZBig = St->ZBig * C.Fade;
		// only the places in or near the view cost anything: a map has a dozen, a view one or two
		C.bNear = FVector::DistSquared2D(C.Xf.GetLocation(), St->Focus) < St->NearUU * St->NearUU;
		if (bFigures && C.bNear)
		{
			for (const FSpot& S : C.Spots)
			{
				const FVector3f At = S.Anchor + FVector3f(S.Off.X, S.Off.Y, 0.0f) * SMan;
				// The stroke's clock runs in the material (M_TileWork: phase = custom data 0 + custom data 2 x its time), so a
				// man who works on steadily is not touched at all: nothing is handed over while his numbers stay the same.
				// Here: phase = Phase0 + rate x the work clock (which stands still while the game is paused); the rate a
				// whole number of strokes in the material clock's 240 s, so its turn-over does not show.
				float Rate = bGpuPhase ? FMath::RoundToFloat(S.Rate * RateMul * 240.0f) / 240.0f : 0.0f;
				float Phase = bGpuPhase ? float(FMath::Frac(double(S.Phase0) + double(Rate) * (St->Clock - St->MatTime))) : float(St->Clock) * S.Rate * RateMul + S.Phase0;
				// the man at a crane follows its swing
				if (S.Group == 1) { Phase = C.Crane.U + S.Phase0; Rate = 0.0f; }
				// the saw is drawn at the men's size: sunk so that its teeth stay on the trunk (0.56 m up) at every size
				const FVector P = C.W(S.Mesh == Crosscut ? FVector3f(At.X, At.Y, 0.56f - 0.665f * SMan) : At);
				Fig(S.Mesh, P, C.WYaw(S.Yaw), SMan, Phase, S.Amt, Rate, S.FadeWork * ZMan);
				++Figures;
				if (S.WalkMesh >= 0 && S.Home.Num() >= 2)
				{
					FVector2f Dir;
					FVector3f Q = PathAt(S.Home, S.Away, Dir);
					// he sets out from where he stood, and joins the path within its first metres
					const float Blend = FMath::Clamp(S.Away / 2.0f, 0.0f, 1.0f);
					Q = FMath::Lerp(At, Q, Blend);
					Fig(S.WalkMesh, C.W(Q), C.WYaw(S.WalkYaw), SMan, S.WalkPhase, S.WalkAmt, 0.0f, S.FadeWalk * ZMan);
				}
			}
			for (const FLoop& L : C.Loops)
			{
				const bool bBig = IsBig(L.MeshA);
				const float Sc = bBig ? SBig : SMan, Z = bBig ? ZBig : ZMan;
				const FVector P = C.W(L.Pos);
				Fig(L.MeshA, P, C.WYaw(L.Yaw), Sc, L.Phase, L.Amt, 0.0f, L.FadeA * Z);
				if (L.MeshB >= 0) { Fig(L.MeshB, P, C.WYaw(L.Yaw), Sc, L.Phase, L.Amt, 0.0f, L.FadeB * Z); }
				if (L.Trailer >= 0) { Fig(L.Trailer, C.W(L.TrailPos), C.WYaw(L.TrailYaw), Sc, 0.0f, 0.0f, 0.0f, L.TrailFade * Z); }
				if (L.Companion >= 0)
				{
					const FVector2f F = DirOf(L.Yaw), Left(-F.Y, F.X);
					const FVector2f Q = FVector2f(L.Pos.X, L.Pos.Y) + (F * L.CompOff.X + Left * L.CompOff.Y) * Sc;
					Fig(L.Companion, C.W(FVector3f(Q.X, Q.Y, L.Pos.Z)), C.WYaw(L.Yaw), SMan, L.CompPhase, L.Amt, 0.0f, ZMan);
				}
				++Figures;
			}
		}
		if (!C.bNear && C.PartXf.Num())
		{
			// out of view: its parts stay as they were last drawn
			int32 k = 0;
			auto Kept = [this, &C, &k](int32 Mesh) { if (Comp(Mesh) && C.PartXf.IsValidIndex(k)) { St->X[Mesh].Add(C.PartXf[k]); } ++k; };
			for (const FPart& P : C.Parts) { Kept(P.Mesh); }
			if (C.Crane.bHas) { for (int32 Lm : { int32(CraneJib), int32(CraneChain), int32(CraneHook), int32(LoadLogs), int32(LoadTimber), int32(LoadCoal), int32(LoadOre), int32(LoadIron), int32(LoadOil), int32(LoadCement) }) { Kept(Lm); } }
			continue;
		}
		C.PartXf.Reset();
		Cur = &C;
		for (const FPart& P : C.Parts)
		{
			if (P.Kind == 0) { Part(P.Mesh, FTransform(FQuat(FVector::YAxisVector, double(P.T) * 2.0 * PI), FVector(P.At.X * 100.0, -P.At.Y * 100.0, P.At.Z * 100.0)) * C.Xf); }
			else if (P.Kind == 3) { Part(P.Mesh, FTransform(FQuat(FVector::YAxisVector, double(P.Travel.X) * FMath::Sin(double(P.T + P.Phase) * 2.0 * PI)), FVector(P.At.X * 100.0, -P.At.Y * 100.0, P.At.Z * 100.0)) * C.Xf); }
			else if (P.Kind == 4)
			{
				// step 4a: the kiln drum turns about its own axis (authored along it: no extra rotation)
				const FVector Axis = FVector(P.Travel.X, -P.Travel.Y, P.Travel.Z).GetSafeNormal();
				Part(P.Mesh, FTransform(FQuat(Axis.IsNearlyZero() ? FVector::XAxisVector : Axis, double(P.T) * 2.0 * PI), FVector(P.At.X * 100.0, -P.At.Y * 100.0, P.At.Z * 100.0)) * C.Xf);
			}
			else
			{
				float F = FMath::Sin(P.T * 2.0f * PI) * P.Speed;
				if (P.Kind == 2) { const float U = FMath::Frac(P.T); F = FMath::SmoothStep(0.08f, 0.42f, U) - FMath::SmoothStep(0.58f, 0.92f, U); }
				Part(P.Mesh, FTransform(FQuat::Identity, FVector(P.Travel.X * 100.0, -P.Travel.Y * 100.0, P.Travel.Z * 100.0) * double(F)) * C.Xf);
			}
		}
		if (C.Crane.bHas)
		{
			const FCrane& K = C.Crane;
			const FTransform Jib = FTransform(FRotator(0.0, -K.Yaw, 0.0), FVector(K.Pivot.X * 100.0, -K.Pivot.Y * 100.0, K.Pivot.Z * 100.0)) * C.Xf;
			Part(CraneJib, Jib);
			const FVector Tip = Jib.TransformPosition(FVector(460.0, 0.0, 560.0));
			const FQuat Along = FQuat(FRotator(0.0, C.WYaw(K.Out + 90.0f), 0.0));       // what hangs keeps along the bank while the jib turns
			Part(CraneChain, FTransform(Along, Tip, FVector(1.0, 1.0, FMath::Max(0.05f, K.Drop))));
			const FVector Hook = Tip - FVector(0, 0, K.Drop * 100.0);
			Part(CraneHook, FTransform(Along, Hook));
			static const int32 Loads[7] = { LoadLogs, LoadTimber, LoadCoal, LoadOre, LoadIron, LoadOil, LoadCement };     // step 4a: oil drums, cement sacks
			const FWbGood* G = Game->Chain().Good(K.Good);
			const FString Id = G ? G->Id.ToString() : FString();
			int32 LoadMesh = Id == TEXT("timber") ? LoadTimber : Id == TEXT("coal") ? LoadCoal : Id.Contains(TEXT("ore")) ? LoadOre : Id == TEXT("iron") ? LoadIron : LoadLogs;
			if (Id == TEXT("oil") || Id == TEXT("diesel")) { LoadMesh = LoadOil; } else if (Id == TEXT("cement")) { LoadMesh = LoadCement; }     // step 4a
			for (int32 Lm : Loads)
			{
				// one of each load per crane, the others folded away under the ground (a count that never changes: no
				// instance is made or dropped while a crane swings)
				const bool bThis = Lm == LoadMesh && K.Load > 0.01f;
				// (folded away at a fixed place, so a load that is not used is never touched)
				Part(Lm, bThis ? FTransform(Along, Hook - FVector(0, 0, 60.0), FVector(FMath::Max(0.05f, K.Load))) : FTransform(FQuat::Identity, C.W(K.Pivot) - FVector(0, 0, 30000.0), FVector(0.01)));
			}
		}
	}
	St->Counts.X = St->Crews.Num() + St->Builds.Num();
	St->Counts.Y = Figures;
	// the figures: with last frame's transforms (motion vectors), their four numbers each; a model none of whose men
	// moved or changed is not touched
	if (bFigures || !St->bFiguresCleared)
	{
		for (int32 m = 0; m < NFig; ++m)
		{
			UInstancedStaticMeshComponent* C = Ism[m];
			if (!C) { continue; }
			if (!bFigures) { St->X[m].Reset(); St->Cd[m].Reset(); }
			const TArray<FTransform>& Now = St->X[m];
			const TArray<float>& Cd = St->Cd[m];
			TArray<FTransform>& Last = St->LastParts[m];
			TArray<float>& LastCd = St->LastCd[m];
			bool bSame = Now.Num() == Last.Num() && Cd.Num() == LastCd.Num() && !St->Motion[m].bMoved;
			for (int32 i = 0; bSame && i < Now.Num(); ++i) { bSame = Now[i].Equals(Last[i], 0.001); }
			for (int32 i = 0; bSame && i < Cd.Num(); ++i) { bSame = FMath::Abs(Cd[i] - LastCd[i]) < 2e-4f || FMath::Abs(Cd[i] - LastCd[i]) > 0.9998f; }
			if (bSame) { continue; }
			const int32 N = Now.Num();
			St->Motion[m].Set(C, Now);
			for (int32 i = 0; i < N; ++i) { C->SetCustomData(i, TArrayView<const float>(&Cd[i * 4], 4), i == N - 1); }
			Last = Now;
			LastCd = Cd;
		}
		St->bFiguresCleared = !bFigures;
	}
	// the parts: only touched when one of them moved
	for (int32 m = NFig; m < NMesh; ++m)
	{
		UInstancedStaticMeshComponent* C = Ism[m];
		if (!C) { continue; }
		const TArray<FTransform>& Now = St->X[m];
		TArray<FTransform>& Last = St->LastParts[m];
		bool bSame = Now.Num() == Last.Num() && !St->Motion[m].bMoved;
		for (int32 i = 0; bSame && i < Now.Num(); ++i) { bSame = Now[i].Equals(Last[i], 0.001); }
		if (bSame) { continue; }
		St->Motion[m].Set(C, Now);
		Last = Now;
	}
}

void AWbWorksLife::Tick(float Dt)
{
	Super::Tick(Dt);
	if (!Game) { Game = UWbGame::Get(this); }
	if (!Rig) { for (TActorIterator<AWbCameraRig> It(GetWorld()); It; ++It) { Rig = *It; break; } }
	if (!St || !Game || !Game->GetLand()) { return; }
	if (Ism.Num() != NMesh) { Comp(0); }
	Dt = FMath::Clamp(Dt, 0.0f, 0.1f);
	// the game paused: the men and the machines stand still in mid-stroke, as the trains do
	const float SimDt = Game->GetSpeed() == 0 ? 0.0f : Dt;
	St->Clock += SimDt;
	const FWbTune& T = FWbTune::Get();
	// nothing pops: the men fade out as the view widens while still a few pixels tall, and are drawn a little bigger
	// at the wider zooms, exactly as the people of the towns (their keys)
	const float Tiles = Rig ? float(Rig->TilesAcross()) : 40.0f;
	St->ZMan = 1.0f - FMath::SmoothStep(T.F(TEXT("life.people_full_tiles"), 60.0f), T.F(TEXT("life.people_off_tiles"), 95.0f), Tiles);
	St->ZBig = 1.0f - FMath::SmoothStep(T.F(TEXT("life.carts_full_tiles"), 75.0f), T.F(TEXT("life.carts_off_tiles"), 115.0f), Tiles);
	const float Wide = FMath::SmoothStep(T.F(TEXT("life.people_near_tiles"), 14.0f), T.F(TEXT("life.people_far_tiles"), 45.0f), Tiles);
	St->SMan = T.F(TEXT("life.people_scale"), 1.3f) * FMath::Lerp(1.0f, T.F(TEXT("life.people_far_size"), 1.7f), Wide);
	St->SBig = T.F(TEXT("life.carts_scale"), 1.15f) * FMath::Lerp(1.0f, T.F(TEXT("life.carts_far_size"), 1.35f), Wide);
	St->Focus = Rig ? Rig->GetView().Focus : FVector::ZeroVector;
	St->NearUU = Rig ? (0.75 * double(Tiles) + 6.0) * Wb::TileUU : 1e9;
	Rebuild();
	St->PollClock -= Dt;
	if (St->PollClock <= 0.0f) { St->PollClock = 0.2f; Activity(); }
	Step(SimDt);
	Draw();
}
