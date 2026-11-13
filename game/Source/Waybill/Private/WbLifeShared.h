// Small things every part of the life system uses.
#pragma once

#include "CoreMinimal.h"

namespace WbLife
{
	constexpr double StepSeconds = 1.0 / 30.0;   // one simulation tick

	double WrapPi(double A);
	inline double LerpAngle(double A, double B, double T) { return A + WrapPi(B - A) * T; }
	/** Unit vector (map space) of a compass heading in radians. */
	inline FVector2D Heading(double Yaw) { return FVector2D(FMath::Sin(Yaw), FMath::Cos(Yaw)); }
	inline FVector2D RightOf(double Yaw) { return FVector2D(FMath::Cos(Yaw), -FMath::Sin(Yaw)); }
	inline double YawOf(const FVector2D& D) { return FMath::Atan2(D.X, D.Y); }
}
