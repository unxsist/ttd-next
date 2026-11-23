#include "WbCamera.h"
#include "WbCommon.h"
#include "WbTune.h"

#include "Camera/CameraComponent.h"

AWbCameraRig::AWbCameraRig()
{
	PrimaryActorTick.bCanEverTick = false;
	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	RootComponent = Camera;
	Camera->bConstrainAspectRatio = false;
	Camera->bOverrideAspectRatioAxisConstraint = true;
	Camera->AspectRatioAxisConstraint = EAspectRatioAxisConstraint::AspectRatio_MaintainXFOV;
	Camera->PostProcessBlendWeight = 0.0f;
}

void AWbCameraRig::SetMap(int32 W, int32 H)
{
	MapW = FMath::Max(W, 1);
	MapH = FMath::Max(H, 1);
}

double AWbCameraRig::MinDist() const
{
	const double TanX = FMath::Tan(FMath::DegreesToRadians(Cur.Fov * 0.5));
	return (FWbTune::Get().F(TEXT("cam.min_tiles"), 12.0f) * Wb::TileUU * 0.5) / TanX;
}

double AWbCameraRig::MaxDist() const
{
	const double TanX = FMath::Tan(FMath::DegreesToRadians(Cur.Fov * 0.5));
	return (FMath::Max(MapW, MapH) * 1.25 * Wb::TileUU * 0.5) / TanX;
}

double AWbCameraRig::TilesAcross() const
{
	const double TanX = FMath::Tan(FMath::DegreesToRadians(Cur.Fov * 0.5));
	return 2.0 * Cur.Dist * TanX / Wb::TileUU;
}

void AWbCameraRig::Place(const FVector2D& FocusTiles, double Yaw, double TilesAcrossNow)
{
	Cur.Fov = Tgt.Fov = FWbTune::Get().F(TEXT("cam.fov"), 18.0f);
	Cur.Pitch = Tgt.Pitch = -FWbTune::Get().F(TEXT("cam.tilt"), 38.0f);
	const double TanX = FMath::Tan(FMath::DegreesToRadians(Cur.Fov * 0.5));
	Cur.Focus = FVector(FocusTiles.X * Wb::TileUU, -FocusTiles.Y * Wb::TileUU, Cur.Focus.Z);
	Cur.Yaw = Yaw;
	Cur.Dist = FMath::Clamp(TilesAcrossNow * Wb::TileUU * 0.5 / TanX, MinDist(), MaxDist());
	Clamp(Cur);
	Tgt = Cur;
	bAnchor = false;
	Apply();
}

FRotator AWbCameraRig::Rot(const FWbView& V) const { return FRotator(V.Pitch, V.Yaw, 0.0); }

FVector AWbCameraRig::Eye(const FWbView& V) const { return V.Focus - Rot(V).Vector() * V.Dist; }

void AWbCameraRig::Ray(const FVector2f& Px, FVector& OutOrigin, FVector& OutDir) const
{
	const FRotationMatrix M(Rot(Cur));
	const FVector Fwd = M.GetUnitAxis(EAxis::X), Right = M.GetUnitAxis(EAxis::Y), Up = M.GetUnitAxis(EAxis::Z);
	const double TanX = FMath::Tan(FMath::DegreesToRadians(Cur.Fov * 0.5));
	const double TanY = TanX * ViewSize.Y / FMath::Max(ViewSize.X, 1.0f);
	const double Nx = 2.0 * Px.X / FMath::Max(ViewSize.X, 1.0f) - 1.0;
	const double Ny = 1.0 - 2.0 * Px.Y / FMath::Max(ViewSize.Y, 1.0f);
	OutOrigin = Eye(Cur);
	OutDir = (Fwd + Right * (Nx * TanX) + Up * (Ny * TanY)).GetSafeNormal();
}

