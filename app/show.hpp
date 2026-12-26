// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#pragma once

/// @file
/// The show: the player with the pictures and the song that the options or a program ask for.

#include <deckcast/base/result.hpp>
#include <deckcast/base/types.hpp>

#include <deckcast/screen/output.hpp>
#include <deckcast/screen/player.hpp>
#include <deckcast/screen/video_source.hpp>

#include "controller.hpp"
#include "options.hpp"
#include "song.hpp"
#include "stage.hpp"

#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace dc::screen::app {

/// The state of a show, for the statistics.
struct ShowStatus {
    u64 frames{0};            ///< The frames that went to the output.
    bool lyrics_open{false};  ///< The lyrics are on the screen.
    bool backup_open{false};  ///< The backup replaces the main video.
    bool has_video{false};    ///< The layout has a main video.
    VideoStats video;         ///< The numbers of the main video.
    std::string program;      ///< The name of the program that controls the screen, or empty.
};

/// Runs one screen.
///
/// Without control by a program, the options tell what to show. With it, the options are for the time before the
/// pairing: the screen shows them with the code. After the pairing it shows only the layouts of the program.
class Show {
public:
    /// Opens the lyrics and the song, and starts the videos. A file that is not correct gives an error. A video that is
    /// not there now is not an error, because the source tries again. The option "control" makes the usual controller
    /// when there is none. That controller starts when the folder of its file is there, or after control_wait seconds.
    [[nodiscard]] static Result<std::unique_ptr<Show>> open(const Options& options,
                                                            std::unique_ptr<Controller> controller = nullptr);

    /// The longest wait for the folder of the option "control", in seconds. The device makes it after the first
    /// picture.
    static constexpr f64 control_wait = 20.0;

    /// Starts the song.
    Result<void> start(f64 now) {
        started_ = now;
        return song_->start(options_.start, now);
    }

    /// Shows the next frame on the output. Gives true when the picture changed.
    Result<bool> tick(f64 now, ScreenOutput& output);

    /// Tells if the videos have their first frame. With a program, the first layout must also be there.
    [[nodiscard]] bool ready() const;

    /// Gives the state.
    [[nodiscard]] ShowStatus status() const;

    /// Gives one line with the state and the frame counts of the main video.
    [[nodiscard]] std::string stats_line() const;

private:
    /// Keeps the options.
    Show(Options options, std::unique_ptr<Song> song, std::unique_ptr<Controller> controller);

    /// Tells if a program can control this screen.
    [[nodiscard]] bool controlled() const { return controller_ != nullptr || !options_.control.empty(); }
    /// Makes the usual controller when its folder is there.
    void start_controller(f64 now);
    /// Uses the news of the controller.
    void follow_controller(f64 now);
    /// Uses a new code or a new program.
    void use_pairing(Pairing pairing);
    /// Selects the message for the time when no zone has a picture.
    void select_message();
    /// Shows a message, or a black screen for an empty title.
    void set_message(const std::string& title, const std::string& text);
    /// Sends the state to the program when it is time.
    void report(f64 now, PixelSize size);

    Options options_;
    std::unique_ptr<Song> song_;  ///< Before the stage, because the lyrics use its clock.
    std::unique_ptr<Controller> controller_;
    Player player_;
    Stage stage_;
    std::vector<client::ScreenZone> own_zones_;  ///< The zones of the options.
    Pairing pairing_;
    bool code_waits_{false};  ///< The code is not on the screen yet, because a video starts.
    f64 started_{0.0};
    std::optional<u64> layout_;  ///< The number of the layout of the program.
    client::SongTime program_song_;
    std::pair<std::string, std::string> message_;
    u64 frames_{0};

    /// The last state that went to the program.
    struct Reported {
        f64 at{0.0};
        u64 frames{0};
        std::optional<u64> layout;
        std::vector<std::string> problems;
    };
    std::optional<Reported> reported_;
};

}  // namespace dc::screen::app
