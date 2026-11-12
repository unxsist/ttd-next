// The simulation core (../../../core/src), compiled into this module as one translation unit.
// Added by the railway branch because the rail renderer is the first code that calls the core.
// There must be exactly ONE file like this in the module: if another branch added its own,
// keep one of the two (they are the same line).
//
// The core exports nothing by itself (it has no engine macros), and editor builds put every
// module in its own DLL, so code in the Waybill module reaches the core's functions through
// the exported shell in WbRailSim.h. Inline members of the core's headers can be used anywhere.
#include "wb_core_unity.cpp"
