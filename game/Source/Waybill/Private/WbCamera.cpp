#include "WbCamera.h"
#include "WbProfile.h"
#include "WbBuild.h"
#include "WbCommon.h"
#include "WbSky.h"
#include "WbTune.h"
#include "Ui/WbUiSubsystem.h"

#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

TFunction<double(double, double)> AWbCameraPawn::GroundHeight = [](double, double) { return 0.0; };

AWbCameraPawn::AWbCameraPawn()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostPhysics;   // after the director and the trains have moved this frame
	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	SetRootComponent(Camera);
	Camera->bConstrainAspectRatio = false;
	Camera->PostProcessBlendWeight = 1.0f;
	bUseControllerRotationYaw = false;
	bUseControllerRotationPitch = false;
	AutoPossessPlayer = EAutoReceiveInput::Disabled;
}

AWbCameraPawn* AWbCameraPawn::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (World)
	{
		for (TActorIterator<AWbCameraPawn> It(World); It; ++It)
		{
			return *It;
		}
	}
	return nullptr;
}

FWbCamPose AWbCameraPawn::DefaultPose()
{
	const FWbTune& T = FWbTune::Get();
	FWbCamPose P;
	// The classic view: looking north-east along the diagonal of the tile grid, over the station and the village.
	P.Look = FVector2D(T.F(TEXT("cam.default.x"), bHaveStartLook ? float(StartLook.X) : 296.0f), T.F(TEXT("cam.default.y"), bHaveStartLook ? float(StartLook.Y) : 150.0f));   // rail (building): the map's largest town
	P.Bearing = T.F(TEXT("cam.default.bearing"), 45.0f);
	P.Pitch = T.F(TEXT("cam.default.pitch"), 40.0f);
	P.Dist = T.F(TEXT("cam.default.dist"), 900.0f);
	P.Fov = T.F(TEXT("cam.fov"), 15.0f);
	return P;
}

void AWbCameraPawn::BeginPlay()
{
	Super::BeginPlay();
	Target = Current = DefaultPose();
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		PC->bShowMouseCursor = true;
		PC->SetViewTarget(this);
	}
	ApplyPose(Current, 0.0f);
}

void AWbCameraPawn::SetDirected(const FWbCamPose& Pose, bool bCut)
{
	bDirected = true;
	Current = Pose;
	bCutPending |= bCut;
}

void AWbCameraPawn::ReleaseDirected()
{
	if (bDirected)
	{
		bDirected = false;
		Target = Current;
		Target.LookZ = TNumericLimits<double>::Lowest();
		Target.FocusM = 0.0;
		Target.Clearance = -1.0;
	}
}

