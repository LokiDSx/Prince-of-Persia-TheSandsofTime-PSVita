# Windows-side run of the Vita probe's sources: same main_probe.cpp + host_stub.cpp, linked against the
# desktop pop_engine, so the stub host can be exercised without a console attached.
cmake_minimum_required(VERSION 3.20)
project(pop_probe_win LANGUAGES CXX)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
get_filename_component(POP_PORT "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
add_executable(probe ../main_probe.cpp ../host_stub.cpp)
target_include_directories(probe PRIVATE "${POP_PORT}/engine" "${POP_PORT}/gen")
target_link_libraries(probe PRIVATE "${POP_PORT}/build/Release/pop_engine.lib")
