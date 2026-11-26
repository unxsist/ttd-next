#include "WbLife.h"
#include "WbCamera.h"
#include "WbCommon.h"
#include "WbLand.h"
#include "WbTune.h"
#include "WbTownLife.h"     // night-life
#include "WbPeople.h"       // life-2
#include "WbWorksLife.h"    // life-works

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"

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
	L->SmallMesh = NewMesh(L, L->RootComponent);
	L->SmallMat = Mat(TEXT("M_LookSmallLife"));
	for (TActorIterator<AWbCameraRig> It(World); It; ++It) { L->Rig = *It; break; }
	if (UStaticMesh* Gull = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Tiles/Life/SM_life_gull.SM_life_gull"), nullptr, LOAD_NoWarn | LOAD_Quiet))
	{
		UInstancedStaticMeshComponent* B = NewObject<UInstancedStaticMeshComponent>(L);
		B->SetupAttachment(L->RootComponent);
		B->SetStaticMesh(Gull);
		B->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		B->SetCastShadow(true);
		B->SetMobility(EComponentMobility::Movable);
		B->NumCustomDataFloats = 2;
		B->RegisterComponent();
		L->BirdMesh = B;
	}
	UE_LOG(LogWb, Display, TEXT("LogWb: life: steam sprites %s, wisps %s, butterflies and leaves %s"), L->SteamMat ? TEXT("on") : TEXT("missing (MI_LookSteam)"), L->WispMat ? TEXT("on") : TEXT("missing (MI_LookWisp)"),
		L->SmallMat ? TEXT("on") : TEXT("missing (M_LookSmallLife)"));
	GLife = L;
	AWbTownLife::Get(World);     // night-life: the towns' chimney smoke and crossing gates (WbTownLife.cpp)
	AWbPeople::Get(World);       // life-2: people, carts and farm animals (WbPeople.cpp)
	AWbWorksLife::Get(World);    // life-works: men, horses, cranes and saws at the camps and works (WbWorksLife.cpp)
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
	TFunctionRef<float(const FVector&)> VertexFade, float Round)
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
		const FVector Rn = R.GetSafeNormal(), Un = U.GetSafeNormal(), Toward = FVector::CrossProduct(Right, Up).GetSafeNormal() * -1.0f;
		for (int32 j = 0; j <= Grid; ++j)
		{
			for (int32 i = 0; i <= Grid; ++i)
			{
				const float a = float(i) / Grid, b = float(j) / Grid;
				const FVector P = Sp.P + R * (2.0f * a - 1.0f) - U * (2.0f * b - 1.0f);
				Pos.Add(P);
				// lit from above like a cloud, whatever side the camera sees; or (Round) like a ball, its rim turned away from the eye
				Nrm.Add(Round > 0.0f ? (Rn * ((2.0f * a - 1.0f) * Round) - Un * ((2.0f * b - 1.0f) * Round) + Toward).GetSafeNormal() : FVector::UpVector);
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

TSet<uint32> AWbLife::ThinSteam;     // game-age 2b
TMap<uint32, double> AWbLife::Burst;     // step 3: engines that blow a burst of steam until a time (the turn of an age)

bool AWbLife::Steam(float Dt, const TMap<uint32, FTransform>& Chimneys, const TMap<uint32, float>& Speeds, TFunctionRef<double(double, double)> GroundZ,
	const TArray<FVector>* Bodies)
{
	if (!SteamMat || FWbTune::Get().F(TEXT("steam.sprites"), 1.0f) < 0.5f) { return false; }
	const FWbTune& T = FWbTune::Get();
	// s3b-sharp: steam.hide 1 draws no steam at all (a measuring switch: the trail lies over the wagons)
	if (SteamMesh) { SteamMesh->SetVisibility(T.F(TEXT("steam.hide"), 0.0f) < 0.5f); }
	const float ChuffCm = T.F(TEXT("steam.chuff_m"), 2.4f) * 100.0f;
	const float FullSpeed = T.F(TEXT("steam.full_cms"), 1400.0f);
	const float Rise = T.F(TEXT("steam.rise_cm"), 420.0f), Life = T.F(TEXT("steam.life"), 4.2f), Size = T.F(TEXT("steam.size_cm"), 50.0f);
	const float Grow = T.F(TEXT("steam.grow"), 4.2f), Alpha = T.F(TEXT("steam.alpha"), 0.8f), Inherit = T.F(TEXT("steam.inherit"), 0.15f);
	const float Drag = T.F(TEXT("steam.drag"), 1.1f), Buoy = T.F(TEXT("steam.buoy_cms"), 45.0f), IdleHz = T.F(TEXT("steam.idle_hz"), 1.4f);
	const float Gust = FMath::Clamp(T.F(TEXT("wind.gust"), 0.5f), 0.0f, 1.0f);
	// hero: puffs a chuff (overlapping, so they merge into billows), how far apart they start, and their light
	const int32 MaxPuffs = FMath::Clamp(int32(T.F(TEXT("steam.max"), 900.0f)), 50, 4000);
	const float Fill = T.F(TEXT("steam.fill"), 0.0f);
	const int32 PerChuff = FMath::Clamp(int32(T.F(TEXT("steam.per_chuff"), 2.0f)), 1, 6);
	const float Spread = T.F(TEXT("steam.spread_cm"), 8.0f), Tone = T.F(TEXT("steam.tone"), 1.0f), Round = T.F(TEXT("steam.round"), 0.0f);
	const FVector Wind = WindVelocity(T.F(TEXT("steam.wind"), 1.0f)) * (1.0f + Gust * 0.45f * FMath::Sin(Clock * 0.71) * FMath::Sin(Clock * 0.23 + 1.0));
	// art-rail: a standing engine's steam rises as a column (steam.column_s seconds of strong lift and little wind, then
	// it bends over downwind and spreads), instead of lying as a haze; 0 turns it off
	const float ColS = T.F(TEXT("steam.column_s"), 0.0f), ColRise = T.F(TEXT("steam.column_rise_cm"), 360.0f);
	const float ColBuoy = T.F(TEXT("steam.column_buoy_cms"), 260.0f), ColWind = T.F(TEXT("steam.column_wind"), 0.12f);
	const float ColSize = T.F(TEXT("steam.column_size"), 0.5f), ColHz = T.F(TEXT("steam.column_hz"), 6.0f), ColGrow = T.F(TEXT("steam.column_grow"), 0.45f);

	// hero-3 (steam.beats 1): the plume in beats that shoot up out of the chimney, high above the roofs within a coach
	// length, then trail and thin downwind; a standing engine breathes a lazy column the wind bends and a wisp at its
	// safety valve; a start gives a few strong beats and steam from the cylinder cocks low at both sides
	const bool bBeats = T.F(TEXT("steam.beats"), 0.0f) > 0.5f;
	const int32 BeatPuffs = FMath::Clamp(int32(T.F(TEXT("steam.beat_puffs"), 2.0f)), 1, 6);
	const float BeatRise = T.F(TEXT("steam.beat_rise_cms"), 900.0f), BeatKz = T.F(TEXT("steam.beat_kz"), 2.2f), BeatBuoy = T.F(TEXT("steam.beat_buoy_cms"), 110.0f);
	const float BeatSize = T.F(TEXT("steam.beat_size_cm"), 70.0f), BeatGrow = T.F(TEXT("steam.beat_grow"), 2.6f), BeatLife = T.F(TEXT("steam.beat_life"), 3.4f);
	const float BeatAlpha = T.F(TEXT("steam.beat_alpha"), 0.55f), BeatDrag = T.F(TEXT("steam.beat_drag"), 1.6f), BeatFade = T.F(TEXT("steam.beat_fade"), 2.0f);
	const float StandHz = T.F(TEXT("steam.stand_hz"), 5.0f), StandRise = T.F(TEXT("steam.stand_rise_cms"), 160.0f), StandWind = T.F(TEXT("steam.stand_wind"), 0.35f);
	const float StandSize = T.F(TEXT("steam.stand_size_cm"), 45.0f), StandGrow = T.F(TEXT("steam.stand_grow"), 2.4f), StandLife = T.F(TEXT("steam.stand_life"), 6.0f);
	const float StandAlpha = T.F(TEXT("steam.stand_alpha"), 0.42f), StandFade = T.F(TEXT("steam.stand_fade"), 1.4f);
	const float StandWindMax = T.F(TEXT("steam.stand_wind_max"), 1.0f), StandWindRate = T.F(TEXT("steam.stand_wind_rate"), 0.12f);
	const float ValveHz = T.F(TEXT("steam.valve_hz"), 12.0f), ValveAlpha = T.F(TEXT("steam.valve_alpha"), 0.35f);
	auto Vec = [&T](const TCHAR* K, const FVector& D) { const FLinearColor V = T.C(K, FLinearColor(D.X, D.Y, D.Z)); return FVector(V.R, V.G, V.B); };
	const FVector ValveAt = Vec(TEXT("steam.valve_at_cm"), FVector(-325.0f, 0.0f, -70.0f));
	const float StartM = T.F(TEXT("steam.start_m"), 16.0f) * 100.0f, StartK = T.F(TEXT("steam.start_k"), 1.4f), StartStood = T.F(TEXT("steam.start_after_s"), 1.0f);
	const float CocksM = T.F(TEXT("steam.cocks_m"), 9.0f) * 100.0f, CocksHz = T.F(TEXT("steam.cocks_hz"), 22.0f), CocksAlpha = T.F(TEXT("steam.cocks_alpha"), 0.45f);
	const FVector CocksAt = Vec(TEXT("steam.cocks_at_cm"), FVector(-40.0f, 115.0f, -315.0f));
	const float Clear = T.F(TEXT("steam.clear"), 0.0f), ClearCm = T.F(TEXT("steam.clear_cm"), 170.0f), ClearMin = T.F(TEXT("steam.clear_min"), 0.22f);
	const float ClearFrom = T.F(TEXT("steam.clear_from_cm"), 45.0f), ClearColumn = T.F(TEXT("steam.clear_column"), 0.35f);

	auto Spawn = [&](const FTransform& C, float Speed, float Vigour, bool bChuff)
	{
		if (Puffs.Num() >= MaxPuffs) { return; }
		FPuff F;
		const FVector Fwd = C.GetRotation().GetForwardVector();
		F.P = C.GetLocation() + FVector(Rng.FRandRange(-Spread, Spread), Rng.FRandRange(-Spread, Spread), Rng.FRandRange(0.0f, Spread));
		// hero: at speed the puffs of a chuff spread back over the run since the last one, so the chuffs merge into a plume;
		// pulling away (low vigour) they stay apart as distinct beats
		if (bChuff) { F.P -= Fwd * (Rng.FRand() * ChuffCm * Fill * Vigour * Vigour); }
		F.V = FVector(Rng.FRandRange(-30.f, 30.f), Rng.FRandRange(-30.f, 30.f), Rise * Rng.FRandRange(0.8f, 1.15f) * (bChuff ? 0.75f + 0.5f * Vigour : 0.45f)) + Fwd * Speed * Inherit;
		F.Age = 0.0f;
		F.Life = Life * Rng.FRandRange(0.8f, 1.2f) * (bChuff ? 1.0f : 0.7f);
		F.Size = Size * Rng.FRandRange(0.8f, 1.2f) * (bChuff ? 1.0f : 0.75f);
		F.Grow = Grow * Rng.FRandRange(0.85f, 1.15f);
		F.Spin = Rng.FRandRange(0.0f, 2.0f * PI);
		F.SpinRate = Rng.FRandRange(-0.35f, 0.35f);
		F.Frame = Rng.RandRange(0, 3);
		F.Col = 0.0f;
		F.Drag = Drag; F.Buoy = Buoy;
		if (!bChuff && ColS > 0.0f)
		{
			F.P = C.GetLocation() + FVector(Rng.FRandRange(-Spread, Spread) * 0.5f, Rng.FRandRange(-Spread, Spread) * 0.5f, 0.0f);
			F.V = FVector(Rng.FRandRange(-10.f, 10.f), Rng.FRandRange(-10.f, 10.f), ColRise * Rng.FRandRange(0.85f, 1.15f));
			F.Life = Life * Rng.FRandRange(0.85f, 1.15f);
			F.Size = Size * ColSize * Rng.FRandRange(0.85f, 1.15f);
			F.Col = ColS * Rng.FRandRange(0.8f, 1.2f);
			F.Grow = Grow * ColGrow * Rng.FRandRange(0.85f, 1.15f);      // narrow while it rises, a soft head at the top
		}
		Puffs.Add(F);
	};
	// hero-3: one puff of the new kinds. At is the chimney's frame (the body's turn, the chimney top's place); Off a place
	// in that frame; Vel the start velocity in it plus the world velocity Carry
	auto Puff = [&](uint8 Kind, const FTransform& C, const FVector& Off, const FVector& Vel, const FVector& Carry, float Sz, float Gr, float Lf, float Al,
		float Dr, float Wk, float By, float Kz, float Fade)
	{
		if (Puffs.Num() >= MaxPuffs) { return; }
		FPuff F;
		F.P = C.TransformPosition(Off);
		F.V = C.GetRotation().RotateVector(Vel) + Carry;
		F.Age = 0.0f;
		F.Life = Lf * Rng.FRandRange(0.85f, 1.15f);
		F.Size = Sz * Rng.FRandRange(0.85f, 1.15f);
		F.Grow = Gr * Rng.FRandRange(0.85f, 1.15f);
		F.Spin = Rng.FRandRange(0.0f, 2.0f * PI);
		F.SpinRate = Rng.FRandRange(-0.35f, 0.35f);
		F.Frame = Rng.RandRange(0, 3);
		F.Drag = Dr; F.WindK = Wk; F.Buoy = By; F.Kz = Kz; F.AlphaK = Al; F.FadePow = Fade; F.Kind = Kind;
		Puffs.Add(F);
	};
	auto Jit = [&](float A) { return FVector(Rng.FRandRange(-A, A), Rng.FRandRange(-A, A), Rng.FRandRange(-A, A)); };
	// hero: the puffs go to the engines in and near the view (far off, unseen, an engine makes none: with 20 trains the
	// cap went to engines nobody saw); at the whole-map zoom everything is near
	const double NearCm = Rig ? Rig->TilesAcross() * Wb::TileUU * T.F(TEXT("steam.near"), 1.3f) : 1e12;
	const FVector Focus = Rig ? FVector(Rig->GetView().Focus) : FVector::ZeroVector;
	for (const TPair<uint32, FTransform>& C : Chimneys)
	{
		if (FVector::Dist2D(C.Value.GetLocation(), Focus) > NearCm) { Engines.Remove(C.Key); continue; }
		FEngine& E = Engines.FindOrAdd(C.Key);
		const float Speed = Speeds.FindRef(C.Key);
		const float Vigour = FMath::Clamp(Speed / FullSpeed, 0.0f, 1.0f);
		const FVector Fwd = C.Value.GetRotation().GetForwardVector();
		// step 3: the turn of an age: one whistle and a burst of steam, a tall white column out of the chimney and the
		// safety valve for most of a second
		if (const double* Until = Burst.Find(C.Key))
		{
			if (FPlatformTime::Seconds() > *Until) { Burst.Remove(C.Key); }
			else
			{
				for (int32 k = 0; k < 2; ++k)
				{
					Puff(0, C.Value, Jit(8.0f), FVector(Rng.FRandRange(-40.f, 40.f), Rng.FRandRange(-40.f, 40.f), Rng.FRandRange(520.f, 700.f)), Fwd * Speed * 0.3f,
						BeatSize * 1.1f, BeatGrow, BeatLife * 1.2f, BeatAlpha, BeatDrag, 1.0f, BeatBuoy, BeatKz, BeatFade);
				}
				Puff(2, C.Value, ValveAt + Jit(4.0f) * FVector(1, 1, 0), FVector(Rng.FRandRange(-20.f, 20.f), Rng.FRandRange(-20.f, 20.f), Rng.FRandRange(600.f, 800.f)), FVector::ZeroVector,
					22.0f, 3.0f, 1.5f, ValveAlpha * 1.8f, 1.4f, 0.7f, 90.0f, 2.5f, 1.6f);
			}
		}
		if (!bBeats)
		{
			if (Speed > 40.0f)
			{
				// a chuff every so many metres run: the beat follows the wheels
				E.Run += Speed * Dt;
				int32 Guard = 0;
				while (E.Run >= ChuffCm && Guard++ < 3) { E.Run -= ChuffCm; for (int32 k = 0; k < PerChuff; ++k) { Spawn(C.Value, Speed, Vigour, true); } }
				E.Run = FMath::Min(E.Run, ChuffCm);
				E.Idle = 0.0f;
			}
			else
			{
				E.Idle += Dt * (ColS > 0.0f ? ColHz : IdleHz);
				while (E.Idle >= 1.0f) { E.Idle -= 1.0f; Spawn(C.Value, 0.0f, 0.0f, false); }
			}
			continue;
		}
		if (Speed > 40.0f)
		{
			// pulling away after a stand: the first metres beat stronger and twice as often (the regulator wide open at
			// low speed), and the cylinder cocks blow steam low at both sides
			if (E.Stood >= StartStood) { E.StartRun = 0.0f; }
			E.Stood = 0.0f;
			E.StartRun += Speed * Dt;
			const float St = E.StartRun < StartM ? 1.0f - E.StartRun / StartM : 0.0f;     // 1 at the start, 0 after start_m
			const float Beat = ChuffCm * (St > 0.0f ? 0.5f : 1.0f);
			E.Run += Speed * Dt;
			int32 Guard = 0;
			while (E.Run >= Beat && Guard++ < 3)
			{
				E.Run -= Beat;
				// game-age 2b: out of coal the beat is thin: small, faint, one puff, hardly lifting
				const float Thin = ThinSteam.Contains(C.Key) ? T.F(TEXT("steam.crawl"), 0.42f) : 1.0f;
				const float K = (1.0f + (StartK - 1.0f) * St) * Thin;
				const float Up = BeatRise * (0.7f + 0.3f * Vigour + 0.4f * St) * (Thin < 1.0f ? 0.55f : 1.0f);
				for (int32 k = 0; k < (Thin < 1.0f ? 1 : BeatPuffs + (St > 0.3f ? 1 : 0)); ++k)
				{
					// the chimney's frame turns with the body; up is world up as the body barely pitches
					Puff(0, C.Value, Jit(Spread) + FVector(0, 0, Rng.FRandRange(0.0f, Spread)), FVector(Rng.FRandRange(-90.f, 90.f), Rng.FRandRange(-90.f, 90.f), Up * Rng.FRandRange(0.8f, 1.2f)),
						Fwd * Speed * Inherit, BeatSize * K, BeatGrow, BeatLife * (0.8f + 0.4f * K - 0.2f), BeatAlpha * FMath::Min(K, 1.25f), BeatDrag, 1.0f, BeatBuoy, BeatKz, BeatFade);
				}
			}
			E.Run = FMath::Min(E.Run, Beat);
			if (E.StartRun < CocksM && !ThinSteam.Contains(C.Key))
			{
				const float Cs = 1.0f - E.StartRun / CocksM;
				E.Cocks += Dt * CocksHz;
				while (E.Cocks >= 1.0f)
				{
					E.Cocks -= 1.0f;
					for (int32 Side = -1; Side <= 1; Side += 2)
					{
						const FVector At(CocksAt.X, CocksAt.Y * Side, CocksAt.Z);
						// shot out sideways and a little ahead, held low (little lift), quickly slowed by the air
						Puff(3, C.Value, At + Jit(6.0f), FVector(Rng.FRandRange(60.f, 160.f), Side * Rng.FRandRange(260.f, 420.f), Rng.FRandRange(10.f, 60.f)), FVector::ZeroVector,
							22.0f, 3.6f, 0.9f + 0.5f * Cs, CocksAlpha * (0.35f + 0.65f * Cs), 3.2f, 0.4f, 35.0f, 1.5f, 1.4f);
					}
				}
			}
			E.Idle = 0.0f; E.Valve = 0.0f;
		}
		else
		{
			E.Stood += Dt;
			E.StartRun = 1e9f; E.Cocks = 0.0f; E.Run = 0.0f;
			// breathing: a lazy column the wind bends over as it rises
			E.Idle += Dt * StandHz;
			while (E.Idle >= 1.0f)
			{
				E.Idle -= 1.0f;
				Puff(1, C.Value, Jit(5.0f) * FVector(1, 1, 0), FVector(Rng.FRandRange(-12.f, 12.f), Rng.FRandRange(-12.f, 12.f), StandRise * Rng.FRandRange(0.85f, 1.15f)), FVector::ZeroVector,
					StandSize, StandGrow, StandLife, StandAlpha, 0.55f, StandWind, StandRise * 0.75f, 0.6f, StandFade);
			}
			// and a thin hiss at the safety valve, now stronger, now weaker
			const float Lift = 0.55f + 0.45f * FMath::Sin(Clock * 0.9 + C.Key * 1.7) * FMath::Sin(Clock * 0.37 + C.Key);
			E.Valve += Dt * ValveHz * Lift;
			while (E.Valve >= 1.0f)
			{
				E.Valve -= 1.0f;
				Puff(2, C.Value, ValveAt + Jit(4.0f) * FVector(1, 1, 0), FVector(Rng.FRandRange(-20.f, 20.f), Rng.FRandRange(-20.f, 20.f), Rng.FRandRange(380.f, 520.f)), FVector::ZeroVector,
					16.0f, 3.0f, 1.3f, ValveAlpha, 1.4f, 0.7f, 90.0f, 2.5f, 1.6f);
			}
		}
	}
	for (auto It = Engines.CreateIterator(); It; ++It) { if (!Chimneys.Contains(It.Key())) { It.RemoveCurrent(); } }
	const float Kh0 = 1.0f - FMath::Exp(-Drag * Dt), Kz0 = 1.0f - FMath::Exp(-1.6f * Dt);
	for (int32 i = Puffs.Num() - 1; i >= 0; --i)
	{
		FPuff& F = Puffs[i];
		F.Age += Dt;
		if (F.Age >= F.Life) { Puffs.RemoveAtSwap(i, 1, EAllowShrinking::No); continue; }
		if (F.Kind == 0 && !bBeats)
		{
			// a column puff: little wind and a strong lift while young, easing into the plain drift
			const float Cu = F.Col > 0.0f ? FMath::Clamp(F.Age / F.Col, 0.0f, 1.0f) : 1.0f;
			const float Wk = FMath::Lerp(ColWind, 1.0f, Cu * Cu);
			F.V.X += (Wind.X - F.V.X) * Kh0 * Wk;
			F.V.Y += (Wind.Y - F.V.Y) * Kh0 * Wk;
			F.V.Z += (FMath::Lerp(ColBuoy, Buoy, Cu) - F.V.Z) * Kz0;
		}
		else
		{
			// hero-3: each puff in its own air; the higher a column puff has risen, the more of the wind it takes
			const float Kh = 1.0f - FMath::Exp(-F.Drag * Dt), Kz = 1.0f - FMath::Exp(-F.Kz * Dt);
			const float Wk = F.Kind == 1 ? FMath::Min(StandWindMax, F.WindK + F.Age * StandWindRate) : F.WindK;
			F.V.X += (Wind.X * Wk - F.V.X) * Kh;
			F.V.Y += (Wind.Y * Wk - F.V.Y) * Kh;
			F.V.Z += (F.Buoy - F.V.Z) * Kz;
		}
		F.P += F.V * Dt;
		F.Spin += F.SpinRate * Dt;
	}
	FVector Eye, Fwd, Right, Up;
	if (!View(Eye, Fwd, Right, Up)) { return true; }
	TArray<FSprite> S, Sh;
	S.Reserve(Puffs.Num());
	const FVector Sun = SunTravel();
	const float ShadowK = T.F(TEXT("steam.shadow"), 0.4f);
	const bool bClear = Clear > 0.0f && Bodies && Bodies->Num() >= 2;
	for (const FPuff& F : Puffs)
	{
		const float t = F.Age / F.Life;
		const float R = F.Size * (0.5f + F.Grow * FMath::Sqrt(t));
		const bool bOld = F.Kind == 0 && !bBeats;
		// the new kinds show at once at their mouth (a beat leaving the chimney), the old ones fade in
		float A = (bOld ? Alpha : F.AlphaK) * Smooth(0.0f, bOld ? 0.05f : 0.012f, t) * FMath::Pow(1.0f - t, bOld ? 1.5f : F.FadePow);
		// hero-3: steam between the eye and a vehicle thins out over it, so the train stays in view at every camera
		// turn and wind; the cocks' low steam beside the wheels stays as it is
		// (a beat thins once it has grown past the chimney's own size; the narrow column only a little; the valve and cocks not)
		const float ClearK = bClear && !bOld ? (F.Kind == 0 ? Smooth(ClearFrom, ClearFrom * 2.8f, R) : F.Kind == 1 ? ClearColumn : 0.0f) : 0.0f;
		if (ClearK > 0.0f)
		{
			float Best = 1e9f;
			const FVector Dir = (F.P - Eye).GetSafeNormal();
			for (int32 b = 0; b + 1 < Bodies->Num(); b += 2)
			{
				const FVector& M = (*Bodies)[b];
				const FVector& H = (*Bodies)[b + 1];
				if (FMath::Abs(M.X - F.P.X) > 3000.0f || FMath::Abs(M.Y - F.P.Y) > 3000.0f) { continue; }
				// where the sight line through the puff passes the vehicle's height
				FVector Q = F.P;
				if (Dir.Z < -0.05f && F.P.Z > M.Z) { Q = F.P + Dir * ((M.Z - F.P.Z) / Dir.Z); }
				const FVector2D D(Q.X - M.X, Q.Y - M.Y), Ax(H.X, H.Y);
				const float L2 = FMath::Max(1.0f, float(Ax.SizeSquared()));
				const float u = FMath::Clamp(float(FVector2D::DotProduct(D, Ax)) / L2, -1.0f, 1.0f);
				Best = FMath::Min(Best, float((D - Ax * u).Size()));
			}
			const float Near = ClearCm + R * 0.5f;
			A *= FMath::Lerp(1.0f - Clear * ClearK * (1.0f - ClearMin), 1.0f, Smooth(Near * 0.55f, Near * 1.5f, Best));
		}
		// the sheet's puffs fill about 0.62 of their frame
		FSprite Sp{ F.P, 2.0f * R / 0.62f, F.Spin, A, F.Frame, FLinearColor(Tone, Tone, Tone) };
		S.Add(Sp);
		if (ShadowMat && ShadowK > 0.0f && Sun.Z < -0.05f && F.Kind != 2 && F.Kind != 3)
		{
			// where the sun's ray through the puff meets the ground (twice, for slopes)
			double G = GroundZ(F.P.X, F.P.Y);
			FVector Q = F.P + Sun * ((F.P.Z - G) / -Sun.Z);
			G = GroundZ(Q.X, Q.Y);
			Q = F.P + Sun * ((F.P.Z - G) / -Sun.Z);
			Sh.Add(FSprite{ FVector(Q.X, Q.Y, G + 12.0), Sp.Size * 0.95f, F.Spin, (bOld ? Alpha : F.AlphaK) * Smooth(0.0f, 0.05f, t) * FMath::Pow(1.0f - t, 1.5f) * ShadowK, F.Frame, FLinearColor::White });
		}
	}
	Build(SteamMesh, SteamMat, S, Eye, Right, Up, Round > 0.0f ? 2 : 1, [](const FVector&) { return 1.0f; }, Round);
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

double AWbLife::Ground(double X, double Y) const
{
	return Land ? Land->SurfaceLevel(X / Wb::TileUU, -Y / Wb::TileUU) * Wb::LevelUU : 0.0;
}

void AWbLife::Birds(float Dt)
{
	if (!BirdMesh || !Rig) { static bool bOnce = false; if (!bOnce) { bOnce = true; UE_LOG(LogWb, Display, TEXT("LogWb: life: no gulls (%s)"), BirdMesh ? TEXT("no camera") : TEXT("SM_life_gull missing")); } return; }
	const FWbTune& T = FWbTune::Get();
	const FWbView& V = Rig->GetView();
	const double Tiles = Rig->TilesAcross();
	const double Radius = Tiles * Wb::TileUU * 0.6;
	if (!Flock.bActive && Clock >= NextFlock && T.F(TEXT("life.birds"), 1.0f) > 0.5f && Tiles <= T.F(TEXT("life.bird_max_tiles"), 70.0f))
	{
		// in from beyond the edge of the view, across it, out at the other side: nothing appears or vanishes in sight
		FRandomStream R(int32(Clock * 1000.0) ^ 0x5eed);
		const float Ang = R.FRandRange(0.0f, 2.0f * PI);
		Flock.Dir = FVector(FMath::Cos(Ang), FMath::Sin(Ang), 0.0f);
		const FVector Side(-Flock.Dir.Y, Flock.Dir.X, 0.0f);
		const double Margin = Radius + 6000.0;
		Flock.Start = FVector(V.Focus.X, V.Focus.Y, 0.0) - Flock.Dir * Margin + Side * R.FRandRange(-0.18f, 0.18f) * Radius;
		Flock.Start.Z = FMath::Max(Ground(V.Focus.X, V.Focus.Y), Ground(Flock.Start.X, Flock.Start.Y)) + R.FRandRange(2600.0f, 4200.0f);
		Flock.Length = 2.0 * Margin;
		Flock.Speed = T.F(TEXT("life.bird_speed_cms"), 1100.0f) * R.FRandRange(0.85f, 1.15f);
		Flock.Count = R.RandRange(int32(T.F(TEXT("life.bird_min"), 5.0f)), int32(T.F(TEXT("life.bird_max"), 11.0f)));
		Flock.Seed = R.RandRange(0, 1 << 20);
		Flock.T0 = Clock;
		Flock.bActive = true;
		UE_LOG(LogWb, Display, TEXT("LogWb: life: %d gulls set off at %.0f s, %.0f m from the view's middle"), Flock.Count, Clock, Margin / 100.0);
	}
	if (!Flock.bActive) { if (BirdMesh->GetInstanceCount() > 0) { BirdMesh->ClearInstances(); } return; }
	const double Run = (Clock - Flock.T0) * Flock.Speed;
	// the view moved far away from the flock: it ends unseen, and the next one comes sooner
	const FVector Mid = Flock.Start + Flock.Dir * Run;
	const bool bGone = FVector::Dist2D(Mid, V.Focus) > (Radius + 6000.0) * 1.8;
	if (Run > Flock.Length || bGone)
	{
		UE_LOG(LogWb, Display, TEXT("LogWb: life: the gulls are gone at %.0f s (%s)"), Clock, bGone ? TEXT("the view moved away") : TEXT("across"));
		Flock.bActive = false;
		NextFlock = Clock + T.F(TEXT("life.bird_every_s"), 35.0f) * FMath::FRandRange(0.6f, 1.4f) * (bGone ? 0.3f : 1.0f);
		BirdMesh->ClearInstances();
		return;
	}
	const float Scale = T.F(TEXT("life.bird_scale"), 2.2f);
	const FVector Side(-Flock.Dir.Y, Flock.Dir.X, 0.0f);
	const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(Flock.Dir.Y, Flock.Dir.X));
	TArray<FTransform> X;
	X.Reserve(Flock.Count);
	for (int32 i = 0; i < Flock.Count; ++i)
	{
		FRandomStream R(Flock.Seed + i * 131);
		const float Along = -FMath::Abs(R.FRandRange(-1.0f, 1.0f)) * 1300.0f - i * 90.0f, Across = R.FRandRange(-900.0f, 900.0f), Up = R.FRandRange(-300.0f, 300.0f);
		const float Wob = float(Clock) * R.FRandRange(0.35f, 0.6f) + i;
		const FVector P = Flock.Start + Flock.Dir * (Run + Along + 120.0f * FMath::Sin(Wob * 0.7f)) + Side * (Across + 220.0f * FMath::Sin(Wob)) + FVector(0, 0, Up + 120.0f * FMath::Sin(Wob * 1.3f));
		X.Add(FTransform(FRotator(0.0f, Yaw + 9.0f * FMath::Cos(Wob), -14.0f * FMath::Sin(Wob)), P, FVector(Scale)));
	}
	BirdMotion.Set(BirdMesh, X);     // fix-2a: motion vectors (the gulls fly fast)
	for (int32 i = 0; i < X.Num(); ++i)
	{
		// flap a few beats, glide a little, each bird in its own rhythm
		const float Phase = float(i) * 1.7f;
		const float Glide = FMath::SmoothStep(-0.2f, 0.25f, FMath::Sin(float(Clock) * 0.55f + i * 0.9f));
		BirdMesh->SetCustomDataValue(i, 0, Phase, false);
		BirdMesh->SetCustomDataValue(i, 1, FMath::Lerp(0.12f, 1.0f, Glide), i == X.Num() - 1);
	}
}

void AWbLife::Small(float Dt)
{
	if (!SmallMat || !Rig || !SmallMesh) { return; }
	const FWbTune& T = FWbTune::Get();
	const FWbView& V = Rig->GetView();
	const float Tiles = float(Rig->TilesAcross());
	// only close to the ground, faded in (dithered) over a few tiles of zoom: nothing pops
	const float Near = T.F(TEXT("life.small"), 1.0f) * (1.0f - Smooth(T.F(TEXT("life.small_full_tiles"), 14.0f), T.F(TEXT("life.small_from_tiles"), 22.0f), Tiles));
	const double Half = Tiles * Wb::TileUU * 0.75;
	TArray<FSprite> S;
	if (Near > 0.003f)
	{
		// butterflies: in some of the 30 m cells of the map one flutters round its own spot, a metre or two up
		const double Cell = 3000.0;
		const float Chance = T.F(TEXT("life.butterflies"), 0.3f), Size = T.F(TEXT("life.butterfly_m"), 1.8f) * 100.0f;
		const int32 X0 = FMath::FloorToInt((V.Focus.X - Half) / Cell), X1 = FMath::FloorToInt((V.Focus.X + Half) / Cell);
		const int32 Y0 = FMath::FloorToInt((V.Focus.Y - Half) / Cell), Y1 = FMath::FloorToInt((V.Focus.Y + Half) / Cell);
		for (int32 Cy = Y0; Cy <= Y1; ++Cy)
		{
			for (int32 Cx = X0; Cx <= X1; ++Cx)
			{
				FRandomStream R(Cx * 73856093 ^ Cy * 19349663 ^ 0x51ed);
				if (R.FRand() > Chance) { continue; }
				const double Ph = R.FRand() * 100.0, Sp = R.FRandRange(0.25f, 0.5f), Tt = Clock * Sp + Ph;
				FVector P((Cx + 0.5) * Cell + 900.0 * FMath::Sin(Tt * 1.3) + 400.0 * FMath::Sin(Tt * 3.1), (Cy + 0.5) * Cell + 900.0 * FMath::Cos(Tt * 1.1) + 300.0 * FMath::Sin(Tt * 2.7), 0.0);
				const double G = Ground(P.X, P.Y);
				P.Z = G + 130.0 + 60.0 * FMath::Sin(Tt * 5.0);
				const double Dx = 900.0 * 1.3 * FMath::Cos(Tt * 1.3) + 400.0 * 3.1 * FMath::Cos(Tt * 3.1), Dy = -900.0 * 1.1 * FMath::Sin(Tt * 1.1) + 300.0 * 2.7 * FMath::Cos(Tt * 2.7);
				const int32 Frame = FMath::Frac(Clock * 7.0 + Ph) < 0.5 ? 2 : 3;
				S.Add(FSprite{ P, Size, float(FMath::Atan2(Dy, Dx)) + HALF_PI, Near, Frame, FLinearColor::White, (uint64(uint32(Cx)) << 32) | uint64(uint32(Cy)) });
			}
		}
	}
	// leaves carried on the gusts (the same gust as the steam's)
	const float Gust = FMath::Clamp(T.F(TEXT("wind.gust"), 0.5f), 0.0f, 1.0f) * FMath::Sin(Clock * 0.71) * FMath::Sin(Clock * 0.23 + 1.0) * 2.0f;
	if (Near > 0.003f && Gust > 0.15f)
	{
		LeafDebt += Dt * T.F(TEXT("life.leaf_rate"), 6.0f) * (Gust - 0.15f) / 0.85f;
		while (LeafDebt >= 1.0f && Leaves.Num() < 120)
		{
			LeafDebt -= 1.0f;
			FLeaf L;
			L.P = FVector(V.Focus.X + Rng.FRandRange(-0.8f, 0.8f) * Half, V.Focus.Y + Rng.FRandRange(-0.8f, 0.8f) * Half, 0.0);
			L.P.Z = Ground(L.P.X, L.P.Y) + Rng.FRandRange(300.0f, 900.0f);
			L.V = WindVelocity(1.6f) + FVector(Rng.FRandRange(-60.f, 60.f), Rng.FRandRange(-60.f, 60.f), 0.0f);
			L.Age = 0.0f; L.Life = Rng.FRandRange(5.0f, 8.0f);
			L.Spin = Rng.FRandRange(0.0f, 2.0f * PI); L.SpinRate = Rng.FRandRange(-3.0f, 3.0f);
			L.Frame = Rng.RandRange(0, 1);
			L.Id = ++LeafSerial;     // s3b-sharp
			Leaves.Add(L);
		}
	}
	const FVector Wind = WindVelocity(1.6f) * (1.0f + FMath::Max(0.0f, Gust));
	const float LeafSize = T.F(TEXT("life.leaf_m"), 0.9f) * 100.0f;
	for (int32 i = Leaves.Num() - 1; i >= 0; --i)
	{
		FLeaf& L = Leaves[i];
		L.Age += Dt;
		L.V.X += (Wind.X - L.V.X) * FMath::Min(1.0f, Dt * 1.5f);
		L.V.Y += (Wind.Y - L.V.Y) * FMath::Min(1.0f, Dt * 1.5f);
		L.V.Z = -55.0f + 45.0f * FMath::Sin(L.Age * 3.0f + L.Spin);
		L.P += L.V * Dt;
		L.Spin += L.SpinRate * Dt;
		if (L.Age >= L.Life || L.P.Z < Ground(L.P.X, L.P.Y) + 5.0) { Leaves.RemoveAtSwap(i, 1, EAllowShrinking::No); continue; }
		const float A = Near * Smooth(0.0f, 0.6f, L.Age) * (1.0f - Smooth(L.Life - 1.2f, L.Life, L.Age));
		S.Add(FSprite{ L.P, LeafSize, L.Spin, A, L.Frame, FLinearColor::White, (1ull << 63) | uint64(L.Id) });
	}
	if (FWbTune::Get().F(TEXT("fix.small_motion"), 1.0f) > 0.5f && SmallMat)
	{
		if (SmallMesh->GetNumSections() > 0) { SmallMesh->ClearAllMeshSections(); }
		PlaceSmall(S);
	}
	else
	{
		PlaceSmall(TArray<FSprite>());
		BuildFlat(SmallMesh, SmallMat, S);
	}
}

void AWbLife::PlaceSmall(const TArray<FSprite>& S)
{
	for (TPair<uint64, FSmallOne>& O : SmallOnes) { O.Value.bSeen = false; }
	for (const FSprite& Sp : S)
	{
		bool bNew = false;
		if (!SmallOnes.Contains(Sp.Key))
		{
			int32 Ix = SmallFree.Num() ? SmallFree.Pop(EAllowShrinking::No) : INDEX_NONE;
			if (Ix == INDEX_NONE) { Ix = SmallPool.Add(NewMesh(this, RootComponent)); }
			FSmallOne One; One.Ix = Ix;
			SmallOnes.Add(Sp.Key, One);
			bNew = true;
		}
		FSmallOne& O = SmallOnes[Sp.Key];
		UProceduralMeshComponent* C = SmallPool[O.Ix];
		const uint8 A = uint8(FMath::Clamp(Sp.Alpha, 0.0f, 1.0f) * 255.0f + 0.5f);
		// the quad in the component's own frame (as BuildFlat's, turned by the component's yaw); rebuilt only when its wing
		// frame, fade or size changes, so the proxy lives on and keeps the previous transform
		if (bNew || O.Frame != Sp.Frame || O.A != A || O.Size != Sp.Size)
		{
			const float H = Sp.Size * 0.5f, U0 = (Sp.Frame % 2) * 0.5f, V0 = (Sp.Frame / 2 % 2) * 0.5f;
			const TArray<FVector> Pos = { FVector(-H, -H, 0.0), FVector(H, -H, 0.0), FVector(H, H, 0.0), FVector(-H, H, 0.0) };
			const TArray<FVector> Nrm = { FVector::UpVector, FVector::UpVector, FVector::UpVector, FVector::UpVector };
			const TArray<FVector2D> Uv = { FVector2D(U0, V0), FVector2D(U0 + 0.5f, V0), FVector2D(U0 + 0.5f, V0 + 0.5f), FVector2D(U0, V0 + 0.5f) };
			const FColor Cl(255, 255, 255, A);
			const TArray<FColor> Col = { Cl, Cl, Cl, Cl };
			if (C->GetNumSections() > 0 && C->GetProcMeshSection(0) && C->GetProcMeshSection(0)->ProcVertexBuffer.Num() == 4) { C->UpdateMeshSection(0, Pos, Nrm, Uv, Col, TArray<FProcMeshTangent>()); }
			else { C->CreateMeshSection(0, Pos, TArray<int32>{ 0, 2, 1, 0, 3, 2 }, Nrm, Uv, Col, TArray<FProcMeshTangent>(), false); C->SetMaterial(0, SmallMat); }
			O.Frame = Sp.Frame; O.A = A; O.Size = Sp.Size;
		}
		C->SetWorldLocationAndRotation(Sp.P, FRotator(0.0, FMath::RadiansToDegrees(Sp.Spin), 0.0));
		// shown again after a rest: a fresh proxy, no streak from where it rested
		if (bNew) { C->SetVisibility(true); }
		O.bSeen = true;
	}
	for (auto It = SmallOnes.CreateIterator(); It; ++It)
	{
		if (It.Value().bSeen) { continue; }
		if (UProceduralMeshComponent* C = SmallPool[It.Value().Ix]) { C->SetVisibility(false); }
		SmallFree.Add(It.Value().Ix);
		It.RemoveCurrent();
	}
}

void AWbLife::Tick(float Dt)
{
	Super::Tick(Dt);
	Clock += Dt;
	if (!Rig) { for (TActorIterator<AWbCameraRig> It(GetWorld()); It; ++It) { Rig = *It; break; } }
	if (!Land) { for (TActorIterator<AWbLand> It(GetWorld()); It; ++It) { Land = *It; break; } }
	Wisps(Dt);
	Birds(Dt);
	Small(Dt);
}