void AWbCameraPawn::ReadInput(float DeltaTime)
{
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!PC)
	{
		return;
	}
	const FWbTune& T = FWbTune::Get();
	auto Down = [PC](const FKey& K) { return PC->IsInputKeyDown(K); };
	auto Key = [](int32 I, const FKey& Def) { return KeyFor ? KeyFor(I, Def) : Def; };   // ui (interface engineer): the player's keys

	// Pan: W/S along the view, A/D across it. Speed follows the zoom so it feels the same at every height.
	double Fwd = (Down(Key(0, EKeys::W)) || Down(EKeys::Up) ? 1.0 : 0.0) - (Down(Key(1, EKeys::S)) || Down(EKeys::Down) ? 1.0 : 0.0);
	double Side = (Down(Key(3, EKeys::D)) || Down(EKeys::Right) ? 1.0 : 0.0) - (Down(Key(2, EKeys::A)) || Down(EKeys::Left) ? 1.0 : 0.0);
	const double PanSpeed = Target.Dist * T.F(TEXT("cam.pan_speed"), 0.55f) * (Down(EKeys::LeftShift) ? 2.5 : 1.0);
	if (Fwd != 0.0 && Side != 0.0) { Fwd *= 0.70710678; Side *= 0.70710678; }   // Engine A: a diagonal is no faster

	float MouseX = 0.0f, MouseY = 0.0f;
	PC->GetInputMouseDelta(MouseX, MouseY);
	int32 ViewX = 1920, ViewY = 1080;
	PC->GetViewportSize(ViewX, ViewY);
	const double MetresPerPixel = 2.0 * Target.Dist * FMath::Tan(FMath::DegreesToRadians(Target.Fov * 0.5)) / FMath::Max(ViewX, 1);
	double DragFwd = 0.0, DragSide = 0.0;
	// rail (building): while a build tool is in hand the left button is the tool's; the middle button still grabs the ground.
	const AWbBuild* BuildTools = AWbBuild::Get(this);
	if ((Down(EKeys::LeftMouseButton) && !(BuildTools && BuildTools->WantsMouse())) || Down(EKeys::MiddleMouseButton))
	{
		// Grab the ground: it moves with the cursor. Depth is foreshortened by the tilt.
		DragSide = -MouseX * MetresPerPixel;
		DragFwd = -MouseY * MetresPerPixel / FMath::Max(FMath::Sin(FMath::DegreesToRadians(Target.Pitch)), 0.2);
	}
	else if (Down(EKeys::RightMouseButton) && !(BuildTools && BuildTools->WantsRightMouse()))   // night5 roads tool: a right drag taking up a road
	{
		// build-lead (night 4): faster, so a right drag turns and tilts the view in one easy movement ("slow and painful").
		Target.Bearing += MouseX * T.F(TEXT("cam.mouse_rotate"), 0.42f);
		Target.Pitch -= MouseY * T.F(TEXT("cam.mouse_tilt"), 0.28f);
	}

	const double B = FMath::DegreesToRadians(Target.Bearing);
	const FVector2D FwdDir(FMath::Sin(B), FMath::Cos(B)), SideDir(FMath::Cos(B), -FMath::Sin(B));
	Target.Look += FwdDir * (Fwd * PanSpeed * DeltaTime + DragFwd) + SideDir * (Side * PanSpeed * DeltaTime + DragSide);
	// Engine A: the ground grabbed stays under the cursor: the drag moves the view at once, not through the ease (it slid
	// a tenth of a second behind the hand).
	if (DragFwd != 0.0 || DragSide != 0.0) { Current.Look += FwdDir * DragFwd + SideDir * DragSide; }

	// Rotate: Q/E. Tilt: R/F. Zoom: wheel, or Z/X.
	const double Turn = (Down(Key(5, EKeys::E)) ? 1.0 : 0.0) - (Down(Key(4, EKeys::Q)) ? 1.0 : 0.0);
	Target.Bearing += Turn * T.F(TEXT("cam.rotate_speed"), 70.0f) * DeltaTime;
	// build-lead (night 4): the camera's keys are the camera's in every tool (a station's turn is no longer R).
	const double Tilt = (Down(Key(6, EKeys::R)) ? 1.0 : 0.0) - (Down(Key(7, EKeys::F)) ? 1.0 : 0.0);
	Target.Pitch += Tilt * 30.0 * DeltaTime;

	const double WheelStep = T.F(TEXT("cam.zoom_step"), 0.84f);
	// build-lead (night 4): Ctrl + wheel turns a station, depot or airport in hand, Shift + wheel raises or lowers a drag's end:
	// those are the tool's, not the zoom's.
	const bool bToolWheel = BuildTools && BuildTools->GetState().bDragging && (Down(EKeys::LeftShift) || Down(EKeys::RightShift));
	const bool bWheelIn = !bToolWheel && PC->WasInputKeyJustPressed(EKeys::MouseScrollUp), bWheelOut = !bToolWheel && PC->WasInputKeyJustPressed(EKeys::MouseScrollDown);
	if (bWheelIn || bWheelOut)
	{
		// Engine A: the wheel zooms toward (and away from) the ground under the cursor, which stays under it
		// (cam.zoom_to_cursor 0: toward the middle of the view, as before).
		const double OldDist = Target.Dist;
		// The limits are ClampTarget's (they grow with the map): zoom, clamp, then shift the look by what was allowed.
		Target.Dist = OldDist * (bWheelIn ? WheelStep : 1.0 / WheelStep);
		ClampTarget();
		const double NewDist = Target.Dist;
		FVector RayAt, RayDir;
		if (T.F(TEXT("cam.zoom_to_cursor"), 1.0f) > 0.5f && bHaveLookZ && PC->DeprojectMousePositionToWorld(RayAt, RayDir) && RayDir.Z < -1e-3)
		{
			const double PlaneZ = SmoothLookZ * Wb::CmPerM;
			const FVector Hit = RayAt + RayDir * ((PlaneZ - RayAt.Z) / RayDir.Z);
			const FVector HitMap = Wb::ToMap(Hit);
			const FVector2D Under(HitMap.X, HitMap.Y);
			Target.Look = Under + (Target.Look - Under) * (NewDist / FMath::Max(OldDist, 1.0));
		}
		Target.Dist = NewDist;
	}
	const double KeyZoom = (Down(Key(9, EKeys::X)) ? 1.0 : 0.0) - (Down(Key(8, EKeys::Z)) ? 1.0 : 0.0);
	Target.Dist *= FMath::Exp(KeyZoom * 1.2 * DeltaTime);

	if (PC->WasInputKeyJustPressed(Key(10, EKeys::Home)))
	{
		Target = DefaultPose();
	}
	// Engine A: G (the player's "cam.focus", key 11) brings the plan in hand, or the last thing built, to the middle of the
	// view, closer in when the camera is far out.
	if (PC->WasInputKeyJustPressed(Key(11, EKeys::G)))
	{
		FVector Focus;
		if (BuildTools && BuildTools->GetFocus(Focus))
		{
			Target.Look = FVector2D(Focus.X, Focus.Y);
			Target.Dist = FMath::Min(Target.Dist, double(T.F(TEXT("cam.focus_dist"), 260.0f)));
		}
	}
}

