#include "WbLife.h"
#include "WbCamera.h"
#include "WbCommon.h"
#include "WbTune.h"

#include "Camera/CameraComponent.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

namespace
{
	TWeakObjectPtr<AWbLife> GLife;

	UProceduralMeshComponent* NewMesh(AActor* Owner, USceneComponent* Root)
	{
		UProceduralMeshComponent* C = NewObject<UProceduralMeshComponent>(Owner);
		C->SetupAttachment(Root);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(false);
		C->bUseAsyncCooking = false;
		C->SetMobility(EComponentMobility::Movable);
		C->RegisterComponent();
		return C;
	}

	UMaterialInterface* Mat(const TCHAR* Name)
	{
		return LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/Tiles/Materials/%s.%s"), Name, Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
	}

	float Smooth(float A, float B, float X) { return FMath::SmoothStep(A, B, X); }

	// the sun's light travels along this (tune sun.elevation, sun.yaw, as AWbSky sets it)
	FVector SunTravel()
	{
		const FWbTune& T = FWbTune::Get();
		return FRotator(-T.F(TEXT("sun.elevation"), 46.0f), T.F(TEXT("sun.yaw"), -10.0f), 0.0f).Vector();
	}
}

AWbLife::AWbLife()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

AWbLife* AWbLife::Get(UWorld* World)
{
	if (!World) { return nullptr; }
	if (GLife.IsValid() && GLife->GetWorld() == World) { return GLife.Get(); }
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AWbLife* L = World->SpawnActor<AWbLife>(FVector::ZeroVector, FRotator::ZeroRotator, P);
	if (!L) { return nullptr; }
	L->SteamMesh = NewMesh(L, L->RootComponent);
	L->ShadowMesh = NewMesh(L, L->RootComponent);
	L->WispMesh = NewMesh(L, L->RootComponent);
	L->SteamMat = Mat(TEXT("MI_LookSteam"));
	L->ShadowMat = Mat(TEXT("MI_LookSteamShadow"));
	L->WispMat = Mat(TEXT("MI_LookWisp"));
	for (TActorIterator<AWbCameraRig> It(World); It; ++It) { L->Rig = *It; break; }
	UE_LOG(LogWb, Display, TEXT("LogWb: life: steam sprites %s, wisps %s"), L->SteamMat ? TEXT("on") : TEXT("missing (MI_LookSteam)"), L->WispMat ? TEXT("on") : TEXT("missing (MI_LookWisp)"));
	GLife = L;
	return L;
}

FVector AWbLife::WindVelocity(float Scale)
{
	const FWbTune& T = FWbTune::Get();
	const float Yaw = FMath::DegreesToRadians(T.F(TEXT("wind.dir"), 25.0f));
	const float Speed = FMath::Clamp(T.F(TEXT("wind.speed"), 0.45f), 0.0f, 1.0f);
	return FVector(FMath::Cos(Yaw), FMath::Sin(Yaw), 0.0f) * (60.0f + 700.0f * Speed) * Scale;
}

bool AWbLife::View(FVector& Eye, FVector& Fwd, FVector& Right, FVector& Up) const
{
	if (!Rig || !Rig->Camera) { return false; }
	const FTransform X = Rig->Camera->GetComponentTransform();
	Eye = X.GetLocation();
	Fwd = X.GetRotation().GetForwardVector();
	Right = X.GetRotation().GetRightVector();
	Up = X.GetRotation().GetUpVector();
	return true;
}

