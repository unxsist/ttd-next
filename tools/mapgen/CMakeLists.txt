# The Hollowbrook map generator. Built as part of the core build (core/CMakeLists.txt adds this directory).
add_executable(mapgen hollowbrook.cpp)
target_link_libraries(mapgen PRIVATE wb_core Threads::Threads)
target_compile_options(mapgen PRIVATE ${WB_WARNINGS})

# The county generator (docs/core/county.md): whole numbers only, the same map from a seed on every machine.
add_executable(county county.cpp)
target_link_libraries(county PRIVATE wb_core Threads::Threads)
target_compile_options(county PRIVATE ${WB_WARNINGS})
# The county that ships is exactly what its own seed gives. If this fails after a change to the
# generator or to the map format, write it again:
#   build/core/mapgen/county --seed 5 --out content/maps/marlvale.wbmap
add_test(NAME county_matches_its_seed
  COMMAND county --check ${CMAKE_CURRENT_SOURCE_DIR}/../../content/maps/marlvale.wbmap --content ${CMAKE_CURRENT_SOURCE_DIR}/../../content)
# The same county in 2050 (the same seed, --era 2050), with the centre line of its maglev guideway:
#   build/core/mapgen/county --seed 5 --era 2050 --out content/maps/marlvale_2050.wbmap --guideway content/maps/marlvale_2050_guideway.txt
add_test(NAME county_2050_matches_its_seed
  COMMAND county --check ${CMAKE_CURRENT_SOURCE_DIR}/../../content/maps/marlvale_2050.wbmap
          --guideway ${CMAKE_CURRENT_SOURCE_DIR}/../../content/maps/marlvale_2050_guideway.txt --content ${CMAKE_CURRENT_SOURCE_DIR}/../../content)
# The decades county: Marlvale at 4 km (512 tiles), roads and the towns' plans in it:
#   build/core/mapgen/county --seed 5 --size 512 --out content/maps/marlvale_512.wbmap
add_test(NAME county_512_matches_its_seed
  COMMAND county --check ${CMAKE_CURRENT_SOURCE_DIR}/../../content/maps/marlvale_512.wbmap --content ${CMAKE_CURRENT_SOURCE_DIR}/../../content)
# A coastal county (docs/core/county.md, "The coast"): Sallowwold, seed 9, the sea along its east edge:
#   build/core/mapgen/county --seed 9 --coast east --out content/maps/sallowwold.wbmap
add_test(NAME county_coast_matches_its_seed
  COMMAND county --check ${CMAKE_CURRENT_SOURCE_DIR}/../../content/maps/sallowwold.wbmap --content ${CMAKE_CURRENT_SOURCE_DIR}/../../content)
# The same coast on the decades county (4 km):
#   build/core/mapgen/county --seed 9 --size 512 --coast east --out content/maps/sallowwold_512.wbmap
add_test(NAME county_coast_512_matches_its_seed
  COMMAND county --check ${CMAKE_CURRENT_SOURCE_DIR}/../../content/maps/sallowwold_512.wbmap --content ${CMAKE_CURRENT_SOURCE_DIR}/../../content)
# An 8 km county (1,024 tiles) can be made and loads in the core. Its layout is still the 4 km
# county's stretched; it is not shipped yet.
add_test(NAME county_1024_is_made
  COMMAND county --seed 5 --size 1024 --quiet --out ${CMAKE_BINARY_DIR}/marlvale_1024.wbmap --content ${CMAKE_CURRENT_SOURCE_DIR}/../../content)
add_test(NAME county_1024_loads
  COMMAND wb_headless hash ${CMAKE_BINARY_DIR}/marlvale_1024.wbmap --content ${CMAKE_CURRENT_SOURCE_DIR}/../../content)
set_tests_properties(county_1024_is_made PROPERTIES FIXTURES_SETUP county_1024)
set_tests_properties(county_1024_loads PROPERTIES FIXTURES_REQUIRED county_1024)

# The big region (2,048 or 4,096 tiles) for aircraft and long lines (docs/core/county.md, "The region"):
#   build/core/mapgen/region --seed 3 --size 4096 --year 1930 --out <file>.wbsave --preview <file>.ppm
add_executable(region region.cpp)
target_link_libraries(region PRIVATE wb_core Threads::Threads)
target_compile_options(region PRIVATE ${WB_WARNINGS})
# A small region is made and played: two airports, a line, a game year; it must earn and save/load exactly.
add_test(NAME region_1024_is_made_and_flown
  COMMAND region --seed 3 --size 1024 --year 1935 --play --content ${CMAKE_CURRENT_SOURCE_DIR}/../../content)
# The same seed and start year make the same region (generate twice, compare the state hashes), in three eras.
add_test(NAME region_1024_is_the_same_twice_1905 COMMAND region --seed 5 --size 1024 --year 1905 --twice --content ${CMAKE_CURRENT_SOURCE_DIR}/../../content)
add_test(NAME region_1024_is_the_same_twice_1965 COMMAND region --seed 5 --size 1024 --year 1965 --twice --content ${CMAKE_CURRENT_SOURCE_DIR}/../../content)
add_test(NAME region_1024_is_the_same_twice_2030 COMMAND region --seed 5 --size 1024 --year 2030 --twice --content ${CMAKE_CURRENT_SOURCE_DIR}/../../content)
# No building on a new region before its first year (the registry's `years`): a town of 1905 has no tower of 1960.
# Sea-going ships can dock: the port city and one more place have a quay front on ferry-deep water (water_class
# Sea) joined to the open sea (world, night 4: the generated coast shelved a metre a tile and no ship could dock).
foreach(s 3 7)
  add_test(NAME region_2048_ships_can_dock_seed_${s} COMMAND region --seed ${s} --size 2048 --year 1965 --harbours --content ${CMAKE_CURRENT_SOURCE_DIR}/../../content)
endforeach()
foreach(y 1850 1905 1935 1965 1990 2030)
  add_test(NAME region_1024_buildings_in_their_years_${y} COMMAND region --seed 7 --size 1024 --year ${y} --eras --content ${CMAKE_CURRENT_SOURCE_DIR}/../../content)
endforeach()
