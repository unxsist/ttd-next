#include "WbLifeRender.h"
#include "WbAssets.h"
#include "WbCommon.h"
#include "WbWeather.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"

namespace
{
	float Hash01(uint32 Seed, uint32 Salt)
	{
		uint32 H = Seed * 0x9E3779B9u + Salt * 0x85EBCA6Bu + 0x165667B1u;
		H ^= H >> 15; H *= 0x2C1B3C6Du; H ^= H >> 12; H *= 0x297A2D39u; H ^= H >> 15;
		return float(H & 0xFFFFFF) / float(0x1000000);
	}

	EWbClip ClipByName(const FString& Name)
	{
		static const TCHAR* Names[int32(EWbClip::Count)] = { TEXT("idle"), TEXT("walk"), TEXT("talk"), TEXT("sit"), TEXT("wave"), TEXT("step_up"), TEXT("push"), TEXT("work"),
			TEXT("graze"), TEXT("trot"), TEXT("lie"), TEXT("swim"), TEXT("dabble"), TEXT("waddle"), TEXT("fly"), TEXT("glide"), TEXT("perch"), TEXT("run"), TEXT("drive"), TEXT("peck") };
		if (Name.StartsWith(TEXT("work_"))) { return EWbClip::Work; }
		for (int32 I = 0; I < int32(EWbClip::Count); ++I) { if (Name == Names[I]) { return EWbClip(I); } }
		return EWbClip::None;
	}
}

int32 FWbLifeKind::Resolve(EWbClip Wish) const
{
	// What stands in for a clip the artist has not made (yet): the nearest thing that will not look wrong.
	static const EWbClip Fallback[int32(EWbClip::Count)][3] =
	{
		/* Idle   */ { EWbClip::Graze, EWbClip::Swim, EWbClip::Perch },
		/* Walk   */ { EWbClip::Waddle, EWbClip::Swim, EWbClip::None },
		/* Talk   */ { EWbClip::Idle, EWbClip::None, EWbClip::None },
		/* Sit    */ { EWbClip::Idle, EWbClip::None, EWbClip::None },
		/* Wave   */ { EWbClip::Idle, EWbClip::None, EWbClip::None },
		/* StepUp */ { EWbClip::Walk, EWbClip::None, EWbClip::None },
		/* Push   */ { EWbClip::Walk, EWbClip::None, EWbClip::None },
		/* Work   */ { EWbClip::Idle, EWbClip::None, EWbClip::None },
		/* Graze  */ { EWbClip::Idle, EWbClip::None, EWbClip::None },
		/* Trot   */ { EWbClip::Walk, EWbClip::None, EWbClip::None },
		/* Lie    */ { EWbClip::Idle, EWbClip::Graze, EWbClip::None },
		/* Swim   */ { EWbClip::Walk, EWbClip::Idle, EWbClip::None },
		/* Dabble */ { EWbClip::Swim, EWbClip::Idle, EWbClip::None },
		/* Waddle */ { EWbClip::Walk, EWbClip::Swim, EWbClip::None },
		/* Fly    */ { EWbClip::Glide, EWbClip::None, EWbClip::None },
		/* Glide  */ { EWbClip::Fly, EWbClip::None, EWbClip::None },
		/* Perch  */ { EWbClip::Idle, EWbClip::Glide, EWbClip::Fly },
		/* Run    */ { EWbClip::Walk, EWbClip::None, EWbClip::None },
		/* Drive  */ { EWbClip::Sit, EWbClip::Idle, EWbClip::None },
		/* Peck   */ { EWbClip::Graze, EWbClip::Idle, EWbClip::None },
	};
	if (Wish >= EWbClip::Count) { return Clips.Num() > 0 ? 0 : -1; }
	if (ClipOf[int32(Wish)] >= 0) { return ClipOf[int32(Wish)]; }
	for (const EWbClip F : Fallback[int32(Wish)])
	{
		if (F < EWbClip::Count && ClipOf[int32(F)] >= 0) { return ClipOf[int32(F)]; }
	}
	return Clips.Num() > 0 ? 0 : -1;
}

float FWbLifeKind::NaturalSpeed(EWbClip Clip) const
{
	const int32 I = Clip < EWbClip::Count ? ClipOf[int32(Clip)] : -1;
	if (I < 0 || Clips[I].StrideM <= 0.0f) { return 0.0f; }
	return Clips[I].StrideM / Clips[I].Seconds(Fps);
}

void FWbLifeAnim::Play(int32 NewClip, double StartFrame)
{
	if (NewClip == Clip || NewClip < 0) { return; }
	if (Clip >= 0)
	{
		From = Clip;
		FromFrame = Frame;
		Blend = 0.0f;
	}
	else
	{
		From = -1;
		Blend = 1.0f;
	}
	Clip = int8(NewClip);
	if (StartFrame >= 0.0) { Frame = StartFrame; }
}

