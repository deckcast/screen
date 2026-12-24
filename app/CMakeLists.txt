# SPDX-License-Identifier: GPL-3.0-or-later
# deckcast-screen: the player in a window on a PC, and on the full screen of the device.

add_library(screen_app STATIC display.cpp options.cpp show.cpp song.cpp status_file.cpp window_output.cpp)
target_include_directories(screen_app PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(screen_app PUBLIC deckcast::screen_display deckcast::screen_player deckcast::audio)
dc_set_warnings(screen_app)

add_executable(deckcast-screen main.cpp)
target_link_libraries(deckcast-screen PRIVATE screen_app)
dc_set_warnings(deckcast-screen)

if(SCREEN_BUILD_TESTS)
  add_executable(screen_app_tests tests/options_test.cpp tests/show_test.cpp tests/status_file_test.cpp)
  target_link_libraries(screen_app_tests PRIVATE screen_app GTest::gtest_main)
  dc_set_warnings(screen_app_tests)
  gtest_discover_tests(screen_app_tests PROPERTIES LABELS unit)
endif()
