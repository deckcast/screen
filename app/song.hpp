// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#pragma once

/// @file
/// The song of the karaoke: its sound and its clock.

#include <deckcast/audio/output.hpp>
#include <deckcast/audio/player.hpp>
#include <deckcast/base/result.hpp>
#include <deckcast/base/types.hpp>

#include <deckcast/screen/song_clock.hpp>

#include <filesystem>
#include <memory>

namespace dc::screen::app {

/// Plays the sound of a song on this computer, and keeps the song clock in time with it. Without sound, only the clock
/// runs. The finished device has no sound: there the program that plays the song gives the position.
class Song {
public:
    /// Loads the sound. An empty path makes a song with no sound. A computer with no sound device gives a warning in
    /// the log, and the song runs with no sound.
    [[nodiscard]] static Result<std::unique_ptr<Song>> open(const std::filesystem::path& file);
    /// Stops the sound.
    ~Song();
    Song(const Song&) = delete;
    Song& operator=(const Song&) = delete;

    /// Starts the song at a position in seconds.
    Result<void> start(f64 position, f64 now);
    /// Moves the clock to the position of the sound. Call it one time for each frame.
    void tick(f64 now);
    /// Moves the clock to a position that a program reports. Only for a song with no sound.
    void follow(f64 position, f64 now, f64 speed) noexcept { clock_.follow(position, now, speed); }
    /// Gives the clock of the song.
    [[nodiscard]] const SongClock& clock() const noexcept { return clock_; }

private:
    /// Makes a song with no sound.
    Song() = default;

    SongClock clock_;
    std::unique_ptr<audio::Player> player_;
    std::unique_ptr<audio::AudioOutput> output_;
};

}  // namespace dc::screen::app
