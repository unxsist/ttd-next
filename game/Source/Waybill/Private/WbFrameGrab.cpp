#include "WbFrameGrab.h"
#include "WbCommon.h"

#include "Async/Async.h"
#include "Async/ParallelFor.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "ImageUtils.h"
#include "Misc/FileHelper.h"
#include "RenderGraphBuilder.h"
#include "RenderGraphUtils.h"
#include "RHIGPUReadback.h"
#include "SceneView.h"
#include "UnrealClient.h"

namespace { constexpr int32 NumSlots = 10; }

FWbFrameGrab::FWbFrameGrab(const FAutoRegister& AutoRegister) : FSceneViewExtensionBase(AutoRegister) {}
FWbFrameGrab::~FWbFrameGrab() {}

namespace { TSharedPtr<FWbFrameGrab, ESPMode::ThreadSafe> GrabInst; }

FWbFrameGrab& FWbFrameGrab::Get()
{
	if (!GrabInst) { GrabInst = FSceneViewExtensions::NewExtension<FWbFrameGrab>(); }
	return *GrabInst;
}

FWbFrameGrab* FWbFrameGrab::IfAny() { return GrabInst.Get(); }

void FWbFrameGrab::Start(const FString& InName, int32 Frames, FIntPoint InSize)
{
	FScopeLock L(&Lock);
	if (Want > 0 || bSaving) { UE_LOG(LogWb, Warning, TEXT("LogWb: grab %s: refused, %s still busy"), *InName, *Name); return; }
	Name = InName;
	Size = FIntPoint(FMath::Max(16, InSize.X), FMath::Max(16, InSize.Y));
	Want = FMath::Max(1, Frames);
	Asked = 0; Done = 0; Dropped = 0;
	Pending.Reset();
	Shots.Reset();
	auto CV = [](const TCHAR* N) { IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(N); return V ? V->GetString() : FString(TEXT("?")); };
	UE_LOG(LogWb, Display, TEXT("LogWb: grab %s: %d frames, %d x %d (r.ScreenPercentage %s, r.DynamicRes.OperationMode %s, r.AntiAliasingMethod %s, r.TSR.History.ScreenPercentage %s, r.ScreenPercentage.Mode %s, t.MaxFPS %s, r.VSync %s)"),
		*Name, Want, Size.X, Size.Y, *CV(TEXT("r.ScreenPercentage")), *CV(TEXT("r.DynamicRes.OperationMode")), *CV(TEXT("r.AntiAliasingMethod")),
		*CV(TEXT("r.TSR.History.ScreenPercentage")), *CV(TEXT("r.ScreenPercentage.Mode")), *CV(TEXT("t.MaxFPS")), *CV(TEXT("r.VSync")));
}

void FWbFrameGrab::SetCentre(const FVector2f& Px, const FString& InNote)
{
	FScopeLock L(&Lock);
	Centre = Px;
	Note = InNote;
}

bool FWbFrameGrab::IsBusy() const
{
	FScopeLock L(&Lock);
	return Want > 0 || bSaving;
}

bool FWbFrameGrab::IsActiveThisFrame_Internal(const FSceneViewExtensionContext& Context) const
{
	FScopeLock L(&Lock);
	if (Want <= 0) { return false; }
	// the game's own viewport only (not the train card's live window or other scene captures)
	return GEngine && GEngine->GameViewport && Context.Viewport == GEngine->GameViewport->Viewport;
}

void FWbFrameGrab::BeginRenderViewFamily(FSceneViewFamily& InViewFamily)
{
	FScopeLock L(&Lock);
	if (Want <= 0 || Asked >= Want || InViewFamily.Views.Num() == 0 || InViewFamily.Views[0]->bIsSceneCapture || !InViewFamily.RenderTarget) { return; }
	const FIntPoint Rt = InViewFamily.RenderTarget->GetSizeXY();
	const FIntPoint Sz(FMath::Min(Size.X, Rt.X), FMath::Min(Size.Y, Rt.Y));
	const FVector2f C = Centre.X >= 0.0f ? Centre : FVector2f(Rt.X * 0.5f, Rt.Y * 0.5f);
	FReq R;
	R.FrameNumber = InViewFamily.FrameNumber;
	R.Index = Asked++;
	R.Origin = FIntPoint(FMath::Clamp(FMath::RoundToInt(C.X - Sz.X * 0.5f), 0, Rt.X - Sz.X), FMath::Clamp(FMath::RoundToInt(C.Y - Sz.Y * 0.5f), 0, Rt.Y - Sz.Y));
	R.T = FPlatformTime::Seconds();
	R.Note = Note;
	Pending.Add(R.FrameNumber, R);
	Size = Sz;
}

