// The simulation core (../../../core/src) compiled into this module, for the interface's stand-in
// simulation host (WbUiSimHost).
//
// The railway branch adds its own file that does the same (WbCoreUnity.cpp, with WbRailSim.h). The
// core must be compiled exactly once per module, so this file compiles to nothing as soon as that
// branch is merged in: delete it then.
#if !__has_include("WbRailSim.h")
#include "wb_core_unity.cpp"
#endif