void AWbLife::Build(UProceduralMeshComponent* C, UMaterialInterface* M, TArray<FSprite>& S, const FVector& Eye, const FVector& Right, const FVector& Up, int32 Grid,
	TFunctionRef<float(const FVector&)> VertexFade)
{
	if (S.Num() == 0) { C->ClearAllMeshSections(); return; }
	S.Sort([&Eye](const FSprite& A, const FSprite& B) { return FVector::DistSquared(A.P, Eye) > FVector::DistSquared(B.P, Eye); });
	TArray<FVector> Pos; TArray<FVector> Nrm; TArray<FVector2D> Uv; TArray<FColor> Col; TArray<int32> Idx; TArray<FProcMeshTangent> Tan;
	const int32 N1 = Grid + 1;
	Pos.Reserve(S.Num() * N1 * N1);
	for (const FSprite& Sp : S)
	{
		const float Cs = FMath::Cos(Sp.Spin), Sn = FMath::Sin(Sp.Spin);
		const FVector R = (Right * Cs + Up * Sn) * (Sp.Size * 0.5f), U = (Up * Cs - Right * Sn) * (Sp.Size * 0.5f);
		const float U0 = (Sp.Frame % 2) * 0.5f, V0 = (Sp.Frame / 2 % 2) * 0.5f;
		const int32 Base = Pos.Num();
		for (int32 j = 0; j <= Grid; ++j)
		{
			for (int32 i = 0; i <= Grid; ++i)
			{
				const float a = float(i) / Grid, b = float(j) / Grid;
				const FVector P = Sp.P + R * (2.0f * a - 1.0f) - U * (2.0f * b - 1.0f);
				Pos.Add(P);
				// lit from above like a cloud, whatever side the camera sees
				Nrm.Add(FVector::UpVector);
				Uv.Add(FVector2D(U0 + 0.5f * a, V0 + 0.5f * b));
				const float Fade = Grid > 1 ? VertexFade(P) : 1.0f;
				FLinearColor Cl = Sp.Color;
				Cl.A = FMath::Clamp(Sp.Alpha * Fade, 0.0f, 1.0f);
				Col.Add(Cl.ToFColor(false));
			}
		}
		for (int32 j = 0; j < Grid; ++j)
		{
			for (int32 i = 0; i < Grid; ++i)
			{
				const int32 A = Base + j * N1 + i, B = A + 1, Cc = A + N1, D = Cc + 1;
				Idx.Append({ A, B, D, A, D, Cc });
			}
		}
	}
	C->CreateMeshSection(0, Pos, Idx, Nrm, Uv, Col, Tan, false);
	C->SetMaterial(0, M);
}

void AWbLife::BuildFlat(UProceduralMeshComponent* C, UMaterialInterface* M, const TArray<FSprite>& S)
{
	if (S.Num() == 0 || !M) { C->ClearAllMeshSections(); return; }
	TArray<FVector> Pos; TArray<FVector> Nrm; TArray<FVector2D> Uv; TArray<FColor> Col; TArray<int32> Idx; TArray<FProcMeshTangent> Tan;
	for (const FSprite& Sp : S)
	{
		const float Cs = FMath::Cos(Sp.Spin), Sn = FMath::Sin(Sp.Spin);
		const FVector R = FVector(Cs, Sn, 0.0f) * (Sp.Size * 0.5f), U = FVector(-Sn, Cs, 0.0f) * (Sp.Size * 0.5f);
		const float U0 = (Sp.Frame % 2) * 0.5f, V0 = (Sp.Frame / 2 % 2) * 0.5f;
		const int32 Base = Pos.Num();
		Pos.Append({ Sp.P - R - U, Sp.P + R - U, Sp.P + R + U, Sp.P - R + U });
		Nrm.Append({ FVector::UpVector, FVector::UpVector, FVector::UpVector, FVector::UpVector });
		Uv.Append({ FVector2D(U0, V0), FVector2D(U0 + 0.5f, V0), FVector2D(U0 + 0.5f, V0 + 0.5f), FVector2D(U0, V0 + 0.5f) });
		const FColor Cl = FLinearColor(1.0f, 1.0f, 1.0f, FMath::Clamp(Sp.Alpha, 0.0f, 1.0f)).ToFColor(false);
		Col.Append({ Cl, Cl, Cl, Cl });
		Idx.Append({ Base, Base + 2, Base + 1, Base, Base + 3, Base + 2 });
	}
	C->CreateMeshSection(0, Pos, Idx, Nrm, Uv, Col, Tan, false);
	C->SetMaterial(0, M);
}

