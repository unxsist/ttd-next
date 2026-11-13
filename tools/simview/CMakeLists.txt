# The debug viewer. Built as part of the core build (core/CMakeLists.txt adds this directory).
add_executable(simview main.cpp render.cpp)
target_link_libraries(simview PRIVATE wb_core Threads::Threads)
target_compile_options(simview PRIVATE ${WB_WARNINGS})
