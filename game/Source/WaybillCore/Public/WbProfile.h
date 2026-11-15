// Profiling scopes for the performance gate (docs/perf/README.md). One macro marks a stretch of game-thread work
// for both tools: the CSV profiler (a column "Wb/<Name>" in every -csvCaptureFrames profile, so the gate's numbers
// say which system took the time) and Unreal Insights (a named event in -trace=cpu). Both compile to nothing in
// Shipping. The name is a plain identifier (no quotes): WB_SCOPE(Traffic).
#pragma once

#include "CoreMinimal.h"
#include "ProfilingDebugging/CsvProfiler.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

CSV_DECLARE_CATEGORY_MODULE_EXTERN(WAYBILLCORE_API, Wb);

#define WB_SCOPE(Name) \
	CSV_SCOPED_TIMING_STAT(Wb, Name); \
	TRACE_CPUPROFILER_EVENT_SCOPE(Wb_##Name)

// A value per frame (counts: instances updated, chunks built), shown as a CSV column beside the timings.
#define WB_COUNT(Name, Value) CSV_CUSTOM_STAT(Wb, Name, float(Value), ECsvCustomStatOp::Set)
