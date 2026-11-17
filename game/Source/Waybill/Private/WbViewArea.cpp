#include "WbViewArea.h"
#include "WbCommon.h"
#include "WbTune.h"

#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

namespace
{
	double SegDist(const FVector2D& P, const FVector2D& A, const FVector2D& B)
	{
		const FVector2D AB = B - A;
		const double L2 = AB.SizeSquared();
		const double T = L2 > 1e-9 ? FMath::Clamp(FVector2D::DotProduct(P - A, AB) / L2, 0.0, 1.0) : 0.0;
		return FVector2D::Distance(P, A + AB * T);
	}
	double Cross(const FVector2D& A, const FVector2D& B) { return A.X * B.Y - A.Y * B.X; }
	bool InsideQuad(const FVector2D (&Q)[4], const FVector2D& P)
	{
		// convex, either winding: the point is on the same side of every edge
		int32 Pos = 0, Neg = 0;
		for (int32 I = 0; I < 4; ++I)
		{
			const double C = Cross(Q[(I + 1) % 4] - Q[I], P - Q[I]);
			Pos += C > 0.0 ? 1 : 0; Neg += C < 0.0 ? 1 : 0;
		}
		return Pos == 0 || Neg == 0;
	}
	bool SegsCross(const FVector2D& A, const FVector2D& B, const FVector2D& C, const FVector2D& D)
	{
		const double D1 = Cross(B - A, C - A), D2 = Cross(B - A, D - A), D3 = Cross(D - C, A - C), D4 = Cross(D - C, B - C);
		return ((D1 > 0) != (D2 > 0)) && ((D3 > 0) != (D4 > 0));
	}
}

FWbViewArea FWbViewArea::Now(const UWorld* World, TFunctionRef<double(double X, double Y)> GroundAt, double MaxReachM)
{
	FWbViewArea A;
	const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (!PC || !PC->PlayerCameraManager) { return A; }
	int32 VX = 1920, VY = 1080;
	PC->GetViewportSize(VX, VY);
	VX = FMath::Max(VX, 16); VY = FMath::Max(VY, 16);
	const FVector EyeUE = PC->PlayerCameraManager->GetCameraLocation();
	const FRotator Rot = PC->PlayerCameraManager->GetCameraRotation();
	const double TanX = FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(double(PC->PlayerCameraManager->GetFOVAngle()), 1.0, 170.0) * 0.5));
	const double TanY = TanX * double(VY) / double(VX);
	const FVector Fwd = Rot.Vector(), Right = FRotationMatrix(Rot).GetScaledAxis(EAxis::Y), Up = FRotationMatrix(Rot).GetScaledAxis(EAxis::Z);
	A.Eye = Wb::ToMap(EyeUE);
	// The ground plane under the middle of the picture: the land's height where the middle ray meets it (twice: the first
	// guess is the height under the camera).
	double Reach = MaxReachM;
	const auto Hit = [&](const FVector& DirUE, double PlaneZ) -> FVector2D
	{
		const FVector D(DirUE.X, -DirUE.Y, DirUE.Z);   // map axes
		const FVector Dn = D.GetSafeNormal();
		double T = Reach;
		if (Dn.Z < -1e-4) { T = FMath::Min((A.Eye.Z - PlaneZ) / -Dn.Z, Reach); }
		T = FMath::Max(T, 0.0);
		return FVector2D(A.Eye.X + Dn.X * T, A.Eye.Y + Dn.Y * T);
	};
	double Z = GroundAt(A.Eye.X, A.Eye.Y);
	FVector2D Mid = Hit(Fwd, Z);
	Z = GroundAt(Mid.X, Mid.Y);
	Mid = Hit(Fwd, Z);
	Z = GroundAt(Mid.X, Mid.Y);
	A.Look = Mid;
	// a low camera sees to the horizon: the far corners stop at popin.reach (2.5) times the middle's distance, where
	// anything grown is a few pixels (the long lens at the game's pitches never gets near: its top edge is ~1.1 times)
	Reach = FMath::Min(MaxReachM, FMath::Max(1500.0, FVector::Dist(A.Eye, FVector(Mid.X, Mid.Y, Z)) * FWbTune::Get().F(TEXT("popin.reach"), 2.5f)));
	static const double SX[4] = { -1.0, 1.0, 1.0, -1.0 }, SY[4] = { 1.0, 1.0, -1.0, -1.0 };
	for (int32 I = 0; I < 4; ++I) { A.Corner[I] = Hit(Fwd + Right * (SX[I] * TanX) + Up * (SY[I] * TanY), Z); }
	const double MidDist = FVector::Dist(A.Eye, FVector(Mid.X, Mid.Y, Z));
	A.MPerPx = 2.0 * TanX * MidDist / double(VX);
	for (int32 I = 0; I < 4; ++I) { A.Size = FMath::Max(A.Size, FVector2D::Distance(A.Corner[I], A.Corner[(I + 1) % 4])); }
	const FWbTune& Tn = FWbTune::Get();
	// a zoom step out (the wheel's 0.84) grows each side by about a tenth of the area: a fifth is one step ahead
	A.Margin = FMath::Clamp(A.Size * Tn.F(TEXT("popin.margin"), 0.2f), double(Tn.F(TEXT("popin.margin_min"), 160.0f)), double(Tn.F(TEXT("popin.margin_max"), 900.0f)));
	A.FarLo = Tn.F(TEXT("popin.far_mpp_lo"), 0.8f);
	A.FarHi = Tn.F(TEXT("popin.far_mpp_hi"), 1.3f);
	A.bValid = true;
	return A;
}