bool AWbCameraRig::Project(const FVector& World, FVector2f& OutPx) const
{
	const FRotationMatrix M(Rot(Cur));
	const FVector D = World - Eye(Cur);
	const double X = FVector::DotProduct(D, M.GetUnitAxis(EAxis::X));
	if (X <= 1.0) { return false; }
	const double TanX = FMath::Tan(FMath::DegreesToRadians(Cur.Fov * 0.5));
	const double TanY = TanX * ViewSize.Y / FMath::Max(ViewSize.X, 1.0f);
	const double Nx = FVector::DotProduct(D, M.GetUnitAxis(EAxis::Y)) / (X * TanX);
	const double Ny = FVector::DotProduct(D, M.GetUnitAxis(EAxis::Z)) / (X * TanY);
	OutPx = FVector2f(float((Nx + 1.0) * 0.5 * ViewSize.X), float((1.0 - Ny) * 0.5 * ViewSize.Y));
	return true;
}

bool AWbCameraRig::GroundAt(const FWbView& V, const FVector2f& Px, double PlaneZ, FVector& Out) const
{
	const FRotationMatrix M(Rot(V));
	const double TanX = FMath::Tan(FMath::DegreesToRadians(V.Fov * 0.5));
	const double TanY = TanX * ViewSize.Y / FMath::Max(ViewSize.X, 1.0f);
	const double Nx = 2.0 * Px.X / FMath::Max(ViewSize.X, 1.0f) - 1.0;
	const double Ny = 1.0 - 2.0 * Px.Y / FMath::Max(ViewSize.Y, 1.0f);
	const FVector Dir = (M.GetUnitAxis(EAxis::X) + M.GetUnitAxis(EAxis::Y) * (Nx * TanX) + M.GetUnitAxis(EAxis::Z) * (Ny * TanY)).GetSafeNormal();
	const FVector O = Eye(V);
	if (Dir.Z > -1e-4) { return false; }
	const double T = (PlaneZ - O.Z) / Dir.Z;
	if (T <= 0.0) { return false; }
	Out = O + Dir * T;
	return true;
}

void AWbCameraRig::Clamp(FWbView& V) const
{
	V.Focus.X = FMath::Clamp(V.Focus.X, 0.0, MapW * Wb::TileUU);
	V.Focus.Y = FMath::Clamp(V.Focus.Y, -MapH * Wb::TileUU, 0.0);
	V.Dist = FMath::Clamp(V.Dist, MinDist(), MaxDist());
}

void AWbCameraRig::BeginGrab(const FVector2f& Px)
{
	bAnchor = false;
	Tgt.Focus = Cur.Focus;
	bGrab = GroundAt(Cur, Px, Cur.Focus.Z, GrabPoint);
	GrabPx = Px;
}

void AWbCameraRig::Grab(const FVector2f& Px)
{
	if (!bGrab) { return; }
	FVector G;
	if (!GroundAt(Cur, Px, GrabPoint.Z, G)) { return; }
	Cur.Focus.X += GrabPoint.X - G.X;
	Cur.Focus.Y += GrabPoint.Y - G.Y;
	Clamp(Cur);
	Tgt.Focus.X = Cur.Focus.X;
	Tgt.Focus.Y = Cur.Focus.Y;
	Apply();
}

void AWbCameraRig::Turn(const FVector2f& Px)
{
	if (!bTurn) { return; }
	const double D = (Px.X - TurnFrom) * 0.25;
	TurnFrom = Px.X;
	Cur.Yaw += D;
	Tgt.Yaw += D;
	Apply();
}

void AWbCameraRig::TurnStep(int32 Dir)
{
	// Turn to the next multiple of 45 degrees in that direction.
	const double Base = FMath::RoundToDouble(Tgt.Yaw / 45.0) * 45.0;
	Tgt.Yaw = Base + 45.0 * Dir;
}

void AWbCameraRig::ZoomAt(float Steps, const FVector2f& Px)
{
	const double Factor = FMath::Pow(0.82, double(Steps));
	Tgt.Dist = FMath::Clamp(Tgt.Dist * Factor, MinDist(), MaxDist());
	FVector G;
	if (GroundAt(Cur, Px, Cur.Focus.Z, G)) { bAnchor = true; AnchorPoint = G; AnchorPx = Px; }
}

void AWbCameraRig::PanKeys(const FVector2D& Dir, float Dt)
{
	if (Dir.IsNearlyZero()) { return; }
	const double Speed = TilesAcross() * Wb::TileUU * 0.75;
	const double Y = FMath::DegreesToRadians(Cur.Yaw);
	const FVector Fwd(FMath::Cos(Y), FMath::Sin(Y), 0.0), Right(-FMath::Sin(Y), FMath::Cos(Y), 0.0);
	const FVector Move = (Right * Dir.X + Fwd * Dir.Y) * Speed * Dt;
	Cur.Focus += Move;
	Tgt.Focus += Move;
	bAnchor = false;
	Clamp(Cur);
	Tgt.Focus.X = Cur.Focus.X;
	Tgt.Focus.Y = Cur.Focus.Y;
}

