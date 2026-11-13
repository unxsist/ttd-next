#include "WbLife.h"
#include "WbAssets.h"
#include "WbCommon.h"
#include "WbObjects.h"
#include "WbSimBridge.h"
#include "WbTerrain.h"
#include "WbTune.h"

#include "Components/SceneComponent.h"
#include "GameFramework/GameModeBase.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"

namespace
{
	constexpr double StepSeconds = 1.0 / 30.0;   // one simulation tick

	double WrapPi(double A)
	{
		A = FMath::Fmod(A + UE_DOUBLE_PI, UE_DOUBLE_TWO_PI);
		return (A < 0.0 ? A + UE_DOUBLE_TWO_PI : A) - UE_DOUBLE_PI;
	}
	double LerpAngle(double A, double B, double T) { return A + WrapPi(B - A) * T; }
	FVector2D Heading(double Yaw) { return FVector2D(FMath::Sin(Yaw), FMath::Cos(Yaw)); }
}

AWbLife::AWbLife()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Movable);
	SetRootComponent(Root);
	const TCHAR* Cmd = FCommandLine::Get();
	bOff = FParse::Param(Cmd, TEXT("nolife"));
	FString Test;
	if (FParse::Value(Cmd, TEXT("lifetest="), Test)) { TestAsset = FName(*Test); }
}

AWbLife* AWbLife::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (World)
	{
		for (TActorIterator<AWbLife> It(World); It; ++It) { return *It; }
	}
	return nullptr;
}

float AWbLife::Rand01(uint32& Rng)
{
	Rng ^= Rng << 13; Rng ^= Rng >> 17; Rng ^= Rng << 5;
	return float(Rng & 0xFFFFFF) / float(0x1000000);
}

bool AWbLife::Claim(const FWbPlacement& P, double GroundZ)
{
	if (bOff) { return false; }
	const FString Id = P.Asset.ToString();
	const bool bPerson = Id.StartsWith(TEXT("person_"));
	if (!bPerson && !Id.StartsWith(TEXT("animal_")) && !Id.StartsWith(TEXT("zz_vat_"))) { return false; }
	Render.Init(this);
	FName Asset = P.Asset;
	if (bPerson && !TestAsset.IsNone() && FWbAssets::Get().Find(TestAsset)) { Asset = TestAsset; }
	int32 Kind = Render.KindOf(Asset);
	if ((Kind < 0 || !Render.Kind(Kind).bVat) && Id.Contains(TEXT("_walk_")))
	{
		// The first pass's walking pose sets (person_walk_man_a_1) are retired: the animated figure walks.
		FString Base = Id.Replace(TEXT("_walk_"), TEXT("_"));
		int32 Under = INDEX_NONE;
		if (Base.FindLastChar(TEXT('_'), Under) && Base.Mid(Under + 1).IsNumeric()) { Base.LeftInline(Under); }
		Kind = Render.KindOf(FName(*Base));
	}
	if (Kind < 0 || !Render.Kind(Kind).bVat) { return false; }

	FAgent A;
	A.Kind = Kind;
	A.Seed = P.Seed * 2654435761u + uint32(Agents.Num()) * 40503u + 977u;
	A.Rng = A.Seed | 1u;
	A.Scale = P.Scale;
	A.bOnWater = P.bOnWater;
	A.Home = FVector2D(P.Pos.X, P.Pos.Y);
	A.HomeYaw = FMath::DegreesToRadians(double(P.Bearing));
	A.Slot = Render.Add(Kind, A.Seed);
	A.Now.Pos = A.Home;
	A.Now.Z = GroundZ;
	A.Now.Yaw = A.HomeYaw;
	const FWbLifeKind& K = Render.Kind(Kind);
	A.Now.Anim.Play(K.Resolve(EWbClip::Idle), 0.0);
	if (const FWbLifeClip* Clip = K.Clips.IsValidIndex(A.Now.Anim.Clip) ? &K.Clips[A.Now.Anim.Clip] : nullptr)
	{
		A.Now.Anim.Frame = Rand01(A.Rng) * Clip->Frames;     // nobody in step with a neighbour
	}
	A.Was = A.Now;
	Agents.Add(MoveTemp(A));
	return true;
}

