# The Hollowbrook map generator. Built as part of the core build (core/CMakeLists.txt adds this directory).
add_executable(mapgen hollowbrook.cpp)
target_link_libraries(mapgen PRIVATE wb_core Threads::Threads)
target_compile_options(mapgen PRIVATE ${WB_WARNINGS})
