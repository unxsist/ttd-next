#include "WbSteam.h"
#include "WbProfile.h"
#include "Async/ParallelFor.h"

#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"
#include "WbCamera.h"
#include "WbSky.h"
#include "WbTune.h"

#include "wb/world.h"

namespace
{
	UProceduralMeshComponent* MakeQuads(AActor* Owner, int32 N, const TArray<FVector>& Vtx, const TArray<FVector>& Nrm, const TArray<FVector2D>& Uv0, const TArray<FVector2D>& Uv1,
		const TArray<FVector2D>& Uv2, const TArray<FVector2D>& Uv3, const TArray<FLinearColor>& Col)
	{
		UProceduralMeshComponent* C = NewObject<UProceduralMeshComponent>(Owner);
		C->SetMobility(EComponentMobility::Movable);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(false);
		C->bUseAsyncCooking = false;
		C->SetCanEverAffectNavigation(false);
		C->SetupAttachment(Owner->GetRootComponent());
		C->RegisterComponent();
		TArray<int32> Tris;
		Tris.Reserve(N * 6);
		for (int32 i = 0; i < N; ++i) { Tris.Append({ i * 4, i * 4 + 1, i * 4 + 2, i * 4, i * 4 + 2, i * 4 + 3 }); }
		C->CreateMeshSection_LinearColor(0, Vtx, Tris, Nrm, Uv0, Uv1, Uv2, Uv3, Col, TArray<FProcMeshTangent>(), false, false);
		return C;
	}
}