void AWbLife::Begin(const AWbTerrain* InTerrain, FWbSimBridge* InBridge, bool bInReview)
{
	Terrain = InTerrain;
	Bridge = InBridge;
	bReview = bInReview;
	bBegun = true;
	if (AGameModeBase* GameMode = GetWorld() ? GetWorld()->GetAuthGameMode() : nullptr) { AddTickPrerequisiteActor(GameMode); }
	int32 Animated = 0;
	for (int32 I = 0; I < Render.NumKinds(); ++I) { Animated += Render.Kind(I).bVat ? 1 : 0; }
	UE_LOG(LogWb, Display, TEXT("LogWb: life: %d alive, drawn from %d animated meshes%s%s"), Agents.Num(), Animated,
		bReview ? TEXT(" (review: every clip in turn)") : TEXT(""), bOff ? TEXT(" (off: -nolife)") : TEXT(""));
}

double AWbLife::SurfaceZ(const FVector2D& Pos, bool bOnWater) const
{
	if (!Terrain) { return 0.0; }
	double Z = Terrain->HeightAt(Pos.X, Pos.Y);
	if (bOnWater)
	{
		float SD = 0.0f, WZ = 0.0f;
		if (Terrain->GetLand().Shore(Pos.X, Pos.Y, SD, WZ)) { Z = FMath::Max(Z, double(WZ)); }
	}
	return Z;
}

// The gallery: each figure plays every clip it has in turn, and walks its locomotion clips up and down a
// line, moved by exactly the clip's stride per loop. A foot that slides here slides in the game.
void AWbLife::StepReview(FAgent& A, double Dt)
{
	const FWbLifeKind& K = Render.Kind(A.Kind);
	if (K.Clips.Num() == 0) { return; }
	A.ReviewLeft -= Dt;
	if (A.ReviewLeft <= 0.0)
	{
		A.ReviewClip = (A.ReviewClip + 1) % K.Clips.Num();
		const FWbLifeClip& Next = K.Clips[A.ReviewClip];
		A.ReviewLeft = FMath::Max(6.0, 2.0 * Next.Seconds(K.Fps));
		A.Now.Anim.Play(A.ReviewClip, Next.bLoop ? -1.0 : 0.0);
		if (!Next.bLoop) { A.Now.Anim.Frame = 0.0; }
	}
	const FWbLifeClip& Clip = K.Clips[A.Now.Anim.Clip];
	double Frames = Dt * K.Fps;
	if (Clip.StrideM > 0.0f)
	{
		const double Speed = Clip.StrideM / Clip.Seconds(K.Fps);
		// Up and down a line through home: turn round when 5 m out.
		const FVector2D Out = A.Now.Pos - A.Home;
		const FVector2D Line = Heading(A.HomeYaw);
		const double Along = FVector2D::DotProduct(Out, Line);
		double Want = A.HomeYaw;
		if (Along > 5.0) { A.Speed = -1.0; } else if (Along < -5.0) { A.Speed = 1.0; } else if (A.Speed == 0.0) { A.Speed = 1.0; }
		if (A.Speed < 0.0) { Want += UE_DOUBLE_PI; }
		const double Turn = FMath::Clamp(WrapPi(Want - A.Now.Yaw), -2.2 * Dt, 2.2 * Dt);
		A.Now.Yaw = WrapPi(A.Now.Yaw + Turn);
		const double Move = Speed * Dt;
		A.Now.Pos += Heading(A.Now.Yaw) * Move;
		Frames = Move / Clip.StrideM * Clip.Frames;
		A.Now.Z = SurfaceZ(A.Now.Pos, A.bOnWater);
	}
	A.Now.Anim.Advance(Frames, Dt * K.Fps, Dt);
}

