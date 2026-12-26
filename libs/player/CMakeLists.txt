# SPDX-License-Identifier: GPL-3.0-or-later
# screen_player: the player of one screen. It has no window, so the window program, the tests and the program of the
# finished device use the same code.

screen_add_library(player
  SOURCES
    src/cdg_source.cpp
    src/drawn_source.cpp
    src/fallback_source.cpp
    src/layout.cpp
    src/output.cpp
    src/player.cpp
    src/song_clock.cpp
    src/video_source.cpp
  DEPS
    deckcast::cd
    deckcast::client
    deckcast::media
    deckcast::ui
  TESTS
    tests/cdg_source_test.cpp
    tests/drawn_source_test.cpp
    tests/fallback_source_test.cpp
    tests/layout_test.cpp
    tests/player_test.cpp
    tests/song_clock_test.cpp
    tests/video_source_test.cpp
  BENCHMARKS
    bench/player_bench.cpp)
