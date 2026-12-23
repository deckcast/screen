// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#pragma once

/// @file
/// The command-line options of deckcast-screen.

#include <deckcast/base/result.hpp>
#include <deckcast/base/types.hpp>

#include <deckcast/screen/layout.hpp>

#include <span>
#include <string>

namespace dc::screen::app {

/// What the user asked for.
struct Options {
    std::string video;          ///< The main video: a file or a stream address.
    std::string backup;         ///< The video that plays while the main video is lost.
    std::string lyrics;         ///< The lyrics: an .lrc file, a .cdg file or a karaoke video.
    std::string song;           ///< The sound of the song.
    f64 start{0.0};             ///< Where the song starts, in seconds.
    LayoutSettings layout;      ///< How the video and the lyrics share the screen.
    PixelSize size{1280, 720};  ///< The size of the window, or of the picture file.
    std::string screenshot;     ///< Write one picture to this file and stop.
    bool display{false};        ///< Show on the full screen of a TV, with no desktop.
    bool hardware{false};       ///< Decode with the video hardware of the board.
    std::string status_file;    ///< Write the state to this file one time in a second.
    bool stats{false};          ///< Write statistics to the log.
    bool help{false};           ///< Write the help and stop.
    bool version{false};        ///< Write the version and stop.
};

/// Reads the options, without the name of the program. An unknown option or a bad value gives an error with the name
/// of the option.
[[nodiscard]] Result<Options> parse_options(std::span<const std::string> args);

/// Gives the text of --help.
[[nodiscard]] std::string help_text();

}  // namespace dc::screen::app
