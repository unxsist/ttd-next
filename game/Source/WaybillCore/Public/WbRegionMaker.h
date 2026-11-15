// A new game on the 32 km region from a seed and a start year (perf-cpu, the quality pass): the core's generator
// (wb::generate_region, docs/core/api.md 23.1) run on a thread of its own and its world written as a saved game, which
// the game then loads like any other (-load / the travel option load=). The game thread never waits on it: the
// interface reads the job's progress for the loading curtain and starts the load when it is done.
#pragma once

#include "CoreMinimal.h"
#include <atomic>

struct WAYBILLCORE_API FWbRegionJob
{
	uint64 Seed = 3;
	int32 Size = 4096;     // tiles a side: 1024, 2048 or 4096 (8, 16, 32 km)
	int32 Year = 1935;
	FString ContentDir;    // the game's content/ (Wb::DataDir() / "content")
	FString OutFile;       // the saved game it writes
	std::atomic<uint32> Permille { 0 };   // 0..1000 over the whole making (the generator's, then 1000 when written)
	std::atomic<uint32> Stage { 0 };      // the generator's stage (StageName)
	std::atomic<bool> bCancel { false };
	std::atomic<bool> bDone { false };
	bool bOk = false;      // read after bDone
	FString Error;         // read after bDone
	double Seconds = 0.0;  // read after bDone: how long the making took
	/** The stage's name ("The land", "Rivers", ...), or "Writing the game" at the end. Any thread. */
	FString StageName() const;
};

struct WAYBILLCORE_API FWbRegionMaker
{
	/** Starts making it on a thread of its own and returns at once. */
	static TSharedRef<FWbRegionJob, ESPMode::ThreadSafe> Start(uint64 Seed, int32 Size, int32 Year, const FString& ContentDir, const FString& OutFile);
	/** The same, here (tools, tests): blocks until it is written. */
	static void Run(FWbRegionJob& Job);
};