void FWbSteam::Init(AActor* InOwner)
{
	Owner = InOwner;
	const FWbTune& T = FWbTune::Get();
	Capacity = FMath::Clamp(FMath::RoundToInt32(T.F(TEXT("steam.max_puffs"), 5200.0f)), 64, 16000);
	const int32 N = Capacity;
	Vtx.Init(FVector::ZeroVector, N * 4);
	ShadowVtx.Init(FVector::ZeroVector, N * 4);
	Nrm.Init(FVector::UpVector, N * 4);
	Uv0.SetNum(N * 4);
	Uv1.Init(FVector2D::ZeroVector, N * 4);
	Uv2.Init(FVector2D::ZeroVector, N * 4);
	Uv3.Init(FVector2D::ZeroVector, N * 4);
	Col.Init(FLinearColor(1, 1, 1, 0), N * 4);
	for (int32 i = 0; i < N; ++i)
	{
		Uv0[i * 4 + 0] = FVector2D(0, 0);
		Uv0[i * 4 + 1] = FVector2D(1, 0);
		Uv0[i * 4 + 2] = FVector2D(1, 1);
		Uv0[i * 4 + 3] = FVector2D(0, 1);
	}
	UProceduralMeshComponent* C = MakeQuads(Owner, N, Vtx, Nrm, Uv0, Uv1, Uv2, Uv3, Col);
	Mesh = C;
	// rail (steam at speed): camera-facing quads are no geometry for ray-traced reflections, reflection captures or
	// the sky's capture to see (tune steam.rt = 1 puts them back, to compare).
	if (T.F(TEXT("steam.rt"), 0.0f) < 0.5f)
	{
		C->SetVisibleInRayTracing(false);
		C->bVisibleInReflectionCaptures = false;
		C->bVisibleInRealTimeSkyCaptures = false;
		C->bAffectDistanceFieldLighting = false;
		C->bAffectDynamicIndirectLighting = false;
		C->MarkRenderStateDirty();
	}

	// The baked puffs (Tools/Editor/look_materials.py). Without them, the first look's material.
	UMaterialInterface* Base = T.F(TEXT("steam.legacy"), 0.0f) > 0.5f ? nullptr : LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Generated/Look/M_WbLookSteam.M_WbLookSteam"));
	bLegacyMaterial = Base == nullptr;
	if (!Base) { Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Generated/Materials/Rail/M_WbSteam.M_WbSteam")); }
	if (Base)
	{
		UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(Base, Owner);
		C->SetMaterial(0, Mid);
		Material = Mid;
	}
	else
	{
		UE_LOG(LogWb, Warning, TEXT("LogWb: steam: neither M_WbLookSteam (Tools/Editor/look_materials.py) nor M_WbSteam found: no steam"));
	}
	UE_LOG(LogWb, Display, TEXT("LogWb: steam: %s, %d puffs at most"), bLegacyMaterial ? TEXT("first-look sprites (the baked puffs are not imported)") : TEXT("baked volumetric puffs"), Capacity);

	// The plume's shadow: the same puffs once more, facing the sun, drawn only into the shadow maps.
	UMaterialInterface* ShadowBase = bLegacyMaterial || T.F(TEXT("steam.shadow"), 1.0f) < 0.5f ? nullptr : LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Generated/Look/M_WbLookSteamShadow.M_WbLookSteamShadow"));
	if (ShadowBase)
	{
		UProceduralMeshComponent* S = MakeQuads(Owner, N, ShadowVtx, Nrm, Uv0, Uv1, Uv2, Uv3, Col);
		UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(ShadowBase, Owner);
		S->SetMaterial(0, Mid);
		S->SetCastShadow(true);
		S->bCastDynamicShadow = true;
		S->bCastHiddenShadow = true;
		// How the mesh is kept out of the picture while it still casts: 1 = not in the main pass,
		// 2 = hidden in game but casting as a hidden shadow caster, 0 = drawn (to see what it is).
		const int32 HideMode = FMath::RoundToInt32(T.F(TEXT("steam.shadow_mode"), 1.0f));
		if (HideMode == 1) { S->SetRenderInMainPass(false); S->SetRenderInDepthPass(false); }
		else if (HideMode == 2) { S->SetHiddenInGame(true); }
		S->bAffectDynamicIndirectLighting = false;
		S->bAffectDistanceFieldLighting = false;
		S->SetVisibleInRayTracing(false);
		S->bVisibleInReflectionCaptures = false;
		S->bVisibleInRealTimeSkyCaptures = false;
		S->MarkRenderStateDirty();
		ShadowMesh = S;
		ShadowMaterial = Mid;
	}
}

int32 FWbSteam::AddChimney(const FVector& MapPos, float Strength, uint8 Kind)
{
	// Each hearth has its own rhythm, and its smoke meets the still air at its own height (a works' far higher up).
	const float Ceiling = Kind == 1 ? RandRange(26.0f, 42.0f) : Kind == 2 ? 0.0f : RandRange(5.5f, 12.0f);
	Chimneys.Add({ MapPos, Strength, Rand() * 0.4f, NextGroup++, Ceiling, Kind });
	return Chimneys.Num() - 1;
}

void FWbSteam::Reset()
{
	Puffs.Reset();
	const TMap<uint32, FEmitter> Old = Emitters;
	Emitters.Reset();
	for (const TPair<uint32, FEmitter>& Pair : Old) { Emitters.Add(Pair.Key).Group = Pair.Value.Group; }
	WhistleTrains.Reset();
}

float FWbSteam::SizeOf(const FPuff& P)
{
	return P.Size0 + P.Grow * FMath::Sqrt(P.Age);
}

float FWbSteam::OpacityOf(const FPuff& P)
{
	const float U = P.Age / P.Life;
	// The same water in more air: a puff thins as it spreads. Steam also evaporates; smoke only thins.
	const float Thin = FMath::Pow(P.Size0 / SizeOf(P), 1.1f);
	const float Out = 1.0f - FMath::SmoothStep(FMath::Lerp(0.72f, 0.38f, FMath::Clamp(P.Evaporate, 0.0f, 1.0f)), 1.0f, U);
	return FMath::Min(1.0f, P.Dens * Thin) * FMath::Min(1.0f, P.Age / 0.06f) * Out;
}

// The air is never still: slow rolls a few metres across with quicker, smaller ones inside them.
// Each component depends only on the other two coordinates, so the field neither gathers nor
// thins the puffs: it folds the plume.
FVector FWbSteam::Gust(const FVector& P) const
{
	const float T = float(Clock);
	const float X = float(P.X), Y = float(P.Y), Z = float(P.Z);
	return FVector(
		FMath::Sin(Y * 0.47f + T * 0.61f) + 0.55f * FMath::Sin(Z * 1.21f + T * 1.27f + 1.7f) + 0.28f * FMath::Sin(Y * 2.9f - T * 2.3f + Z * 0.8f),
		FMath::Sin(Z * 0.53f + T * 0.55f + 2.1f) + 0.55f * FMath::Sin(X * 1.13f - T * 1.13f) + 0.28f * FMath::Sin(Z * 3.1f + T * 1.9f + X * 0.7f),
		0.7f * FMath::Sin(X * 0.41f - T * 0.71f + 4.2f) + 0.45f * FMath::Sin(Y * 1.33f + T * 1.19f + 0.4f) + 0.25f * FMath::Sin(X * 2.7f + T * 2.1f + Y * 0.9f));
}

void FWbSteam::Dust(const FVector& MapPos, float Strength)
{
	// Engine A: two or three puffs a little apart, thrown out low and sideways, earth-brown; they thin but do not
	// evaporate like steam, and lie under a ceiling a metre and a half up.
	const int32 N = 2 + int32(Rand() * 2.0f);
	for (int32 i = 0; i < N; ++i)
	{
		const FVector Off((Rand() - 0.5f) * 3.0f, (Rand() - 0.5f) * 3.0f, 0.15f);
		const FVector Vel((Rand() - 0.5f) * 1.8f, (Rand() - 0.5f) * 1.8f, 0.4f + Rand() * 0.5f);
		FPuff& P = Spawn(uint16(0xFFF0), MapPos + Off, Vel, 1.3f + Rand() * 0.9f, 0.8f * Strength, 1.7f * Strength, 0.5f, 0.04f, 1.6f);
		P.Tint = FLinearColor(0.60f, 0.53f, 0.43f);
		P.Evaporate = 0.0f;
		P.Ceiling = 1.5f;
	}
}

FWbSteam::FPuff& FWbSteam::Spawn(uint16 Group, const FVector& Pos, const FVector& Vel, float Life, float Size0, float Grow, float Dens, float Lift, float Drag)
{
	static FPuff Dummy;
	if (Puffs.Num() >= Capacity) { Dummy = FPuff(); return Dummy; }
	FPuff& P = Puffs.AddDefaulted_GetRef();
	P.Pos = Pos;
	P.Vel = Vel;
	P.Life = Life;
	P.Size0 = Size0;
	P.Grow = Grow;
	P.Dens = Dens;
	P.Lift = Lift;
	P.Drag = Drag;
	P.BaseZ = float(Pos.Z);
	P.Rot = Rand() * 6.2832f;
	P.Spin = RandRange(-0.45f, 0.45f);
	P.Seq = uint8(Stream.RandHelper(FMath::Max(NumSequences, 1)));
	P.Group = Group;
	P.Shadow = 1.0f;
	// rail (steam at speed): let out at a moment F through this frame, where the source was then; it lives the rest of the frame.
	const float F = Rand();
	P.Pos -= SpawnShift * (1.0f - F);
	P.BaseZ = float(P.Pos.Z);
	P.Delay = F * SpawnDt;
	return P;
}

void FWbSteam::EmitTrain(const FWbTrainState& Train, const FWbRailFrame& Loco, FEmitter& E, float Dt)
{
	const FWbRailAssetDef& Def = WbRail::Asset(Train.LocoAsset);
	if (!Def.bValid) { return; }
	if (!Def.Anchors.Contains(TEXT("smoke")))
	{
		// vehicles-engine (quality pass): a diesel's exhausts (anchors exhaust_*): a thin dark breath at idle, a grey-black
		// gout as it opens up to pull away, a faint haze at speed. Electrics have none.
		const FVector Up = Loco.Z, Fwd = -Loco.Y;
		const bool bMoving = Train.Speed > 0.03;
		const float Work = bMoving ? (wb::TrainState(Train.State) == wb::TrainState::Braking ? 0.05f : FMath::Clamp(0.15f + float(Train.Accel) / 0.25f, 0.1f, 1.0f)) : 0.08f;
		for (const TPair<FName, FVector>& A : Def.Anchors)
		{
			if (!A.Key.ToString().StartsWith(TEXT("exhaust"))) { continue; }
			E.IdleClock += Dt * FMath::Lerp(4.0f, 22.0f, Work);
			while (E.IdleClock > 1.0f)
			{
				E.IdleClock -= 1.0f;
				FPuff& P = Spawn(E.Group, Loco.Point(A.Value) + FVector(RandRange(-0.05f, 0.05f), RandRange(-0.05f, 0.05f), 0.05),
					Fwd * Train.Speed * 0.85f + Up * FMath::Lerp(1.5f, 4.5f, Work) * RandRange(0.7f, 1.3f) + FVector(RandRange(-0.3f, 0.3f), RandRange(-0.3f, 0.3f), 0),
					FMath::Lerp(2.0f, 4.5f, Work) * RandRange(0.7f, 1.3f), RandRange(0.25f, 0.4f), FMath::Lerp(0.5f, 1.0f, Work) * RandRange(0.8f, 1.2f),
					FMath::Lerp(0.10f, 0.45f, Work * Work) * RandRange(0.7f, 1.2f), 0.25f, 0.7f);
				const float V = FMath::Lerp(0.42f, 0.16f, Work) * RandRange(0.9f, 1.1f);
				P.Tint = FLinearColor(V, V * 0.98f, V * 0.96f);
				P.Evaporate = 0.0f;
				P.Turb = FMath::Lerp(0.6f, 1.3f, Work);
			}
		}
		return;
	}
	const FWbTune& T = FWbTune::Get();
	const FVector Forward = -Loco.Y, Up = Loco.Z, Left = Loco.X;
	const FVector TrainVel = Forward * Train.Speed;
	const FVector Chimney = Loco.Point(Def.Anchor(TEXT("smoke")));
	// rail (steam at speed): how far the engine came this frame (not a jump: a train placed anew, a warp)
	SpawnShift = E.bHaveLoco && FVector::DistSquared(Loco.O, E.LastLoco) < FMath::Square(60.0) ? Loco.O - E.LastLoco : FVector::ZeroVector;
	E.LastLoco = Loco.O;
	E.bHaveLoco = true;
	const bool bMoving = Train.Speed > 0.03;
	const wb::TrainState State = wb::TrainState(Train.State);
	// Coal smoke: grey-brown, a different grey every time.
	const auto Soot = [this](FPuff& P, float Dark)
	{
		const float V = FMath::Lerp(0.62f, 0.33f, Dark) * RandRange(0.88f, 1.12f);
		P.Tint = FLinearColor(V * 1.04f, V * 0.98f, V * 0.90f);
		P.Evaporate = 0.0f;
	};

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
	// columns thrown high, at speed they run together into one plume. No two beats are alike:
	// each has its own strength, its own lean and its own share of smoke.
	const double BeatLength = 2.0 * UE_DOUBLE_PI * FMath::Max(Train.DriverRadius, 0.2) / 4.0;
	const double BeatPos = Train.Rolled / BeatLength;
	if (!E.bHaveBeat) { E.LastBeat = BeatPos; E.bHaveBeat = true; }
	if (bMoving)
	{
		const double BeatPeriod = BeatLength / FMath::Max(Train.Speed, 0.05);
		if (FMath::FloorToDouble(BeatPos) > FMath::FloorToDouble(E.LastBeat))
		{
			E.BlastLeft = float(FMath::Clamp(BeatPeriod * 0.42, 0.07, 0.42)) * RandRange(0.8f, 1.2f);
			E.BlastEffort = FMath::Clamp(Effort * RandRange(0.7f, 1.25f), 0.05f, 1.2f);
			E.BlastSmoke = FMath::Clamp(T.F(TEXT("steam.smoke"), 0.30f) * (0.25f + Effort) * RandRange(0.2f, 1.8f), 0.0f, 0.8f);
			E.BlastLean = Left * RandRange(-1.0f, 1.0f) + Forward * RandRange(-0.7f, 0.7f);
		}
		// Between beats a working engine still breathes a little; a coasting one only that.
		const float Rate = E.BlastLeft > 0.0f ? FMath::Lerp(60.0f, 180.0f, FMath::Min(E.BlastEffort, 1.0f)) : FMath::Lerp(9.0f, 22.0f, Effort);
		const float Budget = FMath::Min(1.0f, T.F(TEXT("steam.puffs_per_second"), 170.0f) / FMath::Max(Rate * float(FMath::Clamp(0.42 + 0.58 * (1.0 - FMath::Min(BeatPeriod, 1.0)), 0.42, 1.0)), 1.0f));
		E.BlastClock += Dt * Rate * Budget;
		const bool bBlast = E.BlastLeft > 0.0f;
		const float Power = bBlast ? E.BlastEffort : Effort * 0.35f;
		while (E.BlastClock >= 1.0f)
		{
			E.BlastClock -= 1.0f;
			const FVector Jitter(RandRange(-0.10f, 0.10f), RandRange(-0.10f, 0.10f), RandRange(0.0f, 0.35f));
			// Thrown up hard, then stopped by the air within a few metres: the column stands over the engine and rolls back along the train.
			const float Throw = (bBlast ? FMath::Lerp(3.4f, 7.6f, Power) : FMath::Lerp(1.4f, 3.0f, Power)) * RandRange(0.6f, 1.25f);
			const FVector Vel = TrainVel * 0.9 + Up * Throw + (bBlast ? E.BlastLean * (0.35f + 0.5f * Power) : FVector::ZeroVector) + Left * RandRange(-0.6f, 0.6f) + Forward * RandRange(-0.6f, 0.6f);
			const bool bBig = Rand() < 0.22f;   // a beat is a few big rolls with small ones torn off them
			// Many large, thin puffs that overlap: the eye sees one rolling body, not the puffs.
			FPuff& P = Spawn(E.Group, Chimney + Jitter, Vel, FMath::Lerp(3.4f, 7.2f, Power) * RandRange(0.7f, 1.3f), (bBig ? 1.05f : 0.68f) * RandRange(0.75f, 1.3f),
				FMath::Lerp(1.25f, 2.3f, Power) * (bBig ? 1.25f : 1.0f) * RandRange(0.7f, 1.35f), (bBlast ? FMath::Lerp(0.5f, 0.95f, Power) : 0.34f) * RandRange(0.7f, 1.25f),
				FMath::Lerp(0.35f, 0.8f, Power) * RandRange(0.7f, 1.3f), FMath::Lerp(1.3f, 2.0f, Power) * RandRange(0.85f, 1.2f));
			P.Turb = FMath::Lerp(0.7f, 1.7f, Power);
			if (bBlast && Rand() < E.BlastSmoke) { Soot(P, RandRange(0.2f, 1.0f) * FMath::Min(Power + 0.2f, 1.0f)); P.Life *= 1.5f; P.Dens *= 0.8f; }
			else { const float V = RandRange(0.93f, 1.0f); P.Tint = FLinearColor(V, V, V); }
		}
		E.BlastLeft = FMath::Max(0.0f, E.BlastLeft - Dt);
	}
	else
	{
		// Standing: the fire's own thin smoke lazing out of the chimney with a breath of the blower's steam in it,
		// and the safety valve feathering.
		E.IdleClock += Dt;
		while (E.IdleClock > 0.13f)
		{
			E.IdleClock -= 0.13f;
			FPuff& P = Spawn(E.Group, Chimney + FVector(RandRange(-0.07f, 0.07f), RandRange(-0.07f, 0.07f), 0.05), Up * RandRange(0.8f, 1.5f) + FVector(RandRange(-0.2f, 0.2f), RandRange(-0.2f, 0.2f), 0),
				RandRange(4.5f, 7.5f), RandRange(0.4f, 0.6f), RandRange(0.7f, 1.1f), RandRange(0.3f, 0.5f), 0.32f, 0.55f);
			P.Turb = 0.6f;
			if (Rand() < 0.7f) { Soot(P, RandRange(0.0f, 0.75f)); } else { P.Tint = FLinearColor(0.95f, 0.95f, 0.95f); }
		}
		if (Def.Anchors.Contains(TEXT("safety_valve")))
		{
			E.ValveClock += Dt;
			while (E.ValveClock > 0.022f)
			{
				E.ValveClock -= 0.022f;
				FPuff& P = Spawn(E.Group + 1, Loco.Point(Def.Anchor(TEXT("safety_valve"))) + Up * RandRange(0.0f, 0.12f), Up * RandRange(1.6f, 3.0f) + FVector(RandRange(-0.3f, 0.3f), RandRange(-0.3f, 0.3f), 0),
					RandRange(0.8f, 1.6f), 0.16f, RandRange(0.55f, 0.9f), RandRange(0.35f, 0.6f), 0.25f, 1.9f);
				P.Turb = 1.2f;
				P.Evaporate = 1.0f;
			}
		}
	}
	E.LastBeat = BeatPos;

	// The glands never quite seal: a wisp at each cylinder, standing or running.
	if (Train.Speed < 9.0)
	{
		E.GlandClock += Dt;
		while (E.GlandClock > 0.07f)
		{
			E.GlandClock -= 0.07f;
			const TCHAR* Anchor = Rand() < 0.5f ? TEXT("steam_left") : TEXT("steam_right");
			if (!Def.Anchors.Contains(Anchor)) { continue; }
			const FVector A = Def.Anchor(Anchor);
			const FVector Out = Left * (A.X >= 0.0 ? 1.0 : -1.0);
			FPuff& P = Spawn(E.Group + 1, Loco.Point(A) + Out * 0.1 + Up * 0.25, TrainVel * 0.6 + Out * RandRange(0.1f, 0.5f) + Up * RandRange(0.2f, 0.7f), RandRange(1.0f, 1.9f), 0.14f, RandRange(0.35f, 0.6f), RandRange(0.25f, 0.45f), 0.3f, 1.5f);
			P.Turb = 0.8f;
		}
	}

	// Pulling away: the cylinder cocks are open for the first few turns, and steam roars out low on both
	// sides, rolls along the ballast and climbs round the wheels.
	const double DrainTurns = T.F(TEXT("steam.drain_turns"), 2.5f);
	if (bMoving && !E.bWasMoving) { E.DrainUntilRolled = Train.Rolled + DrainTurns * 2.0 * UE_DOUBLE_PI * Train.DriverRadius; }
	E.bWasMoving = bMoving;
	if (bMoving && Train.Rolled < E.DrainUntilRolled && State != wb::TrainState::Braking)
	{
		const double Drive = Train.Rolled / FMath::Max(Train.DriverRadius, 0.2);
		const float Remaining = float((E.DrainUntilRolled - Train.Rolled) / (DrainTurns * 2.0 * UE_DOUBLE_PI * Train.DriverRadius));
		E.DrainClock += Dt * T.F(TEXT("steam.drain_rate"), 70.0f) * FMath::Clamp(Remaining * 2.0f, 0.12f, 1.0f);
		while (E.DrainClock > 1.0f)
		{
			E.DrainClock -= 1.0f;
			const bool bLeftSide = Rand() < 0.5f;
			const TCHAR* Anchor = bLeftSide ? TEXT("steam_left") : TEXT("steam_right");
			if (!Def.Anchors.Contains(Anchor)) { continue; }
			// Each side blows on its own piston's stroke: the two are a quarter turn apart.
			const float Stroke = FMath::Max(0.0f, float(FMath::Sin(Drive * 2.0 + (bLeftSide ? 0.0 : UE_DOUBLE_PI * 0.5))));
			if (Rand() > 0.3f + 0.7f * Stroke) { continue; }
			const FVector A = Def.Anchor(Anchor);
			const FVector Out = Left * (A.X >= 0.0 ? 1.0 : -1.0);
			// The cocks point forward and down: the jets hug the ballast ahead of the cylinders, then the cloud lifts.
			const FVector Vel = TrainVel * 0.4 + Out * RandRange(1.4f, 3.4f) + Forward * RandRange(2.2f, 5.0f) + Up * RandRange(-0.6f, 0.2f);
			FPuff& P = Spawn(E.Group + 1, Loco.Point(A) + Out * 0.12, Vel, RandRange(1.9f, 3.8f), RandRange(0.3f, 0.5f), RandRange(1.1f, 2.1f), RandRange(0.7f, 1.2f), RandRange(0.15f, 0.4f), RandRange(2.0f, 2.8f));
			P.Turb = 1.5f;
		}
	}

	// The whistle.
	if (float* Left_ = WhistleTrains.Find(Train.Id))
	{
		if (Def.Anchors.Contains(TEXT("whistle")))
		{
			const int32 Count = FMath::Max(1, FMath::RoundToInt32(Dt * 60.0f));
			for (int32 k = 0; k < Count; ++k)
			{
				FPuff& P = Spawn(E.Group + 1, Loco.Point(Def.Anchor(TEXT("whistle"))), TrainVel + Up * RandRange(4.5f, 7.5f) + FVector(RandRange(-0.6f, 0.6f), RandRange(-0.6f, 0.6f), 0),
					RandRange(0.7f, 1.2f), 0.14f, RandRange(0.6f, 0.95f), RandRange(0.5f, 0.8f), 0.4f, 1.8f);
				P.Turb = 1.3f;
			}
		}
		*Left_ -= Dt;
		if (*Left_ <= 0.0f) { WhistleTrains.Remove(Train.Id); }
	}
}

void FWbSteam::Update(const FWbTrainRender& TrainRender, double DeltaSeconds, const FVector& CameraUE, const FVector& CameraRightUE, const FVector& CameraUpUE, const FVector& SunDirUE, float SunLux, bool bBuildMesh)
{
	UProceduralMeshComponent* C = Mesh.Get();
	if (!C) { return; }
	const double T0 = FPlatformTime::Seconds();
	const FWbTune& T = FWbTune::Get();
	if (UMaterialInstanceDynamic* Mid = Material.Get(); Mid && bBuildMesh)
	{
		if (bLegacyMaterial)
		{
			Mid->SetScalarParameterValue(TEXT("Transmission"), T.F(TEXT("steam.transmission"), 0.05f) * SunLux);
		}
		else
		{
			Mid->SetScalarParameterValue(TEXT("Direct"), T.F(TEXT("steam.direct"), 1.0f));
			Mid->SetScalarParameterValue(TEXT("Ambient"), T.F(TEXT("steam.ambient"), 1.0f));
			Mid->SetScalarParameterValue(TEXT("Through"), T.F(TEXT("steam.through"), 1.0f));
			Mid->SetScalarParameterValue(TEXT("SoftDistance"), T.F(TEXT("steam.soft_cm"), 45.0f));
			Mid->SetScalarParameterValue(TEXT("OpacityGain"), T.F(TEXT("steam.opacity"), 1.0f));
			Mid->SetScalarParameterValue(TEXT("ShadeFloor"), T.F(TEXT("steam.shade_floor"), 0.12f));
			Mid->SetScalarParameterValue(TEXT("Feather"), T.F(TEXT("steam.feather"), 1.7f));
			if (const AWbSky* Sky = AWbSky::Get(Owner))
			{
				// The sky's light on the plume: the blue that fills its shaded side. (The sun's own light the material takes from the atmosphere.)
				const FWbSeasonState& St = Sky->GetState();
				const FLinearColor Blue = T.C(TEXT("steam.sky"), FLinearColor(0.42f, 0.55f, 0.80f));
				Mid->SetVectorParameterValue(TEXT("Sky"), Blue * St.SkyTint * (St.SkyIntensity * St.SunLux * T.F(TEXT("steam.sky_lum"), 0.05f)));
				Mid->SetVectorParameterValue(TEXT("SunE"), St.SunColor * (St.SunLux * 0.75f));
			}
		}
	}
	if (UMaterialInstanceDynamic* Mid = ShadowMaterial.Get(); Mid && bBuildMesh)
	{
		Mid->SetScalarParameterValue(TEXT("ShadowDensity"), T.F(TEXT("steam.shadow_density"), 1.0f));
	}
	// rail (steam at speed): the whole frame of game time (at nine times the speed a frame is a sixth of a second),
	// moved in steps of a tenth of a second at most; only a long stall is cut short.
	const float Dt = float(FMath::Clamp(DeltaSeconds, 0.0, 0.6));
	SpawnDt = Dt;
	Clock += Dt;
	Wind = FVector(T.F(TEXT("steam.wind.x"), 1.0f), T.F(TEXT("steam.wind.y"), 0.45f), 0.0);
	const float Turbulence = T.F(TEXT("steam.turbulence"), 0.55f);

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
			if (Train.bInShed) { continue; }   // rail (depot doors): an engine inside its shed lets nothing out through the roof
			FEmitter& E = Emitters.FindOrAdd(Train.Id);
			if (E.Group == 0) { E.Group = NextGroup; NextGroup += 2; }
			EmitTrain(Train, Bodies[Train.FirstVehicle], E, Dt);
		}
		SpawnShift = FVector::ZeroVector;   // rail (steam at speed): what stands still
		// House smoke: it climbs slowly, meets the still evening air a few metres over the roof, and lies there in a drifting layer.
		const float ChimneyGap = T.F(TEXT("steam.chimney_gap"), 0.5f);
		// big maps and memory: only chimneys within reach of the camera smoke (farther than this their smoke is a few pixels).
		// On a big map the rest filled the pool of puffs (steam.max_puffs), and the engine and the chimneys in view went short.
		const double ChimneyFar = FMath::Max(double(T.F(TEXT("steam.chimney_far_m"), 2500.0f)), 1.5 * FMath::Abs(CameraMap.Z));
		const double ChimneyFarSq = ChimneyFar * ChimneyFar;
		// perf (night 5): and only chimneys in front of the camera (within steam.chimney_view_deg, 50, of where it looks; the
		// screen is about 18 degrees either side), or close by. On the 2000 map the chimneys all round the camera kept the
		// pool full (5,200 puffs): 2.3 ms a frame to move them and 1.2 ms to build their quads, most of them behind the camera.
		const FVector FwdUE = FVector::CrossProduct(CameraRightUE, CameraUpUE).GetSafeNormal();
		const FVector FwdMap = (Wb::ToMap(CameraUE + FwdUE * 100.0) - Wb::ToMap(CameraUE)).GetSafeNormal();
		const double ViewCos = FMath::Cos(FMath::DegreesToRadians(double(T.F(TEXT("steam.chimney_view_deg"), 50.0f))));
		const double NearSq = FMath::Square(double(T.F(TEXT("steam.chimney_near_m"), 250.0f)));
		const bool bView = !FwdMap.IsNearlyZero() && ViewCos > -0.99;
		for (FChimney& Ch : Chimneys)
		{
			const double DSq = FVector::DistSquared(Ch.Pos, CameraMap);
			if (DSq > ChimneyFarSq) { Ch.Clock = 0.0f; continue; }
			if (bView && DSq > NearSq && FVector::DotProduct(Ch.Pos - CameraMap, FwdMap) < ViewCos * FMath::Sqrt(DSq)) { Ch.Clock = 0.0f; continue; }
			Ch.Clock += Dt * Ch.Strength * Ch.Damp;   // modes (engine C): Damp, a failing works
			// >>> rail (industries): a works' stack and a steam vent
			if (Ch.Kind == 1)
			{
				// Coal smoke from a tall stack: thick, brown-grey, let out fast; it climbs high before it spreads and lies.
				while (Ch.Clock > ChimneyGap * 0.7f)
				{
					Ch.Clock -= ChimneyGap * 0.7f;
					FPuff& P = Spawn(Ch.Group, Ch.Pos, FVector(RandRange(-0.2f, 0.2f), RandRange(-0.2f, 0.2f), RandRange(1.8f, 2.6f)), RandRange(24.0f, 36.0f), RandRange(1.0f, 1.4f), RandRange(1.1f, 1.5f),
						RandRange(0.5f, 0.7f), 0.35f, 0.4f);
					const float V = RandRange(0.20f, 0.32f);
					P.Tint = FLinearColor(V * 1.04f, V, V * 0.93f);
					P.Evaporate = 0.0f;
					P.Turb = 0.6f;
					P.Ceiling = Ch.Ceiling * RandRange(0.85f, 1.15f);
				}
				continue;
			}
			if (Ch.Kind == 3)
			{
				// vehicles-engine (night 4): a motor's exhaust (a boat's diesel): a steady thin wisp, small faint puffs let out
				// often, the strength setting how dense, not how far apart (sparse big puffs trailed behind a boat as a row of dots).
				Ch.Clock -= Dt * Ch.Strength * Ch.Damp;   // undo the spacing by strength above: a fixed rate
				Ch.Clock += Dt * (Ch.Strength > 0.01f ? 1.0f : 0.0f);
				while (Ch.Clock > 0.07f)
				{
					Ch.Clock -= 0.07f;
					FPuff& P = Spawn(Ch.Group, Ch.Pos, FVector(RandRange(-0.15f, 0.15f), RandRange(-0.15f, 0.15f), RandRange(0.8f, 1.4f)), RandRange(2.5f, 4.0f), RandRange(0.18f, 0.28f), RandRange(0.45f, 0.7f),
						FMath::Clamp(0.06f + 0.22f * Ch.Strength * Ch.Damp, 0.0f, 0.4f) * RandRange(0.7f, 1.2f), 0.25f, 0.6f);
					const float V = RandRange(0.36f, 0.48f);
					P.Tint = FLinearColor(V * 0.96f, V * 0.99f, V * 1.06f);   // diesel: a blue-grey breath
					P.Evaporate = 0.0f;
					P.Turb = 0.9f;
				}
				continue;
			}
			if (Ch.Kind == 2)
			{
				// Steam: white, quick, and gone into the air within a few seconds.
				while (Ch.Clock > ChimneyGap * 0.5f)
				{
					Ch.Clock -= ChimneyGap * 0.5f;
					FPuff& P = Spawn(Ch.Group, Ch.Pos, FVector(RandRange(-0.25f, 0.25f), RandRange(-0.25f, 0.25f), RandRange(2.2f, 3.2f)), RandRange(5.0f, 9.0f), RandRange(0.8f, 1.1f), RandRange(1.3f, 1.7f),
						RandRange(0.65f, 0.85f), 0.6f, 0.5f);
					const float V = RandRange(0.93f, 1.0f);
					P.Tint = FLinearColor(V, V, V * 1.01f);
					P.Evaporate = 1.0f;
					P.Turb = 0.8f;
				}
				continue;
			}
			// <<< rail
			while (Ch.Clock > ChimneyGap)
			{
				Ch.Clock -= ChimneyGap;
				FPuff& P = Spawn(Ch.Group, Ch.Pos, FVector(RandRange(-0.12f, 0.12f), RandRange(-0.12f, 0.12f), RandRange(0.7f, 1.2f)), RandRange(13.0f, 21.0f), RandRange(0.36f, 0.5f), RandRange(0.55f, 0.85f),
					RandRange(0.32f, 0.5f), 0.3f, 0.45f);
				const float V = RandRange(0.40f, 0.62f);
				P.Tint = FLinearColor(V * 0.97f, V * 0.99f, V * 1.05f);   // wood and coal smoke from a house fire is blue-grey
				P.Evaporate = 0.0f;
				P.Turb = 0.35f;
				P.Ceiling = Ch.Ceiling * RandRange(0.85f, 1.15f);
			}
		}
	}

	// ---- Move.
	TRACE_CPUPROFILER_EVENT_SCOPE(Wb_SteamMove);
	const double MoveT0 = FPlatformTime::Seconds();
	for (int32 i = Puffs.Num() - 1; i >= 0; --i)
	{
		FPuff& P = Puffs[i];
		// rail (steam at speed): a puff let out during this frame lives only the rest of it; a long frame is taken in steps.
		const float Live = FMath::Max(Dt - P.Delay, 0.0f);
		P.Delay = 0.0f;
		const int32 Steps = FMath::Max(1, FMath::CeilToInt32(Live / 0.1f));
		const float Sdt = Live / Steps;
		bool bGone = false;
		for (int32 Step = 0; Step < Steps && !bGone; ++Step)
		{
		P.Age += Sdt;
		if (P.Age >= P.Life) { bGone = true; break; }
		// Air drag takes the puff from the speed it left the engine with to the speed of the wind,
		// and the wind is faster higher up: a plume leans and shears.
		const float Height = float(P.Pos.Z) - P.BaseZ;
		const float Shear = 0.55f + 0.45f * FMath::Clamp((Height + 4.0f) / 14.0f, 0.0f, 1.0f);
		const float K = 1.0f - FMath::Exp(-P.Drag * Sdt);
		P.Vel.X += (Wind.X * Shear - P.Vel.X) * K;
		P.Vel.Y += (Wind.Y * Shear - P.Vel.Y) * K;
		P.Vel.Z += (0.0 - P.Vel.Z) * K * 0.9;
		float Lift = P.Lift * FMath::Exp(-P.Age * 0.45f) * 2.2f;
		if (P.Ceiling > 0.0f)
		{
			// Under the lid of still air: the rise dies away as the smoke nears it.
			const float Room = FMath::Clamp((P.Ceiling - Height) / 3.0f, 0.0f, 1.0f);
			Lift *= Room;
			P.Vel.Z *= FMath::Lerp(FMath::Exp(-Sdt * 2.5f), 1.0f, Room);
		}
		P.Vel.Z += Lift * Sdt;
		// The air tumbles a fresh puff hard and an old one gently.
		const FVector Tumble = Gust(P.Pos) * (Turbulence * P.Turb * (0.3f + 0.7f * FMath::Exp(-P.Age * 0.5f)) * (P.Ceiling > 0.0f ? FVector(1.0, 1.0, 0.25) : FVector(1.0, 1.0, 1.0)));
		P.Pos += (P.Vel + Tumble) * Sdt;
		}
		if (bGone) { Puffs.RemoveAtSwap(i, EAllowShrinking::No); }
	}

	WB_COUNT(SteamMoveMs, (FPlatformTime::Seconds() - MoveT0) * 1000.0);
	WB_COUNT(SteamPuffs, Puffs.Num());
	const double ShadowT0 = FPlatformTime::Seconds();
	// ---- Self-shadow: each puff is darkened by the puffs of its plume that stand between it and the sun.
	// A third of the puffs each frame: the result is eased in anyway.
	const FVector Sun(SunDirUE.X, -SunDirUE.Y, SunDirUE.Z);
	const float ShadowStrength = T.F(TEXT("steam.self_shadow"), 0.9f);
	TMap<uint16, TArray<int32, TInlineAllocator<64>>> Groups;
	for (int32 i = 0; i < Puffs.Num(); ++i) { Groups.FindOrAdd(Puffs[i].Group).Add(i); }
	static uint32 Phase = 0;
	++Phase;
	for (auto& Pair : Groups)
	{
		const auto& Ids = Pair.Value;
		// perf-cpu: a plume over 500 m from the camera updates a quarter of its puffs a frame (the shading is eased in, and
		// at that distance a puff is a few pixels): the chimneys of a whole town kept 5,200 puffs at 2-2.5 ms a frame.
		const bool bFar = Ids.Num() > 0 && FVector::DistSquared(WbRail::ToUE(Puffs[Ids[0]].Pos), CameraUE) > FMath::Square(50000.0);
		const uint32 Stride = bFar ? 4u : (Ids.Num() > 90 ? 3u : 1u);
		for (const int32 i : Ids)
		{
			FPuff& P = Puffs[i];
			const bool bNew = P.Age < Dt * 1.5f;
			if (!bNew && Stride > 1u && uint32(i) % Stride != Phase % Stride) { continue; }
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
			P.Shadow = bNew ? Target : FMath::Lerp(P.Shadow, Target, 1.0f - FMath::Exp(-Dt * (Stride > 1u ? 7.0f * float(Stride) : 7.0f)));
		}
	}

	WB_COUNT(SteamShadowMs, (FPlatformTime::Seconds() - ShadowT0) * 1000.0);
	if (bBuildMesh) { WB_SCOPE(SteamMesh); BuildMeshes(CameraUE, CameraRightUE, CameraUpUE, SunDirUE); }
	UpdateMs = (FPlatformTime::Seconds() - T0) * 1000.0;
}

