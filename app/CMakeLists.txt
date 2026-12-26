# SPDX-License-Identifier: GPL-3.0-or-later
# deckcast-screen: the player in a window on a PC, and on the full screen of the device.

add_library(screen_app STATIC
  board.cpp controller.cpp display.cpp file_cache.cpp options.cpp show.cpp song.cpp stage.cpp status_file.cpp
  window_output.cpp)
target_include_directories(screen_app PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(screen_app PUBLIC deckcast::screen_display deckcast::screen_player deckcast::audio
  deckcast::client)
target_compile_definitions(screen_app PRIVATE SCREEN_VERSION="${PROJECT_VERSION}")
dc_set_warnings(screen_app)

add_executable(deckcast-screen main.cpp)
target_link_libraries(deckcast-screen PRIVATE screen_app)
dc_set_warnings(deckcast-screen)

if(SCREEN_BUILD_TESTS)
  add_executable(screen_app_tests
    tests/controller_test.cpp tests/file_cache_test.cpp tests/options_test.cpp tests/show_test.cpp tests/stage_test.cpp
    tests/status_file_test.cpp)
  target_link_libraries(screen_app_tests PRIVATE screen_app GTest::gtest_main)
  dc_set_warnings(screen_app_tests)
  gtest_discover_tests(screen_app_tests PROPERTIES LABELS unit)
endif()
