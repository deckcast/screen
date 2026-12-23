// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#pragma once

/// @file
/// The status file: the state of the player for other programs, such as the SSH commands and SNMP of the device.

#include <deckcast/base/result.hpp>
#include <deckcast/base/types.hpp>

#include "show.hpp"

#include <algorithm>
#include <filesystem>
#include <string>

namespace dc::screen::app {

/// Measures how long the frames take, and how many there are in a second.
class FrameTimes {
public:
    /// Adds the work time of one frame that went to the screen, in seconds.
    void add(f64 work) noexcept {
        ++count_;
        sum_ += work;
        longest_ = std::max(longest_, work);
    }

    /// The numbers of a period.
    struct Summary {
        f64 per_second{0.0};  ///< The frames in a second.
        f64 mean_ms{0.0};     ///< The mean work time of a frame, in milliseconds.
        f64 longest_ms{0.0};  ///< The longest work time of a frame, in milliseconds.
    };

    /// Gives the numbers of a period of some seconds, and starts the next period.
    [[nodiscard]] Summary finish(f64 seconds) noexcept;

private:
    u64 count_{0};
    f64 sum_{0.0};
    f64 longest_{0.0};
};

/// The state of the display for the status file.
struct DisplayStatus {
    std::string mode;  ///< The size and the refresh rate, or empty when there is no TV.
    bool connected{false};
    u64 mixed_frames{0};  ///< The frames that the display hardware could not mix.
};

/// Gives the text of the status file: one "name=value" for each line. The time is in seconds, from the steady clock.
/// It tells a program that watches the player that the player still works.
[[nodiscard]] std::string format_status(const ShowStatus& show, const FrameTimes::Summary& times,
                                        const DisplayStatus& display, f64 now);

/// Writes a small file. A program that reads the file at the same time gets the old text or the new text.
Result<void> write_status(const std::filesystem::path& file, const std::string& text);

}  // namespace dc::screen::app
