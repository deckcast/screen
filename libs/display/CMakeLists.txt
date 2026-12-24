# SPDX-License-Identifier: GPL-3.0-or-later
# screen_display: the full-screen output of the device. The choice of the picture format works on all systems. The
# output itself needs Linux and libdrm.

set(display_sources src/display_mode.cpp)
set(display_libraries)
if(SCREEN_HAS_DISPLAY)
  list(APPEND display_sources src/display_output.cpp src/drm_device.cpp)
  list(APPEND display_libraries PkgConfig::SCREEN_LIBDRM)
endif()

screen_add_library(display
  SOURCES ${display_sources}
  DEPS deckcast::screen_player
  PRIVATE_DEPS ${display_libraries}
  TESTS tests/display_mode_test.cpp)

if(SCREEN_HAS_DISPLAY)
  target_compile_definitions(screen_display PUBLIC SCREEN_HAS_DISPLAY)
endif()