namespace
{
	// Engine A (night 3): the interface's demand map (UWbUiSubsystem::IsDemandMap, the interface's next merge): asked
	// only where the subsystem has it, so this builds before and after that merge.
	template <typename TUi> auto DemandMapOn(const TUi* Ui, int) -> decltype(Ui->IsDemandMap(), bool()) { return Ui->IsDemandMap(); }
	template <typename TUi> bool DemandMapOn(const TUi*, long) { return false; }
}

void AWbCameraPawn::ClampTarget()
{
	const FWbTune& T = FWbTune::Get();
	// big maps and memory: on a map past 4 km the camera draws back further, in proportion, to see a region (20 km at most).
	const double FarDefault = FMath::Clamp(2300.0 * MapSizeM / 4096.0, 2300.0, 20000.0);
	Target.Dist = FMath::Clamp(Target.Dist, double(T.F(TEXT("cam.dist.min"), 28.0f)), double(T.F(TEXT("cam.dist.max"), float(FarDefault))));
	Target.Pitch = FMath::Clamp(Target.Pitch, double(T.F(TEXT("cam.pitch.min"), 18.0f)), double(T.F(TEXT("cam.pitch.max"), 78.0f)));
	const double Margin = T.F(TEXT("cam.pan_margin"), 40.0f);
	const double Size = T.F(TEXT("map.size_m"), float(MapSizeM));   // rail (building): the map's own size
	Target.Look.X = FMath::Clamp(Target.Look.X, -Margin, Size + Margin);
	Target.Look.Y = FMath::Clamp(Target.Look.Y, -Margin, Size + Margin);
}

void AWbCameraPawn::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	WB_SCOPE(Camera);
	// Following: whoever was given to SetFollow says where the subject is this frame.
	FVector Subject;
	if (Follow && Follow(Subject))
	{
		(bDirected ? Current : Target).Look = FVector2D(Subject.X, Subject.Y);
		(bDirected ? Current : Target).LookZ = Subject.Z + FollowLift;
	}
	// Engine A (night 3): the demand map: the camera rises over the whole map, looking down, and eases back to the
	// player's view when it goes off (cam.map_dist times the map's size, at cam.map_pitch).
	{
		const UWbUiSubsystem* Ui = GetWorld() ? GetWorld()->GetSubsystem<UWbUiSubsystem>() : nullptr;
		const bool bMap = !bDirected && Ui && DemandMapOn(Ui, 0) && FWbTune::Get().F(TEXT("cam.map_view"), 1.0f) > 0.5f;
		if (bMap != bMapView)
		{
			bMapView = bMap;
			if (bMap) { BeforeMap = Target; }
			else { Target = BeforeMap; }
		}
	}
	if (!bDirected && bMapView)
	{
		const FWbTune& Tn = FWbTune::Get();
		const double Size = Tn.F(TEXT("map.size_m"), float(MapSizeM));
		Target.Look = FVector2D(Size * 0.5, Size * 0.5);
		Target.Dist = Size * Tn.F(TEXT("cam.map_dist"), 1.6f);
		Target.Pitch = Tn.F(TEXT("cam.map_pitch"), 70.0f);
		Target.Blur = 0.0;   // a map is read edge to edge: no tilt-shift
	}
	if (!bDirected)
	{
		if (!bMapView)
		{
			ReadInput(DeltaTime);
			ClampTarget();
		}
		// Ease toward the target; zoom eases in log space so it feels even from valley to wagon.
		const double A = 1.0 - FMath::Exp(-double(DeltaTime) * FWbTune::Get().F(TEXT("cam.ease"), 9.0f));
		Current.Look = FMath::Lerp(Current.Look, Target.Look, A);
		Current.Bearing = FMath::Lerp(Current.Bearing, Target.Bearing, A);
		Current.Pitch = FMath::Lerp(Current.Pitch, Target.Pitch, A);
		Current.Dist = FMath::Exp(FMath::Lerp(FMath::Loge(Current.Dist), FMath::Loge(Target.Dist), A));
		Current.Fov = FMath::Lerp(Current.Fov, Target.Fov, A);
		Current.Blur = FMath::Lerp(Current.Blur, Target.Blur, A);
		Current.LookZ = Target.LookZ;
	}
	ApplyPose(Current, DeltaTime);
}