bool AWbLife::Steam(float Dt, const TMap<uint32, FTransform>& Chimneys, const TMap<uint32, float>& Speeds, TFunctionRef<double(double, double)> GroundZ)
{
	if (!SteamMat || FWbTune::Get().F(TEXT("steam.sprites"), 1.0f) < 0.5f) { return false; }
	const FWbTune& T = FWbTune::Get();
	const float ChuffCm = T.F(TEXT("steam.chuff_m"), 2.4f) * 100.0f;
	const float FullSpeed = T.F(TEXT("steam.full_cms"), 1400.0f);
	const float Rise = T.F(TEXT("steam.rise_cm"), 420.0f), Life = T.F(TEXT("steam.life"), 4.2f), Size = T.F(TEXT("steam.size_cm"), 50.0f);
	const float Grow = T.F(TEXT("steam.grow"), 4.2f), Alpha = T.F(TEXT("steam.alpha"), 0.8f), Inherit = T.F(TEXT("steam.inherit"), 0.15f);
	const float Drag = T.F(TEXT("steam.drag"), 1.1f), Buoy = T.F(TEXT("steam.buoy_cms"), 45.0f), IdleHz = T.F(TEXT("steam.idle_hz"), 1.4f);
	const float Gust = FMath::Clamp(T.F(TEXT("wind.gust"), 0.5f), 0.0f, 1.0f);
	const FVector Wind = WindVelocity(T.F(TEXT("steam.wind"), 1.0f)) * (1.0f + Gust * 0.45f * FMath::Sin(Clock * 0.71) * FMath::Sin(Clock * 0.23 + 1.0));
	auto Spawn = [&](const FTransform& C, float Speed, float Vigour, bool bChuff)
	{
		if (Puffs.Num() >= 900) { return; }
		FPuff F;
		const FVector Fwd = C.GetRotation().GetForwardVector();
		F.P = C.GetLocation() + FVector(Rng.FRandRange(-8.f, 8.f), Rng.FRandRange(-8.f, 8.f), 0.0f);
		F.V = FVector(Rng.FRandRange(-30.f, 30.f), Rng.FRandRange(-30.f, 30.f), Rise * Rng.FRandRange(0.8f, 1.15f) * (bChuff ? 0.75f + 0.5f * Vigour : 0.45f)) + Fwd * Speed * Inherit;
		F.Age = 0.0f;
		F.Life = Life * Rng.FRandRange(0.8f, 1.2f) * (bChuff ? 1.0f : 0.7f);
		F.Size = Size * Rng.FRandRange(0.8f, 1.2f) * (bChuff ? 1.0f : 0.75f);
		F.Grow = Grow * Rng.FRandRange(0.85f, 1.15f);
		F.Spin = Rng.FRandRange(0.0f, 2.0f * PI);
		F.SpinRate = Rng.FRandRange(-0.35f, 0.35f);
		F.Frame = Rng.RandRange(0, 3);
		Puffs.Add(F);
	};
	for (const TPair<uint32, FTransform>& C : Chimneys)
	{
		FEngine& E = Engines.FindOrAdd(C.Key);
		const float Speed = Speeds.FindRef(C.Key);
		const float Vigour = FMath::Clamp(Speed / FullSpeed, 0.0f, 1.0f);
		if (Speed > 40.0f)
		{
			// a chuff every so many metres run: the beat follows the wheels
			E.Run += Speed * Dt;
			int32 Guard = 0;
			while (E.Run >= ChuffCm && Guard++ < 3) { E.Run -= ChuffCm; Spawn(C.Value, Speed, Vigour, true); Spawn(C.Value, Speed, Vigour, true); }
			E.Run = FMath::Min(E.Run, ChuffCm);
			E.Idle = 0.0f;
		}
		else
		{
			E.Idle += Dt * IdleHz;
			while (E.Idle >= 1.0f) { E.Idle -= 1.0f; Spawn(C.Value, 0.0f, 0.0f, false); }
		}
	}
	for (auto It = Engines.CreateIterator(); It; ++It) { if (!Chimneys.Contains(It.Key())) { It.RemoveCurrent(); } }
	const float Kh = 1.0f - FMath::Exp(-Drag * Dt), Kz = 1.0f - FMath::Exp(-1.6f * Dt);
	for (int32 i = Puffs.Num() - 1; i >= 0; --i)
	{
		FPuff& F = Puffs[i];
		F.Age += Dt;
		if (F.Age >= F.Life) { Puffs.RemoveAtSwap(i, 1, EAllowShrinking::No); continue; }
		F.V.X += (Wind.X - F.V.X) * Kh;
		F.V.Y += (Wind.Y - F.V.Y) * Kh;
		F.V.Z += (Buoy - F.V.Z) * Kz;
		F.P += F.V * Dt;
		F.Spin += F.SpinRate * Dt;
	}
	FVector Eye, Fwd, Right, Up;
	if (!View(Eye, Fwd, Right, Up)) { return true; }
	TArray<FSprite> S, Sh;
	S.Reserve(Puffs.Num());
	const FVector Sun = SunTravel();
	const float ShadowK = T.F(TEXT("steam.shadow"), 0.4f);
	for (const FPuff& F : Puffs)
	{
		const float t = F.Age / F.Life;
		const float R = F.Size * (0.5f + F.Grow * FMath::Sqrt(t));
		const float A = Alpha * Smooth(0.0f, 0.05f, t) * FMath::Pow(1.0f - t, 1.5f);
		// the sheet's puffs fill about 0.62 of their frame
		FSprite Sp{ F.P, 2.0f * R / 0.62f, F.Spin, A, F.Frame, FLinearColor(1.0f, 1.0f, 1.0f) };
		S.Add(Sp);
		if (ShadowMat && ShadowK > 0.0f && Sun.Z < -0.05f)
		{
			// where the sun's ray through the puff meets the ground (twice, for slopes)
			double G = GroundZ(F.P.X, F.P.Y);
			FVector Q = F.P + Sun * ((F.P.Z - G) / -Sun.Z);
			G = GroundZ(Q.X, Q.Y);
			Q = F.P + Sun * ((F.P.Z - G) / -Sun.Z);
			Sh.Add(FSprite{ FVector(Q.X, Q.Y, G + 12.0), Sp.Size * 0.95f, F.Spin, A * ShadowK, F.Frame, FLinearColor::White });
		}
	}
	Build(SteamMesh, SteamMat, S, Eye, Right, Up, 1, [](const FVector&) { return 1.0f; });
	BuildFlat(ShadowMesh, ShadowMat, Sh);
	return true;
}