void AWbCameraRig::TickRig(float Dt, const FVector2f& InViewSize, TFunctionRef<double(double, double)> GroundZFn)
{
	ViewSize = FVector2f(FMath::Max(InViewSize.X, 64.0f), FMath::Max(InViewSize.Y, 64.0f));
	const float Rate = FWbTune::Get().F(TEXT("cam.ease"), 16.0f);
	const double A = 1.0 - FMath::Exp(-Rate * FMath::Clamp(Dt, 0.0f, 0.1f));
	// Zoom: eased in log space, so every wheel step feels the same at every height.
	const double LogCur = FMath::Loge(Cur.Dist), LogTgt = FMath::Loge(FMath::Clamp(Tgt.Dist, MinDist(), MaxDist()));
	Cur.Dist = FMath::Exp(LogCur + (LogTgt - LogCur) * A);
	if (FMath::Abs(LogTgt - LogCur) < 1e-4) { Cur.Dist = Tgt.Dist; }
	Cur.Yaw += (Tgt.Yaw - Cur.Yaw) * A;
	if (FMath::Abs(Tgt.Yaw - Cur.Yaw) < 0.01) { Cur.Yaw = Tgt.Yaw; }
	// playtest (2026-11-22): Follow and a card's Show set only the focus to go to; nothing moved the view there. Every
	// other move keeps the two equal, so this only glides for those two.
	if (!bGrab && !bAnchor)
	{
		Cur.Focus.X += (Tgt.Focus.X - Cur.Focus.X) * A;
		Cur.Focus.Y += (Tgt.Focus.Y - Cur.Focus.Y) * A;
	}
	if (bAnchor)
	{
		FVector G;
		if (GroundAt(Cur, AnchorPx, AnchorPoint.Z, G))
		{
			Cur.Focus.X += AnchorPoint.X - G.X;
			Cur.Focus.Y += AnchorPoint.Y - G.Y;
			Tgt.Focus.X = Cur.Focus.X;
			Tgt.Focus.Y = Cur.Focus.Y;
		}
		if (Cur.Dist == Tgt.Dist) { bAnchor = false; }
	}
	// The focus rides on the land below it, slowly, so the view never bobs over a hill.
	GroundZ = GroundZFn(Cur.Focus.X, Cur.Focus.Y);
	const double Az = 1.0 - FMath::Exp(-4.0 * FMath::Clamp(Dt, 0.0f, 0.1f));
	if (!bGrab && !bAnchor) { Cur.Focus.Z += (GroundZ - Cur.Focus.Z) * Az; }
	Clamp(Cur);
	Apply();
}

void AWbCameraRig::Follow(const FVector& World, float Dt)
{
	// a follow that starts (or comes back after a frame without) glides from where the view is; after that the focus
	// is the engine plus a step that only shrinks, so the engine keeps its place on the screen whatever the frame time
	if (FollowFrame + 1 != GFrameCounter || bGrab || bAnchor) { FollowOff = FVector2D(Cur.Focus.X - World.X, Cur.Focus.Y - World.Y); }
	FollowFrame = GFrameCounter;
	const float Rate = FWbTune::Get().F(TEXT("cam.ease"), 16.0f);
	FollowOff *= FMath::Exp(-Rate * FMath::Clamp(Dt, 0.0f, 0.1f));
	if (FollowOff.SizeSquared() < 0.01) { FollowOff = FVector2D::ZeroVector; }
	Cur.Focus.X = World.X + FollowOff.X;
	Cur.Focus.Y = World.Y + FollowOff.Y;
	Tgt.Focus.X = Cur.Focus.X;
	Tgt.Focus.Y = Cur.Focus.Y;
	Clamp(Cur);
	Apply();
}

void AWbCameraRig::Apply()
{
	SetActorLocationAndRotation(Eye(Cur), Rot(Cur));
	Camera->SetFieldOfView(float(Cur.Fov));
}