void AWbLife::Step(double Dt)
{
	for (FAgent& A : Agents)
	{
		A.Was = A.Now;
		if (bReview) { StepReview(A, Dt); continue; }
		const FWbLifeKind& K = Render.Kind(A.Kind);
		A.Now.Anim.Advance(Dt * K.Fps, Dt * K.Fps, Dt);
	}
}

void AWbLife::Draw(double Alpha, bool bCut)
{
	for (const FAgent& A : Agents)
	{
		if (A.Now.bHidden) { Render.Hide(A.Kind, A.Slot); continue; }
		const FVector2D Pos = FMath::Lerp(A.Was.Pos, A.Now.Pos, Alpha);
		const double Z = FMath::Lerp(A.Was.Z, A.Now.Z, Alpha);
		const double Yaw = LerpAngle(A.Was.Yaw, A.Now.Yaw, Alpha);
		FWbLifeAnim Anim = A.Now.Anim;
		if (A.Was.Anim.Clip == Anim.Clip && A.Was.Anim.From == Anim.From)
		{
			Anim.Frame = FMath::Lerp(A.Was.Anim.Frame, Anim.Frame, Alpha);
			Anim.FromFrame = FMath::Lerp(A.Was.Anim.FromFrame, Anim.FromFrame, Alpha);
			Anim.Blend = FMath::Lerp(A.Was.Anim.Blend, Anim.Blend, float(Alpha));
		}
		const FTransform Xf(FRotator(0.0, FWbAssets::YawForBearing(FMath::RadiansToDegrees(Yaw)), 0.0), Wb::ToUE(Pos.X, Pos.Y, Z), FVector(A.Scale));
		Render.Set(A.Kind, A.Slot, Xf, Anim);
	}
	Render.Push(bCut);
}

void AWbLife::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (!bBegun || Agents.Num() == 0) { return; }
	// The game's clock where there is one (it pauses, speeds up and is warped with the game); the frame's otherwise.
	const double Before = Clock;
	Clock = Bridge ? Bridge->GetSimSeconds() : Clock + double(DeltaTime);
	const int64 Target = FMath::FloorToInt64(Clock / StepSeconds);
	int64 Due = Target - StepsDone;
	// A hard cut (the film runs the world forward): no need to live through every tick of what nobody saw.
	const bool bCut = Due > 90 || Clock < Before;
	const int64 MaxCatchUp = FMath::RoundToInt64(FWbTune::Get().F(TEXT("life.catchup_s"), 45.0f) / StepSeconds);
	if (Due > MaxCatchUp) { StepsDone = Target - MaxCatchUp; Due = MaxCatchUp; }
	if (Due < 0) { StepsDone = Target; Due = 0; }
	const double T0 = FPlatformTime::Seconds();
	for (int64 I = 0; I < Due; ++I) { Step(StepSeconds); }
	StepsDone = Target;
	const double T1 = FPlatformTime::Seconds();
	Draw(FMath::Clamp(Clock / StepSeconds - double(Target), 0.0, 1.0), bCut);
	const double T2 = FPlatformTime::Seconds();

	Stats.Agents = Agents.Num();
	Stats.Steps = int32(Due);
	Stats.StepMs = (T1 - T0) * 1000.0;
	Stats.PushMs = Render.GetStats().PushMs;
	Stats.DrawMs = (T2 - T1) * 1000.0 - Stats.PushMs;
	SumStep += Stats.StepMs; SumDraw += Stats.DrawMs; SumPush += Stats.PushMs;
	++LogFrames;
	LogClock += DeltaTime;
	if (LogClock >= 5.0)
	{
		UE_LOG(LogWb, Display, TEXT("LogWb: life: t=%.1f s  %d alive in %d meshes; per frame: step %.3f ms, pose %.3f ms, push %.3f ms"),
			Clock, Agents.Num(), Render.GetStats().Kinds, SumStep / LogFrames, SumDraw / LogFrames, SumPush / LogFrames);
		LogClock = 0.0; SumStep = SumDraw = SumPush = 0.0; LogFrames = 0;
	}
}