double FWbViewArea::DistToPoint(const FVector2D& P) const
{
	if (!bValid) { return 0.0; }
	if (InsideQuad(Corner, P)) { return 0.0; }
	double D = 1e30;
	for (int32 I = 0; I < 4; ++I) { D = FMath::Min(D, SegDist(P, Corner[I], Corner[(I + 1) % 4])); }
	return D;
}

double FWbViewArea::DistToRect(const FVector2D& Min, const FVector2D& Max) const
{
	if (!bValid) { return 0.0; }
	const FVector2D R[4] = { Min, FVector2D(Max.X, Min.Y), Max, FVector2D(Min.X, Max.Y) };
	// overlap: a corner of one inside the other, or two edges crossing
	for (int32 I = 0; I < 4; ++I)
	{
		if (InsideQuad(Corner, R[I])) { return 0.0; }
		if (Corner[I].X >= Min.X && Corner[I].X <= Max.X && Corner[I].Y >= Min.Y && Corner[I].Y <= Max.Y) { return 0.0; }
	}
	for (int32 I = 0; I < 4; ++I) { for (int32 J = 0; J < 4; ++J) { if (SegsCross(Corner[I], Corner[(I + 1) % 4], R[J], R[(J + 1) % 4])) { return 0.0; } } }
	double D = 1e30;
	for (int32 I = 0; I < 4; ++I)
	{
		for (int32 J = 0; J < 4; ++J)
		{
			D = FMath::Min(D, SegDist(R[I], Corner[J], Corner[(J + 1) % 4]));
			D = FMath::Min(D, SegDist(Corner[I], R[J], R[(J + 1) % 4]));
		}
	}
	return D;
}

FBox2D FWbViewArea::Bounds(double Extra) const
{
	FBox2D B(ForceInit);
	for (int32 I = 0; I < 4; ++I) { B += Corner[I]; }
	return B.ExpandBy(Extra);
}

bool FWbViewArea::PastFar(const FIntPoint& Cell, uint32 Salt, bool bHave) const
{
	// (no tune look-ups here: this runs for every chunk of the map, every frame the camera moves)
	const double Lo = FarLo, Hi = FarHi;
	if (!bValid || MPerPx < Lo) { return false; }
	uint32 H = uint32(Cell.X) * 73856093u ^ uint32(Cell.Y) * 19349663u ^ Salt * 83492791u;
	H ^= H >> 15; H *= 0x2C1B3C6Du; H ^= H >> 12; H *= 0x297A2D39u; H ^= H >> 15;
	const double Mine = Lo + (Hi - Lo) * double(H & 0xFFFF) / 65535.0;
	return MPerPx > Mine * (bHave ? 1.05 : 1.0);
}