namespace
{
	/** One texel of the final frame as 8-bit colour, for the formats a back buffer or viewport target has. */
	bool ToColors(EPixelFormat F, const uint8* Src, int32 PitchPx, FIntPoint Sz, TArray<FColor>& Out)
	{
		Out.SetNumUninitialized(Sz.X * Sz.Y);
		for (int32 y = 0; y < Sz.Y; ++y)
		{
			for (int32 x = 0; x < Sz.X; ++x)
			{
				FColor& O = Out[y * Sz.X + x];
				const int64 i = int64(y) * PitchPx + x;
				switch (F)
				{
				case PF_B8G8R8A8: O = reinterpret_cast<const FColor*>(Src)[i]; break;
				case PF_R8G8B8A8: { const uint8* P = Src + i * 4; O = FColor(P[0], P[1], P[2], P[3]); break; }
				case PF_A2B10G10R10: { const uint32 V = reinterpret_cast<const uint32*>(Src)[i]; O = FColor(uint8((V & 1023u) >> 2), uint8(((V >> 10) & 1023u) >> 2), uint8(((V >> 20) & 1023u) >> 2), 255); break; }
				case PF_FloatRGBA:
				{
					const FFloat16* P = reinterpret_cast<const FFloat16*>(Src) + i * 4;
					O = FLinearColor(P[0].GetFloat(), P[1].GetFloat(), P[2].GetFloat(), 1.0f).ToFColor(false);
					break;
				}
				default: return false;
				}
				O.A = 255;
			}
		}
		return true;
	}
}

void FWbFrameGrab::Drain_RenderThread(bool bAll)
{
	// oldest first, so the frames stay in order; a copy not ready yet holds the ones behind it
	while (true)
	{
		FSlot* Oldest = nullptr;
		for (FSlot& S : Slots) { if (S.bBusy && (!Oldest || S.Order < Oldest->Order)) { Oldest = &S; } }
		if (!Oldest) { return; }
		if (!Oldest->Rb->IsReady() && !bAll) { return; }
		FShot Shot;
		Shot.Req = Oldest->Req;
		int32 Pitch = 0, H = 0;
		bool bOk = false;
		if (const uint8* P = static_cast<const uint8*>(Oldest->Rb->Lock(Pitch, &H)))
		{
			bOk = ToColors(Oldest->Fmt, P, Pitch, SlotSize, Shot.Px);
			Oldest->Rb->Unlock();
		}
		Oldest->bBusy = false;
		FScopeLock L(&Lock);
		if (bOk && Shot.Px.Num()) { Shots.Add(MoveTemp(Shot)); } else { ++Dropped; }
		++Done;
	}
}