void FWbLifeAnim::Advance(double Frames, double FromFrames, double DeltaSeconds, double BlendSeconds)
{
	Frame += Frames;
	if (From >= 0)
	{
		FromFrame += FromFrames;
		Blend += float(DeltaSeconds / FMath::Max(BlendSeconds, 0.01));
		if (Blend >= 1.0f) { Blend = 1.0f; From = -1; }
	}
}

float FWbLifeRender::RowOf(const FWbLifeClip& Clip, double Frame)
{
	const double F = FMath::Max(Frame, 0.0);
	// A loop's extra row is its first frame again, so the last frame blends into the first without a seam.
	return float(Clip.Row + (Clip.bLoop ? FMath::Fmod(F, double(FMath::Max(Clip.Frames, 1))) : FMath::Min(F, double(Clip.Frames - 1))));
}

int32 FWbLifeRender::KindOf(FName Asset)
{
	if (const int32* Found = KindIndex.Find(Asset)) { return *Found; }
	FWbAssets& Assets = FWbAssets::Get();
	const FWbAssetInfo* Info = Assets.Find(Asset);
	int32 Index = -1;
	if (Info && Assets.LoadMesh(Info->Id))
	{
		FWbLifeKind K;
		K.Asset = Info->Id;
		K.BoundsM = Info->BoundsM;
		for (int8& C : K.ClipOf) { C = -1; }
		const TSharedPtr<FJsonObject>* Vat = nullptr;
		if (Info->Sidecar.IsValid() && Info->Sidecar->TryGetObjectField(TEXT("vat"), Vat))
		{
			double Fps = 30.0;
			(*Vat)->TryGetNumberField(TEXT("fps"), Fps);
			K.Fps = float(Fps);
			const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
			if ((*Vat)->TryGetArrayField(TEXT("clips"), List))
			{
				for (const TSharedPtr<FJsonValue>& V : *List)
				{
					const TSharedPtr<FJsonObject> J = V->AsObject();
					if (!J.IsValid()) { continue; }
					FWbLifeClip C;
					FString Name;
					J->TryGetStringField(TEXT("name"), Name);
					C.Name = FName(*Name);
					double Number = 0.0;
					if (J->TryGetNumberField(TEXT("row"), Number)) { C.Row = int32(Number); }
					if (J->TryGetNumberField(TEXT("frames"), Number)) { C.Frames = FMath::Max(int32(Number), 1); }
					J->TryGetBoolField(TEXT("loop"), C.bLoop);
					if (J->TryGetNumberField(TEXT("stride_m"), Number)) { C.StrideM = float(Number); }
					const EWbClip Known = ClipByName(Name);
					if (Known < EWbClip::Count && K.ClipOf[int32(Known)] < 0) { K.ClipOf[int32(Known)] = int8(K.Clips.Num()); }
					K.Clips.Add(C);
				}
			}
			K.bVat = K.Clips.Num() > 0;
		}
		K.Floats = K.bVat ? VatFloats : WbWeather::NumFloats;
		Index = Kinds.Add(MoveTemp(K));
	}
	KindIndex.Add(Asset, Index);
	return Index;
}

int32 FWbLifeRender::Add(int32 KindIndexIn, uint32 Seed, const FWbWeatherInstance* Weather)
{
	FWbLifeKind& K = Kinds[KindIndexIn];
	int32 Slot, At;
	if (K.Free.Num() > 0)
	{
		// a slot somebody gave back (Release): it is already hidden; its floats are written afresh below
		Slot = K.Free.Pop(EAllowShrinking::No);
		At = Slot * K.Floats;
		FMemory::Memzero(&K.Custom[At], sizeof(float) * K.Floats);
	}
	else
	{
		Slot = K.Count++;
		K.Transforms.Add(FTransform(FQuat::Identity, FVector(0, 0, -100000.0), FVector(1e-4)));
		At = K.Custom.AddZeroed(K.Floats);
	}
	const float Random = Hash01(Seed, 1), Shade = 0.90f + 0.20f * Hash01(Seed, 2);
	if (K.bVat)
	{
		K.Custom[At] = Random;
		K.Custom[At + 1] = Shade;
	}
	else
	{
		WbWeather::Fill(&K.Custom[At], Random, 0.93f + 0.14f * Hash01(Seed, 2), Weather ? *Weather : FWbWeatherInstance());
	}
	return Slot;
}

void FWbLifeRender::Set(int32 KindIndexIn, int32 Slot, const FTransform& Transform, const FWbLifeAnim& Anim)
{
	FWbLifeKind& K = Kinds[KindIndexIn];
	K.Transforms[Slot] = Transform;
	if (!K.bVat || Anim.Clip < 0) { return; }
	float* C = &K.Custom[Slot * K.Floats];
	const bool bBlending = Anim.From >= 0 && Anim.Blend < 1.0f;
	const float RowB = RowOf(K.Clips[Anim.Clip], Anim.Frame);
	const float RowA = bBlending ? RowOf(K.Clips[Anim.From], Anim.FromFrame) : RowB;
	// Last frame's rows, for the motion vectors of the limbs: whichever of last frame's two rows this one
	// continues. Across a loop's seam or a change of clip there is none, and the limbs get no velocity for a frame.
	const float OldA = C[2], OldB = C[4];
	const auto Before = [OldA, OldB](float Now)
	{
		if (OldA < 0.0f) { return Now; }       // it was at rest last frame
		const float Da = FMath::Abs(Now - OldA), Db = FMath::Abs(Now - OldB);
		return FMath::Min(Da, Db) < 4.0f ? (Da <= Db ? OldA : OldB) : Now;
	};
	C[3] = Before(RowA);
	C[5] = Before(RowB);
	C[2] = RowA;
	C[4] = RowB;
	const float T = bBlending ? Anim.Blend : 0.0f;
	C[6] = T * T * (3.0f - 2.0f * T);
}

