# The deterministic core of the game (namespace wb): a static library, its tests (wb_tests) and the headless tool
# (wb_headless). No engine code. Built on the build PC with MSVC (tools/buildpc/core-ctest.sh, tools/buildpc/core-run.sh).
cmake_minimum_required(VERSION 3.20)
project(wb_core CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MSVC)
  # Unreal compiles with shadowing as an error: the core must too. No exceptions or RTTI are needed.
  set(WB_WARNINGS /W4 /permissive- /utf-8 /we4456 /we4457 /we4458 /we4459 /wd4244 /wd4267 /wd4146 /bigobj)
else()
  set(WB_WARNINGS -Wall -Wextra -Wshadow -Wno-sign-compare)
endif()

file(GLOB WB_CORE_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp)
add_library(wb_core STATIC ${WB_CORE_SOURCES})
target_include_directories(wb_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_compile_options(wb_core PRIVATE ${WB_WARNINGS})

file(GLOB WB_TEST_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tests/*.cpp)
add_executable(wb_tests ${WB_TEST_SOURCES})
target_link_libraries(wb_tests PRIVATE wb_core)
target_include_directories(wb_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_compile_options(wb_tests PRIVATE ${WB_WARNINGS})

add_executable(wb_headless ${CMAKE_CURRENT_SOURCE_DIR}/tools/wb_headless.cpp)
target_link_libraries(wb_headless PRIVATE wb_core)
target_include_directories(wb_headless PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src ${CMAKE_CURRENT_SOURCE_DIR}/tests)
target_compile_options(wb_headless PRIVATE ${WB_WARNINGS})

enable_testing()
add_test(NAME wb_tests COMMAND wb_tests)
# The seed scenarios through the headless tool (a failed `expect` exits 1).
add_test(NAME seed1_1a COMMAND wb_headless --seed 1 --script ${CMAKE_CURRENT_SOURCE_DIR}/tests/scripts/seed1-1a.txt)
add_test(NAME seed1_1b COMMAND wb_headless --seed 1 --script ${CMAKE_CURRENT_SOURCE_DIR}/tests/scripts/seed1-1b.txt)
add_test(NAME seed1_world COMMAND wb_headless --seed 1 --script ${CMAKE_CURRENT_SOURCE_DIR}/tests/scripts/seed1-world.txt)
# 1c (signals-core): signals, the drag, a crash, the helper on a passing loop, ten minutes of two trains
add_test(NAME seed1_1c COMMAND wb_headless --seed 1 --script ${CMAKE_CURRENT_SOURCE_DIR}/tests/scripts/seed1-1c.txt)
# the demo railway (the notes of step demo-railway): built, signalled by the helper, ten trains, one game hour with no crash,
# no deadlock, no lost train (3 s)
add_test(NAME demo_railway COMMAND wb_headless --script ${CMAKE_CURRENT_SOURCE_DIR}/tests/scripts/demo-railway.txt)
# 2a (core-chain): the first chain on a fresh world map: a camp, stations, a sawmill, a log train with a full load,
# timber in the stock, a bridge paid in timber, a town link, the three research nodes opened
add_test(NAME chain_first COMMAND wb_headless --seed 1 --towns 1 --rivers 1 --fields 1 --camps 1 --script ${CMAKE_CURRENT_SOURCE_DIR}/tests/scripts/chain-first.txt)
# 2a: the pace at normal speed (three camps joined one after another; the nodes at about 10, 25 and 45 minutes)
add_test(NAME chain_pace COMMAND wb_headless --seed 1 --towns 1 --rivers 1 --fields 1 --camps 1 --script ${CMAKE_CURRENT_SOURCE_DIR}/tests/scripts/chain-pace.txt)
# 2b (core-age): the first age on a fresh world map with pits and mines, played lean: coal, passengers, towns that
# grow, the ironworks, the ten nodes, a save loaded back in the middle, the gate (4 h 18 min of game time, 5 s)
add_test(NAME age_first COMMAND wb_headless --seed 1 --towns 1 --rivers 1 --fields 1 --camps 1 --mines 1 --works 1 --script ${CMAKE_CURRENT_SOURCE_DIR}/tests/scripts/age-first.txt)
add_test(NAME age_first_m14 COMMAND wb_headless --seed 1 --towns 1 --rivers 1 --fields 1 --camps 1 --mines 1 --script ${CMAKE_CURRENT_SOURCE_DIR}/tests/scripts/age-first-m14.txt)
# 3: the second age played lean after the lean first age (docs/rules/24-the-second-age.md): every node opens
add_test(NAME age2_first COMMAND wb_headless --seed 1 --towns 1 --rivers 1 --fields 1 --camps 1 --mines 1 --works 1 --script ${CMAKE_CURRENT_SOURCE_DIR}/tests/scripts/age2-first.txt)
add_test(NAME age2_first_m14 COMMAND wb_headless --seed 1 --towns 1 --rivers 1 --fields 1 --camps 1 --mines 1 --script ${CMAKE_CURRENT_SOURCE_DIR}/tests/scripts/age2-first-m14.txt)
# 2b: the pace of the whole age at normal speed, played the natural way with a layout the script finds itself
# (Signalling within about 10 minutes, a node about every 15 to 20 minutes, the gate at about three hours), on
# several maps
foreach(seed 1 3 7 36)
  add_test(NAME age_pace_${seed} COMMAND wb_headless --seed ${seed} --towns 1 --rivers 1 --fields 1 --camps 1 --mines 1 --works 1 --script ${CMAKE_CURRENT_SOURCE_DIR}/tests/scripts/age-pace.txt)
endforeach()
# 3d: the pace of the first age on a demand map (towns ask; docs/rules/28-demand.md): the natural play and a player
# who serves asks (core/tests/scripts/gen-age-pace-demand.py makes the script); seed 7 is not run (see the script)
foreach(seed 1 3 36)
  add_test(NAME age_pace_demand_${seed} COMMAND wb_headless --seed ${seed} --towns 1 --rivers 1 --fields 1 --camps 1 --mines 1 --works 1 --demand 1 --script ${CMAKE_CURRENT_SOURCE_DIR}/tests/scripts/age-pace-demand.txt)
endforeach()
# 3: the pace of the second age after the first age's (docs/rules/24-the-second-age.md, "The pace"): every node in its
# window, never more than 25 minutes without something to build or buy
foreach(seed 1 3 7 36)
  add_test(NAME age2_pace_${seed} COMMAND wb_headless --seed ${seed} --towns 1 --rivers 1 --fields 1 --camps 1 --mines 1 --works 1 --script ${CMAKE_CURRENT_SOURCE_DIR}/tests/scripts/age2-pace.txt)
endforeach()
# 3b: works on the map (docs/rules/25-works-on-the-map.md) are the game's rule since M15; the two ages' models above
# run with them. M14's rules (the player places every works) still hold for old saves: its model, seed 1
add_test(NAME age2_pace_m14_1 COMMAND wb_headless --seed 1 --towns 1 --rivers 1 --fields 1 --camps 1 --mines 1 --script ${CMAKE_CURRENT_SOURCE_DIR}/tests/scripts/age2-pace-m14.txt)
# 4a: the third age after the second (docs/rules/26-the-third-age.md, "The pace as modelled"): every node in its window,
# never more than 25 minutes without building or buying. Seed 36 is run by hand and not here: on it the model finds no
# coal line to any cement works, of the map or founded, by the third age (the notes of step 4a, "Not good enough")
foreach(seed 1 3 7)
  add_test(NAME age3_pace_${seed} COMMAND wb_headless --seed ${seed} --towns 1 --rivers 1 --fields 1 --camps 1 --mines 1 --works 1 --script ${CMAKE_CURRENT_SOURCE_DIR}/tests/scripts/age3-pace.txt)
endforeach()
# 4a: the third age played lean (core/tests/scripts/age3-first.txt) is not here yet: the lean play finds no coal line to a
# cement works on seed 1 (the notes of step 4a, "Not good enough")
# 2b: the soak: twenty trains on the age map, ten game hours, saved and loaded back every five game minutes beside a
# copy that never is; the two must agree at every save (about a minute: most of it finding the lines)
add_test(NAME age_soak COMMAND wb_headless --seed 1 --towns 1 --rivers 1 --fields 1 --camps 1 --mines 1 --script ${CMAKE_CURRENT_SOURCE_DIR}/tests/scripts/age-soak.txt)
# 2b (signals-2): two and three trains share the first line every player builds, with the passing places the helper
# proposes (docs/rules/14-signals.md): the playtest's seed 7 line and chain-pace's first line on seed 1
add_test(NAME share_seed7 COMMAND wb_headless --seed 7 --towns 1 --rivers 1 --fields 1 --camps 1 --script ${CMAKE_CURRENT_SOURCE_DIR}/tests/scripts/share-seed7.txt)
# the playtest's own play of finding 22 (a platform by hand at one end, Suggest there, the other end left): it locked
add_test(NAME share_seed7_byhand COMMAND wb_headless --seed 7 --towns 1 --rivers 1 --fields 1 --camps 1 --script ${CMAKE_CURRENT_SOURCE_DIR}/tests/scripts/share-seed7-byhand.txt)
add_test(NAME share_seed1 COMMAND wb_headless --seed 1 --towns 1 --rivers 1 --fields 1 --camps 1 --script ${CMAKE_CURRENT_SOURCE_DIR}/tests/scripts/share-seed1.txt)
