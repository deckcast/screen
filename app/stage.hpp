// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#pragma once

/// @file
/// Makes the pictures of a layout and gives them to the player.

#include <deckcast/base/types.hpp>
#include <deckcast/client/screen_message.hpp>

#include <deckcast/screen/drawn_source.hpp>
#include <deckcast/screen/fallback_source.hpp>
#include <deckcast/screen/player.hpp>
#include <deckcast/screen/song_clock.hpp>
#include <deckcast/screen/video_source.hpp>

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace dc::screen::app {

/// Gives the input for a video or a file, or no value when it is not on the screen yet.
using FindMedia = std::function<std::optional<std::string>(const client::ScreenMedia& media)>;

/// How the stage decodes its videos.
struct DecodeOptions {
    bool hardware{false};  ///< Use the video hardware of the board.
    int threads{0};        ///< The decoder threads of each video. 0 uses the number of the hardware.
};

/// Keeps the pictures of the layout on the screen. When a new layout has a picture that is on the screen already, the
/// picture continues with no break.
class Stage {
public:
    /// Uses a player, a clock for the song and a clock of the program for the quiz. They must live longer than the
    /// stage.
    Stage(Player& player, const SongClock& clock, QuestionSource::ProgramClock program_clock, FindMedia find,
          DecodeOptions decode);

    /// Replaces the layout.
    void show(const std::vector<client::ScreenZone>& zones);

    /// Tells if there is a zone with a video.
    [[nodiscard]] bool has_video() const { return video_zone() != nullptr; }
    /// Gives the numbers of the first video, or no value when no zone has a video or its file is not there yet.
    [[nodiscard]] std::optional<VideoStats> video() const;
    /// Tells if each video shows its first frame.
    [[nodiscard]] bool ready() const;
    /// Tells if a zone waits for its file.
    [[nodiscard]] bool waiting() const;
    /// Tells if a picture probably comes in a moment.
    [[nodiscard]] bool starting() const;
    /// Tells if a backup is on the screen.
    [[nodiscard]] bool backup_open() const;
    /// Tells if the lyrics or a karaoke file is on the screen.
    [[nodiscard]] bool lyrics_open() const;
    /// Gives the problems of all pictures for the program.
    [[nodiscard]] std::vector<std::string> problems() const;

private:
    /// A zone with its picture.
    struct Shown {
        client::ScreenZone zone;
        std::shared_ptr<LayerSource> source;
        const FallbackSource* files{nullptr};  ///< The source, when it needs a file or an address.
        std::shared_ptr<std::string> problem;  ///< Why the file cannot open, or empty.
    };

    /// Makes the picture of a zone.
    [[nodiscard]] Shown make(const client::ScreenZone& zone) const;
    /// Gives a function that makes a video at its own speed.
    [[nodiscard]] FallbackSource::Maker video_maker(const client::ScreenMedia& media) const;
    /// Gives a function that makes a picture at the time of the song.
    [[nodiscard]] FallbackSource::Maker song_maker(const client::ScreenMedia& media,
                                                   std::shared_ptr<std::string> problem) const;
    /// Gives the first zone with a video, or nullptr.
    [[nodiscard]] const Shown* video_zone() const;

    Player& player_;
    const SongClock& clock_;
    QuestionSource::ProgramClock program_clock_;
    FindMedia find_;
    DecodeOptions decode_;
    std::vector<Shown> zones_;
};

}  // namespace dc::screen::app
