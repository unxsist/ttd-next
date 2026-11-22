// fix-2a: motion vectors for things drawn as instances that move every frame (trains, depot doors, people, carts,
// animals, signal arms, birds). Unreal 5.8 gives an instanced mesh's instances motion vectors only when the component
// keeps per-instance previous transforms (SetHasPerInstancePrevTransforms) and every update hands them over; without
// them each moving instance counts as standing still, and the temporal upscaler (TSR) blends its history from the wrong
// place: t moving trains of play note 2026-11-22. bTeleport in an update is for physics only.
#pragma once

#include "CoreMinimal.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "WbTune.h"

/** One instanced component's last drawn transforms (world space), by a key per instance or by index. */
struct FWbMotion
{
	TArray<FTransform> Last;
	TArray<uint64> LastKeys;
	bool bMoved = false;     // the last update moved something: the next one must hand over the still state too

	/** Sets the component's instances to Xf (world space) with last frame's transforms as their previous ones. With Keys
	 *  (one per instance, stable for the thing drawn), an instance's previous transform is found by its key, so a count
	 *  that changes or an order that shifts never makes one vehicle jump from another's place; without, by index while
	 *  the count stays. A new instance has no motion. */
	void Set(UInstancedStaticMeshComponent* C, const TArray<FTransform>& Xf, const TArray<uint64>* Keys = nullptr)
	{
		if (!C) { return; }
		// fix.motion_vectors 0: the old drawing (no previous transforms), for a before-and-after in one build
		const bool bOn = FWbTune::Get().F(TEXT("fix.motion_vectors"), 1.0f) > 0.5f;
		C->SetHasPerInstancePrevTransforms(bOn);
		const int32 N = Xf.Num();
		const bool bSameCount = C->GetInstanceCount() == N;
		if (!bSameCount)
		{
			C->ClearInstances();
			if (N) { C->AddInstances(Xf, false, true, false); }
		}
		if (N == 0) { Last.Reset(); LastKeys.Reset(); bMoved = false; return; }
		TArray<FTransform> Prev = Xf;
		if (Keys && Keys->Num() == N)
		{
			if (LastKeys.Num() == Last.Num() && Last.Num())
			{
				TMap<uint64, int32> Was;
				Was.Reserve(LastKeys.Num());
				for (int32 i = 0; i < LastKeys.Num(); ++i) { Was.Add(LastKeys[i], i); }
				for (int32 i = 0; i < N; ++i) { if (const int32* W = Was.Find((*Keys)[i])) { Prev[i] = Last[*W]; } }
			}
			LastKeys = *Keys;
		}
		else
		{
			if (bSameCount && Last.Num() == N) { Prev = Last; }
			LastKeys.Reset();
		}
		// a jump (a train turned at the buffers, a slot handed to another puff) is not a motion: no streak for a frame
		for (int32 i = 0; i < N; ++i) { if (FVector::DistSquared(Prev[i].GetLocation(), Xf[i].GetLocation()) > 800.0 * 800.0) { Prev[i] = Xf[i]; } }
		bMoved = false;
		for (int32 i = 0; i < N && !bMoved; ++i) { bMoved = !Prev[i].Equals(Xf[i], 0.01); }
		if (bOn && C->PerInstancePrevTransform.Num() == C->GetInstanceCount()) { C->BatchUpdateInstancesTransforms(0, Xf, Prev, true, true, false); }
		else { C->BatchUpdateInstancesTransforms(0, Xf, true, true, false); }
		Last = Xf;
	}
};
