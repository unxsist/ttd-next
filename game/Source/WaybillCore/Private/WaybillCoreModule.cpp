// Module boilerplate only. The simulation sources are compiled by the unity file(s) next to this.
#include "Modules/ModuleManager.h"
#include "WbProfile.h"

IMPLEMENT_MODULE(FDefaultModuleImpl, WaybillCore);

// The performance gate's CSV category (WbProfile.h): on by default, so every -csvCaptureFrames profile has it.
CSV_DEFINE_CATEGORY_MODULE(WAYBILLCORE_API, Wb, true);
