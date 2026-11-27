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
			// n5-sharp (round 2): a count that changes grows or shrinks the list at its end (every instance's transform
			// is set below anyway), so the update stays incremental and keeps its velocity; ClearInstances invalidated
			// the whole set (a full update) each time a puff was born, a person came or a wagon was loaded.
			// Off by default (fix.mv_grow 1 turns it on): not measured on its own yet (a drop first blamed on it was the
			// live window's rate, with a train's card open), so the old path stays until it is.
			const int32 Have = C->GetInstanceCount();
			if (FWbTune::Get().F(TEXT("fix.mv_grow"), 0.0f) > 0.5f && Have > 0 && N > 0)
			{
				if (N > Have) { C->AddInstances(TArray<FTransform>(Xf.GetData() + Have, N - Have), false, true, false); }
				else
				{
					TArray<int32> Gone;
					for (int32 i = Have - 1; i >= N; --i) { Gone.Add(i); }
					C->RemoveInstances(Gone, true);
				}
			}
			else
			{
				C->ClearInstances();
				// s3c-sharp: Unreal 5.8's ClearInstances empties the instances but not PerInstancePrevTransform, and
				// AddInstances appends to it. After the first clear of a component that held instances (a train into a
				// depot and out, wagons added, a load put on or taken off) the list was longer than the instances for
				// good: the proxy had no velocity data (MakeInstanceDataFlags wants the two counts equal), the update
				// below took its branch without previous transforms, and TSR smeared every moving instance of that
				// component: the wagons as one strip with the sleepers showing through (the print screen of
				// 2026-11-27). fix.mv_prev_reset 0: the old behaviour, for a before-and-after in one build.
				if (FWbTune::Get().F(TEXT("fix.mv_prev_reset"), 1.0f) > 0.5f) { C->PerInstancePrevTransform.Reset(); }
				if (N) { C->AddInstances(Xf, false, true, false); }
			}
		}
		// s3c-sharp: whatever else changed the instances behind this struct's back, the two lists must have one entry
		// each; otherwise rebuild the previous transforms from the current ones (no motion for this one frame)
		if (bOn && C->PerInstancePrevTransform.Num() != C->GetInstanceCount() && FWbTune::Get().F(TEXT("fix.mv_prev_reset"), 1.0f) > 0.5f)
		{
			C->SetHasPerInstancePrevTransforms(false);
			C->SetHasPerInstancePrevTransforms(true);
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
		// n5-sharp: no render-state rebuild. bMarkRenderStateDirty true made Unreal recreate the component's whole render
		// proxy at the end of every frame (UActorComponent::MarkRenderStateDirty -> RecreateRenderState_Concurrent), and a
		// fresh proxy never outputs velocity (only an instance update sets FPrimitiveSceneProxy::bAlwaysHasVelocity from
		// the per-instance previous transforms): the previous transforms above never reached the upscaler, every moving
		// instance drew as standing still, and TSR smeared it along its way (the "blurry" trains of play note 2026-11-22 and
		// 2026-11-23). A changed transform marks the instances dirty by itself (FInstanceDataManager::TransformChanged),
		// which sends them through the incremental update. fix.mv_dirty 1: the old rebuild, for comparisons.
		const bool bDirty = FWbTune::Get().F(TEXT("fix.mv_dirty"), 0.0f) > 0.5f;
		if (bOn && C->PerInstancePrevTransform.Num() == C->GetInstanceCount()) { C->BatchUpdateInstancesTransforms(0, Xf, Prev, true, bDirty, false); }
		else { C->BatchUpdateInstancesTransforms(0, Xf, true, bDirty, false); }
		Last = Xf;
	}
};