void FWbSteam::BuildMeshes(const FVector& CameraUE, const FVector& CameraRightUE, const FVector& CameraUpUE, const FVector& SunDirUE)
{
	UProceduralMeshComponent* C = Mesh.Get();
	if (!C) { return; }
	const FWbTune& T = FWbTune::Get();
	// ---- Sort back to front and build the quads.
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
	// The shadow quads face the sun.
	const FVector SunR = FVector::CrossProduct(FVector::UpVector, SunDirUE).GetSafeNormal();
	const FVector SunU = FVector::CrossProduct(SunDirUE, SunR).GetSafeNormal();
	const bool bShadow = ShadowMesh.IsValid();
	const float NearFade = T.F(TEXT("steam.near_fade_cm"), 120.0f);
	// perf-cpu: the quads side by side (each writes only its own four corners): 5,200 puffs were 1.5 ms a frame here
	ParallelFor(Capacity, [&](int32 k)
	{
		const int32 V = k * 4;
		if (k >= N)
		{
			if (Col[V].A == 0.0f && Vtx[V] == Park) { return; }
			for (int32 c = 0; c < 4; ++c) { Vtx[V + c] = Park; ShadowVtx[V + c] = Park; Col[V + c] = FLinearColor(1, 1, 1, 0); }
			return;
		}
		const FPuff& P = Puffs[Order[k]];
		const float Half = SizeOf(P) * 50.0f;   // metres to centimetres, half size
		const float Angle = P.Rot + P.Spin * P.Age;
		const float Sn = FMath::Sin(Angle), Cs = FMath::Cos(Angle);
		const FVector R = CameraRightUE * Cs + CameraUpUE * Sn;
		const FVector U = CameraUpUE * Cs - CameraRightUE * Sn;
		// No two puffs the same shape: each is stretched a little its own way, and half are mirrored.
		const float StretchX = 1.0f + 0.28f * FMath::Sin(P.Rot * 7.3f), StretchY = 1.0f / StretchX;
		const bool bMirror = (int32(P.Rot * 1000.0f) & 1) != 0;
		const FVector Centre = PosUE[Order[k]];
		const FVector ToCam = (CameraUE - Centre).GetSafeNormal();
		// A puff the lens is about to pass through fades out instead of filling the frame.
		const float Near = FMath::Clamp((FMath::Sqrt(Depth[Order[k]]) - Half * 0.6f) / FMath::Max(NearFade, 1.0f), 0.0f, 1.0f);
		const float Opacity = OpacityOf(P) * Near;
		FLinearColor Colour;
		if (bLegacyMaterial)
		{
			Colour = P.Tint * FLinearColor(FMath::Lerp(Shade.R, 1.0f, P.Shadow), FMath::Lerp(Shade.G, 1.0f, P.Shadow), FMath::Lerp(Shade.B, 1.0f, P.Shadow));
		}
		else { Colour = P.Tint; }
		Colour.A = Opacity;
		// Where the sun stands as this quad sees it: right, up, toward the lens. The material mixes the six bakes by it.
		const FVector2D LightXY(FVector::DotProduct(SunDirUE, R) * (bMirror ? -1.0 : 1.0), FVector::DotProduct(SunDirUE, U));
		const FVector2D LightZShadow(FVector::DotProduct(SunDirUE, ToCam), P.Shadow);
		const FVector2D SeqAge(bLegacyMaterial ? float(P.Seq & 3) : float(P.Seq), P.Age / P.Life);
		const FVector SR = SunR * Cs + SunU * Sn, SU = SunU * Cs - SunR * Sn;
		static const float Sx[4] = { -1, 1, 1, -1 }, Sy[4] = { 1, 1, -1, -1 };
		for (int32 c = 0; c < 4; ++c)
		{
			const FVector Corner = R * (Sx[c] * StretchX) + U * (Sy[c] * StretchY);
			Vtx[V + c] = Centre + Corner * Half;
			Uv0[V + c] = FVector2D((Sx[c] > 0.0f) != bMirror ? 1.0 : 0.0, Sy[c] > 0.0f ? 0.0 : 1.0);
			// (first-look material only) the quad is shaded as a ball: the normal leans outward toward its rim.
			Nrm[V + c] = (Corner * 0.62 + ToCam * 0.72).GetSafeNormal();
			Col[V + c] = Colour;
			Uv1[V + c] = SeqAge;
			Uv2[V + c] = LightXY;
			Uv3[V + c] = LightZShadow;
			if (bShadow) { ShadowVtx[V + c] = Centre + (SR * Sx[c] + SU * Sy[c]) * Half; }
		}
	});
	C->UpdateMeshSection_LinearColor(0, Vtx, Nrm, Uv0, Uv1, Uv2, Uv3, Col, TArray<FProcMeshTangent>(), false);
	if (UProceduralMeshComponent* S = ShadowMesh.Get())
	{
		S->UpdateMeshSection_LinearColor(0, ShadowVtx, Nrm, Uv0, Uv1, Uv2, Uv3, Col, TArray<FProcMeshTangent>(), false);
	}
}
