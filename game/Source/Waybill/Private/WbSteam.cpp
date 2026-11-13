#include "WbSteam.h"

#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"
#include "WbCamera.h"
#include "WbTune.h"

#include "wb/world.h"

void FWbSteam::Init(AActor* InOwner)
{
	Owner = InOwner;
	Capacity = FMath::Clamp(FMath::RoundToInt32(FWbTune::Get().F(TEXT("steam.max_puffs"), 2600.0f)), 64, 16000);
	UProceduralMeshComponent* C = NewObject<UProceduralMeshComponent>(Owner);
	C->SetMobility(EComponentMobility::Movable);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetCastShadow(false);
	C->bUseAsyncCooking = false;
	C->SetCanEverAffectNavigation(false);
	C->SetupAttachment(Owner->GetRootComponent());
	C->RegisterComponent();
	Mesh = C;

	const int32 N = Capacity;
	Vtx.Init(FVector::ZeroVector, N * 4);
	Nrm.Init(FVector::UpVector, N * 4);
	Uv0.SetNum(N * 4);
	Uv1.Init(FVector2D::ZeroVector, N * 4);
	Col.Init(FLinearColor(1, 1, 1, 0), N * 4);
	TArray<int32> Tris;
	Tris.Reserve(N * 6);
	for (int32 i = 0; i < N; ++i)
	{
		Uv0[i * 4 + 0] = FVector2D(0, 0);
		Uv0[i * 4 + 1] = FVector2D(1, 0);
		Uv0[i * 4 + 2] = FVector2D(1, 1);
		Uv0[i * 4 + 3] = FVector2D(0, 1);
		Tris.Append({ i * 4, i * 4 + 1, i * 4 + 2, i * 4, i * 4 + 2, i * 4 + 3 });
	}
	C->CreateMeshSection_LinearColor(0, Vtx, Tris, Nrm, Uv0, Uv1, TArray<FVector2D>(), TArray<FVector2D>(), Col, TArray<FProcMeshTangent>(), false, false);
	if (UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Generated/Materials/Rail/M_WbSteam.M_WbSteam")))
	{
		UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(Base, Owner);
		C->SetMaterial(0, Mid);
		Material = Mid;
	}
	else
	{
		UE_LOG(LogWb, Warning, TEXT("LogWb: rail: M_WbSteam not found (Tools/Editor/rail_import_tmp.py builds it): no steam"));
	}
}

int32 FWbSteam::AddChimney(const FVector& MapPos, float Strength)
{
	Chimneys.Add({ MapPos, Strength, Rand() * 0.4f, NextGroup++ });
	return Chimneys.Num() - 1;
}

FWbSteam::FPuff& FWbSteam::Spawn(uint16 Group, const FVector& Pos, const FVector& Vel, float Life, float Size0, float Size1, float Alpha, float Lift, float Drag, float Grey)
{
	static FPuff Dummy;
	if (Puffs.Num() >= Capacity) { Dummy = FPuff(); return Dummy; }
	FPuff& P = Puffs.AddDefaulted_GetRef();
	P.Pos = Pos;
	P.Vel = Vel;
	P.Life = Life;
	P.Size0 = Size0;
	P.Size1 = Size1;
	P.Alpha = Alpha;
	P.Lift = Lift;
	P.Drag = Drag;
	P.Grey = Grey;
	P.Rot = Rand() * 6.2832f;
	P.Spin = RandRange(-0.35f, 0.35f);
	P.Cell = uint8(Stream.RandHelper(4));
	P.Group = Group;
	P.Shadow = 1.0f;
	return P;
}

void FWbSteam::EmitTrain(const FWbTrainState& Train, const FWbRailFrame& Loco, FEmitter& E, float Dt)
{
	const FWbRailAssetDef& Def = WbRail::Asset(Train.LocoAsset);
	if (!Def.bValid || !Def.Anchors.Contains(TEXT("smoke"))) { return; }
	const FWbTune& T = FWbTune::Get();
	const FVector Forward = -Loco.Y, Up = Loco.Z, Left = Loco.X;
	const FVector TrainVel = Forward * Train.Speed;
	const FVector Chimney = Loco.Point(Def.Anchor(TEXT("smoke")));
	const bool bMoving = Train.Speed > 0.03;
	const wb::TrainState State = wb::TrainState(Train.State);

	// How hard the engine is working: 1 pulling away, about 0.3 holding speed, nearly nothing when braking.
	float Effort = 0.0f;
	if (bMoving)
	{
		if (State == wb::TrainState::Braking) { Effort = 0.1f; }
		else { Effort = FMath::Clamp(0.32f + float(Train.Accel) / 0.3f * 0.68f, 0.3f, 1.0f); }
		E.StartGlow = FMath::Max(E.StartGlow, Effort);
	}
	E.StartGlow = FMath::Lerp(E.StartGlow, Effort, 1.0f - FMath::Exp(-Dt * 1.5f));
	Effort = FMath::Max(Effort, E.StartGlow * 0.9f) * T.F(TEXT("steam.effort"), 1.0f);

	// The exhaust beats: four to a turn of the driving wheels, so they are locked to the rods.
	// Each beat is a blast that lasts a part of the beat: at a walking pace they are separate
	// columns thrown high, at speed they run together into one plume.
	const double BeatLength = 2.0 * UE_DOUBLE_PI * FMath::Max(Train.DriverRadius, 0.2) / 4.0;
	const double BeatPos = Train.Rolled / BeatLength;
	if (!E.bHaveBeat) { E.LastBeat = BeatPos; E.bHaveBeat = true; }
	if (bMoving)
	{
		const double BeatPeriod = BeatLength / FMath::Max(Train.Speed, 0.05);
		if (FMath::FloorToDouble(BeatPos) > FMath::FloorToDouble(E.LastBeat))
		{
			E.BlastLeft = float(FMath::Clamp(BeatPeriod * 0.42, 0.07, 0.42));
			E.BlastEffort = Effort;
		}
		// Between beats a working engine still breathes a little; a coasting one only that.
		const float Rate = E.BlastLeft > 0.0f ? FMath::Lerp(34.0f, 105.0f, E.BlastEffort) : FMath::Lerp(5.0f, 11.0f, Effort);
		const float Budget = FMath::Min(1.0f, T.F(TEXT("steam.puffs_per_second"), 80.0f) / FMath::Max(Rate * float(FMath::Clamp(0.42 + 0.58 * (1.0 - FMath::Min(BeatPeriod, 1.0)), 0.42, 1.0)), 1.0f));
		E.BlastClock += Dt * Rate * Budget;
		const bool bBlast = E.BlastLeft > 0.0f;
		const float Power = bBlast ? E.BlastEffort : Effort * 0.35f;
		while (E.BlastClock >= 1.0f)
		{
			E.BlastClock -= 1.0f;
			const FVector Jitter(RandRange(-0.09f, 0.09f), RandRange(-0.09f, 0.09f), RandRange(0.0f, 0.3f));
			// Thrown up hard, then stopped by the air within a few metres: the column stands over the engine and rolls back along the train.
			const float Throw = (bBlast ? FMath::Lerp(4.5f, 9.0f, Power) : FMath::Lerp(1.6f, 3.2f, Power)) * RandRange(0.8f, 1.15f);
			const FVector Vel = TrainVel * 0.9 + Up * Throw + Left * RandRange(-0.5f, 0.5f) + Forward * RandRange(-0.5f, 0.5f);
			// A hard-working engine throws some smoke with its steam: a part of the puffs is light grey, which is also what lets the plume read against a bright sky.
			const float Soot = bBlast ? RandRange(0.0f, 1.0f) * Power : 0.0f;
			Spawn(E.Group, Chimney + Jitter, Vel, FMath::Lerp(2.6f, 5.6f, Power) * RandRange(0.85f, 1.2f), RandRange(0.38f, 0.55f),
				FMath::Lerp(1.9f, 4.2f, Power) * RandRange(0.8f, 1.25f), bBlast ? FMath::Lerp(0.55f, 0.95f, Power) : 0.32f, FMath::Lerp(0.3f, 0.7f, Power), FMath::Lerp(1.4f, 2.1f, Power), FMath::Lerp(1.0f, 0.68f, Soot));
		}
		E.BlastLeft = FMath::Max(0.0f, E.BlastLeft - Dt);
	}
	else
	{
		// Standing: a lazy wisp from the chimney, and the safety valve feathering.
		E.IdleClock += Dt;
		while (E.IdleClock > 0.2f)
		{
			E.IdleClock -= 0.2f;
			Spawn(E.Group, Chimney + FVector(RandRange(-0.06f, 0.06f), RandRange(-0.06f, 0.06f), 0.05), Up * RandRange(0.7f, 1.2f) + FVector(RandRange(-0.15f, 0.15f), RandRange(-0.15f, 0.15f), 0),
				RandRange(3.0f, 4.2f), 0.32f, RandRange(1.3f, 1.9f), 0.26f, 0.3f, 0.6f, 0.92f);
		}
		if (Def.Anchors.Contains(TEXT("safety_valve")))
		{
			E.ValveClock += Dt;
			while (E.ValveClock > 0.09f)
			{
				E.ValveClock -= 0.09f;
				Spawn(E.Group + 1, Loco.Point(Def.Anchor(TEXT("safety_valve"))), Up * RandRange(2.0f, 3.0f) + FVector(RandRange(-0.3f, 0.3f), RandRange(-0.3f, 0.3f), 0),
					RandRange(0.9f, 1.4f), 0.1f, RandRange(0.5f, 0.85f), 0.3f, 0.2f, 1.6f, 1.0f);
			}
		}
	}
	E.LastBeat = BeatPos;

	// Pulling away: the cylinder cocks are open for the first few turns, and steam rolls out low on both sides.
	const double DrainTurns = T.F(TEXT("steam.drain_turns"), 2.5f);
	if (bMoving && !E.bWasMoving) { E.DrainUntilRolled = Train.Rolled + DrainTurns * 2.0 * UE_DOUBLE_PI * Train.DriverRadius; }
	E.bWasMoving = bMoving;
	if (bMoving && Train.Rolled < E.DrainUntilRolled && State != wb::TrainState::Braking)
	{
		const double Drive = Train.Rolled / FMath::Max(Train.DriverRadius, 0.2);
		const float Remaining = float((E.DrainUntilRolled - Train.Rolled) / (DrainTurns * 2.0 * UE_DOUBLE_PI * Train.DriverRadius));
		E.DrainClock += Dt * T.F(TEXT("steam.drain_rate"), 26.0f) * FMath::Clamp(Remaining * 2.0f, 0.1f, 1.0f);
		while (E.DrainClock > 1.0f)
		{
			E.DrainClock -= 1.0f;
			const bool bLeftSide = Rand() < 0.5f;
			const TCHAR* Anchor = bLeftSide ? TEXT("steam_left") : TEXT("steam_right");
			if (!Def.Anchors.Contains(Anchor)) { continue; }
			// Each side blows on its own piston's stroke: the two are a quarter turn apart.
			const float Stroke = FMath::Max(0.0f, float(FMath::Sin(Drive * 2.0 + (bLeftSide ? 0.0 : UE_DOUBLE_PI * 0.5))));
			if (Rand() > 0.25f + 0.75f * Stroke) { continue; }
			const FVector A = Def.Anchor(Anchor);
			const FVector Out = Left * (A.X >= 0.0 ? 1.0 : -1.0);
			// The cocks point forward and down: the jets hug the ballast ahead of the cylinders and thin out fast.
			const FVector Vel = TrainVel * 0.4 + Out * RandRange(1.2f, 2.6f) + Forward * RandRange(2.0f, 4.2f) + Up * RandRange(-0.5f, 0.15f);
			FPuff& P = Spawn(E.Group + 1, Loco.Point(A) + Out * 0.12, Vel, RandRange(1.1f, 2.0f), 0.16f, RandRange(1.0f, 1.9f), 0.5f, 0.12f, 2.6f, 1.0f);
			P.Lift = 0.1f;
		}
	}

	// The whistle.
	if (float* Left_ = WhistleTrains.Find(Train.Id))
	{
		if (Def.Anchors.Contains(TEXT("whistle")))
		{
			const int32 Count = FMath::Max(1, FMath::RoundToInt32(Dt * 55.0f));
			for (int32 k = 0; k < Count; ++k)
			{
				Spawn(E.Group + 1, Loco.Point(Def.Anchor(TEXT("whistle"))), TrainVel + Up * RandRange(4.5f, 7.0f) + FVector(RandRange(-0.5f, 0.5f), RandRange(-0.5f, 0.5f), 0),
					RandRange(0.7f, 1.1f), 0.08f, RandRange(0.6f, 1.0f), 0.62f, 0.4f, 1.8f, 1.0f);
			}
		}
		*Left_ -= Dt;
		if (*Left_ <= 0.0f) { WhistleTrains.Remove(Train.Id); }
	}
}

void FWbSteam::Update(const FWbTrainRender& TrainRender, double DeltaSeconds, const FVector& CameraUE, const FVector& CameraRightUE, const FVector& CameraUpUE, const FVector& SunDirUE, float SunLux)
{
	UProceduralMeshComponent* C = Mesh.Get();
	if (!C) { return; }
	if (UMaterialInstanceDynamic* Mid = Material.Get())
	{
		// Steam lets light through: a part of the sun's light is added whatever way a puff faces, so the
		// shaded side of a plume glows instead of going grey (or green, from the grass below).
		Mid->SetScalarParameterValue(TEXT("Transmission"), FWbTune::Get().F(TEXT("steam.transmission"), 0.05f) * SunLux);
	}
	const double T0 = FPlatformTime::Seconds();
	const FWbTune& T = FWbTune::Get();
	const float Dt = float(FMath::Clamp(DeltaSeconds, 0.0, 0.1));
	Wind = FVector(T.F(TEXT("steam.wind.x"), 1.0f), T.F(TEXT("steam.wind.y"), 0.45f), 0.0);

	// ---- Emit: the engines nearest the camera.
	const TArray<FWbTrainState>& Trains = TrainRender.GetTrains();
	const TArray<FWbRailFrame>& Bodies = TrainRender.GetBodies();
	const int32 MaxEmitters = FMath::RoundToInt32(T.F(TEXT("steam.max_trains"), 10.0f));
	TArray<TPair<double, int32>, TInlineAllocator<32>> Near;
	const FVector CameraMap = Wb::ToMap(CameraUE) - WbRail::Origin();
	for (int32 i = 0; i < Trains.Num(); ++i)
	{
		if (Trains[i].NumVehicles > 0 && Bodies.IsValidIndex(Trains[i].FirstVehicle))
		{
			const double D = FVector::DistSquared(Bodies[Trains[i].FirstVehicle].O, CameraMap);
			if (Trains.Num() <= MaxEmitters || D < FMath::Square(1500.0)) { Near.Emplace(D, i); }
		}
	}
	if (Near.Num() > MaxEmitters) { Near.Sort(); Near.SetNum(MaxEmitters); }
	if (Dt > 0.0f)
	{
		for (const TPair<double, int32>& N : Near)
		{
			const FWbTrainState& Train = Trains[N.Value];
			FEmitter& E = Emitters.FindOrAdd(Train.Id);
			if (E.Group == 0) { E.Group = NextGroup; NextGroup += 2; }
			EmitTrain(Train, Bodies[Train.FirstVehicle], E, Dt);
		}
		for (FChimney& Ch : Chimneys)
		{
			Ch.Clock += Dt * Ch.Strength;
			while (Ch.Clock > 0.3f)
			{
				Ch.Clock -= 0.3f;
				Spawn(Ch.Group, Ch.Pos, FVector(RandRange(-0.12f, 0.12f), RandRange(-0.12f, 0.12f), RandRange(0.6f, 1.0f)), RandRange(4.0f, 6.0f), 0.3f, RandRange(1.6f, 2.6f), 0.28f, 0.22f, 0.5f, 0.78f);
			}
		}
	}

	// ---- Move.
	for (int32 i = Puffs.Num() - 1; i >= 0; --i)
	{
		FPuff& P = Puffs[i];
		P.Age += Dt;
		if (P.Age >= P.Life) { Puffs.RemoveAtSwap(i, EAllowShrinking::No); continue; }
		// Air drag takes the puff from the speed it left the engine with to the speed of the wind.
		const float K = 1.0f - FMath::Exp(-P.Drag * Dt);
		P.Vel.X += (Wind.X - P.Vel.X) * K;
		P.Vel.Y += (Wind.Y - P.Vel.Y) * K;
		P.Vel.Z += (0.0 - P.Vel.Z) * K * 0.9;
		P.Vel.Z += P.Lift * FMath::Exp(-P.Age * 0.45f) * Dt * 2.2f;
		// A slow roll so the plume billows instead of sliding along a line.
		const float Ph = P.Rot * 3.1f;
		const FVector Wobble(FMath::Sin(P.Age * 1.9f + Ph), FMath::Cos(P.Age * 1.6f + Ph * 1.3f), FMath::Sin(P.Age * 1.3f + Ph * 0.7f) * 0.5f);
		P.Pos += (P.Vel + Wobble * (0.22f + 0.1f * P.Age)) * Dt;
	}

	// ---- Self-shadow: each puff is darkened by the puffs of its plume that stand between it and the sun.
	const FVector Sun(SunDirUE.X, -SunDirUE.Y, SunDirUE.Z);
	const float ShadowStrength = T.F(TEXT("steam.self_shadow"), 0.85f);
	TMap<uint16, TArray<int32, TInlineAllocator<64>>> Groups;
	for (int32 i = 0; i < Puffs.Num(); ++i) { Groups.FindOrAdd(Puffs[i].Group).Add(i); }
	const auto SizeOf = [](const FPuff& P)
	{
		const float U = P.Age / P.Life;
		return P.Size0 + (P.Size1 - P.Size0) * (1.0f - FMath::Exp(-3.2f * U)) / 0.959f;
	};
	const auto OpacityOf = [](const FPuff& P)
	{
		const float U = P.Age / P.Life;
		return P.Alpha * FMath::Min(1.0f, P.Age / 0.1f) * (1.0f - FMath::SmoothStep(0.5f, 1.0f, U));
	};
	for (auto& Pair : Groups)
	{
		const auto& Ids = Pair.Value;
		for (const int32 i : Ids)
		{
			FPuff& P = Puffs[i];
			float Sum = 0.0f;
			for (const int32 j : Ids)
			{
				if (i == j) { continue; }
				const FPuff& Q = Puffs[j];
				const FVector D = Q.Pos - P.Pos;
				const double Along = FVector::DotProduct(D, Sun);
				if (Along <= 0.02) { continue; }
				const float R = SizeOf(Q) * 0.5f;
				const double Perp2 = D.SizeSquared() - Along * Along;
				if (Perp2 > R * R * 4.0) { continue; }
				Sum += OpacityOf(Q) * float(FMath::Exp(-Perp2 / (R * R * 1.1))) * FMath::Min(1.0f, float(Along) / FMath::Max(R, 0.05f));
			}
			const float Target = FMath::Exp(-ShadowStrength * Sum);
			P.Shadow = P.Age < Dt * 1.5f ? Target : FMath::Lerp(P.Shadow, Target, 1.0f - FMath::Exp(-Dt * 7.0f));
		}
	}

	// ---- Sort back to front and build the quads.
	const FVector View = FVector::CrossProduct(CameraRightUE, CameraUpUE).GetSafeNormal();   // into the scene or out of it: only the order matters
	const int32 N = Puffs.Num();
	Order.SetNum(N);
	Depth.SetNum(N);
	TArray<FVector> PosUE;
	PosUE.SetNum(N);
	for (int32 i = 0; i < N; ++i)
	{
		Order[i] = i;
		PosUE[i] = WbRail::ToUE(Puffs[i].Pos);
		Depth[i] = float(FVector::DistSquared(PosUE[i], CameraUE));
	}
	Order.Sort([this](int32 A, int32 B) { return Depth[A] > Depth[B]; });
	const FLinearColor Shade = T.C(TEXT("steam.shade"), FLinearColor(0.40f, 0.45f, 0.58f));
	const FVector Park = N > 0 ? PosUE[Order[0]] : CameraUE;
	for (int32 k = 0; k < Capacity; ++k)
	{
		const int32 V = k * 4;
		if (k >= N)
		{
			if (Col[V].A == 0.0f && Vtx[V] == Park) { continue; }
			for (int32 c = 0; c < 4; ++c) { Vtx[V + c] = Park; Col[V + c] = FLinearColor(1, 1, 1, 0); }
			continue;
		}
		const FPuff& P = Puffs[Order[k]];
		const float Half = SizeOf(P) * 50.0f;   // metres to centimetres, half size
		const float Angle = P.Rot + P.Spin * P.Age;
		const float Sn = FMath::Sin(Angle), Cs = FMath::Cos(Angle);
		const FVector R = CameraRightUE * Cs + CameraUpUE * Sn;
		const FVector U = CameraUpUE * Cs - CameraRightUE * Sn;
		const FVector Centre = PosUE[Order[k]];
		const FVector ToCam = (CameraUE - Centre).GetSafeNormal();
		const float Light = FMath::Lerp(1.0f, P.Shadow, 1.0f);
		const FLinearColor Tint = FLinearColor(P.Grey, P.Grey, P.Grey) * FLinearColor(FMath::Lerp(Shade.R, 1.0f, Light), FMath::Lerp(Shade.G, 1.0f, Light), FMath::Lerp(Shade.B, 1.0f, Light));
		const FLinearColor Colour(Tint.R, Tint.G, Tint.B, OpacityOf(P));
		const FVector2D AgeCell(float(P.Cell), P.Age / P.Life);
		static const float Sx[4] = { -1, 1, 1, -1 }, Sy[4] = { 1, 1, -1, -1 };
		for (int32 c = 0; c < 4; ++c)
		{
			const FVector Corner = R * Sx[c] + U * Sy[c];
			Vtx[V + c] = Centre + Corner * Half;
			// The quad is shaded as a ball: the normal leans outward toward its rim.
			Nrm[V + c] = (Corner * 0.62 + ToCam * 0.72).GetSafeNormal();
			Col[V + c] = Colour;
			Uv1[V + c] = AgeCell;
		}
	}
	C->UpdateMeshSection_LinearColor(0, Vtx, Nrm, Uv0, Uv1, TArray<FVector2D>(), TArray<FVector2D>(), Col, TArray<FProcMeshTangent>(), false);
	(void)View;
	UpdateMs = (FPlatformTime::Seconds() - T0) * 1000.0;
}
