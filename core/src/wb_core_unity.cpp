// Every source file of the simulation core in one translation unit.
//
// Unreal compiles the core through this file (include it from the module's own
// .cpp), and the CMake target wb_core_unity builds it on every run so that it
// stays valid: file-local helpers must have unique names across all files.
// tests/check_sources.cmake fails when a .cpp in this directory is not listed.
#include "api.cpp"
#include "build.cpp"
#include "command.cpp"
#include "compress.cpp"
#include "content.cpp"
#include "demand.cpp"
#include "economy.cpp"
#include "map.cpp"
#include "mapfile.cpp"
#include "present_pose.cpp"
#include "present_road.cpp"
#include "present_ship.cpp"
#include "present_terrain.cpp"
#include "present_traffic.cpp"
#include "present_track.cpp"
#include "replay.cpp"
#include "road.cpp"
#include "road_save.cpp"
#include "roadveh.cpp"
#include "route.cpp"
#include "text.cpp"
#include "tool.cpp"
#include "towns.cpp"
#include "track.cpp"
#include "train.cpp"
#include "present_why.cpp"
#include "world.cpp"
#include "water.cpp"
