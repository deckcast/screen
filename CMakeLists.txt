# SPDX-License-Identifier: GPL-3.0-or-later
# Top-level build file for DeckCast Screen, the video and karaoke player for the screens of a venue.
cmake_minimum_required(VERSION 3.25)

project(deckcast-screen
  VERSION 0.1.0
  DESCRIPTION "DeckCast Screen: video and karaoke player for the screens of a venue"
  LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# The shared presets of core set the defaults of these options (cmake/presets/app-presets.json).
include(external/core/cmake/AppOptions.cmake)
dc_app_option(SCREEN_BUILD_TESTS TESTS "Build the GoogleTest executables of Screen" ON)
dc_app_option(SCREEN_BUILD_BENCHMARKS BENCHMARKS "Build the Google Benchmark executables of Screen" OFF)
dc_app_option(SCREEN_BUILD_APP APP "Build the Screen program" ON)
# The full-screen output of the device. It needs libdrm, so it is on only where libdrm is.
set(SCREEN_WITH_DISPLAY "auto" CACHE STRING "Build the output for display hardware (Linux DRM/KMS): auto, ON or OFF")

# Core is a git submodule. Its own tests, benchmarks and examples are not built here: core's CI
# runs them. Its options are set as normal variables, which its option() calls keep (CMP0077).
if(NOT EXISTS "${PROJECT_SOURCE_DIR}/external/core/CMakeLists.txt")
  message(FATAL_ERROR "external/core is empty. Run: git submodule update --init --recursive")
endif()
set(DC_BUILD_TESTS OFF)
set(DC_BUILD_BENCHMARKS OFF)
set(DC_BUILD_EXAMPLES OFF)
# The player draws the lyrics with dc_ui, also when the window program is off.
set(DC_BUILD_UI ON)
# Only the core libraries that Screen uses. CMake adds the libraries that they need (dc_audio adds
# dc_dsp).
set(DC_LIBRARIES "audio;cd;client;media;net;ui")
# dc_media (FFmpeg) decodes the videos. dc_client connects the screen to its program.
set(DC_WITH_FFMPEG ON)
set(DC_WITH_NET ON)
add_subdirectory(external/core EXCLUDE_FROM_ALL)

list(APPEND CMAKE_MODULE_PATH "${PROJECT_SOURCE_DIR}/cmake" "${PROJECT_SOURCE_DIR}/external/core/cmake")
include(ScreenDependencies)
include(ScreenLibrary)

if(SCREEN_BUILD_TESTS)
  enable_testing()
  include(GoogleTest)
endif()

add_subdirectory(libs/player)
add_subdirectory(libs/display)
if(SCREEN_BUILD_APP)
  add_subdirectory(app)
endif()

# The About data: the version, the repository, the licence text and the third-party components with their notices.
# See external/core/docs/about.md.
if(SCREEN_BUILD_APP)
  dc_add_about(deckcast-screen
    FUNCTION dc::screen::about_info
    PRODUCT "DeckCast Screen"
    VERSION ${PROJECT_VERSION}
    DESCRIPTION "Video and karaoke player for the screens of a venue"
    REPOSITORY https://github.com/deckcast/screen
    LICENSE GPL-3.0-or-later
    LICENSE_FILE ${PROJECT_SOURCE_DIR}/LICENSE)
  # The app icon in the program file, the app bundle and the Linux menu. See external/core/docs/app-icons.md.
  # Core has no mark for Screen yet, so the program uses the icon of the suite.
  dc_add_app_icon(deckcast-screen
    PRODUCT deckcast
    DISPLAY_NAME "DeckCast Screen"
    CATEGORIES AudioVideo Video
    VERSION ${PROJECT_VERSION}
    COMMENT "Video and karaoke player for the screens of a venue")
endif()
