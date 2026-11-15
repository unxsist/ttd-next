#include "WbRegionMaker.h"
#include "WbProfile.h"

#include "Async/Async.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#include "wb/content.h"
#include "wb/region.h"
#include "wb/world.h"

#include <string>
#include <vector>

bool WbReadContentFile(void* User, const char* Name, std::string& Out);   // WbSimBridge.cpp

FString FWbRegionJob::StageName() const
{
	if (bDone.load() || Permille.load() >= 1000) { return TEXT("Writing the game"); }
	return UTF8_TO_TCHAR(wb::region_stage_name(Stage.load()));
}

void FWbRegionMaker::Run(FWbRegionJob& Job)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(Wb_MakeRegion);
	const double T0 = FPlatformTime::Seconds();
	std::string Err;
	FString Dir = Job.ContentDir;
	const wb::ContentPtr Content = wb::load_content(&WbReadContentFile, &Dir, &Err);
	if (!Content)
	{
		Job.Error = FString::Printf(TEXT("content in %s: %s"), *Job.ContentDir, UTF8_TO_TCHAR(Err.c_str()));
		Job.bDone.store(true);
		return;
	}
	wb::RegionParams P;
	P.seed = Job.Seed;
	P.size = Job.Size;
	P.year = Job.Year;
	wb::RegionProgress Progress;
	// The core's progress is its own struct: copied out to the job's (which the interface reads) while it runs.
	TFuture<void> Watch = Async(EAsyncExecution::Thread, [&Job, &Progress]()
	{
		while (!Job.bDone.load() && Job.Permille.load() < 1000)
		{
			Job.Permille.store(FMath::Min<uint32>(Progress.permille.load(), 999));
			Job.Stage.store(Progress.stage.load());
			if (Job.bCancel.load()) { Progress.cancel.store(true); }
			FPlatformProcess::Sleep(0.05f);
		}
	});
	wb::World World;
	const bool bMade = wb::generate_region(P, Content, World, &Progress, &Err);
	Job.Permille.store(1000);   // the watcher stops
	Watch.Wait();
	if (!bMade)
	{
		Job.Error = Job.bCancel.load() ? FString(TEXT("cancelled")) : UTF8_TO_TCHAR(Err.c_str());
		Job.bDone.store(true);
		return;
	}
	// The hand-over file uncompressed (world: compressing it was 3 s of the wait, and a raw snapshot loads at least as fast);
	// the game's first save compresses it.
	std::vector<wb::u8> Bytes;
	World.save_snapshot_raw(Bytes);
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(Job.OutFile), true);
	const FString Temp = Job.OutFile + TEXT(".part");
	if (!FFileHelper::SaveArrayToFile(TArrayView<const uint8>(Bytes.data(), int32(Bytes.size())), *Temp) || !IFileManager::Get().Move(*Job.OutFile, *Temp, true, true))
	{
		Job.Error = FString::Printf(TEXT("could not write %s"), *Job.OutFile);
		Job.bDone.store(true);
		return;
	}
	Job.Seconds = FPlatformTime::Seconds() - T0;
	Job.bOk = true;
	UE_LOG(LogTemp, Display, TEXT("LogWb: region: seed %llu, %d tiles, %d made in %.1f s (%.1f MB written to %s)"), Job.Seed, Job.Size, Job.Year, Job.Seconds, Bytes.size() / 1048576.0, *Job.OutFile);
	Job.bDone.store(true);
}

TSharedRef<FWbRegionJob, ESPMode::ThreadSafe> FWbRegionMaker::Start(uint64 Seed, int32 Size, int32 Year, const FString& ContentDir, const FString& OutFile)
{
	TSharedRef<FWbRegionJob, ESPMode::ThreadSafe> Job = MakeShared<FWbRegionJob, ESPMode::ThreadSafe>();
	Job->Seed = Seed;
	Job->Size = Size;
	Job->Year = Year;
	Job->ContentDir = ContentDir;
	Job->OutFile = OutFile;
	// A thread of its own (not the task pool): it runs for seconds and must not hold up the engine's short jobs.
	Async(EAsyncExecution::Thread, [Job]() { Run(*Job); });
	return Job;
}
