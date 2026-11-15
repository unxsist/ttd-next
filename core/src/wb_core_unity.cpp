// Every source file of the simulation core in one translation unit.
//
// Unreal compiles the core through this file (include it from the module's own
// .cpp), and the CMake target wb_core_unity builds it on every run so that it
// stays valid: file-local helpers must have unique names across all files.
// tests/check_sources.cmake fails when a .cpp in this directory is not listed.
#include "air.cpp"
#include "air_build.cpp"
#include "air_economy.cpp"
#include "air_math.cpp"
#include "air_state.cpp"
#include "api.cpp"
#include "build.cpp"
#include "command.cpp"
#include "compress.cpp"
#include "content.cpp"
#include "economy.cpp"
#include "map.cpp"
#include "mapfile.cpp"
#include "present_air.cpp"
#include "present_pose.cpp"
#include "present_terrain.cpp"
#include "present_traffic.cpp"
#include "present_track.cpp"
#include "replay.cpp"
#include "route.cpp"
#include "text.cpp"
#include "tool.cpp"
#include "towns.cpp"
#include "track.cpp"
#include "train.cpp"
#include "present_why.cpp"
#include "world.cpp"