void AWbCameraPawn::ApplyPose(const FWbCamPose& Pose, float DeltaTime)
{
	const FWbTune& T = FWbTune::Get();

	// The look-at height follows the ground, eased so that panning over a ridge does not bob.
	double LookZ = Pose.LookZ;
	if (LookZ == TNumericLimits<double>::Lowest())
	{
		const double Ground = GroundHeight(Pose.Look.X, Pose.Look.Y);
		if (!bHaveLookZ || bCutPending || DeltaTime <= 0.0f)
		{
			SmoothLookZ = Ground;
			bHaveLookZ = true;
		}
		else
		{
			SmoothLookZ = FMath::Lerp(SmoothLookZ, Ground, 1.0 - FMath::Exp(-double(DeltaTime) * 4.0));
		}
		LookZ = SmoothLookZ;
	}

	const FVector Look = Wb::ToUE(Pose.Look.X, Pose.Look.Y, LookZ);
	const FVector Dir = Wb::DirFromBearing(Pose.Bearing, -Pose.Pitch);
	FVector Pos = Look - Dir * (Pose.Dist * Wb::CmPerM);

	// Never inside the land: keep a clearance above the ground under the camera, and re-aim.
	const FVector PosMap = Wb::ToMap(Pos);
	const double MinZ = GroundHeight(PosMap.X, PosMap.Y) + (Pose.Clearance >= 0.0 ? Pose.Clearance : double(T.F(TEXT("cam.clearance"), 3.0f)));
	if (PosMap.Z < MinZ)
	{
		Pos.Z = MinZ * Wb::CmPerM;
	}
	const FVector Aim = (Look - Pos).GetSafeNormal();
	const double AimCm = FVector::Dist(Look, Pos);
	const double FocusCm = Pose.FocusM > 0.0 ? Pose.FocusM * Wb::CmPerM : AimCm;

	Camera->SetWorldLocationAndRotation(Pos, Aim.Rotation());
	Camera->SetFieldOfView(float(Pose.Fov));

	// Tilt-shift: a real lens model scaled up to a model-railway photographer's proportions.
	// K is the blur circle (fraction of the frame width) per unit of relative depth error, so
	// the look is the same at every zoom: sharp through the subject, soft above and below.
	FPostProcessSettings& S = Camera->PostProcessSettings;
	const double K = T.F(TEXT("cam.blur"), 0.010f) * Pose.Blur;
	const double Fstop = 2.8;
	const double TanHalf = FMath::Tan(FMath::DegreesToRadians(Pose.Fov * 0.5));
	S.bOverride_DepthOfFieldFocalDistance = true;
	S.DepthOfFieldFocalDistance = float(FocusCm);
	S.bOverride_DepthOfFieldFstop = true;
	S.DepthOfFieldFstop = float(Fstop);
	S.bOverride_DepthOfFieldSensorWidth = true;
	S.DepthOfFieldSensorWidth = float(FMath::Max(Fstop * 4.0 * TanHalf * TanHalf * (FocusCm * 10.0) * K, 0.1));
	S.bOverride_DepthOfFieldMinFstop = true;
	S.DepthOfFieldMinFstop = 0.0f;
	S.bOverride_DepthOfFieldBladeCount = true;
	S.DepthOfFieldBladeCount = 9;

	if (bCutPending)
	{
		if (APlayerController* PC = GetWorld()->GetFirstPlayerController(); PC && PC->PlayerCameraManager)
		{
			PC->PlayerCameraManager->SetGameCameraCutThisFrame();
		}
		bCutPending = false;
	}
	if (AWbSky* Sky = AWbSky::Get(this))
	{
		// How far away is the land at the top of the frame? A little further than the subject when the
		// lens looks down on it, at the horizon when it looks along it: the sky builds the air from this.
		int32 ViewX = 16, ViewY = 9;
		if (const APlayerController* PC = GetWorld()->GetFirstPlayerController()) { PC->GetViewportSize(ViewX, ViewY); }
		const double HalfV = FMath::Atan(TanHalf * double(FMath::Max(ViewY, 1)) / double(FMath::Max(ViewX, 1)));
		const double Down = FMath::Asin(FMath::Clamp(-Aim.Z, -1.0, 1.0));
		const double Above = FMath::Max((Pos.Z - Look.Z) / Wb::CmPerM, 0.0);
		const double FocusM = FocusCm / Wb::CmPerM;
		const double TopM = Down - HalfV > 0.01 ? FMath::Max(Above / FMath::Sin(Down - HalfV), FocusM) : 1.0e7;
		Sky->SetView(FocusM, TopM);
	}
}