void AWbLife::Wisps(float Dt)
{
	const FWbTune& T = FWbTune::Get();
	FVector Eye, Fwd, Right, Up;
	if (!WispMat || !View(Eye, Fwd, Right, Up) || T.F(TEXT("cloud.wisps"), 1.0f) < 0.5f) { WispMesh->ClearAllMeshSections(); return; }
	const FWbView& V = Rig->GetView();
	const float Tiles = float(Rig->TilesAcross());
	const float Zoom = Smooth(T.F(TEXT("cloud.wisp_from_tiles"), 45.0f), T.F(TEXT("cloud.wisp_full_tiles"), 100.0f), Tiles) * T.F(TEXT("cloud.wisp_alpha"), 0.4f);
	if (Zoom < 0.003f) { WispMesh->ClearAllMeshSections(); return; }
	const int32 Count = FMath::Clamp(int32(T.F(TEXT("cloud.wisp_count"), 16.0f)), 0, 64);
	const double Box = T.F(TEXT("cloud.wisp_box_km"), 9.0f) * 100000.0;
	const double Lo = T.F(TEXT("cloud.wisp_lo_m"), 700.0f) * 100.0, Hi = T.F(TEXT("cloud.wisp_hi_m"), 1500.0f) * 100.0;
	const float SizeLo = T.F(TEXT("cloud.wisp_size_lo_m"), 450.0f) * 100.0f, SizeHi = T.F(TEXT("cloud.wisp_size_hi_m"), 1000.0f) * 100.0f;
	const FVector Wind = WindVelocity(T.F(TEXT("cloud.wisp_wind"), 2.5f));
	// the wind's direction on the screen, so the wisps stretch along it (the sheet's wisps lean about 25 degrees)
	const float WindAng = FMath::Atan2(float(FVector::DotProduct(Wind, Up)), float(FVector::DotProduct(Wind, Right))) - FMath::DegreesToRadians(25.0f);
	TArray<FSprite> S;
	for (int32 i = 0; i < Count; ++i)
	{
		FRandomStream R(7919 * i + 13);
		const FVector2D Base(R.FRand() * Box, R.FRand() * Box);
		const double Z = FMath::Lerp(Lo, Hi, double(R.FRand()));
		const float Size = FMath::Lerp(SizeLo, SizeHi, R.FRand());
		const int32 Frame = R.RandRange(0, 3);
		const float A = FMath::Lerp(0.55f, 1.0f, R.FRand());
		const float Spin = WindAng + R.FRandRange(-0.25f, 0.25f) + (R.FRand() < 0.5f ? PI : 0.0f);
		FVector2D Rel = Base + FVector2D(Wind.X, Wind.Y) * Clock * (0.8 + 0.4 * R.FRand()) - FVector2D(V.Focus.X, V.Focus.Y);
		Rel.X -= Box * FMath::Floor(Rel.X / Box + 0.5);
		Rel.Y -= Box * FMath::Floor(Rel.Y / Box + 0.5);
		const float Edge = float(FMath::Max(FMath::Abs(Rel.X), FMath::Abs(Rel.Y)) / (Box * 0.5));
		const FVector P(V.Focus.X + Rel.X, V.Focus.Y + Rel.Y, Z);
		const float Near = Smooth(0.25f, 0.5f, float(FVector::Dist(P, Eye) / V.Dist));
		const float Below = Smooth(200.0f * 100.0f, 500.0f * 100.0f, float(Eye.Z - Z));
		const float Alpha = Zoom * A * (1.0f - Smooth(0.6f, 1.0f, Edge)) * Near * Below;
		if (Alpha > 0.002f) { S.Add(FSprite{ P, Size, Spin, Alpha, Frame, FLinearColor::White }); }
	}
	// never over the pointer's working area
	FVector2f Mouse(-1e6f, -1e6f);
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController()) { float Mx, My; if (PC->GetMousePosition(Mx, My)) { Mouse = FVector2f(Mx, My); } }
	const float H = FMath::Max(1.0f, Rig->GetViewSize().Y);
	const float Keep = T.F(TEXT("cloud.wisp_pointer"), 0.15f);
	Build(WispMesh, WispMat, S, Eye, Right, Up, 4, [&](const FVector& P)
	{
		FVector2f Px;
		if (!Rig->Project(P, Px)) { return 1.0f; }
		return FMath::Lerp(Keep, 1.0f, Smooth(0.12f * H, 0.34f * H, (Px - Mouse).Size()));
	});
}

void AWbLife::Tick(float Dt)
{
	Super::Tick(Dt);
	Clock += Dt;
	if (!Rig) { for (TActorIterator<AWbCameraRig> It(GetWorld()); It; ++It) { Rig = *It; break; } }
	Wisps(Dt);
}