void FWbLifeRender::SetFar(int32 KindIndexIn, int32 Slot, const FTransform& Transform)
{
	FWbLifeKind& K = Kinds[KindIndexIn];
	K.Transforms[Slot] = Transform;
	if (!K.bVat) { return; }
	float* C = &K.Custom[Slot * K.Floats];
	C[2] = C[3] = C[4] = C[5] = -1.0f;
	C[6] = 0.0f;
}

void FWbLifeRender::SetShadows(bool bCast)
{
	if (bCast == bShadows) { return; }
	bShadows = bCast;
	for (FWbLifeKind& K : Kinds) { if (UInstancedStaticMeshComponent* C = K.Component.Get()) { C->SetCastShadow(bCast); } }
}

void FWbLifeRender::SetTransform(int32 KindIndexIn, int32 Slot, const FTransform& Transform)
{
	Kinds[KindIndexIn].Transforms[Slot] = Transform;
}

void FWbLifeRender::Hide(int32 KindIndexIn, int32 Slot)
{
	FWbLifeKind& K = Kinds[KindIndexIn];
	K.Transforms[Slot].SetScale3D(FVector(1e-4));
}

void FWbLifeRender::Release(int32 KindIndexIn, int32 Slot)
{
	FWbLifeKind& K = Kinds[KindIndexIn];
	K.Transforms[Slot] = FTransform(FQuat::Identity, FVector(0, 0, -100000.0), FVector(1e-4));
	if (K.bVat) { float* C = &K.Custom[Slot * K.Floats]; C[2] = C[3] = C[4] = C[5] = -1.0f; C[6] = 0.0f; }
	K.Free.AddUnique(Slot);
}

void FWbLifeRender::Ensure(FWbLifeKind& K)
{
	if (K.Component.IsValid() || !Owner) { return; }
	UStaticMesh* Mesh = FWbAssets::Get().LoadMesh(K.Asset);
	if (!Mesh) { return; }
	UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(Owner);
	// Movable: the shadows of things that move are drawn into the dynamic layer of the shadow maps every
	// frame, and the cached shadows of the standing world are left alone.
	C->SetMobility(EComponentMobility::Movable);
	C->SetStaticMesh(Mesh);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetGenerateOverlapEvents(false);
	C->SetCanEverAffectNavigation(false);
	C->SetCastShadow(bShadows);
	C->bAffectDistanceFieldLighting = false;
	C->bAffectDynamicIndirectLighting = false;
	C->SetVisibleInRayTracing(false);        // the ray tracing scene would hold the rest pose
	C->SetNumCustomDataFloats(K.Floats);
	C->SetHasPerInstancePrevTransforms(true);
	C->SetupAttachment(Owner->GetRootComponent());
	C->RegisterComponent();
	K.Component = C;
	K.Built = 0;
}

void FWbLifeRender::Push(bool bCut)
{
	const double T0 = FPlatformTime::Seconds();
	Stats = FStats();
	for (FWbLifeKind& K : Kinds)
	{
		if (K.Count == 0) { continue; }
		Ensure(K);
		UInstancedStaticMeshComponent* C = K.Component.Get();
		if (!C) { continue; }
		if (K.Built < K.Count)
		{
			TArray<FTransform> New(K.Transforms.GetData() + K.Built, K.Count - K.Built);
			C->AddInstances(New, false, true, false);
			K.Built = K.Count;
			K.bFresh = true;
		}
		const bool bHavePrevious = !bCut && !K.bFresh && K.Previous.Num() == K.Transforms.Num();
		C->BatchUpdateInstancesTransforms(0, K.Transforms, bHavePrevious ? K.Previous : K.Transforms, true, false, false);
		if (bCut || K.bFresh)
		{
			// No previous pose either: the rows of last frame are this frame's.
			if (K.bVat) { for (int32 I = 0; I < K.Count; ++I) { float* F = &K.Custom[I * K.Floats]; F[3] = F[2]; F[5] = F[4]; } }
		}
		C->SetCustomData(0, K.Count - 1, K.Custom, true);
		K.Previous = K.Transforms;
		K.bFresh = false;
		++Stats.Kinds;
		Stats.Instances += K.Count;
	}
	Stats.PushMs = (FPlatformTime::Seconds() - T0) * 1000.0;
}