void FWbFrameGrab::PostRenderViewFamily_RenderThread(FRDGBuilder& GraphBuilder, FSceneViewFamily& InViewFamily)
{
	Drain_RenderThread(false);
	FReq R;
	FIntPoint Sz;
	bool bHave = false;
	{
		FScopeLock L(&Lock);
		bHave = Pending.RemoveAndCopyValue(InViewFamily.FrameNumber, R);
		Sz = Size;
	}
	if (!bHave || !InViewFamily.RenderTarget) { return; }
	FRHITexture* Tex = InViewFamily.RenderTarget->GetRenderTargetTexture();
	if (Sz != SlotSize)
	{
		bool bIdle = true;
		for (const FSlot& S : Slots) { bIdle &= !S.bBusy; }
		if (!bIdle) { Drain_RenderThread(true); }
		Slots.Reset();
		Slots.SetNum(NumSlots);
		for (FSlot& S : Slots) { S.Rb = MakeUnique<FRHIGPUTextureReadback>(TEXT("WbFrameGrab")); }
		SlotSize = Sz;
	}
	FSlot* Free = nullptr;
	for (FSlot& S : Slots) { if (!S.bBusy) { Free = &S; break; } }
	if (!Tex || !Free)
	{
		FScopeLock L(&Lock);
		++Dropped; ++Done;
		return;
	}
	if (Format.IsEmpty())
	{
		const FIntRect Out = InViewFamily.Views.Num() ? InViewFamily.Views[0]->UnscaledViewRect : FIntRect();
		FScopeLock L(&Lock);
		Format = FString::Printf(TEXT("%s %d x %d, view %d x %d"), GetPixelFormatString(Tex->GetFormat()), Tex->GetSizeX(), Tex->GetSizeY(), Out.Width(), Out.Height());
	}
	FRDGTextureRef T = RegisterExternalTexture(GraphBuilder, Tex, TEXT("WbGrabSource"));
	AddEnqueueCopyPass(GraphBuilder, Free->Rb.Get(), T, FResolveRect(R.Origin.X, R.Origin.Y, R.Origin.X + Sz.X, R.Origin.Y + Sz.Y));
	Free->bBusy = true;
	Free->Req = R;
	Free->Order = NextOrder++;
	Free->Fmt = Tex->GetFormat();     // the staging texture copies the source's description
}

void FWbFrameGrab::TickGame()
{
	TArray<FShot> Out;
	FString OutName, OutFormat;
	int32 OutDropped = 0, OutWant = 0;
	FIntPoint OutSize;
	{
		FScopeLock L(&Lock);
		if (Want <= 0 || Done < Want) { return; }
		Out = MoveTemp(Shots);
		Shots.Reset();
		OutName = Name; OutFormat = Format; OutDropped = Dropped; OutWant = Want; OutSize = Size;
		Want = 0; Asked = 0; Done = 0;
		Format.Reset();
		bSaving = true;
	}
	UE_LOG(LogWb, Display, TEXT("LogWb: grab %s: %d of %d frames read back (%d dropped), %s"), *OutName, Out.Num(), OutWant, OutDropped, *OutFormat);
	const FString Dir = Wb::OutDir() / TEXT("grab") / OutName;
	AsyncTask(ENamedThreads::AnyBackgroundThreadNormalTask, [this, Out = MoveTemp(Out), Dir, OutName, OutFormat, OutDropped, OutSize]() mutable
	{
		IFileManager::Get().MakeDirectory(*Dir, true);
		FString Csv = FString::Printf(TEXT("# %s; dropped %d\nindex,frame,t,x0,y0,w,h,note\n"), *OutFormat, OutDropped);
		for (const FShot& S : Out) { Csv += FString::Printf(TEXT("%d,%u,%.6f,%d,%d,%d,%d,%s\n"), S.Req.Index, S.Req.FrameNumber, S.Req.T, S.Req.Origin.X, S.Req.Origin.Y, OutSize.X, OutSize.Y, *S.Req.Note); }
		// the PNGs on every core (one at a time took 17 s for 150 crops, and the game went on meanwhile)
		ParallelFor(Out.Num(), [&Out, &Dir, &OutName, OutSize](int32 i)
		{
			const FShot& S = Out[i];
			TArray64<uint8> Png;
			FImageUtils::PNGCompressImageArray(OutSize.X, OutSize.Y, TArrayView64<const FColor>(S.Px.GetData(), S.Px.Num()), Png);
			FFileHelper::SaveArrayToFile(Png, *(Dir / FString::Printf(TEXT("%s_%04d.png"), *OutName, S.Req.Index)));
		});
		FFileHelper::SaveStringToFile(Csv, *(Dir / TEXT("grab.csv")));
		UE_LOG(LogWb, Display, TEXT("LogWb: grab %s: written to %s"), *OutName, *Dir);
		FScopeLock L(&Lock);
		bSaving = false;
	});
}
