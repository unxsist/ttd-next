#include "WbDirector.h"
#include "WbCommon.h"

#include "Misc/FileHelper.h"

namespace
{
	bool SplitRange(const FString& Value, FString& A, FString& B)
	{
		if (Value.Split(TEXT(">"), &A, &B))
		{
			return true;
		}
		A = B = Value;
		return false;
	}

	void ParseLook(const FString& Value, FWbCamPose& Pose)
	{
		TArray<FString> P;
		Value.ParseIntoArray(P, TEXT(","));
		if (P.Num() >= 2)
		{
			Pose.Look = FVector2D(FCString::Atod(*P[0]), FCString::Atod(*P[1]));
			Pose.LookZ = P.Num() >= 3 ? FCString::Atod(*P[2]) : TNumericLimits<double>::Lowest();
		}
	}

	double EaseValue(int32 Mode, double U)
	{
		U = FMath::Clamp(U, 0.0, 1.0);
		switch (Mode)
		{
		case 1: return U * U;
		case 2: return 1.0 - (1.0 - U) * (1.0 - U);
		case 3: return U * U * U * (U * (U * 6.0 - 15.0) + 10.0);   // smootherstep: no visible start or stop
		default: return U;
		}
	}
}

bool FWbDirector::LoadFile(const FString& Path)
{
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *Path))
	{
		UE_LOG(LogWb, Warning, TEXT("LogWb: shot list not found: %s"), *Path);
		return false;
	}
	return LoadText(Text, Path);
}

bool FWbDirector::LoadText(const FString& Text, const FString& SourceName)
{
	Shots.Reset();
	Events.Reset();
	Total = 0.0;
	FWbCamPose Last = AWbCameraPawn::DefaultPose();

	TArray<FString> Lines;
	Text.ParseIntoArrayLines(Lines);
	for (FString Line : Lines)
	{
		int32 Hash;
		if (Line.FindChar(TEXT('#'), Hash))
		{
			Line.LeftInline(Hash);
		}
		TArray<FString> Tok;
		Line.ParseIntoArrayWS(Tok);
		if (Tok.Num() == 0)
		{
			continue;
		}
		if (Tok[0] == TEXT("shot") && Tok.Num() >= 2)
		{
			FShot Shot;
			Shot.Name = Tok[1];
			Shot.Start = Total;
			Shot.From = Shot.To = Last;
			for (int32 i = 2; i < Tok.Num(); ++i)
			{
				FString Key, Value, A, B;
				if (!Tok[i].Split(TEXT("="), &Key, &Value))
				{
					continue;
				}
				SplitRange(Value, A, B);
				if (Key == TEXT("dur")) { Shot.Duration = FMath::Max(FCString::Atod(*Value), 0.01); }
				else if (Key == TEXT("look")) { ParseLook(A, Shot.From); ParseLook(B, Shot.To); }
				else if (Key == TEXT("dist")) { Shot.From.Dist = FCString::Atod(*A); Shot.To.Dist = FCString::Atod(*B); }
				else if (Key == TEXT("bearing")) { Shot.From.Bearing = FCString::Atod(*A); Shot.To.Bearing = FCString::Atod(*B); }
				else if (Key == TEXT("pitch")) { Shot.From.Pitch = FCString::Atod(*A); Shot.To.Pitch = FCString::Atod(*B); }
				else if (Key == TEXT("fov")) { Shot.From.Fov = FCString::Atod(*A); Shot.To.Fov = FCString::Atod(*B); }
				else if (Key == TEXT("blur")) { Shot.From.Blur = FCString::Atod(*A); Shot.To.Blur = FCString::Atod(*B); }
				else if (Key == TEXT("ease")) { Shot.Ease = Value == TEXT("linear") ? 0 : Value == TEXT("in") ? 1 : Value == TEXT("out") ? 2 : 3; }
				else if (Key == TEXT("cut")) { Shot.bCut = FCString::Atoi(*Value) != 0; }
				else if (Key == TEXT("user")) { Shot.bUser = FCString::Atoi(*Value) != 0; }
				else if (Key == TEXT("still")) { Shot.StillAt = FCString::Atod(*Value); }
				else if (Key == TEXT("follow")) { if (Value.Len() > 0 && FChar::IsDigit(Value[0])) { Shot.Follow = FCString::Atoi(*Value); } else { Shot.FollowWhat = Value; } }
				else if (Key == TEXT("t")) { Shot.bHasLap = true; Shot.Lap = FCString::Atod(*Value); }
				else if (Key == TEXT("cam"))
				{
					Shot.bCam = true;
					Shot.bCamAboveGround = A.EndsWith(TEXT("g"));
					const auto Parse = [](FString V, FVector& Out)
					{
						V.RemoveFromEnd(TEXT("g"));
						TArray<FString> P;
						V.ParseIntoArray(P, TEXT(","));
						if (P.Num() >= 3) { Out = FVector(FCString::Atod(*P[0]), FCString::Atod(*P[1]), FCString::Atod(*P[2])); }
					};
					Parse(A, Shot.CamFrom);
					Parse(B, Shot.CamTo);
				}
				else if (Key == TEXT("track"))
				{
					FString N, V;
					if (Value.Split(TEXT("."), &N, &V)) { Shot.TrackVehicle = FCString::Atoi(*V); } else { N = Value; }
					Shot.Track = N == TEXT("m") ? MaglevTrack : FCString::Atoi(*N);
				}
				else if (Key == TEXT("mt")) { Shot.bHasMag = true; Shot.Mag = FCString::Atod(*Value); }
				else if (Key == TEXT("clock")) { Shot.bHasClock = true; Shot.Clock = FCString::Atod(*Value); }
				else if (Key == TEXT("lead")) { Shot.LeadFrom = FCString::Atod(*A); Shot.LeadTo = FCString::Atod(*B); }
				else if (Key == TEXT("lift")) { Shot.Lift = FCString::Atod(*Value); }
				else if (Key == TEXT("lag")) { Shot.Lag = FCString::Atod(*Value); }
				else if (Key == TEXT("mix")) { Shot.MixFrom = FCString::Atod(*A); Shot.MixTo = FCString::Atod(*B); }
				else if (Key == TEXT("focus"))
				{
					if (Value == TEXT("train")) { Shot.FocusMode = 1; }
					else if (Value == TEXT("look")) { Shot.FocusMode = 0; }
					else { Shot.FocusMode = 2; Shot.FocusM = FCString::Atod(*Value); }
				}
				else { UE_LOG(LogWb, Warning, TEXT("LogWb: %s: unknown key '%s' in shot %s"), *SourceName, *Key, *Shot.Name); }
			}
			Total += Shot.Duration;
			Last = Shot.To;
			Shots.Add(Shot);
		}
		else if (Tok[0] == TEXT("at") && Tok.Num() >= 3)
		{
			FEvent Event;
			Event.Time = (Shots.Num() > 0 ? Shots.Last().Start : 0.0) + FCString::Atod(*Tok[1]);
			Event.Verb = Tok[2];
			for (int32 i = 3; i < Tok.Num(); ++i) { Event.Args.Add(Tok[i]); }
			Events.Add(Event);
		}
		else
		{
			UE_LOG(LogWb, Warning, TEXT("LogWb: %s: cannot read line '%s'"), *SourceName, *Line);
		}
	}
	Events.StableSort([](const FEvent& A, const FEvent& B) { return A.Time < B.Time; });
	UE_LOG(LogWb, Display, TEXT("LogWb: shot list %s: %d shots, %d events, %.1f s"), *SourceName, Shots.Num(), Events.Num(), Total);
	return Shots.Num() > 0;
}

