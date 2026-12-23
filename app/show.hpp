// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#pragma once

/// @file
/// The show: the player with the sources and the song that the options ask for.

#include <deckcast/base/result.hpp>
#include <deckcast/base/types.hpp>

#include <deckcast/screen/output.hpp>
#include <deckcast/screen/player.hpp>
#include <deckcast/screen/video_source.hpp>

#include "options.hpp"
#include "song.hpp"

#include <filesystem>
#include <memory>
#include <string>

namespace dc::screen::app {

/// Opens the lyrics of a song. The file extension selects the source: .lrc for text, .cdg for CD+G graphics, and all
/// others for a karaoke video. The clock must live longer than the source.
[[nodiscard]] Result<std::unique_ptr<LayerSource>> open_lyrics(const std::filesystem::path& file,
                                                               const SongClock& clock);

/// The state of a show, for the statistics.
struct ShowStatus {
    u64 frames{0};            ///< The frames that went to the output.
    bool lyrics_open{false};  ///< The lyrics are on the screen.
    bool main_lost{false};    ///< The backup or a message replaces the main video.
    bool has_video{false};    ///< The options name a main video.
    VideoStats video;         ///< The numbers of the main video.
};

/// Runs one screen with the sources of the options.
class Show {
public:
    /// Opens the lyrics and the song, and starts the videos. A file that is not correct gives an error. A video that is
    /// not there now is not an error, because the source tries again.
    [[nodiscard]] static Result<std::unique_ptr<Show>> open(const Options& options);

    /// Starts the song.
    Result<void> start(f64 now) { return song_->start(options_.start, now); }

    /// Shows the next frame on the output. Gives true when the picture changed.
    Result<bool> tick(f64 now, ScreenOutput& output);

    /// Tells if the main video has its first frame, or if there is no main video.
    [[nodiscard]] bool ready() const { return main_ == nullptr || main_->visible(); }

    /// Gives the state.
    [[nodiscard]] ShowStatus status() const;

    /// Gives one line with the state and the frame counts of the main video.
    [[nodiscard]] std::string stats_line() const;

private:
    /// Keeps the options.
    explicit Show(Options options) : options_(std::move(options)), player_(options_.layout) {}

    Options options_;
    std::unique_ptr<Song> song_;  ///< Before the player, because the lyrics use its clock.
    Player player_;
    const VideoSource* main_{nullptr};  ///< The main video. The player owns it.
    u64 frames_{0};
};

}  // namespace dc::screen::app
