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