int32 FWbDirector::ShotIndexAt(double Time) const
{
	for (int32 i = Shots.Num() - 1; i >= 0; --i)
	{
		if (Time >= Shots[i].Start)
		{
			return i;
		}
	}
	return Shots.Num() > 0 ? 0 : INDEX_NONE;
}

FWbCamPose FWbDirector::Evaluate(double Time, bool* bOutUser) const
{
	const int32 Index = ShotIndexAt(Time);
	if (Index == INDEX_NONE)
	{
		return AWbCameraPawn::DefaultPose();
	}
	const FShot& S = Shots[Index];
	const double U = EaseValue(S.Ease, (Time - S.Start) / S.Duration);
	FWbCamPose P;
	P.Look = FMath::Lerp(S.From.Look, S.To.Look, U);
	const double Auto = TNumericLimits<double>::Lowest();
	P.LookZ = (S.From.LookZ == Auto || S.To.LookZ == Auto) ? Auto : FMath::Lerp(S.From.LookZ, S.To.LookZ, U);
	P.Bearing = FMath::Lerp(S.From.Bearing, S.To.Bearing, U);
	P.Pitch = FMath::Lerp(S.From.Pitch, S.To.Pitch, U);
	// Zoom moves in log space: an even-looking push-in.
	P.Dist = FMath::Exp(FMath::Lerp(FMath::Loge(FMath::Max(S.From.Dist, 1.0)), FMath::Loge(FMath::Max(S.To.Dist, 1.0)), U));
	P.Fov = FMath::Lerp(S.From.Fov, S.To.Fov, U);
	P.Blur = FMath::Lerp(S.From.Blur, S.To.Blur, U);
	if (bOutUser)
	{
		*bOutUser = S.bUser;
	}
	return P;
}

void FWbDirector::EvaluateFrame(double Time, FFrame& Out) const
{
	Out = FFrame();
	Out.Pose = Evaluate(Time, &Out.bUser);
	const int32 Index = ShotIndexAt(Time);
	if (Index == INDEX_NONE) { return; }
	const FShot& S = Shots[Index];
	const double U = EaseValue(S.Ease, (Time - S.Start) / S.Duration);
	Out.bCam = S.bCam;
	Out.bCamAboveGround = S.bCamAboveGround;
	Out.Cam = FMath::Lerp(S.CamFrom, S.CamTo, U);
	Out.Track = S.Track;
	Out.TrackVehicle = S.TrackVehicle;
	Out.Lead = FMath::Lerp(S.LeadFrom, S.LeadTo, U);
	Out.Lift = S.Lift;
	Out.Lag = S.Lag;
	Out.Mix = FMath::Lerp(S.MixFrom, S.MixTo, U);
	Out.FocusMode = S.FocusMode;
	Out.FocusM = S.FocusM;
}
