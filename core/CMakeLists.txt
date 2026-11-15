cmake_minimum_required(VERSION 3.20)
project(wb_core LANGUAGES CXX)

# Waybill simulation core. Build (from the repository root):
#   cmake -S core -B build/core -G Ninja && cmake --build build/core && ctest --test-dir build/core
# One optimised build with assertions kept and no debug info: the disk is small.

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
set(CMAKE_CXX_FLAGS_RELEASE "-O2")
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(WB_WARNINGS -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wno-sign-conversion -Werror)
# The library is also compiled inside Unreal: no exceptions, no RTTI.
set(WB_LIB_FLAGS -fno-exceptions -fno-rtti)

file(GLOB WB_CORE_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp)
list(REMOVE_ITEM WB_CORE_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/src/wb_core_unity.cpp)

add_library(wb_core STATIC ${WB_CORE_SOURCES})
target_include_directories(wb_core PUBLIC include PRIVATE src)
target_compile_options(wb_core PRIVATE ${WB_WARNINGS} ${WB_LIB_FLAGS})

# The same sources as one translation unit, the way Unreal builds them.
add_library(wb_core_unity STATIC src/wb_core_unity.cpp)
target_include_directories(wb_core_unity PUBLIC include PRIVATE src)
target_compile_options(wb_core_unity PRIVATE ${WB_WARNINGS} ${WB_LIB_FLAGS})

# ---- Tests ---------------------------------------------------------------
enable_testing()
file(GLOB WB_TEST_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tests/*.cpp)
add_executable(wb_tests ${WB_TEST_SOURCES})
find_package(Threads REQUIRED)
target_link_libraries(wb_tests PRIVATE wb_core Threads::Threads)
target_compile_options(wb_tests PRIVATE ${WB_WARNINGS})
target_compile_definitions(wb_tests PRIVATE
  WB_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests"
  WB_CONTENT_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../content")
add_test(NAME wb_tests COMMAND wb_tests)
# The same tests against the single-translation-unit build.
add_executable(wb_tests_unity ${WB_TEST_SOURCES})
target_link_libraries(wb_tests_unity PRIVATE wb_core_unity Threads::Threads)
target_compile_options(wb_tests_unity PRIVATE ${WB_WARNINGS})
target_compile_definitions(wb_tests_unity PRIVATE
  WB_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests"
  WB_CONTENT_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../content")
add_test(NAME wb_tests_unity COMMAND wb_tests_unity)
# The towns' kept pictures of their land (core/src/towns.cpp) checked against fresh ones at every
# look, while the county runs forward and a city is served for a year.
add_library(wb_core_verify STATIC src/wb_core_unity.cpp)
target_include_directories(wb_core_verify PUBLIC include PRIVATE src)
target_compile_options(wb_core_verify PRIVATE ${WB_WARNINGS} ${WB_LIB_FLAGS})
target_compile_definitions(wb_core_verify PRIVATE WB_TOWNS_VERIFY)
add_executable(wb_towns_verify tools/towns_verify.cpp)
target_link_libraries(wb_towns_verify PRIVATE wb_core_verify Threads::Threads)
target_compile_options(wb_towns_verify PRIVATE ${WB_WARNINGS})
add_test(NAME towns_keep_true_pictures
  COMMAND wb_towns_verify ${CMAKE_CURRENT_SOURCE_DIR}/../content/maps/marlvale.wbmap ${CMAKE_CURRENT_SOURCE_DIR}/../content)
add_test(NAME wb_source_checks
  COMMAND ${CMAKE_COMMAND} -DCORE_DIR=${CMAKE_CURRENT_SOURCE_DIR} -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/check_sources.cmake)

# ---- Tools ---------------------------------------------------------------
add_executable(wb_headless tools/headless.cpp)
target_link_libraries(wb_headless PRIVATE wb_core Threads::Threads)
target_compile_options(wb_headless PRIVATE ${WB_WARNINGS})
add_executable(wb_stress tools/stress.cpp)
target_link_libraries(wb_stress PRIVATE wb_core Threads::Threads)
target_compile_options(wb_stress PRIVATE ${WB_WARNINGS})
add_executable(wb_scale tools/scale.cpp)
target_link_libraries(wb_scale PRIVATE wb_core Threads::Threads)
target_compile_options(wb_scale PRIVATE ${WB_WARNINGS})
add_executable(wb_water_scene tools/water_scene.cpp)
target_link_libraries(wb_water_scene PRIVATE wb_core Threads::Threads)
target_compile_options(wb_water_scene PRIVATE ${WB_WARNINGS})
add_executable(wb_road_scene tools/road_scene.cpp)
target_link_libraries(wb_road_scene PRIVATE wb_core Threads::Threads)
target_compile_options(wb_road_scene PRIVATE ${WB_WARNINGS})
add_executable(wb_drag_probe tools/drag_probe.cpp)
target_link_libraries(wb_drag_probe PRIVATE wb_core Threads::Threads)
target_compile_options(wb_drag_probe PRIVATE ${WB_WARNINGS})
add_executable(wb_autopilot tools/autopilot.cpp)
target_link_libraries(wb_autopilot PRIVATE wb_core Threads::Threads)
target_compile_options(wb_autopilot PRIVATE ${WB_WARNINGS})
# The balance targets (docs/core/api.md 16.1), measured by the autopilot on Marlvale.
add_test(NAME autopilot_meets_the_balance_targets
  COMMAND wb_autopilot --years 6 --quiet --check --map ${CMAKE_CURRENT_SOURCE_DIR}/../content/maps/marlvale.wbmap --content ${CMAKE_CURRENT_SOURCE_DIR}/../content
          --twin-maps ${CMAKE_CURRENT_SOURCE_DIR}/../content/maps/sallowwold.wbmap,${CMAKE_CURRENT_SOURCE_DIR}/../content/maps/marlvale_512.wbmap,${CMAKE_CURRENT_SOURCE_DIR}/../content/maps/sallowwold_512.wbmap)
add_subdirectory(../tools/simview ${CMAKE_BINARY_DIR}/simview)
add_subdirectory(../tools/mapgen ${CMAKE_BINARY_DIR}/mapgen)
