# Build-time-only tool: rasterizes the fonts midp.cpp uses with GDI on the PC and writes the
# embedded atlas the PS Vita build draws text from. Not part of the game.
cmake_minimum_required(VERSION 3.16)
project(pop_fontgen LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_executable(make_font_atlas make_font_atlas.cpp)
target_link_libraries(make_font_atlas PRIVATE gdi32 user32)

# Same GDI calls, compared against the linked atlas: proves the PC and Vita rasterizations agree.
add_executable(font_atlas_check font_atlas_check.cpp ../font_atlas.cpp ../font_atlas_data.cpp)
target_include_directories(font_atlas_check PRIVATE ..)
target_link_libraries(font_atlas_check PRIVATE gdi32 user32)
