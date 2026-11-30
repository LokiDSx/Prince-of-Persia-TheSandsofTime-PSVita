# PS Vita build of the engine: the translated game (gen/) on the portable part of the runtime.
# The Windows host (engine/host_win32.cpp, engine/host_midi.cpp) is not part of this target; the Vita
# host (host_vita.cpp) implements the pop::host* hooks in midp.h on top of vita2d.
cmake_minimum_required(VERSION 3.16)
project(pop_sot_vita LANGUAGES CXX)
include("$ENV{VITASDK}/share/vita.cmake")
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

get_filename_component(POP_PORT "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)

file(GLOB POP_GEN CONFIGURE_DEPENDS "${POP_PORT}/gen/*.cpp")
add_library(pop_engine STATIC ${POP_GEN}
  "${POP_PORT}/engine/jrt.cpp"
  "${POP_PORT}/engine/midp.cpp"
  "${POP_PORT}/engine/engine_glue.cpp"
  "${POP_PORT}/engine/host_util.cpp"
  "${POP_PORT}/engine/host_zip.cpp"
  "${POP_PORT}/engine/inflate.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/font_atlas.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/font_atlas_data.cpp")
target_include_directories(pop_engine PUBLIC "${POP_PORT}/engine" "${POP_PORT}/gen" PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
if(EXISTS "${POP_PORT}/gen/PortConfig.cpp")
  target_compile_definitions(pop_engine PUBLIC POP_PORT_BUILD)
endif()
target_compile_options(pop_engine PRIVATE -Wall -Wno-unused-variable -Wno-unused-but-set-variable)

# Scaffolding: minimal host stubs plus a headless probe, so the engine links into a Vita executable
# before the real host (rendering, input, audio, settings) exists.
add_executable(pop_sot_probe main_probe.cpp host_stub.cpp)
target_link_libraries(pop_sot_probe PRIVATE pop_engine)
target_link_libraries(pop_sot_probe PRIVATE SceCommonDialog_stub SceAppMgr_stub)
add_custom_command(TARGET pop_sot_probe POST_BUILD
  COMMAND "$ENV{VITASDK}/bin/vita-make-fself" "$<TARGET_FILE:pop_sot_probe>" "$<TARGET_FILE:pop_sot_probe>.self"
  COMMENT "Building pop_sot_probe.self")

# The game itself: vita2d presentation (960x544), Vita input mapped to Nokia keys, SceAudioOut sound
# (audio_vita.cpp), JAR on the card. host_midi.cpp supplies the portable tone/MIDI parsers.
add_executable(pop_sot_vita host_vita.cpp audio_vita.cpp "${POP_PORT}/engine/host_midi.cpp")
target_link_libraries(pop_sot_vita PRIVATE pop_engine vita2d
  SceDisplay_stub SceCtrl_stub SceGxm_stub ScePgf_stub SceSysmodule_stub SceCommonDialog_stub SceAppMgr_stub SceLibKernel_stub
  SceAudio_stub SceKernelThreadMgr_stub pthread m)

vita_create_self(pop_sot_vita_self pop_sot_vita)

# Bubble artwork (sce_sys/): 8-bit PNGs at the sizes the LiveArea expects, matching the layout of a
# retail-style VPK: 128x128 icon, 960x544 picture, 840x500 LiveArea background, 280x158 startup logo.
set(POP_SCE_SYS "${CMAKE_CURRENT_SOURCE_DIR}/sce_sys")
vita_create_vpk(pop_sot_vita.vpk POPS00001 pop_sot_vita_self
  VERSION 01.00 NAME "Prince of Persia SoT"
  FILE "${POP_SCE_SYS}/icon0.png" sce_sys/icon0.png
  FILE "${POP_SCE_SYS}/pic0.png" sce_sys/pic0.png
  FILE "${POP_SCE_SYS}/livearea/contents/bg.png" sce_sys/livearea/contents/bg.png
  FILE "${POP_SCE_SYS}/livearea/contents/startup.png" sce_sys/livearea/contents/startup.png
  FILE "${POP_SCE_SYS}/livearea/contents/template.xml" sce_sys/livearea/contents/template.xml)
