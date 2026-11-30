# PS Vita cross-compilation: remaps the toolchain to VitaSDK's arm-vita-eabi and vita.toolchain.cmake.
# Usage: cmake -DCMAKE_TOOLCHAIN_FILE=sot/port/vita/toolchain.cmake ...
if(NOT DEFINED ENV{VITASDK})
  message(FATAL_ERROR "VITASDK is not set (e.g. export VITASDK=/c/vitasdk)")
endif()
if(NOT EXISTS "$ENV{VITASDK}/share/vita.toolchain.cmake")
  message(FATAL_ERROR "No vita.toolchain.cmake under $ENV{VITASDK}/share; is this a VitaSDK install?")
endif()
include("$ENV{VITASDK}/share/vita.toolchain.cmake")
